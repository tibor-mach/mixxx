#include "library/autodj/autodjtransitionediting.h"

#include <algorithm>

#include "library/autodj/track/trackattributes.h"
#include "track/track.h"

namespace mixxx {

namespace autodjtransitionediting {

namespace {

// The estimated end of a track may lie behind its last frame. Rounding it down
// keeps a fade that ends at the end within the track that Auto DJ loads.
audio::FramePos lastTrackPosition(const TrackPointer& pTrack) {
    return TrackAttributes(pTrack).trackEndPosition().toLowerFrameBoundary();
}

} // anonymous namespace

AutoDJTransition withPosition(const AutoDJTransition& transition,
        const TrackPointer& pFromTrack,
        const TrackPointer& pToTrack,
        Position position,
        double second) {
    const double toFramesPerFromFrame = pToTrack->getSampleRate() / pFromTrack->getSampleRate();
    const double fromTrackEnd = lastTrackPosition(pFromTrack).value();
    const double latestStart = std::max(0.0,
            lastTrackPosition(pToTrack).value() -
                    AutoDJTransition::kMinimumPlaySecondsAfterFade *
                            pToTrack->getSampleRate());

    double fadeEnd = std::clamp(transition.fadeEndPosition.value(), 0.0, fromTrackEnd);
    double start = std::clamp(transition.startPosition.value(), 0.0, latestStart);
    // The to track must not end before the fade does.
    const double maxFadeLength = (latestStart - start) / toFramesPerFromFrame;
    const double earliestFadeBegin = std::max(0.0, fadeEnd - maxFadeLength);
    double fadeBegin = std::clamp(transition.fadeBeginPosition.value(), earliestFadeBegin, fadeEnd);
    switch (position) {
    case Position::FadeBegin: {
        const double fadeLength = fadeEnd - fadeBegin;
        fadeBegin = std::clamp(second * pFromTrack->getSampleRate(),
                0.0,
                fromTrackEnd - fadeLength);
        fadeEnd = std::min(fadeBegin + fadeLength, fromTrackEnd);
        break;
    }
    case Position::FadeEnd:
    case Position::FadeLength: {
        const double requestedEnd = second * pFromTrack->getSampleRate() +
                (position == Position::FadeLength ? fadeBegin : 0.0);
        fadeEnd = std::clamp(requestedEnd,
                fadeBegin,
                std::min(fromTrackEnd, fadeBegin + maxFadeLength));
        break;
    }
    case Position::Start:
        start = std::clamp(second * pToTrack->getSampleRate(),
                0.0,
                std::max(0.0, latestStart - (fadeEnd - fadeBegin) * toFramesPerFromFrame));
        break;
    case Position::FadeBeginKeepingEnd: {
        // The to track keeps playing until the same position after the fade.
        const double toTrackOffset = fadeBegin - start / toFramesPerFromFrame;
        fadeBegin = std::clamp(second * pFromTrack->getSampleRate(),
                std::max(0.0, toTrackOffset),
                fadeEnd);
        start = (fadeBegin - toTrackOffset) * toFramesPerFromFrame;
        break;
    }
    }
    return AutoDJTransition{transition.fromTrackId,
            transition.toTrackId,
            audio::FramePos(fadeBegin),
            audio::FramePos(fadeEnd),
            audio::FramePos(start)};
}

} // namespace autodjtransitionediting

} // namespace mixxx
