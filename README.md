# DOpus4-ReAction

**Directory Opus 4 for AmigaOS 3.x with ReAction dialogs and ReAction settings. Current version: 4.31.**
An unofficial, modified version, based on DOpus4NG 4.22 (GPL). *Deutsche Fassung weiter unten: [Deutsch](#deutsch).*

![Main window: drive buttons below the file lists, without arrows and lower scroll bars](docs/screenshots/hauptfenster1.png)

![Main window: drive buttons beside the other buttons, with arrows and lower scroll bars](docs/screenshots/hauptfenster2.png)

![Settings](docs/screenshots/dopus430-1.png)

![Settings: drives, with the drive buttons below the file lists](docs/screenshots/dopus430-2.png)

![Settings: buttons](docs/screenshots/dopus430-3.png)

## English

### What is new compared with DOpus4NG 4.22?

- Messages, questions, the progress display and almost all dialogs are ReAction windows.
- All pages of the settings are ReAction windows, on nine buttons instead of eleven.
- So are Format, DiskCopy, Install, Icon Info, Disk Info, Print, Print directory and "print picture".
- The text viewer has a ReAction scroller, status line and buttons.
- The file lists have column headings: sort, move, resize, hide and show.
- A button next to the headings reads the directory of that side again.
- The file lists have ReAction scroll bars and, if you like, a dotted, dashed or thin grid. Every second row can have a darker background.
- Buttons and drives can be headings: they show their name and do nothing.
- Changes made with the ReAction preferences editor are seen at once, without a restart.
- Additional date formats: "30. Dez 26", "30.12.26" and "30.12.2026".
- The lower scroll bars and the arrows can be hidden, so that the lists and path fields get more room.
- Every font can be used in bold, and the column headings have a font of their own.
- The drive buttons can be placed below the file lists instead of beside the other buttons: side by side below each list, over its whole width.
- The footer shows memory, CPU load, date and time centered or, as "Modern", at the left and right end.
- Every button of the ReAction windows has an underlined letter as its keyboard shortcut, in English and German.
- Copying and moving show the progress of the whole job in KB or MB, and Move keeps the original if the copy could not be finished (both from DOpus4NG 4.23).
- German catalogs and German help are included.

The version number 4.3x sets this edition apart from DOpus4NG, whose versions are called 4.2x. The first test release was still called 4.22. Existing configurations can still be used.

Still drawn by the program itself: the file lists and buttons of the main window (ReAction lists would be much slower) and the picture and font displays, which have no controls.
The file requester is the one of the system (asl.library).

### Requirements

- 68020 or better
- ReAction windows need AmigaOS 3.5 or later (3.9 and 3.2 too).
- On AmigaOS 3.0 and 3.1 the classic windows appear automatically.

### Installation

1. Download the ZIP from [Releases](../../releases) and unpack it on the Amiga into a new, empty drawer.
2. Quit a running DOpus and restart the Amiga, so that no old `dopus.library` is left in memory.
3. Start `DirectoryOpus` in the new drawer.

English is built in; the German catalog is used only if German is your Workbench language.
More notes are in [release/README.txt](release/README.txt).

To compare, switch ReAction off with `SetEnv DOpusNoReAction 1` and on again with `UnSetEnv DOpusNoReAction`.

### Status

Work in progress. It is tested in an emulator and on an Amiga with AmigaOS 3.2.
Please back up important data first. Bug reports are welcome under [Issues](../../issues).

### Building

On Linux with `m68k-amigaos-gcc` 16 and `vasm`, for example from the Docker image `amigadev/crosstools:m68k-amigaos`.
The compiler is expected in `/opt/m68k-amigaos`, otherwise set `TOOLCHAIN=/path`.

```
./build-all.sh       # builds everything into out/
./make-release.sh    # packs out/DOpus4-ReAction.zip
```

The ReAction layer is in `src/ra`. All changes are described in [CHANGES.md](CHANGES.md),
see also [BUILD-NOTES.md](BUILD-NOTES.md) and [ARCHITECTURE.md](ARCHITECTURE.md).

---

## Deutsch

**Directory Opus 4 für AmigaOS 3.x mit ReAction-Dialogen und ReAction-Einstellungen.**
Inoffizielle, geänderte Fassung, basiert auf DOpus4NG 4.22 (GPL). Aktuelle Version: 4.31.

### Was ist neu gegenüber DOpus4NG 4.22?

- Meldungen, Rückfragen, Fortschrittsanzeige und fast alle Dialoge sind ReAction-Fenster.
- Alle Seiten der Einstellungen sind ReAction-Fenster, mit neun Knöpfen statt elf.
- Formatieren, DiskCopy, Install, Icon-Info, Laufwerks-Info, Drucken, Verzeichnis drucken und "Bild drucken" ebenso.
- Die Textanzeige hat Rollbalken, Statuszeile und Knöpfe von ReAction.
- Dateilisten haben Spaltenüberschriften: sortieren, verschieben, Breite ändern, ein- und ausblenden.
- Neben den Überschriften liest ein Knopf das Verzeichnis der jeweiligen Seite neu ein.
- Die Dateilisten haben Rollbalken von ReAction und auf Wunsch ein Raster: gepunktet, gestrichelt oder dünne Linien. Jede zweite Zeile kann dunkler hinterlegt sein.
- Knöpfe und Laufwerke können Überschriften sein: Sie zeigen nur ihren Namen und lösen nichts aus.
- Änderungen aus dem Editor der ReAction-Voreinstellungen sind sofort zu sehen, ohne Neustart.
- Zusätzliche Datumsformate: "30. Dez 26", "30.12.26" und "30.12.2026".
- Die unteren Rollbalken und die Pfeile lassen sich ausblenden, damit Listen und Pfadfelder mehr Platz haben.
- Jede Schrift lässt sich fett benutzen, und die Spaltenüberschriften haben eine eigene Schrift.
- Die Laufwerksknöpfe können unter den Dateilisten stehen statt neben den anderen Knöpfen: nebeneinander unter jeder Liste, über deren ganze Breite.
- Die Fußzeile zeigt Speicher, CPU-Last, Datum und Uhrzeit in der Mitte oder als "Modern" links und rechts am Rand.
- Jeder Knopf in den ReAction-Fenstern hat einen unterstrichenen Buchstaben als Tastenkürzel, auf Englisch und Deutsch.
- Kopieren und Verschieben zeigen den Fortschritt des ganzen Auftrags in KB oder MB, und beim Verschieben bleibt das Original erhalten, wenn die Kopie nicht fertig geschrieben werden konnte (beides aus DOpus4NG 4.23).
- Deutsche Kataloge und deutsche Hilfe liegen bei.

Die Versionsnummer 4.3x grenzt diese Fassung von DOpus4NG ab, dessen Versionen 4.2x heißen. Die erste Testversion hieß noch 4.22. Vorhandene Einstellungen lassen sich weiter benutzen.

Weiterhin selbst gezeichnet sind die Dateilisten und Knöpfe im Hauptfenster (Listen von ReAction wären deutlich langsamer) sowie Bild- und Schriftanzeige, die keine Bedienelemente haben.
Die Dateiauswahl kommt vom System (asl.library).

### Voraussetzungen

- 68020 oder besser
- ReAction-Fenster ab AmigaOS 3.5, auch 3.9 und 3.2
- Unter AmigaOS 3.0 und 3.1 erscheinen automatisch die alten Fenster.

### Installation

1. Das ZIP unter [Releases](../../releases) laden und auf dem Amiga in eine neue, leere Schublade entpacken.
2. Ein laufendes DOpus beenden und den Amiga neu starten, damit keine alte `dopus.library` im Speicher ist.
3. `DirectoryOpus` in der neuen Schublade starten.

Weitere Hinweise stehen in [release/LIESMICH.txt](release/LIESMICH.txt).

ReAction zum Vergleichen abschalten: `SetEnv DOpusNoReAction 1`, wieder einschalten: `UnSetEnv DOpusNoReAction`.

### Stand

Die Fassung ist in Arbeit. Getestet wird in einem Emulator und auf einem Amiga mit AmigaOS 3.2.
Bitte vor dem Ausprobieren wichtige Daten sichern. Fehler gern unter [Issues](../../issues) melden.

### Selbst bauen

Unter Linux mit `m68k-amigaos-gcc` 16 und `vasm`, zum Beispiel aus dem Docker-Image `amigadev/crosstools:m68k-amigaos`.
Der Compiler wird in `/opt/m68k-amigaos` erwartet, sonst `TOOLCHAIN=/pfad` setzen.

```
./build-all.sh       # baut alles nach out/
./make-release.sh    # packt out/DOpus4-ReAction.zip
```

Die ReAction-Schicht liegt in `src/ra`. Alle Änderungen beschreibt [CHANGES.md](CHANGES.md).

---

## Authors and licence / Autoren und Lizenz

- Directory Opus 4: Jonathan Potter, GP Software (released under the GPL in January 2000)
- 4.13 to 4.17: Jacek Rzeuski
- 4.20 to 4.22, "DOpus4NG": spiidy (Aminet, `util/dopus/DOpus4NG.lha`), based on the 4.17 sources
- ReAction edition: Andiweli, written with the help of AI (Claude)

GNU General Public License, version 2: see [LICENSE](LICENSE). The original release notes by GP Software are in [GPL-README.txt](GPL-README.txt).

"Directory Opus", "DOpus" and "Opus" are trademarks of GP Software. This project is not made, supported or endorsed by GP Software.

`sdk/include` contains headers of other libraries that are needed to compile (AHI, CyberGraphX, MultiUser, PopupMenu, ScreenNotify, xad, xfd and others).
They belong to their authors, see the notes in the files.
