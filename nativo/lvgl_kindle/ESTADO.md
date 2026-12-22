# BSH-LVGL: estado del port nativo de Bible Study Hub

Revisión hecha el **2026-12-21** sobre `nativo/lvgl_kindle` (código C + LVGL 9.6, sin KOReader)
y comprobada en el **Kindle PW3** de pruebas (5.16.2.1.1, EPDC PW2, 1072×1448, SSH en el 2222).

BSH-Touch es la app Lua que corre dentro de KOReader (`bible_study_hub`); BSH-LVGL es su port
nativo: el mismo lector y los mismos módulos, pero con pantalla, tinta, táctil y texto propios.
Los dos leen **los mismos datos** del Kindle (`/mnt/us/bsh-touch/...`), así que se puede pasar de
uno a otro sin convertir nada.

### 1.0: BSH Inicio pasa a ser la portada de BSH-LVGL (21 dic 2026)

- **Una sola app:** `bshlvgl` se arma ahora con `-DBSH_CASA` e incluye `inicio.c`; abre en
  **Inicio** y desde ahí se llega al lector (pestaña **Biblia** o tarjeta «Continuar leyendo»),
  a **Estudiar**, a los módulos y a **Ajustes**. La entrada de biblioteca **BSH-LVGL** ya no
  cae directa en el lector: entra por la portada nueva.
- **Se retira el prototipo separado:** ya no se arma `bshhome` ni se genera `BSH Inicio.sh`.
  `lvglprueba.sh` solo admite `bshlvgl` para BSH. `bsh-actualizar.sh` borra `bshhome` y
  `BSH Inicio.sh` de instalaciones anteriores al copiar 1.0 (los respalda si están).
- `MINUTOS_INACTIVO=1440` para `bshlvgl` (la portada queda abierta; el reposo automático de
  verdad sigue pendiente). `BSH_VERSION` = **1.0**; el paquete es `BSH-LVGL-1.0.zip`.
- La verificación de la portada en 0.2.0 (navegación, módulos, toques, salida limpia) sigue
  siendo válida: es el mismo código de `inicio.c`, solo cambia el binario que la arranca.
- **Compilado y probado (21 dic, 19:58–20:05):** `python armar.py` → `bshlvgl` 2.986.376 bytes
  (2.916 KB) y ZIP de 1.0 de 3.611.321 bytes (3.526 KB); el arnés de escritorio pasa y
  `BSH_PRUEBA=1 ./bshlvgl` en el PW3 termina con rc 0 (se añadió `lv_tick_set_cb` al camino
  de prueba sin pantalla: la pantalla de carga se quedaba esperando el tick). Desplegado en el
  PW3 (md5 `bshlvgl` `f3c2f318…`,
  `lvglprueba.sh` `2615a8e3…`, `bsh-actualizar.sh` `cb49911f…`, `VERSION` `2542b796…`);
  `bshhome` y `BSH Inicio.sh` borrados del Kindle. Lanzado con `lvglprueba.sh bshlvgl`:
  abre en Inicio; Estudiar y Biblia responden; salir devuelve `salida: 0` y la biblioteca de
  Amazon. Capturas nuevas: `pruebas/capturas_2026-12-21/28_inicio_1_0.png` …
  `30_lector_1_0.png`.

### 0.2.0: portada «BSH Inicio» (probada en el PW3 el 21 dic)

- **Nuevo binario `bshhome`** (el mismo BSH-LVGL con `-DBSH_CASA`): capa de inicio en
  `inicio.c`/`inicio.h` sobre `lv_layer_top()`, con dos páginas, **Inicio** y **Estudiar**, y
  barra inferior de cuatro pestañas (Inicio, Biblia, Estudiar, Ajustes). `bshlvgl` no cambia:
  sigue abriendo directo en el lector. Entrada de biblioteca nueva:
  `salida/documents/BSH Inicio.sh`; `lvglprueba.sh` acepta `bshhome`.
- **Inicio**: saludo/fecha, barra de búsqueda, tarjeta oscura «Continuar leyendo» (pasaje y
  página reales; toca y abre el lector), cuatro acciones redondas (Buscar, Devocional, Notas,
  Favoritos) y cuatro tarjetas (Comentario, Diccionario, Ajustes de lectura, Ajustes del
  sistema). **Estudiar**: buscador y seis herramientas. **Biblia** oculta la portada y muestra
  el lector; la barra del lector lleva un botón de inicio que guarda y vuelve a Inicio.
  **Ajustes** abre los ajustes avanzados existentes encima.
- **Diseño:** iconos de línea propios en `iconos/ui/*.svg` (12 iconos, generados por
  `bsh_datos.py`), tipografía Inter para la interfaz y Noto Serif para el título de lectura,
  márgenes de 48 px, tarjetas de 480×184/204, acciones de 104 px y pestañas de 268×136 en la
  pantalla de 1072×1448. Sin animaciones continuas ni sombras. Nuevas funciones en
  `bsh_boceto.c`: `fuente_inter`, `fuente_serif`, `lector_pagina_info`.
- **Compilación:** `python armar.py` arma `bshlvgl` (2.902 KB) y `bshhome` (2.916 KB) y el ZIP
  `BSH-LVGL-0.2.0.zip` (4.806 KB); el arnés de escritorio
  (`_tmp/host/homehost.c` + `build_inicio.py`) monta el código real a 1072×1448 L8, simula
  Inicio → Estudiar → Inicio → Biblia → Inicio → Diccionario y deja las vistas en
  `pruebas/vistas_host_0.2.0/`. `bshhome` y `bsh-actualizar.sh` también se tocaron para el
  paquete nuevo. `BSH_VERSION` = 0.2.0.
- **Probado en el PW3 (21 dic, 19:25–19:43):** binarios/scripts/VERSION 0.2.0 desplegados en
  `/mnt/us/lvglprueba` y `BSH Inicio.sh` en `/mnt/us/documents` (md5 iguales al build local);
  `lvglprueba.sh bshhome` desde SSH y toques reales con `/mnt/us/consola/tocar`. Funcionan:
  Inicio → Estudiar → Inicio → Biblia (lector con botón de inicio) → Inicio, Diccionario →
  atrás → Inicio, tarjeta «Continuar leyendo» → lector, Buscar → Cancelar → Inicio, Ajustes
  del sistema → atrás → Inicio, Devocional → atrás → Inicio, pestaña Ajustes → Salir (salida 0,
  `awesome`/`cvm`/`JunoStatusBarDriver` activos y biblioteca de Amazon restaurada). Capturas:
  `pruebas/capturas_2026-12-21/22_inicio_020.png` … `27_ajustes_020.png`. La sesión limpia de
  ~8 min no tuvo ningún `fb: otro repintó` (el guardia de cvm no saltó).
- **Hallazgo y arreglo en la prueba real:** un `lv_obj` normal de LVGL 9.6 es clicable por
  defecto; los recuadros decorativos (círculos y cuadros de icono) se comían el toque y las
  tarjetas no lo recibían, aunque el arnés de PC (que manda `CLICKED` directo) pasara.
  `inicio.c` crea ahora la decoración con `nodo()`, que quita `LV_OBJ_FLAG_CLICKABLE`.
  `BSH_DEBUG_TOQUE=1 lvglprueba.sh bshhome` deja trazas de toque/nav y del hit-test.
  Además, al principio había otra app (`Consola`) abierta: el `EVIOCGRAB` falló y el
  framebuffer se pisaba (el guardia lo atribuía a «cvm»). Cerrada Consola, el grab y los
  toques funcionaron; nunca lanzar dos apps LVGL a la vez.
- **Pendiente:** reposo/despertar con Inicio, sesión larga de 20–30 min (CPU, batería,
  ghosting), tarjetas no abiertas (Comentario, Notas, Favoritos, Ajustes de lectura y el
  interior del Devocional), PW4/K4. No se instaló ningún arranque automático ni se cambió el
  arranque por defecto; el Kindle quedó en la biblioteca de Amazon con los binarios 0.2.0.
  Plan completo de cómo sustituir la UI de Amazon: `docs/LVGL_SHELL_ZEN.md`.

## Qué hay hecho

| Pieza | Archivo | Estado |
| --- | --- | --- |
| Pantalla e-ink (EPDC PW2/Zelda/Rex y einkfb), refresco por zonas | `kindle_pantalla.c` | ✅ PW3/PW4/K4 (probado antes) |
| Táctil evdev propio (cola por cuadros, escala de ejes) y teclas | `main.c` | ✅ PW3 probado hoy |
| Lector RV1960 desde `rv1960.ebb` (SQLite), un capítulo por vez | `bsh_boceto.c` | ✅ Oseas 1, Marcos 14 |
| Motor de texto: maquetación justificada, páginas, versículos, enlaces | `bsh_texto.c` | ✅ 2–26 páginas por capítulo, 1–17 ms de maquetado |
| Selector de pasaje (66 libros en rejilla, capítulos) | `bsh_boceto.c` | ✅ (prueba sin pantalla) |
| Panel lateral (con «Guardar en favoritos…» solo si hay versículo) | `bsh_boceto.c` | ✅ captura 15/03 |
| Ajustes de lectura (letra, interlineado, márgenes, justificar, fuente) | `bsh_boceto.c` | ✅ ficha con secciones Biblia / Otros módulos |
| Comentario (`.ebc`) y Diccionario (`.ebd`, artículos, enlaces) | `bsh_modulos.c` | ✅ 12 comentarios y 19 diccionarios recorridos por `BSH_PRUEBA=1` |
| Búsqueda FTS5 (todos/cualquiera/frase/prefijo/avanzada, rangos, teclado) | `bsh_modulos.c` | ✅ |
| Notas (índice `notas_idx` de BSH Notes): lista por pasaje/todas y lectura | `bsh_modulos.c` | ✅ solo lectura |
| Devocional de hoy (archivos de BSH-Touch), fuentes y días | `bsh_modulos.c` | ✅ |
| Favoritos: pantalla de listas | `bsh_modulos.c` | ✅ solo lectura |
| **Favoritos: guardar/quitar en una lista y crear lista nueva** | `bsh_modulos.c` | ✅ **nuevo hoy** (escribe en `bsh_usuario.sqlite`) |
| Ajustes avanzados en pantalla nativa: Módulos, Red, Pantalla, Aplicación | `bsh_modulos.c` | ✅ captura 16 |
| Acerca de, Reiniciar, Salir, Comprobar actualizaciones | `bsh_modulos.c` | ✅ (actualizador probado con curl de mentira) |
| Pantalla de reposo propia y escucha de powerd | `bsh_boceto.c` | ✅ se ve «Kindle en suspensión» al llegar `goingToScreenSaver` |
| Empaquetado reproducible (ZIP + VERSION + actualizador) | `armar.py` | ✅ **nuevo hoy** |

### Lo que se añadió o arregló hoy

1. **Actualizador completo y reproducible**
   - `armar.py` escribe ahora `salida/lvglprueba/VERSION` (de `BSH_VERSION`) y copia
     `bsh-actualizar.sh` a la salida. Antes el ZIP se hacía a mano y le faltaban los dos: en el
     Kindle no existían ni `VERSION` ni el actualizador, así que «Comprobar actualizaciones» no
     podía funcionar. El ZIP de la versión lo hace `paquete()`:
     `salida/BSH-LVGL-0.1.2.zip` con solo los archivos de BSH-LVGL (no los otros binarios de
     `/mnt/us/lvglprueba`).
   - `bsh-actualizar.sh` busca en la lista de releases la última con etiqueta `bsh-lvgl-v*`
     (antes usaba `/releases/latest`, que devolvería una de BSH-Touch cuando la publique) y arma
     la URL con la etiqueta; comprueba que el ZIP descargado trae la versión esperada en
     `VERSION`. Si no hay `VERSION` instalada supone 0.0.0 y ofrece la última.
   - **Reiniciar/actualizar ya no relanza el binario viejo:** `main.c` usaba
     `execl("/proc/self/exe")`; tras actualizar, ese enlace mágico apunta al ejecutable
     *borrado* (el viejo). Ahora guarda la ruta real al arrancar (readlink de `/proc/self/exe`)
     y ejecuta esa ruta, que es el binario nuevo. Probado con «Reiniciar» en el PW3: mismo PID,
     proceso `bshlvgl`, bloque de arranque nuevo en el log.
   - `BSH_VERSION` = **0.1.2**. Textos: «Salir del boceto» → «Salir»; «Acerca de» ya no dice
     «con KOReader».
2. **Favoritos con escritura (paridad con la estrella de BSH-Touch)**
   - Con un versículo resaltado, el panel muestra «Guardar en favoritos…». Abre una tarjeta con
     las listas y su total; lleva ✓ (U+F00C de nerdfonts) delante de las que ya tienen el
     versículo. Tocar una añade o quita (`INSERT OR IGNORE` / `DELETE`), con el mismo esquema
     (`listas`, `favoritos`) que `bsh_usuario.lua`; «Nueva lista…» pide el nombre con el teclado
     en pantalla y crea la lista y el favorito (`INSERT OR IGNORE INTO listas`).
   - La conexión `usr_db` de la pantalla «Favoritos» es `immutable` y se abría una vez: tras
     escribir se cierra para que la próxima lectura vea los cambios.
   - Se añadió `symbols.ttf` (28 px) como respaldo de `f_gr`/`f_gr_b`: Noto Sans no trae ✓ ni ★.
   - El glifo de marca es U+F00C (no U+2713, que tampoco está en symbols.ttf; se veía un cuadro).
3. **Pequeñas defensas:** al leer `bsh_lvgl.pos` se limita `margen` a 0..60 y se valida
   libro/capítulo antes de abrir (un `pos` de otra Biblia ya no deja la pantalla vacía).
4. **`BSH_PRUEBA=1` ya no toca `bsh_lvgl.mod`:** el recorrido llama a `com_elegido`/`dic_elegido`
   con todos los módulos y eso guardaba la última elección. Ahora `guardar_eleccion` no escribe
   durante la prueba. Verificado: el md5 de `bsh_lvgl.mod` es el mismo antes y después.

### 0.1.3: la interfaz se devuelve siempre al salir

Tras una sesión normal el Kindle se quedó sin responder: no había ningún proceso de la app y en
cambio `awesome` (PID 3591) estaba en estado **T** (`do_signal_stop`) —lo había detenido el
lanzador con `killall -STOP awesome`— mientras `cvm`, `JunoStatusBarDriver`, `pillowd`,
`powerd` y `Xorg` estaban bien (el táctil lo tenía Xorg). La app había salido con código 0,
pero el lanzador no llegó a reanudar `awesome`; con el gestor de ventanas detenido la
biblioteca se ve pero no responde. Se recuperó con `killall -CONT awesome` y se comprobó con
toques que la interfaz volvía a navegar.

Cambios para que no vuelva a pasar:
- `lvglprueba.sh`: un `trap 'restaurar' 0` (EXIT) llama a `restaurar()` pase lo que pase. La
  función manda `killall -CONT cvm`, `JunoStatusBarDriver` y `awesome` (siempre, ya no depende
  de las banderas `*_STOPPED`), pone `preventScreenSaver 0`, vuelve a habilitar pillow, muestra
  la barra de estado y abre el inicio. Es idempotente y lo primero son los `killall`, para que
  la interfaz quede viva aunque un `lipc-set-prop` se tarde. Se quitaron las banderas.
- `main.c` (BSHLVGL): al salir, después de `kp_cerrar()`, la app ejecuta
  `killall -CONT cvm JunoStatusBarDriver awesome` como red de seguridad por si el lanzador ya
  no está (p. ej. lo mataron).

Pruebas en el PW3 (0.1.3; `bshlvgl` md5 `008aff4…`, `lvglprueba.sh` md5 `2989947…`):
1. Lanzar → `awesome`, `cvm`, `JunoStatusBarDriver` en T y la app en S (lo esperado).
2. `kill -TERM` a la app → los tres en S, lanzador terminado, log «salida: 0»; toque en
   «Biblioteca» y la página cambia.
3. Lanzar y salir con «Salir» del panel → los tres en S y la app termina con 0.
4. Matar el lanzador con `kill -9` mientras la app corre y luego `kill -TERM` a la app → los
   tres en S gracias a la red de seguridad de la app; el toque en «Biblioteca» responde.
5. Actualizador real desde GitHub: con `VERSION`=0.1.2, `bsh-actualizar.sh` descarga
   `BSH-LVGL-0.1.3.zip`, lo instala y deja `VERSION`=0.1.3 y los md5 del ZIP (rc 0).

### 0.1.4: «Acerca de» renovado

- Letra más grande en toda la pantalla: título 57 px; versión 35; textos 33; datos técnicos 29
  (la revisión final bajó 1 punto a todo: 58/36/34/30 → 57/35/33/29; antes de la 0.1.4 eran
  40 / 28 / 26). Se crean con `fuente_sans(px, negrita)` (nuevo en `bsh_boceto.c`) una sola vez y
  se reutilizan.
- Logo de BSH centrado y grande arriba (`ic_logo_med`, **252 px**: la revisión final lo bajó un
  10 % de los 280 px de la primera versión).
- **Todo el bloque centrado horizontal y verticalmente:** en «Acerca de», `conf_lista` ocupa el
  100 % del alto del área bajo la barra y el flex queda en `LV_FLEX_ALIGN_CENTER` en los dos ejes
  (antes solo horizontal; el contenido iba pegado arriba). Sigue cabiendo en una página.
- El enlace de GitHub lleva delante su logotipo (`ic_github`, del `github.svg` de BSH).
- Créditos al Zig Team con su logotipo oficial (`ic_zig`, de `ziglang/logo`: `zig-mark-neg-black.svg`,
  CC BY-SA 4.0; la nota de licencia está en `iconos/ZIG-LOGO-LICENSE.txt`) y la línea
  «ziglang.org · logotipo CC BY-SA 4.0».
- `bsh_datos.py`: nuevo soporte de `polygon` (lo usa el logo de Zig) y de los indicadores de arco
  pegados al número siguiente en los paths («… 0 0016 8», como en `github.svg`). También acepta
  rutas absolutas de SVG (iconos propios en `nativo/lvgl_kindle/iconos`).
- Comprobado en el PW3 (capturas `pruebas/capturas_2026-12-20/06_acerca_014.png` y la final
  `08_acerca_014_ajustada.png`) y con una
  compilación de prueba para Windows (`_tmp/host`: LVGL para x86_64 con el mismo código de la
  pantalla, simula Ajustes avanzados → Acerca de y vuelca el búfer L8 a PNG). Al salir con
  «Salir» la interfaz queda en S (lanzador 0.1.3 + red de seguridad de la app).
- **Botón de encendido (mismo 0.1.4):** la app dependía solo del evento `goingToScreenSaver` de
  powerd y powerd ignora el botón en varias circunstancias. El syslog lo mostró: a las 19:38–19:39
  `pbisplash::Splash screen is on.  Ignoring power button` y a las 19:57:49
  `pbidb::Power button pressed too quickly(<2000ms)`; solo atiende si está ACTIVE, sin drive
  mode, sin preventScreenSaver, sin splash y fuera del debounce. Ahora `leer_botones()` lee
  `KEY_POWER` (116) directo de event0: pulsación → `entrar_suspension()` (pantalla «Kindle en
  suspensión»); dormida, la pulsación → `salir_suspension()` (reabre entradas, vuelve al lector).
  Esas dos funciones son también las que usan los eventos LIPC (sin doble efecto). Probado en
  el PW3 con `pulsar 116 /dev/input/event0`: log «reposo: pantalla de suspension» + captura
  `10_reposo_por_boton.png`; segundo `pulsar 116` → «reposo: despierto» → Oseas 1
  (`11_despierto_por_boton.png`).
- **Suspensión completa (0.1.4).** El usuario veía la pantalla de suspensión de la app pero la luz
  seguía encendida. Causa: el lanzador hacía `killall -STOP cvm` en 5.x; con cvm parado powerd
  espera 10 s a `com.lab126.kaf frameworkStarted`, se queda en `pbisplash::Splash screen is on`
  e ignora el botón y también `powerButton`. KOReader (`koreader.sh`, STOP_FRAMEWORK=no) no para
  cvm en 5.x: solo awesome/pillow. Ahora `lvglprueba.sh` tampoco lo pausa para bshlvgl.
  Con cvm vivo: botón → powerd `goingToScreenSaver 2` → la app pinta su pantalla → powerd
  SCREEN SAVER → (60 s) READY TO SUSPEND → (59 s) SUSPENDED (se apaga la luz y suspende
  CPU/Wi-Fi). Verificado: `lipc-set-prop -i com.lab126.powerd powerButton 1` (lo mismo que hace
  KOReader en `UIManager:suspend` → `KindlePowerD:toggleSuspend`) → «powerd: goingToScreenSaver 2»
  + «reposo: pantalla de suspension» → estado `screenSaver` → READY → SSH deja de responder al
  suspenderse. Ojo: llamar `powerButton=1` DESPUÉS del goingTo (en screenSaver) despierta; se
  probó y se quitó: KOReader solo lo usa en el arranque del reposo, no tras el evento.
- Verificación completa en el PW3 (21 dic): tras el `powerButton` → screenSaver → SUSPENDED (SSH cae), el despertar con el botón (físico) entra por `reposo: despierto` + `powerd: outOfScreenSaver 1`; estado `active`, luz 10. Con cvm vivo la pantalla quedó intacta (dos capturas separadas 30 s idénticas) y el táctil responde (panel abre y cierra). Captura `pruebas/capturas_2026-12-21/03_lector_tras_despertar.png`. Nota histórica: con el demo de LVGL (11 dic) cvm sí repintó portadas; con BSH-LVGL no se ha visto en esta prueba (30 s).
- **Descarga de devocionales en el nativo (0.1.4).** El módulo Devocional de BSH-LVGL solo leía
  días guardados por BSH táctil: no descargaba nada y «Volver a descargar este día» solo releía.
  Dato: último día guardado 2026-12-19 (feed del 19, 22:49); la red y el parser de BSH táctil
  funcionan (probado con su LuaJIT en el Kindle: feed → entrada 2026-12-21 «Entrégale tu corazón
  a Dios» → API ODB → `Dev.dia` OK). Nuevo `bsh-devdescargar.lua` (luajit + bsh_devocional /
  bsh_odb / dkjson / dump de KOReader): feed → entrada de hoy → API ODB → guarda la clave con
  `dump`, actualiza feed.xml y poda a max_dias; imprime «OK clave título fuente» o «ERR …».
  `bsh_modulos.c`: `dev_descargar()` lo llama por popen; `dev_abrir_fuente()` descarga si el día
  de hoy no está guardado (enciende el Wi-Fi con lipc y espera CONNECTED hasta ~15 s);
  «Volver a descargar este día» ahora descarga de verdad. Probado en el PW3: «devocional:
  2026-12-21 descargado (Entrégale tu corazón a Dios)», archivo 2026-12-21.lua (2666 bytes) y
  pantalla con el día 21 (`pruebas/capturas_2026-12-21/02_devocional_hoy.png`). `armar.py` copia
  el .lua a salida/lvglprueba y lo añade al ZIP.
- **Actualización desde la app verificada (0.1.3 → 0.1.4, 21 dic):** en el PW3 se puso `VERSION`
  en 0.1.3 (simulando una instalación anterior) y en Ajustes avanzados → «Comprobar actualizaciones»
  → log `installed: 0.1.3 / latest: 0.1.4 / A newer version is available: 0.1.4` y la fila pasa a
  «Nueva 0.1.4» (captura 04). Tocando otra vez: `downloading BSH-LVGL-0.1.4.zip` → respaldo
  `bsh-anterior.tgz` → «BSH-LVGL updated to 0.1.4.» → la app se relanza con el binario nuevo
  (mismo PID por execl; el log muestra el arranque) → `VERSION` 0.1.4 y md5 de bshlvgl
  `f746a37eb3d788db97768d8fbef5a63b` (el del ZIP y el desplegado). Otra comprobación →
  `installed: 0.1.4 / latest: 0.1.4 / up to date` → «Al día» (captura 06). Capturas:
  `pruebas/capturas_2026-12-21/04_actualizacion_disponible.png`, `05_lector_tras_actualizar.png`,
  `06_al_dia.png`. Procedimiento para las próximas versiones: subir la release a GitHub y repetir
  esta prueba en la app, dejando antes `VERSION` con la versión anterior si ya está instalada la
  nueva.
- `BSH_VERSION` = **0.1.4**. Publicada en GitHub: commit `a04ed0e` (main) + release
  `bsh-lvgl-v0.1.4` (prerelease) con `BSH-LVGL-0.1.4.zip` (SHA-256
  `0c512a1d9ffcf63cac359420643cb507ebd078359996800e676e82c5f93afc91`).

### 0.1.5: pantalla de inicio con barra de carga

- Al arrancar la app (y al relanzarse tras instalar una actualización o «Reiniciar») se muestra una
  pantalla de inicio mientras carga: logo de BSH (`ic_logo_med`), título «Bible Study Hub» en
  Noto Serif 64, subtítulo «Lectura bíblica sin conexión», barra y «BSH-LVGL 0.1.5» al pie.
- La barra es un `lv_bar` tipo píldora: pista gris clara `0xE3E3E3`, relleno negro con degradado
  horizontal a `0x555555`, `LV_RADIUS_CIRCLE` en las dos puntas y animación de 350 ms
  (`anim_duration`). Debajo, el texto de la fase a la izquierda y el porcentaje a la derecha.
- Fases: 15 % «Preparando las letras…», 32 % «Armando la pantalla…», 50 % «Abriendo la Biblia…»,
  72 % «Buscando tu página…», 100 % «Listo». `carga_paso()` deja correr ~250 ms el
  `lv_timer_handler()` para que avance la animación de LVGL y luego refresca. `carga_quitar()`
  borra la capa de `lv_layer_sys()` y marca `kp_limpiar()` para que el lector salga en un refresco
  completo.
- La pantalla se crea después de leer los TTF pero antes de que existan `f_gr`/etc.: usa sus
  propias fuentes (`letra(&serif_b, 64)`, `letra(&sans_r, 28)` y 26). Con las globales aún a NULL
  caía en la Montserrat de LVGL, que no trae tildes ni «…» (salían cuadros).
- Verificado en el PW3 capturando `/dev/fb0` en bucle cada 150 ms durante el arranque: frames con
  32 %, 50 % y 72 % y luego el lector (`pruebas/capturas_2026-12-21/07..09_pantalla_inicio_*.png`).

### 0.1.6: la carga dura ~4 s, fases nuevas y lema

- La pantalla de inicio dura ahora ~4 s (en 0.1.5 eran ~1,2 s): `carga_paso(pct)` espera a
  `pct * 40 ms` desde que la pantalla quedó visible (`t_carga`, al final de `carga_mostrar`),
  deja correr `lv_timer_handler()` (animación de la barra) y luego refresca; 100 % = 4000 ms y
  se queda hasta 4350 ms para que se vea. Medido en el PW3 con las marcas de los frames:
  09:26:54 → 09:26:58.
- Fases nuevas (en relación con índices, contenido, fuentes y módulos): 15 % «Leyendo los
  índices…», 32 % «Verificando el contenido de la app…», 50 % «Revisando las fuentes internas…»,
  72 % «Comprobando los módulos disponibles…», 88 % «Preparando la lectura…», 100 % «Listo».
  (Sustituyen a las de 0.1.5 «Preparando las letras…» etc.)
- El lema, entre el logo y la barra, es «Herramienta de Estudio Bíblico offline para e-Readers»
  (Noto Sans 28). La fase y el porcentaje pasan a 26 px: el texto más largo mide 492 px y deja
  ~54 px antes del porcentaje (a 28 px tocaba el «72 %»).
- La capa de carga se marca `LV_OBJ_FLAG_CLICKABLE` para que un toque durante la espera no
  llegue al lector que hay debajo.
- Capturas: `pruebas/capturas_2026-12-21/10_pantalla_inicio_016_indices.png`,
  `11_pantalla_inicio_016_modulos.png`, `12_pantalla_inicio_016_listo.png`.

- **Actualización 0.1.5 → 0.1.6 desde la app (21 dic):** con `VERSION` 0.1.5 en el PW3,
  «Comprobar actualizaciones» → `installed: 0.1.5 / latest: 0.1.6 / A newer version is available: 0.1.6`
  → tocar otra vez → descarga `BSH-LVGL-0.1.6.zip`, respaldo, `BSH-LVGL updated to 0.1.6.` → reinicio →
  pantalla de inicio 0.1.6 con las fases nuevas (frame 030: 50 % «Revisando las fuentes internas…»;
  marcas 09:31:51 → 09:31:55 ≈ 4 s) → lector. Evidencia:
  `pruebas/capturas_2026-12-21/13_pantalla_inicio_016_tras_actualizar.png`.
- `BSH_VERSION` = **0.1.6**. Publicada: commit `35e9c51` (main) + release `bsh-lvgl-v0.1.6`
  (prerelease), `BSH-LVGL-0.1.6.zip` (SHA-256
  `786e4c1ad73bc7ea2ec8035ca67f0b59b92a71225f7b93e75c9b9f0f2507428b`).

### 0.1.7: cvm parado de verdad (no repinta) y powerd contento con bsh-kaf.lua

- La 0.1.4 dejó cvm vivo para que powerd atendiera el botón. Pasado un rato, la biblioteca
  (cvm) volvió a pintar sus portadas encima del lector (visto en el PW3 a las 09:34;
  captura `_tmp/capturas/70_estado_actual_016.png`; con el demo de LVGL ya había pasado el 11 dic).
- Solución, la misma que usa KOReader cuando detiene el framework: el lanzador hace
  `stop lab126_gui` (cvm muere → no repinta) y arranca `bsh-kaf.lua` (LuaJIT de KOReader +
  `liblipclua` del sistema, `/usr/lib/lua/liblipclua.so`): se registra como publisher
  «com.lab126.kaf» con la propiedad entera `frameworkStarted=1` y descarga splash/screensaver.
  Es lo que hace `frameworkStopped()` en `device/kindle/device.lua` de KOReader.
  - Los blankets «splash»/«screensaver» se descargan ANTES de parar el framework: después
    blanket ya no existe y `lipc-set-prop` colgaría.
  - Al salir, `restaurar()` mata el ayudante y hace `start lab126_gui` (como KOReader); no
    llama a pillow/appmgrd, el framework arranca de nuevo entero.
  - Ojo: con cvm solo SIGSTOPpeado, `lipc.init("com.lab126.kaf")` da «unable to open lipc
    handle» (el nombre sigue ocupado). Hay que parar lab126_gui de verdad.
- Verificado en el PW3 (21 dic): con lab126_gui parado y bsh-kaf.lua vivo,
  `lipc-get-prop com.lab126.kaf frameworkStarted` → 1; `lipc-set-prop -i com.lab126.powerd
  powerButton 1` → rc 0 al instante (antes: timeout 10 s), `goingToScreenSaver 2` → pantalla
  de reposo → `readyToSuspend` a los 60 s → SUSPENDED (SSH cae).
- Comprobado en el PW3 con el lanzador nuevo (10:21–10:29): arranca la app con `bshlvgl` +
  `luajit bsh-kaf.lua` (cvm ausente; `frameworkStarted=1`); tras 70 s la pantalla seguía
  siendo el lector (sin portadas de la biblioteca). «Salir» → `salida: 0` → `start
  lab126_gui` → splash de Kindle → cvm vuelve → biblioteca (`frameworkStarted=1`). Pero:
  **el ayudante necesita `kill -9`**: el lanzador hace `trap "" TERM` (para no morir con la
  señal del framework) y el luajit hijo hereda SIGTERM ignorado → `kill $KAF_PID` no lo
  mataba, se quedaba con `com.lab126.kaf` y cvm no podía registrarse. Corregido a `kill -9`
  y probado: tras Salir ya no queda luajit y la biblioteca vuelve.
- Incidente del 21 dic 10:15:28: el Kindle se reinició entero justo tras relanzar la app
  mientras `lab126_gui` estaba aún arrancando (`frameworkStarted=0` tras `start`); no se ha
  podido confirmar la causa exacta (no hay mensaje claro en el syslog). Tras el reinicio
  todo quedó normal; evitar relanzar mientras el framework no haya terminado de arrancar.

### 0.1.8: «Ajustes de lectura...» del menú ⋮ del devocional va a la ficha (sección Otros módulos)

- Antes: `dev_menu_elegido()` (bsh_modulos.c) llamaba a `abrir_ajustes_avanzados()`; por eso la
  opción «Ajustes de lectura...» del menú de 3 puntos llevaba a los Ajustes avanzados del sistema.
- Ahora: nueva función pública `abrir_ajustes_lectura(int seccion)` en `bsh_boceto.c` (declarada
  en `bsh_comun.h`): `fic_sec = seccion ? 1 : 0; fic_vista = 0; fic_dibujar();`. El menú del
  devocional llama con `1` (Otros módulos).
- Probado en el PW3 (0.1.8): ⋮ del devocional → «Ajustes de lectura...» → la ficha «Ajustes de
  lectura» sale con la píldora **Otros módulos** resaltada y el texto «Se verá en comentarios,
  diccionarios y notas»; «Listo» cierra y vuelve al devocional del día.
  Capturas: `pruebas/capturas_2026-12-21/17_menu_devocional_018.png`,
  `18_ajustes_lectura_otros_modulos_018.png`, `19_tras_listo_018.png`.

### 0.1.9: sin parar el framework (cvm vivo) y protector contra sus repintados

- **El usuario rechazó el reinicio del framework.** Cada `stop lab126_gui` dejaba dumps enormes:
  KPPMainAppV2 crash tgz+txt (~3 MB cada uno) a las 09:36, 10:21, 10:27, 10:38 y 10:51, y
  BootActionsApplication `.core` (47 MB ×2) + crash tgz/txt a las 10:12 y 10:14, en `/mnt/us` y
  `/mnt/us/documents` (~114 MB). Se borraron todos.
- **El lanzador vuelve al de la 0.1.6:** cvm se queda corriendo. Ya no se hace `stop lab126_gui`
  ni se arranca `bsh-kaf.lua` (el archivo queda en el paquete pero no se usa) y al salir no se
  hace `start lab126_gui`: solo killall -CONT (no-op), pillow enable y appmgrd home. Matar y
  relanzar la app deja el mismo PID de cvm (25544) -> sin reinicio del framework.
- **Protección contra el repintado de cvm dentro de la app** (bucle principal de `main.c`):
  cada 700 ms `kp_fb_ajeno()` (kindle_pantalla.c) compara una muestra dispersa de palabras
  (filas cada 37 px, columnas cada 53 px) del mmap de /dev/fb0 con el búfer de LVGL (`buf_lv`,
  lo último que pintó la app). Si difiere -> `fprintf("fb: otro repintó (cvm); repinto la app")`
  -> `kp_fb_restaurar()`: copia el búfer de LVGL al framebuffer y pide refresco de pantalla
  completa (AUTO). No se toca la invalidación de LVGL.
  - Comparar TODO el fb (1,55 MB) cada 700 ms costaba ~30 % de CPU: el mmap del framebuffer no
    es cacheado. Con la muestra dispersa queda en ~1 %. (Se vio por utime de /proc: 4090→4244
    en 5 s; después 56→61 en 5 s.)
  - Invalidar desde fuera de `lv_timer_handler` (screen+top+sys, o screen+top+kp_limpiar) dejaba
    el temporizador de refresco de LVGL girando al ~30 %: se descartó por la copia directa.
  - Probado en el PW3 con `dd if=/dev/zero of=/dev/fb0 bs=1088 count=200` (simula a cvm): el log
    muestra la línea, la pantalla vuelve al lector (capturas 20 y 21) y el CPU sigue en ~1 %.
- Capturas: `pruebas/capturas_2026-12-21/20_019_lector_cvm_vivo.png`,
  `21_019_tras_repintado_restaurado.png`.

### Cómo se verificó

- `python armar.py` → OK con Zig 0.17.1; `bshlvgl` 2.855.264 bytes (2.788 KB), ZIP 0.1.2 de
  3.512.436 bytes (3.430 KB); hash del binario desplegado = hash local (`80eabb9…`).
- `BSH_PRUEBA=1 ./bshlvgl` en el PW3 → rc 0. Primer cuadro (sin EPDC) 37 ms; Oseas 1: 11
  versículos, 2 páginas, 3 ms de maquetado; Salmos 119: 176 versículos, 26 páginas, 17 ms
  (47 ms con el cuadro); paso de página 20–30 ms (sin EPDC). 12 comentarios y 19 diccionarios.
- En aparato con capturas de `/dev/fb0` y toques de `/mnt/us/consola/tocar`: lector, selección
  de versículo, panel con/sin la fila nueva, tarjeta de favoritos, añadir (`Oseas 1:1` a
  «promesas», `Marcos 14:2` a «Fe»), quitar, crear lista «Fe» con el teclado, cerrar tocando
  fuera, Ajustes avanzados nativos, Reiniciar.
- `bsh-actualizar.sh --check` en el PW3 con la red real: instalada 0.1.2, última publicada
  0.1.1 → «up to date», rc 10. Con `VERSION` 0.1.0 de mentira → rc 11 «nueva 0.1.1».
  Instalación completa con un `curl` de mentira y el ZIP 0.1.1 publicado (con VERSION añadido):
  descarga → unzip → comprobación de versión → respaldo `bsh-anterior.tgz` → copia → `VERSION`
  = 0.1.1, rc 0.
- **Publicada como pre-release:** https://github.com/Lmart89/Bible-Study-Hub/releases/tag/bsh-lvgl-v0.1.2
  (etiqueta `bsh-lvgl-v0.1.2`, asset `BSH-LVGL-0.1.2.zip`, SHA-256
  `56b151bcd955bd5d621c03789ecd1bdbbbb46b8fc5fb6ba98df84cd67ba61525`). Comprobado descargando el
  asset con `gh`: el hash coincide y el ZIP trae el lanzador nuevo, `VERSION` = 0.1.2 y
  `bsh-actualizar.sh`. Los Kindle que tengan el 0.1.1 no traen actualizador: esa primera vez
  hay que copiar a mano `bshlvgl`, `bsh-actualizar.sh`, `VERSION`, `lvglprueba.sh` y el nuevo
  `documents/BSH-LVGL.sh`; las siguientes ya se instalan desde «Comprobar actualizaciones».
- **Lanzador nuevo de la biblioteca:** `armar.py` lo genera con el icono de Bible Study Hub
  (la línea `# Icon:` del lanzador de BSH-Touch) y encabezados `# Name: Bible Study Hub` /
  `# Author: LVGL` (la biblioteca muestra el Author como subtexto). Archivo
  `salida/documents/BSH-LVGL.sh` (6.045 bytes), copiado también a `/mnt/us/documents/BSH-LVGL.sh`
  del PW3 y dentro del ZIP.
- **Publicada la 0.1.3 como pre-release:** https://github.com/Lmart89/Bible-Study-Hub/releases/tag/bsh-lvgl-v0.1.3
  (asset `BSH-LVGL-0.1.3.zip`, 3.512.791 bytes, SHA-256
  `d1e40de90c17502ed7b02646d2e3585a895c1552073b5d36869cc81d0952205e`). Es la que dejó el
  actualizador instalada en el PW3 tras la prueba 5.

### Lo que hay que saber

- El lanzador deja a la app el reposo: al llegar `goingToScreenSaver` pinta su pantalla y entra
  en `dormido`; powerd sigue y apaga el Wi-Fi. Despertar es con el botón de encendido (un
  `pulsar 116` por SSH **no** despertó). Con la app dormida el SSH no responde; es normal.
- Tras un reinicio del Kindle, la primera vez que se lanza por SSH se vio
  `EVIOCGRAB … Resource busy` en el log; aun así los toques funcionaron en esa sesión.
- **Un `Bus error` (SIGBUS, salida 135) una sola vez**: tras usar la tarjeta de favoritos
  (añadir, crear lista con teclado, quitar) y tocar fuera, abrir el panel y entrar en
  Ajustes avanzados. No se pudo reproducir después haciendo el mismo recorrido ni con
  «Reiniciar»; queda pendiente de investigar si vuelve. El crash dejó el táctil en un estado
  en el que los toques siguientes fueron a la interfaz del Kindle; se recuperó reiniciando.
- La app se cierra sola a los 15 min sin tocar (y entonces el lanzador devuelve la pantalla).
- No probado en esta tanda: PW4 y K4 (el binario es el mismo), actualizar desde el botón de la
  UI (sí el script), «Opciones de pantalla» y «Opciones de red» interactuando.

## Lo que falta para igualar a BSH-Touch (siguiente trabajo)

1. **Notas editables.** Hoy solo se leen (listas y nota). En BSH-Touch las notas son archivos
   `.md` en `/mnt/us/BSH Notes` indexados en `notas_idx`; crear/editar desde BSH-LVGL exige
   escribir el `.md` con las marcas de `bsh_marcas` y actualizar el índice (y sus triggers FTS).
   Es la pieza más grande que queda.
2. **Administrar módulos de verdad.** La pantalla nativa solo lista Biblias/comentarios/
   diccionarios; faltan elegir otra carpeta, importar por Wi-Fi (servidor web de BSH-Touch) y
   gestionar/borrar módulos. También falta poder cambiar la Biblia activa (hoy siempre RV1960).
3. **Detalles de paridad**: copiar versículo, borrar/renombrar listas de favoritos, fuentes
   adicionales de devocionales, pantalla de reposo personalizable (la ficha ya guarda la
   opción, la pantalla de reposo de BSH-LVGL es fija), «Acerca de» con GitHub, reinicio y
   actualización desde la UI conectados al paquete nuevo.
4. **Rendimiento**: medir en PW3 con EPDC (los tiempos de hoy son sin EPDC); posibles mejoras:
   cachear el capítulo maquetado, reutilizar fuentes entre cambios de ajustes, reducir los
   avisos de API obsoleta de LVGL (`lv_obj_add_flag` → `lv_obj_set_hidden`, etc.).
5. **Pruebas**: añadir a `BSH_PRUEBA=1` un recorrido de favoritos con una base temporal
   (`BSH_USUARIO`) y mantener publicadas las versiones (0.1.2 y 0.1.3 ya están como
   pre-release).

## Herramientas de prueba (en `pruebas/`)

- `captura.py [nombre]` — captura `/dev/fb0` del Kindle por SSH (gzip) a `_tmp/capturas/*.png`.
- `kssh.py 'orden'` — ejecuta una orden en el Kindle mandándola por stdin de `sh` (evita el
  problema de comillas del ssh de Windows); `--tocar X Y [X2 Y2]`, `--tail N`.
- `nativo/consola/pruebas/tocar.c` → `/mnt/us/consola/tocar` (toques y deslizamientos).
- `pruebas/pulsar.c` → `pulsar CÓDIGO [dispositivo]` (teclas).
- El registro de la app está en `/mnt/us/lvglprueba/bshlvgl.log`;
  posición y ajustes en `bsh_lvgl.pos`, `bsh_lvgl.mod`, `bsh_lvgl.bus`, `bsh_lvgl.pantalla`.
