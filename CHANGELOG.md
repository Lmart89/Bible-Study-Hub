# Cambios

## BSH-LVGL 0.1.9 (alfa) — 2026-12-21

- **Ya no se reinicia el framework del Kindle.** Se vuelve al lanzador que deja `cvm` vivo (sin
  `stop/start lab126_gui` ni `bsh-kaf.lua`): los reinicios provocaban dumps de KPPMainAppV2 y
  BootActionsApplication (se borraron, ~114 MB).
- **Protección contra el repintado de cvm dentro de la app:** cada 700 ms se compara una muestra
  dispersa de `/dev/fb0` con el búfer de LVGL; si otro (cvm) pintó encima, se copia el búfer al
  framebuffer y se refresca la pantalla (`kp_fb_ajeno` / `kp_fb_restaurar`). Leer todo el mmap
  (no cacheado) costaba ~30 % de CPU; con la muestra queda ~1 %.
- Paquete: `BSH-LVGL-0.1.9.zip` de la release `bsh-lvgl-v0.1.9` (prerelease).

## BSH-LVGL 0.1.8 (alfa) — 2026-12-21

- **«Ajustes de lectura...» del menú ⋮ del devocional:** antes llevaba a los Ajustes avanzados del
  sistema; ahora abre la ficha de **Ajustes de lectura** directamente en la sección **Otros
  módulos** (nueva `abrir_ajustes_lectura(seccion)` en `bsh_boceto.c`). «Listo» cierra y vuelve
  al devocional del día.
- Paquete: `BSH-LVGL-0.1.8.zip` de la release `bsh-lvgl-v0.1.8` (prerelease).

## BSH-LVGL 0.1.7 (alfa) — 2026-12-21

- **Arregla que la biblioteca se pintara encima del lector:** la 0.1.4 dejó `cvm` vivo para que
  powerd atendiera el botón de encendido, y a los minutos cvm volvía a dibujar sus portadas
  sobre la app. Ahora el lanzador para el framework (`stop lab126_gui`, como KOReader con
  `--framework_stop`) y arranca `bsh-kaf.lua` (LuaJIT + liblipclua): se registra como
  `com.lab126.kaf` con `frameworkStarted=1` para que powerd siga atendiendo el botón y la
  propiedad `powerButton` (suspensión completa). Al salir: `kill -9` del ayudante (el lanzador
  ignora SIGTERM y el hijo lo hereda) y `start lab126_gui`.
- Paquete: `BSH-LVGL-0.1.7.zip` de la release `bsh-lvgl-v0.1.7` (prerelease).

## BSH-LVGL 0.1.6 (alfa) — 2026-12-21

- **La pantalla de inicio dura ~4 s** (antes ~1,2 s), para que se pueda ver: el porcentaje marca
  el tiempo (100 % = 4000 ms) y se queda un momento en «Listo» antes de pasar al lector.
- **Fases relacionadas con lo que se carga:** «Leyendo los índices…» (15 %), «Verificando el
  contenido de la app…» (32 %), «Revisando las fuentes internas…» (50 %), «Comprobando los
  módulos disponibles…» (72 %), «Preparando la lectura…» (88 %) y «Listo» (100 %).
- **Lema nuevo** entre el logo y la barra: «Herramienta de Estudio Bíblico offline para
  e-Readers». Fase y porcentaje a 26 px para que no se peguen.
- Paquete: `BSH-LVGL-0.1.6.zip` de la release `bsh-lvgl-v0.1.6` (prerelease).

## BSH-LVGL 0.1.5 (alfa) — 2026-12-21

- **Pantalla de inicio con barra de carga:** al arrancar la app, y al relanzarse tras instalar
  una actualización o pulsar «Reiniciar», se muestra el logo de BSH, «Bible Study Hub», y una
  barra tipo píldora con relleno negro degradado, fase y porcentaje de la carga (15 → 32 → 50 →
  72 → 100 %). Al terminar se pasa al lector. La barra es un `lv_bar` redondeado, con animación.
- Paquete: `BSH-LVGL-0.1.5.zip` de la release `bsh-lvgl-v0.1.5` (prerelease).

## BSH-LVGL 0.1.4 (alfa) — 2026-12-21

- **Pantalla «Acerca de» renovada:** logo de BSH centrado y textos más grandes (todo centrado
  horizontal y verticalmente), enlace de GitHub con su logotipo y créditos al Zig Team con el
  logotipo oficial de Zig (CC BY-SA 4.0).
- **Suspensión completa:** el lanzador ya no pausa `cvm` en firmware 5.x (como KOReader); con cvm
  pausado, powerd se quedaba en «Splash screen is on» e ignoraba el botón de encendido, y la app
  solo pintaba su pantalla de reposo sin apagar la luz ni el sistema. Ahora el botón (o
  `powerButton`) llega a SCREEN SAVER → READY TO SUSPEND → SUSPENDED; la app sigue atendiendo
  `KEY_POWER` directamente.
- **Devocional del día desde la app nativa:** al abrir una fuente sin el día de hoy lo descarga
  (feed → API de ODB → `<clave>.lua`, mismo formato que BSH táctil) con el LuaJIT y los módulos de
  KOReader, y enciende el Wi‑Fi si hace falta. «Volver a descargar este día» ahora descarga de
  verdad.
- Paquete: `BSH-LVGL-0.1.4.zip` de la release `bsh-lvgl-v0.1.4` (prerelease).

## BSH-LVGL 0.1.3 (alfa) — 2026-12-20

**Bible Study Hub nativo**: el port de la app a C + LVGL 9.6 + SQLite, **sin KOReader**. El código y las
instrucciones para armarlo están en [`nativo/lvgl_kindle/`](nativo/lvgl_kindle/) (ver `LEEME.md` y `ESTADO.md`).
Es una versión alfa para Kindle PW3/PW4; lee los mismos datos de `/mnt/us/bsh-touch` (RV1960, comentarios,
diccionarios, notas, favoritos). Paquete: `BSH-LVGL-0.1.3.zip` de la release `bsh-lvgl-v0.1.3`.

- **La interfaz del Kindle no queda colgada al salir:** el lanzador `lvglprueba.sh` reanuda siempre `awesome`,
  `cvm` y la barra de estado con un `trap EXIT` (sin depender de banderas); la app, tras `kp_cerrar()`, hace
  `killall -CONT …` como red de seguridad si el lanzador ya no está.
- **Favoritos editables:** con un versículo resaltado, «Guardar en favoritos…» permite añadir o quitar el
  versículo en las listas y crear listas nuevas con el teclado. Escribe en la misma `bsh_usuario.sqlite` de
  BSH-Touch.
- **Actualizador:** Ajustes avanzados → «Comprobar actualizaciones» usa `bsh-actualizar.sh` y `VERSION`
  (incluidos en el paquete); busca la última release `bsh-lvgl-v*` y comprueba la versión del ZIP. «Reiniciar»
  y la actualización relanzan el binario nuevo.
- **Lanzador de la biblioteca** con el icono de Bible Study Hub y subtexto «LVGL».
- Lector RV1960 con motor de texto propio (páginas, justificado, tamaños, márgenes), selector de pasaje,
  búsqueda FTS5 con teclado en pantalla, comentario, diccionario, notas (lectura), devocional, favoritos,
  ajustes de lectura y ajustes avanzados nativos (módulos, red, pantalla, actualizar, reiniciar, acerca de,
  salir).
- Pruebas: `BSH_PRUEBA=1` (sin pantalla); `pruebas/captura.py` y `pruebas/kssh.py` para capturas y órdenes
  por SSH.

## 2.0 (legacy) — 2026-11-30

**La versión legacy pasa a la 2.0, sobre el KOReader legacy instalado**, para los Kindle sin pantalla táctil (Kindle 4,
Kindle 5 sin táctil…). La del **Kindle 3** sigue aparte, en la carpeta `bsh-k3/` (1.24), porque tiene música, radio
y teclado físico.

- **Sobre el KOReader instalado:** la app es solo su carpeta (`/mnt/us/bsh-legacy`, menos de 1 MB más los módulos) y
  se abre desde KUAL («Bible Study Hub»). No modifica ningún archivo de KOReader.
- **Más fácil de leer:** los textos secundarios (encabezados, ayudas, avisos) en negro y negrita, las opciones en
  negrita y las líneas que separan las secciones más marcadas.
- **Panel lateral reorganizado:** Ir a pasaje, Buscar, Comentario, Diccionario, Notas, Devocional de hoy, Favoritos,
  Ajustes de lectura y Ajustes avanzados, y abajo «Para salir presione Back». Guardar en favoritos, desde Favoritos
  (Menu).
- **Ajustes de lectura como ficha flotante:** filas iguales (tamaño, tipo de letra, interlineado, márgenes,
  alineación, márgenes a medida), con el D-Pad: ◀ ▶ cambian el valor.
- **Vista previa de versículos** con el mismo estilo, sin ✕, con el alto justo para el texto y por páginas si no
  cabe. Muestra el **pasaje entero** de los enlaces con rango («Juan 2:23-25»), también en comentarios, diccionarios
  y notas.
- **Notas con dos pestañas:** las del pasaje abierto y todas, en tarjetas, con «+ Nueva nota» a mano.
- **«Reiniciar»** (Ajustes avanzados) reinicia la app entera: carga los archivos nuevos sin salir.

## 2.0 (touch) — 2026-11-30

**Bible Study Hub 2 cambia cómo funciona la versión touch:** ya no hace falta una copia propia de KOReader ni
modificar ningún archivo de KOReader. La versión legacy sigue en la 1.24. Desde ahora hay dos ramas, **bsh-touch**
(Kindle con pantalla táctil) y **bsh-legacy** (sin pantalla táctil), sin nombres de modelo: la compatibilidad la
da KOReader. La app se llama solo Bible Study Hub.

- **Sobre el KOReader instalado:** la app es solo su carpeta (`/mnt/us/bsh-touch`, unos 0,5 MB más los módulos) y funciona
  con el KOReader ya instalado en el Kindle (`/mnt/us/koreader`). El lanzador `bsh.sh` busca KOReader y
  `bsh_arranque` cambia su arranque solo en memoria. Los ajustes de la app van en su carpeta (`KO_HOME`) y KOReader
  no se toca. La carpeta de la app no recibe las carpetas del lector de KOReader (`clipboard`, `ota`, `plugins`…).
- **De la 1.x a la 2.0:** la primera vez trae los ajustes, favoritos y respaldos de la 1.x (`/mnt/us/biblestudyhub`);
  la 1.x queda archivada en la etiqueta `bsh-touch-v1.14`. Si la carpeta de módulos elegida ya no existe, usa
  `app/data`. Si la carpeta de módulos elegida ya no existe, usa `app/data`.
- **Avisos claros:** si no encuentra KOReader, o si la app se cierra por un error, lo dice en la pantalla y lo deja
  en `arranque.log`. Con otra versión de KOReader avisa una vez y abre.
- **«Acerca de» con la versión real:** muestra la versión instalada (`app/version.txt`), no la «alfa 11» del plugin
  de antes.
- **El panel se abre sin Biblia:** con la carpeta de módulos vacía, el menú ☰ muestra Ajustes avanzados y Salir,
  para elegir o importar los módulos.
- README principal en inglés (`README.md`) y en español (`README.es.md`), con cómo funciona y los requisitos.
- El repositorio pasa de `kindle-pw3/` y `kindle-k3/` a `bsh-touch/` y `bsh-legacy/`; los paquetes de la rama táctil
  se llaman `bsh-touch-<versión>.tar`.

## 1.24 (legacy) — 2026-11-28

El Paperwhite 3 sigue en la 1.14.

- **Panel lateral con todas las opciones**: con Música, Radio y el Devocional, el panel de la Biblia ya no cabía en
  la pantalla y las últimas opciones («Ajustes avanzados…», «Salir») quedaban fuera. Ahora muestra las opciones por
  tandas, con «▼ más opciones» abajo y «▲ más opciones» arriba. El D-Pad pasa a la tanda siguiente desde la última
  opción visible y vuelve a la anterior desde la primera; desde «Salir», abajo vuelve al principio. Si todas caben, el
  panel se ve como antes.

## 1.23 (legacy) — 2026-11-28

El Paperwhite 3 sigue en la 1.14.

- **Radio por internet**: nueva fila en el panel lateral que abre la radio directamente, sin pasar por
  el reproductor de música (también desde el menú del reproductor). Ocho emisoras sugeridas y probadas
  en el K3: BBN Radio Español, BBN Radio English y seis canales de Abiding Radio (Instrumental, Sacred,
  Bluegrass Hymns, Quiet Meditations, Kids y Seasonal). Pantalla con la emisora, el estado (en vivo,
  conectando, detenida), el tiempo escuchado y el volumen; teclas de página para cambiar de emisora;
  menú con apagado programado, volumen, volver a la música local y detener.
- El curl del propio Kindle descarga el stream y `gst-launch` lo reproduce en un proceso aparte con el
  decodificador AAC del K3: si se cae, vuelve en 1 s, y si se corta la red, reconecta solo.
- Las emisoras de BBN usan HE-AAC, que el decodificador del K3 no lleva del todo bien: pueden tener
  cortes breves (un segundo o menos), y la pantalla lo avisa.
- El volumen de la radio es el del sistema: cambia sin cortes y vuelve a su valor al detener la radio.

## 1.22 (legacy) — 2026-11-28

El Kindle 3 pasa de la 1.8 a la 1.22. El Paperwhite 3 sigue en la 1.14.

- **GitHub en «Acerca de»** (1.9), **pantalla de actualización con barra de carga** (1.10), los mismos de la 1.14 del
  PW3.
- **Ajustes avanzados sin la ✕** (1.11): en el K3 no se puede tocar; Back vuelve y Menu cierra todo. El título de la
  barra va centrado en su recuadro. Los nombres de los libros también se reconocen en inglés.
- **Devocional de hoy** (1.12): la misma función del PW3 (feeds RSS y Atom, Nuestro Pan Diario, fuentes editables y
  días guardados), manejada con el teclado y el D-Pad.
- **Música** (1.13): reproductor de los MP3 de la carpeta `music/` del Kindle con el audio del propio K3 (parlantes
  y Jack). Un motor aparte (`bsh_k3_musica_motor`) maneja GStreamer, así la música sigue sonando mientras se lee.
  Pantalla «Ahora suena» con portada, progreso, cinco botones y «A continuación»; lista de canciones con «Todo» y
  «Aleatorio»; menú con apagado programado, volumen, repetir, aleatorio, ir al minuto y detener. Teclas en cualquier
  pantalla: Alt + Espacio reproducir / pausa, Alt + F siguiente, Alt + M abrir el reproductor, y las teclas de
  volumen.
- **Sonido estable** (1.14–1.16): sin cortes ni esperas al pausar mientras BSH está ocupado (el motor tiene más
  prioridad y la pausa cierra la tubería de audio).
- **Sin la lentitud de larga duración** (1.17): tras unos 20 minutos, cada pintado pasaba de ~1 s a ~30 s porque el
  montón de memoria llenaba la zona donde LuaJIT pone su código compilado. Ahora se reserva esa zona al abrir BSH
  (`bsh_k3_jit`). Probado durante horas sin lentitud.
- **Reproductor más rápido** (1.18–1.21): solo se repinta lo que cambia (botón, fila, progreso); la pantalla se
  guarda en memoria y vuelve al instante al cerrar el menú; los botones y la portada son iconos SVG que se dibujan
  una vez y luego se copian (el reproductor se abre en ~2 s en lugar de ~4,4 s).
- **«Acerca de» del reproductor** (1.22): en el menú de la música, con el logo del K3 Audio Player, el autor, la
  dirección de GitHub y la carpeta de música, las canciones y el registro del motor.

## 1.14 (touch) — 2026-11-17

El Kindle 3 sigue en la 1.8 en este repositorio.

- **Devocional de hoy** (1.10): nueva fila en el panel del lector. Descarga el devocional del día desde el feed de cada
  fuente («Leyendo la Biblia» de Coalición por el Evangelio de inicio) y lo muestra limpio, con estilo para tinta
  electrónica. Las citas abren una vista previa del versículo y las lecturas abren el capítulo en la Biblia. Los días
  se guardan para leerlos sin conexión; se puede elegir otro día, deslizar entre días y mostrar el texto de las lecturas.
- **Editar fuentes** (1.11): nombre, autor, dirección del feed (se comprueba al cambiarla), cuántos días se guardan,
  orden de la lista, comprobar el feed, borrar lo guardado y quitar la fuente.
- **Progreso de la actualización** (1.12): la pantalla para recibir actualizaciones muestra el logo, una tarjeta
  redondeada con la dirección y el código, el estado arriba y una barra de carga redondeada; botón Cancelar suavizado.
- **Feeds Atom** (1.13): se leen feeds Atom (por ejemplo adevotion.org), se siguen las redirecciones de http a https y
  se reconocen los nombres de los libros en inglés.
- **Nuestro Pan Diario** (1.14): texto completo desde la API pública de odb.org, con el pasaje, el versículo clave,
  «Reflexiona y ora» y «La Biblia en un año»; «Fuentes sugeridas…» para añadir las fuentes conocidas.
- **GitHub en «Acerca de»** (1.9): la dirección del repositorio bajo la descripción.

## 1.8 — 2026-11-16

Primera versión publicada. Las dos versiones (Paperwhite 3 y Kindle 3) comparten el mismo núcleo.

- Nombres de archivos unificados: núcleo `bsh_*`, capas `bsh_pw3_*` y `bsh_k3_*`; datos en `bsh_usuario.sqlite` y
  `bsh.conf`. `bsh_migracion` pasa automáticamente los datos y ajustes de versiones anteriores sin sobrescribir.
- Búsqueda con alcance (*Dónde*) y modo (*Cómo*), conteo por libro y vista previa del versículo con las palabras
  resaltadas.
- Ajustes avanzados por categorías: módulos (importar por Wi-Fi o desde el Kindle), red, pantalla (contraste, modo
  nocturno, luz, tiempo de reposo), actualizaciones y aplicación.
- Actualización por Wi-Fi con servidor propio, barra de avance, comprobación SHA-256 y vuelta a la versión anterior.
- Barra superior con reloj, Wi-Fi y batería; pantalla de reposo propia.
- PW3: panel lateral deslizable con búsqueda, favoritos, ajustes y Salir; deslizar a los lados cambia de capítulo.
- K3: control completo con teclado y D-Pad, editor de notas con botones de formato, importación de bosquejos de Word.
