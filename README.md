# BM-KC85/4

<p align="center"><a href="https://ko-fi.com/benticker"><img src="https://ko-fi.com/img/githubbutton_sm.svg" alt="BM-KC85/4 auf Ko-fi unterstützen" height="32"></a></p>

Ein **KC85/4** oder **KC85/3** auf dem Raspberry Pi – ohne Linux, direkt nach dem Einschalten im CAOS.

<table align="center">
<tr><td align="center"><img src="docs/bilder/menue.png" alt="Einstellungen mit F11" width="400"><br>Einstellungen mit F11</td><td align="center"><img src="docs/bilder/digger.png" alt="Digger auf dem KC85/4" width="400"><br>Digger auf dem KC85/4</td></tr>
<tr><td align="center"><img src="docs/bilder/pengo.png" alt="Pengo auf dem KC85/3" width="400"><br>Pengo auf dem KC85/3</td><td align="center"><img src="docs/bilder/cave.png" alt="Cave auf dem KC85/3" width="400"><br>Cave auf dem KC85/3</td></tr>
</table>

<p align="center"><sub>Aufnahmen aus dem Emulator. Die Spiele sind nicht dabei.</sub></p>

- **Raspberry Pi 3 (B, B+, A+), Zero 2 W, 4 und 400**, ein Image für alle
- **Zwei Rechner:** KC85/4 mit CAOS 4.2 oder KC85/3 mit CAOS 3.1, umschaltbar unter F11, System
- HC-BASIC, dazu die Module M012 (TEXOR), M026 (FORTH),
  M027 (Entwicklung), M022 (16 KB RAM) und M011 (64 KB RAM)
- Programme `.KCC` und `.TAP` mit **F12** laden
- Ton über Klinke, HDMI oder USB-Soundkarte (USB nur am Pi 4/400)
- Auflösung und 50/60 Hz im Menü wählbar; ein neues Bild muss bestätigt werden, sonst
  kommt das alte von selbst zurück. Bei 50 Hz laufen Bewegungen glatt
- Bildtakt wie KC85/4 (113 Takte pro Zeile) oder KC85/3 (112), sichtbar zum Beispiel an den
  Diamanten in Digger
- Datenpartition `KC85` (exFAT): der Pi legt sie beim ersten Start über die ganze Karte an

## Bedienung

| Taste | Wirkung |
|---|---|
| **F11** oder **Strg + Esc** | Einstellungen |
| **F12** oder **Strg + Tab** | Programme, RESET |
| Esc / Umschalt + Esc | BRK / STOP |
| F1–F6, mit Umschalt | F1–F6, F7–FC |
| Entf / Rücktaste / Einfg | DEL / CLR / INS |
| Pos1 / Umschalt + Pos1 | HOME / CLS |
| Feststelltaste | SHIFT LOCK |

Wie am KC kommen Großbuchstaben ohne und Kleinbuchstaben mit Umschalt.

## Karte

| Ordner | Inhalt |
|---|---|
| `rom` | ROMs, siehe unten |
| `programme` | Programme, auch in Unterordnern |
| `sys` | Einstellungen (`kc85.ini`); eine leere `log.txt` hier schaltet das Protokoll ein |

## ROMs

Die ROMs sind nicht dabei. Fehlen sie, zeigt der Pi ein Fenster, welche er
braucht. Sie kommen auf das Laufwerk `KC85` in den Ordner `rom`; der Dateiname ist egal,
erkannt werden sie am Inhalt.

| Datei | Größe | Inhalt |
|---|---|---|
| `caos42_c000.bin` | 4 KB | KC85/4: CAOS 4.2, Teil C |
| `caos42_e000.bin` | 8 KB | KC85/4: CAOS 4.2, Teil E |
| `basic_c000.bin` | 8 KB | beide: HC-BASIC |
| `caos31_e000.bin` | 8 KB | KC85/3: CAOS 3.1 |
| `m012.bin`, `m026.bin`, `m027.bin` | je 8 KB | Module TEXOR, FORTH, Entwicklung |

## Bauen

```bash
scripts/setup.sh          # einmalig: Compiler, Circle, Firmware
tests/run.sh              # Tests am PC, ROMs in work/roms
scripts/build-kernel.sh   # Kernel für Pi 3 und Pi 4/400
scripts/make-image.sh     # work/out/BM-KC85-4v….img
scripts/qemu-run.py work/out/….img work/qemu 15 shot:bild   # Start in QEMU (Pi 3, ohne Ton)
```

## Herkunft und Lizenz

GPL 3 (`LICENSE`), wegen [Circle](https://github.com/rsta2/circle) von Rene Stange.
Der KC85/4-Kern stammt aus [chips](https://github.com/floooh/chips) von Andre Weißflog
(zlib-Lizenz, `third_party/chips`).
