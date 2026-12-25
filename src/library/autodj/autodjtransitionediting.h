#pragma once

#include "library/autodj/autodjtransition.h"
#include "track/track_decl.h"

namespace mixxx {

namespace autodjtransitionediting {

enum class Position {
    /// Moves the fade without changing its length.
    FadeBegin,
    /// These two keep the fade begin.
    FadeEnd,
    FadeLength,
    /// Where the to track starts.
    Start,
    /// Keeps the fade end, and the to track in its place next to the from
    /// track, so that the start moves along.
    FadeBeginKeepingEnd,
};

/// Returns the transition with the position moved to the given second, which
/// is clamped to the range that the other positions allow. Those are clamped to
/// the tracks before, so that Auto DJ can apply the result.
AutoDJTransition withPosition(const AutoDJTransition& transition,
        const TrackPointer& pFromTrack,
        const TrackPointer& pToTrack,
        Position position,
        double second);

} // namespace autodjtransitionediting

} // namespace mixxx
