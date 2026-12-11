// SPDX-License-Identifier: MIT
#pragma once

#include <stddef.h>
#include <stdint.h>

namespace mm {

constexpr int kScreenW = 320;
constexpr int kScreenH = 240;
constexpr int kSampleRate = 44100;
constexpr int kNumPads = 16;
constexpr int kTotalSlots = 32;      // 0..15 user kit, 16..23 beds/bass, 24..31 demos
constexpr int kMaxVoices = 24;
constexpr int kNumTracks = 4;        // 0=Drums, 1=Chords, 2=Bass, 3=Perc
constexpr int kNumSequences = 4;     // A, B, C, D
constexpr int kSeqSteps2Bar = 32;
constexpr int kSeqMaxSteps = 64;     // Up to 4 bars (16th-note resolution)
constexpr int kPeakBins = 128;
constexpr int kMaxLessons = 28;
constexpr int kMaxUnits = 7;
constexpr int kMaxCourses = 8;
constexpr int kMaxSongSlots = 8;
constexpr int kMaxStepLanes = 4;
constexpr int kMaxPresets = 4;
constexpr int kMaxUndo = 64;
constexpr int kMaxCredits = 24;

// Verified Akai MPC Sample (AC50) physical buttons
enum class Button : uint8_t {
    B1 = 0,          // No LED
    B2 = 1,          // No LED
    B3 = 2,          // No LED
    Play = 3,        // Green LED
    Stop = 4,        // White LED
    Shift = 5,       // No LED
    Minus = 6,       // No LED (SHIFT+- = Undo)
    Plus = 7,        // No LED (SHIFT++ = Redo)
    WheelPush = 8,   // No LED
    PadFx = 9,       // White/Red LED
    KnobFx = 10,     // White/Red LED
    Sample = 11,     // White/Red LED
    Seq = 12,        // White/Red LED
    Erase = 13,      // White/Red LED
    NoteRepeat = 14, // White LED
    PadBank = 15,    // White LED
    Chop = 16,       // White/Red LED
    Mute = 17,       // White/Red LED
    Loop = 18,       // White/Red LED
    SixteenLevels = 19, // White/Red LED
    SampleSelect = 20,  // White/Red LED
    TapTempo = 21,      // White/Red LED
    SampleRecord = 22,  // Red LED
    SeqRecord = 23,     // Red LED
    Power = 24,         // Linux evdev Power button
    Count = 25,
};

constexpr uint32_t btn_bit(Button b) {
    return 1u << static_cast<uint8_t>(b);
}

enum class Knob : uint8_t {
    MainVolume = 0, // CC 19
    K1 = 1,         // CC 16 (absolute analog pot)
    K2 = 2,         // CC 17 (absolute analog pot)
    K3 = 3,         // CC 18 (absolute analog pot)
    Fader = 4,      // CC 20 (absolute analog fader)
    Count = 5,
};

enum class ViewMode : uint8_t {
    Lesson = 0,      // Primary Ableton-style interactive widget or Playground
    WhyCard = 1,     // On-demand Kindle explanation card (Normal / Large / XL font)
    Topics = 2,      // Unit & Micro-Lesson picker + MPC Playground launcher
    GrooveCheck = 3, // Musician-grade Groove Map diagnostic
    Settings = 4,    // SHIFT + P16: Theme, Font Size, Layout, Click, Credits, Reset
    PowerMenu = 5,   // Power button modal: Stay, USB SD, Stock MPC, MP Selector, Reboot, Power Off
    BootSplash = 6,  // Animated Bayer 4x4 blooming lotus loader
    Welcome = 7,     // First-time introduction with "Never show again" option
    UsbSdAccess = 8, // Safe in-OS USB Mass Storage SD Card Access screen
};

enum class UsbSdStatus : uint8_t {
    Idle = 0,
    Mounting = 1,
    Active = 2,
    Error = 3,
    Reconnecting = 4,
};

enum class ConsoleMode : uint8_t {
    Seq = 0,           // Playground 4-track pattern & pocket view
    TimeCorrect = 1,   // SHIFT + P14: K1 Quantize, K2 Shift, K3 Swing
    Sample = 2,        // SAMPLE: 2-page 3-knob sample & pad parameter view + Resample Pad
    Mute = 3,          // MUTE: 4-tile track mute console
    KnobFx = 4,        // KNOB FX: Live studio filter + space curve
    SixteenLevels = 5, // 16 LEVELS: Scale-locked pitched instrument mode
    Chop = 6,          // CHOP: 4/8-slice waveform chop pads
    SampleSelect = 7,  // SAMPLE SELECT: Read-only SD card WAV browser
    Song = 8,          // SHIFT + P12: Song Mode sequence chain (A/B/C/D)
};

enum class WidgetKind : uint8_t {
    PadLab = 0,       // Live pad exploration, live SEQ REC, scales, chords & chop flip
    StepGrid = 1,     // 1-Beat-per-Row Ableton step grid (4/8/16 + visual Swing + Bass Lock)
    SoundShaper = 2,  // Live visual curves/gauges (Tempo, Filter, Envelope, Space, Trim, PitchSync)
    Playground = 3,   // Full progressive 4-track Akai MPC studio
    CompareQuiz = 4,  // Blind A/B ear training checks (Groove, Tone, Space)
    ArrangeSlots = 5, // Song structure (Sequences A/B) & live performance drop
};

enum class PadLabSub : uint8_t {
    MeetSounds = 0,    // 1.1: 4 glowing kit pads + live waveform & role card
    LiveRecBridge = 1, // 1.7: Live SEQ REC + Quantize Snap meter
    ScalePads = 2,     // 3.1: D Minor Pentatonic / Dorian scale pads + mini keyboard
    ChordBuilder = 3,  // 3.2: 1-note -> Triad -> 7th -> Dm9 Rhodes chord builder
    ChopFlip = 4,      // 4.2: 4 or 8 slices of Soul Rhodes loop over live drums
    DynamicsRolls = 5, // 6.1: Ghost vs Accent velocity, Hat Choke & NOTE REPEAT rolls + Aftertouch
};

enum class ShaperViz : uint8_t {
    TempoGauge = 0,    // 1.5: 4 beat circles + giant BPM genre gauge
    FilterCurve = 1,   // 2.1: 20Hz-20kHz SVF Cutoff + Resonance curve over PolyBLEP synth
    EnvelopeGraph = 2, // 2.2: Live Attack/Decay polygon + amplitude dot (Pluck vs Pad)
    SpaceTail = 3,     // 2.3: Dotted-8th ping-pong Echo bars + Plate Reverb room halo
    WaveformTrim = 4,  // 4.1: Zoomed sample trim + Auto-Zero click safety audit
    PitchSync = 5,     // 4.3: Vinyl-style pitch-to-BPM bar length lock
    MixFix = 6,        // 6.2: Hands-on "Fix This Broken Mix" (HPF mud / LPF harsh / Level)
    ResampleLab = 7,   // 6.3: Akai 1.4 Resample/Flatten Pad live FX baking + Export walkthrough
};

enum TopBadgeBits : uint16_t {
    kTopTitle     = 1 << 0,
    kTopTransport = 1 << 1,
    kTopBpm       = 1 << 2,
    kTopSwing     = 1 << 3,
    kTopQuantize  = 1 << 4,
    kTopBarBeat   = 1 << 5,
};

enum class KnobParam : uint8_t {
    None = 0,
    Bpm = 1,
    Swing = 2,
    Quantize = 3,
    MasterLpf = 4,
    MasterReso = 5,
    MasterHpf = 6,
    SynthAttack = 7,
    SynthDecay = 8,
    MasterDelay = 9,
    MasterReverb = 10,
    BedLevel = 11,
    MicroShift = 12,
    PadStart = 13,
    PadEnd = 14,
    PadTune = 15,
    PadAttack = 16,
    PadDecay = 17,
    PadLevel = 18,
};

struct KnobBinding {
    KnobParam param;
    char label[18];
};

// Strict whitelist of UI chrome and hardware LEDs per micro-lesson ("Zero Unexplained UI")
struct ChromeSpec {
    uint16_t top_badges;
    uint32_t enabled_buttons; // Only these buttons respond & light up!
    uint8_t knob_count;       // 0, 1, 2, or 3 (0 = strip hidden, 196px tall canvas!)
    KnobBinding knobs[3];
    KnobParam wheel_param;    // Optional dual relative Data Wheel control
    char softkeys[3][16];     // B1, B2, B3 plain-English labels
};

enum class GoalKind : uint8_t {
    None = 0,
    TapPads = 1,      // Tap all bits in target_mask
    PlaceSteps = 2,   // Place >= min_hits in target_lane (or exact target_step_mask)
    MoveParam = 3,    // Move primary parameter by >= min_delta
    RecordHits = 4,   // Record >= min_hits live notes (or interact with Quantize)
    PassQuiz = 5,     // Pass CompareQuiz blind ear rounds
    ArrangeDrop = 6,  // Build song sections or complete Mute -> Filter -> Drop
};

struct GoalSpec {
    GoalKind kind;
    uint16_t target_mask;      // Pad mask for TapPads or required 16-step bitmask
    uint8_t target_lane;       // Lane index for PlaceSteps
    uint8_t min_hits;
    float min_delta;
};

struct StepLaneDef {
    uint8_t pad_slot;
    uint8_t color_idx; // 0=Terracotta, 1=Amber, 2=Emerald, 3=Sky
    char name[14];
    char starter[17];  // 16-char ASCII ('x' normal, 'X' accent, 'o' soft, '.' empty)
};

struct StepPreset {
    char name[22];
    float bpm; // 0 = keep current BPM
    char patterns[kMaxStepLanes][17];
};

struct LessonSpec {
    char id[32];
    uint8_t unit_idx;
    char code[8];        // "1.1" .. "5.2", "FREE"
    char title[32];      // "Meet the Sounds"
    char prompt[96];     // Plain-English 1-2 line guidance
    char why[448];       // Deeper Kindle explanation (opened on demand)
    WidgetKind widget;
    PadLabSub pad_lab_sub;
    ShaperViz shaper_viz;
    float default_bpm;
    bool carry_pattern;      // Preserve active sequence when entering lesson
    bool enable_chord_bed;   // Warm live-sequenced Rhodes + Bass backing
    bool enable_synth_loop;  // Unit 2 PolyBLEP synth chord / dub stab loop
    bool bass_follow_chords; // Unit 3.3 Bass lane pitches harmonically to Rhodes chord root
    uint8_t quiz_round_count; // CompareQuiz round count (default 3)
    uint8_t arrange_mode;     // 0=Song Structure A/B, 1=Performance Drop
    ChromeSpec chrome;
    GoalSpec goal;

    // PadLab config (up to 8 pads for Scales & 8-slice Chops!)
    uint8_t lab_pad_count;
    uint8_t lab_pads[8];
    char lab_captions[8][26];

    // StepGrid config
    uint8_t grid_subdivision; // 4 (Col 0), 8 (Cols 0,2), 16 (All)
    uint8_t grid_lane_count;
    uint8_t grid_initial_lane;
    bool grid_show_swing;
    StepLaneDef grid_lanes[kMaxStepLanes];
    uint8_t preset_count;
    StepPreset presets[kMaxPresets];

    // SoundShaper config
    float shaper_init_p1;
    float shaper_init_p2;
    uint8_t shaper_preset_count;
    char shaper_preset_names[4][22];
    float shaper_preset_p1[4];
    float shaper_preset_p2[4];
};

struct UnitDef {
    char title[28];
    char subtitle[48];
};

enum class UiTheme : uint8_t {
    WarmPaper = 0,   // Calm e-ink light theme (daylight)
    StudioSlate = 1, // High-contrast dark studio theme (DEFAULT!)
    Count = 2,
};

enum class FontSize : uint8_t {
    Normal = 0,     // 10px compact
    Large = 1,      // 13px (~55% bigger, DEFAULT!)
    ExtraLarge = 2, // 16px Kindle XL
    Count = 3,
};

enum class PadLayout : uint8_t {
    Standard = 0, // Akai default: P1 Kick, P2 Snare, P3 Cl Hat, P4 Chord
    Mirrored = 1, // 2-hand ergonomic mirrored drum layout
};

enum class QuantizeStrength : uint8_t {
    Off = 0,
    Half50 = 1,
    Full100 = 2,
};

enum class ExitAction : uint8_t {
    None = 0,
    ReturnToSelector = 1, // Exit code 0 -> MP Selector
    LaunchMpcApp = 2,     // Exit code 42 -> Stock ac50.service
    Reboot = 3,           // Exit code 43 -> clean reboot
    PowerOff = 4,         // Exit code 44 -> clean poweroff
};

struct Rgb {
    uint8_t r;
    uint8_t g;
    uint8_t b;
};

struct PadParams {
    char name[16];
    char sample_path[256];
    uint32_t start_frame;
    uint32_t end_frame;   // 0 = full sample length
    float tune_semi;      // -24.0 .. +24.0
    float attack_ms;      // 0.0 .. 120.0
    float decay_ms;       // 20.0 .. 4000.0 (0 = full natural tail)
    float lpf_norm;       // 0.0 .. 1.0 (1.0 = fully open)
    float hpf_norm;       // 0.0 .. 1.0 (0.0 = bypass)
    float level;          // 0.0 .. 1.2
    float pan;            // -1.0 .. +1.0
    int8_t mute_group;    // -1 = poly, 1=hats, 2=chords, 3=bass, 4=chops
    bool one_shot;        // true = one-shot, false = note-on
    uint8_t track_idx;    // Default track assignment (0..3)
};

struct WaveformPeaks {
    bool valid;
    int8_t min_val[kPeakBins];
    int8_t max_val[kPeakBins];
};

struct StepCell {
    uint16_t pad_mask; // Bitmask of kit slots 0..15 active on this step
    uint8_t vel;       // 0..127 recorded velocity
    int8_t micro_ms;   // Signed micro-timing offset (-45..+45 ms)
};

struct SequenceData {
    uint8_t step_count; // 16 (1 bar), 32 (2 bars), or 64 (4 bars)
    StepCell tracks[kNumTracks][kSeqMaxSteps];
};

struct UndoRecord {
    uint8_t seq_idx;
    uint8_t track_idx;
    uint8_t step;
    uint8_t pad_slot;
    uint8_t prev_vel;
    int8_t prev_micro_ms;
    bool was_add;
};

struct KnobPickup {
    uint8_t raw_pos;  // Last hardware CC value (0..127)
    float param_val;  // Current normalized parameter value (0..1)
    bool hooked;      // true once physical pot catches up to param_val
};

struct CreditEntry {
    char file[32];
    char license[16];
    char author[48];
};

struct CoursePackInfo {
    char id[32];
    char title[36];
    char dir[256];
};

struct CourseData {
    char id[32];
    char title[36];
    char author[32];
    PadParams kit[kTotalSlots];
    UnitDef units[kMaxUnits];
    uint8_t unit_count;
    LessonSpec lessons[kMaxLessons];
    uint8_t lesson_count;
    CreditEntry credits[kMaxCredits];
    uint8_t credit_count;
};

struct StudioReport {
    bool evaluated;
    bool mastered;
    uint16_t total_hits;
    uint16_t kick_hits;
    uint16_t snare_hits;
    uint16_t hat_hits;
    uint16_t sync_16th_hits;
    float avg_offset_ms;
    float spread_ms;
    uint8_t min_vel;
    uint8_t max_vel;
    int8_t step_offset_ms[kSeqSteps2Bar];
    uint8_t step_vel[kSeqSteps2Bar];
    char headline[40];
    char coach_1[46];
    char coach_2[46];
};

struct UserProfile {
    uint8_t theme;
    uint8_t layout;
    uint8_t free_studio;
    uint8_t metronome_on;
    uint8_t font_size;        // 0=Normal, 1=Large (default), 2=XL
    uint8_t intro_dismissed;  // 0=Show Welcome intro on boot, 1=Never show again
    uint32_t completed_mask;  // Bitmask of completed micro-lessons 0..23
    uint8_t last_lesson;
    char active_course[32];   // Active course folder id (e.g. "01-mpc-fundamentals")
};

} // namespace mm
