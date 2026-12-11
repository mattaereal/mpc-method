// SPDX-License-Identifier: MIT
#include "curriculum.h"
#include "math_util.h"

#include <stdio.h>
#include <stdlib.h>
#include <string>

namespace mm {

namespace {

void set_pad(PadParams& p, const char* name, const char* rel_path,
             float level, float pan, int8_t mute_group, uint8_t track_idx) {
    memset(&p, 0, sizeof(p));
    str_copy(p.name, sizeof(p.name), name);
    str_copy(p.sample_path, sizeof(p.sample_path), rel_path);
    p.start_frame = 0;
    p.end_frame = 0;
    p.tune_semi = 0.0f;
    p.attack_ms = 0.0f;
    p.decay_ms = 0.0f;
    p.lpf_norm = 1.0f;
    p.hpf_norm = 0.0f;
    p.level = level;
    p.pan = pan;
    p.mute_group = mute_group;
    p.one_shot = true;
    p.track_idx = track_idx;
}

void set_softkeys(ChromeSpec& ch, const char* b1, const char* b2, const char* b3) {
    str_copy(ch.softkeys[0], sizeof(ch.softkeys[0]), b1);
    str_copy(ch.softkeys[1], sizeof(ch.softkeys[1]), b2);
    str_copy(ch.softkeys[2], sizeof(ch.softkeys[2]), b3);
}

void add_knob(ChromeSpec& ch, KnobParam param, const char* label) {
    if (ch.knob_count >= 3) return;
    KnobBinding& kb = ch.knobs[ch.knob_count++];
    kb.param = param;
    str_copy(kb.label, sizeof(kb.label), label);
}

void set_lane(LessonSpec& l, int idx, uint8_t pad_slot, uint8_t color_idx,
              const char* name, const char* starter) {
    if (idx < 0 || idx >= kMaxStepLanes) return;
    StepLaneDef& d = l.grid_lanes[idx];
    d.pad_slot = pad_slot;
    d.color_idx = color_idx;
    str_copy(d.name, sizeof(d.name), name);
    str_copy(d.starter, sizeof(d.starter), starter ? starter : "................");
}

void add_preset(LessonSpec& l, const char* name, float bpm,
                const char* p0, const char* p1 = nullptr, const char* p2 = nullptr) {
    if (l.preset_count >= kMaxPresets) return;
    StepPreset& pr = l.presets[l.preset_count++];
    str_copy(pr.name, sizeof(pr.name), name);
    pr.bpm = bpm;
    str_copy(pr.patterns[0], sizeof(pr.patterns[0]), p0 ? p0 : "................");
    str_copy(pr.patterns[1], sizeof(pr.patterns[1]), p1 ? p1 : "................");
    str_copy(pr.patterns[2], sizeof(pr.patterns[2]), p2 ? p2 : "................");
    str_copy(pr.patterns[3], sizeof(pr.patterns[3]), "................");
}

void add_shaper_preset(LessonSpec& l, const char* name, float p1, float p2) {
    if (l.shaper_preset_count >= 4) return;
    int i = l.shaper_preset_count++;
    str_copy(l.shaper_preset_names[i], sizeof(l.shaper_preset_names[i]), name);
    l.shaper_preset_p1[i] = p1;
    l.shaper_preset_p2[i] = p2;
}

constexpr uint32_t kNavButtons =
    btn_bit(Button::B1) | btn_bit(Button::B2) | btn_bit(Button::B3) |
    btn_bit(Button::Shift) | btn_bit(Button::WheelPush) | btn_bit(Button::Power);

constexpr uint32_t kTransportButtons =
    kNavButtons | btn_bit(Button::Play) | btn_bit(Button::Stop);

} // namespace

void load_builtin_course(CourseData& out) {
    memset(&out, 0, sizeof(out));
    str_copy(out.id, sizeof(out.id), "01-mpc-fundamentals");
    str_copy(out.title, sizeof(out.title), "Beats, Groove & Sound");
    str_copy(out.author, sizeof(out.author), "MPC Method");

    // 16 curated real instrument pads (Acoustic/Vintage drums + 1977 Fender Rhodes Mark I)
    set_pad(out.kit[0],  "Kick",       "samples/kick_warm.wav",      0.96f,  0.00f, -1, 0);
    set_pad(out.kit[1],  "Snare",      "samples/snare_crack.wav",    0.92f,  0.00f, -1, 0);
    set_pad(out.kit[2],  "Closed Hat", "samples/hat_closed.wav",     0.78f,  0.14f,  1, 0);
    set_pad(out.kit[3],  "Rhodes",     "samples/rhodes_dm9.wav",     0.86f,  0.00f,  2, 1);

    set_pad(out.kit[4],  "808 Sub",    "samples/kick_808.wav",       0.92f,  0.00f,  3, 2);
    set_pad(out.kit[5],  "Clap",       "samples/clap_room.wav",      0.86f,  0.06f, -1, 0);
    set_pad(out.kit[6],  "Open Hat",   "samples/hat_open.wav",       0.72f,  0.18f,  1, 0);
    set_pad(out.kit[7],  "Rimshot",    "samples/rim_wood.wav",       0.80f, -0.14f, -1, 3);

    set_pad(out.kit[8],  "Low Tom",    "samples/tom_low.wav",        0.86f, -0.22f, -1, 3);
    set_pad(out.kit[9],  "Shaker",     "samples/shaker_soft.wav",    0.68f, -0.20f, -1, 3);
    set_pad(out.kit[10], "High Tom",   "samples/tom_high.wav",       0.82f,  0.22f, -1, 3);
    set_pad(out.kit[11], "Ride",       "samples/ride_jazz.wav",      0.72f,  0.25f, -1, 3);

    set_pad(out.kit[12], "Dm9",        "samples/rhodes_dm9.wav",     0.84f,  0.00f,  2, 1);
    set_pad(out.kit[13], "G13",        "samples/rhodes_g13.wav",     0.84f,  0.00f,  2, 1);
    set_pad(out.kit[14], "Cmaj9",      "samples/rhodes_cmaj9.wav",   0.84f,  0.00f,  2, 1);
    set_pad(out.kit[15], "A7alt",      "samples/rhodes_a7.wav",      0.84f,  0.00f,  2, 1);

    // Backing beds & bass (slots 16..23)
    set_pad(out.kit[16], "Soul Bed",   "samples/bed_soul_90.wav",    0.72f,  0.00f,  4, 1);
    set_pad(out.kit[17], "Bass D",     "samples/bass_finger_d.wav",  0.88f,  0.00f,  3, 2);
    set_pad(out.kit[18], "Soul 92",    "samples/bed_soul_92.wav",    0.72f,  0.00f,  4, 1);

    // Demo slots (24..31)
    set_pad(out.kit[24], "Demo Dry",   "demos/ch0_drums_only.wav",   0.88f,  0.00f, -1, 1);
    set_pad(out.kit[25], "Demo Full",  "demos/ch0_full_groove.wav",  0.88f,  0.00f, -1, 1);
    set_pad(out.kit[26], "Straight",   "demos/ch1_straight_50.wav",  0.88f,  0.00f, -1, 1);
    set_pad(out.kit[27], "Swung 60",   "demos/ch1_swung_60.wav",     0.88f,  0.00f, -1, 1);

    // Default open-license credits (overwritten when PROVENANCE.csv loads)
    out.credit_count = 2;
    str_copy(out.credits[0].file, sizeof(out.credits[0].file), "rhodes_*.wav / bed_*.wav");
    str_copy(out.credits[0].license, sizeof(out.credits[0].license), "CC-BY-4.0");
    str_copy(out.credits[0].author, sizeof(out.credits[0].author), "jRhodes3d (Jeffrey Learman)");

    str_copy(out.credits[1].file, sizeof(out.credits[1].file), "kick/snare/hats/toms/bass");
    str_copy(out.credits[1].license, sizeof(out.credits[1].license), "GS-v2.0 Open");
    str_copy(out.credits[1].author, sizeof(out.credits[1].author), "GeneralUser GS (S. C. Collins)");

    // Units
    out.unit_count = 3;
    str_copy(out.units[0].title, sizeof(out.units[0].title), "1. Make Beats");
    str_copy(out.units[0].subtitle, sizeof(out.units[0].subtitle), "Sounds, Grid, Tempo, Swing & Live");
    str_copy(out.units[1].title, sizeof(out.units[1].title), "2. Shape Sound");
    str_copy(out.units[1].subtitle, sizeof(out.units[1].subtitle), "Filters, Envelopes, Reverb & Echo");
    str_copy(out.units[2].title, sizeof(out.units[2].title), "MPC Playground");
    str_copy(out.units[2].subtitle, sizeof(out.units[2].subtitle), "Full 4-Track MPC Workstation");

    out.lesson_count = 11;

    // -------------------------------------------------------------------------
    // UNIT 1: MAKE BEATS (7 bite-sized interactive lessons)
    // -------------------------------------------------------------------------

    // 0: 1.1 Meet the Sounds (Zero jargon, zero knobs, only 4 glowing pads!)
    {
        LessonSpec& l = out.lessons[0];
        str_copy(l.id, sizeof(l.id), "u1-01-meet-sounds");
        l.unit_idx = 0;
        str_copy(l.code, sizeof(l.code), "1.1");
        str_copy(l.title, sizeof(l.title), "Meet the Sounds");
        str_copy(l.prompt, sizeof(l.prompt), "Tap the 4 glowing pads to hear your kit. Wheel inspects.");
        str_copy(l.why, sizeof(l.why),
                 "Almost every song starts with four roles: a deep Kick for low weight, a sharp Snare in the middle, a crisp Hi-Hat for fast motion, and a warm Chord for mood. Tap Pads 1 to 4 to feel how each sits in its own frequency space. Press B2 anytime to hear all four play together.");
        l.widget = WidgetKind::PadLab;
        l.pad_lab_sub = PadLabSub::MeetSounds;
        l.default_bpm = 90.0f;
        l.chrome.top_badges = kTopTitle;
        l.chrome.enabled_buttons = kNavButtons | btn_bit(Button::Play) | btn_bit(Button::Stop);
        set_softkeys(l.chrome, "B1: Topics", "B2: Hear Beat", "B3: Next >");
        l.goal.kind = GoalKind::TapPads;
        l.goal.target_mask = 0x000Fu;
        l.lab_pad_count = 4;
        l.lab_pads[0] = 0; str_copy(l.lab_captions[0], sizeof(l.lab_captions[0]), "Low thump (foundation)");
        l.lab_pads[1] = 1; str_copy(l.lab_captions[1], sizeof(l.lab_captions[1]), "Sharp snap (backbeat)");
        l.lab_pads[2] = 2; str_copy(l.lab_captions[2], sizeof(l.lab_captions[2]), "Crisp tick (top motion)");
        l.lab_pads[3] = 3; str_copy(l.lab_captions[3], sizeof(l.lab_captions[3]), "Warm keys (harmony)");
    }

    // 1: 1.2 The Kick Pulse (Consistent 1-Beat-per-Row StepGrid, Col 0 only!)
    {
        LessonSpec& l = out.lessons[1];
        str_copy(l.id, sizeof(l.id), "u1-02-kick-pulse");
        l.unit_idx = 0;
        str_copy(l.code, sizeof(l.code), "1.2");
        str_copy(l.title, sizeof(l.title), "The Kick Pulse");
        str_copy(l.prompt, sizeof(l.prompt), "Each row is 1 beat. Tap the left column (1-4) for Kick.");
        str_copy(l.why, sizeof(l.why),
                 "Music counts in repeating groups of four beats called a Bar: 1, 2, 3, 4. On your 4x4 pads, each row from top to bottom is one beat, and the left column marks beats 1, 2, 3, and 4. Placing a Kick on every beat makes a House pulse. Placing it on 1 and 3 leaves room for Hip-Hop bounce.");
        l.widget = WidgetKind::StepGrid;
        l.default_bpm = 104.0f;
        l.carry_pattern = false;
        l.chrome.top_badges = kTopTitle | kTopTransport;
        l.chrome.enabled_buttons = kTransportButtons;
        set_softkeys(l.chrome, "B1: Topics", "B2: Example", "B3: Next >");
        l.goal.kind = GoalKind::PlaceSteps;
        l.goal.target_lane = 0;
        l.goal.min_hits = 2;
        l.grid_subdivision = 4;
        l.grid_lane_count = 1;
        l.grid_initial_lane = 0;
        set_lane(l, 0, 0, 0, "Kick", "x.......x.......");
        add_preset(l, "Four on Floor", 118.0f, "x...x...x...x...");
        add_preset(l, "Boom-Bap 1&3",  92.0f,  "x.......x.......");
        add_preset(l, "Half-Time",     90.0f,  "x...............");
    }

    // 2: 1.3 Backbeat Snare (2 lanes, carries Kick forward!)
    {
        LessonSpec& l = out.lessons[2];
        str_copy(l.id, sizeof(l.id), "u1-03-backbeat-snare");
        l.unit_idx = 0;
        str_copy(l.code, sizeof(l.code), "1.3");
        str_copy(l.title, sizeof(l.title), "Backbeat Snare");
        str_copy(l.prompt, sizeof(l.prompt), "Tap Rows 2 & 4 for Snare. Turn Wheel to switch lane.");
        str_copy(l.why, sizeof(l.why),
                 "Put a Kick on beats 1 and 3 and a Snare on beats 2 and 4. That push and pull is called the Backbeat, and it anchors rock, pop, funk, house, and hip-hop. Turn the Wheel or press Minus/Plus anytime to switch between editing Snare and Kick.");
        l.widget = WidgetKind::StepGrid;
        l.default_bpm = 96.0f;
        l.carry_pattern = true;
        l.chrome.top_badges = kTopTitle | kTopTransport;
        l.chrome.enabled_buttons = kTransportButtons | btn_bit(Button::Minus) | btn_bit(Button::Plus);
        set_softkeys(l.chrome, "B1: Topics", "B2: Example", "B3: Next >");
        l.goal.kind = GoalKind::PlaceSteps;
        l.goal.target_lane = 1;
        l.goal.target_mask = (1u << 4) | (1u << 12); // Beats 2 & 4
        l.goal.min_hits = 2;
        l.grid_subdivision = 4;
        l.grid_lane_count = 2;
        l.grid_initial_lane = 1; // Snare ready to place!
        set_lane(l, 0, 0, 0, "Kick",  "x.......x.......");
        set_lane(l, 1, 1, 1, "Snare", "................");
        add_preset(l, "Backbeat 2&4",  96.0f,  "x.......x.......", "....x.......x...");
        add_preset(l, "Four on Floor", 120.0f, "x...x...x...x...", "....x.......x...");
        add_preset(l, "Dub Drop",      84.0f,  "x...............", "........x.......");
    }

    // 3: 1.4 Hi-Hats & Genres (3 lanes, opens Col 2 '&' for 8th notes!)
    {
        LessonSpec& l = out.lessons[3];
        str_copy(l.id, sizeof(l.id), "u1-04-hihats-genres");
        l.unit_idx = 0;
        str_copy(l.code, sizeof(l.code), "1.4");
        str_copy(l.title, sizeof(l.title), "Hi-Hats & Genres");
        str_copy(l.prompt, sizeof(l.prompt), "Col 3 is '&' (half-beat). Wheel switches lane, B2 = Genres.");
        str_copy(l.why, sizeof(l.why),
                 "Splitting each beat in half gives you 8th notes: 1 & 2 & 3 & 4 &. Column 1 is the beat, and Column 3 is the '&' halfway between beats. Try B2 to switch between Boom-Bap, House, and We Will Rock You using the exact same 3 drums.");
        l.widget = WidgetKind::StepGrid;
        l.default_bpm = 92.0f;
        l.carry_pattern = true;
        l.chrome.top_badges = kTopTitle | kTopTransport;
        l.chrome.enabled_buttons = kTransportButtons | btn_bit(Button::Minus) | btn_bit(Button::Plus);
        set_softkeys(l.chrome, "B1: Topics", "B2: Genre", "B3: Next >");
        l.goal.kind = GoalKind::PlaceSteps;
        l.goal.target_lane = 2;
        l.goal.min_hits = 4;
        l.grid_subdivision = 8; // Cols 0 & 2 active!
        l.grid_lane_count = 3;
        l.grid_initial_lane = 2; // Closed Hat selected!
        set_lane(l, 0, 0, 0, "Kick",       "x.......x.x.....");
        set_lane(l, 1, 1, 1, "Snare",      "....x.......x...");
        set_lane(l, 2, 2, 2, "Closed Hat", "x.o.x.o.x.o.x.o.");
        add_preset(l, "Boom-Bap",        92.0f,  "x.......x.x.....", "....x.......x...", "x.o.x.o.x.o.x.o.");
        add_preset(l, "House 4/4",       122.0f, "x...x...x...x...", "....x.......x...", "..x...x...x...x.");
        add_preset(l, "We Will Rock You", 82.0f, "x.x.....x.x.....", "....x.......x...", "................");
        add_preset(l, "Clear Hats",      0.0f,   "x.......x.......", "....x.......x...", "................");
    }

    // 4: 1.5 Tempo (BPM) (First time BPM & Tap Tempo appear!)
    {
        LessonSpec& l = out.lessons[4];
        str_copy(l.id, sizeof(l.id), "u1-05-tempo-bpm");
        l.unit_idx = 0;
        str_copy(l.code, sizeof(l.code), "1.5");
        str_copy(l.title, sizeof(l.title), "Tempo (BPM)");
        str_copy(l.prompt, sizeof(l.prompt), "BPM = speed. Turn Knob 1 for BPM, Wheel for Genre Speed.");
        str_copy(l.why, sizeof(l.why),
                 "BPM measures how fast the pulse moves in Beats Per Minute. The exact same drum pattern feels laid-back at 75 BPM (Lo-Fi), head-nodding at 90 BPM (Hip-Hop), danceable at 124 BPM (House), and intense at 165 BPM (Drum & Bass). Turn Knob 1 smoothly for exact BPM, turn the Wheel to jump between genre speeds, or tap TAP TEMPO.");
        l.widget = WidgetKind::SoundShaper;
        l.shaper_viz = ShaperViz::TempoGauge;
        l.default_bpm = 90.0f;
        l.carry_pattern = true;
        l.chrome.top_badges = kTopTitle | kTopTransport | kTopBpm;
        l.chrome.enabled_buttons = kTransportButtons | btn_bit(Button::TapTempo);
        add_knob(l.chrome, KnobParam::Bpm, "Tempo (BPM)");
        l.chrome.wheel_param = KnobParam::None;
        set_softkeys(l.chrome, "B1: Topics", "B2: Speed", "B3: Next >");
        l.goal.kind = GoalKind::MoveParam;
        l.goal.min_delta = 0.08f; // ~10 BPM change
        l.shaper_init_p1 = (90.0f - 60.0f) / 115.0f;
        add_shaper_preset(l, "124 House",   (124.0f - 60.0f) / 115.0f, 0.0f);
        add_shaper_preset(l, "165 DnB",     (165.0f - 60.0f) / 115.0f, 0.0f);
        add_shaper_preset(l, "75 Lo-Fi",    (75.0f - 60.0f) / 115.0f, 0.0f);
        add_shaper_preset(l, "90 Hip-Hop",  (90.0f - 60.0f) / 115.0f, 0.0f);
    }

    // 5: 1.6 16th Bounce & Swing (All 16 pads open + visual e & a shift!)
    {
        LessonSpec& l = out.lessons[5];
        str_copy(l.id, sizeof(l.id), "u1-06-swing-16ths");
        l.unit_idx = 0;
        str_copy(l.code, sizeof(l.code), "1.6");
        str_copy(l.title, sizeof(l.title), "16th Bounce & Swing");
        str_copy(l.prompt, sizeof(l.prompt), "Cols 2 & 4 are 'e' & 'a'. Knob 1 = Swing, Wheel = Lane!");
        str_copy(l.why, sizeof(l.why),
                 "Splitting every beat into four gives 16th notes: 1 - e - & - a. Classic MPC Swing delays ONLY the 'e' and 'a' columns (Columns 2 and 4). Turn Knob 1 up to 58-64% and watch those columns pull back into classic head-nod bounce. Turn the Wheel anytime to switch between Kick, Snare, and Hat lanes.");
        l.widget = WidgetKind::StepGrid;
        l.default_bpm = 92.0f;
        l.carry_pattern = false; // Seed an unmistakable 16th groove so Swing works immediately!
        l.enable_chord_bed = false;
        l.chrome.top_badges = kTopTitle | kTopTransport | kTopBpm | kTopSwing;
        l.chrome.enabled_buttons = kTransportButtons | btn_bit(Button::Minus) | btn_bit(Button::Plus);
        add_knob(l.chrome, KnobParam::Swing, "MPC Swing");
        l.chrome.wheel_param = KnobParam::None;
        set_softkeys(l.chrome, "B1: Topics", "B2: Pattern", "B3: Next >");
        l.goal.kind = GoalKind::MoveParam;
        l.goal.min_delta = 0.28f; // Swing >= ~55%
        l.grid_subdivision = 16;
        l.grid_lane_count = 3;
        l.grid_initial_lane = 0;
        l.grid_show_swing = true;
        set_lane(l, 0, 0, 0, "Kick",       "x..x....x.x....x");
        set_lane(l, 1, 1, 1, "Snare",      "....x.......x...");
        set_lane(l, 2, 2, 2, "Closed Hat", "x.o.x.oxx.o.x.ox");
        add_preset(l, "16th Boom-Bap",  92.0f, "x..x....x.x....x", "....x.......x...", "x.o.x.oxx.o.x.ox");
        add_preset(l, "Funk Pocket",    96.0f, "x.....x.x..x....", "....x..o....x..o", "x.oxx.oxx.oxx.ox");
        add_preset(l, "Straight 8ths",  92.0f, "x.......x.x.....", "....x.......x...", "x.o.x.o.x.o.x.o.");
    }

    // 6: 1.7 Play It Live & Snap (Explicit bridge back to finger drumming + Quantize!)
    {
        LessonSpec& l = out.lessons[6];
        str_copy(l.id, sizeof(l.id), "u1-07-play-live-snap");
        l.unit_idx = 0;
        str_copy(l.code, sizeof(l.code), "1.7");
        str_copy(l.title, sizeof(l.title), "Play It Live & Snap");
        str_copy(l.prompt, sizeof(l.prompt), "Press SEQ REC to play Pads 1-4. K1 = Snap, Wheel = Step.");
        str_copy(l.why, sizeof(l.why),
                 "Now switch from clicking steps to playing live like a drummer! Pads 1 to 4 are Kick, Snare, Hat, and Rhodes again. Press SEQ REC to record over the warm 2-bar loop. Turn Knob 1 for Snap (Quantize: OFF, 50%, 100%). Turn the Wheel (or -/+) to move the amber cursor across all 32 steps, then press ERASE to delete that step.");
        l.widget = WidgetKind::PadLab;
        l.pad_lab_sub = PadLabSub::LiveRecBridge;
        l.default_bpm = 90.0f;
        l.carry_pattern = false;
        l.enable_chord_bed = true;
        l.chrome.top_badges = kTopTitle | kTopTransport | kTopBpm | kTopQuantize;
        l.chrome.enabled_buttons = kTransportButtons | btn_bit(Button::SeqRecord) |
                                   btn_bit(Button::Erase) | btn_bit(Button::Minus) | btn_bit(Button::Plus);
        add_knob(l.chrome, KnobParam::Quantize, "Snap (Quantize)");
        l.chrome.wheel_param = KnobParam::None;
        set_softkeys(l.chrome, "B1: Topics", "B2: Clear Beat", "B3: Next >");
        l.goal.kind = GoalKind::RecordHits;
        l.goal.min_hits = 4;
        l.lab_pad_count = 4;
        l.lab_pads[0] = 0; str_copy(l.lab_captions[0], sizeof(l.lab_captions[0]), "Kick");
        l.lab_pads[1] = 1; str_copy(l.lab_captions[1], sizeof(l.lab_captions[1]), "Snare");
        l.lab_pads[2] = 2; str_copy(l.lab_captions[2], sizeof(l.lab_captions[2]), "Closed Hat");
        l.lab_pads[3] = 3; str_copy(l.lab_captions[3], sizeof(l.lab_captions[3]), "Rhodes");
    }

    // -------------------------------------------------------------------------
    // UNIT 2: SHAPE SOUND (Ableton Learning Synths on MPC, 3 visual lessons)
    // -------------------------------------------------------------------------

    // 7: 2.1 Low-Pass Filter & Resonance (Live 20Hz-20kHz curve over PolyBLEP Saw Chord!)
    {
        LessonSpec& l = out.lessons[7];
        str_copy(l.id, sizeof(l.id), "u2-01-lowpass-filter");
        l.unit_idx = 1;
        str_copy(l.code, sizeof(l.code), "2.1");
        str_copy(l.title, sizeof(l.title), "Low-Pass Filter");
        str_copy(l.prompt, sizeof(l.prompt), "Low-Pass cuts highs. K1 Cutoff, K2 Reso, Wheel = Sound.");
        str_copy(l.why, sizeof(l.why),
                 "A Low-Pass Filter lets low frequencies pass and rolls off bright highs above the Cutoff point, creating that warm underwater club sound. Resonance boosts a sharp peak right at the Cutoff edge. Turn Knob 1 for Cutoff, Knob 2 for Resonance, and turn the Wheel (or B2) to switch between Saw, Square, and Rhodes.");
        l.widget = WidgetKind::SoundShaper;
        l.shaper_viz = ShaperViz::FilterCurve;
        l.default_bpm = 94.0f;
        l.enable_synth_loop = true;
        l.chrome.top_badges = kTopTitle | kTopTransport | kTopBpm;
        l.chrome.enabled_buttons = kTransportButtons;
        add_knob(l.chrome, KnobParam::MasterLpf,  "Cutoff");
        add_knob(l.chrome, KnobParam::MasterReso, "Resonance");
        l.chrome.wheel_param = KnobParam::None;
        set_softkeys(l.chrome, "B1: Topics", "B2: Sound", "B3: Next >");
        l.goal.kind = GoalKind::MoveParam;
        l.goal.min_delta = 0.25f;
        l.shaper_init_p1 = 0.88f; // Open bright saw so sweeping down is unmistakable!
        l.shaper_init_p2 = 0.28f;
        add_shaper_preset(l, "Saw Synth",    0.88f, 0.28f);
        add_shaper_preset(l, "Square Synth", 0.72f, 0.42f);
        add_shaper_preset(l, "Rhodes+Drums", 0.65f, 0.22f);
    }

    // 8: 2.2 Attack & Decay Envelope (Live ADSR polygon + amplitude dot!)
    {
        LessonSpec& l = out.lessons[8];
        str_copy(l.id, sizeof(l.id), "u2-02-attack-decay");
        l.unit_idx = 1;
        str_copy(l.code, sizeof(l.code), "2.2");
        str_copy(l.title, sizeof(l.title), "Attack & Decay");
        str_copy(l.prompt, sizeof(l.prompt), "K1 Attack, K2 Decay shape the wave. Wheel = Preset!");
        str_copy(l.why, sizeof(l.why),
                 "An Envelope shapes how loud a sound is over time. Short Attack + short Decay turns a synth wave into a punchy funk pluck. Slow Attack + long Decay turns the exact same sound into a floating cinematic pad. Turn Knob 1 for Attack, Knob 2 for Decay, and turn the Wheel (or B2) to compare presets.");
        l.widget = WidgetKind::SoundShaper;
        l.shaper_viz = ShaperViz::EnvelopeGraph;
        l.default_bpm = 94.0f;
        l.enable_synth_loop = true;
        l.chrome.top_badges = kTopTitle | kTopTransport | kTopBpm;
        l.chrome.enabled_buttons = kTransportButtons;
        add_knob(l.chrome, KnobParam::SynthAttack, "Attack");
        add_knob(l.chrome, KnobParam::SynthDecay,  "Decay");
        l.chrome.wheel_param = KnobParam::None;
        set_softkeys(l.chrome, "B1: Topics", "B2: Preset", "B3: Next >");
        l.goal.kind = GoalKind::MoveParam;
        l.goal.min_delta = 0.22f;
        l.shaper_init_p1 = 0.05f; // Crisp start
        l.shaper_init_p2 = 0.35f; // Medium pluck
        add_shaper_preset(l, "Tight Pluck", 0.02f, 0.14f);
        add_shaper_preset(l, "Warm Keys",   0.08f, 0.46f);
        add_shaper_preset(l, "Slow Swell",  0.72f, 0.85f);
    }

    // 9: 2.3 Space: Reverb & Echo (Live dotted-8th ping-pong taps & room halo!)
    {
        LessonSpec& l = out.lessons[9];
        str_copy(l.id, sizeof(l.id), "u2-03-reverb-echo");
        l.unit_idx = 1;
        str_copy(l.code, sizeof(l.code), "2.3");
        str_copy(l.title, sizeof(l.title), "Reverb & Echo");
        str_copy(l.prompt, sizeof(l.prompt), "K1 Echo repeats on beat, K2 Reverb adds room. Wheel = Space.");
        str_copy(l.why, sizeof(l.why),
                 "Dry sounds sit right in your face. Delay (Echo) bounces rhythmic repeats between Left and Right speakers synced to your BPM. Reverb puts your chords and snare inside a real room or hall. Turn Knob 1 for Echo, Knob 2 for Reverb, and turn the Wheel (or B2) to switch Dry, Dub, and Hall presets.");
        l.widget = WidgetKind::SoundShaper;
        l.shaper_viz = ShaperViz::SpaceTail;
        l.default_bpm = 90.0f;
        l.enable_synth_loop = true;
        l.chrome.top_badges = kTopTitle | kTopTransport | kTopBpm;
        l.chrome.enabled_buttons = kTransportButtons;
        add_knob(l.chrome, KnobParam::MasterDelay,  "Echo (Delay)");
        add_knob(l.chrome, KnobParam::MasterReverb, "Reverb (Room)");
        l.chrome.wheel_param = KnobParam::None;
        set_softkeys(l.chrome, "B1: Topics", "B2: Space", "B3: Studio >");
        l.goal.kind = GoalKind::MoveParam;
        l.goal.min_delta = 0.22f;
        l.shaper_init_p1 = 0.32f;
        l.shaper_init_p2 = 0.22f;
        add_shaper_preset(l, "Dry Close", 0.00f, 0.04f);
        add_shaper_preset(l, "Dub Echo",  0.68f, 0.24f);
        add_shaper_preset(l, "Big Hall",  0.35f, 0.78f);
    }

    // -------------------------------------------------------------------------
    // UNIT 3: OPEN MPC PLAYGROUND (Full 4-track workstation!)
    // -------------------------------------------------------------------------
    {
        LessonSpec& l = out.lessons[10];
        str_copy(l.id, sizeof(l.id), "mpc-playground");
        l.unit_idx = 2;
        str_copy(l.code, sizeof(l.code), "FREE");
        str_copy(l.title, sizeof(l.title), "MPC Playground");
        str_copy(l.prompt, sizeof(l.prompt), "Full 4-track MPC studio: SEQ, SAMPLE, MUTE & SHIFT+P14.");
        str_copy(l.why, sizeof(l.why),
                 "Everything you learned works together here. All 16 pads, 4 tracks (Drums, Chords, Bass, Perc), live SEQ REC, Step Cursor ERASE (-/+), SHIFT+P14 Time Correct Swing, SAMPLE waveform trim, MUTE performance, and SHIFT+P16 Settings are unlocked. Press B1 anytime to jump back to lessons.");
        l.widget = WidgetKind::Playground;
        l.default_bpm = 90.0f;
        l.carry_pattern = true;
        l.enable_chord_bed = false; // Every note in Playground is visibly drawn in the 4 tracks!
        l.chrome.top_badges = kTopTitle | kTopTransport | kTopBpm | kTopQuantize | kTopSwing;
        l.chrome.enabled_buttons = kTransportButtons |
                                   btn_bit(Button::SeqRecord) | btn_bit(Button::Erase) |
                                   btn_bit(Button::Minus) | btn_bit(Button::Plus) |
                                   btn_bit(Button::TapTempo) | btn_bit(Button::Seq) |
                                   btn_bit(Button::Sample) | btn_bit(Button::Mute) |
                                   btn_bit(Button::PadBank);
        add_knob(l.chrome, KnobParam::Quantize,  "Snap");
        add_knob(l.chrome, KnobParam::MasterLpf, "Filter");
        add_knob(l.chrome, KnobParam::Swing,     "Swing");
        set_softkeys(l.chrome, "B1: Topics", "B2: Preset", "B3: Groove");
        l.goal.kind = GoalKind::None;
    }
}

bool load_provenance_csv(const char* csv_path, CourseData& out) {
    FILE* f = fopen(csv_path, "rb");
    if (!f) return false;
    char line[256];
    bool first = true;
    uint8_t cnt = 0;
    while (fgets(line, sizeof(line), f) && cnt < kMaxCredits) {
        if (first) { first = false; continue; }
        size_t len = strlen(line);
        while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r')) line[--len] = '\0';
        if (len == 0) continue;
        char* p1 = strchr(line, ',');
        if (!p1) continue;
        *p1++ = '\0';
        char* p2 = strchr(p1, ',');
        if (!p2) continue;
        *p2++ = '\0';
        char* p3 = strchr(p2, ',');
        if (p3) *p3 = '\0';

        str_copy(out.credits[cnt].file, sizeof(out.credits[cnt].file), line);
        str_copy(out.credits[cnt].license, sizeof(out.credits[cnt].license), p1);
        str_copy(out.credits[cnt].author, sizeof(out.credits[cnt].author), p2);
        cnt++;
    }
    fclose(f);
    if (cnt > 0) out.credit_count = cnt;
    return cnt > 0;
}

int load_course_samples(const CourseData& course, const char* base_dir, SampleStore& store) {
    if (!base_dir || !base_dir[0]) return 0;
    int loaded = 0;
    char full[384];
    for (int s = 0; s < kTotalSlots; ++s) {
        if (!course.kit[s].sample_path[0]) continue;
        snprintf(full, sizeof(full), "%s/%s", base_dir, course.kit[s].sample_path);
        if (store.load_wav_file(s, full)) {
            loaded++;
        }
    }
    return loaded;
}

namespace {

bool find_json_int(const char* json, const char* key, int& out_val) {
    char pat[48];
    snprintf(pat, sizeof(pat), "\"%s\"", key);
    const char* p = strstr(json, pat);
    if (!p) return false;
    p += strlen(pat);
    while (*p == ' ' || *p == '\t' || *p == ':') ++p;
    if (*p != '-' && (*p < '0' || *p > '9')) return false;
    out_val = atoi(p);
    return true;
}

} // namespace

bool parse_profile_json(const char* json, size_t len, UserProfile& out) {
    out.theme = static_cast<uint8_t>(UiTheme::StudioSlate);
    out.layout = 0;
    out.free_studio = 0;
    out.metronome_on = 1;
    out.font_size = static_cast<uint8_t>(FontSize::Large);
    out.intro_dismissed = 0;
    out.completed_mask = 0;
    out.last_lesson = 0;
    if (!json || len < 2) return false;

    std::string s(json, len);
    int v = 0;
    if (find_json_int(s.c_str(), "theme", v)) out.theme = static_cast<uint8_t>(clampi(v, 0, 1));
    if (find_json_int(s.c_str(), "layout", v)) out.layout = static_cast<uint8_t>(clampi(v, 0, 1));
    if (find_json_int(s.c_str(), "free_studio", v)) out.free_studio = (v != 0) ? 1 : 0;
    if (find_json_int(s.c_str(), "metronome_on", v)) out.metronome_on = (v != 0) ? 1 : 0;
    if (find_json_int(s.c_str(), "font_size", v)) out.font_size = static_cast<uint8_t>(clampi(v, 0, 2));
    if (find_json_int(s.c_str(), "intro_dismissed", v)) out.intro_dismissed = (v != 0) ? 1 : 0;
    if (find_json_int(s.c_str(), "completed_mask", v)) out.completed_mask = static_cast<uint16_t>(v & 0xFFFF);
    else if (find_json_int(s.c_str(), "mastered_mask", v)) out.completed_mask = static_cast<uint16_t>(v & 0xFFFF);
    if (find_json_int(s.c_str(), "last_lesson", v)) out.last_lesson = static_cast<uint8_t>(clampi(v, 0, kMaxLessons - 1));
    return true;
}

size_t serialize_profile_json(const UserProfile& p, char* out, size_t cap) {
    if (!out || cap == 0) return 0;
    int n = snprintf(out, cap,
                     "{\"theme\":%u,\"layout\":%u,\"free_studio\":%u,\"metronome_on\":%u,"
                     "\"font_size\":%u,\"intro_dismissed\":%u,\"completed_mask\":%u,\"last_lesson\":%u}\n",
                     p.theme, p.layout, p.free_studio, p.metronome_on,
                     p.font_size, p.intro_dismissed, p.completed_mask, p.last_lesson);
    return (n > 0 && static_cast<size_t>(n) < cap) ? static_cast<size_t>(n) : 0;
}

namespace {

struct ProjectHeader {
    char magic[4]; // "MPM1"
    uint32_t version;
    float bpm;
    float swing_pct;
    uint8_t quant_strength;
    uint8_t pad_pad[3];
};

} // namespace

bool save_project_file(const char* path, float bpm, float swing_pct, uint8_t quant_strength,
                       const SequenceData seqs[kNumSequences], const PadParams pads[kNumPads]) {
    FILE* f = fopen(path, "wb");
    if (!f) return false;
    ProjectHeader hdr = {{'M', 'P', 'M', '1'}, 1u, bpm, swing_pct, quant_strength, {0, 0, 0}};
    bool ok = (fwrite(&hdr, sizeof(hdr), 1, f) == 1) &&
              (fwrite(seqs, sizeof(SequenceData), kNumSequences, f) == kNumSequences) &&
              (fwrite(pads, sizeof(PadParams), kNumPads, f) == kNumPads);
    fclose(f);
    return ok;
}

bool load_project_file(const char* path, float& bpm, float& swing_pct, uint8_t& quant_strength,
                       SequenceData seqs[kNumSequences], PadParams pads[kNumPads]) {
    FILE* f = fopen(path, "rb");
    if (!f) return false;
    ProjectHeader hdr = {};
    bool ok = (fread(&hdr, sizeof(hdr), 1, f) == 1) &&
              (memcmp(hdr.magic, "MPM1", 4) == 0) &&
              (hdr.version == 1u) &&
              (fread(seqs, sizeof(SequenceData), kNumSequences, f) == kNumSequences) &&
              (fread(pads, sizeof(PadParams), kNumPads, f) == kNumPads);
    fclose(f);
    if (!ok) return false;
    bpm = clampf(hdr.bpm, 40.0f, 220.0f);
    swing_pct = clampf(hdr.swing_pct, 50.0f, 70.0f);
    quant_strength = static_cast<uint8_t>(clampi(hdr.quant_strength, 0, 2));
    return true;
}

bool write_wav_file_stereo(const char* path, const float* l, const float* r, uint32_t frames) {
    if (!path || !l || !r || frames == 0) return false;
    FILE* f = fopen(path, "wb");
    if (!f) return false;

    uint32_t data_bytes = frames * 4u;
    uint32_t riff_size = 36u + data_bytes;
    uint32_t byte_rate = static_cast<uint32_t>(kSampleRate) * 4u;
    uint8_t hdr[44] = {
        'R','I','F','F',
        static_cast<uint8_t>(riff_size & 0xFF), static_cast<uint8_t>((riff_size >> 8) & 0xFF),
        static_cast<uint8_t>((riff_size >> 16) & 0xFF), static_cast<uint8_t>((riff_size >> 24) & 0xFF),
        'W','A','V','E','f','m','t',' ',
        16,0,0,0, 1,0, 2,0,
        static_cast<uint8_t>(kSampleRate & 0xFF), static_cast<uint8_t>((kSampleRate >> 8) & 0xFF),
        static_cast<uint8_t>((kSampleRate >> 16) & 0xFF), static_cast<uint8_t>((kSampleRate >> 24) & 0xFF),
        static_cast<uint8_t>(byte_rate & 0xFF), static_cast<uint8_t>((byte_rate >> 8) & 0xFF),
        static_cast<uint8_t>((byte_rate >> 16) & 0xFF), static_cast<uint8_t>((byte_rate >> 24) & 0xFF),
        4,0, 16,0,
        'd','a','t','a',
        static_cast<uint8_t>(data_bytes & 0xFF), static_cast<uint8_t>((data_bytes >> 8) & 0xFF),
        static_cast<uint8_t>((data_bytes >> 16) & 0xFF), static_cast<uint8_t>((data_bytes >> 24) & 0xFF),
    };
    bool ok = (fwrite(hdr, 1, 44, f) == 44);
    int16_t chunk[1024];
    uint32_t pos = 0;
    while (ok && pos < frames) {
        uint32_t n = frames - pos;
        if (n > 512) n = 512;
        for (uint32_t i = 0; i < n; ++i) {
            chunk[i * 2 + 0] = static_cast<int16_t>(clampf(l[pos + i], -1.0f, 1.0f) * 32767.0f);
            chunk[i * 2 + 1] = static_cast<int16_t>(clampf(r[pos + i], -1.0f, 1.0f) * 32767.0f);
        }
        ok = (fwrite(chunk, sizeof(int16_t), n * 2u, f) == n * 2u);
        pos += n;
    }
    fclose(f);
    return ok;
}

} // namespace mm
