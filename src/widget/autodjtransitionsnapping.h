#pragma once

#include "track/beats.h"

namespace mixxx {

namespace autodjtransitionsnapping {

/// Returns the second of the beat closest to the given second, or the given
/// second if there are no beats. Seconds are those of the track at tempo 1.
double snapToBeat(const BeatsPointer& pBeats, double second);

/// Returns the start of the to track close to the given one at which a beat
/// of the to track coincides with a beat of the from track near the fade
/// begin, or the given start if a track has no beats.
double snapStartToBeats(const BeatsPointer& pFromTrackBeats,
        const BeatsPointer& pToTrackBeats,
        double fadeBegin,
        double start);

} // namespace autodjtransitionsnapping

} // namespace mixxx
