# ZenOS: referencia técnica para el futuro lanzador de BSH

Estado: **concepto futuro**. Este documento explica cómo funciona ZenOS para que, el día que decidamos integrar algo parecido en Bible Study Hub, sepamos por dónde empezar. No hay nada construido todavía.

Revisado el 2026-12-03.

## 1. Fuente

| Dato | Valor |
|---|---|
| Proyecto | ZenOS, de ZenLabs |
| Repositorio | https://github.com/xZenLabs/zen-os |
| Versión revisada | 4.3.2 (commit `0e54fca`, 12 nov 2026) |
| Documentación | https://zen-labs.org/zen-os/docs (se dibuja con JavaScript; hay que abrirla en un navegador) |
| Licencia | **GPL-3** |
| Tamaño | unas 133 000 líneas de Lua, 261 iconos SVG, 3 familias de fuentes |
| Requisito | KOReader 2026.03 o posterior |

Para volver a tener el código:

```powershell
git clone --depth 1 https://github.com/xZenLabs/zen-os.git
```

**Licencia:** copiar código de ZenOS obliga a que BSH sea GPL-3. Usamos las **ideas** y escribimos nuestro propio código.

## 2. Qué es

A pesar del nombre, ZenOS no es un sistema operativo. Es un **plugin de KOReader** (`zenos.koplugin`) escrito en Lua puro y sin paso de compilación. No dibuja encima de la interfaz del Kindle, sino encima de KOReader, que ya tiene la pantalla entera para él solo.

Tampoco tiene un motor gráfico propio. Usa los widgets de KOReader (`Menu`, `TouchMenu`, `TitleBar`, `FrameContainer`, `Button`) y la `Blitbuffer`, pero **cambia cómo se pintan y cómo se organizan**.

### 2.1 Capas: quién controla la pantalla

KOReader **no corre encima de awesome** ni de la interfaz de Amazon. Para tomar el control de la pantalla, aparta el framework del Kindle. Esto se comprobó en `koreader_2510/koreader.sh` (v2025.10). Al arrancar:

| Paso | Comando | Cuándo |
|---|---|---|
| Ocultar pillow (barra de estado del Kindle) | `lipc-set-prop com.lab126.pillow disableEnablePillow disable` | arranque tipo upstart (PW3, PW4…) |
| Congelar el gestor de ventanas | `killall -STOP awesome` | firmware 5.7.2 o posterior, para que el reloj no repinte encima |
| Congelar la máquina Java del framework | `killall -STOP cvm` | arranque tipo sysv (K3, K4), donde no hay awesome |
| Congelar el montaje USB | `killall -STOP volumd` | siempre |
| Apagar el framework por completo | `stop lab126_gui` o `/etc/init.d/framework stop` | solo con `--framework_stop` |

Por defecto, el framework **se congela con SIGSTOP** y sigue en memoria. Solo se apaga del todo con `--framework_stop`.

Después, KOReader dibuja **directamente en el framebuffer** (`/dev/fb0`) y le pide al controlador e-ink que refresque cada zona. También lee el táctil y los botones directamente de `/dev/input/event*`. Al salir, descongela lo que congeló y el Kindle vuelve a su pantalla de inicio.

```
ZenOS            → capa de aspecto + lanzador (plugin Lua)
KOReader         → framework propio: UIManager, widgets, Blitbuffer, refresco e-ink
Linux del Kindle → framebuffer (/dev/fb0) + entradas (/dev/input)
(framework de Amazon: awesome / cvm / pillow, congelado o apagado)
```

BSH 2.0 funciona igual: usa el KOReader instalado como motor y pone su propia interfaz encima. Ni ZenOS ni BSH tocan awesome ni la interfaz de Amazon; eso lo hace el `koreader.sh` de KOReader.

## 3. Arranque y sistema de parches

### 3.1 Punto de entrada: `main.lua`
Al arrancar, en este orden:
1. Migra desde el plugin anterior (`common/brand_migration.lua`). Si hace falta migrar, devuelve un plugin inactivo y reinicia.
2. Busca plugins incompatibles (`incompatible_plugins_check.lua`). Si los encuentra, los desactiva y pide reiniciar.
3. Instala las traducciones, carga la configuración (`config/manager.lua`) y registra sus iconos y fuentes.
4. Protege `UIManager:scheduleIn` y `nextTick` para que no se caigan si reciben `nil`.
5. Crea el plugin (`WidgetContainer:extend{ name = "zenos" }`) y carga los módulos del registro.

### 3.2 Registro de módulos: `modules/registry.lua`
Hay cuatro áreas: `filebrowser`, `menu`, `reader` y `global`. Cada una tiene una tabla `PATCH_MODULES` (nombre de la función → archivo). Cada función se activa o desactiva con `config.features.<nombre>`.

### 3.3 Cómo es un parche
Cada parche es un archivo que devuelve una función. La función guarda el método original de una clase de KOReader, lo reemplaza y llama al original desde dentro:

```lua
-- Patrón (resumido)
return function()
    local Clase = require("ruta/de/koreader")
    if Clase._mi_parche then return end      -- no aplicar dos veces
    Clase._mi_parche = true
    local orig = Clase.metodo
    Clase.metodo = function(self, ...)
        local r = orig(self, ...)
        -- cambio propio
        return r
    end
end
```

Tres reglas lo hacen estable:
- **Cada parche corre en un `pcall`.** Si uno falla, los demás siguen.
- **Marca de "ya parcheado"** en la clase.
- **Parches diferidos** (`common/on_require.lua`, `whenLoaded(nombre, fn)`). Si el módulo todavía no está cargado, por ejemplo `apps/reader/readerui`, deja un gancho en `package.preload` y aplica el parche justo cuando KOReader hace `require` de ese módulo.

El plugin se pasa a los parches con la variable global `_G.__ZEN_UI_PLUGIN`. El estado compartido va en `common/shared_state.lua`.

## 4. El lanzador de apps

Archivos: `modules/menu/app_launcher/` y `modules/menu/patches/app_launcher.lua`.

### 4.1 Detección: `plugin_scan.lua`
Busca plugins en:
- `PluginLoader.loaded_plugins`
- `PluginLoader:getPluginInstance(nombre)` para los plugins activos
- las instancias vivas de `FileManager.instance` y `ReaderUI.instance`
- las carpetas `plugins/` y `extra_plugin_paths`, buscando `*.koplugin`

### 4.2 Cómo decide abrir cada plugin
Ningún plugin de KOReader declara "así me abro", así que ZenOS lo adivina:
1. Busca un método `onShow`, `show`, `open`, `launch`, `onOpen` u `on<Nombre>`.
2. Si no lo encuentra, llama a `plugin:addToMainMenu({})` con una tabla vacía y lee la opción de menú que el plugin agrega:
   - Si tiene `callback`, la ejecuta con un `TouchMenu` falso (`TOUCHMENU_STUB`).
   - Si tiene `sub_item_table` o `sub_item_table_func`, muestra el submenú en una ventana propia (`menu_host.lua`).
3. El nombre de la app es el texto de esa opción de menú.

**Para BSH no lo haremos así.** Llamar a `addToMainMenu` ejecuta código del plugin con datos falsos. Como los plugins de BSH son nuestros, cada uno lo declarará (ver la sección 8).

### 4.3 Abrir: `entry_action.lua`
Tipos de entrada: `plugin`, `action` (`Dispatcher:execute`), `koreader_menu`, `folder_shortcut`, `tag` y `quick_setting`.

Al abrir una app:
1. Cierra el menú (`touch_menu:closeMenu()`).
2. En el siguiente ciclo (`UIManager:nextTick`), llama a la app dentro de un `pcall`.
3. Si falla, muestra un `InfoMessage` ("This action is not available.").

### 4.4 Apps nuevas que aparecen solas
ZenPM, su gestor de paquetes, guarda los paquetes instalados en SQLite (`installed_packages`, con la columna `launcher_add_pending`). En el arranque, `model.ensure_zenpm_plugin_entries()` agrega al lanzador los plugins recién instalados.

### 4.5 Entrada en el Kindle: `common/kindle_launcher.lua`
Si el dispositivo es un Kindle, ZenOS copia `kindle-launcher/ZenReader.sh` a `/mnt/us/documents/ZenReader.sh` en el arranque, y así KOReader se abre desde la biblioteca del Kindle.
- El script lleva una línea `# Version: x.y.z`. Solo se reemplaza si el que trae ZenOS es más nuevo.
- Se escribe de forma atómica: primero un archivo temporal `.zenos-tmp` y luego `os.rename`.
- El script no está en el repositorio, solo en los zips de las releases (lo incluye `build.sh`).

### 4.6 Límite importante
Todas las "apps" corren en **el mismo proceso y la misma máquina Lua de KOReader**, apiladas en el `UIManager`. Por eso arrancan al instante y comparten fuentes, ajustes y red. El costo es que, si una se cuelga, se cuelga todo.

## 5. Interfaz: cómo rehace las piezas de KOReader

| Pieza | Archivo | Técnica |
|---|---|---|
| Zen Mode | `menu/patches/zen_mode.lua` | Quita del `tab_item_table` las pestañas que no son suyas y recuerda su posición para devolverlas sin reiniciar. |
| Controls (panel) | `menu/patches/quick_settings.lua`, `touch_menu_panel.lua` | Inserta una pestaña con un campo `panel`. Cuando `TouchMenu:updateItems` lo encuentra, pinta un panel propio con interruptores, sliders y botones que maneja sus propios toques. |
| Barra inferior (navbar) | `filebrowser/patches/navbar.lua` | Hace más bajo el `FileChooser` y lo envuelve en `VerticalGroup{file_chooser, navbar}`. |
| Páginas a pantalla completa | `filebrowser/patches/standalone_page.lua` | Crea un `Menu` con `covers_fullscreen` e `is_borderless`, anula `updateItems`, oculta flechas e iconos, y monta su contenido en `item_group[1]` (`mount_body`). |
| Home con widgets | `filebrowser/patches/home_page.lua`, `home/components/registry.lua` | Cada widget es `{id, label, size, preferredHeight, build(ctx)}`. La pantalla tiene 10 unidades de capacidad. |
| Títulos uniformes | `global/patches/unified_title_style.lua`, `common/ui/zen_title_style.lua` | Cambia `TitleBar.init` para igualar la fuente, el tamaño de icono (28) y el relleno. |
| Barras de desplazamiento | `global/patches/rounded_scrollbars.lua` | Reemplaza el `paintTo` de las barras por píldoras. |
| Iconos | `common/inject_icons.lua`, `utils.registerPluginIcons`, `utils.overrideIcons` | Copia los SVG al directorio de iconos del usuario y redirige `IconWidget.init` a los suyos. |
| Fuentes | `main.lua` y `common/library_font_path.lua` | Copia sus TTF a la carpeta de fuentes de KOReader y las registra en `FontList` y en CRE. |

**La técnica más útil para nosotros:** una página propia hecha sobre un `Menu` de KOReader vaciado. Por fuera es un `Menu` normal, así que el `UIManager`, los gestos y los cierres funcionan sin trabajo extra. Por dentro se puede pintar cualquier cosa.

## 6. Aspecto visual

- **Formas redondeadas pintadas a mano** (`common/ui/zen_toggle.lua`, `zen_button.lua`, `pill.lua`). Píldoras y círculos dibujados fila por fila con `paintRect`, calculando el borde con `sqrt`. No usan imágenes.
- **Medidas centralizadas** (`zen_title_style.lua`). Alto de fila, relleno, iconos y divisores pasan por `Screen:scaleBySize()`.
- **Color de acento** (`common/ui/accent.lua`). Solo en pantallas de color, y elige el texto blanco o negro según la luminancia. En PW3, K3 y K4 queda en negro.
- **Parches globales pequeños** de 20 a 40 líneas, que cambian toda la interfaz a la vez.

## 7. Refresco de pantalla

Va en línea con nuestra regla de refrescar solo la zona que cambia, en modo `"ui"` y sin destello.

- **Respuesta al toque** (`common/ui/button_feedback.lua` y `global/patches/button_feedback.lua`):
  1. Guarda los píxeles del botón (`Blitbuffer.new` y `blitFrom`).
  2. Los invierte con forma redondeada.
  3. Hace `setDirty` en modo `"ui"` solo en esa región y luego `forceRePaint`.
  4. Llama a `yieldToEPDC` y restaura los píxeles guardados.

  No reconstruye el widget.
- **Barra de estado por diferencias** (`standalone_page.apply_status_row`). Construye la fila nueva, la compara con la anterior y solo refresca las regiones distintas. Si nada cambió, no refresca.
- **Destello completo solo cuando hace falta** (`filebrowser/patches/partial_page_repaint.lua`). Hace un refresco `full` solo al pasar a una página con menos elementos, que es cuando quedan imágenes fantasma.
- `common/ui/refresh.lua` respeta `avoid_flashing_ui`.

## 8. Navegación con teclas (K4 y legacy)

`navbar.lua` y `home_page.lua` añaden foco con teclas:
- Izquierda y derecha cambian de pestaña.
- Abajo desde el último elemento baja al navbar.
- Mantener pulsado (0,4 s) abre el menú contextual.
- Un rectángulo de foco se pinta sobre cada widget (`wrap_home_focus_target`).

## 9. Compatibilidad con nuestros KOReader

Comprobado con grep en nuestras copias:

| Función que usa ZenOS | PW3 (`koreader_2510`, v2025.10) | K3 (`koreader-legacy`, v2026.07.1) |
|---|---|---|
| `paintRoundedRect`, `paintRoundedRectRGB32` | sí | sí |
| `hatchRect` | sí | sí |
| `mech_wait_update_submission` | sí | sí |
| `colorblitFromRGB32` | sí | sí |
| `UIManager:yieldToEPDC` | sí | sí |
| `PluginLoader.loaded_plugins`, `getPluginInstance` | sí | sí |

Las funciones base existen en los dos. ZenOS pide 2026.03 o posterior por **sus propios parches**, que dependen de detalles internos de clases como `Menu`, `TouchMenu` y `FileManager`. Con código propio y menos parches no tendríamos ese límite. Aun así, hay que probar en cada dispositivo.

## 10. Por dónde empezar cuando lo integremos

1. **Contrato de app.** Cada app o plugin de BSH declara en su `_meta.lua`:
   ```lua
   bsh_app = { nombre = "…", icono = "…", abrir = "metodo" }
   ```
   El lanzador solo lee esto y no adivina.
2. **Abrir de forma segura.** Cerrar el menú, `nextTick`, `pcall` y un aviso si falla (como en 4.3).
3. **Lanzador como página propia.** Un `Menu` vaciado con una rejilla de iconos (como en la sección 5). Recordar la regla de la 2.3 del editor: `onShow` con `setDirty(self, "flashui")`, `onCloseWidget` con `setDirty(nil, "flashui")` y `covers_fullscreen = true`.
4. **Apps que aparecen solas.** Al instalar un paquete `--paquete-plugin`, si el plugin trae `bsh_app`, el lanzador lo agrega.
5. **Entrada en el Kindle.** Reutilizar el `bsh.sh` de BSH 2.0, con una línea `# Version:` y escritura atómica (como en 4.5).
6. **Kit visual, por partes:** primero la respuesta al toque y la barra de estado por diferencias, después los interruptores y botones redondeados, y al final la barra inferior.
7. **Probar primero en el PW3**, después en el K3 y el K4 (este último con foco por teclas).

## 11. Mapa rápido de archivos de ZenOS

```
main.lua                         arranque, iconos, fuentes, carga de módulos
modules/registry.lua             las 4 áreas de parches
common/on_require.lua            parches diferidos
common/kindle_launcher.lua       .sh en /mnt/us/documents
common/ui/                       widgets propios (toggle, botón, píldora, feedback, acento…)
modules/menu/app_launcher/       lanzador (scan, entry_action, model, menu_host)
modules/menu/patches/            zen_mode, quick_settings, touch_menu_panel, app_launcher
modules/filebrowser/patches/     navbar, standalone_page, home_page, status_bar, partial_page_repaint
modules/global/patches/          parches globales de estilo y del dispositivo
```
