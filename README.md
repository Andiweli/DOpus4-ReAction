# DOpus4-ReAction

**Directory Opus 4 für AmigaOS 3.x mit ReAction-Dialogen und ReAction-Einstellungen.**
Inoffizielle, geänderte Fassung von DOpus4NG 4.22 (GPL). *English version below.*

![Hauptfenster](docs/screenshots/hauptfenster.png)

![Versionsfenster, Einstellungen und Rückfrage](docs/screenshots/fenster.png)

## Was ist neu gegenüber DOpus4NG 4.22?

- Meldungen, Rückfragen, Fortschrittsanzeige und fast alle Dialoge sind ReAction-Fenster.
- Alle Seiten der Einstellungen sind ReAction-Fenster.
- Formatieren, DiskCopy, Install, Icon-Info, Drucken und Verzeichnis drucken ebenso.
- Dateilisten haben Spaltenüberschriften: sortieren, verschieben, Breite ändern, ein- und ausblenden.
- Neben den Überschriften liest ein Knopf das Verzeichnis der jeweiligen Seite neu ein.
- Deutsche Kataloge und deutsche Hilfe liegen bei.

Noch nicht ReAction sind Hauptfenster, Textanzeige, Bildanzeige, Schriftanzeige, Laufwerks-Info, "Bild drucken" und die Dateiauswahl.

## Voraussetzungen

- 68020 oder besser
- ReAction-Fenster ab AmigaOS 3.5, auch 3.9 und 3.2
- Unter AmigaOS 3.0 und 3.1 erscheinen automatisch die alten Fenster.

## Installation

1. Das ZIP unter [Releases](../../releases) laden und auf dem Amiga in eine neue, leere Schublade entpacken.
2. Ein laufendes DOpus beenden und den Amiga neu starten, damit keine alte `dopus.library` im Speicher ist.
3. `DirectoryOpus` in der neuen Schublade starten.

Weitere Hinweise stehen in [release/LIESMICH.txt](release/LIESMICH.txt).

ReAction zum Vergleichen abschalten: `SetEnv DOpusNoReAction 1`, wieder einschalten: `UnSetEnv DOpusNoReAction`.

## Stand

Die Fassung ist in Arbeit. Getestet wird in einem Emulator und auf einem Amiga mit AmigaOS 3.2.
Bitte vor dem Ausprobieren wichtige Daten sichern. Fehler gern unter [Issues](../../issues) melden.

## Selbst bauen

Unter Linux mit `m68k-amigaos-gcc` 16 und `vasm`, zum Beispiel aus dem Docker-Image `amigadev/crosstools:m68k-amigaos`.
Der Compiler wird in `/opt/m68k-amigaos` erwartet, sonst `TOOLCHAIN=/pfad` setzen.

```
./build-all.sh       # baut alles nach out/
./make-release.sh    # packt out/DOpus4-ReAction.zip
```

Die ReAction-Schicht liegt in `src/ra`. Alle Änderungen beschreibt [CHANGES.md](CHANGES.md).

---

## English

**Directory Opus 4 for AmigaOS 3.x with ReAction dialogs and settings.** An unofficial, modified version of DOpus4NG 4.22 (GPL).

- Messages, progress display, almost all dialogs, all settings pages and the disk, icon and print modules are ReAction windows.
- The listers have column headings: sort, move, resize, hide and show. A button next to them reads the directory again.
- Needs a 68020. ReAction windows need AmigaOS 3.5 or later (3.9 and 3.2 too); on 3.0 and 3.1 the classic windows appear.
- Not ReAction yet: main window, text, picture and font viewers, disk information, "print picture", file requester.
- Install: unpack the ZIP from [Releases](../../releases) into a new drawer, restart the Amiga, start `DirectoryOpus`.
  English is built in; the German catalog is used only if German is your Workbench language.
- Work in progress: tested in an emulator and on an Amiga with AmigaOS 3.2. Please back up important data first.
- Build: `./build-all.sh`, then `./make-release.sh` (Linux, `m68k-amigaos-gcc` 16 and `vasm`). See [BUILD-NOTES.md](BUILD-NOTES.md) and [ARCHITECTURE.md](ARCHITECTURE.md).

---

## Autoren und Lizenz / Authors and licence

- Directory Opus 4: Jonathan Potter, GP Software (released under the GPL in January 2000)
- 4.13 to 4.17: Jacek Rzeuski
- 4.20 to 4.22, "DOpus4NG": spiidy (Aminet, `util/dopus/DOpus4NG.lha`), based on the 4.17 sources
- ReAction edition: Andiweli, written with the help of AI (Claude)

GNU General Public License, version 2: see [LICENSE](LICENSE). The original release notes by GP Software are in [GPL-README.txt](GPL-README.txt).

"Directory Opus", "DOpus" and "Opus" are trademarks of GP Software. This project is not made, supported or endorsed by GP Software.

`sdk/include` contains headers of other libraries that are needed to compile (AHI, CyberGraphX, MultiUser, PopupMenu, ScreenNotify, xad, xfd and others).
They belong to their authors, see the notes in the files.
