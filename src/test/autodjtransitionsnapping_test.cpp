#include "widget/autodjtransitionsnapping.h"

#include <gtest/gtest.h>

using namespace mixxx;
using namespace mixxx::autodjtransitionsnapping;

namespace {

constexpr auto kSampleRate = audio::SampleRate(44100);

// A beat every half second, beginning at the given second.
BeatsPointer beatsAt120Bpm(double firstBeatSecond) {
    return Beats::fromConstTempo(kSampleRate,
            audio::FramePos(firstBeatSecond * kSampleRate.value()),
            Bpm(120));
}

} // namespace

TEST(AutoDJTransitionSnappingTest, SnapToBeat) {
    const BeatsPointer pBeats = beatsAt120Bpm(0.1);
    EXPECT_NEAR(1.1, snapToBeat(pBeats, 1.3), 1e-9);
    EXPECT_NEAR(1.6, snapToBeat(pBeats, 1.4), 1e-9);
    EXPECT_NEAR(0.1, snapToBeat(pBeats, 0.0), 1e-9);
    EXPECT_DOUBLE_EQ(1.3, snapToBeat(nullptr, 1.3));
}

TEST(AutoDJTransitionSnappingTest, SnapStartToBeats) {
    const BeatsPointer pFromTrackBeats = beatsAt120Bpm(0.0);
    const BeatsPointer pToTrackBeats = beatsAt120Bpm(0.1);
    // The fade begins between two beats of the from track. Starting at
    // 30.4 s, the beat of the to track at 30.6 s plays at 60.4 s of the from
    // track, which has a beat at 60.5 s.
    const double start = snapStartToBeats(pFromTrackBeats, pToTrackBeats, 60.2, 30.4);
    EXPECT_NEAR(30.3, start, 1e-9);
    EXPECT_NEAR(snapToBeat(pFromTrackBeats, 60.5), 60.2 - start + 30.6, 1e-9);
    // An aligned start stays.
    EXPECT_NEAR(30.3, snapStartToBeats(pFromTrackBeats, pToTrackBeats, 60.2, 30.3), 1e-9);

    EXPECT_DOUBLE_EQ(30.4, snapStartToBeats(nullptr, pToTrackBeats, 60.2, 30.4));
    EXPECT_DOUBLE_EQ(30.4, snapStartToBeats(pFromTrackBeats, nullptr, 60.2, 30.4));
}
