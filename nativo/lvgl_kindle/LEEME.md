# LVGL en el Kindle

Prueba de [LVGL](https://github.com/lvgl/lvgl) 9.6.0 compilado para los Kindle ARMv7 de coma flotante por hardware (PW3, PW4, K4), con el mismo Zig que la Consola.

## Cómo se arma

1. Baja LVGL a `nativo/terceros/` (esa carpeta no va al repo):
   - https://github.com/lvgl/lvgl/archive/refs/tags/v9.6.0.zip → `terceros/lvgl-9.6.0/`
   - https://github.com/lvgl/lvgl_pro/archive/refs/heads/master.zip → `terceros/lvgl_pro-master/` (opcional, ver abajo)
   - https://www.sqlite.org/2026/sqlite-amalgamation-3550000.zip → `terceros/sqlite-amalgamation-3550000/`
     (para BSH-LVGL; SHA3-256 d1ae05ff834bde94ce8d795034d3727ea12fae09711b96703539ba580b824214)
2. Ejecuta `python armar.py`. El script:
   - genera `lv_conf.h` a partir de la plantilla oficial y cambia solo los ajustes de la lista `AJUSTES`;
   - compila los 483 `.c` de LVGL en paralelo (en `obj/`, y los reutiliza si no cambiaron);
   - enlaza todo estático: el binario pesa unos 750 KB.
3. Copia `salida/lvglprueba/` a `/mnt/us/lvglprueba/`. Para lanzarla, copia `salida/documents/LVGL prueba.sh` a `/mnt/us/documents/` (PW3/PW4) o `salida/extensions/lvglprueba/` a `/mnt/us/extensions/` (KUAL, K4).

Sin táctil (K4), la cruceta mueve el foco entre los controles y el centro los pulsa. Atrás o Inicio cierran la app.

## Piezas

| Archivo | Qué hace |
| --- | --- |
| `kindle_pantalla.c` | Driver de pantalla propio. LVGL dibuja en L8 (gris de 8 bits) en un búfer en RAM (modo DIRECT). Al final de cada cuadro el driver copia al fb solo lo que cambió y pide un único refresco parcial AUTO, sin destello. La primera vez hace un refresco completo GC16. Detecta la estructura del EPDC (PW2, Zelda o Rex) y einkfb (K3/K4, invertido). Al salir devuelve la pantalla que había. |
| `main.c` | Toma el táctil en exclusiva (`EVIOCGRAB`) y se lo pasa al driver evdev de LVGL. Carga Noto Sans con Tiny TTF para tener tildes y ñ, y arma una pantalla de prueba. Se sale con el botón «Salir», con un botón físico o tras 5 minutos sin tocar. |
| `pruebas/pulsar.c` | Inyecta la pulsación de un botón (`pulsar 108`), para probar por SSH en Kindles sin táctil. Hermana de `tocar` de la Consola. |
| `lvglprueba.sh` | Lanzador copiado del de la Consola: pausa pillow, awesome y la barra de estado (cvm en el K4), y al salir los restaura. |

## Por qué no se usa el driver `lv_linux_fbdev` de LVGL

Escribe en `/dev/fb0`, pero no conoce la tinta electrónica: nunca pide el refresco al EPDC, así que en el Kindle no se vería nada. Tampoco invierte los colores del einkfb.

## LVGL Pro

LVGL Pro es un editor de escritorio, con una herramienta de línea de órdenes (`lvglpro`), que convierte interfaces escritas en XML a código C normal de LVGL. Ese C se compila junto a este proyecto sin cambios: solo hay que llamar a la función de la pantalla generada en lugar de `construir()`.

## Kindle 3 (sin probar)

`python armar.py --k3` arma `salida-k3/` para el K3 (ARMv6, coma flotante por software). El driver ya acepta el framebuffer einkfb de 4 bits del K3; falta probarlo en el aparato.

## Demo de widgets

`armar.py` también arma `lvgldemo`: la demo oficial de widgets de LVGL (pestañas Profile, Analytics y Shop), con Noto Sans escalada a los ppp de la pantalla y un botón «Salir». Se lanza con `lvglprueba.sh lvgldemo` o desde «LVGL demo» en la biblioteca. Las letras se cambian en una copia de `lv_demo_widgets_components.c` que `armar.py` parchea en `obj/`; el original de LVGL no se toca.

## BSH nativo (boceto)

`bshlvgl` (en `salida/lvglprueba/`, se abre con «BSH-LVGL» en la biblioteca o `lvglprueba.sh bshlvgl`)
es Bible Study Hub en LVGL: en la versión 1.0 abre en la portada tipo tableta **BSH Inicio** y,
desde ella, el lector y los módulos. Lee la RV1960 desde `rv1960.ebb` (SQLite; ver `bsh_datos.py`
y `bsh_iconos.c`), con el motor de texto `bsh_texto.c`. Tiene el lector, el selector de pasaje, la
ficha de Ajustes de lectura, el comentario, el diccionario, las notas, el devocional de hoy, los
favoritos y los ajustes avanzados (`bsh_modulos.c`), y la búsqueda en la Biblia (FTS5, todas las
palabras) con el teclado en pantalla (`teclado_kindle.c`).

- **Favoritos editables:** con un versículo resaltado, el panel muestra «Guardar en favoritos…»:
  lista las listas (con ✓ en las que ya está), añade o quita el versículo y crea listas nuevas con
  el teclado. Escribe en la misma `bsh_usuario.sqlite` que BSH-Touch (`listas`, `favoritos`).
- **Ajustes avanzados nativos** (módulos, red, pantalla, actualizar, reiniciar, acerca de, salir).
  «Comprobar actualizaciones» usa `bsh-actualizar.sh` + `VERSION`, que `armar.py` copia a la salida.
- **Paquete de la versión:** `armar.py` deja `salida/BSH-LVGL-<versión>.zip` (solo los archivos de
  BSH-LVGL: `bshlvgl`, `lvglprueba.sh`, `bsh-actualizar.sh`, `VERSION`, las letras y el lanzador)
  para subirlo a GitHub Releases con la etiqueta `bsh-lvgl-v<versión>`.
- **Prueba sin pantalla:** `BSH_PRUEBA=1 ./bshlvgl` recorre capítulos, selector, comentarios y
  diccionarios y sale con 0; sirve para comprobar un binario recién compilado.
- **Estado y pendientes:** ver `ESTADO.md` (qué se ha verificado en el PW3, lo que falta para
  igualar a BSH-Touch y las herramientas `pruebas/captura.py` y `pruebas/kssh.py`).

## Portada tipo tableta (BSH-LVGL 1.0)

`bshlvgl` abre ahora en **BSH Inicio**, la portada nueva inspirada en los lanzadores tipo tableta
(tarjetas, acciones redondas, tipografía Inter y barra inferior con cuatro pestañas: Inicio,
Biblia, Estudiar, Ajustes). La portada, el lector y los módulos viven en el mismo binario; ya no
hay `bshhome` ni una entrada de biblioteca «BSH Inicio» aparte: **BSH-LVGL** es la portada.

- **Inicio:** saludo y fecha, barra de búsqueda, tarjeta oscura «Continuar leyendo» con el
  pasaje y la página reales, accesos rápidos (Buscar, Devocional, Notas, Favoritos) y tarjetas
  para Comentario, Diccionario, Ajustes de lectura y Ajustes del sistema.
- **Estudiar:** buscador y seis herramientas (Búsqueda, Comentario, Diccionario, Devocional,
  Notas, Favoritos).
- **Biblia:** oculta la portada y deja el lector de siempre; la barra superior del lector gana
  un botón de inicio. Los módulos se abren encima de la portada y su flecha de atrás vuelve a
  ella. El botón «Continuar leyendo» lleva al lector con el último pasaje y página.
- **Una sola app:** la versión 0.2.0 probó la portada en un binario provisional `bshhome`
  (`BSH Inicio.sh`); en 1.0 se integró en `bshlvgl`. El actualizador retira los archivos
  provisionales al instalar 1.0.
- **Probado en el PW3 el 21 dic:** Inicio, Estudiar, Biblia, botón de inicio del lector,
  Diccionario con vuelta a Inicio, «Continuar leyendo», Buscar, Ajustes del sistema,
  Devocional y Salida limpia a la biblioteca. Capturas reales en
  `pruebas/capturas_2026-12-21/22..27_*_020.png`; renders de escritorio en
  `pruebas/vistas_host_0.2.0/`. Falta probar reposo/despertar, sesión larga, las demás
  tarjetas y PW4/K4. Las cajas decorativas de `inicio.c` son pasivas (`nodo()`), porque un
  `lv_obj` normal de LVGL se come el toque.
- **Arquitectura y plan para reemplazar la UI de Amazon:** `docs/LVGL_SHELL_ZEN.md`
  (incluye el arranque por upstart, el marcador de recuperación y lo que queda por hacer).

## Vitrina vertical

`lvglvitrina` (`vitrina.c`) muestra los widgets de LVGL en una maquetación pensada para la pantalla vertical del Kindle: pestañas abajo y tarjetas a todo el ancho. Se lanza con `lvglprueba.sh lvglvitrina` o desde «LVGL vitrina» en la biblioteca. Sirve de referencia para maquetar apps propias.
