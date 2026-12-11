# MPC Method OS

A play-first progressive music production workstation and interactive manual for the **Akai MPC Sample (Firmware 1.4.0.8)**.

Instead of arcade scores, ranks, combos, or scrolling highways, **MPC Method** boots straight into a real 4-track MPC console loaded with real recorded instruments (1977 Fender Rhodes Mark I stereo recordings + acoustic Room/Jazz/TR-808 drums + Fingered Bass), unlocks official Akai MPC buttons chapter by chapter, and pairs every practice session with on-demand **Warm Paper Kindle Guide** cards (`B1`) and musician-grade diagnostics (Groove Map timing, velocity contrast, and blind ear checks).

## Milestone 1 (v0.1.0) Included Now
- **Chapter 0: Your First Beat in 3 Minutes** (Play-First live chord bed, Kick/Snare/Hat/Rhodes pads, `SEQ REC`, `ERASE`, `SHIFT -/+` Undo/Redo, `SHIFT+P4` Count-In, Groove Map coaching).
- **Chapter 1: 16th Bounce & MPC Swing** (16th-note subdivisions `1 e & a`, `SHIFT+P10` Rec Quantize, exact Akai `SHIFT+P14` Time Correct with `K1` Quantize / `K2` Shift / `K3` Swing + Knob Pickup soft-takeover, and Blind Straight vs. Swung Ear Commit).
- **Paper & Console 320x240 UI**: Warm Paper (Light E-Ink) and Studio Slate (Dark OLED) themes, 2-page 3-knob `SAMPLE` inspector, `MUTE` console, `SHIFT+P16` Preferences + in-OS Audio Credits (`PROVENANCE.csv`), and safe Power Menu (`Launch Stock MPC 1.4`, `Return to MP Selector`, `Reboot`, `Power Off`).
- **Transparent Stereo DSP**: Heap-managed 64 MB stereo `SampleStore` (16/24-bit PCM, IEEE Float 32, `WAVE_FORMAT_EXTENSIBLE`, anti-aliased sinc resampler), `0.00%` THD soft limiter, cached block-rate SVFs, and isolated Book View A/B audio demos.

## Building & Testing
```bash
python3 tools/build.py all
```

## Installing on Akai MPC Sample (MP Selector)
Copy `firmware/mpc-method/` and `MPC-Method/` from `dist/MPC-Method-v0.1.0-mpc14.zip` onto the root of your microSD card. Boot MP Selector and choose **MPC Method** alongside **MPC Quest**, **Stock 1.4**, **SampQOL**, **Melodee**, or **Rhythmer**.

## Audio Attribution
Every bundled audio file is tracked in [`courses/01-mpc-fundamentals/PROVENANCE.csv`](courses/01-mpc-fundamentals/PROVENANCE.csv) and displayed inside the OS under `SHIFT + P16 -> Audio Credits`:
- Electric piano chords & beds: **jRhodes3d** by Jeffrey Learman (`CC-BY-4.0`, https://github.com/sfzinstruments/jlearman.jRhodes3d)
- Acoustic drums & fingered bass: **GeneralUser GS v2.0.3** by S. Christian Collins (`GeneralUser GS License v2.0`)
