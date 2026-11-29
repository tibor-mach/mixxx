#pragma once

#include "audio/frame.h"
#include "track/trackid.h"

/// A transition from one track to the next one. The fade begins and ends at
/// the given positions in the from track, while the to track starts playing
/// at its start position when the fade begins.
struct AutoDJTransition {
    TrackId fromTrackId;
    TrackId toTrackId;
    mixxx::audio::FramePos fadeBeginPosition;
    mixxx::audio::FramePos fadeEndPosition;
    mixxx::audio::FramePos startPosition;

    bool operator==(const AutoDJTransition&) const = default;
};
