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

void add_page(ChapterDef& ch, const char* heading, const char* pill,
              const char* l0, const char* l1, const char* l2,
              const char* l3, const char* l4,
              const char* da_lbl, int8_t da_slot,
              const char* db_lbl, int8_t db_slot) {
    if (ch.page_count >= kMaxGuidePages) return;
    GuidePage& pg = ch.pages[ch.page_count++];
    memset(&pg, 0, sizeof(pg));
    str_copy(pg.heading, sizeof(pg.heading), heading);
    str_copy(pg.key_pill, sizeof(pg.key_pill), pill);
    const char* ls[5] = {l0, l1, l2, l3, l4};
    for (int i = 0; i < 5; ++i) {
        if (ls[i] && ls[i][0]) {
            str_copy(pg.lines[pg.line_count++], sizeof(pg.lines[0]), ls[i]);
        }
    }
    str_copy(pg.demo_a_label, sizeof(pg.demo_a_label), da_lbl ? da_lbl : "");
    str_copy(pg.demo_b_label, sizeof(pg.demo_b_label), db_lbl ? db_lbl : "");
    pg.demo_a_slot = da_slot;
    pg.demo_b_slot = db_slot;
}

void add_pro(ChapterDef& ch, float beat, uint8_t slot, uint8_t vel) {
    if (ch.pro_note_count >= kMaxProNotes) return;
    ch.pro_notes[ch.pro_note_count++] = {beat, slot, vel};
}

} // namespace

void load_builtin_course(CourseData& out) {
    memset(&out, 0, sizeof(out));
    str_copy(out.id, sizeof(out.id), "01-mpc-fundamentals");
    str_copy(out.title, sizeof(out.title), "MPC METHOD FUNDAMENTALS");
    str_copy(out.author, sizeof(out.author), "MPC Method");

    // 16 real curated kit pads (Acoustic/Vintage drums + Real 1977 Fender Rhodes Mark I chords!)
    set_pad(out.kit[0],  "KICK",      "samples/kick_warm.wav",      0.96f,  0.00f, -1, 0);
    set_pad(out.kit[1],  "SNARE",     "samples/snare_crack.wav",    0.92f,  0.00f, -1, 0);
    set_pad(out.kit[2],  "CL HAT",    "samples/hat_closed.wav",     0.78f,  0.14f,  1, 0);
    set_pad(out.kit[3],  "Dm9 RHOD",  "samples/rhodes_dm9.wav",     0.86f,  0.00f,  2, 1);

    set_pad(out.kit[4],  "808 SUB",   "samples/kick_808.wav",       0.92f,  0.00f,  3, 2);
    set_pad(out.kit[5],  "CLAP",      "samples/clap_room.wav",      0.86f,  0.06f, -1, 0);
    set_pad(out.kit[6],  "OP HAT",    "samples/hat_open.wav",       0.72f,  0.18f,  1, 0);
    set_pad(out.kit[7],  "RIMSHOT",   "samples/rim_wood.wav",       0.80f, -0.14f, -1, 3);

    set_pad(out.kit[8],  "LO TOM",    "samples/tom_low.wav",        0.86f, -0.22f, -1, 3);
    set_pad(out.kit[9],  "SHAKER",    "samples/shaker_soft.wav",    0.68f, -0.20f, -1, 3);
    set_pad(out.kit[10], "HI TOM",    "samples/tom_high.wav",       0.82f,  0.22f, -1, 3);
    set_pad(out.kit[11], "RIDE",      "samples/ride_jazz.wav",      0.72f,  0.25f, -1, 3);

    set_pad(out.kit[12], "Dm9",       "samples/rhodes_dm9.wav",     0.84f,  0.00f,  2, 1);
    set_pad(out.kit[13], "G13",       "samples/rhodes_g13.wav",     0.84f,  0.00f,  2, 1);
    set_pad(out.kit[14], "Cmaj9",     "samples/rhodes_cmaj9.wav",   0.84f,  0.00f,  2, 1);
    set_pad(out.kit[15], "A7alt",     "samples/rhodes_a7.wav",      0.84f,  0.00f,  2, 1);

    // Course beds & bass slots (16..23)
    set_pad(out.kit[16], "SOUL BED",  "samples/bed_soul_90.wav",    0.72f,  0.00f,  4, 1);
    set_pad(out.kit[17], "BASS D",    "samples/bass_finger_d.wav",  0.88f,  0.00f,  3, 2);
    set_pad(out.kit[18], "SOUL 92",   "samples/bed_soul_92.wav",    0.72f,  0.00f,  4, 1);

    // Isolated Book View & Ear Quiz A/B Demo slots (24..31)
    set_pad(out.kit[24], "DEMO DRY",  "demos/ch0_drums_only.wav",   0.88f,  0.00f, -1, 1);
    set_pad(out.kit[25], "DEMO FULL", "demos/ch0_full_groove.wav",  0.88f,  0.00f, -1, 1);
    set_pad(out.kit[26], "STRAIGHT",  "demos/ch1_straight_50.wav",  0.88f,  0.00f, -1, 1);
    set_pad(out.kit[27], "SWUNG 60",  "demos/ch1_swung_60.wav",     0.88f,  0.00f, -1, 1);

    // Fallback default credits if PROVENANCE.csv is not loaded from disk
    out.credit_count = 3;
    str_copy(out.credits[0].file, sizeof(out.credits[0].file), "rhodes_*.wav / bed_*.wav");
    str_copy(out.credits[0].license, sizeof(out.credits[0].license), "CC-BY-4.0");
    str_copy(out.credits[0].author, sizeof(out.credits[0].author), "jRhodes3d (Jeffrey Learman)");

    str_copy(out.credits[1].file, sizeof(out.credits[1].file), "kick/snare/hats/toms/bass");
    str_copy(out.credits[1].license, sizeof(out.credits[1].license), "GS-v2.0 Open");
    str_copy(out.credits[1].author, sizeof(out.credits[1].author), "GeneralUser GS (S. C. Collins)");

    str_copy(out.credits[2].file, sizeof(out.credits[2].file), "bass_sub_cc0 (optional)");
    str_copy(out.credits[2].license, sizeof(out.credits[2].license), "CC0 1.0");
    str_copy(out.credits[2].author, sizeof(out.credits[2].author), "DaveN (Freesound #1077)");

    out.chapter_count = 8;

    // -------------------------------------------------------------------------
    // CHAPTER 0: Your First Beat in 3 Minutes (Play-First + Harmony + SEQ REC!)
    // -------------------------------------------------------------------------
    {
        ChapterDef& c = out.chapters[0];
        str_copy(c.id, sizeof(c.id), "ch0-first-beat");
        c.number = 0;
        str_copy(c.title, sizeof(c.title), "YOUR FIRST BEAT IN 3 MIN");
        str_copy(c.subtitle, sizeof(c.subtitle), "Backbeat, 8th Hats & Live Overdub");
        str_copy(c.coach_prompt, sizeof(c.coach_prompt), "PRESS [SEQ REC]: KICK 1,3 + SNARE 2,4");
        c.bpm = 90.0f;
        c.bars = 2;
        c.unlocked_pads = 0x000Fu; // P1 Kick, P2 Snare, P3 Cl Hat, P4 Dm9 Rhodes
        c.unlocked_buttons = btn_bit(Button::Play) | btn_bit(Button::Stop) |
                             btn_bit(Button::SeqRecord) | btn_bit(Button::Erase) |
                             btn_bit(Button::TapTempo) | btn_bit(Button::Mute) |
                             btn_bit(Button::Sample);
        c.unlocked_knobs = 0x00; // Clean focus on pads & transport first
        c.focus_button = Button::SeqRecord;
        c.bed_slot = 16; // Warm 90 BPM stereo Fender Rhodes + bass bed
        c.check_kind = CheckKind::GroovePresence;
        c.implemented = true;
        c.quiz_slot_a = -1;
        c.quiz_slot_b = -1;

        add_page(c, "THE BACKBEAT ANCHORS EVERY GROOVE", "[SEQ REC]   [SHIFT+P4 COUNT-IN]",
                 "Tap P1-P4 right now over the Rhodes bed.",
                 "Left hand: P1 Kick (beats 1 & 3),",
                 "P2 Snare (beats 2 & 4). Right hand: P3",
                 "Hat on steady 8ths (1 & 2 & 3 & 4 &).",
                 "Press B2 below to hear Drums vs Groove.",
                 "A: DRUMS DRY", 24, "B: FULL GROOVE", 25);

        add_page(c, "REAL OVERDUBBING & SAFETY NETS", "[ERASE]   [SHIFT -/+ UNDO/REDO]",
                 "Press [SEQ REC] to arm live recording.",
                 "Layer Kick+Snare first, then add Hats",
                 "on the next pass. Made a slip? Hold",
                 "[ERASE]+Pad to wipe it, or [SHIFT -]",
                 "for instant Undo. [SHIFT+P16]: Posture.",
                 "A: DRUMS DRY", 24, "B: FULL GROOVE", 25);

        // Pro Reference (B2: HEAR PRO) — soulful 2-bar boom-bap over the 90 BPM bed
        for (int bar = 0; bar < 2; ++bar) {
            float b = bar * 4.0f;
            add_pro(c, b + 0.0f, 0, 118); // Kick 1
            add_pro(c, b + 1.0f, 1, 112); // Snare 2
            add_pro(c, b + 2.0f, 0, 110); // Kick 3
            add_pro(c, b + 2.5f, 0, 96);  // Kick "and of 3"
            add_pro(c, b + 3.0f, 1, 116); // Snare 4
            for (int e = 0; e < 8; ++e) {
                add_pro(c, b + e * 0.5f, 2, (e % 2 == 0) ? 94 : 62); // Dynamic 8th hats!
            }
        }
    }

    // -------------------------------------------------------------------------
    // CHAPTER 1: Subdivisions, 16th Bounce & MPC Swing (Akai SHIFT+P14 Exact!)
    // -------------------------------------------------------------------------
    {
        ChapterDef& c = out.chapters[1];
        str_copy(c.id, sizeof(c.id), "ch1-sixteenths-swing");
        c.number = 1;
        str_copy(c.title, sizeof(c.title), "16TH BOUNCE & MPC SWING");
        str_copy(c.subtitle, sizeof(c.subtitle), "Count 1-e-&-a, Time Correct & Swing");
        str_copy(c.coach_prompt, sizeof(c.coach_prompt), "PLAY 16THS, THEN [SHIFT+P14] K3 SWING");
        c.bpm = 92.0f;
        c.bars = 2;
        c.unlocked_pads = 0x000Fu;
        c.unlocked_buttons = btn_bit(Button::Play) | btn_bit(Button::Stop) |
                             btn_bit(Button::SeqRecord) | btn_bit(Button::Erase) |
                             btn_bit(Button::TapTempo) | btn_bit(Button::Mute) |
                             btn_bit(Button::Seq) | btn_bit(Button::Loop) |
                             btn_bit(Button::Sample);
        c.unlocked_knobs = 0x07; // K1 Quantize Div, K2 Shift, K3 Swing (exact Akai Time Correct!)
        c.focus_button = Button::Seq;
        c.bed_slot = 18; // Warm 92 BPM stereo Fender Rhodes + bass bed
        c.check_kind = CheckKind::SwingEarCommit;
        c.implemented = true;
        c.quiz_slot_a = 26; // Straight 50%
        c.quiz_slot_b = 27; // Swung 60%
        c.quiz_answer = 1;  // B is Swung!
        str_copy(c.quiz_prompt, sizeof(c.quiz_prompt), "WHICH GROOVE HAS 60% MPC SWING?");
        str_copy(c.quiz_opt_a, sizeof(c.quiz_opt_a), "CLIP A");
        str_copy(c.quiz_opt_b, sizeof(c.quiz_opt_b), "CLIP B");

        add_page(c, "WHY 16THS UNLOCK MPC SWING", "[SHIFT+P14 TIME CORRECT]   [K3 SWING]",
                 "Count each beat in four: 1 - e - & - a.",
                 "MPC Swing shifts ONLY the 'e' and 'a'",
                 "16th-note offbeats slightly late. On",
                 "straight 8ths, Swing does nothing!",
                 "Add 16th kicks/hats, then twist K3.",
                 "A: 50% STRAIGHT", 26, "B: 60% SWUNG", 27);

        add_page(c, "OFFICIAL TIME CORRECT & QUANTIZE", "[SHIFT+P10 REC QUANT]  [SHIFT+P1 FULL]",
                 "Press [SHIFT+P14] for Time Correct:",
                 "K1 = Quantize (OFF / 50% / 100%)",
                 "K2 = Micro Shift   K3 = Swing (50-68%).",
                 "50% Quantize tightens rough hits while",
                 "keeping your human feel intact!",
                 "A: 50% STRAIGHT", 26, "B: 60% SWUNG", 27);

        // Pro Reference — authentic 16th-note swung boom-bap (explicitly uses 'e' and 'a'!)
        for (int bar = 0; bar < 2; ++bar) {
            float b = bar * 4.0f;
            add_pro(c, b + 0.00f, 0, 118); // 1
            add_pro(c, b + 0.75f, 0, 88);  // 1-a (16th offbeat kick -> swings!)
            add_pro(c, b + 1.00f, 1, 114); // 2
            add_pro(c, b + 1.75f, 2, 72);  // 2-a (16th offbeat hat -> swings!)
            add_pro(c, b + 2.00f, 0, 108); // 3
            add_pro(c, b + 2.50f, 0, 96);  // 3-&
            add_pro(c, b + 3.00f, 1, 118); // 4
            add_pro(c, b + 3.75f, 0, 86);  // 4-a (16th turnaround kick!)
            for (int e = 0; e < 8; ++e) {
                add_pro(c, b + e * 0.5f, 2, (e % 2 == 0) ? 92 : 60);
            }
            add_pro(c, b + 1.25f, 2, 54); // 2-e ghost hat
            add_pro(c, b + 3.25f, 2, 58); // 4-e ghost hat
        }
    }

    // -------------------------------------------------------------------------
    // CHAPTERS 2..7: Complete 8-Chapter Roadmap (Visible on Shelf, M2-M4 build)
    // -------------------------------------------------------------------------
    struct StubSpec {
        const char* id;
        const char* title;
        const char* sub;
        const char* coach;
        const char* l0;
        const char* l1;
        const char* l2;
    };
    static const StubSpec kStubs[6] = {
        {"ch2-sampling-chops", "SAMPLING, TRIM & CHOPS", "BYO-Record Flip, Pitch Sync & Auto-Zero",
         "MILESTONE 2: CHOP & BYO-RECORD FLIP",
         "Load any WAV off your SD card, tap-sync",
         "BPM to your drums, slice on zero-cross,",
         "and flip chords over your Ch.1 groove."},
        {"ch3-ghosts-rolls", "GHOSTS, CHOKES & ROLLS", "Pads 5-8, Mute Groups, Note Repeat & Fader",
         "MILESTONE 2: GHOST NOTES & NOTE REPEAT",
         "Closed/Open hat chokes, quiet ghost",
         "snares, aftertouch Note Repeat rolls,",
         "and live level rides on the Fader."},
        {"ch4-bass-16-levels", "BASS & MELODY BY EAR", "16-Levels Scale Mode & Root Calibration",
         "MILESTONE 2: BY-EAR ROOT & 16-LEVELS",
         "Find your sample's root note by ear,",
         "lock all 16 pads to its scale, and",
         "write monophonic bass locked to kicks."},
        {"ch5-filters-mixing", "FILTERS, SPACE & MIX", "Gain Staging, Knob FX & Broken-Mix Fixes",
         "MILESTONE 3: SYNTORIAL MIX EAR LAB",
         "Carve muddy lows with HPF, tame harsh",
         "highs with LPF, dial reverb/delay, and",
         "solve 4 blind Broken-Mix ear fixes."},
        {"ch6-mic-resample", "LIVE SAMPLING & RESAMPLE", "Sample Rec (Mic/Line) & 1.4 Flatten Pad",
         "MILESTONE 3: SAMPLE REC & 1.4 FLATTEN",
         "Record real room sounds with auto",
         "speaker-mute protection, trim tight,",
         "and stack FX with 1.4 Resample Pad."},
        {"ch7-song-export", "ARRANGEMENT & SONG MODE", "Seq A-D, Mute, Pad FX, Song & Export",
         "MILESTONE 4: SONG MODE & STOCK EXPORT",
         "Duplicate 2->4 bars, build Intro/Verse/",
         "Drop/Outro, perform Mute/Pad FX drops,",
         "and export WAV stems + XPJ/XPM to SD."},
    };

    for (int i = 0; i < 6; ++i) {
        ChapterDef& c = out.chapters[2 + i];
        str_copy(c.id, sizeof(c.id), kStubs[i].id);
        c.number = static_cast<uint8_t>(2 + i);
        str_copy(c.title, sizeof(c.title), kStubs[i].title);
        str_copy(c.subtitle, sizeof(c.subtitle), kStubs[i].sub);
        str_copy(c.coach_prompt, sizeof(c.coach_prompt), kStubs[i].coach);
        c.bpm = 92.0f;
        c.bars = 2;
        c.unlocked_pads = 0xFFFFu;
        c.unlocked_buttons = 0xFFFFFFFFu;
        c.unlocked_knobs = 0x0Fu;
        c.focus_button = Button::Play;
        c.bed_slot = 18;
        c.check_kind = CheckKind::RoadmapStub;
        c.implemented = false;
        c.quiz_slot_a = -1;
        c.quiz_slot_b = -1;
        add_page(c, kStubs[i].title, "UPCOMING MILESTONE (JAM FREE NOW)",
                 kStubs[i].l0, kStubs[i].l1, kStubs[i].l2,
                 "All 16 pads are open in Free Studio",
                 "while Milestones 2-4 roll out!",
                 "", -1, "", -1);
    }
}

bool load_provenance_csv(const char* csv_path, CourseData& out) {
    FILE* f = fopen(csv_path, "rb");
    if (!f) return false;
    char line[256];
    bool first = true;
    uint8_t cnt = 0;
    while (fgets(line, sizeof(line), f) && cnt < kMaxCredits) {
        if (first) { first = false; continue; } // Skip header
        // Strip newline
        size_t len = strlen(line);
        while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r')) line[--len] = '\0';
        if (len == 0) continue;
        // Format: file,license,author,source_url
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
    out.theme = 0;
    out.layout = 0;
    out.free_studio = 0;
    out.metronome_on = 1;
    out.mastered_mask = 0;
    out.last_chapter = 0;
    if (!json || len < 2) return false;

    std::string s(json, len);
    int v = 0;
    if (find_json_int(s.c_str(), "theme", v)) out.theme = static_cast<uint8_t>(clampi(v, 0, 1));
    if (find_json_int(s.c_str(), "layout", v)) out.layout = static_cast<uint8_t>(clampi(v, 0, 1));
    if (find_json_int(s.c_str(), "free_studio", v)) out.free_studio = (v != 0) ? 1 : 0;
    if (find_json_int(s.c_str(), "metronome_on", v)) out.metronome_on = (v != 0) ? 1 : 0;
    if (find_json_int(s.c_str(), "mastered_mask", v)) out.mastered_mask = static_cast<uint16_t>(v & 0xFFFF);
    if (find_json_int(s.c_str(), "last_chapter", v)) out.last_chapter = static_cast<uint8_t>(clampi(v, 0, kMaxChapters - 1));
    return true;
}

size_t serialize_profile_json(const UserProfile& p, char* out, size_t cap) {
    if (!out || cap == 0) return 0;
    int n = snprintf(out, cap,
                     "{\"theme\":%u,\"layout\":%u,\"free_studio\":%u,\"metronome_on\":%u,"
                     "\"mastered_mask\":%u,\"last_chapter\":%u}\n",
                     p.theme, p.layout, p.free_studio, p.metronome_on,
                     p.mastered_mask, p.last_chapter);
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
