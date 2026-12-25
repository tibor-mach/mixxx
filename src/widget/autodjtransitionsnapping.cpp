#include "widget/autodjtransitionsnapping.h"

namespace mixxx {

namespace autodjtransitionsnapping {

double snapToBeat(const BeatsPointer& pBeats, double second) {
    if (!pBeats) {
        return second;
    }
    const audio::SampleRate sampleRate = pBeats->getSampleRate();
    const audio::FramePos beatPosition =
            pBeats->findClosestBeat(audio::FramePos(second * sampleRate));
    if (!beatPosition.isValid()) {
        return second;
    }
    return beatPosition.value() / sampleRate;
}

double snapStartToBeats(const BeatsPointer& pFromTrackBeats,
        const BeatsPointer& pToTrackBeats,
        double fadeBegin,
        double start) {
    if (!pFromTrackBeats || !pToTrackBeats) {
        return start;
    }
    // Move the beat of the to track closest to its start onto the closest
    // beat of the from track.
    const double toTrackBeat = snapToBeat(pToTrackBeats, start);
    const double fromTrackBeat = snapToBeat(pFromTrackBeats, fadeBegin + toTrackBeat - start);
    return fadeBegin - fromTrackBeat + toTrackBeat;
}

} // namespace autodjtransitionsnapping

} // namespace mixxx
