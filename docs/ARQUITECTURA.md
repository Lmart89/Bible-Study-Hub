# Arquitectura

Bible Study Hub es una app independiente construida **sobre el núcleo de KOReader** (LuaJIT, widgets, UIManager,
controladores de pantalla, entrada, Wi-Fi y energía). No usa el gestor de archivos ni el lector de KOReader, y no
carga plugins.

## Versión touch: sobre el KOReader instalado (desde la 2.0)

La app es solo su carpeta (`/mnt/us/bsh-touch`: `app/` y el lanzador `bsh.sh`) y usa la copia de KOReader que ya está
en el Kindle. **No se modifica ningún archivo de KOReader**: lo que antes se cambiaba en archivos ahora se hace en
memoria al arrancar.

### Lanzador: `bsh.sh`

El `koreader.sh` de KOReader adaptado:

- Busca KOReader: `BSH_KOREADER` (si se exporta), `/mnt/us/koreader`, `/mnt/us/*/` y `/mnt/us/extensions/*/`. Vale
  una carpeta con `luajit`, `setupkoenv.lua`, `libkohelper.sh` y un `reader.lua` sin modificar (con
  «-- Get which file to start with» o «-- Start app», y sin `bsh_`).
- Exporta `KOREADER_DIR` (la de KOReader), `BSH_DIR` y `KO_HOME` (la de la app: KOReader guarda allí
  `settings.reader.lua` y `settings/`), `BSH_APP=bsh_pw3_app` y `BSH_BASE=bsh_pw3_base`.
- Hace lo mismo que `koreader.sh` con el sistema del Kindle (pillow, cvm, volumd, contraseña, framework…), salvo las
  actualizaciones de KOReader, que son cosa de KOReader.
- Entra en la carpeta de KOReader (sus fuentes, iconos y librerías usan rutas relativas) y repite
  `./luajit $BSH_DIR/app/bsh_arranque.lua` mientras salga con el código 85 (reiniciar tras una actualización).
- Escribe `arranque.log` y `crash.log` en la carpeta de la app y, si no encuentra KOReader o la app termina por un
  error, lo dice en la pantalla con `eips`.

### Arranque: `app/bsh_arranque.lua`

- **`reader.lua`**: lee el de KOReader y cambia en memoria todo lo que va desde la primera de
  `if not Device:isStartupScriptUpToDate()`, `-- Start app` o `-- Get which file to start with` hasta `-- Exit` por:

  ```lua
  package.path = os.getenv("BSH_DIR") .. "/app/?.lua;" .. package.path
  require("bsh_pw3_app"):abrir()
  local exit_code = UIManager:run()
  ```

  Así vale para la versión de KOReader que tenga el usuario. La comprobación de `koreader.sh` se salta porque, con
  otro lanzador, las versiones recientes avisarían siempre de que «KOReader's startup script has been updated».
- **`ui/screensaver` y `ui/widget/pathchooser`**: se cargan desde los archivos de KOReader añadiendo
  `or require("bsh_pw3_base")` a la búsqueda de `self.ui` (sin gestor de archivos quedaba en `nil` y fallaban).
- **`datastorage`**: solo crea `settings` y `cache` en la carpeta de datos (la de la app). Las demás (`clipboard`,
  `data`, `ota`, `plugins`, `screenshots`, `styletweaks`) son del lector de KOReader.

La app usa `BSH_DIR` para sus rutas (`bsh_pw3_app.path`, `bsh_actualizar.base`, `bsh_migracion`); sin él, se
comporta como en las 1.x con copia propia (carpeta de trabajo = carpeta de la app).

## Versión legacy (2.0): sobre el KOReader legacy instalado

Igual que la touch: `bsh.sh` (generado por `tools/armar_bsh_legacy.py` a partir del `koreader.sh` de KOReader legacy)
busca el KOReader instalado, exporta `BSH_APP=bsh_k3_app` y `BSH_BASE=bsh_k3_base` y abre `app/bsh_arranque.lua`
con su LuaJIT. KUAL lo llama desde `extensions/bsh_legacy/menu.json`.

La app es la misma capa de teclas que la del Kindle 3 (`bsh_k3_*`). `app/bsh_edicion.lua` dice qué edición es: el
nombre («Bible Study Hub»), el prefijo de sus paquetes (`bsh-legacy`), sin música, y el estilo de la legacy:
textos secundarios oscuros y en negrita (`bsh_ui.contrasteAlto`), panel lateral de nueve opciones, la ficha de
Ajustes de lectura (`bsh_k3_ficha_lectura`), la vista previa de versículos (`bsh_k3_previa`) y la lista de notas
con pestañas (`bsh_k3_notas_lista`). Sus botones son SVG pequeños (`iconos/fic_*.svg`) que `bsh_k3_svg` pinta una
sola vez y luego copia.

## Versión Kindle 3: copia propia de KOReader legacy

En la versión del Kindle 3 la app sigue en su propia copia de KOReader legacy v2026.07.1, con estos archivos
cambiados. Todo lo demás de la base de KOReader queda intacto.

### `reader.lua`

Al final del arranque, en lugar de abrir el gestor de archivos o el último libro, abre la app:

```lua
package.path = "app/?.lua;" .. package.path
require("bsh_k3_app"):abrir()
local exit_code = UIManager:run()
```

### `frontend/ui/screensaver.lua` y `frontend/ui/widget/pathchooser.lua`

Una sola línea en cada uno. Sin gestor de archivos ni lector, `self.ui` quedaba en `nil` y el protector de pantalla
y el selector de carpetas fallaban. Ahora usan la base de la app como último recurso:

```lua
self.ui = require("apps/reader/readerui").instance or require("apps/filemanager/filemanager").instance
    or require("bsh_k3_base")
```

### Lanzador: `koreader.sh`

El de KOReader legacy, que fuera de `/var/tmp` siempre usa su propia carpeta (el Kindle puede traer
`KOREADER_DIR=/mnt/us/koreader` exportado), registra cada etapa en `arranque.log`, trae los datos de una instalación
anterior la primera vez y avisa a la biblioteca tras exportar libros. Solo ASCII: el `sh` del Kindle 3 es antiguo.
KUAL lo llama desde `extensions/bsh_k3/menu.json`.

Las ramas de desarrollo son **bsh-touch** y **bsh-legacy**, más la edición propia del Kindle 3 (**bsh-k3**). Los
nombres de los módulos Lua (`bsh_pw3_*` en la rama touch, `bsh_k3_*` en la legacy y el Kindle 3) son internos y vienen
de antes. `bsh_actualizar` acepta un paquete `bsh-touch` en una instalación que se llamaba `bsh-pw3`; los de
`bsh-legacy` y `bsh-k3` son de apps distintas y no se mezclan.

## Módulos Lua de `app/`

### Núcleo común (`bsh_*.lua`, iguales en las dos versiones)

| Módulo | Qué hace |
|---|---|
| `bsh_db` | Acceso a los módulos SQLite, consultas y búsqueda FTS5 |
| `bsh_registro` | Descubre y valida los módulos instalados; caché de conexiones |
| `bsh_libros` | Nombres, abreviaturas y grupos de libros bíblicos |
| `bsh_comentario`, `bsh_diccionario` | Pantallas de comentario y diccionario |
| `bsh_notas`, `bsh_usuario`, `bsh_exportar` | Notas en `BSH Notes`, respaldos en SQLite, exportación `.md` |
| `bsh_azw3` | Exportador de notas a AZW3 (KF8) |
| `bsh_word` | Importador de `.docx` a nota |
| `bsh_marcas` | Marcas sencillas de las notas → HTML con formato |
| `bsh_favoritos` | Favoritos en listas personalizadas |
| `bsh_ui` | Componentes de interfaz compartidos (barra superior, filas de menú, vista previa de versículos) |
| `bsh_ajustes_lectura`, `bsh_ajustes_avanzados` | Ajustes de lectura y pantalla completa de ajustes |
| `bsh_conf` | Configuración en `settings/bsh.conf` |
| `bsh_carga`, `bsh_acerca` | Pantalla de carga y «Acerca de» |
| `bsh_importar` | Importación y validación de módulos |
| `bsh_migracion` | Pasa datos y ajustes de nombres anteriores (≤ 1.7) a los actuales |
| `bsh_actualizar`, `bsh_recibir`, `bsh_servidor_web` | Actualización e importación por Wi-Fi: servidor HTTP propio con código de 4 cifras, paquetes `.tar` con manifiesto SHA-256 |
| `bsh_dispositivo` | Contraste, iluminación, modo nocturno, tiempo de reposo y Wi-Fi |
| `bsh_devocionales` | «Devocional de hoy»: fuentes, descarga, días guardados y editor de fuentes |
| `bsh_devocional` | Lector de feeds RSS y Atom y limpieza del HTML del devocional, con las citas enlazadas |
| `bsh_odb` | Texto completo de Nuestro Pan Diario / Our Daily Bread desde su API pública |
| `bsh_http` | Descargas HTTP/HTTPS con tiempo límite y redirecciones (de http a https) |

### Capa táctil (versión touch)

`bsh_arranque` (arranque sobre el KOReader instalado), `bsh_pw3_app` (arranque, reposo, eventos), `bsh_pw3_base` (sustituto de `self.ui`), `bsh_lector` (lector con
gestos y panel lateral), `bsh_selector` (selector de referencia: libro → capítulo → versículo).

### Capa de teclas y D-Pad (versión legacy)

`bsh_k3_app`, `bsh_k3_base`, `bsh_k3_teclas` (Home, Back, Menu, Back mantenido), `bsh_k3_visor` (visor HTML con foco
de D-Pad), `bsh_k3_lector`, `bsh_k3_panel`, `bsh_k3_busqueda`, `bsh_k3_comentario`, `bsh_k3_diccionario`,
`bsh_k3_notas` (con editor), `bsh_k3_favoritos`, `bsh_k3_selector`, `bsh_k3_ajustes_avanzados`,
`bsh_k3_devocionales` (Devocional de hoy con teclado).

Música (solo K3): `bsh_k3_musica` (lista, orden, repetir, aleatorio, apagado programado; habla con el motor por una
FIFO), `bsh_k3_musica_motor` (proceso aparte con el `luajit` de KOReader que maneja GStreamer por FFI),
`bsh_k3_mp3` (cabecera MP3: duración y bytes por segundo, para saltar reabriendo el archivo),
`bsh_k3_reproductor` (pantallas del reproductor y de la lista, con repintado parcial e iconos SVG `iconos/rep_*.svg`)
y `bsh_k3_jit` (reserva la zona de memoria del código compilado de LuaJIT en el K3).

Radio por internet (solo K3, 1.23): `bsh_k3_musica` guarda las emisoras sugeridas (`Musica.EMISORAS`) y
la emisora puesta; el motor recibe `radio <aac|mp3> <url>`, lanza `curl` (el del Kindle, solo http://)
hacia una FIFO y `gst-launch` en un proceso aparte que la reproduce, los vigila y los vuelve a lanzar si
terminan; el volumen es el del sistema (control «Playback» del K3, vía `amixer`). La pantalla
`bsh_k3_radio` está en `bsh_k3_reproductor` y se abre desde el panel lateral.

### Recursos

- `iconos/*.svg` — logo e iconos de formato; `iconos/lanzador.png` (versión touch) es el icono de la biblioteca.
- `suspension/suspension.svg` — pantalla de reposo.
- `version.txt` — versión mostrada en Ajustes y usada por el actualizador.

## Paquetes de actualización por Wi-Fi

`bsh-touch-<versión>.tar`, `bsh-legacy-<versión>.tar` y `bsh-k3-<versión>.tar` (formato USTAR) contienen
`manifiesto.txt` y la carpeta `app/` sin `data/`:

```
version 1.8
app bsh-touch
<sha256>  app/bsh_db.lua
...
```

El Kindle rechaza el paquete si falta un archivo, si una huella no coincide, si una ruta sale de `app/` o si la
línea `app` es de la otra versión.
