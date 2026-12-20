# BSH-LVGL: estado del port nativo de Bible Study Hub

Revisión hecha el **2026-12-20** sobre `nativo/lvgl_kindle` (código C + LVGL 9.6, sin KOReader)
y comprobada en el **Kindle PW3** de pruebas (5.16.2.1.1, EPDC PW2, 1072×1448, SSH en el 2222).

BSH-Touch es la app Lua que corre dentro de KOReader (`bible_study_hub`); BSH-LVGL es su port
nativo: el mismo lector y los mismos módulos, pero con pantalla, tinta, táctil y texto propios.
Los dos leen **los mismos datos** del Kindle (`/mnt/us/bsh-touch/...`), así que se puede pasar de
uno a otro sin convertir nada.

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
