# Hallazgos: apps nativas en Kindle

Notas de lo que vamos encontrando al hacer apps en C, sin KOReader, para los Kindle.
Cada hallazgo dice en qué aparato se comprobó.

## Herramientas en Windows

- **Zig 0.17.1** (`C:\Users\LyB\tools\zig-x86_64-windows-0.17.1\zig.exe`) compila C para el
  Kindle desde Windows sin instalar nada más.
- Receta que funciona: `zig cc -target arm-linux-musleabihf -mcpu=cortex_a9 -static -O2 -s`.
  - **Estático con musl:** el binario no depende de la glibc del Kindle.
  - Por eso, en principio, el mismo binario sirve en Kindles hard-float y soft-float
    (el ABI solo importa al enlazar con librerías del sistema).
- Falta `make`. Para proyectos grandes (LuaJIT, FreeType) habría que instalarlo
  o escribir un `build.zig`.
- Las fuentes se pueden rasterizar en el PC con Pillow y meterse en el binario como
  arreglos de C (ver `consola/armar.py`). Así la app no necesita FreeType.
- **Cuidado:** PowerShell 5.1 (`Get-Content -Raw`) lee los .c en UTF-8 como ANSI y, al
  guardarlos, duplica la codificación (`Batería` → `BaterÃ­a`). Editar con Python o con
  el editor.

## Pantalla (framebuffer y EPDC)

- `/dev/fb0` en el **PW4**: 1072x1448, 8 bpp, gris, `line_length` 1088, no invertido.
  0 = negro, 255 = blanco.
- Se escribe directo en la memoria del framebuffer (`mmap`), pero la tinta no cambia hasta
  pedir el refresco con el ioctl `MXCFB_SEND_UPDATE` del controlador EPDC.
- **El formato de ese ioctl cambia según el modelo**, y el número del ioctl lleva el tamaño
  de la estructura:

  | Formato | Tamaño | Kindles | ioctl |
  |---|---|---|---|
  | PW2 | 72 bytes | PW2, KV, **PW3** (comprobado) | `0x40482E2E` |
  | Zelda | 88 bytes | Oasis 2/3 | `0x40582E2E` |
  | Rex | 80 bytes | **PW4** (comprobado), KT4 | `0x40502E2E` |

  En el PW4, PW2 y Zelda responden `EINVAL` y solo funciona **Rex**. La app prueba los tres
  en orden y anota en el registro cuál sirvió.
  Las definiciones salen de `koreader/ffi/mxcfb_kindle_h.lua`.
- Ondas: `GC16` (2) con `update_mode` 1 = refresco completo con destello.
  `AUTO` (257) con `update_mode` 0 = parcial, sin destello.
  Para no destellar: un solo GC16 al abrir y AUTO parcial del rectángulo que cambió.
- Muchos refrescos parciales pequeños seguidos (letra por letra, barras animadas) van bien:
  el EPDC los encola.

## Interfaz del Kindle

- Para que la interfaz no pinte encima (firmware 5.x, con upstart), el lanzador hace lo
  mismo que el de KOReader:
  - `lipc-set-prop com.lab126.pillow disableEnablePillow disable`;
  - esconde la barra de estado (`interrogatePillow` … `hideMe()`). Sin esto, el indicador de
    batería aparecía arriba a la derecha;
  - `killall -STOP awesome`.

  Al salir hace lo contrario y abre el inicio
  (`lipc-set-prop com.lab126.appmgrd start app://com.lab126.booklet.home`).
- `preventScreenSaver 1` mientras corre, y 0 al salir.
- Los lanzadores de la biblioteca son scriptlets `.sh` en `/mnt/us/documents`, con
  `# Name:`, `# Icon: data:image/png;base64,...` y `# DontUseFBInk`.

## Entrada (táctil y botones)

- **PW4:** `event0` snvs-powerkey, `event1` bd71827-power, `event2` goodix-ts (táctil).
- El táctil se reconoce porque tiene el eje `ABS_MT_POSITION_X` (`EVIOCGBIT`).
- `EVIOCGRAB` deja el táctil solo para la app: la interfaz pausada no recibe los toques.
  El kernel lo suelta solo si la app se cae.

## Información del sistema

- Modelo: los primeros 6 caracteres de `/proc/usid` (PW4: `G000T6`).
- Firmware: `/etc/prettyversion.txt` («Kindle 5.18.1.1.1 (…)»).
- CPU: `/proc/cpuinfo`, línea «Hardware» (PW4: Freescale i.MX6 SoloLite, 1 núcleo).
- Batería del PW4: `/sys/class/power_supply/bd71827_bat/` (`capacity`, `status` y `temp`
  en °C).
- **Hora:** la musl estática no entiende la zona horaria del Kindle
  (`/etc/localtime` → `/var/local/system/tz`, TZif con pie POSIX) y daba la hora UTC.
  Solución: leer `date +%z` del sistema una vez y sumar el desfase.

## PW3 (comprobado el 2026-12-05)

- **El mismo binario hard-float corre en el PW3**, cuyo firmware 5.16.2.1.1 es soft-float.
  Confirmado: un binario estático con musl no depende del ABI del sistema. Un solo binario
  sirve para PW3 y PW4.
- Refresco: el PW3 usa el formato **PW2** (72 bytes). Rex y Zelda no hacen falta.
- Kernel **3.0.35**, bastante más viejo que el del PW4 (4.1.15). Tres datos cambian:
  - **Memoria:** no existe `MemAvailable` (llegó en el kernel 3.14). Con solo `MemFree`
    marcaba 96 % de uso. Lo correcto es `MemFree + Buffers + Cached` (53 %).
  - **CPU:** la línea «Hardware» dice `Freescale i.MX 6SoloLite based Wario Board`
    («Wario» es el nombre interno de la placa). Se corta en « based».
  - **Batería:** `/sys/class/power_supply/max77696-battery/`. Su `temp` da **98**:
    son °F (≈ 36 °C), no °C como en el PW4.
- Entrada: `event0` max77696-onkey (botón de encendido), `event1` cyttsp4_mt (táctil).
- Pantalla igual a la del PW4: 1072x1448, 8 bpp, paso 1088, no invertida.
- Modelo: `/proc/usid` empieza por `G090G1`.
- El SSH del PW3 lo da el plugin de KOReader (puerto 2222), así que solo hay SSH con
  KOReader abierto.

## Correr encima de otra app

- La app guarda una copia del framebuffer al abrir y la devuelve al cerrar (con un
  refresco completo). Comprobado en el PW3: reapareció tal cual la pantalla de KOReader.
- Si KOReader sigue vivo debajo, **pinta su barra de estado** (hora y batería) encima de
  la app cada vez que cambia el minuto. Desde el lanzador de la biblioteca no pasa: ahí no
  hay KOReader. Para convivir con él habría que pausarlo (`SIGSTOP`) mientras corre la app.

## K4 (comprobado el 2026-12-05)

- **El mismo binario corre en el K4**, con firmware 4.1.4 y kernel **2.6.31**
  (2013). musl estática funciona hasta en un kernel así de viejo. CPU i.MX50 (Cortex-A8,
  con `vfpv3` y `neon`), así que el binario hard-float sirve.
- **Ya no es el EPDC moderno:** el K4 usa el controlador viejo **einkfb**, el mismo del K3.
  - Se reconoce por el nombre del framebuffer: `fb_fix_screeninfo.id` = `eink_fb`. El del
    PW3/PW4 es `mxc_epdc_fb`.
  - Refresco: `ioctl(fd, FBIO_EINK_UPDATE_DISPLAY_AREA /* 0x46dd */, &area)` con
    `struct update_area_t { int x1, y1, x2, y2; int which_fx; uint8_t *buffer; }`.
    `which_fx` 0 = parcial, 1 = completo. Ojo: usa x2/y2 (esquinas), no ancho/alto.
  - Sacado de `koreader-legacy/ffi/einkfb_h.lua` y `framebuffer_einkfb.lua`.
- **Framebuffer invertido:** 0 = blanco, 255 = negro. La app invierte cada color al
  escribirlo, y la captura (`dd if=/dev/fb0 bs=600 count=800`) también hay que invertirla.
- Pantalla 600x800, 8 bpp, paso 600. El diseño se escala con `E(v) = v * ancho / 1072`, y
  la app usa fuentes de 17 y 29 px (en vez de 30 y 52) cuando el ancho es menor de 800.
- **Interfaz del Kindle:** en 4.x es `cvm` (Java). No hay pillow ni awesome. Basta con
  `killall -STOP cvm` y, al salir, `-CONT`. La app ya devolvió la pantalla, así que no
  hace falta repintar nada.
- **Lanzador:** el K4 no tiene scriptlets en la biblioteca; se lanza desde KUAL
  (`extensions/consola/config.xml` + `menu.json`).
- Entrada, todo botones: `event0` tequila-keypad (teclado), `event1` fiveway (la cruceta),
  `event2` volume (los botones de pasar página). Para salir, cualquier tecla.
- Datos:
  - Modelo `/proc/usid` = `B00E15…`.
  - «Hardware» = `Amazon.com MX50 YOSHI Board` (Yoshi es la placa).
  - Batería en `/sys/devices/system/yoshi_battery/yoshi_battery0/`: `battery_capacity` trae
    el «%» pegado («83%»); `battery_temperature` va en **°F** (95 → 35 °C).
  - Carga del USB en `/sys/devices/platform/fsl-usb2-udc/charging`.
  - No tiene `MemAvailable` (kernel < 3.14).
- **Busybox 1.7.2 (2019, muy recortado):** no tiene `grep -E`, `head -c` ni `nohup`. Hay que
  usar `grep -e A -e B` y `head -n`. Sí tiene `usleep` y `date +%z`.
- Por SSH, un proceso lanzado en segundo plano sin `nohup` sobrevive al cierre de la sesión
  si se lanza dentro de la misma orden (`cmd & sleep …`).

## La barra de estado del firmware 5.x (comprobado en PW3 y PW4)

- Aun con pillow desactivado y awesome pausado, **la hora y la batería volvían a aparecer
  arriba cada vez que cambiaba el minuto**.
- Culpable: **`JunoStatusBarDriver`** (`/app/bin/JunoStatusBarDriver`, servicio lipc
  `com.lab126.gtkstatusbar`). Es un programa de X aparte, con su propia ventana
  («JunoStatusBarDriver», 1072x101 arriba), y pinta solo a través de Xorg, sin pasar por el
  gestor de ventanas. Así que pausar awesome no lo detiene.
- Se encontró con `DISPLAY=:0 xwininfo -root -tree` (el Kindle trae `xwininfo`). Esa orden
  lista todas las ventanas de la interfaz: KPPMainApp (biblioteca), webreader, mesquite,
  kfxreader, blanket (salvapantallas)…
- Solución: `killall -STOP JunoStatusBarDriver` mientras corre la app y `-CONT` al salir.
  Comprobado pasado el minuto: cabecera limpia en los dos.
- `ps` de busybox no siempre muestra estos procesos por nombre. Recorrer
  `/proc/*/comm` sí los encuentra (comm corta el nombre a 15 caracteres:
  «JunoStatusBarDr»). `pidof JunoStatusBarDriver` funciona.
- **`cvm` también existe en firmware 5.x**: ahí es el lector de libros (Java). Solo se debe
  pausar en el K4, donde es toda la interfaz. El lanzador decide así: si hay awesome, es
  5.x y se pausan awesome y JunoStatusBarDriver; si no, es 4.x y se pausa cvm.
- PW3 tiene además `pillowd`. En el PW3, el dropbear del plugin SSH de KOReader **sigue
  vivo después de cerrar KOReader**, así que el SSH aguanta.

## Resumen: un binario, tres Kindles

| | K4 | PW3 | PW4 |
|---|---|---|---|
| Firmware | 4.1.4 | 5.16.2.1.1 (soft-float) | 5.18.1.1.1 (hard-float) |
| Kernel | 2.6.31 | 3.0.35 | 4.1.15 |
| Pantalla | 600x800 invertida | 1072x1448 | 1072x1448 |
| Refresco | einkfb | EPDC formato PW2 | EPDC formato Rex |
| Interfaz a pausar | cvm | pillow, awesome y JunoStatusBarDriver | pillow, awesome y JunoStatusBarDriver |
| Lanzador | KUAL | biblioteca (.sh) | biblioteca (.sh) |
| Entrada | botones | táctil cyttsp4_mt | táctil goodix-ts |
| Temperatura batería | °F | °F | °C |

## Fase 1: administrador de tareas (comprobado en PW3 y PW4, 2026-12-05)

La consola ahora tiene tres pantallas: **Resumen**, **Procesos** (lista viva, ordenada por
CPU, memoria o nombre, agrupada por categoría, con o sin hilos del núcleo) y el **detalle**
de un proceso (padre, hijos, usuario, archivos abiertos, puertos que escucha, orden
completa). Todo es de solo lectura. El K4 queda para después: no tiene táctil y la
fase 1 se maneja tocando.

### Cómo se leen los procesos

- Todo sale de `/proc`: `/proc/PID/stat` (estado, padre, tiempos, hilos, memoria),
  `cmdline`, `status` (usuario) y `fd/` (archivos abiertos).
- En `stat` el nombre va entre paréntesis y **puede llevar espacios**: hay que buscar el
  **último** `)` y leer el resto desde ahí.
- El **% de CPU** es la diferencia de ticks del proceso entre dos muestras dividida
  entre la diferencia de ticks totales de `/proc/stat`. Kindle usa HZ = 100.
- Un **hilo del núcleo** tiene `cmdline` vacía. Se muestra como `[nombre]`. Son unos 50
  en el PW3 y 70 en el PW4; por defecto quedan ocultos.
- `comm` está cortado a **15 caracteres** (`KindleContentDo...`). Para buscar en el
  diccionario se compara también por esos 15 primeros, y el nombre que se muestra sale
  de `cmdline`.
- Los **puertos que escucha** un proceso: los enlaces `socket:[inodo]` de `/proc/PID/fd`
  se cruzan con los inodos de `/proc/net/tcp`, `tcp6` (estado `0A` = escuchando), `udp` y
  `udp6` (estado `07`). Así se vio que `cvm` escucha en tcp 9101 y 12606.
- Muchos servicios de Amazon cuelgan de un `sh` que lanzó **upstart** (`sh (upstart)`).
  `cvm` es hijo de `sh: framework`.
- El usuario de casi toda la interfaz es **framework (9000)**, no root.
- `awesome` y `JunoStatusBarDriver` aparecen con estado **P** (pausado, `T` en `stat`): es
  el lanzador, que los detiene mientras corre la consola.

### Procesos encontrados

En el PW4 hay **93 procesos** (+70 del núcleo); en el PW3 hay 67 (+51). Lo que más
memoria usa: `cvm` (102 MB en el PW4, 135 MB en el PW3), `KPPMainApp` (50 MB),
`webreader`, `mesquite` y `kfxreader` (15–18 MB cada uno).

Identificados en esta prueba y ya añadidos al diccionario (`consola/procesos.h`):
`kfxview`, `KindleContentDownloadManager`, `whisperstore`, `scanner`, `logmgr`, `getty`,
`otaupd` y `otav3` (solo en el PW3). Los que llevan «(probable)» en su descripción
aún no están confirmados.

**Siguen sin identificar** (aparecen en el grupo «Desconocidos», para investigarlos):

| Proceso | Dónde | Memoria | Notas |
|---|---|---|---|
| `kb` | PW3, PW4 | 6–7 MB | ¿teclado en pantalla? |
| `minerva_service`, `minervad` | PW4 | 4.5 + 2 MB | |
| `rcm` | PW3, PW4 | 4 MB | |
| `cmd` | PW4 | 3 MB | |
| `dpmd` | PW3, PW4 | 3 MB | |
| `pmond` | PW3, PW4 | 3 MB | |
| `phd` | PW3, PW4 | 2.6–3.7 MB | |
| `demd` | PW3, PW4 | 2.2 MB | |
| `perfd` | PW3, PW4 | 1.1–1.5 MB | ¿métricas de rendimiento? |
| `ace_messaging_service`, `ace_eventmgr`, `acedropboxd` | PW4 | 2–2.6 MB | parecen de la misma familia |
| `junoACSHelperd` | PW4 | 2.4 MB | Juno es la interfaz de 5.x |
| `dmld` | PW3 | 4.5 MB | |

### Batería y consumo

- El consumo sale de `current_avg` (o `current_now`) y lo que queda, de `charge_now`.
- **Unidades distintas**: el PW4 (`bd71827`) da µA y µAh; el PW3 (`max77696`) da mA y mAh.
  La consola divide entre 1000 si la carga pasa de 20000.
- Lecturas con la consola abierta y la Wi-Fi encendida: PW4 **36–51 mA** (unas 21–30 h
  restantes); PW3 **31 mA** con 33 % (unas 16 h).

### Pruebas por SSH: inyectar toques

- Escribir `struct input_event` en `/dev/input/eventN` hace que el kernel **inyecte**
  el evento como si viniera del táctil, y se lo entrega **a quien tenga el táctil
  acaparado** (`EVIOCGRAB`). Así se probó toda la interfaz sin tocar el Kindle:
  `consola/pruebas/tocar.c` (`tocar X Y`).
- Con **musl**, `struct input_event` sigue midiendo 16 bytes en ARM de 32 bits, pero
  **no tiene el campo `time`**: son `input_event_sec` y `input_event_usec` (por el `time_t`
  de 64 bits). Basta dejarlo en cero: el kernel pone su hora.
- Los toques que llegan **durante la animación de arranque se descartan** a propósito
  (para que el toque que abrió la app no cuente). Al probar por SSH hay que esperar a
  que termine.
- Las propias órdenes de prueba (`sh`, `tocar`) aparecen y desaparecen en «Nuestras
  apps» y mueven la lista una fila; un toque calculado desde una captura anterior puede
  caer en la fila de al lado. Con el dedo no pasa: cada fila registra su botón al
  dibujarse.
- Si se reabre la consola **justo** al cerrarla, la pantalla de inicio de Amazon (que el
  lanzador acaba de pedir) puede pintar encima. No pasa en uso normal.

### Detalles de la interfaz

- **Ordenar por CPU** con la precisión que se ve (0.1 %): si se compara el valor exacto,
  procesos que muestran «0.0» cambian de orden en cada muestra y saltan de página.
- Con grupos, la columna de categoría sobraba (ya está en la cabecera del grupo):
  ahora muestra el **PID**.
- La lista solo redibuja las filas que cambian (cada fila guarda una «firma» de su
  texto), así que actualizarla cada 2 s no hace destellos.
- La consola misma usó **1.5 % de CPU** en el PW4 y **13 %** en el PW3 (un núcleo), medido
  justo después de cambiar de página.

### Tema claro u oscuro

- Botón «Claro» / «Oscuro» arriba a la derecha en las tres pantallas. La elección se
  guarda en `/mnt/us/consola/tema.txt` y se recuerda al volver a abrir.
- No hizo falta cambiar ningún color: todo se dibuja con `rect` y `glifo`, que ya
  invertían el píxel para el framebuffer invertido del K4. El tema claro es una
  inversión más (`INV ^ claro`). Los grises se invierten también: las cabeceras de
  grupo quedan gris claro con letra negra.
- El dibujo del Kindle del Resumen no se invierte: en tema claro queda un Kindle
  oscuro con la página blanca.
- Los 16 cuadros de la escala de grises llevan ahora un marco fino: sin él, el cuadro
  del mismo color que el fondo no se veía (el negro en tema oscuro, el blanco en claro).

### El kernel no repite valores del táctil

- El kernel **descarta un evento ABS cuyo valor es igual al último** que registró para
  ese eje. Si el último toque antes de abrir la app fue en Y = 1396 y el primero dentro
  de la app también, la Y **no llega**: la app la tenía en 0 y el toque «caía» fuera de
  todos los botones.
- Arreglo: al abrir el táctil, leer la posición actual con `EVIOCGABS` (campo `value`) y
  empezar desde ahí. `tocar` además manda primero la posición desplazada un punto, para
  que la buena siempre llegue.
- Así se explicaban los toques de prueba «perdidos» al arrancar: no era solo la animación.

### Cuidado: el firmware vuelca la memoria de la pantalla de inicio (PW4)

- Al cerrar la consola, el lanzador pide la pantalla de inicio. Si se **vuelve a abrir a
  los pocos segundos**, se pausa `awesome` mientras `KPPMainApp` todavía se está
  dibujando. El firmware lo dio por colgado: `gdb` se enganchó a él (estado
  `t (tracing stop)`) y escribió un volcado de **400 MB** en
  `/mnt/us/KPPMainAppV2_PID_…core` (primero como `.part`). Después lo reinició (PID nuevo).
- Mientras tanto, `fsp` y varios `kworker` llevaron la CPU al 100 % y la consola tardó
  en responder.
- En uso normal (abrir la app desde la biblioteca ya quieta) no ha pasado. Al probar,
  conviene **esperar unos segundos entre cerrar y volver a abrir**, y revisar si quedan
  archivos `.core` en `/mnt/us`.
- Posible mejora del lanzador: antes de pausar, esperar a que la interfaz de Amazon
  esté quieta.

## Fase 2: pausar, reanudar y terminar procesos (escrita el 2026-12-06, SIN PROBAR)

Escrita sin los Kindles a mano (no estaban en red). Compila sin avisos, pero falta
probarla en el PW3 y el PW4.

### Qué hace

- En el detalle de cada proceso hay dos botones sobre las pestañas: **Pausar /
  Reanudar** (`SIGSTOP` / `SIGCONT`) y **Terminar** (`SIGTERM`). Si 3 s después de
  terminar el proceso sigue vivo, el botón pasa a **Forzar cierre** (`SIGKILL`).
- Debajo de los datos, una línea dice el resultado («Pausado…», «Se cerró.», «No se pudo:
  sin permiso.»).
- **Tres niveles** (`proteccion()` en `consola.c`):
  - **Protegido** (sin botones; se muestra el motivo): init, los hilos del núcleo, la
    propia consola y quien la abrió (`consola.sh` y sus padres), Xorg, `awesome` y
    `JunoStatusBarDriver` (los pausa el lanzador), `lipc-daemon`, `dbus-daemon`,
    `udevd`, `fsp` (sirve /mnt/us), `volumd` y `powerd`.
  - **Delicado** (todo pide confirmación con un «Cuidado: …»): interfaz y lector de
    Amazon, servicios de Amazon, red y Bluetooth, SSH, sistema y desconocidos.
  - **Libre**: nuestras apps y el audio. Pausar y reanudar van directos; terminar
    siempre pide confirmación.
- **Nada queda congelado**: lo que se pausó desde la consola se reanuda solo al salir
  (también si se cierra por 10 min sin tocar). Se compara el `starttime` de
  `/proc/PID/stat` para no despertar a otro proceso que haya heredado el PID.
- Un proceso **pausado no atiende `SIGTERM`** hasta que sigue: al terminarlo se le
  manda también `SIGCONT`.
- El cuadro de confirmación guarda la franja de pantalla que tapa (y los botones) y la
  devuelve al cancelar: solo se refresca esa franja. Mientras está abierto no se
  actualiza nada debajo.
- Por lo visto en la fase 1 (el volcado de 400 MB de `KPPMainApp`), la advertencia de la
  interfaz y del lector de Amazon avisa que detenerlos puede hacer que el firmware
  vuelque su memoria a /mnt/us.

### Encima de un documento abierto (PW4, 2026-12-06)

- Con un documento abierto en el lector web de Amazon (`webreader`), al abrir la consola
  por SSH el lector **siguió pintando su página encima**: solo se veían las gráficas y la
  hora de la consola. El lanzador pausa `awesome` y la barra, pero `webreader` dibuja por
  su cuenta a través de X. Los toques sí iban a la consola, que tiene el táctil acaparado.
- Desde la biblioteca esto no pasa, porque no hay documento abierto. Si se quiere abrir
  la consola encima de un libro, habría que pausar también el lector activo
  (`webreader`, `kfxreader`, `cvm`) y reanudarlo al salir.

### Pruebas pendientes (PW4, luego PW3)

1. Abrir el detalle de `consola`, `fsp`, `Xorg`, `awesome`: deben salir «Protegido» y
   su motivo, sin botones.
2. Lanzar un proceso de prueba por SSH (`sleep 9999 &`): Pausar (debe pedir
   confirmación, es «Sistema»), ver estado «pausado», Reanudar, Terminar.
3. Pausar `sleep`, salir con «Salir» y comprobar por SSH que sigue en `S`, no en `T`, y
   que `consola.log` dice «reanudado al salir».
4. Un proceso que ignore `SIGTERM` (`sh -c 'trap "" TERM; sleep 9999'`): Terminar, esperar
   3 s, que aparezca «Forzar cierre» y que funcione.
5. Cancelar el cuadro de confirmación: la pantalla debe quedar igual, sin destello.
6. Revisar que no aparezcan archivos `.core` en /mnt/us.

## Pendiente de comprobar

- **K3** (ARMv6, firmware 3.x): queda para cuando haya un K3 nuevo disponible (el
  anterior se lo quedó el cliente). Lo que ya se sabe para esa prueba:
  - Necesita otro binario: el de ARMv7 no corre en ARMv6. Para el K3 sirve, por ejemplo,
    `-target arm-linux-musleabi -mcpu=arm1136jf_s -static` (ya compiló un «hola» así).
  - Usa einkfb como el K4, así que el refresco debería funcionar igual. Falta confirmar
    si su framebuffer también va invertido y cuál es su resolución (600x800).
  - Hay que revisar qué interfaz pausar (firmware 3.x) y si hay KUAL.

## kapd: el servicio de audio de KAP (PW4, 2026-12-08)

`nativo/kapd/kapd.c` → `pw4/kap/bin/kapd` (87 KB, estático, `python nativo/kapd/armar.py`). Lleva
la música sin interfaz: cola, aleatorio, repetir, temporizador, radio y la última canción. Se
controla por un socket Unix (`/var/tmp/kapd.sock`, una orden por línea; `kapd -c status`).

- **Memoria en el PW4: 96 KB de RSS** en reposo. Solo tiene abierto su socket.
- **Un daemon que arranca KOReader hereda sus descriptores**, entre ellos la pantalla táctil, que
  KOReader tiene agarrada (EVIOCGRAB). El agarre es de la descripción de archivo abierta, no del
  proceso: si el hijo la conserva, el Kindle se queda sin toques al cerrar KOReader. `kapd -d`
  cierra todos los descriptores ≥ 3. (Los `kap-play.sh &` del motor viejo también la heredaban.)
- **Las conexiones aceptadas deben ser CLOEXEC** (`accept4(…, SOCK_CLOEXEC)`): si no, el
  reproductor lanzado mientras se atiende una orden hereda la conexión y el cliente espera hasta
  que la canción termina.
- Pruebas sin sonido en el propio Kindle: `nativo/kapd/pruebas/prueba.sh` con decodificadores
  falsos y `KAPD_TMP`/`KAPD_SIN_LIPC=1`, para no tocar los archivos de la KAP que esté sonando
  (comparten `/var/tmp/kap.vol` y `/var/tmp/kap.gst`). 26/26 (ver abajo).
- `liblipc.so` del PW4 exporta `LipcOpen`, `LipcRegisterStringProperty`, `LipcSetEventCallback`…:
  registrar un servicio LIPC propio parece posible; sin probar (firmas sin documentar, y D-Bus
  podría no permitir un nombre nuevo).

### Música con la pantalla apagada (PW4 5.18, 2026-12-08)

- **`preventScreenSaver=1` también bloquea el botón de encendido:** powerd escribe «Prevent screen
  saver set. Ignoring power button». kapd ya no lo usa.
- **Ciclo de powerd:** botón (`goingToScreenSaver 2`) o 15 min sin tocar (`goingToScreenSaver 3`)
  → *Screen Saver* 60 s (T2, `kdb get system/daemon/powerd/t2_timeout`) → `readyToSuspend` →
  suspensión. En la suspensión real se corta el Bluetooth (y el Wi-Fi); al despertar btfd **no**
  reconecta los auriculares.
- **Cómo lo hace Amazon:** playermgr (`/usr/bin/playermgr`) escucha `readyToSuspend` y, si suena,
  pone `lipc-set-prop com.lab126.powerd deferSuspend <s>`; si no suena: «Not deferring suspend».
  powerd vuelve a avisar `readyToSuspend` al acabarse el plazo, y hay que contestar cada vez.
  kapd hace lo mismo con `deferSuspend 60`: verificado con el parlante, más de 20 min sonando con
  la pantalla apagada y el Bluetooth conectado.
- `deferSuspend` dentro de *Screen Saver* no alarga nada (solo vale en `readyToSuspend`).
  `no_suspend` (kdb, solo lectura en `/etc/kdb.src`) evitaría T2, pero para todo el Kindle: descartado.
- **Sonido atascado:** sin salida Bluetooth, gst espera en `poll` y kap-mp3dec en `pipe_wait`; la
  canción no termina nunca. kapd mira el tiempo de CPU del decodificador (`/proc/<pid>/stat`; el
  PW4 no tiene `/proc/<pid>/io`) y, si no avanza en 12 s, pausa donde se paró. Un script de shell
  se llama «sh» en `/proc/<pid>/stat`, así que kapd busca el hijo del script que no es gst-launch.
- Pruebas: `KAPD_EVENTOS` (orden que da los eventos de powerd, p. ej. `tail -f`) y `KAPD_APLAZAR`
  (orden en vez de `deferSuspend`). 26/26.

### Botones de los auriculares o el parlante (AVRCP, PW4, 2026-12-08)

- bsa_server recibe los botones (`avct_l2c_data_ind_cback` en `/var/log/bsa_server_log`) y btfd
  los publica como evento LIPC **`BTavrcpCommand <n>`** de `com.lab126.btfd`. Medido con un
  parlante: **0 pausa, 1 reproducir, 3 siguiente, 4 anterior** (2 sería detener; el resto, sin ver).
- El parlante lleva su propio estado y manda «pausa» o «reproducir» según lo que cree: kapd los
  obedece sin alternar, así no se desacompasan.
- kapd escucha powerd y btfd con una sola orden (`lipc-wait-event … & exec lipc-wait-event …`)
  en su propio grupo de procesos; si muere, cierra el grupo y lo relanza a los 10 s.
- `lipc-set-prop com.lab126.btfd logLevel all` (transitorio; volver a `info`) muestra el detalle
  de btfd. `BTplaybackData`/`BTmetadata` (hashes) no se pueden leer desde fuera.
- Ojo al instalar con KAP abierta: KAP vuelve a lanzar kapd en cuanto se cierra; hay que poner el
  binario nuevo **antes** de `kapd -c quit`.
- Verificado por el usuario: los botones del parlante manejan la música. Pruebas 34/34.

## La barra invisible de pillow que bloquea los toques (PW4 5.18, 2026-12-08)

- Síntoma: el inicio del Kindle no responde a ningún toque; queda una raya vertical y restos de un arrastre.
  En /var/log/messages cada toque dice `tapHandledByWinMgr ... reason=tapOffModal, modal=...PILLOW:media-player-bar`.
- Es la barra del reproductor de Amazon (pillow, media_player_bar.html). Sus imágenes no existen en este firmware:
  la ventana queda de 1x170 px (`DISPLAY=:0 xwininfo -root -children | grep media`), pero es modal y se traga todo.
- `interrogatePillow` con `MediaPlayerBar.destroy()` o `nativeBridge.dismissMe()` (con «media_player_bar» o
  «media-player-bar») no la cierra. Lo que sirvió: `restart pillow` (no cambia archivos; vuelve en segundos).
- Quién la abrió: sin confirmar. Antes, kapd se había quedado en error con un archivo que no era MP3 (M4A «ftyp dash»
  con nombre .mp3) sin mandar `playermgrPlaybackStopped`: el Kindle creía que seguía sonando. kapd ahora salta esos
  archivos y avisa «Stopped» al fallar. Si vuelve a pasar, mirar el registro alrededor de cuándo aparece la barra.

## KAP en el menú desplegable del Kindle: kap-menu (PW4 5.18.1, 2026-12-08)

`nativo/kapmenu/kapmenu.c` → `pw4/kap/bin/kap-menu` (530 KB, estático; `python -X utf8
nativo/kapmenu/armar.py`, que genera `letras.h` con Noto Sans 24/30 px). Envoltorio
`pw4/kap/kap-menu.sh`; lo lanza kapd al arrancar. Verificado por el usuario: aparece al abrir el
menú, los iconos y KAP responden, el modo oscuro se ve bien y arranca solo tras reiniciar.

Diseño (maqueta «C», elegida por el usuario): los 5 iconos del menú en **una sola fila** y, en el
espacio que liberan, KAP: canción, n/N, progreso con tiempos, ⏮ ⏯ ⏭ y volumen. La zona propia
va de y=150 a y=690 (1072 de ancho); el resto (brillo, volumen del lector, flecha) es de Amazon.

### El menú no se puede modificar: se pinta encima

- En el firmware 5.18.1 el menú desplegable es la ventana `QuickSettingsWindow` de **KPPMainApp**
  (React Native compilado a Hermes: `/app/KPPMainApp/js/KPPMainApp.js.hbc`, 1072×1328). No es
  editable. El `quick_actions.html` de pillow ya no se usa.
- **Abrir y cerrar se ven en `/var/log/messages`:** `Starting Task: 'onQuickSettingsOpen` y
  `…Close`. kap-menu sigue el registro con inotify (sin sondear: en reposo no gasta nada).
- **El registro rota:** syslog-ng lo renombra a `messages.0` y crea otro; el descriptor abierto y la
  vigilancia de inotify se quedan en el viejo (`/proc/<pid>/fd` → `messages.0 (deleted)`) y el menú
  deja de detectarse. Arreglo: comparar el inodo de la ruta con el del archivo abierto (con `poll`
  de 2 s como tope) y reabrir desde el principio.
- `lipc-wait-event` hacia una tubería pierde lo escrito si se lo mata por tiempo (va con búfer).
- ¿Visible de verdad? `DISPLAY=:0 xwininfo -root -children` → `QuickSettingsWindow … IsViewable`.

### Toques: comerlos y reenviarlos (winmgr)

- `lipc-set-prop com.lab126.winmgr eatTapMode 1`: winmgr se **come** los toques reales; así el menú
  no reacciona a lo que se toca en la zona de KAP. kap-menu lee el táctil (evdev) **sin**
  `EVIOCGRAB` y decide.
- `lipc-set-prop com.lab126.winmgr fakeTap -s "1:x:y:1"` (apoyar) y `"1:x:y:0"` (soltar)
  **inyecta** un toque. Solo funciona en eatTapMode o en modo ASR (`/etc/xdg/awesome/
  lab126_eat_tap_mode.lua`). Los toques fuera de la zona de KAP se reenvían tal cual (brillo,
  volumen del lector, fuera del menú); deslizar hacia arriba = toque en la flecha (536,1262).
- **eatTapMode 0 siempre al salir:** si queda en 1, el Kindle no responde a ningún toque.
  `kap-menu.sh` lo pone en 0 pase lo que pase (salida, caída, `kill`), y `instalar.sh` también.
  `lipc-get-prop … eatTapMode` no existe (solo escritura).

### Los iconos: propios, con el estado por LIPC

- Copiar los iconos de Amazon a su nueva posición fallaba: el menú los repinta (al tocarlos, al
  cambiar de estado, con el modo oscuro) y la copia quedaba a medias. kap-menu **los dibuja él**
  y lee el estado:
  - Modo avión: `lipc-get-prop com.lab126.cmd wirelessEnable` (1 = avión apagado).
  - Bluetooth: `com.lab126.btfd BTstate` (2 = conectado) y `BTconnectedDevName` (se muestra el
    nombre del parlante como etiqueta).
  - Modo oscuro: `com.lab126.winmgr epdcMode` = `Y8INV`.
- Un toque en un icono se reenvía (fakeTap) al **icono original**, centrado en (184,245),
  (536,245), (888,245), (360,472) o (712,472). Amazon hace la acción y marca el icono pulsado
  debajo de la zona de KAP; kap-menu lo nota y repinta (mira cada 60 ms durante 4 s).
- **Configuración**, en cambio, la hace kap-menu (el reenvío dejaba ver el icono original un
  instante): cerrar el menú (toque en la flecha) y `lipc-set-prop com.lab126.appmgrd start
  app://com.lab126.booklet.settings`. Sin cerrar antes el menú, los ajustes se abren detrás.
- **Modo oscuro del PW4:** lo invierte el controlador de la pantalla (EPDC), no la imagen. El
  framebuffer sigue claro y lo propio se invierte solo, igual que el menú.

### Pintar encima sin que se mezcle

- **Lienzo en memoria:** todo se dibuja en una copia y se pasa a la pantalla solo al refrescar.
  Si se dibuja directo sobre `/dev/fb0` mientras KPPMainApp aún pinta su menú (llega ~0,3 s tarde
  a veces), los dos se mezclan y, peor, lo de Amazon queda guardado como «lo nuestro».
- **Repintados de Amazon:** cada 250 ms se compara la pantalla con el lienzo en la zona de KAP; si
  algo cambió, se recompone todo (iconos + KAP).
- **¿Sigue el menú en pantalla?** Antes de pintar se mira su raya separadora (fila 695, gris 221
  de lado a lado). Sin ella (aviso de batería baja, salvapantallas, otra app) no se pinta: una vez
  kap-menu pintó su zona encima del aviso de «Batería baja» porque creía que el menú seguía abierto.
- **Gris casi blanco = gris:** marcar lo propio con 254 (y 1 en vez de 0) se ve sombreado en la
  pantalla; el usuario lo notó enseguida. Usar solo 255 y 0 puros donde va blanco o negro.
- Rapidez: pintar con el último estado conocido de los iconos (leerlos son 4 `lipc-get-prop`,
  ~300 ms) y corregir después; espera inicial de 200 ms. Resultado: ~300 ms tras el aviso.
- Botones de KAP: al tocarlos se dibujan **invertidos al instante** con refresco DU (waveform 1,
  el más rápido) y, ~0,3 s después, con el estado nuevo (AUTO). El volumen se mueve antes de que
  kapd conteste. Antes no se notaba el toque (el usuario lo pidió).
- Refrescos: GC16 parcial al componer (sin destello), AUTO para lo que cambia cada segundo.

### Herramientas para probar sin tocar la pantalla

- `KAPMENU_VOLCAR=salida.raw kap-menu captura.raw`: compone sobre una captura del menú (1088×1448,
  8 bits) y la escribe, sin tocar la pantalla. Captura: `dd if=/dev/fb0 bs=1088 count=1448`.
- Registro: `/var/tmp/kap-menu.log` («pintado N ms tras el aviso», «el menú repintó N px»…).
- Detener: `kill $(cat /var/tmp/kap-menu.pid)`. kapd lo vuelve a lanzar solo al reiniciarse.

## KAP: instalación y arranque (PW4 5.18.1, 2026-12-09)

- **Arranque:** `/etc/upstart/kapd.conf` (`start on started lab126_gui`, `task`) copia
  `bin/kapd` a `/var/tmp/kapd.bin` y lo lanza; kapd lanza `kap-menu.sh`. Correr desde `/var/tmp`
  deja libre `/mnt/us` para el modo USB. Probado con reinicios reales.
- La raíz (`/`) está en solo lectura: `mntroot rw` antes de tocar `/etc/upstart` y `mntroot ro`
  después. Es el **único** cambio fuera de `/mnt/us`.
- `pw4/kap/instalar.sh` (en el Kindle: `sh /mnt/us/kap/instalar.sh [--revisar | --quitar]`) o el
  lanzador «KAP Installer» de la biblioteca. Guía completa en `pw4/INSTALAR.md`; paquete con
  `python -X utf8 pw4/empaquetar.py`.
- En `/proc/<pid>/stat` y para `pidof`, el kapd en marcha se llama `kapd.bin` y kap-menu
  `kap-menu.bin` (las copias de `/var/tmp`).
- Probado en el PW4 (2026-12-09): instalar, «KAP Installer» desde la biblioteca, `--quitar` y
  reinstalar. `--quitar` informa «kap-menu detenido» y «kapd detenido» (o error si siguen).
- Instalación desde cero con el paquete (2026-12-09): `/mnt/us/kap` apartada, zip copiado por USB,
  «KAP Installer» → 0 avisos, 37 archivos idénticos al paquete; tras reiniciar, kapd y kap-menu
  arrancan solos y cargan la última canción en pausa; el Kindle reconecta solo el parlante.
  Lo que el paquete no trae (se crea en el Kindle): `kapd.estado` (última canción, volumen…) y los
  ajustes de la app (`settings.reader.lua`, `settings/`, `defaults.custom.lua`): al reemplazar la
  carpeta, copiarlos de la vieja con kapd detenido.
- **KAP mini retirado (2026-12-09):** kap-menu en el menú desplegable lo reemplaza. Se quitó del
  proyecto, del paquete, de la guía y del Kindle; copia solo en `archivo/kapmini-2026-12-09.zip`.
  `nativo/kapmenu/armar.py` ya genera sus letras por su cuenta (mismo `letras.h`, mismo binario).

## KPPMainApp se cuelga y deja un «crash» en documents (PW4 5.18.1, 2026-12-09)

- Síntoma: la pantalla de inicio deja de responder, se recarga sola y aparecen en
  `/mnt/us/documents` `KPPMainAppV2_<pid>_..._crash_<fecha>.tgz`, `.txt` (resumen HTML) y `.sdr`.
- Cadena en `/var/log/messages` (rotado en `/var/local/log/messages_*.gz`): un toque → winmgr
  «Request with timestamp timed out; client_pid = <KPPMainApp>» → 10 s después
  `handle_freeze UI FREEZE DETECTED` → `dump-stack` (gdb, ~2 min, carga 7–11, SSH lento) →
  `init: kppmainapp main process (<pid>) killed by ALRM signal` → respawn y
  `KPPMainAppCrashRecovery`. El «signal 6» del resumen es el volcado, no la causa.
- El hilo principal estaba ocioso en `poll` (gtk_main) en el volcado: el bloqueo está en otro
  hilo de Amazon (JS/Hermes o LIPC); KPPMainApp tiene ~64 conexiones LIPC abiertas («Having high
  DBUS connections»).
- **No es KAP:** el 2026-12-05, antes de existir kap-menu, pasó lo mismo (mismo `killed by ALRM`).
  El 2026-12-09 el menú desplegable estaba cerrado (kap-menu sin actividad desde 07:09) y kap-menu
  usaba 0,6 % de CPU; kapd ~3,8 % reproduciendo. Ocurrió poco después de despertar de suspensión.
- Registros guardados en `pw4/diagnostico/crash-2026-12-09/`. Los archivos de documents se pueden
  borrar (son solo informes para Amazon).

## KAP no suena sin Bluetooth (PW4 5.18.1, 2026-12-09)

- El PW4 no tiene parlante: sin aparato Bluetooth el sonido no sale a ningún lado (antes kapd
  «sonaba» hasta que a los 12 s notaba el decodificador atascado).
- btfd: `lipc-get-prop com.lab126.btfd BTstate` → 0 apagado, 1 encendido sin aparato, 2
  conectado. Eventos (`lipc-wait-event -m com.lab126.btfd`): `BTstateChanged <n>` (llega con un
  espacio al final: «BTstateChanged 0 ») y `btavDisconnected`. Medido apagando y encendiendo los
  auriculares: 0 → 1 → 2. `BTconnectedDevName` da lipcErrOperationNotAllowed sin aparato.
- kapd: todo sonido pasa por `lanzar()`; antes pregunta `BTstate` (un `lipc-get-prop`, por si se
  perdió un evento). Sin aparato devuelve -1: queda **elegida y en pausa** (posición guardada),
  `error` = «Conecta auriculares Bluetooth para reproducir música.» y `status` lleva `bt 0`. Con
  `BTstateChanged` < 2 o `btavDisconnected` sonando: pausa al momento con el aviso; con 2 se quita
  el aviso y sigue en pausa (no arranca solo). Pruebas: `KAPD_BT=<n>` de partida y eventos falsos.
- kap-menu: con `bt 0` y sin sonar, el aviso va centrado en lugar de la barra de progreso.
- App (kap_musica.lua): aviso InfoMessage (4 s) si una orden que pide sonido (play, toggle, next,
  prev, station) deja kapd sin sonar con `bt 0`, o si el latido ve que se cortó sonando.
- Verificado por el usuario con los auriculares (apagar sonando, ⏯ sin aparato, reconectar y ⏯).

## LVGL 9.6.0 en el Kindle (PW4 5.18.1, 2026-12-11)

Prueba en `nativo/lvgl_kindle/` (ver su LEEME). Comprobado en el PW4 por SSH, con capturas del fb y toques inyectados con `tocar`.

- **Compila sin tocar LVGL:** los 483 `.c` con `zig cc -target arm-linux-musleabihf -mcpu=cortex_a9`, metidos en un `.a` y enlazados estáticos. El binario ocupa 746 KB.
- **Pantalla:** se usa un driver propio, no `lv_linux_fbdev`, que nunca llama al EPDC. LVGL dibuja en L8 (0 = negro, igual que el fb) en un búfer en RAM del tamaño de la pantalla (modo DIRECT). Al final de cada cuadro (`lv_display_flush_is_last`) se manda un único refresco AUTO del rectángulo que abarca los cambios. Detectó el EPDC Rex como la Consola.
- **Táctil:** el driver `lv_evdev` de LVGL entiende el goodix-ts del PW4 tal cual, sin calibrar ni girar ejes. Se le pasa el descriptor ya acaparado con `lv_evdev_create_fd`. Funcionaron botón, casilla, interruptor y deslizador.
- **Letras:** las Montserrat de LVGL no traen tildes. Noto Sans de KOReader, cargada con Tiny TTF (`lv_tiny_ttf_create_data`), muestra áéíóú ñ ¿¡ bien.
- **Tema mono:** no aplica a los textos la letra que se le pasa a `lv_theme_mono_init`. Hay que ponerla con `lv_obj_set_style_text_font` en la pantalla; los hijos la heredan.
- **Salida:** con el botón «Salir» devuelve código 0, restaura la pantalla anterior y el lanzador reanuda awesome y JunoStatusBarDriver.
- Falta probarlo en el PW3 (estructura PW2) y en el K4 (einkfb invertido, sin táctil).
- **Impresión del usuario al usarlo a mano (PW4, 2026-12-11):** la respuesta es muy suave, fluida y sensible, mucho más que en el framework de KOReader. Es una razón de peso para considerar LVGL en las próximas apps nativas.

### LVGL en el PW3 (5.16.2.1.1, 2026-12-11)

- **El mismo binario corre sin cambios:** detectó el EPDC con la estructura PW2 al primer intento. El driver `lv_evdev` lee el táctil `cyttsp4_mt` sin calibrar; respondieron botón, casilla, interruptor y deslizador. Las tildes se ven bien y «Salir» sale con código 0.
- **cvm repinta encima de la app:** con awesome, pillow y JunoStatusBarDriver pausados, a los pocos segundos de abrir la app la biblioteca (que dibuja cvm) volvió a pintar su fila de portadas encima. No dependía de copiar documentos nuevos. Con cvm también pausado (`SIGSTOP`) la pantalla quedó limpia todo el minuto de prueba. Al salir, cvm se reanuda bien.
- **Criterio en el lanzador:** el PW3 también tiene `KPPMainApp`, así que no sirve para distinguirlo del PW4. El lanzador pausa cvm siempre que exista y lo reanuda al salir.
- **Pendiente:** probar en el PW4 el lanzador que pausa cvm (allí no hizo falta). Según el usuario, en el PW3 se volvió muy rápido a la página de inicio al salir.

### LVGL en el PW4 con cvm pausado (5.18.1, 2026-12-11)

- El lanzador que pausa cvm también va bien en el PW4. Mientras corre la app quedan en pausa (T) cvm, awesome y JunoStatusBarDriver; KPPMainApp no se toca. Al minuto la pantalla seguía limpia y el toque respondía.
- Al salir con «Salir» los cuatro procesos siguen con el mismo pid, activos (S), y vuelve la pantalla de inicio. No aparecieron volcados nuevos de KPPMainApp (solo los viejos del 5 y el 9 de diciembre).
- Conclusión: un solo lanzador sirve para PW3 y PW4.

### LVGL en el K4 (4.1.4, 2026-12-11)

- **Funciona** lanzado desde KUAL (`extensions/lvglprueba`). Lo probó el usuario a mano: el mismo binario de PW3/PW4, con einkfb invertido y 600x800. Todas las medidas salen del ancho de la pantalla, así que no hubo que reajustar nada.
- **Sin táctil:** un indev de teclado de LVGL (`LV_INDEV_TYPE_KEYPAD`) con un grupo por defecto. Los controles creados después entran solos al grupo. Códigos de `event_map_kindle4.lua`: arriba/abajo (103/108) y pasar página (191/104, 193/109) → PREV/NEXT; izquierda/derecha (105/106) → LEFT/RIGHT, que mueven el deslizador; centro (194) o Enter (28) → ENTER. Atrás, Inicio y cualquier otra tecla cierran la app.
- En el K4 los botones se acaparan (`EVIOCGRAB`) para que cvm no reciba las pulsaciones acumuladas al reanudarse. En los Kindle con táctil no, porque el botón de encendido lo necesita powerd.
- `pruebas/pulsar.c` inyecta pulsaciones de botones por SSH (hermana de `tocar`).
- El dropbear de KOReader en el K4 tarda en saludar y su Wi-Fi se duerme. La clave de host ed25519 se puede verificar por USB: la huella sale de `koreader/settings/SSH/dropbear_ed25519_host_key` (bytes 32-64 de su segunda cadena = clave pública).

### LVGL en el K3: preparado, SIN PROBAR

- `python armar.py --k3` compila para ARMv6 con coma flotante por software (`arm-linux-musleabi -mcpu=arm1136jf_s`). El binario pesa 727 KB y va en `salida-k3/`.
- Se espera que el K3 tenga un framebuffer einkfb de **4 bpp** (dos píxeles por byte). El driver ya lo acepta: pone el píxel izquierdo en el nibble alto e invierte. Falta confirmar en el aparato el orden de los nibbles, la inversión y el paso.
- Las teclas del K3 usan los mismos códigos que el K4 para la cruceta, más Enter (28).

### Demo de widgets de LVGL en el PW4 (2026-12-11)

- **`lvgldemo`** es la demo oficial `lv_demo_widgets` (pestañas Profile, Analytics y Shop) compilada con nuestro driver. Pesa 997 KB. La de música es otra demo (`lv_demo_music`) y no se compila. En LVGL 9.6 no hay ninguna pantalla de llamada.
- **`LV_BUILD_DEMOS` tiene que valer 1:** con 0, LVGL apaga todas las demos aunque `LV_USE_DEMO_WIDGETS` sea 1, y `lv_demo_widgets()` queda sin declarar. Con 1 solo entran las demos activadas.
- **Letras:** la demo usa Montserrat de 16 y 24 px, pensadas para unos 130 ppp; en 300 ppp se ven diminutas. `armar.py` compila una copia de `lv_demo_widgets_components.c` con una línea añadida (`kindle_demo_letras`) que cambia `font_large` y `font_normal` por Noto Sans escalada a los ppp de la pantalla (16→30 y 24→45 px). El original no se toca.
- **Iconos:** Noto Sans no tiene los símbolos de LVGL (`LV_SYMBOL_*`). Se le pone Montserrat 28 o 40 como `fallback` y los iconos salen bien (correo, teléfono, gota, ✕).
- **Maquetación:** la barra de pestañas mide 75 px fijos, y con letras grandes el título y «Widgets demo» se pisaban. Se agranda a `lv_dpx(75)` y se recolocan los textos. El botón «Salir» va abajo a la izquierda en `lv_layer_top()`, porque arriba tapaba la pestaña Shop.
- **Lo que queda del diseño original:** las gráficas e interruptores tienen tamaños fijos en píxeles, así que los números de los ejes se amontonan y los interruptores salen pequeños. Se dejan así: es solo para ver los controles.
- El lanzador acepta qué binario abrir (`lvglprueba.sh lvgldemo`); en la biblioteca aparece «LVGL demo».

### Vitrina vertical de widgets LVGL (PW4, 2026-12-11)

- La demo oficial está diseñada para pantallas horizontales y en el Kindle queda apretada. **`lvglvitrina`** (`vitrina.c`) es una demo propia pensada para 1072×1448: cabecera con «Salir», cuatro pestañas abajo (Controles, Medidores, Entrada, Listas) y en cada una tarjetas a todo el ancho, una debajo de otra. Las medidas van con `lv_dpx()` y la letra es Noto Sans escalada a los ppp, con Montserrat de respaldo para los iconos.
- Widgets que muestra: botones (normal, alternar, inactivo), casillas, opción única (`lv_obj_set_radio_button`), interruptores con LED, deslizador, arco ligado a una barra, indicador redondo (`lv_scale` con aguja), gráficas de líneas y de barras, campos de texto con teclado en pantalla, lista desplegable, rodillo, selector numérico, calendario, lista con iconos, tabla y cuadro de diálogo.
- **Tema por defecto en grises** (`lv_theme_default_init` con primario 0x303030): se ve mejor que el tema mono y conserva los estados (pulsado, marcado, inactivo).
- **`lv_list` está obsoleto en LVGL 9.6:** la lista se arma con botones dentro de una columna flex.
- **Sin animaciones continuas** (como el spinner): en tinta refrescarían la pantalla sin parar.
- **Cierre automático:** la demo y la vitrina se cierran tras 15 min sin tocar (`-DMINUTOS_INACTIVO=15`); la prueba sigue con 5. Si la demo «se cerró sola», fue por esto.

### Vitrina: desplazamiento, diálogos y cambio de pestaña (PW4, 2026-12-11)

- **Cambio de pestaña sin animación:** el tabview de LVGL deja arrastrar el contenido de lado y al soltar lo anima hasta encajar. En tinta eso obliga a refrescar sin parar. Se quita el desplazamiento al contenedor (`lv_obj_set_scrollable(lv_tabview_get_content(tv), false)`) y un deslizamiento a izquierda o derecha llama a `lv_tabview_set_active(..., LV_ANIM_OFF)`: la página cambia en un solo refresco. Tocar la barra de pestañas ya cambiaba sin animación.
- **Gestos en LVGL 9.6:** el gesto se entrega al primer antecesor que **no** lo burbujea (`lv_obj_set_gesture_bubble(obj, false)`). Por defecto todos lo burbujean y el gesto se pierde. Además, tras `LV_EVENT_GESTURE` llega también `LV_EVENT_GESTURE_LEFT/RIGHT`, y si no se filtra el código, se avanzan dos pestañas. Se ignoran los gestos que empiezan en deslizadores, arcos, interruptores, rodillos y el teclado.
- **Solo desplazamiento vertical:** `lv_obj_set_scroll_dir(pagina, LV_DIR_VER)` en cada pestaña, y la tabla sin desplazamiento propio.
- **Capa superior:** el cuadro de diálogo y la lista desplegable abierta van en `lv_layer_top()`, que no hereda la letra de la pantalla. Sin `lv_obj_set_style_text_font(lv_layer_top(), …)` salen en Montserrat 14, diminutos y sin tildes.
- **Diálogo:** la cabecera y el pie de `lv_msgbox` tienen alto fijo `LV_DPI_DEF/3` (~43 px), y a 300 ppp el botón del pie queda aplastado. Se agrandan con `lv_dpx()`, y el diálogo lleva la X de cerrar y un botón «Cerrar».
- **`tocar X1 Y1 X2 Y2`** simula un deslizamiento: 12 pasos en unos 240 ms.
- **Pendiente:** con la vitrina abierta, el reloj del Kindle («10:52») se pintó una vez arriba a la izquierda, aunque awesome, JunoStatusBarDriver y cvm estaban pausados. Probablemente lo dibuja pillowd, que no se pausa.

### LVGL: limpiar la tinta y toques fantasma (PW4, 2026-12-11)

- **Restos al quitar capas:** tras cerrar un diálogo (con su fondo gris semitransparente), la pantalla quedó con una trama de cuadritos abajo y un velo gris en el resto, porque los cuadros van en refresco parcial AUTO. **`kp_limpiar()`** (en `kindle_pantalla.c`) marca el siguiente cuadro como refresco completo GC16 de toda la pantalla, con parpadeo, e invalida la pantalla para que lo haya. La vitrina lo llama al borrarse un diálogo (`LV_EVENT_DELETE`), al cerrarse la lista desplegable (siempre manda `LV_EVENT_CANCEL`) y al esconder el teclado. Comprobado por captura: tras «Cerrar» la pantalla queda limpia.
- **Toques fantasma tras cerrar un diálogo:** LVGL solo reinicia el punto anterior al empezar un toque si no le queda un objeto pulsado de antes. Tras cerrar el diálogo le quedaba, y el primer toque parecía un arrastre desde el toque anterior: un toque en la barra de pestañas cambiaba de pestaña y además disparaba un gesto. `main.c` ahora llama a `lv_indev_reset(tactil, NULL)` cuando llega un toque con el táctil suelto. Vale para las tres apps.
- **El tabview cambiaba de pestaña solo:** registra en su contenedor un manejador que, al terminar cualquier desplazamiento (también los de «desplazar al enfocar»), recalcula la pestaña por la posición y la cambia con animación. Se quita (`lv_obj_remove_event_cb` con el callback sacado de `lv_obj_get_event_dsc(cont, 0)`) y se pone uno propio que vuelve a la pestaña activa sin animación.
- **El calendario reenvía hacia arriba su `LV_EVENT_VALUE_CHANGED`:** en un manejador del tabview hay que comprobar que el evento venga del propio tabview.
- **Para probar por SSH:** un script con varios `tocar` y `grep` del registro tras cada paso. Ojo: en Python, `open(p,'wb').write(open(p,'rb').read())` vacía el archivo antes de leerlo.
- **La hora y la batería encima de la app:** era el menú de acciones rápidas del Kindle (pillow, `quick_actions`), que estaba abierto al lanzar la app por SSH. Sigue vivo con la interfaz pausada y se repinta al cambiar la hora. Desde la biblioteca o KUAL no pasa, porque el menú está cerrado. En el PW4 (5.18) pillow solo ofrece `disableEnablePillow` y `logLevel` por lipc: **no existe `interrogatePillow`**, así que la línea del lanzador que esconde la barra de estado no hace nada allí y tampoco se puede cerrar el menú con `nativeBridge.dismissMe()`.

### Teclado tipo Folio en la vitrina LVGL (PW4, 2026-12-11)

- **`teclado_kindle.c` sustituye a `lv_keyboard`:** es una `lv_buttonmatrix` con la distribución del teclado de Folio: tres capas (letras con Ñ, 123, #+=), mayúscula de un toque o fija (⇧ dos veces), mayúscula automática al empezar frase, doble espacio = «. », ⌫ que tras ~1,5 s mantenido borra palabra a palabra, arrastrar por el espacio mueve el cursor y pulsación larga para las variantes (á, ü, ¿…) en un globo negro. ↵ en un campo de una línea manda `LV_EVENT_READY` y se esconde. API: `kt_crear`, `kt_set_campo`, `kt_get_campo`, `kt_cerrar_globo`.
- **El teclado va en la maquetación**, debajo de las pestañas: al aparecer las encoge y el campo queda a la vista (`lv_obj_scroll_to_view_recursive` sin animación).
- **Fallo de segmentación al pulsar una tecla:** `lv_obj_set_style_transition(obj, NULL, …)` no quita la transición. Deja una propiedad de transición que vale NULL, y `update_obj_state` la lee sin comprobarla al cambiar de estado (pulsado). Hay que quitar los estilos del tema de esa parte (`lv_obj_remove_style(kt, NULL, LV_PART_ITEMS | LV_STATE_ANY)`) y poner los propios.
- **El mapa no se cambia dentro de un evento de la propia matriz** (mayúsculas, 123): se aplaza con `lv_async_call`.
- **Para encontrar un fallo sin depurador:** compilar sin `-s`, con un manejador de `SIGSEGV` (`SA_SIGINFO`) que imprima `uc_mcontext.arm_pc`, y buscar esa dirección en la tabla de símbolos del ELF (un script de Python basta; Zig no acepta `-Map`).
- **Probar con `tocar` mientras alguien usa el Kindle falla:** aparecen pulsaciones en puntos que el script no manda y se pierden toques del script. Los toques de `tocar` llevan el identificador 77, así que un volcado de `/dev/input/event2` (el goodix-ts del PW4) los distingue de los dedos reales.
- **Cuidado en PowerShell:** `[IO.File]::WriteAllLines` guarda con CRLF y luego fallan los reemplazos que buscan `\n`.
- **Refresco de toda una franja al escribir (corregido):** el controlador juntaba todas las zonas cambiadas de un cuadro en un solo rectángulo, así que la tecla de abajo y el texto del campo de arriba refrescaban toda la pantalla entre ambos. Ahora `kindle_pantalla.c` guarda hasta 16 zonas por cuadro, une solo las que se tocan (margen de 8 px) y manda un refresco por zona.
- **Cada tecla refrescaba el teclado entero, al pulsar y al soltar:** al pulsar, la matriz entera pasa al estado `LV_STATE_PRESSED`, y si algún estilo cambia con ese estado (el de la tecla pulsada) LVGL redibuja el objeto completo. El borde grueso de la tecla pulsada se pone ahora al dibujar (`LV_DRAW_TASK_TYPE_BORDER` en el evento de tareas de dibujo), sin estilo de estado. Con eso solo se refresca la tecla con su margen (unos 168x165 px en el PW4). El teclado entero solo se redibuja al cambiar de mayúsculas o de capa, porque cambian todas las etiquetas.
- **El cursor parpadeante es un refresco de tinta cada 400 ms:** se quita con `anim_duration` 0 en `LV_PART_CURSOR` y también en `LV_PART_CURSOR | LV_STATE_FOCUSED`, porque el tema lo pone en el estado enfocado.
- **Para ver qué se refresca:** compilar con `-DVER_ZONAS` imprime cada zona en el registro.

### Consola con LVGL (PW4, 2026-12-11)

- **`lvglconsola`, app nueva junto a la Consola de siempre** (se abre con «LVGL Consola» en la biblioteca). Tres pantallas: Resumen (datos del Kindle, barras de batería, memoria y disco, dos gráficas `lv_chart` de CPU y memoria de dos minutos, reloj), Procesos (orden por CPU, memoria o nombre, grupos, núcleo; lista por páginas con Anterior/Siguiente; filas fijas que caben en la pantalla) y Detalle (datos del proceso, Pausar/Reanudar, Terminar y «Forzar cierre» a los 3 s, confirmación con aviso en los delicados, motivo en los protegidos).
- **`sistema.c`** es la lectura de datos de `consola/consola.c` sin la parte de dibujo, con el mismo diccionario `procesos.h` (se compila con `-I ../consola`). Cambios: lo que ya estaba pausado al abrir (lo pausó el lanzador) queda protegido, y las apps `lvgl*` van en el grupo de apps. Lo que se pausa desde la consola se reanuda al salir.
- **Probado en el PW4** con un proceso de prueba propio que solo espera: pausar (estado `T`), reanudar (`S`), terminar con confirmación («Se cerró») y salir con uno pausado (vuelve a `S`; la consola sale con código 0).
- **`lv_msgbox_get_footer` da NULL hasta añadir el primer botón** con `lv_msgbox_add_footer_button`. Los botones creados con ese NULL como padre quedan como pantallas aparte: el diálogo salía sin botones y la app quedaba atascada. Ahora se crean con `add_footer_button` y se les pone el estilo de contorno.
- **Al abrir, algo del Kindle pinta la franja de abajo** después del primer cuadro de la app (la barra Resumen/Procesos/Salir no salía en el búfer de pantalla hasta redibujarla). La consola repinta todo una vez a los 2,5 s (`kp_limpiar`).
- **Sin rebote ni inercia al desplazar** (`lv_obj_set_scroll_elastic` y `lv_obj_set_scroll_momentum` a `false`): un rebote que no termina dejó la página corrida unos 50 px. En LVGL 9.6 `lv_obj_remove_flag` está obsoleto para esto.
- **Sigue pendiente** el reloj del Kindle pintado arriba a la izquierda al cambiar el minuto (salió una vez, lanzada por SSH), como en la vitrina.
- **PW3 (5.16.2.1.1), mismo día:** el mismo binario va bien (EPDC PW2, táctil cyttsp4_mt de 0 a 1071 x 0 a 1447). Resumen, lista, detalle, pausar, reanudar y terminar comprobados con el proceso de prueba.
- **Toques perdidos en el PW3 (corregido para todas las apps):** el botón de confirmar del diálogo no respondía a `tocar`, y Cancelar sí. `lv_evdev` lee de una vez todos los eventos pendientes y se queda solo con el estado final. Si el dedo baja y sube mientras se dibuja un cuadro lento (el PW3, o un diálogo con su fondo semitransparente), LVGL nunca ve la pulsación. Con un dedo rápido pasa igual. `main.c` ya no usa `lv_evdev`: su lector propio (`leer_tactil`) guarda cada cuadro del táctil (hasta `SYN_REPORT`) en una cola y se los da a LVGL de uno en uno con `continue_reading`. Los movimientos seguidos se juntan en uno, y las coordenadas se escalan con el rango de `EVIOCGABS`. Comprobado en el PW3 y en el PW4: toques, deslizamiento y diálogo.
- **En Detalle, «En marcha» se actualiza** cada 2 s, como «Encendido» en Resumen; antes se quedaba con el valor de cuando se abrió.
- **La conexión SSH con el PW3 se corta a veces** al terminar un comando o al bajar una captura (`Connection reset`). Una captura comprimida con `gzip` (40 kB en vez de 1,5 MB) sí bajó.
- **Para crear un proceso de prueba:** `/tmp` no deja ejecutar, y un script de `sh` sale en `/proc/PID/comm` como `sh`, no con su nombre. Un binario de C mínimo compilado con Zig sí sale con su nombre.

## BSH-LVGL: Bible Study Hub nativo (PW3 5.16.2.1.1, 2026-12-20)

`nativo/lvgl_kindle/bshlvgl` es BSH-Touch pasado a C + LVGL 9.6 + SQLite 3.55 (FTS5), sin KOReader: lee la RV1960 (`rv1960.ebb`), comentarios `.ebc`, diccionarios `.ebd` y la base del usuario (`bsh_usuario.sqlite`) de `/mnt/us/bsh-touch`. El detalle de lo hecho y lo que falta está en `nativo/lvgl_kindle/ESTADO.md`. Lo aprendido en esta tanda:

- **Armar y empaquetar:** `python armar.py` deja ahora `salida/lvglprueba/VERSION` (de `BSH_VERSION`) y `bsh-actualizar.sh`, y crea `salida/BSH-LVGL-<versión>.zip` con solo lo de BSH-LVGL. El 0.1.1 publicado no llevaba ni VERSION ni el actualizador, así que «Comprobar actualizaciones» no podía funcionar. El `bshlvgl` de 0.1.2 pesa 2.855.264 bytes (2.788 KB); `BSH_PRUEBA=1 ./bshlvgl` en el PW3 sale con 0 (Oseas 1: 3 ms de maquetado; Salmos 119, 26 páginas: 17 ms; paso de página sin EPDC 20–30 ms; 12 comentarios y 19 diccionarios). Ese recorrido llamaba a `com_elegido`/`dic_elegido` con todos los módulos y dejaba guardada la última elección en `bsh_lvgl.mod`; ahora `guardar_eleccion` no escribe mientras dura la prueba (comprobado: md5 igual antes y después).
- **Reiniciar tras actualizar:** `execl("/proc/self/exe")` relanza el ejecutable **viejo (borrado)** si el binario del disco se reemplazó. Hay que guardar `readlink("/proc/self/exe")` al arrancar y ejecutar esa ruta (el archivo nuevo). Con «Reiniciar» el proceso conserva el PID (execl), cambia a `bshlvgl` en `ps` y el log muestra un bloque de arranque nuevo. Verificado en el PW3.
- **Actualizador:** `/releases/latest` del repositorio puede ser una versión de BSH-Touch; hay que pedir la lista (`/releases?per_page=30`) y quedarse con la primera etiqueta `bsh-lvgl-v*` (la lista viene de más nueva a más vieja y las `prerelease` valen: el 0.1.1 es prerelease). El ZIP se descarga de la URL de esa etiqueta y se comprueba que su `VERSION` es la esperada. El `curl` del PW3 no entiende `file://`; para probar la descarga sin red se le pone delante un `curl` de mentira en el PATH. `sh bsh-actualizar.sh --check` con red real: rc 10 al día (0.1.2 contra 0.1.1), rc 11 con una 0.1.0 falsa; la instalación completa con el curl de mentira dio rc 0 y dejó `VERSION` = 0.1.1.
- **Favoritos editables (nuevo):** con un versículo resaltado el panel añade «Guardar en favoritos…». La tarjeta lista las listas con `✓` en las que ya lo tienen; tocar una hace `INSERT OR IGNORE`/`DELETE` en `favoritos`, y «Nueva lista…» pide el nombre con el teclado y hace `INSERT OR IGNORE INTO listas`. Mismo esquema que `bsh_usuario.lua`. La conexión de la pantalla Favoritos es `immutable` y se abría una sola vez: tras escribir se cierra (`usr_db = NULL`) para que se vean los cambios.
- **Glifos:** Noto Sans (ni symbols.ttf) no trae `✓` U+2713 ni `★` U+2605; los remata un cuadro (el glifo de reemplazo). Los de nerdfonts son `U+F00C` (✓) y `U+F005` (estrella), y hay que usar un `fallback` de `symbols.ttf` con el mismo tamaño (se le puso de 28 px a `f_gr`/`f_gr_b`). Ojo: el `getmask` de Pillow devuelve algo para un carácter que falta, así que no sirve para saber si existe; hubo que comparar contra el .notdef.
- **El reposo lo lleva la app:** a los minutos sin tocar, powerd manda `goingToScreenSaver 3`; la app pinta su pantalla «Kindle en suspensión» y entra en `dormido`, y powerd apaga el Wi-Fi: el SSH deja de responder (es lo normal, no está colgada). Un `pulsar 116` (KEY_POWER en event0) por SSH **no** la despertó. Tras el `Reboot` del Kindle, el primer arranque por SSH anotó `EVIOCGRAB … Resource busy` en el táctil, y aun así los toques funcionaron en esa sesión.
- **Un `Bus error` aislado (salida 135)** tras usar la tarjeta de favoritos (añadir, crear lista con el teclado, quitar), tocar fuera, abrir el panel y entrar en Ajustes avanzados. No se repitió repitiendo el recorrido ni tras «Reiniciar». Después del fallo, los toques iban a la interfaz del Kindle; se recuperó con un reinicio. Queda pendiente.
- **Para probar por SSH sin pelear con las comillas:** `nativo/lvgl_kindle/pruebas/kssh.py` manda la orden por la entrada estándar de `sh -s`. Pasándola como argumento, el ssh de Windows se comía las comillas dobles y `grep "texto"` llegaba como `grep texto` (y se quedaba leyendo de la entrada para siempre). `pruebas/captura.py` baja el fb comprimido con gzip y lo guarda en `_tmp/capturas/`.
- **Lanzador de la biblioteca con icono:** en estos scriptlets `.sh` el título es `# Name:` y el subtexto pequeño es `# Author:`; el icono va en `# Icon: data:image/png;base64,…`. El `documents/BSH-LVGL.sh` nuevo (6.045 bytes) copia la línea `# Icon:` de `bible_study_hub/instalacion/documents/BibleStudyHub.sh` y pone `# Name: Bible Study Hub` y `# Author: LVGL`. `armar.py` lo genera así y lo mete en el ZIP.
- **Publicado:** la 0.1.2 quedó como pre-release `bsh-lvgl-v0.1.2` (asset `BSH-LVGL-0.1.2.zip`, SHA-256 `56b151bcd955bd5d621c03789ecd1bdbbbb46b8fc5fb6ba98df84cd67ba61525`). Descargado con `gh` para comprobar que el hash coincide y que trae el lanzador nuevo, `VERSION` 0.1.2 y `bsh-actualizar.sh`.
- **Interfaz colgada al salir (0.1.3):** tras una sesión normal quedó la biblioteca visible pero sin responder: la app ya no estaba (salida 0) y `awesome` (PID 3591) estaba en estado `T` (`wchan=do_signal_stop`), detenido por el `killall -STOP awesome` del lanzador; `cvm`, `JunoStatusBarDriver`, `pillowd`, `powerd` y `Xorg` estaban en S (el táctil lo tenía Xorg). Se recuperó con `killall -CONT awesome`. Para que no vuelva a quedar así: `lvglprueba.sh` lleva un `trap 'restaurar' 0` (EXIT) que reanuda siempre `cvm`/`JunoStatusBarDriver`/`awesome` y vuelve a habilitar pillow y abrir inicio (sin depender de banderas; los `killall` van primero); la app, tras `kp_cerrar()`, hace también `killall -CONT cvm JunoStatusBarDriver awesome` como red de seguridad. Probado en el PW3 con salida normal, con `kill -TERM`, con «Salir» y matando el lanzador con `kill -9` antes de salir: en los cuatro casos los tres procesos quedan en S y la biblioteca responde. Publicada la 0.1.3 como pre-release (`bsh-lvgl-v0.1.3`, SHA-256 `d1e40de90c17502ed7b02646d2e3585a895c1552073b5d36869cc81d0952205e`); el actualizador real desde GitHub con VERSION=0.1.2 la descargó e instaló (rc 0).
- **Pantalla «Acerca de» (0.1.4):** letra más grande (título 57 px Noto Sans negrita; versión 35; textos 33; datos 29 tras bajar 1 punto a los 58/36/34/30 iniciales) creada con `fuente_sans(px, negrita)` (tiny_ttf nuevo, se guarda una vez en estáticos de `conf_nativa`). Logo de BSH centrado (`ic_logo_med`, 252 px = 10 % menos que 280), GitHub con su icono (`ic_github` desde `github.svg` de BSH) delante del enlace y créditos al Zig Team con el logotipo oficial (`ic_zig`, `zig-mark-neg-black.svg` de `ziglang/logo`, CC BY-SA 4.0; nota en `iconos/ZIG-LOGO-LICENSE.txt`). Todo el bloque centrado también en vertical: `conf_lista` pasa a ocupar el 100 % del alto y el flex usa `LV_FLEX_ALIGN_CENTER` en ambos ejes (un contenedor con altura de contenido no se centra en vertical; hay que darle la altura del área). El SVG de GitHub trae los indicadores de arco pegados al número («… 0 0016 8»): `subcaminos()` ahora los separa; y el logo de Zig usa `<polygon>`, que `mascara()` no pintaba. Para ver el render sin el Kindle se compiló LVGL y las fuentes de BSH para Windows x86_64 con Zig (`_tmp/host`, `LV_USE_EVDEV` a 0, sin `localtime_r` en MinGW: hay que poner un sustituto) y se volcó el búfer L8 a PNG; coincide con la captura del PW3 (`pruebas/capturas_2026-12-20/08_acerca_014_ajustada.png`).
- **Botón de encendido ignorado por powerd (0.1.4):** el usuario reportó que pulsar el botón de encendido no suspendía la app. El syslog de powerd lo explica: a las 19:38–19:39 respondió `pbisplash::Splash screen is on.  Ignoring power button` y a las 19:57:49 `pbidb::Power button pressed too quickly(<2000ms).  Ignoring power button`; powerd solo atiende el botón si está en ACTIVE, sin drive mode, sin preventScreenSaver (`pbigpss`), sin splash (`pbisplash`) y fuera del debounce. La app dependía solo de `goingToScreenSaver` (en el syslog, `fparam=3` = GoingToScreensaverDueToTimeout). Arreglo: `leer_botones()` lee `KEY_POWER` (116) directo de event0, sin depender de powerd; `entrar_suspension()` pinta la pantalla de reposo y `salir_suspension()` reabre las entradas y vuelve al lector; con la app dormida también se atiende `KEY_POWER` (antes las entradas se tiraban). Antes, si moría el proceso de lipc-wait-event, la tecla 116 cerraba la app («tecla 116: salgo»); ya no. `entrar_suspension()`/`salir_suspension()` son ahora las mismas que usan los eventos LIPC (sin doble efecto). Probado en el PW3 inyectando con `pulsar 116 /dev/input/event0`: log «reposo: pantalla de suspension» + captura de «Kindle en suspensión» (`pruebas/capturas_2026-12-20/10_reposo_por_boton.png`); segundo `pulsar 116` → «reposo: despierto» → Oseas 1 (`11_despierto_por_boton.png`).
- **Suspensión real con powerd; cvm no se para (0.1.4).** La pantalla de reposo de la app salía pero la luz seguía encendida: el lanzador hacía `killall -STOP cvm`; con cvm detenido powerd consulta `com.lab126.kaf frameworkStarted` y da timeout (10 s) → `pbisplash::Splash screen is on` → ignora el botón físico y la propiedad `powerButton`. KOReader (koreader.sh, STOP_FRAMEWORK=no en 5.x) no para cvm. Ahora `lvglprueba.sh` solo lo para si BIN != bshlvgl. Verificado en el PW3: con cvm vivo y `frameworkStarted=1`, `lipc-set-prop -i com.lab126.powerd powerButton 1` → goingToScreenSaver 2 → pantalla de suspensión → SCREEN SAVER → 60 s → READY TO SUSPEND → 59 s → SUSPENDED (SSH cae). Lección: `powerButton=1` tras el goingTo (estado screenSaver) despierta (outOfScreenSaver), no suspende; KOReader solo lo usa en UIManager:suspend (toggleSuspend); se quitó esa llamada y el respaldo.
- **Descarga de devocionales en BSH-LVGL (0.1.4).** El módulo nativo solo leía lo que guardaba BSH táctil (último día: 2026-12-19); no descargaba. El flujo de BSH táctil sí funcionaba hoy (LuaJIT en el Kindle: feed de nuestropandiario.org del 21 → 2026-12-21 «Entrégale tu corazón a Dios» → API `api.experience.odb.org/devotionals/v2?...on=12-21-2026` → ODB.leer → Dev.dia OK). Nuevo `bsh-devdescargar.lua` (luajit de KOReader + common/dkjson + frontend/dump + los módulos de bsh-touch/app): baja feed, entrada de hoy, API ODB, guarda `<clave>.lua` con `dump`, actualiza feed.xml, poda a max_dias. `bsh_modulos.c`: dev_descargar() por popen; dev_abrir_fuente() descarga si hoy no está; «Volver a descargar este día» ya descarga; Wi-Fi se enciende solo (wifid enable 1 y espera CONNECTED). Probado en el PW3, captura `pruebas/capturas_2026-12-21/02_devocional_hoy.png`.
- **Actualización desde la app contra GitHub (0.1.4, 21 dic):** verificado el flujo «Comprobar actualizaciones» con la release real y `VERSION`=0.1.3 en el PW3: `--check` da «A newer version is available: 0.1.4» (rc 11 → fila «Nueva 0.1.4»); el segundo toque descarga `BSH-LVGL-0.1.4.zip` (rc 0), respalda `bsh-anterior.tgz`, escribe `VERSION` 0.1.4 y la app se relanza por execl (mismo PID). md5 del `bshlvgl` tras actualizar = `f746a37eb3d788db97768d8fbef5a63b`, el del ZIP. Nueva comprobación → «up to date» → «Al día». Capturas `pruebas/capturas_2026-12-21/04_actualizacion_disponible.png`, `05_lector_tras_actualizar.png`, `06_al_dia.png`. Próximas versiones: publicar la release en GitHub y hacer esta misma prueba desde la app.
- **Pantalla de inicio con barra de carga (0.1.5):** al arrancar/relanzar la app se pinta una capa en `lv_layer_sys()` con el logo, el título en serif y una barra `lv_bar` tipo píldora (pista gris, relleno negro con degradado, `LV_RADIUS_CIRCLE`, animación 350 ms) más fase y porcentaje; al terminar se borra y `kp_limpiar()` hace completo el primer cuadro del lector. Ojo: se crea antes de `f_gr`/`f_ui` (usar `letra()` propia); con las globales a NULL LVGL usa Montserrat, que no tiene tildes ni «…». Fases y capturas en ESTADO (0.1.5).
- **Carga de ~4 s con fases nuevas y lema (0.1.6):** `carga_paso(pct)` espera a `pct*40 ms` desde que la pantalla es visible (100 % → 4000 ms, se queda hasta 4350 ms): medido en el PW3 con frames, 09:26:54 → 09:26:58. Fases: «Leyendo los índices…», «Verificando el contenido de la app…», «Revisando las fuentes internas…», «Comprobando los módulos disponibles…», «Preparando la lectura…», «Listo». Lema: «Herramienta de Estudio Bíblico offline para e-Readers». Fase y porcentaje a 26 px (a 28 px el texto más largo tocaba el «72 %»). La capa de carga es CLICKABLE para tragarse los toques.
- **Actualización 0.1.5 → 0.1.6 desde la app (21 dic):** «Comprobar actualizaciones» ve la 0.1.6 con `VERSION` 0.1.5; el segundo toque descarga `BSH-LVGL-0.1.6.zip`, instala, reinicia y aparece la pantalla de inicio 0.1.6 (fases nuevas, lema) durante ~4 s (frames 09:31:51 → 09:31:55) y luego el lector. Captura `13_pantalla_inicio_016_tras_actualizar.png`.
- **cvm repintaba la biblioteca encima de la app (0.1.4 → arreglado en 0.1.7):** dejar cvm vivo para powerd hacía que a los minutos cvm pintara las portadas sobre el lector. Ahora el lanzador hace `stop lab126_gui` (cvm muere) y arranca `bsh-kaf.lua` (LuaJIT + liblipclua de /usr/lib/lua): registra com.lab126.kaf/frameworkStarted=1 (como frameworkStopped() de KOReader) para que powerd siga atendiendo el botón. Con cvm solo SIGSTOPpeado lipc.init("com.lab126.kaf") falla (nombre ocupado). Los blankets se descargan antes de parar. Al salir: matar ayudante + `start lab126_gui`.
- **0.1.7: cvm parado + bsh-kaf.lua (resultado):** arranque con `stop lab126_gui` + `luajit bsh-kaf.lua` (com.lab126.kaf frameworkStarted=1) → app estable 70 s sin repintar. «Salir» → `kill -9 $KAF_PID` (hace falta -9: el lanzador ignora SIGTERM y el hijo lo hereda) → `start lab126_gui` → splash del framework → biblioteca. Incidente: a las 10:15:28 el Kindle reinició entero tras relanzar la app mientras lab126_gui aun arrancaba (frameworkStarted=0); causa no confirmada, tras el reinicio todo normal.
- **«Ajustes de lectura...» del ⋮ del devocional (0.1.8):** llamaba a abrir_ajustes_avanzados(); ahora llama a `abrir_ajustes_lectura(1)` (nueva en bsh_boceto.c: fija fic_sec=1 y fic_dibujar()), así que abre la ficha de Ajustes de lectura en la sección «Otros módulos». «Listo» vuelve al devocional. Capturas 17-19.
- **0.1.9: no reiniciar el framework.** El stop lab126_gui de la 0.1.7 provocaba dumps (KPPMainAppV2 crash ~3 MB ×5; BootActionsApplication .core 47 MB ×2 + crash), ~114 MB, borrados. Lanzador de vuelta a dejar cvm vivo (sin bsh-kaf.lua ni stop/start). El repintado de cvm se corrige en la app: cada 700 ms kp_fb_ajeno() compara una muestra dispersa de /dev/fb0 con el búfer de LVGL (leer todo el mmap no cacheado costaba ~30 % CPU; la muestra deja ~1 %) y si difiere kp_fb_restaurar() copia el búfer al fb y refresca (sin invalidar LVGL: invalidar desde fuera del timer dejaba girando su temporizador de refresco). Probado con dd de ceros al fb: detecta, restaura.

## Interfaz de inicio LVGL (BSH Inicio 0.2.0, PW3, 21 dic 2026)

- **`lv_obj` es clicable por defecto en LVGL 9.6.** Un contenedor decorativo creado con `lv_obj_create` (incluso tras `lv_obj_remove_style_all`) sigue siendo el objeto que devuelve el hit-test. Si esta dentro de una tarjeta clicable, se come el toque y el callback de la tarjeta no llega. En `inicio.c` la decoracion se crea con `nodo()` (quita `LV_OBJ_FLAG_CLICKABLE`). El arnes de escritorio que manda `LV_EVENT_CLICKED` directo al padre NO detecta este fallo; hay que probar con toques reales o con `lv_indev_search_obj`.
- **Dos apps LVGL a la vez no pueden convivir.** Con `Consola` abierta, `bshhome` registro `EVIOCGRAB ... Resource busy`, sus toques no llegaban y el framebuffer se repintaba sin parar. El log del guardia decia `fb: otro repinto (cvm)` pero era la otra app. Cerrada Consola y relanzada, el grab funciono y el guardia no salto ni una vez en la sesion limpia.
- **Arranque por upstart en el PW3 (5.16.2.1.1), solo lectura:** `/etc/upstart/framework_setup.conf` declara y emite `framework_ready` (task sobre `started framework`, tras esperar `FrameworkStarted` y descargar el splash). `/tmp/kppmainapp_started` existe; `initctl status kppmainapp` = `start/running`; `/mnt/us` es `fuse.fsp`; `/dev/root` ext3 en ro; `sshd` es un job de upstart independiente de KOReader (`start/running`). Es viable colgar un job de arranque de BSH con guardas, pero no se instalo nada.
- **Prueba real de BSH Inicio 0.2.0:** capturas del PW3 en `nativo/lvgl_kindle/pruebas/capturas_2026-12-21/22..27_*_020.png`. Ver `ESTADO.md` (seccion 0.2.0) y `docs/LVGL_SHELL_ZEN.md`.
