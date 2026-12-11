# MPC Method OS

An interactive music production and Akai MPC Sample (Firmware 1.4.0.8) teaching OS inspired by Ableton Learning Music and Learning Synths.

Every lesson focuses on one concept, one visual interactive canvas, and zero unexplained UI. Unused knobs stay hidden, unused hardware buttons and pads stay dark, and your beat carries forward from the first kick drum straight into the full 4-track MPC Playground.

## What's included in v0.2.0

### Unit 1: Make Beats (7 interactive lessons)
- **1.1 Meet the Sounds**: Tap the 4 glowing kit pads (Kick, Snare, Closed Hat, 1977 Fender Rhodes) with live waveforms and zero top-bar jargon.
- **1.2 The Kick Pulse**: Consistent 1-Beat-per-Row 4x4 pad grid (Column 1 = Beats 1, 2, 3, 4) with playable templates.
- **1.3 Backbeat Snare**: Carry your Kick forward and layer Snare on Beats 2 and 4.
- **1.4 Hi-Hats & Genres**: Open Column 3 (`&` eighth notes) and switch between Boom-Bap, House 4/4, and We Will Rock You.
- **1.5 Tempo (BPM)**: Giant live BPM gauge (`60..175 BPM`, instant pitch-free changes via Wheel, Knob 1, or `TAP TEMPO`) with genre speed targets (`75 Lo-Fi`, `90 Hip-Hop`, `124 House`, `165 DnB`).
- **1.6 16th Bounce & Swing**: Open Columns 2 and 4 (`e` and `a`) and watch them pull back visually as you dial MPC Swing (`50..68%`).
- **1.7 Play It Live & Snap**: Explicit bridge back to live finger drumming (`SEQ REC`, Step Cursor `ERASE`, live pocket meter, and Quantize Snap `OFF / 50% / 100%`).

### Unit 2: Shape Sound (3 visual Learning-Synths lessons)
- **2.1 Low-Pass Filter**: Live 20 Hz to 20 kHz Cytomic SVF frequency curve and resonant peak over a built-in stereo-detuned PolyBLEP Saw/Square synth or Rhodes.
- **2.2 Attack & Decay**: Real-time Attack and Decay envelope polygon with live amplitude tracking (`Tight Pluck`, `Warm Keys`, `Slow Swell`).
- **2.3 Reverb & Echo**: Tempo-synced dotted-8th ping-pong delay bars (`L / R`) and 4-tap plate reverb room depth over spacious dub stabs.

### MPC Playground & System
- **Full 4-Track MPC Workstation**: `Drums`, `Chords`, `Bass`, `Perc`, live `SEQ REC`, Step Cursor `ERASE` (`- / +`), `SHIFT -/+` Undo/Redo, official `SHIFT + P14` Time Correct with Knob Pickup soft-takeover, 2-page `SAMPLE` waveform editor, 5-tile `MUTE` console, Groove Map diagnostics, `.mpm` project save/load, and offline stereo WAV export.
- **Display & Accessibility (`SHIFT + P16`)**: Studio Slate Dark Mode default, Warm Paper Light Mode, antialiased Noto Sans fonts in 3 configurable sizes (`10px Normal`, `13px Large`, `16px XL Kindle`), Standard or Mirrored 2-hand pad posture, in-OS Audio Credits, and safe Power Menu (`Launch Stock MPC 1.4`, `Return to MP Selector`, `Reboot`, `Power Off`).

## Building & Testing
```bash
python3 tools/build.py all
```

## Installing on Akai MPC Sample (MP Selector)
Copy `firmware/mpc-method/` and `MPC-Method/` from `dist/MPC-Method-v0.2.0-mpc14.zip` onto the root of your microSD card. Boot MP Selector and choose **MPC Method**.

## Audio Attribution
Every bundled WAV is tracked in [`courses/01-mpc-fundamentals/PROVENANCE.csv`](courses/01-mpc-fundamentals/PROVENANCE.csv) and displayed inside the OS under `SHIFT + P16 -> Audio Credits`:
- Electric piano chords & beds: **jRhodes3d** by Jeffrey Learman (`CC-BY-4.0`, https://github.com/sfzinstruments/jlearman.jRhodes3d)
- Acoustic drums & fingered bass: **GeneralUser GS v2.0.3** by S. Christian Collins (`GeneralUser GS License v2.0`)
