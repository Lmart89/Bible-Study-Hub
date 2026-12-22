<p align="center">
  <img src="logo.svg" alt="Bible Study Hub" width="140">
</p>

<h1 align="center">Bible Study Hub</h1>

<p align="center">
  Una app de estudio bíblico para lectores Kindle: las versiones touch, legacy y Kindle 3 corren sobre
  <a href="https://github.com/koreader/koreader">KOReader</a>; el nuevo port nativo corre directamente en el dispositivo con LVGL.
</p>

<p align="center">
  <a href="README.md">English</a> · <b>Español</b>
</p>

---

**Bible Study Hub (BSH)** es una app independiente para el Kindle. Se abre desde la biblioteca del Kindle (o desde
KUAL) como una app propia, no como un plugin de KOReader, y usa el framework de KOReader (widgets, UIManager,
controladores del dispositivo) como base. Incluye lector de la Biblia, comentarios, diccionarios, notas, favoritos,
búsqueda, devocionales diarios y exportación de notas a libro Kindle (AZW3).

## Versiones

Bible Study Hub tiene dos versiones y una más, solo para el Kindle 3. La compatibilidad la da KOReader: si KOReader
funciona en tu Kindle, Bible Study Hub también puede funcionar.

| Versión | Para | Cómo funciona | Versión |
|---|---|---|---|
| **Touch** ([`bsh-touch/`](bsh-touch/)) | Kindle con pantalla táctil | Sobre el **KOReader ya instalado** en el Kindle (probada con **v2025.10**) | 2.0 |
| **Legacy** ([`bsh-legacy/`](bsh-legacy/)) | Kindle sin pantalla táctil (Kindle 4, Kindle 5 sin táctil…) | Sobre el **KOReader legacy ya instalado** en el Kindle (probada con **v2026.07.1**) | 2.0 |
| **Kindle 3** ([`bsh-k3/`](bsh-k3/)) | Solo el Kindle 3 (Kindle Keyboard) | Con su propia copia de KOReader legacy **v2026.07.1** | 1.24 |

Todas comparten el mismo núcleo (`bsh_*.lua`); cada una tiene su capa propia, táctil o con teclas y D-Pad. La
**versión del Kindle 3** va aparte porque tiene lo que los demás Kindle no tienen: salida de audio (música y radio
por internet) y teclado físico. La legacy usa la misma capa de teclas, sin música ni radio.

También hay un **port nativo, BSH-LVGL 1.0**, [`nativo/lvgl_kindle/`](nativo/lvgl_kindle/): la misma app escrita en C
con LVGL 9.6, **sin KOReader**. Ver [Port nativo con LVGL](#port-nativo-con-lvgl) más abajo.

## Port nativo con LVGL

Estamos portando Bible Study Hub a una **app nativa para Kindle**, escrita en C, dibujada con **LVGL 9.6** y con
SQLite para sus datos. No corre sobre KOReader: dibuja directamente en el framebuffer del Kindle y habla con el
controlador de tinta electrónica, lee el táctil y las teclas desde los dispositivos de entrada del kernel, y gestiona
el reposo/despertar, la batería, el Wi-Fi y la luz mediante las interfaces del Kindle. Al quitar la capa de
Lua/KOReader, la interfaz se dibuja a la velocidad del propio aparato, buscando una experiencia limpia, fluida y tipo
tableta en tinta electrónica.

El port se llama **BSH-LVGL** y está en la **versión 1.0**. Incluye la nueva portada **BSH Inicio** (Inicio, Estudiar,
Biblia y Ajustes) y el lector de la Biblia, la búsqueda, el comentario, los diccionarios, las notas, los devocionales,
los favoritos y los ajustes en el mismo binario. Por ahora está probado en el **Kindle PW3**; el driver también
contempla PW4 y K4. El código y las instrucciones de compilación están en [`nativo/lvgl_kindle/`](nativo/lvgl_kindle/),
con su [LEEME](nativo/lvgl_kindle/LEEME.md), su [estado](nativo/lvgl_kindle/ESTADO.md) y la
[arquitectura y plan para sustituir la interfaz de Amazon](docs/LVGL_SHELL_ZEN.md).

El objetivo a largo plazo es que este shell LVGL sustituya al lanzador de Amazon en el arranque, con una vuelta segura
a la interfaz de fábrica. El arranque automático está documentado pero todavía no instalado; por ahora BSH-LVGL se abre
desde la biblioteca del Kindle.

## Cómo funciona (versiones touch y legacy)

Bible Study Hub 2 cambió cómo funciona la app: las versiones touch y legacy **no traen su propia copia de KOReader**
ni modifican ningún archivo de KOReader. La carpeta de la app ocupa unos **0,5 MB** (más tus módulos de la Biblia), en lugar de
los ~320 MB de una segunda copia de KOReader. Un solo KOReader en el Kindle sirve para KOReader y para Bible Study Hub.

1. El lanzador `bsh.sh` busca KOReader: primero en `/mnt/us/koreader` y luego en las demás carpetas de la raíz del
   Kindle y de `extensions/`. Solo acepta un KOReader sin modificar.
2. Entra en la carpeta de KOReader y abre la app con el LuaJIT del propio KOReader (`app/bsh_arranque.lua`).
3. `bsh_arranque` lee el `reader.lua` de KOReader y, **solo en memoria**, cambia su parte final: en lugar del gestor
   de archivos abre Bible Study Hub. El protector de pantalla y el selector de carpetas reciben, también en memoria,
   la línea de reserva que necesitan sin el gestor de archivos de KOReader.
4. La app guarda sus ajustes en su propia carpeta (`/mnt/us/bsh-touch/settings` o `/mnt/us/bsh-legacy/settings`,
   con `KO_HOME`).

**No se modifica ningún archivo de KOReader.** KOReader sigue funcionando igual que antes, con sus ajustes, libros e
historial, y se puede actualizar con normalidad. Las actualizaciones de la app por Wi-Fi solo reemplazan
`bsh-touch/app`.

## Requisitos (versión touch)

Son **indispensables**:

1. **Un Kindle con pantalla táctil y jailbreak** en el que funcione KOReader (su paquete de Kindle para modelos
   táctiles).
2. **KOReader para Kindle, instalado y funcionando** en `/mnt/us/koreader` (también sirve en otra carpeta de la raíz o
   de `extensions/`). Probado con **KOReader v2025.10**. Con otra versión la app se abre igual y avisa una vez.
3. **La carpeta de la app en `/mnt/us/bsh-touch`** y el lanzador `BibleStudyHub.sh` en `/mnt/us/documents`. El
   lanzador apunta a `/mnt/us/bsh-touch/bsh.sh`; si usas otro nombre de carpeta, cambia su última línea.
4. **Al menos un módulo de Biblia** (`.ebb`). Sin él la app se abre y su menú lateral te lleva a elegir o importar
   los módulos. Ver [Módulos](#módulos).

No hace falta: KUAL (la biblioteca del Kindle abre el lanzador directamente) ni conexión a Internet (solo para los
devocionales y para descargar actualizaciones; las actualizaciones por Wi-Fi también funcionan con el hotspot del
celular sin datos).

## Instalación rápida (versión touch)

Conecta el Kindle por USB (aparece como una unidad; `/mnt/us` es su raíz):

| Desde este repositorio | Hasta el Kindle |
|---|---|
| `bsh-touch/bsh-touch/` | `/mnt/us/bsh-touch/` |
| `bsh-touch/documents/BibleStudyHub.sh` | `/mnt/us/documents/BibleStudyHub.sh` |
| tus módulos (`.ebb`, `.ebc`, `.ebd`) | `/mnt/us/bsh-touch/app/data/biblias`, `comentarios`, `diccionarios` |

Expulsa el Kindle y toca **Bible Study Hub** en la biblioteca. Pasos completos: [docs/INSTALACION.md](docs/INSTALACION.md).

**Si vienes de Bible Study Hub 1.x** (que tenía su propia copia de KOReader en `/mnt/us/biblestudyhub`): instala la
nueva al lado. La primera vez trae de allí tus ajustes, favoritos y respaldos de notas. Después mueve tus módulos de
`/mnt/us/biblestudyhub/app/data` a `/mnt/us/bsh-touch/app/data` y borra `/mnt/us/biblestudyhub` y su lanzador viejo.
La versión 1.x queda archivada en la etiqueta
[`bsh-touch-v1.14`](https://github.com/Lmart89/Bible-Study-Hub/tree/bsh-touch-v1.14).

## Instalación rápida (versión legacy)

Hace falta un Kindle sin pantalla táctil con jailbreak, **KOReader legacy instalado** en `/mnt/us/koreader` (probada
con **v2026.07.1**) y **KUAL** (en estos Kindle la biblioteca no abre scripts).

| Desde este repositorio | Hasta el Kindle |
|---|---|
| `bsh-legacy/bsh-legacy/` | `/mnt/us/bsh-legacy/` |
| `bsh-legacy/extensions/bsh_legacy/` | `/mnt/us/extensions/bsh_legacy/` |
| tus módulos (`.ebb`, `.ebc`, `.ebd`) | `/mnt/us/bsh-legacy/app/data/biblias`, `comentarios`, `diccionarios` |

Abre KUAL: **Bible Study Hub → Start Bible Study Hub**. Pasos completos y teclas:
[docs/INSTALACION.md](docs/INSTALACION.md#versión-legacy-kindle-sin-pantalla-táctil).

La versión del **Kindle 3** se sigue instalando sobre su propia copia de KOReader legacy: ver
[docs/INSTALACION.md](docs/INSTALACION.md#versión-kindle-3).

## Si no abre

La app escribe dos registros en su carpeta:

- `arranque.log`: dónde encontró KOReader y cómo terminó la app.
- `crash.log`: los mensajes de KOReader y de la app.

En la pantalla, el Kindle dice **«Bible Study Hub necesita KOReader»** si no encontró un KOReader que sirva, y
**«Bible Study Hub se cerró por un error»** si la app se detuvo por un error.

## Funciones

- **Lector de la Biblia** con formato, navegación por capítulos y versículos, y ajustes de letra, márgenes,
  interlineado y alineación.
- **Comentarios y diccionarios** consultables desde cada versículo, con vista previa flotante de las citas.
- **Búsqueda** de texto completo (SQLite FTS5) con alcance (*Dónde*: testamentos, grupos de libros, libro actual o
  libros elegidos) y modo (*Cómo*: todas las palabras, alguna, frase exacta, parcial o avanzada).
- **Notas** en Markdown en la carpeta `BSH Notes`, libres o vinculadas a un versículo, con respaldos y papelera.
- **Exportar notas a AZW3**, que la biblioteca del Kindle abre como un libro.
- **Importar bosquejos de Word (.docx)** como notas (versiones legacy y Kindle 3).
- **Favoritos** y marcas de versículos.
- **Devocional de hoy**: devocionales diarios desde feeds RSS o Atom, como «Leyendo la Biblia» de Coalición por el
  Evangelio o Nuestro Pan Diario, con las citas enlazadas a la Biblia, fuentes editables y los días guardados para
  leer sin conexión. El texto de cada devocional se descarga del sitio de su autor; no se incluye en este repositorio.
- **Música** (versión del Kindle 3): reproduce los MP3 de la carpeta `music/` del Kindle
  por sus parlantes y su salida de auriculares, y sigue sonando mientras lees, con lista de canciones, repetir, aleatorio, apagado programado y teclas
  en cualquier pantalla (Alt + Espacio, Alt + F, Alt + M y las de volumen).
- **Radio por internet** (versión del Kindle 3): emisoras cristianas sugeridas (BBN Radio
  en español e inglés y los canales de Abiding Radio) con el audio del propio Kindle, desde el panel lateral,
  mientras se lee.
- **Servidor Wi-Fi propio** (funciona sin Internet, también con el hotspot del celular) para recibir
  actualizaciones de la app y módulos desde el navegador del PC o del celular.
- **Ajustes avanzados**: red, módulos, contraste, modo nocturno, luz y tiempo de reposo.
- **Pantalla de reposo** propia.

## Módulos

> [!IMPORTANT]
> Este repositorio **no incluye Biblias, comentarios ni diccionarios**. Muchas traducciones y obras de referencia
> (por ejemplo la Reina-Valera 1960) tienen derechos de autor. **Usa tus propios módulos**: solo los que hayas
> adquirido o tengas permiso de usar. Bible Study Hub no se hace responsable del contenido que cada usuario
> instale.

La app usa un formato propio (SQLite con marca: `.ebb` Biblia, `.ebc` comentario, `.ebd` diccionario) y trae un
conversor desde módulos de theWord. Ver [docs/MODULOS.md](docs/MODULOS.md).

**Módulos de muestra (planeado):** queremos ofrecer, para probar la app, módulos de **dominio público**, como la
Reina-Valera 1909 en español o la King James Version y la World English Bible en inglés, junto con obras clásicas
libres de derechos (por ejemplo la concordancia de Strong o el diccionario de Easton). Se publicarán aparte, cuando
se haya verificado la licencia de cada uno.

## Estructura del repositorio

```
bsh-touch/                     versión touch: funciona sobre el KOReader instalado
  bsh-touch/                   → /mnt/us/bsh-touch
    app/                       la app: código Lua, iconos, pantalla de reposo; app/data para tus módulos
    bsh.sh                     lanzador: busca KOReader y abre la app con él
  documents/BibleStudyHub.sh   → /mnt/us/documents (icono en la biblioteca del Kindle)
bsh-legacy/                    versión legacy (sin pantalla táctil): funciona sobre el KOReader legacy instalado
  bsh-legacy/                  → /mnt/us/bsh-legacy
    app/                       la app; app/data para tus módulos
    bsh.sh                     lanzador: busca KOReader y abre la app con él
  extensions/bsh_legacy/       → /mnt/us/extensions (entrada de KUAL)
bsh-k3/                        versión del Kindle 3 (música, radio, teclado)
  bsh-k3/                      → se copia encima de KOReader legacy v2026.07.1
    app/  reader.lua  koreader.sh  frontend/...
  extensions/bsh_k3/           entrada de KUAL
herramientas/                  conversor de módulos de theWord (Python 3)
docs/                          instalación, módulos, arquitectura
nativo/lvgl_kindle/            BSH-LVGL 1.0: port nativo en C + LVGL 9.6, sin KOReader (ver su LEEME.md)
```

Cómo funciona el arranque y qué cambia en KOReader (en memoria en las versiones touch y legacy, en archivos en la
del Kindle 3):
[docs/ARQUITECTURA.md](docs/ARQUITECTURA.md).

## Apoya el proyecto

Bible Study Hub es gratuito y lo seguirá siendo. Si te sirve, puedes ayudar así:

- ⭐ **Dale una estrella** al repositorio para que más personas lo encuentren.
- 🐞 **Reporta errores o propón ideas** en [Issues](https://github.com/Lmart89/Bible-Study-Hub/issues).
- 🌎 **Ayuda a traducir** la app a tu idioma (próximamente).
- 📣 **Compártelo** con tu iglesia, grupo de estudio o quien tenga un Kindle.
<!--
- ☕ **Invítame un café en Ko-fi** para apoyar el desarrollo: [ko-fi.com/USUARIO](https://ko-fi.com/USUARIO)
-->

## Licencia

Bible Study Hub está construido sobre KOReader, que se distribuye bajo la **GNU Affero General Public License v3.0**.
Este proyecto se publica bajo la misma licencia: ver [LICENSE](LICENSE). La versión del Kindle 3 incluye archivos de
KOReader modificados; la touch y la legacy funcionan sobre el KOReader que instala el usuario y cambian su arranque
solo en memoria.

KOReader © sus colaboradores — <https://github.com/koreader/koreader>.

## Autor

Creado por **Luis E. Martínez S.** ([@Lmart89](https://github.com/Lmart89)).

Sugerencias y reportes de errores: [Issues](https://github.com/Lmart89/Bible-Study-Hub/issues).
