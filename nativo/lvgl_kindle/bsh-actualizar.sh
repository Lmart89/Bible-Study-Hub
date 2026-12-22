#!/bin/sh
# Comprueba en GitHub si hay una versión nueva de BSH-LVGL y, si la hay, la instala.
#
#   sh /mnt/us/lvglprueba/bsh-actualizar.sh --check   solo comprobar (no descarga nada)
#   sh /mnt/us/lvglprueba/bsh-actualizar.sh           descargar e instalar
#
# 1. Pregunta a la API de GitHub por las últimas versiones publicadas, se queda
#    con la más nueva de BSH-LVGL (etiqueta bsh-lvgl-vX.Y.Z; las de BSH-Touch
#    no valen) y la compara con lvglprueba/VERSION.
# 2. Descarga con curl el paquete BSH-LVGL-X.Y.Z.zip de esa etiqueta.
# 3. Guarda en lvglprueba/bsh-anterior.tgz lo que va a reemplazar.
# 4. Copia lvglprueba/* sobre /mnt/us/lvglprueba y documents/BSH-LVGL.sh sobre
#    /mnt/us/documents. No toca los módulos ni los ajustes del usuario.
# 5. Escribe la versión nueva en lvglprueba/VERSION; la app se reinicia y ya corre la nueva.
#
# Salida: 0 instalado · 10 ya al día · 11 hay una más nueva (con --check) · 20 sin conexión
#         o GitHub no respondió · 21 la descarga falló · 22 la copia falló.
# Registro: /mnt/us/lvglprueba/actualizar.log

REPO="Lmart89/Bible-Study-Hub"
API="https://api.github.com/repos/${REPO}/releases?per_page=30"
DIR="/mnt/us/lvglprueba"
LOG="${DIR}/actualizar.log"
TMP="/var/tmp/bsh-actualizacion"
JSON="/var/tmp/bsh-release.json"
MODO="instalar"
case "$1" in
    --check | --revisar) MODO="revisar" ;;
    "") ;;
    *) echo "usage: sh $0 [--check]"; exit 2 ;;
esac

: >"$LOG"
decir() { echo "$*"; echo "$*" >>"$LOG"; }
fin() { rm -rf "$TMP" "$JSON"; exit "$1"; }

decir "BSH-LVGL update ($(date '+%Y-%m-%d %H:%M'))"
LOCAL="$(cat "${DIR}/VERSION" 2>/dev/null | tr -d ' \r\n')"
[ -n "$LOCAL" ] || LOCAL="0"
decir "  installed: ${LOCAL}"

# 1. La última versión publicada de BSH-LVGL (la lista viene de la más nueva a la más vieja;
#    puede haber versiones de BSH-Touch delante y también vale una «prerelease»)
if ! curl -fsS -m 30 -H "Accept: application/vnd.github+json" -o "$JSON" "$API"; then
    decir "  could not reach GitHub (is Wi-Fi on?)"
    fin 20
fi
ETIQUETA="$(grep -o '"tag_name": *"[^"]*"' "$JSON" | sed 's/.*"\([^"]*\)"$/\1/' \
           | grep '^bsh-lvgl-v' | head -n 1)"
NUEVA="${ETIQUETA#bsh-lvgl-v}"
URL="https://github.com/${REPO}/releases/download/${ETIQUETA}/BSH-LVGL-${NUEVA}.zip"
if [ -z "$NUEVA" ] || [ "$NUEVA" = "$ETIQUETA" ]; then
    decir "  GitHub's answer has no BSH-LVGL release"
    fin 20
fi
decir "  latest:    ${NUEVA}"

# ¿Es más nueva? Las versiones son números con puntos: 0.1.1 < 0.1.2 < 0.2 < 1.0
mayor() {   # $1 local, $2 nueva → imprime si / no
    awk -v a="$1" -v b="$2" 'BEGIN {
        na = split(a, x, "."); nb = split(b, y, ".")
        n = (na > nb ? na : nb)
        for (i = 1; i <= n; i++) {
            u = (i <= na ? x[i] : 0) + 0; v = (i <= nb ? y[i] : 0) + 0
            if (v != u) { print (v > u ? "si" : "no"); exit }
        }
        print "no"
    }'
}
if [ "$(mayor "$LOCAL" "$NUEVA")" != "si" ]; then
    decir "BSH-LVGL is up to date."
    fin 10
fi
if [ "$MODO" = "revisar" ]; then
    decir "A newer version is available: ${NUEVA}"
    fin 11
fi

# 2. Descargar y abrir el paquete
rm -rf "$TMP"
mkdir -p "$TMP" || fin 21
decir "  downloading $(basename "$URL")"
if ! curl -fsSL -m 600 --retry 2 -o "$TMP/paquete.zip" "$URL"; then
    decir "  download failed"
    fin 21
fi
if ! (cd "$TMP" && unzip -oq paquete.zip); then
    decir "  could not unzip"
    fin 21
fi
if [ ! -f "$TMP/lvglprueba/bshlvgl" ]; then
    decir "  the package has no bshlvgl"
    fin 21
fi
if [ "$(tr -d ' \r\n' <"$TMP/lvglprueba/VERSION" 2>/dev/null)" != "$NUEVA" ]; then
    decir "  the package is not version ${NUEVA}"
    fin 21
fi

# 3. Respaldo de lo que se reemplaza
RESPALDO="bshlvgl lvglprueba.sh bsh-actualizar.sh VERSION"
[ -f "$DIR/bshhome" ] && RESPALDO="$RESPALDO bshhome"
(cd "$DIR" && tar -czf bsh-anterior.tgz $RESPALDO 2>/dev/null) \
    && decir "  backup of the previous files: lvglprueba/bsh-anterior.tgz"

# 4. Copiar (rm y luego cp: el binario en uso se puede borrar y reemplazar así)
FALLOS=0
for f in "$TMP"/lvglprueba/*; do
    n="$(basename "$f")"
    [ "$n" = "VERSION" ] && continue
    rm -f "${DIR}/${n}"
    cp "$f" "${DIR}/${n}" || FALLOS=$((FALLOS + 1))
done
chmod +x "${DIR}/bshlvgl" "${DIR}/lvglprueba.sh" "${DIR}/bsh-actualizar.sh" 2>/dev/null
if [ -f "$TMP/documents/BSH-LVGL.sh" ]; then
    mkdir -p /mnt/us/documents
    cp -f "$TMP/documents/BSH-LVGL.sh" /mnt/us/documents/BSH-LVGL.sh
    chmod +x /mnt/us/documents/BSH-LVGL.sh 2>/dev/null
fi
if [ $FALLOS -gt 0 ]; then
    decir "  ${FALLOS} file(s) could not be copied (the previous ones are in lvglprueba/bsh-anterior.tgz)"
    fin 22
fi

# 1.0: la portada ya vive en bshlvgl; quitar el binario y la entrada del prototipo 0.2.0.
rm -f "${DIR}/bshhome" "/mnt/us/documents/BSH Inicio.sh"

echo "$NUEVA" >"${DIR}/VERSION"
decir "BSH-LVGL updated to ${NUEVA}."
fin 0
