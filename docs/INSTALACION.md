# Instalación

> Las rutas `D:\` de esta guía son la unidad del Kindle conectado por USB en Windows; en el Kindle corresponden a
> `/mnt/us/`.

---

## Versión touch (Kindle con pantalla táctil)

Desde la 2.0, la app **no trae su propia copia de KOReader** ni modifica sus archivos: usa la que ya está
instalada en el Kindle. La carpeta de la app ocupa unos 0,5 MB más tus módulos. La compatibilidad la da KOReader:
si KOReader funciona en tu Kindle, la app también.

### Requisitos indispensables

1. **Kindle con pantalla táctil y jailbreak** (como para instalar KOReader).
2. **KOReader instalado y funcionando** en `D:\koreader` (su paquete de Kindle para modelos táctiles). Probado con
   **v2025.10** (<https://github.com/koreader/koreader/releases/tag/v2025.10>). También sirve en otra carpeta de la
   raíz o de `extensions\`. Con otra versión de KOReader la app se abre igual y avisa una vez.
3. **Al menos un módulo de Biblia** en formato `.ebb` (ver [MODULOS.md](MODULOS.md)). Sin él la app se abre y el
   menú ☰ lleva a *Ajustes avanzados → Administrar módulos* para elegir o importar los módulos.

No hace falta KUAL: la biblioteca del Kindle abre el lanzador directamente.

### Copiar al Kindle

| Desde el repositorio | Hasta el Kindle |
|---|---|
| `bsh-touch/bsh-touch/` | `D:\bsh-touch` |
| `bsh-touch/documents/BibleStudyHub.sh` | `D:\documents\BibleStudyHub.sh` |
| tus módulos | `D:\bsh-touch\app\data\biblias`, `comentarios`, `diccionarios` |

```
bsh-touch/app/data/biblias/       *.ebb
bsh-touch/app/data/comentarios/   *.ebc
bsh-touch/app/data/diccionarios/  *.ebd
```

Desconecta el Kindle y toca **Bible Study Hub** en la biblioteca.

El lanzador apunta a `/mnt/us/bsh-touch/bsh.sh`. Si pones la app en otra carpeta, cambia la última línea de
`BibleStudyHub.sh`.

### Qué hace al abrirse

1. `bsh.sh` busca KOReader (`/mnt/us/koreader`, luego las demás carpetas de la raíz y de `extensions/`). Solo vale
   un KOReader sin modificar. Si no encuentra ninguno, lo dice en la pantalla y vuelve a la biblioteca.
2. La primera vez trae los ajustes, favoritos y respaldos de notas de Bible Study Hub 1.x (`/mnt/us/biblestudyhub`)
   si existe; si no, los ajustes de KOReader. Nunca sobrescribe los que ya tenga la app.
3. Abre la app con el LuaJIT de KOReader. Los ajustes de la app quedan en `bsh-touch/settings` y
   `bsh-touch/settings.reader.lua`; los de KOReader no se tocan.

### Venir de la 1.x (con copia propia de KOReader)

La 1.x estaba en `D:\biblestudyhub`, con una copia completa de KOReader dentro. Para pasar a la 2.0:

1. Instala la 2.0 al lado (`D:\bsh-touch`) y ábrela una vez: trae tus ajustes, favoritos y respaldos de notas.
2. Mueve tus módulos de `D:\biblestudyhub\app\data` a `D:\bsh-touch\app\data`.
3. Borra `D:\biblestudyhub` y reemplaza `D:\documents\BibleStudyHub.sh` por el nuevo.

La 1.x queda archivada en la etiqueta `bsh-touch-v1.14` del repositorio.

---

## Versión legacy (Kindle sin pantalla táctil)

Base: **KOReader legacy v2026.07.1** (paquete `koreader-legacy`, que trae las carpetas `koreader/`, `extensions/` y
`launchpad/`). Requiere **KUAL**: en estos Kindle la biblioteca no abre scripts. En la legacy 2.0, prevista, también
funcionará sobre el KOReader instalado y su carpeta se llamará `bsh-legacy`.

### 1. Preparar la carpeta en el PC

1. Descomprime KOReader legacy y toma su carpeta `koreader/`.
2. Cámbiale el nombre a `bsh-k3/`.
3. Copia **encima** el contenido de `bsh-legacy/bsh-k3/`, aceptando reemplazar:
   - `app/` (nueva)
   - `koreader.sh`, `reader.lua`, `frontend/ui/screensaver.lua`, `frontend/ui/widget/pathchooser.lua`
4. Opcional: vacía `plugins/` (deja la carpeta), borra `ota/` y las traducciones de `l10n/` salvo `es`.
5. Pon tus módulos en `bsh-k3/app/data/` (mismas subcarpetas que arriba).

### 2. Copiar al Kindle

| Desde el PC | Hasta el Kindle |
|---|---|
| `bsh-k3/` | `D:\bsh-k3` |
| `bsh-legacy/extensions/bsh_k3/` | `D:\extensions\bsh_k3` |

Debe existir exactamente `D:\bsh-k3\koreader.sh`. Si la copias dentro de una `D:\bsh-k3` que ya existía, queda
anidada (`D:\bsh-k3\bsh-k3\koreader.sh`) y KUAL no la encuentra.

Abre KUAL: **BSH - K3 → Start BSH - K3**.

### Teclas (versión legacy)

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
  paquete de actualización (`.tar`) de tu versión. El Kindle comprueba la huella SHA-256 de cada archivo,
  guarda la versión actual en `app.anterior` y se reinicia. *Volver a la versión anterior* deshace el cambio.
  Un paquete de una versión no se instala en la otra.
- **Por USB:** copia el contenido de `app/` del repositorio sobre la `app/` del Kindle, **sin tocar `app/data`**.
  En la versión touch, el lanzador `bsh.sh` no se actualiza por Wi-Fi: si cambia, cópialo por USB.

## Importar módulos por Wi-Fi

Ajustes avanzados → **Módulos** → *Administrar módulos* → *Importar por Wi-Fi…* (o *Importar desde el Kindle…*
para archivos ya copiados a `documents`). La app comprueba la marca del formato antes de aceptarlos.

## Si no abre

- `<carpeta de la app>/crash.log`: mensajes de KOReader y de la app.
- Touch: `D:\bsh-touch\arranque.log` dice dónde encontró KOReader y cómo terminó la app (con las últimas líneas
  de `crash.log` si terminó por un error). En la pantalla, «Bible Study Hub necesita KOReader» significa que no
  encontró un KOReader que sirva, y «Bible Study Hub se cerró por un error», que la app se detuvo por un error.
- Legacy: `D:\bsh-k3\arranque.log` registra cada etapa del script de arranque. Si no existe, KUAL no encontró
  `D:\bsh-k3\koreader.sh`. Si termina en «lanzando reader.lua», el problema está en la app (ver `crash.log`).
- Sin módulos de Biblia en `app/data/biblias`, la app no tiene qué mostrar.

## Desinstalar

Borra las dos rutas de la tabla de instalación de tu modelo. Tus notas siguen en `D:\BSH Notes`.
