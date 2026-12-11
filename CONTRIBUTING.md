# Contributing to MPC Method OS

MPC Method OS loads courses from plain folders under `/MPC-Method/courses/`. Anyone can publish a new genre pack, ear training module, or beatmaking curriculum without editing C++ code.

## Create a new course pack

1. Copy `courses/02-house-dnb-grooves/` to a new numbered folder such as `courses/03-lofi-jazz/`.
2. Edit `course.json` with your course `id`, `title`, `author`, `kit`, `units`, and `lessons`.
3. Place your 44.1 kHz, 16-bit WAV audio files inside `samples/` and `demos/`.
4. Record every WAV file in `PROVENANCE.csv` with its file path, verified open license, author, and source URL.
5. Run the linter before opening a pull request:

```bash
python3 tools/lint_course.py
```

## Course JSON rules

The hardware UI runs on a 320x240 display with static memory caps. `tools/lint_course.py` enforces every limit:

- Units: 1 to 7 units per course pack.
- Lessons: 1 to 28 lessons per course pack.
- `title`: maximum 31 characters.
- `prompt`: maximum 95 characters (fits two clean lines above the widget).
- `why`: maximum 447 characters (shown on demand when pushing the Data Wheel).
- `widget`: one of `PadLab`, `StepGrid`, `SoundShaper`, `CompareQuiz`, `ArrangeSlots`, or `Playground`.

### Available widget variants

- `PadLab` (`pad_lab_sub`): `MeetSounds`, `LiveRecBridge`, `ScalePads`, `ChordBuilder`, `ChopFlip`, `DynamicsRolls`.
- `StepGrid`: 4, 8, or 16 subdivisions, up to 4 lanes, optional `show_swing` and `bass_follow_chords`, up to 4 genre presets.
- `SoundShaper` (`shaper_viz`): `TempoGauge`, `FilterCurve`, `EnvelopeGraph`, `SpaceTail`, `WaveformTrim`, `PitchSync`, `MixFix`, `ResampleLab`.
- `CompareQuiz`: blind A/B listening challenges (`quiz_rounds` up to 3).
- `ArrangeSlots`: `arrange_mode: 0` (Sequences A/B subtractive blocks) or `arrange_mode: 1` (Performance Drop).
- `Playground`: full 4-track workstation (SEQ A-D, Song Mode, Sample Trim, Flatten Pad, SD WAV Browser, Note Repeat, Mute, Knob FX, 16 Levels, Chop).

## Audio hygiene and licensing

Every `.wav` file inside a course pack must pass all automated checks in `tools/lint_course.py`:

- Format: 44100 Hz, 16-bit signed PCM, mono or stereo.
- Peak level: below -0.3 dBFS (no digital clipping).
- DC offset: below 0.005.
- Zero-crossing edges: start and end samples below 0.02 amplitude to avoid clicks.
- Pack budget: under 12 MB total per course pack.
- License allowlist: `CC0 1.0`, `CC-BY-4.0`, `Public Domain`, or `GS-v2.0 Open`.

## Testing your pack

Run the full native test suite, course linter, and ARM64 cross-compile from the repo root:

```bash
python3 tools/build.py all
```

To test on hardware, open `Power` or `SHIFT + Pad 16`, enter `USB SD Card Access`, drop your folder into `/MPC-Method/courses/`, safely eject the SD card on your computer, and press `B3: Done`. Your new course pack appears immediately under `SHIFT + Pad 16 -> Course Pack`.
