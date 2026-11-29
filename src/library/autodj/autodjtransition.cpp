#include "library/autodj/autodjtransition.h"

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
