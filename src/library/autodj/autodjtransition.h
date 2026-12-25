#pragma once

#include <QDebug>
#include <utility>

#include "audio/frame.h"
#include "track/track_decl.h"
#include "track/trackid.h"

class TrackOrDeckAttributes;

/// A transition from one track to the next one. The fade begins and ends at
/// the given positions in the from track, while the to track starts playing
/// at its start position when the fade begins.
struct AutoDJTransition {
    /// The from track and the to track.
    using TrackIds = std::pair<TrackId, TrackId>;

    /// The positions in seconds of the tracks at tempo 1.
    struct Seconds {
        double fadeBegin;
        double fadeEnd;
        double start;

        bool operator==(const Seconds&) const = default;
    };

    /// Auto DJ ends the fade only while the to track is still playing.
    static constexpr double kMinimumPlaySecondsAfterFade = 0.2;

    TrackId fromTrackId;
    TrackId toTrackId;
    mixxx::audio::FramePos fadeBeginPosition;
    mixxx::audio::FramePos fadeEndPosition;
    mixxx::audio::FramePos startPosition;

    static AutoDJTransition fromSeconds(const TrackPointer& pFromTrack,
            const TrackPointer& pToTrack,
            const Seconds& seconds);
    /// Requires tracks with a valid sample rate.
    Seconds toSeconds(const TrackPointer& pFromTrack, const TrackPointer& pToTrack) const;

    TrackIds trackIds() const {
        return {fromTrackId, toTrackId};
    }

    /// Returns true if the fade lies within the from track and the to track
    /// starts before its end, for tracks with the given end positions.
    bool isValid(mixxx::audio::FramePos fromTrackEndPosition,
            mixxx::audio::FramePos toTrackEndPosition) const;

    /// Returns true if the to track, started at the given second, keeps
    /// playing until a fade of the given length has finished.
    static bool toTrackCoversFade(double toTrackStartSecond,
            double fadeSeconds,
            double toTrackDurationSeconds);

    /// Returns true if Auto DJ can apply the transition to the given tracks or
    /// decks, i.e. if both of the above are true for them.
    bool fitsTracks(const TrackOrDeckAttributes& fromTrack,
            const TrackOrDeckAttributes& toTrack) const;

    bool operator==(const AutoDJTransition&) const = default;
};

QDebug operator<<(QDebug debug, const AutoDJTransition& transition);
