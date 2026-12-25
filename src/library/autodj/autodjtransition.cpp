#include "library/autodj/autodjtransition.h"

#include "library/autodj/track/trackattributes.h"
#include "track/track.h"

// static
AutoDJTransition AutoDJTransition::fromSeconds(const TrackPointer& pFromTrack,
        const TrackPointer& pToTrack,
        const Seconds& seconds) {
    return AutoDJTransition{pFromTrack->getId(),
            pToTrack->getId(),
            mixxx::audio::FramePos(seconds.fadeBegin * pFromTrack->getSampleRate()),
            mixxx::audio::FramePos(seconds.fadeEnd * pFromTrack->getSampleRate()),
            mixxx::audio::FramePos(seconds.start * pToTrack->getSampleRate())};
}

AutoDJTransition::Seconds AutoDJTransition::toSeconds(
        const TrackPointer& pFromTrack, const TrackPointer& pToTrack) const {
    return Seconds{fadeBeginPosition.value() / pFromTrack->getSampleRate(),
            fadeEndPosition.value() / pFromTrack->getSampleRate(),
            startPosition.value() / pToTrack->getSampleRate()};
}

bool AutoDJTransition::isValid(mixxx::audio::FramePos fromTrackEndPosition,
        mixxx::audio::FramePos toTrackEndPosition) const {
    if (!fadeBeginPosition.isValid() || !fadeEndPosition.isValid() ||
            !startPosition.isValid() || !fromTrackEndPosition.isValid() ||
            !toTrackEndPosition.isValid()) {
        return false;
    }
    return mixxx::audio::kStartFramePos <= fadeBeginPosition &&
            fadeBeginPosition <= fadeEndPosition &&
            fadeEndPosition <= fromTrackEndPosition &&
            mixxx::audio::kStartFramePos <= startPosition &&
            startPosition < toTrackEndPosition;
}

bool AutoDJTransition::toTrackCoversFade(double toTrackStartSecond,
        double fadeSeconds,
        double toTrackDurationSeconds) {
    return toTrackStartSecond + fadeSeconds + kMinimumPlaySecondsAfterFade <=
            toTrackDurationSeconds;
}

bool AutoDJTransition::fitsTracks(
        const TrackPointer& pFromTrack, const TrackPointer& pToTrack) const {
    const mixxx::audio::FramePos toTrackEndPosition = TrackAttributes(pToTrack).trackEndPosition();
    return isValid(TrackAttributes(pFromTrack).trackEndPosition(), toTrackEndPosition) &&
            toTrackCoversFade(startPosition.value() / pToTrack->getSampleRate(),
                    (fadeEndPosition - fadeBeginPosition) / pFromTrack->getSampleRate(),
                    toTrackEndPosition.value() / pToTrack->getSampleRate());
}

QDebug operator<<(QDebug debug, const AutoDJTransition& transition) {
    debug.nospace()
            << "AutoDJTransition["
            << "from=" << transition.fromTrackId
            << ", to=" << transition.toTrackId
            << ", fadeBegin=" << transition.fadeBeginPosition
            << ", fadeEnd=" << transition.fadeEndPosition
            << ", start=" << transition.startPosition
            << "]";
    return debug;
}
