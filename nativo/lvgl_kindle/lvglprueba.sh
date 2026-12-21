#!/bin/sh
# Lanzador de la prueba de LVGL (copiado del de la Consola).
# Pausa la interfaz del Kindle, corre el binario y la devuelve, igual que el
# lanzador de KOReader: pillow y awesome en firmware 5.x, cvm en 4.x (K4).
#
# La interfaz se devuelve SIEMPRE al salir: un trap de EXIT reanuda cvm, la barra
# de estado y awesome aunque el guion se corte por un error a medias. Si awesome
# se queda detenido (SIGSTOP) la pantalla se ve pero el Kindle no responde.

DIR="/mnt/us/lvglprueba"
# Binario a abrir: lvglprueba (por defecto), lvgldemo (la demo de widgets
# oficial), lvglvitrina (la vitrina vertical propia) o lvglconsola
BIN="${1:-lvglprueba}"
case "${BIN}" in lvglprueba|lvgldemo|lvglvitrina|lvglconsola|kapboceto|bshlvgl) ;; *) exit 1 ;; esac
LOG="${DIR}/${BIN}.log"
cd "${DIR}" || exit 1

# Si nos lanzan desde la biblioteca, que la señal de cierre no nos mate a medias
trap "" TERM

# BSH-LVGL: si se paró el framework (stop lab126_gui), bsh-kaf.lua mantiene
# com.lab126.kaf / frameworkStarted=1 y su PID se guarda para matarlo al salir.
KAF_PID=""
FRAMEWORK_PARADO="0"

# Devuelve la interfaz del Kindle. Es idempotente: mandar CONT a algo que ya corre
# o volver a habilitar pillow no hace daño, así que no importa si esto se llama más
# de una vez ni en qué punto del arranque se corte el guion. Lo primero son los
# killall: la interfaz tiene que quedar viva aunque después un lipc se tarde.
restaurar() {
    if [ -n "${KAF_PID}" ]; then
        # -9: este guion ignora SIGTERM (trap "" TERM) y el luajit hijo lo hereda,
        # así que un «kill» normal no lo mata.
        kill -9 "${KAF_PID}" 2>/dev/null
        KAF_PID=""
    fi
    if [ "${FRAMEWORK_PARADO}" = "1" ]; then
        FRAMEWORK_PARADO="0"
        start lab126_gui 2>/dev/null
        return
    fi
    killall -CONT cvm 2>/dev/null
    killall -CONT JunoStatusBarDriver 2>/dev/null
    killall -CONT awesome 2>/dev/null
    lipc-set-prop com.lab126.powerd preventScreenSaver 0 2>/dev/null
    lipc-set-prop com.lab126.pillow disableEnablePillow enable 2>/dev/null
    lipc-set-prop com.lab126.pillow interrogatePillow '{"pillowId": "default_status_bar", "function": "nativeBridge.showMe();"}' 2>/dev/null
    lipc-set-prop com.lab126.appmgrd start app://com.lab126.booklet.home 2>/dev/null
}
# Al salir por cualquier camino (exit, final normal o error) se llama a restaurar().
trap 'restaurar' 0

if [ -x /usr/bin/lipc-set-prop ]; then
    lipc-set-prop com.lab126.pillow disableEnablePillow disable 2>/dev/null
fi
# Esconder la barra de estado
lipc-set-prop com.lab126.pillow interrogatePillow '{"pillowId": "default_status_bar", "function": "nativeBridge.hideMe();"}' 2>/dev/null
# BSH-LVGL: powerd ignora el botón mientras el módulo «splash» siga cargado
# (registro «Splash screen is on.  Ignoring power button»). Se descarga aquí,
# con el framework aún vivo: después de «stop lab126_gui» ya no hay blanket.
if [ "${BIN}" = "bshlvgl" ]; then
    lipc-set-prop com.lab126.blanket unload splash 2>/dev/null
    lipc-set-prop com.lab126.blanket unload screensaver 2>/dev/null
    echo "blanket: $(lipc-get-prop com.lab126.blanket load 2>/dev/null)" >>"${LOG}"
fi
if pidof awesome >/dev/null 2>&1; then
    killall -STOP awesome 2>/dev/null
    # Firmware 5.x: la barra de estado es un programa de X aparte
    if pidof JunoStatusBarDriver >/dev/null 2>&1; then
        killall -STOP JunoStatusBarDriver 2>/dev/null
    fi
    # PW3/PW4 (5.x): cvm repinta las portadas de la biblioteca encima de la app
    # aunque awesome esté pausado. Para BSH-LVGL se para el framework entero
    # (lab126_gui, como KOReader con --framework_stop: cvm muere y ya no
    # repinta) y bsh-kaf.lua se registra como com.lab126.kaf con
    # frameworkStarted=1. Si no, powerd espera 10 s a ese dato, cae en
    # «Splash screen is on» e ignora el botón y powerButton: no se suspendería.
    # Al salir, restaurar() mata el ayudante y hace «start lab126_gui».
    if [ "${BIN}" = "bshlvgl" ]; then
        stop lab126_gui 2>/dev/null
        FRAMEWORK_PARADO="1"
        usleep 1250000
        /mnt/us/koreader/luajit "${DIR}/bsh-kaf.lua" >/dev/null 2>&1 &
        KAF_PID=$!
    elif pidof cvm >/dev/null 2>&1; then
        killall -STOP cvm 2>/dev/null
    fi
elif pidof cvm >/dev/null 2>&1; then
    # Firmware 4.x (K4): la interfaz es cvm (Java)
    killall -STOP cvm 2>/dev/null
fi
# BSH-LVGL atiende el reposo de powerd: con preventScreenSaver=1 powerd no manda
# goingToScreenSaver al pulsar el botón de encendido (PW3 5.16)
if [ "${BIN}" != "bshlvgl" ]; then
    lipc-set-prop com.lab126.powerd preventScreenSaver 1 2>/dev/null
else
    :   # (los blankets de splash ya se descargaron arriba, con el framework vivo)
fi
usleep 400000 2>/dev/null || sleep 1

# Hora local: musl no lee /etc/localtime; TZ al estilo POSIX (signo invertido)
TZ=$(date +%z | awk '{s=substr($0,1,1); printf "LOC%s%d:%s", (s=="-"?"+":"-"), substr($0,2,2)+0, substr($0,4,2)}')
export TZ

echo "--- $(date) ---" >>"${LOG}"
"${DIR}/${BIN}" >>"${LOG}" 2>&1
echo "salida: $?" >>"${LOG}"

# restaurar() se encarga de todo (trap de EXIT): reanuda cvm, la barra y awesome,
# quita preventScreenSaver, vuelve a habilitar pillow y abre el inicio.
exit 0
