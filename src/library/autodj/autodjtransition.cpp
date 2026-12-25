#include "library/autodj/autodjtransition.h"

#include "library/autodj/track/trackordeckattributes.h"
#include "track/track.h"

namespace {

// A transition that was moved to the limit may exceed it by a rounding error.
constexpr double kRoundingToleranceSeconds = 1e-6;

} // namespace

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
            toTrackDurationSeconds + kRoundingToleranceSeconds;
}

bool AutoDJTransition::fitsTracks(const TrackOrDeckAttributes& fromTrack,
        const TrackOrDeckAttributes& toTrack) const {
    if (!fromTrack.sampleRate().isValid() || !toTrack.sampleRate().isValid() ||
            !isValid(fromTrack.trackEndPosition(), toTrack.trackEndPosition())) {
        return false;
    }
    const double fadeSeconds = (fadeEndPosition - fadeBeginPosition) /
            fromTrack.sampleRate() / fromTrack.rateRatio();
    return toTrackCoversFade(
            startPosition.value() / toTrack.sampleRate() / toTrack.rateRatio(),
            fadeSeconds,
            toTrack.trackEndPosition().value() / toTrack.sampleRate() / toTrack.rateRatio());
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
