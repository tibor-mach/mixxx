#pragma once

#include <QDebug>

#include "audio/frame.h"
#include "track/trackid.h"

/// A transition from one track to the next one. The fade begins and ends at
/// the given positions in the from track, while the to track starts playing
/// at its start position when the fade begins.
struct AutoDJTransition {
    /// Auto DJ ends the fade only while the to track is still playing.
    static constexpr double kMinimumPlaySecondsAfterFade = 0.2;

    TrackId fromTrackId;
    TrackId toTrackId;
    mixxx::audio::FramePos fadeBeginPosition;
    mixxx::audio::FramePos fadeEndPosition;
    mixxx::audio::FramePos startPosition;

    /// Returns true if the fade lies within the from track and the to track
    /// starts before its end, for tracks with the given end positions.
    bool isValid(mixxx::audio::FramePos fromTrackEndPosition,
            mixxx::audio::FramePos toTrackEndPosition) const;

    /// Returns true if the to track, started at the given second, keeps
    /// playing until a fade of the given length has finished.
    static bool toTrackCoversFade(double toTrackStartSecond,
            double fadeSeconds,
            double toTrackDurationSeconds);

    bool operator==(const AutoDJTransition&) const = default;
};

QDebug operator<<(QDebug debug, const AutoDJTransition& transition);
