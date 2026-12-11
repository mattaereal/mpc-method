// SPDX-License-Identifier: MIT
#include "curriculum.h"
#include "json_mini.h"
#include "math_util.h"

#include <dirent.h>
#include <memory>
#include <stdio.h>
#include <stdlib.h>
#include <string>
#include <sys/stat.h>
#include <unistd.h>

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
                const char* p0, const char* p1 = nullptr, const char* p2 = nullptr, const char* p3 = nullptr) {
    if (l.preset_count >= kMaxPresets) return;
    StepPreset& pr = l.presets[l.preset_count++];
    str_copy(pr.name, sizeof(pr.name), name);
    pr.bpm = bpm;
    str_copy(pr.patterns[0], sizeof(pr.patterns[0]), p0 ? p0 : "................");
    str_copy(pr.patterns[1], sizeof(pr.patterns[1]), p1 ? p1 : "................");
    str_copy(pr.patterns[2], sizeof(pr.patterns[2]), p2 ? p2 : "................");
    str_copy(pr.patterns[3], sizeof(pr.patterns[3]), p3 ? p3 : "................");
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

WidgetKind parse_widget_kind(const char* s) {
    if (str_eq(s, "StepGrid")) return WidgetKind::StepGrid;
    if (str_eq(s, "SoundShaper")) return WidgetKind::SoundShaper;
    if (str_eq(s, "Playground")) return WidgetKind::Playground;
    if (str_eq(s, "CompareQuiz")) return WidgetKind::CompareQuiz;
    if (str_eq(s, "ArrangeSlots")) return WidgetKind::ArrangeSlots;
    return WidgetKind::PadLab;
}

PadLabSub parse_pad_lab_sub(const char* s) {
    if (str_eq(s, "LiveRecBridge")) return PadLabSub::LiveRecBridge;
    if (str_eq(s, "ScalePads")) return PadLabSub::ScalePads;
    if (str_eq(s, "ChordBuilder")) return PadLabSub::ChordBuilder;
    if (str_eq(s, "ChopFlip")) return PadLabSub::ChopFlip;
    if (str_eq(s, "DynamicsRolls")) return PadLabSub::DynamicsRolls;
    return PadLabSub::MeetSounds;
}

ShaperViz parse_shaper_viz(const char* s) {
    if (str_eq(s, "FilterCurve")) return ShaperViz::FilterCurve;
    if (str_eq(s, "EnvelopeGraph")) return ShaperViz::EnvelopeGraph;
    if (str_eq(s, "SpaceTail")) return ShaperViz::SpaceTail;
    if (str_eq(s, "WaveformTrim")) return ShaperViz::WaveformTrim;
    if (str_eq(s, "PitchSync")) return ShaperViz::PitchSync;
    if (str_eq(s, "MixFix")) return ShaperViz::MixFix;
    if (str_eq(s, "ResampleLab")) return ShaperViz::ResampleLab;
    return ShaperViz::TempoGauge;
}

KnobParam parse_knob_param(const char* s) {
    if (str_eq(s, "Bpm")) return KnobParam::Bpm;
    if (str_eq(s, "Swing")) return KnobParam::Swing;
    if (str_eq(s, "Quantize")) return KnobParam::Quantize;
    if (str_eq(s, "MasterLpf")) return KnobParam::MasterLpf;
    if (str_eq(s, "MasterReso")) return KnobParam::MasterReso;
    if (str_eq(s, "MasterHpf")) return KnobParam::MasterHpf;
    if (str_eq(s, "SynthAttack")) return KnobParam::SynthAttack;
    if (str_eq(s, "SynthDecay")) return KnobParam::SynthDecay;
    if (str_eq(s, "MasterDelay")) return KnobParam::MasterDelay;
    if (str_eq(s, "MasterReverb")) return KnobParam::MasterReverb;
    if (str_eq(s, "BedLevel")) return KnobParam::BedLevel;
    if (str_eq(s, "MicroShift")) return KnobParam::MicroShift;
    if (str_eq(s, "PadStart")) return KnobParam::PadStart;
    if (str_eq(s, "PadEnd")) return KnobParam::PadEnd;
    if (str_eq(s, "PadTune")) return KnobParam::PadTune;
    if (str_eq(s, "PadAttack")) return KnobParam::PadAttack;
    if (str_eq(s, "PadDecay")) return KnobParam::PadDecay;
    if (str_eq(s, "PadLevel")) return KnobParam::PadLevel;
    return KnobParam::None;
}

GoalKind parse_goal_kind(const char* s) {
    if (str_eq(s, "TapPads")) return GoalKind::TapPads;
    if (str_eq(s, "PlaceSteps")) return GoalKind::PlaceSteps;
    if (str_eq(s, "MoveParam")) return GoalKind::MoveParam;
    if (str_eq(s, "RecordHits")) return GoalKind::RecordHits;
    if (str_eq(s, "PassQuiz")) return GoalKind::PassQuiz;
    if (str_eq(s, "ArrangeDrop")) return GoalKind::ArrangeDrop;
    return GoalKind::None;
}

uint16_t parse_top_badges(const JsonVal* arr) {
    if (!arr || !arr->is_arr()) return kTopTitle;
    uint16_t mask = 0;
    for (const auto& v : arr->arr) {
        if (!v.is_str()) continue;
        if (v.str == "Title") mask |= kTopTitle;
        else if (v.str == "Transport") mask |= kTopTransport;
        else if (v.str == "Bpm") mask |= kTopBpm;
        else if (v.str == "Swing") mask |= kTopSwing;
        else if (v.str == "Quantize") mask |= kTopQuantize;
        else if (v.str == "BarBeat") mask |= kTopBarBeat;
    }
    return mask ? mask : kTopTitle;
}

uint32_t parse_buttons_mask(const JsonVal* arr, WidgetKind wk) {
    uint32_t m = kNavButtons;
    if (!arr || !arr->is_arr()) {
        if (wk == WidgetKind::Playground) {
            return kTransportButtons | btn_bit(Button::SeqRecord) | btn_bit(Button::Erase) |
                   btn_bit(Button::Minus) | btn_bit(Button::Plus) | btn_bit(Button::TapTempo) |
                   btn_bit(Button::Seq) | btn_bit(Button::Sample) | btn_bit(Button::Mute) |
                   btn_bit(Button::KnobFx) | btn_bit(Button::SixteenLevels) |
                   btn_bit(Button::Chop) | btn_bit(Button::NoteRepeat) |
                   btn_bit(Button::SampleSelect) | btn_bit(Button::PadBank);
        }
        return kTransportButtons;
    }
    for (const auto& v : arr->arr) {
        if (!v.is_str()) continue;
        const std::string& b = v.str;
        if (b == "Play") m |= btn_bit(Button::Play);
        else if (b == "Stop") m |= btn_bit(Button::Stop);
        else if (b == "Minus") m |= btn_bit(Button::Minus);
        else if (b == "Plus") m |= btn_bit(Button::Plus);
        else if (b == "TapTempo") m |= btn_bit(Button::TapTempo);
        else if (b == "SeqRecord") m |= btn_bit(Button::SeqRecord);
        else if (b == "Erase") m |= btn_bit(Button::Erase);
        else if (b == "Seq") m |= btn_bit(Button::Seq);
        else if (b == "Sample") m |= btn_bit(Button::Sample);
        else if (b == "Mute") m |= btn_bit(Button::Mute);
        else if (b == "KnobFx") m |= btn_bit(Button::KnobFx);
        else if (b == "SixteenLevels") m |= btn_bit(Button::SixteenLevels);
        else if (b == "Chop") m |= btn_bit(Button::Chop);
        else if (b == "NoteRepeat") m |= btn_bit(Button::NoteRepeat);
        else if (b == "SampleSelect") m |= btn_bit(Button::SampleSelect);
        else if (b == "PadBank") m |= btn_bit(Button::PadBank);
    }
    return m;
}

} // namespace

void load_builtin_course(CourseData& out) {
    memset(&out, 0, sizeof(out));
    str_copy(out.id, sizeof(out.id), "01-mpc-fundamentals");
    str_copy(out.title, sizeof(out.title), "Beats, Sound & Songcraft");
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
    str_copy(out.credits[1].author, sizeof(out.credits[1].author), "S. Christian Collins (GeneralUser GS)");

    // 7 Units covering the complete producer journey -> MPC Playground!
    out.unit_count = 7;
    str_copy(out.units[0].title, sizeof(out.units[0].title), "1. Make Beats");
    str_copy(out.units[0].subtitle, sizeof(out.units[0].subtitle), "Sounds, Grid, Tempo, Swing & Live");
    str_copy(out.units[1].title, sizeof(out.units[1].title), "2. Shape Sound");
    str_copy(out.units[1].subtitle, sizeof(out.units[1].subtitle), "Filters, Envelopes, Reverb & Echo");
    str_copy(out.units[2].title, sizeof(out.units[2].title), "3. Notes & Bass");
    str_copy(out.units[2].subtitle, sizeof(out.units[2].subtitle), "Scales, Chords, Bass Lock & Ear Check");
    str_copy(out.units[3].title, sizeof(out.units[3].title), "4. Sample & Chop");
    str_copy(out.units[3].subtitle, sizeof(out.units[3].subtitle), "Trim Zero-Cross, Loop Chops & Pitch Sync");
    str_copy(out.units[4].title, sizeof(out.units[4].title), "5. Song & Drops");
    str_copy(out.units[4].subtitle, sizeof(out.units[4].subtitle), "Sequences A/B & Live Performance Drops");
    str_copy(out.units[5].title, sizeof(out.units[5].title), "6. Pro Craft");
    str_copy(out.units[5].subtitle, sizeof(out.units[5].subtitle), "Note Repeat, Broken Mix & 1.4 Resample");
    str_copy(out.units[6].title, sizeof(out.units[6].title), "MPC Playground");
    str_copy(out.units[6].subtitle, sizeof(out.units[6].subtitle), "Full 4-Track MPC 1.4 Workstation");

    out.lesson_count = 23;

    // -------------------------------------------------------------------------
    // UNIT 1: MAKE BEATS (Lessons 0..6 -> 1.1..1.7)
    // -------------------------------------------------------------------------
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
        l.goal.target_mask = (1u << 4) | (1u << 12);
        l.goal.min_hits = 2;
        l.grid_subdivision = 4;
        l.grid_lane_count = 2;
        l.grid_initial_lane = 1;
        set_lane(l, 0, 0, 0, "Kick",  "x.......x.......");
        set_lane(l, 1, 1, 1, "Snare", "................");
        add_preset(l, "Backbeat 2&4",  96.0f,  "x.......x.......", "....x.......x...");
        add_preset(l, "Four on Floor", 120.0f, "x...x...x...x...", "....x.......x...");
        add_preset(l, "Dub Drop",      84.0f,  "x...............", "........x.......");
    }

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
        l.grid_subdivision = 8;
        l.grid_lane_count = 3;
        l.grid_initial_lane = 2;
        set_lane(l, 0, 0, 0, "Kick",       "x.......x.x.....");
        set_lane(l, 1, 1, 1, "Snare",      "....x.......x...");
        set_lane(l, 2, 2, 2, "Closed Hat", "x.o.x.o.x.o.x.o.");
        add_preset(l, "Boom-Bap",        92.0f,  "x.......x.x.....", "....x.......x...", "x.o.x.o.x.o.x.o.");
        add_preset(l, "House 4/4",       122.0f, "x...x...x...x...", "....x.......x...", "..x...x...x...x.");
        add_preset(l, "We Will Rock You", 82.0f, "x.x.....x.x.....", "....x.......x...", "................");
        add_preset(l, "Clear Hats",      0.0f,   "x.......x.......", "....x.......x...", "................");
    }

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
        l.goal.min_delta = 0.08f;
        l.shaper_init_p1 = (90.0f - 60.0f) / 115.0f;
        add_shaper_preset(l, "124 House",   (124.0f - 60.0f) / 115.0f, 0.0f);
        add_shaper_preset(l, "165 DnB",     (165.0f - 60.0f) / 115.0f, 0.0f);
        add_shaper_preset(l, "75 Lo-Fi",    (75.0f - 60.0f) / 115.0f, 0.0f);
        add_shaper_preset(l, "90 Hip-Hop",  (90.0f - 60.0f) / 115.0f, 0.0f);
    }

    {
        LessonSpec& l = out.lessons[5];
        str_copy(l.id, sizeof(l.id), "u1-06-swing-16ths");
        l.unit_idx = 0;
        str_copy(l.code, sizeof(l.code), "1.6");
        str_copy(l.title, sizeof(l.title), "16th Bounce & Swing");
        str_copy(l.prompt, sizeof(l.prompt), "Cols 2 & 4 are 'e' & 'a'. Knob 1 = Swing, Wheel = Lane!");
        str_copy(l.why, sizeof(l.why),
                 "Splitting every beat into four gives 16th notes: 1, e, &, a. Classic MPC Swing delays ONLY the 'e' and 'a' columns (Columns 2 and 4). Turn Knob 1 up to 58-64% and watch those columns pull back into classic head-nod bounce. Turn the Wheel anytime to switch between Kick, Snare, and Hat lanes.");
        l.widget = WidgetKind::StepGrid;
        l.default_bpm = 92.0f;
        l.carry_pattern = false;
        l.chrome.top_badges = kTopTitle | kTopTransport | kTopBpm | kTopSwing;
        l.chrome.enabled_buttons = kTransportButtons | btn_bit(Button::Minus) | btn_bit(Button::Plus);
        add_knob(l.chrome, KnobParam::Swing, "MPC Swing");
        set_softkeys(l.chrome, "B1: Topics", "B2: Pattern", "B3: Next >");
        l.goal.kind = GoalKind::MoveParam;
        l.goal.min_delta = 0.28f;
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

    {
        LessonSpec& l = out.lessons[6];
        str_copy(l.id, sizeof(l.id), "u1-07-play-live-snap");
        l.unit_idx = 0;
        str_copy(l.code, sizeof(l.code), "1.7");
        str_copy(l.title, sizeof(l.title), "Play It Live & Snap");
        str_copy(l.prompt, sizeof(l.prompt), "Press SEQ REC to play Pads 1-4. K1 = Snap, Wheel = Step.");
        str_copy(l.why, sizeof(l.why),
                 "Now switch from clicking steps to playing live like a drummer! Pads 1 to 4 are Kick, Snare, Hat, and Rhodes again. Press SEQ REC to record over the warm 2-bar loop. Turn Knob 1 for Snap (Quantize: OFF, 50%, 100%). Turn the Wheel or -/+ to move the amber cursor across all 32 steps, then press ERASE to delete that step.");
        l.widget = WidgetKind::PadLab;
        l.pad_lab_sub = PadLabSub::LiveRecBridge;
        l.default_bpm = 90.0f;
        l.carry_pattern = false;
        l.enable_chord_bed = true;
        l.chrome.top_badges = kTopTitle | kTopTransport | kTopBpm | kTopQuantize;
        l.chrome.enabled_buttons = kTransportButtons | btn_bit(Button::SeqRecord) |
                                   btn_bit(Button::Erase) | btn_bit(Button::Minus) | btn_bit(Button::Plus);
        add_knob(l.chrome, KnobParam::Quantize, "Snap (Quantize)");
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
    // UNIT 2: SHAPE SOUND (Lessons 7..9 -> 2.1..2.3)
    // -------------------------------------------------------------------------
    {
        LessonSpec& l = out.lessons[7];
        str_copy(l.id, sizeof(l.id), "u2-01-lowpass-filter");
        l.unit_idx = 1;
        str_copy(l.code, sizeof(l.code), "2.1");
        str_copy(l.title, sizeof(l.title), "Low-Pass Filter");
        str_copy(l.prompt, sizeof(l.prompt), "Low-Pass cuts highs. K1 Cutoff, K2 Reso, Wheel = Sound.");
        str_copy(l.why, sizeof(l.why),
                 "A Low-Pass Filter lets low frequencies pass and rolls off bright highs above the Cutoff point, creating that warm underwater club sound. Resonance boosts a sharp peak right at the Cutoff edge. Turn Knob 1 for Cutoff, Knob 2 for Resonance, and turn the Wheel or B2 to switch between Saw, Square, and Rhodes.");
        l.widget = WidgetKind::SoundShaper;
        l.shaper_viz = ShaperViz::FilterCurve;
        l.default_bpm = 94.0f;
        l.enable_synth_loop = true;
        l.chrome.top_badges = kTopTitle | kTopTransport | kTopBpm;
        l.chrome.enabled_buttons = kTransportButtons;
        add_knob(l.chrome, KnobParam::MasterLpf,  "Cutoff");
        add_knob(l.chrome, KnobParam::MasterReso, "Resonance");
        set_softkeys(l.chrome, "B1: Topics", "B2: Sound", "B3: Next >");
        l.goal.kind = GoalKind::MoveParam;
        l.goal.min_delta = 0.25f;
        l.shaper_init_p1 = 0.88f;
        l.shaper_init_p2 = 0.28f;
        add_shaper_preset(l, "Saw Synth",    0.88f, 0.28f);
        add_shaper_preset(l, "Square Synth", 0.72f, 0.42f);
        add_shaper_preset(l, "Rhodes+Drums", 0.65f, 0.22f);
    }

    {
        LessonSpec& l = out.lessons[8];
        str_copy(l.id, sizeof(l.id), "u2-02-attack-decay");
        l.unit_idx = 1;
        str_copy(l.code, sizeof(l.code), "2.2");
        str_copy(l.title, sizeof(l.title), "Attack & Decay");
        str_copy(l.prompt, sizeof(l.prompt), "K1 Attack, K2 Decay shape the wave. Wheel = Preset!");
        str_copy(l.why, sizeof(l.why),
                 "An Envelope shapes how loud a sound is over time. Short Attack plus short Decay turns a synth wave into a punchy funk pluck. Slow Attack plus long Decay turns the exact same sound into a floating cinematic pad. Turn Knob 1 for Attack, Knob 2 for Decay, and turn the Wheel or B2 to compare presets.");
        l.widget = WidgetKind::SoundShaper;
        l.shaper_viz = ShaperViz::EnvelopeGraph;
        l.default_bpm = 94.0f;
        l.enable_synth_loop = true;
        l.chrome.top_badges = kTopTitle | kTopTransport | kTopBpm;
        l.chrome.enabled_buttons = kTransportButtons;
        add_knob(l.chrome, KnobParam::SynthAttack, "Attack");
        add_knob(l.chrome, KnobParam::SynthDecay,  "Decay");
        set_softkeys(l.chrome, "B1: Topics", "B2: Preset", "B3: Next >");
        l.goal.kind = GoalKind::MoveParam;
        l.goal.min_delta = 0.22f;
        l.shaper_init_p1 = 0.05f;
        l.shaper_init_p2 = 0.35f;
        add_shaper_preset(l, "Tight Pluck", 0.02f, 0.14f);
        add_shaper_preset(l, "Warm Keys",   0.08f, 0.46f);
        add_shaper_preset(l, "Slow Swell",  0.72f, 0.85f);
    }

    {
        LessonSpec& l = out.lessons[9];
        str_copy(l.id, sizeof(l.id), "u2-03-reverb-echo");
        l.unit_idx = 1;
        str_copy(l.code, sizeof(l.code), "2.3");
        str_copy(l.title, sizeof(l.title), "Reverb & Echo");
        str_copy(l.prompt, sizeof(l.prompt), "K1 Echo repeats on beat, K2 Reverb adds room. Wheel = Space.");
        str_copy(l.why, sizeof(l.why),
                 "Dry sounds sit right in your face. Delay (Echo) bounces rhythmic repeats between Left and Right speakers synced to your BPM. Reverb puts your chords and snare inside a real room or hall. Turn Knob 1 for Echo, Knob 2 for Reverb, and turn the Wheel or B2 to switch Dry, Dub, and Hall presets.");
        l.widget = WidgetKind::SoundShaper;
        l.shaper_viz = ShaperViz::SpaceTail;
        l.default_bpm = 90.0f;
        l.enable_synth_loop = true;
        l.chrome.top_badges = kTopTitle | kTopTransport | kTopBpm;
        l.chrome.enabled_buttons = kTransportButtons;
        add_knob(l.chrome, KnobParam::MasterDelay,  "Echo (Delay)");
        add_knob(l.chrome, KnobParam::MasterReverb, "Reverb (Room)");
        set_softkeys(l.chrome, "B1: Topics", "B2: Space", "B3: Next >");
        l.goal.kind = GoalKind::MoveParam;
        l.goal.min_delta = 0.22f;
        l.shaper_init_p1 = 0.32f;
        l.shaper_init_p2 = 0.22f;
        add_shaper_preset(l, "Dry Close", 0.00f, 0.04f);
        add_shaper_preset(l, "Dub Echo",  0.68f, 0.24f);
        add_shaper_preset(l, "Big Hall",  0.35f, 0.78f);
    }

    // -------------------------------------------------------------------------
    // UNIT 3: NOTES, CHORDS & BASS (Lessons 10..13 -> 3.1..3.4)
    // -------------------------------------------------------------------------
    {
        LessonSpec& l = out.lessons[10];
        str_copy(l.id, sizeof(l.id), "u3-01-pitch-scales");
        l.unit_idx = 2;
        str_copy(l.code, sizeof(l.code), "3.1");
        str_copy(l.title, sizeof(l.title), "Pitch & Scales");
        str_copy(l.prompt, sizeof(l.prompt), "Pads 1-8 play D Minor scale (red = home D). Wheel = Sound.");
        str_copy(l.why, sizeof(l.why),
                 "A Scale is a curated set of notes that always sound good together. Here Pads 1 to 8 lock to D Minor Pentatonic (D, F, G, A, C, D, F, G), just like Akai 1.4's 16 Levels Scale Mode. Red pads mark 'home' (D). Tap any order to improvise a melody, or press PLAY to jam over drums.");
        l.widget = WidgetKind::PadLab;
        l.pad_lab_sub = PadLabSub::ScalePads;
        l.default_bpm = 90.0f;
        l.chrome.top_badges = kTopTitle | kTopTransport;
        l.chrome.enabled_buttons = kTransportButtons;
        set_softkeys(l.chrome, "B1: Topics", "B2: Sound", "B3: Next >");
        l.goal.kind = GoalKind::TapPads;
        l.goal.min_hits = 5;
        l.lab_pad_count = 8;
        static const char* kNotes[8] = {"D3", "F3", "G3", "A3", "C4", "D4", "F4", "G4"};
        for (int i = 0; i < 8; ++i) {
            l.lab_pads[i] = static_cast<uint8_t>(i);
            str_copy(l.lab_captions[i], sizeof(l.lab_captions[i]), kNotes[i]);
        }
    }

    {
        LessonSpec& l = out.lessons[11];
        str_copy(l.id, sizeof(l.id), "u3-02-build-chord");
        l.unit_idx = 2;
        str_copy(l.code, sizeof(l.code), "3.2");
        str_copy(l.title, sizeof(l.title), "Build a Chord");
        str_copy(l.prompt, sizeof(l.prompt), "Tap Pads 1 to 4 to stack notes: 1 Note -> Triad -> 7th -> Dm9!");
        str_copy(l.why, sizeof(l.why),
                 "One note gives a melody. Stack 3 notes (Root, 3rd, 5th) and you get a Triad. Add the 7th and 9th notes on top and suddenly you have lush Neo-Soul and House chords! Tap Pads 1 through 4 left to right and watch the piano keyboard fill in. Press B2 to hear a full 4-chord progression.");
        l.widget = WidgetKind::PadLab;
        l.pad_lab_sub = PadLabSub::ChordBuilder;
        l.default_bpm = 90.0f;
        l.chrome.top_badges = kTopTitle;
        l.chrome.enabled_buttons = kTransportButtons;
        set_softkeys(l.chrome, "B1: Topics", "B2: Hear Prog", "B3: Next >");
        l.goal.kind = GoalKind::TapPads;
        l.goal.target_mask = 0x000Fu;
        l.lab_pad_count = 4;
        l.lab_pads[0] = 0; str_copy(l.lab_captions[0], sizeof(l.lab_captions[0]), "D Note (1 note)");
        l.lab_pads[1] = 1; str_copy(l.lab_captions[1], sizeof(l.lab_captions[1]), "Dm Triad (3 notes)");
        l.lab_pads[2] = 2; str_copy(l.lab_captions[2], sizeof(l.lab_captions[2]), "Dm7 (4 notes)");
        l.lab_pads[3] = 3; str_copy(l.lab_captions[3], sizeof(l.lab_captions[3]), "Dm9 Rhodes (5 notes)");
    }

    {
        LessonSpec& l = out.lessons[12];
        str_copy(l.id, sizeof(l.id), "u3-03-bass-kick-lock");
        l.unit_idx = 2;
        str_copy(l.code, sizeof(l.code), "3.3");
        str_copy(l.title, sizeof(l.title), "Bass & Kick Lock");
        str_copy(l.prompt, sizeof(l.prompt), "Place Bass hits on the same steps as Kick for tight low-end!");
        str_copy(l.why, sizeof(l.why),
                 "Great tracks glue the Bassline to the Kick drum. When Bass lands on the exact same beat as your Kick, they fuse into one punchy low-end hit. Here the Bass follows the Rhodes chord roots automatically (D, G, C, A). Place Bass hits under Beats 1 and 3, then try B2 presets.");
        l.widget = WidgetKind::StepGrid;
        l.default_bpm = 92.0f;
        l.carry_pattern = false;
        l.enable_chord_bed = false;
        l.bass_follow_chords = true;
        l.chrome.top_badges = kTopTitle | kTopTransport | kTopBpm;
        l.chrome.enabled_buttons = kTransportButtons | btn_bit(Button::Minus) | btn_bit(Button::Plus);
        set_softkeys(l.chrome, "B1: Topics", "B2: Bassline", "B3: Next >");
        l.goal.kind = GoalKind::PlaceSteps;
        l.goal.target_lane = 2;
        l.goal.min_hits = 3;
        l.grid_subdivision = 8;
        l.grid_lane_count = 3;
        l.grid_initial_lane = 2; // Bass lane active!
        set_lane(l, 0, 0, 0, "Kick",  "x.......x.x.....");
        set_lane(l, 1, 1, 1, "Snare", "....x.......x...");
        set_lane(l, 2, 4, 3, "Bass",  "x...............");
        add_preset(l, "Kick-Locked",  92.0f, "x.......x.x.....", "....x.......x...", "x.......x.x.....");
        add_preset(l, "Offbeat Sub",  92.0f, "x.......x.x.....", "....x.......x...", "x.....x.x.....x.");
        add_preset(l, "House Bounce", 120.0f,"x...x...x...x...", "....x.......x...", "..x...x...x...x.");
    }

    {
        LessonSpec& l = out.lessons[13];
        str_copy(l.id, sizeof(l.id), "u3-04-ear-check");
        l.unit_idx = 2;
        str_copy(l.code, sizeof(l.code), "3.4");
        str_copy(l.title, sizeof(l.title), "Ear Training Check");
        str_copy(l.prompt, sizeof(l.prompt), "Compare A (Pad 1) vs B (Pad 2). Lock your answer with B3!");
        str_copy(l.why, sizeof(l.why),
                 "Real producers trust their ears over numbers on a screen. In these three blind A/B checks, switch freely between Clip A (Pad 1) and Clip B (Pad 2), listen carefully for Swing bounce, Low-Pass warmth, and Echo space, then lock in your pick with B3 or Pad 3.");
        l.widget = WidgetKind::CompareQuiz;
        l.default_bpm = 92.0f;
        l.quiz_round_count = 3;
        l.chrome.top_badges = kTopTitle | kTopTransport;
        l.chrome.enabled_buttons = kTransportButtons;
        set_softkeys(l.chrome, "B1: Topics", "B2: A / B", "B3: Lock In");
        l.goal.kind = GoalKind::PassQuiz;
        l.goal.min_hits = 3;
    }

    // -------------------------------------------------------------------------
    // UNIT 4: SAMPLING & CHOPS (Lessons 14..16 -> 4.1..4.3)
    // -------------------------------------------------------------------------
    {
        LessonSpec& l = out.lessons[14];
        str_copy(l.id, sizeof(l.id), "u4-01-trim-dead-air");
        l.unit_idx = 3;
        str_copy(l.code, sizeof(l.code), "4.1");
        str_copy(l.title, sizeof(l.title), "Trim Dead Air");
        str_copy(l.prompt, sizeof(l.prompt), "K1 Start, K2 End trim sample. B2 Auto-Zero removes clicks!");
        str_copy(l.why, sizeof(l.why),
                 "Raw recordings often start with silence or end in mid-wave. Trimming right up to the sound's attack makes pads feel instant under your fingers. Cutting in the middle of a wave causes a loud pop; pressing B2 (Auto-Zero) snaps your start point to the nearest zero-crossing for a clean attack.");
        l.widget = WidgetKind::SoundShaper;
        l.shaper_viz = ShaperViz::WaveformTrim;
        l.default_bpm = 90.0f;
        l.chrome.top_badges = kTopTitle;
        l.chrome.enabled_buttons = kTransportButtons;
        add_knob(l.chrome, KnobParam::PadStart, "Start");
        add_knob(l.chrome, KnobParam::PadEnd,   "End");
        set_softkeys(l.chrome, "B1: Topics", "B2: Auto-Zero", "B3: Next >");
        l.goal.kind = GoalKind::MoveParam;
        l.goal.min_delta = 0.08f;
        l.shaper_init_p1 = 0.0f;
        l.shaper_init_p2 = 1.0f;
        add_shaper_preset(l, "Rhodes Dm9", 0.0f, 1.0f);
        add_shaper_preset(l, "Soul Loop",  0.0f, 1.0f);
        add_shaper_preset(l, "Bass Note",  0.0f, 1.0f);
    }

    {
        LessonSpec& l = out.lessons[15];
        str_copy(l.id, sizeof(l.id), "u4-02-chop-loop");
        l.unit_idx = 3;
        str_copy(l.code, sizeof(l.code), "4.2");
        str_copy(l.title, sizeof(l.title), "Chop a Loop");
        str_copy(l.prompt, sizeof(l.prompt), "Pads play sliced Rhodes chops! PLAY for drums, Wheel = 4/8.");
        str_copy(l.why, sizeof(l.why),
                 "Sampling changed music forever by slicing a recorded loop across pads and replaying the slices in a brand-new order, called flipping. Each pad chokes the previous chop cleanly (Mute Group) so chords never muddy together. Press PLAY for drums and try flipping Pads 1, 1, 3, 2!");
        l.widget = WidgetKind::PadLab;
        l.pad_lab_sub = PadLabSub::ChopFlip;
        l.default_bpm = 90.0f;
        l.chrome.top_badges = kTopTitle | kTopTransport | kTopBpm;
        l.chrome.enabled_buttons = kTransportButtons;
        set_softkeys(l.chrome, "B1: Topics", "B2: Demo Flip", "B3: Next >");
        l.goal.kind = GoalKind::TapPads;
        l.goal.min_hits = 4;
        l.lab_pad_count = 8;
        for (int i = 0; i < 8; ++i) {
            l.lab_pads[i] = static_cast<uint8_t>(i);
            snprintf(l.lab_captions[i], sizeof(l.lab_captions[i]), "Chop %d", i + 1);
        }
    }

    {
        LessonSpec& l = out.lessons[16];
        str_copy(l.id, sizeof(l.id), "u4-03-pitch-sync");
        l.unit_idx = 3;
        str_copy(l.code, sizeof(l.code), "4.3");
        str_copy(l.title, sizeof(l.title), "Pitch & Tempo Sync");
        str_copy(l.prompt, sizeof(l.prompt), "Turn K1 Tune until the 90 BPM loop locks to 102 BPM drums!");
        str_copy(l.why, sizeof(l.why),
                 "Classic MPCs match a sample's tempo to your beat just like a vinyl turntable: pitching a loop up makes it play faster and shorter; pitching down makes it slower and deeper. Turn Knob 1 Tune until the orange sample bar aligns cleanly with the green 102 BPM target (around +2.2 semitones).");
        l.widget = WidgetKind::SoundShaper;
        l.shaper_viz = ShaperViz::PitchSync;
        l.default_bpm = 102.0f;
        l.chrome.top_badges = kTopTitle | kTopTransport | kTopBpm;
        l.chrome.enabled_buttons = kTransportButtons;
        add_knob(l.chrome, KnobParam::PadTune, "Loop Tune");
        set_softkeys(l.chrome, "B1: Topics", "B2: Snap Lock", "B3: Next >");
        l.goal.kind = GoalKind::MoveParam;
        l.goal.min_delta = 0.06f;
        l.shaper_init_p1 = 0.50f; // 0.0 st (90 BPM raw loop -> drifts at 102 BPM until tuned +2.2 st!)
        add_shaper_preset(l, "Original (0.0st)",   0.50f, 0.0f);
        add_shaper_preset(l, "Locked (+2.2st)",    (2.2f + 12.0f) / 24.0f, 0.0f);
        add_shaper_preset(l, "Chipmunk (+5.0st)",  (5.0f + 12.0f) / 24.0f, 0.0f);
        add_shaper_preset(l, "Deep Chop (-3.0st)", (-3.0f + 12.0f) / 24.0f, 0.0f);
    }

    // -------------------------------------------------------------------------
    // UNIT 5: SONG STRUCTURE & DROPS (Lessons 17..18 -> 5.1..5.2)
    // -------------------------------------------------------------------------
    {
        LessonSpec& l = out.lessons[17];
        str_copy(l.id, sizeof(l.id), "u5-01-sequences-ab");
        l.unit_idx = 4;
        str_copy(l.code, sizeof(l.code), "5.1");
        str_copy(l.title, sizeof(l.title), "Sequences A & B");
        str_copy(l.prompt, sizeof(l.prompt), "Pads 1-4 pick sections (Intro/A/Drop/B). Pads 5-8 mute tracks!");
        str_copy(l.why, sizeof(l.why),
                 "To turn a 2-bar loop into a real song, use subtractive arrangement: build your biggest section first, then remove layers for the Intro and Drop! Tap Pads 1 to 4 to jump between sections, Pads 5 to 8 to mute/unmute tracks inside a section, or press B2 to build a fresh Chorus lift.");
        l.widget = WidgetKind::ArrangeSlots;
        l.arrange_mode = 0;
        l.default_bpm = 92.0f;
        l.chrome.top_badges = kTopTitle | kTopTransport | kTopBpm;
        l.chrome.enabled_buttons = kTransportButtons;
        set_softkeys(l.chrome, "B1: Topics", "B2: Build Lift", "B3: Next >");
        l.goal.kind = GoalKind::ArrangeDrop;
        l.goal.min_hits = 2;
    }

    {
        LessonSpec& l = out.lessons[18];
        str_copy(l.id, sizeof(l.id), "u5-02-perf-drop");
        l.unit_idx = 4;
        str_copy(l.code, sizeof(l.code), "5.2");
        str_copy(l.title, sizeof(l.title), "Performance Drop");
        str_copy(l.prompt, sizeof(l.prompt), "1. Mute Drums (P1)  2. Sweep K1 Filter  3. Unmute P1 to Drop!");
        str_copy(l.why, sizeof(l.why),
                 "Live MPC beat sets create huge energy without touching a computer: mute the Drums with Pad 1 to strip the tension down to chords, sweep K1 Cutoff down and K2 Echo up to build suspense, then punch Pad 1 back in on Beat 1 for the drop!");
        l.widget = WidgetKind::ArrangeSlots;
        l.arrange_mode = 1;
        l.default_bpm = 94.0f;
        l.chrome.top_badges = kTopTitle | kTopTransport | kTopBpm;
        l.chrome.enabled_buttons = kTransportButtons | btn_bit(Button::Mute);
        add_knob(l.chrome, KnobParam::MasterLpf,   "Filter");
        add_knob(l.chrome, KnobParam::MasterDelay, "Echo");
        set_softkeys(l.chrome, "B1: Topics", "B2: Reset FX", "B3: Next >");
        l.goal.kind = GoalKind::ArrangeDrop;
        l.goal.min_hits = 3;
    }

    // -------------------------------------------------------------------------
    // UNIT 6: PRO CRAFT (Lessons 19..21 -> 6.1..6.3)
    // -------------------------------------------------------------------------
    {
        LessonSpec& l = out.lessons[19];
        str_copy(l.id, sizeof(l.id), "u6-01-dynamics-rolls");
        l.unit_idx = 5;
        str_copy(l.code, sizeof(l.code), "6.1");
        str_copy(l.title, sizeof(l.title), "Ghosts & Rolls");
        str_copy(l.prompt, sizeof(l.prompt), "Tap P2 soft+hard, choke P4->P3, hold NOTE REPEAT + P3!");
        str_copy(l.why, sizeof(l.why),
                 "Human drummers never hit every note at 100% volume. Quiet ghost snares between loud backbeats create pocket. Closed Hat (P3) chokes Open Hat (P4) just like a real foot pedal. Press NOTE REPEAT (or B2) and hold Pad 3 for synced 1/8, 1/16, or 1/32 trap rolls, using finger pressure to swell volume!");
        l.widget = WidgetKind::PadLab;
        l.pad_lab_sub = PadLabSub::DynamicsRolls;
        l.default_bpm = 96.0f;
        l.chrome.top_badges = kTopTitle | kTopTransport | kTopBpm;
        l.chrome.enabled_buttons = kTransportButtons | btn_bit(Button::NoteRepeat) |
                                   btn_bit(Button::Minus) | btn_bit(Button::Plus);
        set_softkeys(l.chrome, "B1: Topics", "B2: Repeat Rate", "B3: Next >");
        l.goal.kind = GoalKind::TapPads;
        l.goal.min_hits = 3;
        l.lab_pad_count = 4;
        l.lab_pads[0] = 0; str_copy(l.lab_captions[0], sizeof(l.lab_captions[0]), "Kick");
        l.lab_pads[1] = 1; str_copy(l.lab_captions[1], sizeof(l.lab_captions[1]), "Snare (Ghost)");
        l.lab_pads[2] = 2; str_copy(l.lab_captions[2], sizeof(l.lab_captions[2]), "Cl Hat (Choke)");
        l.lab_pads[3] = 6; str_copy(l.lab_captions[3], sizeof(l.lab_captions[3]), "Open Hat");
    }

    {
        LessonSpec& l = out.lessons[20];
        str_copy(l.id, sizeof(l.id), "u6-02-fix-broken-mix");
        l.unit_idx = 5;
        str_copy(l.code, sizeof(l.code), "6.2");
        str_copy(l.title, sizeof(l.title), "Fix This Broken Mix");
        str_copy(l.prompt, sizeof(l.prompt), "Fix 3 real mix flaws! Turn K1, B2 = Pro Ref, Wheel = Round.");
        str_copy(l.why, sizeof(l.why),
                 "Good mixing fixes clashes before adding effects. Round 1 has muddy low-end fighting the Kick: raise K1 High-Pass to carve room. Round 2 has a harsh buzzy synth: lower K1 Low-Pass until warm. Round 3 has a quiet buried Snare: balance K1 Level cleanly. Press B2 anytime to compare against the Pro Fix!");
        l.widget = WidgetKind::SoundShaper;
        l.shaper_viz = ShaperViz::MixFix;
        l.default_bpm = 92.0f;
        l.chrome.top_badges = kTopTitle | kTopTransport | kTopBpm;
        l.chrome.enabled_buttons = kTransportButtons;
        add_knob(l.chrome, KnobParam::MasterHpf, "Mix Fix");
        set_softkeys(l.chrome, "B1: Topics", "B2: Pro Fix A/B", "B3: Next >");
        l.goal.kind = GoalKind::MoveParam;
        l.goal.min_delta = 0.25f;
        l.shaper_init_p1 = 0.0f;
        add_shaper_preset(l, "1. Muddy Bass (HPF)", 0.36f, 0.0f);
        add_shaper_preset(l, "2. Harsh Top (LPF)",  0.48f, 0.0f);
        add_shaper_preset(l, "3. Buried Snare",     0.82f, 0.0f);
    }

    {
        LessonSpec& l = out.lessons[21];
        str_copy(l.id, sizeof(l.id), "u6-03-resample-export");
        l.unit_idx = 5;
        str_copy(l.code, sizeof(l.code), "6.3");
        str_copy(l.title, sizeof(l.title), "1.4 Resample & Export");
        str_copy(l.prompt, sizeof(l.prompt), "Dial K1 Filter + K2 Echo, press B2 to Flatten into Pad 4!");
        str_copy(l.why, sizeof(l.why),
                 "Stock Akai 1.4 gives one Knob FX per pad, so pros use Resample/Flatten Pad to print Filter or Echo straight into a fresh audio waveform, freeing the FX slot to stack a second effect! Dial K1 Cutoff and K2 Echo, press B2 Flatten Pad to print live, then explore full WAV, Stems & XPM export in Settings.");
        l.widget = WidgetKind::SoundShaper;
        l.shaper_viz = ShaperViz::ResampleLab;
        l.default_bpm = 90.0f;
        l.chrome.top_badges = kTopTitle;
        l.chrome.enabled_buttons = kTransportButtons;
        add_knob(l.chrome, KnobParam::MasterLpf,   "Cutoff");
        add_knob(l.chrome, KnobParam::MasterDelay, "Echo");
        set_softkeys(l.chrome, "B1: Topics", "B2: Flatten Pad", "B3: Studio >");
        l.goal.kind = GoalKind::MoveParam;
        l.goal.min_delta = 0.10f;
        l.shaper_init_p1 = 0.56f;
        l.shaper_init_p2 = 0.42f;
    }

    // -------------------------------------------------------------------------
    // UNIT 7: OPEN MPC PLAYGROUND (Lesson 22 -> FREE)
    // -------------------------------------------------------------------------
    out.lesson_count = 23;
    {
        LessonSpec& l = out.lessons[22];
        str_copy(l.id, sizeof(l.id), "mpc-playground");
        l.unit_idx = 6;
        str_copy(l.code, sizeof(l.code), "FREE");
        str_copy(l.title, sizeof(l.title), "MPC Playground");
        str_copy(l.prompt, sizeof(l.prompt), "Full MPC 1.4: SEQ, SONG, SAMPLE, SD WAV, NOTE REPEAT, FX.");
        str_copy(l.why, sizeof(l.why),
                 "Complete 4-track MPC 1.4 workstation: SEQ (A-D), SHIFT+P12 Song Chain, SHIFT+P14 Swing, SAMPLE trim + 1.4 Flatten Pad, SAMPLE SELECT read-only SD WAV browser, NOTE REPEAT + Aftertouch swells, MUTE deck, KNOB FX curve, 16 LEVELS scale, CHOP slicer, USB SD Access, and WAV + Stems + XPM export!");
        l.widget = WidgetKind::Playground;
        l.default_bpm = 90.0f;
        l.carry_pattern = false;
        l.enable_chord_bed = false;
        l.chrome.top_badges = kTopTitle | kTopTransport | kTopBpm | kTopQuantize | kTopSwing;
        l.chrome.enabled_buttons = kTransportButtons |
                                   btn_bit(Button::SeqRecord) | btn_bit(Button::Erase) |
                                   btn_bit(Button::Minus) | btn_bit(Button::Plus) |
                                   btn_bit(Button::TapTempo) | btn_bit(Button::Seq) |
                                   btn_bit(Button::Sample) | btn_bit(Button::Mute) |
                                   btn_bit(Button::KnobFx) | btn_bit(Button::SixteenLevels) |
                                   btn_bit(Button::Chop) | btn_bit(Button::NoteRepeat) |
                                   btn_bit(Button::SampleSelect) | btn_bit(Button::PadBank);
        add_knob(l.chrome, KnobParam::Quantize,  "Snap");
        add_knob(l.chrome, KnobParam::MasterLpf, "Filt");
        add_knob(l.chrome, KnobParam::Swing,     "Swg");
        set_softkeys(l.chrome, "B1: Topics", "B2: Preset", "B3: Groove");
        l.goal.kind = GoalKind::None;
    }
}

bool load_course_json_file(const char* json_path, CourseData& out) {
    if (!json_path || !json_path[0]) return false;
    FILE* f = fopen(json_path, "rb");
    if (!f) return false;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return false; }
    long sz = ftell(f);
    if (sz <= 2 || sz > 512L * 1024L) { fclose(f); return false; }
    rewind(f);
    std::string buf(static_cast<size_t>(sz), '\0');
    size_t rd = fread(&buf[0], 1, buf.size(), f);
    fclose(f);
    if (rd != buf.size()) return false;

    JsonVal root;
    if (!parse_json(buf.data(), buf.size(), root) || !root.is_obj()) return false;

    // Heap-allocate CourseData (~48 KB) to keep embedded ARM stacks lean
    std::unique_ptr<CourseData> parsed_ptr(new CourseData());
    CourseData& parsed = *parsed_ptr;
    load_builtin_course(parsed);

    const char* id = root.get_str("id", "");
    const char* title = root.get_str("title", "");
    const char* author = root.get_str("author", "");
    if (id[0]) str_copy(parsed.id, sizeof(parsed.id), id);
    if (title[0]) str_copy(parsed.title, sizeof(parsed.title), title);
    if (author[0]) str_copy(parsed.author, sizeof(parsed.author), author);

    if (const JsonVal* kit = root.get("kit"); kit && kit->is_arr() && !kit->arr.empty()) {
        memset(parsed.kit, 0, sizeof(parsed.kit)); // Clear inherited builtin kit slots so pack switch never leaks Course 1 samples!
        for (const auto& kv : kit->arr) {
            if (!kv.is_obj()) continue;
            int slot = kv.get_int("slot", -1);
            if (slot < 0 || slot >= kTotalSlots) continue;
            set_pad(parsed.kit[slot],
                    kv.get_str("name", "Pad"),
                    kv.get_str("sample", ""),
                    clampf(static_cast<float>(kv.get_num("level", 0.85)), 0.05f, 1.15f),
                    clampf(static_cast<float>(kv.get_num("pan", 0.0)), -1.0f, 1.0f),
                    static_cast<int8_t>(clampi(kv.get_int("mute_group", -1), -1, 8)),
                    static_cast<uint8_t>(clampi(kv.get_int("track", 0), 0, kNumTracks - 1)));
        }
    }

    if (const JsonVal* units = root.get("units"); units && units->is_arr() && !units->arr.empty()) {
        parsed.unit_count = 0;
        for (const auto& uv : units->arr) {
            if (!uv.is_obj() || parsed.unit_count >= kMaxUnits) break;
            UnitDef& u = parsed.units[parsed.unit_count++];
            str_copy(u.title, sizeof(u.title), uv.get_str("title", "Unit"));
            str_copy(u.subtitle, sizeof(u.subtitle), uv.get_str("subtitle", ""));
        }
    }

    if (const JsonVal* lessons = root.get("lessons"); lessons && lessons->is_arr() && !lessons->arr.empty()) {
        parsed.lesson_count = 0;
        for (const auto& lv : lessons->arr) {
            if (!lv.is_obj() || parsed.lesson_count >= kMaxLessons) break;
            LessonSpec& l = parsed.lessons[parsed.lesson_count++];
            memset(&l, 0, sizeof(l));
            str_copy(l.id, sizeof(l.id), lv.get_str("id", "lesson"));
            l.unit_idx = static_cast<uint8_t>(clampi(lv.get_int("unit", 0), 0,
                                                     parsed.unit_count > 0 ? parsed.unit_count - 1 : 0));
            str_copy(l.code, sizeof(l.code), lv.get_str("code", "1.1"));
            str_copy(l.title, sizeof(l.title), lv.get_str("title", "Lesson"));
            str_copy(l.prompt, sizeof(l.prompt), lv.get_str("prompt", ""));
            str_copy(l.why, sizeof(l.why), lv.get_str("why", ""));

            l.widget = parse_widget_kind(lv.get_str("widget", "PadLab"));
            l.pad_lab_sub = parse_pad_lab_sub(lv.get_str("pad_lab_sub", "MeetSounds"));
            l.shaper_viz = parse_shaper_viz(lv.get_str("shaper_viz", "TempoGauge"));
            l.default_bpm = clampf(static_cast<float>(lv.get_num("bpm", 90.0)), 60.0f, 190.0f);
            l.carry_pattern = lv.get_bool("carry_pattern", false);
            l.enable_chord_bed = lv.get_bool("enable_chord_bed", false);
            l.enable_synth_loop = lv.get_bool("enable_synth_loop", false);
            l.bass_follow_chords = lv.get_bool("bass_follow_chords", false);
            l.quiz_round_count = static_cast<uint8_t>(clampi(lv.get_int("quiz_rounds", 3), 1, 5));
            l.arrange_mode = static_cast<uint8_t>(clampi(lv.get_int("arrange_mode", 0), 0, 1));

            // Chrome
            if (const JsonVal* ch = lv.get("chrome"); ch && ch->is_obj()) {
                l.chrome.top_badges = parse_top_badges(ch->get("top_badges"));
                l.chrome.enabled_buttons = parse_buttons_mask(ch->get("buttons"), l.widget);
                if (const JsonVal* knobs = ch->get("knobs"); knobs && knobs->is_arr()) {
                    for (const auto& kb : knobs->arr) {
                        if (!kb.is_obj()) continue;
                        add_knob(l.chrome, parse_knob_param(kb.get_str("param", "None")), kb.get_str("label", ""));
                    }
                }
                if (const JsonVal* sk = ch->get("softkeys"); sk && sk->is_arr() && sk->arr.size() >= 3) {
                    set_softkeys(l.chrome,
                                 sk->arr[0].is_str() ? sk->arr[0].str.c_str() : "B1: Topics",
                                 sk->arr[1].is_str() ? sk->arr[1].str.c_str() : "B2: Example",
                                 sk->arr[2].is_str() ? sk->arr[2].str.c_str() : "B3: Next >");
                } else {
                    set_softkeys(l.chrome, "B1: Topics", "B2: Example", "B3: Next >");
                }
            } else {
                l.chrome.top_badges = kTopTitle | kTopTransport;
                l.chrome.enabled_buttons = parse_buttons_mask(nullptr, l.widget);
                set_softkeys(l.chrome, "B1: Topics", "B2: Example", "B3: Next >");
            }

            // Goal
            if (const JsonVal* g = lv.get("goal"); g && g->is_obj()) {
                l.goal.kind = parse_goal_kind(g->get_str("kind", "None"));
                l.goal.target_mask = static_cast<uint16_t>(g->get_int("target_mask", 0) & 0xFFFF);
                l.goal.target_lane = static_cast<uint8_t>(clampi(g->get_int("target_lane", 0), 0, kMaxStepLanes - 1));
                l.goal.min_hits = static_cast<uint8_t>(clampi(g->get_int("min_hits", 0), 0, 32));
                l.goal.min_delta = clampf(static_cast<float>(g->get_num("min_delta", 0.0)), 0.0f, 1.0f);
            }

            // PadLab pads
            if (const JsonVal* lp = lv.get("lab_pads"); lp && lp->is_arr()) {
                l.lab_pad_count = 0;
                for (const auto& pv : lp->arr) {
                    if (!pv.is_obj() || l.lab_pad_count >= 8) break;
                    int idx = l.lab_pad_count++;
                    l.lab_pads[idx] = static_cast<uint8_t>(clampi(pv.get_int("slot", idx), 0, kTotalSlots - 1));
                    str_copy(l.lab_captions[idx], sizeof(l.lab_captions[idx]), pv.get_str("caption", ""));
                }
            }

            // StepGrid
            l.grid_subdivision = static_cast<uint8_t>(clampi(lv.get_int("subdivision", 4), 4, 16));
            l.grid_initial_lane = static_cast<uint8_t>(clampi(lv.get_int("initial_lane", 0), 0, kMaxStepLanes - 1));
            l.grid_show_swing = lv.get_bool("show_swing", false);
            if (const JsonVal* lanes = lv.get("lanes"); lanes && lanes->is_arr()) {
                l.grid_lane_count = 0;
                for (const auto& lnv : lanes->arr) {
                    if (!lnv.is_obj() || l.grid_lane_count >= kMaxStepLanes) break;
                    int idx = l.grid_lane_count++;
                    set_lane(l, idx,
                             static_cast<uint8_t>(clampi(lnv.get_int("slot", idx), 0, kNumPads - 1)),
                             static_cast<uint8_t>(clampi(lnv.get_int("color", idx), 0, 3)),
                             lnv.get_str("name", "Drum"),
                             lnv.get_str("starter", "................"));
                }
            }
            if (const JsonVal* presets = lv.get("presets"); presets && presets->is_arr()) {
                for (const auto& prv : presets->arr) {
                    if (!prv.is_obj() || l.preset_count >= kMaxPresets) break;
                    const JsonVal* pats = prv.get("patterns");
                    const char* p0 = (pats && pats->is_arr() && pats->arr.size() > 0 && pats->arr[0].is_str()) ? pats->arr[0].str.c_str() : nullptr;
                    const char* p1 = (pats && pats->is_arr() && pats->arr.size() > 1 && pats->arr[1].is_str()) ? pats->arr[1].str.c_str() : nullptr;
                    const char* p2 = (pats && pats->is_arr() && pats->arr.size() > 2 && pats->arr[2].is_str()) ? pats->arr[2].str.c_str() : nullptr;
                    const char* p3 = (pats && pats->is_arr() && pats->arr.size() > 3 && pats->arr[3].is_str()) ? pats->arr[3].str.c_str() : nullptr;
                    add_preset(l, prv.get_str("name", "Preset"), static_cast<float>(prv.get_num("bpm", 0.0)), p0, p1, p2, p3);
                }
            }

            // SoundShaper
            l.shaper_init_p1 = clampf(static_cast<float>(lv.get_num("init_p1", 0.5)), 0.0f, 1.0f);
            l.shaper_init_p2 = clampf(static_cast<float>(lv.get_num("init_p2", 0.0)), 0.0f, 1.0f);
            if (const JsonVal* sp = lv.get("shaper_presets"); sp && sp->is_arr()) {
                for (const auto& spv : sp->arr) {
                    if (!spv.is_obj() || l.shaper_preset_count >= 4) break;
                    add_shaper_preset(l, spv.get_str("name", "Preset"),
                                      clampf(static_cast<float>(spv.get_num("p1", 0.5)), 0.0f, 1.0f),
                                      clampf(static_cast<float>(spv.get_num("p2", 0.0)), 0.0f, 1.0f));
                }
            }
        }
    }

    if (parsed.lesson_count == 0) return false;
    out = parsed;
    return true;
}

int scan_course_packs(const char* courses_dir, CoursePackInfo* out, int max_out) {
    if (!courses_dir || !courses_dir[0] || !out || max_out <= 0) return 0;
    DIR* d = opendir(courses_dir);
    if (!d) return 0;
    int cnt = 0;
    struct dirent* ent;
    while ((ent = readdir(d)) != nullptr && cnt < max_out) {
        if (ent->d_name[0] == '.') continue;
        char full[256];
        snprintf(full, sizeof(full), "%s/%s", courses_dir, ent->d_name);
        struct stat st = {};
        if (stat(full, &st) != 0 || !S_ISDIR(st.st_mode)) continue;

        char cj[300], smp[300];
        snprintf(cj, sizeof(cj), "%s/course.json", full);
        snprintf(smp, sizeof(smp), "%s/samples", full);
        struct stat st_c = {}, st_s = {};
        bool has_json = (stat(cj, &st_c) == 0 && S_ISREG(st_c.st_mode));
        bool has_smp = (stat(smp, &st_s) == 0 && S_ISDIR(st_s.st_mode));
        if (!has_json && !has_smp) continue;

        CoursePackInfo& info = out[cnt++];
        memset(&info, 0, sizeof(info));
        str_copy(info.id, sizeof(info.id), ent->d_name);
        str_copy(info.title, sizeof(info.title), ent->d_name);
        str_copy(info.dir, sizeof(info.dir), full);

        // Quick peek at title inside course.json if present
        if (has_json) {
            FILE* jf = fopen(cj, "rb");
            if (jf) {
                char head[512] = {};
                size_t rd = fread(head, 1, sizeof(head) - 1, jf);
                fclose(jf);
                const char* tp = (rd > 0) ? strstr(head, "\"title\"") : nullptr;
                if (tp) {
                    tp = strchr(tp + 7, '"');
                    if (tp) {
                        ++tp;
                        const char* te = strchr(tp, '"');
                        if (te && te > tp) {
                            size_t tl = static_cast<size_t>(te - tp);
                            if (tl >= sizeof(info.title)) tl = sizeof(info.title) - 1;
                            memcpy(info.title, tp, tl);
                            info.title[tl] = '\0';
                        }
                    }
                }
            }
        }
    }
    closedir(d);

    // Deterministic alphabetical sort by id
    for (int i = 0; i < cnt; ++i) {
        for (int j = i + 1; j < cnt; ++j) {
            if (strcmp(out[j].id, out[i].id) < 0) {
                CoursePackInfo tmp = out[i];
                out[i] = out[j];
                out[j] = tmp;
            }
        }
    }
    return cnt;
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

bool parse_profile_json(const char* json, size_t len, UserProfile& out) {
    memset(&out, 0, sizeof(out));
    out.theme = static_cast<uint8_t>(UiTheme::StudioSlate);
    out.layout = 0;
    out.free_studio = 0;
    out.metronome_on = 1;
    out.font_size = static_cast<uint8_t>(FontSize::Large);
    out.intro_dismissed = 0;
    out.completed_mask = 0;
    out.last_lesson = 0;
    str_copy(out.active_course, sizeof(out.active_course), "01-mpc-fundamentals");
    if (!json || len < 2) return false;

    JsonVal root;
    if (!parse_json(json, len, root) || !root.is_obj()) return false;
    out.theme = static_cast<uint8_t>(clampi(root.get_int("theme", 1), 0, 1));
    out.layout = static_cast<uint8_t>(clampi(root.get_int("layout", 0), 0, 1));
    out.free_studio = root.get_int("free_studio", 0) ? 1 : 0;
    out.metronome_on = root.get_int("metronome_on", 1) ? 1 : 0;
    out.font_size = static_cast<uint8_t>(clampi(root.get_int("font_size", 1), 0, 2));
    out.intro_dismissed = root.get_int("intro_dismissed", 0) ? 1 : 0;
    if (const JsonVal* cm = root.get("completed_mask"); cm && cm->is_num() && isfinite(cm->num) && cm->num >= 0.0 && cm->num <= 4294967295.0) {
        out.completed_mask = static_cast<uint32_t>(cm->num);
    } else if (const JsonVal* mm = root.get("mastered_mask"); mm && mm->is_num() && isfinite(mm->num) && mm->num >= 0.0 && mm->num <= 4294967295.0) {
        out.completed_mask = static_cast<uint32_t>(mm->num);
    }
    out.last_lesson = static_cast<uint8_t>(clampi(root.get_int("last_lesson", 0), 0, kMaxLessons - 1));
    const char* ac = root.get_str("active_course", "");
    if (ac[0]) str_copy(out.active_course, sizeof(out.active_course), ac);
    return true;
}

size_t serialize_profile_json(const UserProfile& p, char* out, size_t cap) {
    if (!out || cap == 0) return 0;
    char safe_ac[32];
    size_t j = 0;
    const char* src = p.active_course[0] ? p.active_course : "01-mpc-fundamentals";
    for (size_t i = 0; src[i] && j + 1 < sizeof(safe_ac); ++i) {
        char c = src[i];
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') || c == '-' || c == '_') {
            safe_ac[j++] = c;
        }
    }
    safe_ac[j] = '\0';
    if (!safe_ac[0]) str_copy(safe_ac, sizeof(safe_ac), "01-mpc-fundamentals");
    int n = snprintf(out, cap,
                     "{\"theme\":%u,\"layout\":%u,\"free_studio\":%u,\"metronome_on\":%u,"
                     "\"font_size\":%u,\"intro_dismissed\":%u,\"completed_mask\":%u,"
                     "\"last_lesson\":%u,\"active_course\":\"%s\"}\n",
                     p.theme, p.layout, p.free_studio, p.metronome_on,
                     p.font_size, p.intro_dismissed, p.completed_mask,
                     p.last_lesson, safe_ac);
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
    if (!path || !path[0]) return false;
    char tmp[1024];
    int tn = snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    if (tn <= 0 || static_cast<size_t>(tn) >= sizeof(tmp)) return false;

    FILE* f = fopen(tmp, "wb");
    if (!f) return false;
    ProjectHeader hdr = {{'M', 'P', 'M', '1'}, 2u, bpm, swing_pct, quant_strength, {0, 0, 0}};
    bool ok = (fwrite(&hdr, sizeof(hdr), 1, f) == 1) &&
              (fwrite(seqs, sizeof(SequenceData), kNumSequences, f) == kNumSequences) &&
              (fwrite(pads, sizeof(PadParams), kNumPads, f) == kNumPads) &&
              (fflush(f) == 0) &&
              (fsync(fileno(f)) == 0);
    bool cl = (fclose(f) == 0);
    if (!ok || !cl) {
        unlink(tmp);
        return false;
    }
    if (rename(tmp, path) != 0) {
        unlink(tmp);
        return false;
    }
    return true;
}

bool load_project_file(const char* path, float& bpm, float& swing_pct, uint8_t& quant_strength,
                       SequenceData seqs[kNumSequences], PadParams pads[kNumPads]) {
    if (!path || !path[0]) return false;
    FILE* f = fopen(path, "rb");
    if (!f) return false;
    ProjectHeader hdr = {};
    SequenceData tmp_seqs[kNumSequences];
    PadParams tmp_pads[kNumPads];
    bool ok = (fread(&hdr, sizeof(hdr), 1, f) == 1) &&
              (memcmp(hdr.magic, "MPM1", 4) == 0) &&
              (hdr.version == 2u) &&
              (fread(tmp_seqs, sizeof(SequenceData), kNumSequences, f) == kNumSequences) &&
              (fread(tmp_pads, sizeof(PadParams), kNumPads, f) == kNumPads);
    fclose(f);
    if (!ok) return false;

    bpm = clampf(hdr.bpm, 60.0f, 190.0f);
    swing_pct = clampf(hdr.swing_pct, 50.0f, 68.0f);
    quant_strength = static_cast<uint8_t>(clampi(hdr.quant_strength, 0, 2));

    // Sanitize all loaded sequence & pad values so corrupt SD files can never propagate NaN or OOB!
    for (int i = 0; i < kNumSequences; ++i) {
        if (tmp_seqs[i].step_count != 16 && tmp_seqs[i].step_count != 32 && tmp_seqs[i].step_count != 64) {
            tmp_seqs[i].step_count = kSeqSteps2Bar;
        }
        for (int tr = 0; tr < kNumTracks; ++tr) {
            for (int st = 0; st < kSeqMaxSteps; ++st) {
                StepCell& c = tmp_seqs[i].tracks[tr][st];
                if (c.vel > 127) c.vel = 127;
                c.micro_ms = static_cast<int8_t>(clampi(c.micro_ms, -45, 45));
            }
        }
        seqs[i] = tmp_seqs[i];
    }
    for (int p = 0; p < kNumPads; ++p) {
        PadParams& pp = tmp_pads[p];
        pp.name[sizeof(pp.name) - 1] = '\0';
        pp.sample_path[sizeof(pp.sample_path) - 1] = '\0';
        pp.tune_semi = clampf(pp.tune_semi, -24.0f, 24.0f);
        pp.attack_ms = clampf(pp.attack_ms, 0.0f, 120.0f);
        pp.decay_ms = clampf(pp.decay_ms, 0.0f, 4000.0f);
        pp.lpf_norm = clampf(pp.lpf_norm, 0.0f, 1.0f);
        pp.hpf_norm = clampf(pp.hpf_norm, 0.0f, 1.0f);
        pp.level = clampf(pp.level, 0.05f, 1.2f);
        pp.pan = clampf(pp.pan, -1.0f, 1.0f);
        pp.mute_group = static_cast<int8_t>(clampi(pp.mute_group, -1, 8));
        pp.track_idx = static_cast<uint8_t>(pp.track_idx % kNumTracks);
        pads[p] = pp;
    }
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
            float vl = isfinite(l[pos + i]) ? clampf(l[pos + i], -1.0f, 1.0f) : 0.0f;
            float vr = isfinite(r[pos + i]) ? clampf(r[pos + i], -1.0f, 1.0f) : 0.0f;
            chunk[i * 2 + 0] = static_cast<int16_t>(vl * 32767.0f);
            chunk[i * 2 + 1] = static_cast<int16_t>(vr * 32767.0f);
        }
        ok = (fwrite(chunk, sizeof(int16_t), n * 2u, f) == n * 2u);
        pos += n;
    }
    if (ok) ok = (fflush(f) == 0) && (fsync(fileno(f)) == 0);
    bool cl = (fclose(f) == 0);
    return ok && cl;
}

namespace {

void xml_escape(const char* src, char* dst, size_t cap) {
    if (!dst || cap == 0) return;
    if (!src) { dst[0] = '\0'; return; }
    size_t w = 0;
    for (size_t i = 0; src[i] && w + 1 < cap; ++i) {
        const char* rep = nullptr;
        switch (src[i]) {
            case '&':  rep = "&amp;";  break;
            case '<':  rep = "&lt;";   break;
            case '>':  rep = "&gt;";   break;
            case '"':  rep = "&quot;"; break;
            case '\'': rep = "&apos;"; break;
            default:   break;
        }
        if (rep) {
            size_t rl = strlen(rep);
            if (w + rl >= cap) break;
            memcpy(dst + w, rep, rl);
            w += rl;
        } else {
            dst[w++] = src[i];
        }
    }
    dst[w] = '\0';
}

} // namespace

bool write_xpm_program_file(const char* path, const char* prog_name, const PadParams pads[kNumPads]) {
    if (!path || !path[0]) return false;
    FILE* f = fopen(path, "wb");
    if (!f) return false;
    char esc_prog[128];
    xml_escape((prog_name && prog_name[0]) ? prog_name : "MPC-Method-Kit", esc_prog, sizeof(esc_prog));
    fprintf(f,
            "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
            "<MPCVObject>\n"
            "  <Version><File_Version>2.1</File_Version><Application>MPC Method OS</Application></Version>\n"
            "  <Program type=\"Drum\">\n"
            "    <ProgramName>%s</ProgramName>\n"
            "    <Instruments>\n", esc_prog);
    for (int i = 0; i < kNumPads; ++i) {
        const char* base = strrchr(pads[i].sample_path, '/');
        base = base ? (base + 1) : pads[i].sample_path;
        char stem[64];
        str_copy(stem, sizeof(stem), base);
        size_t len = strlen(stem);
        if (len > 4 && strcasecmp(stem + len - 4, ".wav") == 0) stem[len - 4] = '\0';
        char esc_stem[192], esc_base[256];
        xml_escape(stem, esc_stem, sizeof(esc_stem));
        xml_escape(base, esc_base, sizeof(esc_base));
        fprintf(f,
                "      <Instrument number=\"%d\">\n"
                "        <Volume>%.3f</Volume>\n"
                "        <Pan>%.3f</Pan>\n"
                "        <MuteGroup>%d</MuteGroup>\n"
                "        <Layers><Layer number=\"1\">\n"
                "          <Active>True</Active>\n"
                "          <SampleName>%s</SampleName>\n"
                "          <SampleFile>%s</SampleFile>\n"
                "          <SliceStart>%u</SliceStart>\n"
                "          <SliceEnd>%u</SliceEnd>\n"
                "        </Layer></Layers>\n"
                "      </Instrument>\n",
                i + 1, pads[i].level, (pads[i].pan + 1.0f) * 0.5f,
                pads[i].mute_group > 0 ? pads[i].mute_group : 0,
                esc_stem, esc_base, pads[i].start_frame, pads[i].end_frame);
    }
    fprintf(f, "    </Instruments>\n  </Program>\n</MPCVObject>\n");
    bool ok = (fflush(f) == 0) && (fsync(fileno(f)) == 0);
    bool cl = (fclose(f) == 0);
    return ok && cl;
}

} // namespace mm
