// SPDX-License-Identifier: MIT
#pragma once

#include "types.h"
#include "sample_store.h"

namespace mm {

// Populates built-in Ableton-style 19-lesson course (Units 1..5 + MPC Playground)
void load_builtin_course(CourseData& out);

// Loads a community course.json pack (overlays / replaces built-in course cleanly)
bool load_course_json_file(const char* json_path, CourseData& out);

// Scans a courses/ directory for valid course packs containing course.json or samples/
int scan_course_packs(const char* courses_dir, CoursePackInfo* out, int max_out);

// Loads PROVENANCE.csv into course.credits[] for in-OS CC-BY-4.0 / open-license attribution
bool load_provenance_csv(const char* csv_path, CourseData& out);

// Loads all referenced course WAV samples from base_dir into SampleStore
int load_course_samples(const CourseData& course, const char* base_dir, SampleStore& store);

// Profile persistence (profile.json)
bool parse_profile_json(const char* json, size_t len, UserProfile& out);
size_t serialize_profile_json(const UserProfile& p, char* out, size_t cap);

// Real project persistence (.mpm atomic binary project save/load with full validation)
bool save_project_file(const char* path, float bpm, float swing_pct, uint8_t quant_strength,
                       const SequenceData seqs[kNumSequences], const PadParams pads[kNumPads]);
bool load_project_file(const char* path, float& bpm, float& swing_pct, uint8_t& quant_strength,
                       SequenceData seqs[kNumSequences], PadParams pads[kNumPads]);

// Universal 16-bit 44.1 kHz WAV export writer & Akai/Melodee .xpm Drum Program writer
bool write_wav_file_stereo(const char* path, const float* l, const float* r, uint32_t frames);
bool write_xpm_program_file(const char* path, const char* prog_name, const PadParams pads[kNumPads]);

} // namespace mm
