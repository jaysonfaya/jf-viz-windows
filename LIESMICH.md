# JF VIZ Desktop 1.4.0 (JJ DA PLUG)

Audio-reaktiver Visualizer als Plugin für den PC: VST2 (für MPC 2), VST3, AU und Standalone. Ab 1.1.0 läuft darin **dieselbe Engine wie in JF VIZ auf der MPC Live**: dieselben 66 Presets (plus INIT), dieselben Formen, Farben und Effekte. Presets sind austauschbar.

## Neu in 1.4.0

- **Mehrere Clips auf den Pads:** Jedes Pad spielt seinen eigenen Clip, und zwar ab seinem eigenen Start- bis zu seinem End-Punkt.
  - CLIPS → **PICK MANY** → Clips anklicken. Die Reihenfolge zeigt `#1 > PAD 1`, `#2 > PAD 2` usw. Dann **PICKS TO PADS**.
  - PADS → ein Pad anklicken → im **PAD EDITOR** den Clip wählen und START/END ziehen. **-1/+1** verschiebt um ein Bild.
  - SCENES/16/8/4 (CHOP) schneidet weiterhin den Clip von Pad 1 auf alle 16 Pads.
- **Q-Links mit Effekten**, im VIZ-Reiter und im Vollbild:
  - 1–8: Intensität, Tempo, Farbe, Grösse, Form, Drehung, Spuren, Warp
  - 9–16: **STROBE, ZOOM PUNCH, SHAKE, GLITCH, STUTTER, KALEIDO, ECHO, FADE OUT** (0 = aus)
  - Das gleiche Layout hat JF VIZ 1.5 auf der MPC. Die Host-Parameter 1–16 sind genau diese Q-Links. Helligkeit, Richtung, Palette, RGB-Split, Spiegel, Preset und Beat-Empfindlichkeit folgen als Parameter 17–23.
  - Hinweis VST2: Gespeicherte Automation, die nach Parameter-Nummer zugeordnet war, muss neu zugewiesen werden. Plugin-Zustände und Presets bleiben erhalten.
- Gleiche Engine wie JF VIZ 1.5 auf der MPC.

## Installieren

**Windows**
- **MPC 2 (lädt nur VST2):** `VST2 (MPC 2)/JF VIZ.dll` und `JF VIZ PADS.dll` in deinen VST-Ordner kopieren, z. B. `C:\Program Files\VSTPlugins`. Danach in MPC 2 unter Preferences > Plugins den Ordner scannen.
- **VST3 (Ableton, FL Studio, Cubase, Studio One …):** `VST3/JF VIZ.vst3` und `JF VIZ PADS.vst3` nach `C:\Program Files\Common Files\VST3` kopieren.
- **Standalone:** `Standalone/JF VIZ.exe` direkt starten. Den Ton bekommt es über den Audio-Eingang (Einstellungen oben links).

**macOS:** `JF VIZ.vst3` nach `~/Library/Audio/Plug-Ins/VST3`, `JF VIZ.component` nach `~/Library/Audio/Plug-Ins/Components`.

## So benutzt du es

JF VIZ ist ein **Insert-Effekt**. Leg es auf den Master oder auf eine Spur. Der Ton läuft unverändert durch, das Bild hört nur zu.

- **VIZ:** das Bild und die 16 Macros der MPC-Version: Intensität, Tempo, Farbe, Helligkeit, Form, Grösse, Richtung, Drehung, Spuren, Warp, Kaleido, Farbpalette, RGB-Split, Spiegel, Preset und Beat-Empfindlichkeit. Alle Macros sind Host-Parameter, also Q-Links in MPC 2 und Automation in jeder DAW. Mit Doppelklick aufs Bild oder FULL SCREEN kommt das Vollbild auf den zweiten Bildschirm oder Beamer, wenn einer angeschlossen ist. ESC oder Doppelklick schliesst es. ← → wechselt das Preset, R = Zufall, H = Hold, B = Schwarz, S = nächster Bildschirm. Ein gedrehtes Macro wird im Vollbild kurz eingeblendet.
- **PRESETS:** INIT und die 66 Presets der MPC in 9 Kategorien, dazu eigene unter USER.
- **EDIT:** alle Einstellungen der 6 Ebenen, genau wie auf der MPC: Form, Quelle, was sich bewegt, Farben, Blend, Spuren, Grösse, Anzahl, Reaktion …
- **FX:** alle Einstellungen des ganzen Bildes, also Spuren, Zoom, Warp, Strudel, Ränder, Kaleido, Spiegel, RGB-Split, Strobe, Vignette, Kontrast …
- **CLIPS:** Videos in `Dokumente/JJ DA PLUG/JF VIZ/Clips` legen oder mit ADD VIDEO wählen. Sie werden importiert und an den Szenenwechseln geschnitten (SCENES, 16, 8 oder 4 Stücke).
  - Ein Pad spielt ein Stück, als ONE SHOT, LOOP oder GATE. Dazu gibt es Tempo, Deckkraft und Rückwärts.
  - Liegt kein Clip-Layer im Preset, kommt der Clip darüber (MIX, ADD, SCREEN, KEY).
  - AVI mit MJPEG (z. B. Bit-Ripper-Aufnahmen) geht ohne ffmpeg. Für MP4, MOV, GIF usw. lädt INSTALL FFMPEG ffmpeg herunter (Windows/macOS).
- **PADS:** MIDI-Noten 36–51 sind die Pads 1–16, auf jedem Kanal. LEARN 1–16 lernt deinen Controller Pad für Pad. Die Modi sind CLIP SLICES, SCENE SEQ, PRESETS und FX. FX 15 ist FREEZE, FX 16 BLACKOUT (beide schalten ein und aus).

## Pads in MPC 2: JF VIZ PADS

MPC 2 schickt MIDI nur an Instrumente, nicht an einen Insert-Effekt. Deshalb gibt es kein „JF VIZ“ als MIDI-Ziel. Dafür ist **JF VIZ PADS** da:
1. JF VIZ als Insert auf den Master (oder eine Spur) legen.
2. Ein neues Programm vom Typ **Plugin** anlegen und darin **JF VIZ PADS** wählen.
3. Auf diesem Programm die Pads spielen (oder eine MIDI-Spur damit). JF VIZ PADS macht keinen Ton und gibt jeden Schlag an JF VIZ weiter.

Das geht in jeder DAW so, auch wenn mehrere JF VIZ laufen: alle bekommen die Pads.
- **REC:** nimmt den Ton und alles auf, was du machst. EXPORT rechnet das neu in voller Qualität: 1080p, 720p, 9:16 (Reels), 1:1 oder 4:5, mit 30 oder 60 fps. Mit ffmpeg entsteht eine MP4-Datei, sonst eine AVI. Die Dateien landen in `Dokumente/JJ DA PLUG/JF VIZ/Exports`.

## Presets zwischen MPC und PC

Eigene Presets sind `.jfv`-Dateien, im gleichen Textformat wie auf der MPC. Die `U01.jfv` … aus `MPC Documents/JF VIZ/Presets` kannst du nach `Dokumente/JJ DA PLUG/JF VIZ/Presets` kopieren, dann erscheinen sie unter USER. Das geht auch umgekehrt.

## Wenn etwas nicht geht

`Dokumente/JJ DA PLUG/JF VIZ/log.txt` hält fest, was das Plugin macht. Unter Windows notiert es dort auch Abstürze im Plugin.

VST2 ist nur für den eigenen Gebrauch gedacht, Steinberg vergibt keine VST2-Lizenzen mehr. CREATOR: JJ DA PLUG.

## 1.3.0 (2026-11-08) – Ordnung im Clips-Ordner
- Die Clips-Liste und AUTO IMPORT lesen auch die Unterordner von `Dokumente/JJ DA PLUG/JF VIZ/Clips` (BIT RIPPER, JF VIZ REC, JF VIZ EXPORT, THE PUBLISHER …), so wie JF VIZ 1.4 auf der MPC. JJ SYNC 1.1 hält sie überall gleich.
- Eigene Aufnahmen und Exports (JF VIZ …, THE PUBLISHER …) werden nicht automatisch importiert.
- EXPORT schreibt nach `Clips/JF VIZ EXPORT/JF VIZ - EXPORT - PC - …mp4`, damit JJ SYNC sie zu den MPCs bringt (vorher `JF VIZ/Exports`).
