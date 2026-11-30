# Instalación

> Las rutas `D:\` de esta guía son la unidad del Kindle conectado por USB en Windows; en el Kindle corresponden a
> `/mnt/us/`.

---

## Kindle Paperwhite 3 y Kindle táctiles

Desde la 2.0, la app **no trae su propia copia de KOReader** ni modifica sus archivos: usa la que ya está
instalada en el Kindle. La carpeta
de la app ocupa unos 0,5 MB más tus módulos.

### Requisitos indispensables

1. **Kindle con jailbreak** (como para instalar KOReader). Probado en un Paperwhite 3 con firmware 5.16.2.
2. **KOReader instalado y funcionando** en `D:\koreader` (paquete `koreader-kindlepw2`). Probado con **v2025.10**
   (<https://github.com/koreader/koreader/releases/tag/v2025.10>). También sirve en otra carpeta de la raíz o de
   `extensions\`. Con otra versión de KOReader la app se abre igual y avisa una vez.
3. **Al menos un módulo de Biblia** en formato `.ebb` (ver [MODULOS.md](MODULOS.md)). Sin él la app se abre y el
   menú ☰ lleva a *Ajustes avanzados → Administrar módulos* para elegir o importar los módulos.

No hace falta KUAL: la biblioteca del Kindle abre el lanzador directamente.

### Copiar al Kindle

| Desde el repositorio | Hasta el Kindle |
|---|---|
| `kindle-pw3/bsh-pw3/` | `D:\bsh-pw3` |
| `kindle-pw3/documents/BibleStudyHub.sh` | `D:\documents\BibleStudyHub.sh` |
| tus módulos | `D:\bsh-pw3\app\data\biblias`, `comentarios`, `diccionarios` |

```
bsh-pw3/app/data/biblias/       *.ebb
bsh-pw3/app/data/comentarios/   *.ebc
bsh-pw3/app/data/diccionarios/  *.ebd
```

Desconecta el Kindle y toca **Bible Study Hub** en la biblioteca.

El lanzador apunta a `/mnt/us/bsh-pw3/bsh.sh`. Si pones la app en otra carpeta, cambia la última línea de
`BibleStudyHub.sh`.

### Qué hace al abrirse

1. `bsh.sh` busca KOReader (`/mnt/us/koreader`, luego las demás carpetas de la raíz y de `extensions/`). Solo vale
   un KOReader sin modificar. Si no encuentra ninguno, lo dice en la pantalla y vuelve a la biblioteca.
2. La primera vez copia los ajustes, favoritos y respaldos de notas de una instalación anterior de Bible Study Hub
   con copia propia de KOReader (`/mnt/us/biblestudyhub`) o, si no la hay, los ajustes de KOReader. Nunca
   sobrescribe los que ya tenga la app.
3. Abre la app con el LuaJIT de KOReader. Los ajustes de la app quedan en `bsh-pw3/settings` y
   `bsh-pw3/settings.reader.lua`; los de KOReader no se tocan.

### Venir de la 1.x (con copia propia de KOReader)

Si tenías `D:\biblestudyhub` (1.x), instala la 2.0 al lado y ábrela: trae tus ajustes y favoritos.
Luego mueve tus módulos de `D:\biblestudyhub\app\data` a `D:\bsh-pw3\app\data` (o elige esa carpeta en
*Ajustes avanzados → Administrar módulos → Elegir otra carpeta…*). Cuando todo funcione, borra `D:\biblestudyhub`
y su lanzador viejo; si la carpeta de módulos elegida ya no existe, la app vuelve a usar `bsh-pw3/app/data`.

---

## Kindle 3 (Kindle Keyboard)

Base: **KOReader legacy v2026.07.1** para Kindle 3 (paquete `koreader-legacy`, que trae las carpetas `koreader/`,
`extensions/` y `launchpad/`). Requiere **KUAL**: en el Kindle 3 la biblioteca no abre scripts.

### 1. Preparar la carpeta en el PC

1. Descomprime KOReader legacy y toma su carpeta `koreader/`.
2. Cámbiale el nombre a `bsh-k3/`.
3. Copia **encima** el contenido de `kindle-k3/bsh-k3/`, aceptando reemplazar:
   - `app/` (nueva)
   - `koreader.sh`, `reader.lua`, `frontend/ui/screensaver.lua`, `frontend/ui/widget/pathchooser.lua`
4. Opcional: vacía `plugins/` (deja la carpeta), borra `ota/` y las traducciones de `l10n/` salvo `es`.
5. Pon tus módulos en `bsh-k3/app/data/` (mismas subcarpetas que arriba).

### 2. Copiar al Kindle

| Desde el PC | Hasta el Kindle |
|---|---|
| `bsh-k3/` | `D:\bsh-k3` |
| `kindle-k3/extensions/bsh_k3/` | `D:\extensions\bsh_k3` |

Debe existir exactamente `D:\bsh-k3\koreader.sh`. Si la copias dentro de una `D:\bsh-k3` que ya existía, queda
anidada (`D:\bsh-k3\bsh-k3\koreader.sh`) y KUAL no la encuentra.

Abre KUAL: **BSH - K3 → Start BSH - K3**.

### Teclas (Kindle 3)

| Tecla | Qué hace |
|---|---|
| **Home** | Vuelve a la Biblia desde cualquier pantalla (si editas una nota con cambios, pregunta antes) |
| **Back** | Cierra la pantalla actual. En la Biblia, pregunta si salir. En el editor, pregunta si guardar |
| **Back mantenido 5 s** | Cierre de emergencia (guarda la posición de lectura) |
| **Menu** | En la Biblia, el panel lateral; en cada módulo, su menú |
| **Teclas laterales** | Página siguiente / anterior (en la Biblia sigue al capítulo siguiente o anterior) |
| **D-Pad** | Mueve el resaltado entre versículos, resultados, notas, citas u opciones |
| **Botón central** | Abre o ejecuta lo resaltado |
| **Del** | En la lista de notas, borra la nota resaltada (pregunta antes) |
| **G · S · F · N** | En la Biblia: ir a pasaje, buscar, favoritos, notas del pasaje |

---

## Datos del usuario

| Qué | Dónde (en el Kindle) |
|---|---|
| Notas (`.md`) | `/mnt/us/BSH Notes/` (compartida por las dos versiones y por BSH Text Editor) |
| Favoritos, marcas y respaldos de notas | `<carpeta de la app>/settings/bsh_usuario.sqlite` |
| Configuración | `<carpeta de la app>/settings/bsh.conf` y `settings.reader.lua` |
| Libros exportados (AZW3) | `/mnt/us/documents/` |

## Actualizar

- **Por Wi-Fi (recomendado):** Ajustes avanzados → **Actualizaciones** → *Recibir actualización por Wi-Fi*. El Kindle
  muestra una dirección y un código de 4 cifras; ábrela en el navegador del PC o del celular (misma red) y envía el
  paquete `bsh-pw3-<versión>.tar` o `bsh-k3-<versión>.tar`. El Kindle comprueba la huella SHA-256 de cada archivo,
  guarda la versión actual en `app.anterior` y se reinicia. *Volver a la versión anterior* deshace el cambio.
  Un paquete de una versión no se instala en la otra.
- **Por USB:** copia el contenido de `app/` del repositorio sobre la `app/` del Kindle, **sin tocar `app/data`**.
  En el Paperwhite, el lanzador `bsh.sh` no se actualiza por Wi-Fi: si cambia, cópialo por USB.

## Importar módulos por Wi-Fi

Ajustes avanzados → **Módulos** → *Administrar módulos* → *Importar por Wi-Fi…* (o *Importar desde el Kindle…*
para archivos ya copiados a `documents`). La app comprueba la marca del formato antes de aceptarlos.

## Si no abre

- `<carpeta de la app>/crash.log`: mensajes de KOReader y de la app.
- Paperwhite: `D:\bsh-pw3\arranque.log` dice dónde encontró KOReader y cómo terminó la app (con las últimas líneas
  de `crash.log` si terminó por un error). En la pantalla, «Bible Study Hub necesita KOReader» significa que no
  encontró un KOReader que sirva, y «Bible Study Hub se cerró por un error», que la app se detuvo por un error.
- Kindle 3: `D:\bsh-k3\arranque.log` registra cada etapa del script de arranque. Si no existe, KUAL no encontró
  `D:\bsh-k3\koreader.sh`. Si termina en «lanzando reader.lua», el problema está en la app (ver `crash.log`).
- Sin módulos de Biblia en `app/data/biblias`, la app no tiene qué mostrar.

## Desinstalar

Borra las dos rutas de la tabla de instalación de tu modelo. Tus notas siguen en `D:\BSH Notes`.
