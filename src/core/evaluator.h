// SPDX-License-Identifier: MIT
// Musician-grade diagnostic coaching (Groove Map, Velocity Dynamics, Sustained Presence, Ear Commit).
// Zero arcade points, zero S/A/B ranks, zero brittle millisecond lockouts!
#pragma once

#include "types.h"

namespace mm {

void evaluate_sequence(const ChapterDef& ch, const SequenceData& seq,
                       float swing_pct, bool ear_quiz_passed, StudioReport& out);

} // namespace mm
