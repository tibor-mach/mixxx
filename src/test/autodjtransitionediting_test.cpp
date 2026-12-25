#include "library/autodj/autodjtransitionediting.h"

#include <gtest/gtest.h>

#include "library/autodj/track/trackattributes.h"
#include "track/track.h"

using mixxx::autodjtransitionediting::Position;

class AutoDJTransitionEditingTest : public ::testing::Test {
  protected:
    AutoDJTransitionEditingTest()
            : pFromTrack(newTrack(mixxx::audio::SampleRate(96000), 100)),
              pToTrack(newTrack(mixxx::audio::SampleRate(48000), 100)) {
    }

    static TrackPointer newTrack(mixxx::audio::SampleRate sampleRate, double durationSeconds) {
        TrackPointer pTrack = Track::newTemporary();
        pTrack->setAudioProperties(mixxx::audio::ChannelCount::stereo(),
                sampleRate,
                mixxx::audio::Bitrate(),
                mixxx::Duration::fromSeconds(durationSeconds));
        return pTrack;
    }

    void expectEdited(const AutoDJTransition::Seconds& transition,
            Position position,
            double second,
            const AutoDJTransition::Seconds& expected) const {
        const AutoDJTransition edited = mixxx::autodjtransitionediting::withPosition(
                AutoDJTransition::fromSeconds(pFromTrack, pToTrack, transition),
                pFromTrack,
                pToTrack,
                position,
                second);
        const AutoDJTransition::Seconds seconds = edited.toSeconds(pFromTrack, pToTrack);
        EXPECT_NEAR(expected.fadeBegin, seconds.fadeBegin, 1e-9);
        EXPECT_NEAR(expected.fadeEnd, seconds.fadeEnd, 1e-9);
        EXPECT_NEAR(expected.start, seconds.start, 1e-9);
        EXPECT_TRUE(edited.fitsTracks(TrackAttributes(pFromTrack), TrackAttributes(pToTrack)));
    }

    TrackPointer pFromTrack;
    TrackPointer pToTrack;
};

TEST_F(AutoDJTransitionEditingTest, FadeBegin) {
    expectEdited({60, 80, 30}, Position::FadeBegin, 50, {50, 70, 30});
    // The fade stays within the from track.
    expectEdited({60, 80, 30}, Position::FadeBegin, -5, {0, 20, 30});
    expectEdited({60, 80, 30}, Position::FadeBegin, 1000, {80, 100, 30});
}

TEST_F(AutoDJTransitionEditingTest, FadeEndAndLength) {
    expectEdited({60, 80, 30}, Position::FadeEnd, 90, {60, 90, 30});
    expectEdited({60, 80, 30}, Position::FadeEnd, 50, {60, 60, 30});
    expectEdited({60, 80, 30}, Position::FadeEnd, 1000, {60, 100, 30});
    expectEdited({60, 80, 30}, Position::FadeLength, 25, {60, 85, 30});
    expectEdited({60, 80, 30}, Position::FadeLength, -5, {60, 60, 30});
    // The to track must keep playing for 0.2 s after the fade.
    expectEdited({60, 80, 75}, Position::FadeEnd, 1000, {60, 84.8, 75});
    expectEdited({60, 80, 75}, Position::FadeLength, 1000, {60, 84.8, 75});
}

TEST_F(AutoDJTransitionEditingTest, Start) {
    expectEdited({60, 80, 30}, Position::Start, 40, {60, 80, 40});
    expectEdited({60, 80, 30}, Position::Start, -5, {60, 80, 0});
    expectEdited({60, 80, 30}, Position::Start, 1000, {60, 80, 79.8});
}

TEST_F(AutoDJTransitionEditingTest, FadeBeginKeepingEnd) {
    expectEdited({60, 80, 30}, Position::FadeBeginKeepingEnd, 50, {50, 80, 20});
    expectEdited({60, 80, 30}, Position::FadeBeginKeepingEnd, 70, {70, 80, 40});
    // Neither before the to track begins nor after the fade end.
    expectEdited({60, 80, 30}, Position::FadeBeginKeepingEnd, 0, {30, 80, 0});
    expectEdited({60, 80, 30}, Position::FadeBeginKeepingEnd, 1000, {80, 80, 50});
}

TEST_F(AutoDJTransitionEditingTest, OtherPositionsThatDoNotFit) {
    // An automatic transition may start the to track before its beginning.
    expectEdited({100, 100, -5}, Position::FadeBegin, 90, {90, 90, 0});
    expectEdited({60, 120, 30}, Position::Start, 20, {60, 100, 20});
    // The to track would end during the fade.
    expectEdited({60, 80, 90}, Position::FadeEnd, 80, {70.2, 80, 90});
}

TEST_F(AutoDJTransitionEditingTest, EndsOnLastFrame) {
    // The calculated end lies behind the last frame.
    pFromTrack = newTrack(mixxx::audio::SampleRate(96000), 100 + 0.7 / 96000);
    const double lastFrame = 100 * 96000;
    ASSERT_GT(TrackAttributes(pFromTrack).trackEndPosition().value(), lastFrame);
    const AutoDJTransition edited = mixxx::autodjtransitionediting::withPosition(
            AutoDJTransition::fromSeconds(pFromTrack, pToTrack, {60, 80, 30}),
            pFromTrack,
            pToTrack,
            Position::FadeEnd,
            1000);
    EXPECT_DOUBLE_EQ(lastFrame, edited.fadeEndPosition.value());
}

TEST_F(AutoDJTransitionEditingTest, FitsAtLimitDespiteRounding) {
    // The latest start for fades of different lengths
    for (int i = 0; i < 1000; i++) {
        const AutoDJTransition edited = mixxx::autodjtransitionediting::withPosition(
                AutoDJTransition::fromSeconds(pFromTrack, pToTrack, {0, i * 0.0973, 0}),
                pFromTrack,
                pToTrack,
                Position::Start,
                1000);
        ASSERT_TRUE(edited.fitsTracks(TrackAttributes(pFromTrack), TrackAttributes(pToTrack)))
                << "fade of " << i * 0.0973 << " s";
    }
}
