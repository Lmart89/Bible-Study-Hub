<p align="center">
  <img src="logo.svg" alt="Bible Study Hub" width="140">
</p>

<h1 align="center">Bible Study Hub</h1>

<p align="center">
  A Bible study app for Kindle e-readers, built on <a href="https://github.com/koreader/koreader">KOReader</a>.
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

| Folder | Device | How it runs | Version |
|---|---|---|---|
| [`kindle-pw3/`](kindle-pw3/) | Kindle Paperwhite 3 and other touch Kindles | On the **KOReader already installed** on the Kindle (tested with **v2025.10**) | 2.0 |
| [`kindle-k3/`](kindle-k3/) | Kindle 3 / Kindle Keyboard (keyboard and D-pad, no touchscreen) | Its own copy of KOReader legacy **v2026.07.1** | 1.24 |

Both share the same core (`bsh_*.lua`); each has its own layer (`bsh_pw3_*` for touch, `bsh_k3_*` for keyboard).

## How it works (Paperwhite 3)

Bible Study Hub 2 changed how the app works: the Paperwhite edition **does not bring its own copy of KOReader**
and does not modify any KOReader file. The app folder is about
**0.5 MB** (plus your Bible modules), instead of the ~320 MB of a second KOReader copy. One KOReader on the Kindle
serves both KOReader itself and Bible Study Hub.

1. The launcher `bsh.sh` looks for KOReader: first `/mnt/us/koreader`, then the other folders at the root of the
   Kindle and in `extensions/`. It only accepts an unmodified KOReader.
2. It enters KOReader's folder and starts the app with KOReader's own LuaJIT (`app/bsh_arranque.lua`).
3. `bsh_arranque` reads KOReader's `reader.lua` and, **in memory only**, replaces its last part: instead of the file
   browser it opens Bible Study Hub. The sleep screen and the folder picker get, also in memory, the one-line
   fallback they need without KOReader's file browser.
4. The app keeps its settings in its own folder (`/mnt/us/bsh-pw3/settings`, through `KO_HOME`).

**No KOReader file is changed.** KOReader keeps working exactly as before, with its own settings, books and history,
and it can be updated normally. App updates over Wi-Fi only replace `bsh-pw3/app`.

## Requirements (Paperwhite 3)

These are **indispensable**:

1. **A jailbroken Kindle Paperwhite 3** (or another touch Kindle supported by KOReader's `kindlepw2` package). Tested
   on a Paperwhite 3 with firmware 5.16.2.
2. **KOReader for Kindle, installed and working** in `/mnt/us/koreader` (it may also be in another folder at the root
   or in `extensions/`). Tested with **KOReader v2025.10**. With another version the app opens anyway and warns once.
3. **The app folder at `/mnt/us/bsh-pw3`**, and the launcher `BibleStudyHub.sh` in `/mnt/us/documents`. The
   launcher points to `/mnt/us/bsh-pw3/bsh.sh`; if you use another folder name, edit its last line.
4. **At least one Bible module** (`.ebb`). Without one the app opens and its side menu leads you to choose or import
   modules. See [Modules](#modules).

Not required: KUAL (the Kindle library opens the launcher directly), an Internet connection (only for devotionals and
for downloading updates; Wi-Fi updates also work over a phone hotspot without data).

## Quick install (Paperwhite 3)

Connect the Kindle by USB (it appears as a drive; `/mnt/us` is its root):

| From this repository | To the Kindle |
|---|---|
| `kindle-pw3/bsh-pw3/` | `/mnt/us/bsh-pw3/` |
| `kindle-pw3/documents/BibleStudyHub.sh` | `/mnt/us/documents/BibleStudyHub.sh` |
| your modules (`.ebb`, `.ebc`, `.ebd`) | `/mnt/us/bsh-pw3/app/data/biblias`, `comentarios`, `diccionarios` |

Eject the Kindle and tap **Bible Study Hub** in the library. Full steps (in Spanish): [docs/INSTALACION.md](docs/INSTALACION.md).

If you used Bible Study Hub 1.x, with its own KOReader copy (`/mnt/us/biblestudyhub`), the first launch copies
your settings, favorites and note backups from it. Once everything works you can delete that folder (move your
modules first, or choose their folder in *Ajustes avanzados → Administrar módulos*).

The **Kindle 3** edition still installs on top of its own copy of KOReader legacy: see
[docs/INSTALACION.md](docs/INSTALACION.md#kindle-3-kindle-keyboard).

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
- **Import Word outlines (.docx)** as notes (Kindle 3).
- **Favorites** in custom lists.
- **Daily devotional**: daily devotionals from RSS or Atom feeds, such as Coalición por el Evangelio's «Leyendo la
  Biblia» or Our Daily Bread (Spanish edition), with Bible references linked to the reader, editable sources and saved
  days for offline reading. Each devotional is downloaded from its author's site; none is included in this repository.
- **Music** (Kindle 3): plays the MP3 files of the `music/` folder through the K3's own speakers and headphone jack,
  and keeps playing while you read, with a song list, repeat, shuffle, sleep timer and keys on any screen
  (Alt + Space, Alt + F, Alt + M and the volume keys).
- **Internet radio** (Kindle 3): suggested Christian stations (BBN Radio in Spanish and English and the Abiding Radio
  channels) through the K3's own audio, from the side panel, while you read.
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
kindle-pw3/                    Paperwhite 3 (touch): runs on the installed KOReader
  bsh-pw3/                     → /mnt/us/bsh-pw3
    app/                       the app: Lua code, icons, sleep screen; app/data for your modules
    bsh.sh                     launcher: finds KOReader and starts the app with it
  documents/BibleStudyHub.sh   → /mnt/us/documents (icon in the Kindle library)
kindle-k3/                     Kindle 3 (keyboard)
  bsh-k3/                      → copied on top of KOReader legacy v2026.07.1
    app/  reader.lua  koreader.sh  frontend/...
  extensions/bsh_k3/           KUAL entry
herramientas/                  theWord module converter (Python 3)
docs/                          installation, modules, architecture (Spanish)
```

How the start-up works and what changes in KOReader (in memory on the PW3, in files on the K3):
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
The Kindle 3 edition includes modified KOReader files; the Paperwhite edition runs on the KOReader installed by the
user and changes its start-up only in memory.

KOReader © its contributors — <https://github.com/koreader/koreader>.

## Author

Created by **Luis E. Martínez S.** ([@Lmart89](https://github.com/Lmart89)).

Suggestions and bug reports: [Issues](https://github.com/Lmart89/Bible-Study-Hub/issues).
