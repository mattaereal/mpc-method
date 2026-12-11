// SPDX-License-Identifier: MIT
#pragma once

#include <stddef.h>
#include <stdint.h>

namespace mm {

constexpr int kScreenW = 320;
constexpr int kScreenH = 240;
constexpr int kSampleRate = 44100;
constexpr int kNumPads = 16;
constexpr int kTotalSlots = 32;      // 0..15 user kit, 16..23 course beds/bass, 24..31 Book A/B demos
constexpr int kMaxVoices = 24;
constexpr int kNumTracks = 4;        // 0=Drums, 1=Chops, 2=Bass, 3=Perc
constexpr int kNumSequences = 4;     // A, B, C, D
constexpr int kSeqSteps2Bar = 32;
constexpr int kSeqMaxSteps = 64;     // Up to 4 bars (16th-note resolution)
constexpr int kPeakBins = 128;
constexpr int kMaxChapters = 8;
constexpr int kMaxGuidePages = 4;
constexpr int kMaxGuideLines = 6;
constexpr int kMaxProNotes = 96;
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
    Console = 0,      // Primary live studio view (boot straight into sound!)
    Guide = 1,        // On-demand Warm Paper Kindle reference + A/B audio demos (B1)
    Check = 2,        // Craft diagnostic evaluation / Groove Map / Ear A/B Commit (B3)
    ChapterShelf = 3, // Chapter selector, Free Studio toggle, Credits
    Settings = 4,     // SHIFT + P16: Theme, Layout, Click, Credits, Reset
    PowerMenu = 5,    // Power button modal: Stay, Stock MPC, MP Selector, Reboot, Power Off
};

enum class ConsoleMode : uint8_t {
    Seq = 0,         // Main 4-track pattern & pocket view
    TimeCorrect = 1, // SHIFT + P14: K1 Quantize Div, K2 Shift nudge, K3 Swing
    Sample = 2,      // SAMPLE: 2-page 3-knob sample & pad parameter view
    Mute = 3,        // MUTE: 4-track mute/solo console
};

enum class UiTheme : uint8_t {
    WarmPaper = 0,   // Calm e-ink light theme (signature MPC Method look)
    StudioSlate = 1, // High-contrast dark OLED studio theme
    Count = 2,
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

enum class CheckKind : uint8_t {
    GroovePresence = 0, // Ch 0: sustained Kick+Snare+Hat across both bars + Groove Map
    SwingEarCommit = 1, // Ch 1: 16th-note syncopation + Swing + Blind Straight vs Swung Ear Commit
    RoadmapStub = 2,    // Ch 2..7 (Milestone 2-4 chapters previewable in Free Studio)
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

// Real Akai per-pad parameters (shared by live DSP and offline resample/export)
struct PadParams {
    char name[16];
    char sample_path[96];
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

// Recorded sequencer cell supporting real per-step micro-timing & velocity!
struct StepCell {
    uint16_t pad_mask;      // Bitmask of kit slots 0..15 active on this step
    uint8_t vel;            // 0..127 recorded velocity
    int8_t micro_ms;        // Signed micro-timing offset (-45..+45 ms) for real Quantize Off/50%/100%!
};

struct SequenceData {
    uint8_t step_count; // 32 (2 bars) or 64 (4 bars)
    StepCell tracks[kNumTracks][kSeqMaxSteps];
};

struct UndoRecord {
    uint8_t seq_idx;
    uint8_t track_idx;
    uint8_t step;
    uint8_t pad_slot;
    uint8_t prev_vel;
    int8_t prev_micro_ms;
    bool was_add; // true = added note (undo removes), false = removed note (undo restores)
};

// Soft-takeover state for physical analog pots K1..K3 and Fader (CC 16..18, 20)
struct KnobPickup {
    uint8_t raw_pos;      // Last hardware CC value (0..127)
    float param_val;      // Current normalized parameter value (0..1)
    bool hooked;          // true once physical pot catches up to param_val
};

struct GuidePage {
    char heading[36];
    char lines[kMaxGuideLines][44];
    uint8_t line_count;
    char key_pill[28];
    char demo_a_label[20];
    char demo_b_label[20];
    int8_t demo_a_slot; // Slot in 24..31 (-1 if none)
    int8_t demo_b_slot; // Slot in 24..31 (-1 if none)
};

struct ProNote {
    float beat;      // 0.0 .. 8.0
    uint8_t slot;    // 0..23
    uint8_t vel;     // 1..127
};

struct ChapterDef {
    char id[32];
    uint8_t number;
    char title[36];
    char subtitle[44];
    char coach_prompt[48];
    float bpm;
    uint8_t bars;
    uint16_t unlocked_pads;     // Bitmask of pads highlighted for this chapter
    uint32_t unlocked_buttons;  // Bitmask of mode buttons unlocked at this chapter
    uint8_t unlocked_knobs;     // Bitmask of K1(1), K2(2), K3(4), Fader(8)
    Button focus_button;        // Newly taught button (pulses gently if LED-equipped)
    int8_t bed_slot;            // Optional warm musical chord/bass bed slot (-1 if none)
    CheckKind check_kind;
    bool implemented;           // true for M1 chapters (Ch 0 & 1), false for M2-M4 roadmap previews
    GuidePage pages[kMaxGuidePages];
    uint8_t page_count;
    ProNote pro_notes[kMaxProNotes];
    uint16_t pro_note_count;
    // Blind Ear Commit config (e.g. Ch 1 Straight vs Swung A/B quiz)
    int8_t quiz_slot_a;
    int8_t quiz_slot_b;
    uint8_t quiz_answer; // 0 = A is Swung, 1 = B is Swung
    char quiz_prompt[44];
    char quiz_opt_a[22];
    char quiz_opt_b[22];
};

struct CreditEntry {
    char file[32];
    char license[16];
    char author[36];
};

struct CourseData {
    char id[32];
    char title[36];
    char author[32];
    PadParams kit[kTotalSlots];
    ChapterDef chapters[kMaxChapters];
    uint8_t chapter_count;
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
    int8_t step_offset_ms[kSeqSteps2Bar]; // Groove Map timing offset per step
    uint8_t step_vel[kSeqSteps2Bar];      // Groove Map velocity per step
    char headline[40];
    char coach_1[46];
    char coach_2[46];
};

struct UserProfile {
    uint8_t theme;
    uint8_t layout;
    uint8_t free_studio;
    uint8_t metronome_on;
    uint16_t mastered_mask; // Bitmask of chapters 0..7 mastered
    uint8_t last_chapter;
};

} // namespace mm
