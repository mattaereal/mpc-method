# MPC Method OS

An interactive music production and Akai MPC Sample (Firmware 1.4.0.8) teaching OS inspired by Ableton Learning Music and Learning Synths.

Every lesson focuses on one concept, one interactive visual canvas, and zero unexplained UI. Unused knobs stay hidden, unused hardware buttons and RGB pads stay dark, the Data Wheel never duplicates Knob 1, and lessons progress cleanly into a full 4-track MPC 1.4 workstation.

## Curriculum (v1.0.0: 6 units, 22 lessons + MPC Playground + 2 course packs)

### Unit 1: Make beats
- **1.1 Meet the Sounds**: Tap the 4 glowing kit pads (Kick, Snare, Closed Hat, 1977 Fender Rhodes) with live waveforms and zero top bar jargon.
- **1.2 The Kick Pulse**: Consistent 1 Beat per Row 4x4 pad grid (Column 1 is Beats 1, 2, 3, 4) with playable templates.
- **1.3 Backbeat Snare**: Carry your Kick forward and layer Snare on Beats 2 and 4.
- **1.4 Hi-Hats & Genres**: Open Column 3 (`&` eighth notes) and switch between Boom Bap, House 4/4, and We Will Rock You.
- **1.5 Tempo (BPM)**: Live BPM gauge (`60..175 BPM`, instant pitch-free changes via Knob 1, Wheel genre speeds, or `TAP TEMPO`) with antialiased beat circles.
- **1.6 16th Bounce & Swing**: Open Columns 2 and 4 (`e` and `a`), turn Knob 1 for MPC Swing (`50..68%`), and turn the Wheel anytime to switch drum lanes.
- **1.7 Play It Live & Snap**: Stacked 2-bar 32-step live finger drumming bridge (`SEQ REC`, Wheel Step Cursor `ERASE`, live pocket meter, and audible Quantize Snap `OFF / 50% / 100%`).

### Unit 2: Shape sound
- **2.1 Low-Pass Filter**: Live 20 Hz to 20 kHz Cytomic SVF frequency curve and resonant peak over a built-in stereo-detuned PolyBLEP Saw/Square synth or Rhodes.
- **2.2 Attack & Decay**: Real-time Attack and Decay envelope polygon with live DSP amplitude dot (`Tight Pluck`, `Warm Keys`, `Slow Swell`).
- **2.3 Reverb & Echo**: Tempo-synced dotted-8th ping-pong delay bars (`L / R`) and 4-tap plate reverb room depth over spacious dub stabs.

### Unit 3: Notes, chords & bass
- **3.1 Pitch & Scales**: 8-pad D Minor Pentatonic scale (`D3` to `G4`) with glowing red root pads, a live 2-octave mini piano keyboard, and 3 playable voices (`Warm Keys`, `Synth Lead`, `Finger Bass`).
- **3.2 Build a Chord**: Stack notes step by step from a single `D` note to a Minor Triad, `Dm7`, and a real 1977 Fender Rhodes `Dm9`, plus a playable 4-chord progression (`B2`).
- **3.3 Bass & Kick Lock**: Place Bass steps right underneath your Kick pattern while Bass automatically follows the chord progression roots (`D, G, C, A`).
- **3.4 Ear Training Check**: 3 blind producer A/B listening checks (MPC Swing, Low-Pass warmth, Echo and Reverb space) with zero auto-pass on button mashing.

### Unit 4: Sampling & chops
- **4.1 Trim Dead Air**: Zoomed waveform trim (`K1 Start`, `K2 End`), live zero-crossing click risk detector, and `B2 Auto-Zero` zero-crossing snap.
- **4.2 Chop a Loop**: Slice the 2-bar stereo 1977 Fender Rhodes loop across 4 or 8 pads (Wheel switches `4 / 8`) with choke groups, live drum backing, and a `B2 Demo Flip`.
- **4.3 Pitch & Tempo Sync**: Vinyl-style repitch matching a 90 BPM soul loop to a 102 BPM drum beat (`+2.2 st` lock) with live bar length comparison.

### Unit 5: Song structure & drops
- **5.1 Sequences A & B**: 4-block subtractive song timeline (`Intro`, `Verse A`, `Drop`, `Chorus B`) with live section triggers (`P1..P4`) and per-section track toggles (`P5..P8`).
- **5.2 Performance Drop**: Live beat set drill practicing muting Drums (`P1` or `MUTE`), sweeping `K1 Filter` and `K2 Echo`, and dropping Drums back on Beat 1.

### Unit 6: Pro craft
- **6.1 Ghosts & Rolls**: Live velocity meter teaching quiet ghost snares versus loud backbeats, Open/Closed Hat choking (`P4 -> P3`), and BPM-synced `NOTE REPEAT` (`1/8, 1/16, 1/32`) with Poly-Aftertouch pressure swells.
- **6.2 Fix This Broken Mix**: Hands-on 3-round ear clinic fixing Muddy Bass (`K1 HPF`), Harsh Synth Top (`K1 LPF`), and Buried Snare (`K1 Level`) with live `B2 Pro Fix` A/B reference switching.
- **6.3 1.4 Resample & Export**: Interactive Akai 1.4 Resample/Flatten Pad lab printing live Filter and Echo into a fresh stereo waveform so Knob FX slots open back up, paired with universal WAV, Stems, and `.xpm` export.

### Full MPC 1.4 Playground & system features
- **Complete 4-track MPC 1.4 workstation**: Dedicated persistent `.mpm` project isolated from guided lessons, 4 multi-track presets (`Neo-Soul 90`, `House 122`, `Boom-Bap 92`, `Empty Canvas`), 4 sequences (`SEQ` cycles `A / B / C / D`), `SHIFT+P3` Double Seq, `SHIFT+P11` 1.4 Resample/Flatten Pad, `SHIFT+P12` Song Mode Chain (`2 / 4 / 8` bar chains with auto-advance), `SHIFT+P14` Time Correct with Knob Pickup soft-takeover, 2-page `SAMPLE` trim editor, `SAMPLE SELECT` read-only SD card WAV browser, `NOTE REPEAT` with Poly-Aftertouch swells, 4-tile `MUTE` deck, `KNOB FX` live filter and echo curve, `16 LEVELS` D Minor scale pads, 8-slice `CHOP` mode, and Groove Map diagnostics.
- **Multi-OS export (`SHIFT+P16 -> Export Mix & Stems`)**: Writes stereo 44.1 kHz `mpc_method_mix.wav`, 4 isolated stems (`stem_drums.wav`, `stem_chords.wav`, `stem_bass.wav`, `stem_perc.wav`), and a valid Akai/Melodee drum program (`MPC-Method-Kit.xpm`) into `SD:/MPC-Sample/Samples/MPC-Method/`.
- **In-OS USB SD Card Access**: Available from `Power -> USB SD Card Access` and `SHIFT+P16 -> USB SD Card Access`. Saves your profile and beat, stops ALSA cleanly, safely unmounts the microSD card via `edisksd` before binding Linux ConfigFS `mass_storage.sd`, and remounts plus reloads new courses automatically when you press `B3: Done`.
- **Two bundled zero-C++ courses (`course.json`)**: Ships with `01-mpc-fundamentals` (23 lessons) and `02-house-dnb-grooves` (House 124 BPM & Drum and Bass 165 BPM, 6 lessons). Switch packs inside `SHIFT+P16 -> Course Pack`, or build your own following [`CONTRIBUTING.md`](CONTRIBUTING.md) and validate with `python3 tools/lint_course.py`.
- **Boot & accessibility**: Animated Bayer 4x4 blooming crimson Lotus boot splash, pop-free soft-start ALSA audio, first-time Welcome screen with `[ ] Hide Intro`, Studio Slate Dark Mode default, Warm Paper Light Mode, antialiased Noto Sans fonts (`10px`, `13px`, `16px`), Standard or Mirrored 2-hand pad posture, and in-OS Audio Credits.

## Building & testing
```bash
python3 tools/build.py all
```

## Installing on Akai MPC Sample (MP Selector 1.4.0.8)
Copy `firmware/mpc-method/` and `MPC-Method/` from `dist/MPC-Method-v1.0.0-mpc14.zip` onto the root of your microSD card. Boot MP Selector and choose **MPC Method**.

## Audio attribution
Every bundled WAV is tracked in `PROVENANCE.csv` inside each course folder and displayed inside the OS under `SHIFT + P16 -> Audio Credits`:
- Electric piano chords & beds: **jRhodes3d** by Jeffrey Learman (`CC-BY-4.0`, https://github.com/sfzinstruments/jlearman.jRhodes3d)
- Acoustic drums & fingered bass: **GeneralUser GS v2.0.3** by S. Christian Collins (`GeneralUser GS License v2.0`)
