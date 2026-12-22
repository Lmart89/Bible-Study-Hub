<p align="center">
  <img src="logo.svg" alt="Bible Study Hub" width="140">
</p>

<h1 align="center">Bible Study Hub</h1>

<p align="center">
  A Bible study app for Kindle e-readers: the touch, legacy and Kindle 3 editions run on
  <a href="https://github.com/koreader/koreader">KOReader</a>; the new native port runs directly on the device with LVGL.
</p>

<p align="center">
  <b>English</b> · <a href="README.es.md">Español</a>
</p>

---

**Bible Study Hub (BSH)** is a standalone Kindle app. It opens from the Kindle library (or KUAL) as its own app,
not as a KOReader plugin, and uses KOReader's framework (widgets, UIManager, device drivers) as its foundation. It
includes a Bible reader, commentaries, dictionaries, notes, favorites, search, daily devotionals and export of notes
as Kindle books (AZW3).

> [!NOTE]
> The app interface is currently **in Spanish only**. Translation support (starting with English) is planned. See
> [Help the project](#help-the-project).

## Editions

Bible Study Hub comes in two editions, plus one made only for the Kindle 3. Compatibility comes from KOReader: if
KOReader runs on your Kindle, Bible Study Hub can run on it too.

| Edition | For | How it runs | Version |
|---|---|---|---|
| **Touch** ([`bsh-touch/`](bsh-touch/)) | Kindles with a touchscreen | On the **KOReader already installed** on the Kindle (tested with **v2025.10**) | 2.0 |
| **Legacy** ([`bsh-legacy/`](bsh-legacy/)) | Kindles without a touchscreen (Kindle 4, Kindle 5 non-touch…) | On the **KOReader legacy already installed** on the Kindle (tested with **v2026.07.1**) | 2.0 |
| **Kindle 3** ([`bsh-k3/`](bsh-k3/)) | Only the Kindle 3 (Kindle Keyboard) | Its own copy of KOReader legacy **v2026.07.1** | 1.24 |

All share the same core (`bsh_*.lua`); each has its own layer for touch or for keys and D-pad. The **Kindle 3
edition** is separate because it has what the other Kindles do not: an audio output (music and internet radio) and a
physical keyboard. The legacy edition shares its key layer but has no music or radio.

There is also a **native port, BSH-LVGL 1.0**, [`nativo/lvgl_kindle/`](nativo/lvgl_kindle/): the same app written in
C with LVGL 9.6, **without KOReader**. See [Native port with LVGL](#native-port-with-lvgl) below.

## Native port with LVGL

We are porting Bible Study Hub to a **native Kindle app**, written in C, rendered with **LVGL 9.6** and using SQLite
for its data. It does not run on KOReader: it draws directly to the Kindle framebuffer and talks to the e-ink
controller, reads touch and keys from the kernel input devices, and handles suspend/wake, battery, Wi-Fi and
frontlight through the Kindle interfaces. Removing the Lua/KOReader layer lets the interface be drawn at the speed of
the device, aiming for a clean, tablet-like experience that feels fluid on e-ink.

The port is called **BSH-LVGL** and is at **version 1.0**. It includes the new **BSH Inicio** home screen (Inicio,
Estudiar, Biblia and Ajustes) and the Bible reader, search, commentary, dictionaries, notes, devotionals, favourites
and settings in the same binary. It is currently tested on the **Kindle PW3**; the driver also targets the PW4 and K4.
Code and build instructions are in [`nativo/lvgl_kindle/`](nativo/lvgl_kindle/), with its
[README](nativo/lvgl_kindle/LEEME.md), [status](nativo/lvgl_kindle/ESTADO.md) and the
[architecture and Amazon-UI replacement plan](docs/LVGL_SHELL_ZEN.md).

The long-term goal is for this LVGL shell to replace the stock Amazon launcher on boot, with a guarded fallback to
the stock UI. The boot hook is documented but not installed yet; for now BSH-LVGL opens from the Kindle library.

## How it works (touch and legacy editions)

Bible Study Hub 2 changed how the app works: the touch and legacy editions **do not bring their own copy of KOReader**
and do not modify any KOReader file. The app folder is about **0.5 MB** (plus your Bible modules), instead of the ~320 MB of
a second KOReader copy. One KOReader on the Kindle serves both KOReader itself and Bible Study Hub.

1. The launcher `bsh.sh` looks for KOReader: first `/mnt/us/koreader`, then the other folders at the root of the
   Kindle and in `extensions/`. It only accepts an unmodified KOReader.
2. It enters KOReader's folder and starts the app with KOReader's own LuaJIT (`app/bsh_arranque.lua`).
3. `bsh_arranque` reads KOReader's `reader.lua` and, **in memory only**, replaces its last part: instead of the file
   browser it opens Bible Study Hub. The sleep screen and the folder picker get, also in memory, the one-line
   fallback they need without KOReader's file browser.
4. The app keeps its settings in its own folder (`/mnt/us/bsh-touch/settings` or `/mnt/us/bsh-legacy/settings`,
   through `KO_HOME`).

**No KOReader file is changed.** KOReader keeps working exactly as before, with its own settings, books and history,
and it can be updated normally. App updates over Wi-Fi only replace the app's `app/` folder.

## Requirements (touch edition)

These are **indispensable**:

1. **A jailbroken Kindle with a touchscreen** where KOReader runs (KOReader's Kindle package for touch models).
2. **KOReader for Kindle, installed and working** in `/mnt/us/koreader` (it may also be in another folder at the root
   or in `extensions/`). Tested with **KOReader v2025.10**. With another version the app opens anyway and warns once.
3. **The app folder at `/mnt/us/bsh-touch`**, and the launcher `BibleStudyHub.sh` in `/mnt/us/documents`. The
   launcher points to `/mnt/us/bsh-touch/bsh.sh`; if you use another folder name, edit its last line.
4. **At least one Bible module** (`.ebb`). Without one the app opens and its side menu leads you to choose or import
   modules. See [Modules](#modules).

Not required: KUAL (the Kindle library opens the launcher directly), an Internet connection (only for devotionals and
for downloading updates; Wi-Fi updates also work over a phone hotspot without data).

## Quick install (touch edition)

Connect the Kindle by USB (it appears as a drive; `/mnt/us` is its root):

| From this repository | To the Kindle |
|---|---|
| `bsh-touch/bsh-touch/` | `/mnt/us/bsh-touch/` |
| `bsh-touch/documents/BibleStudyHub.sh` | `/mnt/us/documents/BibleStudyHub.sh` |
| your modules (`.ebb`, `.ebc`, `.ebd`) | `/mnt/us/bsh-touch/app/data/biblias`, `comentarios`, `diccionarios` |

Eject the Kindle and tap **Bible Study Hub** in the library. Full steps (in Spanish): [docs/INSTALACION.md](docs/INSTALACION.md).

**Coming from Bible Study Hub 1.x** (which had its own KOReader copy in `/mnt/us/biblestudyhub`): install the new
version next to it. On its first launch it brings over your settings, favorites and note backups. Then move your
modules from `/mnt/us/biblestudyhub/app/data` to `/mnt/us/bsh-touch/app/data` and delete `/mnt/us/biblestudyhub` and
its old launcher. Version 1.x is archived in the tag
[`bsh-touch-v1.14`](https://github.com/Lmart89/Bible-Study-Hub/tree/bsh-touch-v1.14).

## Quick install (legacy edition)

Requires a jailbroken Kindle without a touchscreen with **KOReader legacy installed** in `/mnt/us/koreader` (tested
with **v2026.07.1**) and **KUAL** (on these Kindles the library does not open scripts).

| From this repository | To the Kindle |
|---|---|
| `bsh-legacy/bsh-legacy/` | `/mnt/us/bsh-legacy/` |
| `bsh-legacy/extensions/bsh_legacy/` | `/mnt/us/extensions/bsh_legacy/` |
| your modules (`.ebb`, `.ebc`, `.ebd`) | `/mnt/us/bsh-legacy/app/data/biblias`, `comentarios`, `diccionarios` |

Open KUAL: **Bible Study Hub → Start Bible Study Hub**. Full steps and keys (in Spanish):
[docs/INSTALACION.md](docs/INSTALACION.md#versión-legacy-kindle-sin-pantalla-táctil).

The **Kindle 3** edition still installs on top of its own copy of KOReader legacy: see
[docs/INSTALACION.md](docs/INSTALACION.md#versión-kindle-3).

## If it does not open

The app writes two logs in its folder:

- `arranque.log`: where it found KOReader and how the app ended.
- `crash.log`: KOReader's and the app's messages.

On screen, the Kindle says **«Bible Study Hub necesita KOReader»** when no usable KOReader was found, and
**«Bible Study Hub se cerró por un error»** when the app stopped because of an error.

## Features

- **Bible reader** with formatting, chapter and verse navigation, and font, margin, line-spacing and alignment
  settings.
- **Commentaries and dictionaries** available from every verse, with floating previews of cross-references.
- **Full-text search** (SQLite FTS5) with scope (testaments, book groups, current book or chosen books) and mode (all
  words, any word, exact phrase, prefix or advanced).
- **Notes** in Markdown in the `BSH Notes` folder, free-standing or linked to a verse, with backups and a trash bin.
- **Export notes to AZW3**, which the Kindle library opens as a book.
- **Import Word outlines (.docx)** as notes (legacy and Kindle 3 editions).
- **Favorites** in custom lists.
- **Daily devotional**: daily devotionals from RSS or Atom feeds, such as Coalición por el Evangelio's «Leyendo la
  Biblia» or Our Daily Bread (Spanish edition), with Bible references linked to the reader, editable sources and saved
  days for offline reading. Each devotional is downloaded from its author's site; none is included in this repository.
- **Music** (Kindle 3 edition): plays the MP3 files of the `music/` folder through the
  Kindle's own speakers and headphone jack,
  and keeps playing while you read, with a song list, repeat, shuffle, sleep timer and keys on any screen
  (Alt + Space, Alt + F, Alt + M and the volume keys).
- **Internet radio** (Kindle 3 edition): suggested Christian stations (BBN Radio in
  Spanish and English and the Abiding Radio channels) through the Kindle's own audio, from the side panel, while you
  read.
- **Built-in Wi-Fi server** (works offline, including over a phone hotspot) to receive app updates and modules from a
  computer or phone browser.
- **Advanced settings**: network, modules, contrast, night mode, frontlight and sleep timeout.
- Custom **sleep screen**.

## Modules

> [!IMPORTANT]
> This repository **does not include any Bibles, commentaries or dictionaries**. Many translations and reference
> works are copyrighted. **Use your own modules**: only those you have acquired or have permission to use. Bible
> Study Hub is not responsible for the content each user installs.

The app uses its own format (tagged SQLite: `.ebb` Bible, `.ebc` commentary, `.ebd` dictionary) and ships with a
converter for theWord modules. See [docs/MODULOS.md](docs/MODULOS.md).

**Sample modules (planned):** we want to offer **public-domain** modules for trying out the app, such as the
Reina-Valera 1909 in Spanish or the King James Version and the World English Bible in English, along with classic
copyright-free works (for example Strong's concordance or Easton's Bible Dictionary). They will be published
separately once each license has been verified.

## Repository layout

```
bsh-touch/                     touch edition: runs on the installed KOReader
  bsh-touch/                   → /mnt/us/bsh-touch
    app/                       the app: Lua code, icons, sleep screen; app/data for your modules
    bsh.sh                     launcher: finds KOReader and starts the app with it
  documents/BibleStudyHub.sh   → /mnt/us/documents (icon in the Kindle library)
bsh-legacy/                    legacy edition (no touchscreen): runs on the installed KOReader legacy
  bsh-legacy/                  → /mnt/us/bsh-legacy
    app/                       the app; app/data for your modules
    bsh.sh                     launcher: finds KOReader and starts the app with it
  extensions/bsh_legacy/       → /mnt/us/extensions (KUAL entry)
bsh-k3/                        Kindle 3 edition (music, radio, keyboard)
  bsh-k3/                      → copied on top of KOReader legacy v2026.07.1
    app/  reader.lua  koreader.sh  frontend/...
  extensions/bsh_k3/           KUAL entry
herramientas/                  theWord module converter (Python 3)
docs/                          installation, modules, architecture (Spanish)
nativo/lvgl_kindle/            BSH-LVGL 1.0: native port in C + LVGL 9.6, without KOReader (see its LEEME.md)
```

How the start-up works and what changes in KOReader (in memory in the touch and legacy editions, in files in the
Kindle 3 one):
[docs/ARQUITECTURA.md](docs/ARQUITECTURA.md).

## Help the project

Bible Study Hub is free and will stay free. If it is useful to you, you can help:

- ⭐ **Star** the repository so more people can find it.
- 🐞 **Report bugs or suggest ideas** in [Issues](https://github.com/Lmart89/Bible-Study-Hub/issues).
- 🌎 **Help translate** the app into your language (coming soon).
- 📣 **Share it** with your church, study group or anyone with a Kindle.
<!--
- ☕ **Buy me a coffee on Ko-fi** to support development: [ko-fi.com/USERNAME](https://ko-fi.com/USERNAME)
-->

## License

Bible Study Hub is built on KOReader, which is distributed under the
**GNU Affero General Public License v3.0**. This project is released under the same license: see [LICENSE](LICENSE).
The Kindle 3 edition includes modified KOReader files; the touch and legacy editions run on the KOReader installed by
the user and change its start-up only in memory.

KOReader © its contributors — <https://github.com/koreader/koreader>.

## Author

Created by **Luis E. Martínez S.** ([@Lmart89](https://github.com/Lmart89)).

Suggestions and bug reports: [Issues](https://github.com/Lmart89/Bible-Study-Hub/issues).
