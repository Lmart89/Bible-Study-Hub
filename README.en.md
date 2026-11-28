<p align="center">
  <img src="logo.svg" alt="Bible Study Hub" width="140">
</p>

<h1 align="center">Bible Study Hub</h1>

<p align="center">
  A Bible study tool for Kindle e-readers, built on <a href="https://github.com/koreader/koreader">KOReader</a>.
</p>

<p align="center">
  <a href="README.md">Español</a> · <b>English</b>
</p>

---

**Bible Study Hub (BSH)** is a standalone Kindle app: it launches from the Kindle library or from KUAL without going
through KOReader, and uses KOReader's core (widgets, UIManager, device drivers) as its foundation. It includes a Bible
reader, commentaries, dictionaries, notes, favorites, search, and export of notes as Kindle books (AZW3).

> [!NOTE]
> The app interface is currently **in Spanish only**. Translation support (starting with English) is planned. See
> [Help the project](#help-the-project).

## Editions

| Folder | Device | KOReader base | Version |
|---|---|---|---|
| [`kindle-pw3/`](kindle-pw3/) | Kindle Paperwhite 3 and touch Kindles (`kindlepw2` package) | KOReader **v2025.10** | 1.14 |
| [`kindle-k3/`](kindle-k3/) | Kindle 3 / Kindle Keyboard (keyboard and D-pad, no touchscreen) | KOReader legacy **v2026.07.1** | 1.24 |

Both share the same core (`bsh_*.lua`); each has its own layer (`bsh_pw3_*` for touch, `bsh_k3_*` for keyboard).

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
- **Daily devotional**: daily devotionals from RSS or Atom feeds, such as Coalición por el
  Evangelio's «Leyendo la Biblia» or Our Daily Bread (Spanish edition), with Bible references linked to the reader,
  editable sources and saved days for offline reading. Each devotional is downloaded from its author's site; none
  is included in this repository.
- **Music** (Kindle 3): plays the MP3 files of the `music/` folder through the K3's own speakers and headphone
  jack, and keeps playing while you read, with a song list, repeat, shuffle, sleep timer and keys on any screen
  (Alt + Space, Alt + F, Alt + M and the volume keys).
- **Internet radio** (Kindle 3): suggested Christian stations (BBN Radio in Spanish and English and the Abiding
  Radio channels) through the K3's own audio, from the side panel, while you read.
- **Built-in Wi-Fi server** (works offline, including over a phone hotspot) to receive app updates and modules from
  a computer or phone browser.
- **Advanced settings**: network, modules, contrast, night mode, frontlight and sleep timeout.
- Custom **sleep screen**.

## Quick install

BSH is **not a plugin**: it is the `app/` folder plus a few modified KOReader files, copied **on top of a clean copy
of KOReader** for the Kindle. Full steps (in Spanish) are in [docs/INSTALACION.md](docs/INSTALACION.md).

1. Download the KOReader base listed in the table above and unzip it.
2. Copy the contents of `kindle-pw3/biblestudyhub/` (or `kindle-k3/bsh-k3/`) on top of it, replacing files.
3. Add your modules to `app/data/` (see [Modules](#modules)).
4. Copy the folder to the Kindle together with the launcher (`documents/BibleStudyHub.sh` or the KUAL extension).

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
kindle-pw3/                    Paperwhite 3 (touch)
  biblestudyhub/               → copied on top of KOReader v2025.10 (kindlepw2)
    app/                       the app: Lua code, icons, sleep screen
    reader.lua                 modified: opens the app instead of KOReader
    biblestudyhub.sh           launcher (adapted koreader.sh)
    frontend/ui/screensaver.lua          modified (1 line)
    frontend/ui/widget/pathchooser.lua   modified (1 line)
  documents/BibleStudyHub.sh   icon in the Kindle library
kindle-k3/                     Kindle 3 (keyboard)
  bsh-k3/                      → copied on top of KOReader legacy v2026.07.1
    app/  reader.lua  koreader.sh  frontend/...
  extensions/bsh_k3/           KUAL entry
herramientas/                  theWord module converter (Python 3)
docs/                          installation, modules, architecture (Spanish)
```

Exactly what changes in each KOReader file: [docs/ARQUITECTURA.md](docs/ARQUITECTURA.md).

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

Bible Study Hub includes and modifies KOReader files, which are distributed under the
**GNU Affero General Public License v3.0**. This project is released under the same license: see [LICENSE](LICENSE).

KOReader © its contributors — <https://github.com/koreader/koreader>.

## Author

Created by **Luis E. Martínez S.** ([@Lmart89](https://github.com/Lmart89)).

Suggestions and bug reports: [Issues](https://github.com/Lmart89/Bible-Study-Hub/issues).
