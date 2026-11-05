# JF VIZ Desktop 1.0.0 (JJ DA PLUG)

Audio-reaktiver Visualizer als Plugin für den PC: VST2 (für MPC 2), VST3, AU und Standalone. Die Desktop-Version von JF VIZ für die MPC Live.

## Installieren

**Windows**
- **MPC 2 (lädt nur VST2):** `VST2 (MPC 2)/JF VIZ.dll` in deinen VST-Ordner kopieren, z. B. `C:\Program Files\VSTPlugins`. Danach in MPC 2 unter Preferences > Plugins den Ordner scannen.
- **VST3 (Ableton, FL Studio, Cubase, Studio One …):** `VST3/JF VIZ.vst3` nach `C:\Program Files\Common Files\VST3` kopieren.
- **Standalone:** `Standalone/JF VIZ.exe` direkt starten. Den Ton bekommt es über den Audio-Eingang (Einstellungen oben links).

**macOS:** `JF VIZ.vst3` nach `~/Library/Audio/Plug-Ins/VST3`, `JF VIZ.component` nach `~/Library/Audio/Plug-Ins/Components`.

## So benutzt du es

JF VIZ ist ein **Insert-Effekt**. Leg es auf den Master oder auf eine Spur. Der Ton läuft unverändert durch, das Bild hört nur zu.

- **VIZ:** das Bild und 16 Macros (Intensität, Tempo, Farbe, Helligkeit, Form, Grösse, Richtung, Drehung, Spuren, Warp, Kaleido, Palette, RGB-Split, Spiegel, Preset, Beat-Empfindlichkeit). Alle Macros sind Host-Parameter: Q-Links in MPC 2, Automation in jeder DAW. Mit Doppelklick aufs Bild oder FULL SCREEN kommt das Vollbild, auf einem zweiten Bildschirm oder Beamer, wenn einer angeschlossen ist. ESC oder Doppelklick schliesst es, ← → wechselt das Preset, R = Zufall, H = Hold, B = Schwarz, S = nächster Bildschirm.
- **PRESETS:** 67 Presets in 10 Kategorien (INIT, Tunnel, Liquid, Geometry, Particle, Waves, Retro, Psycho, Clip, JF), dazu eigene unter USER.
- **EDIT:** bis zu 6 Ebenen. Pro Ebene eine von 23 Formen, worauf sie reagiert (Kick, Snare, Hats, Bass, Mitten, Höhen, Beat, Pads, Pegel) und was sich bewegt (Grösse, Leuchten, Drehung, Position, Farbe, Anzahl).
- **FX:** MilkDrop-Bewegung (Spuren, Zoom, Drehung, Warp, Strudel, Drift, Kick-Zoom) und Effekte obendrauf (Kaleidoskop, Spiegel, RGB-Split, Strobe, Invert, Shake, Pixel, Scanlines).
- **CLIPS:** Videos in `Dokumente/JJ DA PLUG/JF VIZ/Clips` legen oder mit ADD VIDEO wählen. Sie werden importiert und an den Szenenwechseln in bis zu 16 Stücke geschnitten. AVI-Dateien mit MJPEG (z. B. Bit-Ripper-Aufnahmen) gehen ohne ffmpeg. Für MP4, MOV, GIF usw. lädt INSTALL FFMPEG ffmpeg herunter (Windows/macOS).
- **PADS:** MIDI-Noten 36–51 sind die Pads 1–16, auf jedem Kanal. LEARN 1–16 lernt deinen Controller Pad für Pad. Modi: CLIP SLICES, SCENE SEQ, PRESETS, FX. In MPC 2 eine MIDI-Spur auf die Spur mit JF VIZ schicken.
- **REC:** nimmt den Ton und alles auf, was du machst. EXPORT rechnet das neu in voller Qualität: 1080p, 720p, 9:16 (Reels), 1:1, 4:5, 30 oder 60 fps. Mit ffmpeg entsteht eine MP4-Datei, sonst eine AVI. Die Dateien landen in `Dokumente/JJ DA PLUG/JF VIZ/Exports`.

## Wenn etwas nicht geht

`Dokumente/JJ DA PLUG/JF VIZ/log.txt` hält fest, was das Plugin macht. Unter Windows notiert es dort auch Abstürze im Plugin.

VST2 ist nur für den eigenen Gebrauch gedacht, Steinberg vergibt keine VST2-Lizenzen mehr. CREATOR: JJ DA PLUG.
