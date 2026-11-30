<div align="center">

# ⏱️ Taskrrr Individual

**Personal time tracking for Windows.** Log your hours per task, review your day, and chart where your time really went.

![Platform](https://img.shields.io/badge/platform-Windows-0078D6?logo=windows&logoColor=white)
![C++17](https://img.shields.io/badge/C%2B%2B-17-00599C?logo=cplusplus&logoColor=white)
![SQLite](https://img.shields.io/badge/database-SQLite-003B57?logo=sqlite&logoColor=white)
![Dear ImGui](https://img.shields.io/badge/UI-Dear%20ImGui-7A5BD0)
![Languages](https://img.shields.io/badge/languages-EN%20%7C%20FR%20%7C%20PT--BR-2EA44F)

**English** · [Français](README.fr.md) · [Português (Brasil)](README.pt-BR.md)

</div>

---

## ✨ Why Taskrrr?

Most time trackers want a browser, an account, and a cloud. Taskrrr is a small native program that lives in your **system tray**, keeps everything in **one SQLite file next to the executable**, and is ready the moment you need it: one click, start the timer, get back to work.

## 🚀 Features

- **⏲️ Live timer** per task. It survives restarts, so you never lose a session.
- **✍️ Manual entries** with date, start, end and note, typed as `DD/MM/YYYY` and `HH:MM`.
- **🔁 Interruptions** logged in one click. Pick a reason, the requesting team and a detail. Resume your work on the same task right after.
- **🗂️ Tasks with readable codes.** Every task gets a code like `#A00001`, a priority from *0 - Immediate* to *9 - Cancelled*, and a status.
- **📅 Daily review.** Compares what you worked against your weekly schedule and warns about gaps, duplicates, overlaps and overtime. Includes a visual timeline of the day.
- **📊 Reports and charts.** Activities, interruptions and requesters, shown as pie, donut, waffle or bar charts. Export everything to a multi-page **PDF**.
- **🎨 16 themes and 13 chart palettes**, including a high-contrast palette for colour-blind users and a greyscale one for printing.
- **🌍 Three languages:** English, Français and Português (Brasil). Switch instantly in *Settings*, no restart needed for the screens.
- **🪶 Lightweight:** no installer, no DLL, no internet, idle CPU at 0%.

## 🖥️ How it works

| Where | What you do |
|---|---|
| **Tray icon** | Click it to open the quick window at the bottom-right corner of the screen. The icon animates every 10 seconds while a timer is running. |
| **Quick window** | *Timer* tab: start, interrupt, resume or end. *Manual* tab: add a finished block. |
| **Manager** | *Hours* (filter and edit), *Tasks*, *Review*, *Reports* and *Settings*. |

Closing or minimizing the window only hides it in the tray. Use **Quit** in the quick window to exit.

## 📦 Getting started

### Requirements

- Windows 10 or 11 (64-bit)
- [Code::Blocks](https://www.codeblocks.org/) with a GCC toolchain (MinGW-w64; tested with GCC 15.2.0)
- Dear ImGui 1.92.x (`libs/imgui`) and the SQLite amalgamation (`libs/sqlite`)

### Build

1. Open `TaskrrrIndividual.cbp` in Code::Blocks.
2. Select the **Release** target.
3. Run **Build > Rebuild** (`Ctrl+F11`).
4. Run `bin/Release/TaskrrrIndividual.exe`.

The first run creates `TaskrrrIndividual.ini` and `horas.db` next to the executable. The translations are built into the program, so it works with the executable alone.

## 🌍 Languages

Translations are stored as plain-text files in the `lang` folder of the project and are built into the program. To customize them without recompiling, copy the `lang` folder next to the executable: files found there take priority.

| File | Language |
|---|---|
| `pt-BR.txt` | Português (Brasil), the source language |
| `en.txt` | English |
| `fr.txt` | Français |

Each line is `original text = translation`, using the Portuguese text as the key. Lines starting with `#` are comments. To add or fix a translation, edit the file and reopen the program.

Choose the language in **Manager > Settings > Appearance > Language**. *Automatic* follows the Windows display language, and falls back to English for any other language. **Settings > Information** shows the language in use and where its file was read from.

## ⚙️ Configuration (`TaskrrrIndividual.ini`)

| Section | Key | Default | Meaning |
|---|---|---|---|
| `[Database]` | `File` | `horas.db` | Database file (relative to the executable, or absolute) |
| `[Pessoa]` | `ID` | `1` | Your person ID. Set by the INI only, and it is not editable on screen |
| `[Window]` | `Width`, `Height`, `StartHidden` | `560`, `640`, `0` | Quick window size and hidden start |
| `[Manager]` | `Width`, `Height` | `1100`, `680` | Manager window size |
| `[Defaults]` | `Solicitante` | *(empty)* | Last requester used |
| `[Appearance]` | `Theme` | `padrao` | Theme id |
| `[Charts]` | `ColorScheme` | `vibrante` | Chart palette id |
| `[Language]` | `Code` | `auto` | `auto`, `pt-BR`, `en` or `fr` |
| `[Tasks]` | `HideClosed` | `1` | Hide completed and cancelled tasks by default |
| `[Horarios]` | `Seg` … `Dom` | `1|07:00-11:45|13:00-17:00` | Weekly schedule: `1` = working day, `0` = day off |
| `[Review]` | `GapMinutes` | `5` | Tolerance (1 to 120 minutes) before a gap or overtime is reported |

Most options are also available in **Settings**, so you rarely need to edit the INI by hand.

## 💾 Your data

- Everything is stored in **one SQLite file** (`horas.db`). Copy it to back up, or keep it in a synced folder.
- The database uses the default journal mode on purpose: it stays safe on portable drives and synced folders.
- Dates are stored as ISO text (`AAAA-MM-DD`), times as `HH:MM`.

## 🔄 Upgrading from *HorasApp*

The program was renamed to Taskrrr Individual, and the executable name sets the INI name. To keep your data, rename `HorasApp.ini` to `TaskrrrIndividual.ini` and point `[Database] File` at your existing `.db` file.

## 🗺️ Project layout

```
TaskrrrIndividual.cbp   Code::Blocks project
src/                    C++17 sources (UI, database, reports, PDF, tray, language)
res/                    Icons and Windows resources
lang/                   Translation files (pt-BR, en, fr)
libs/                   Dear ImGui and SQLite (third-party)
```

## 🤝 Contributing

Bug reports and ideas are welcome. Keep changes focused, match the existing style, and keep the three language files in sync when you add a new text.

<div align="center">

Made for people who want to know where their hours went. ⏱️

</div>
