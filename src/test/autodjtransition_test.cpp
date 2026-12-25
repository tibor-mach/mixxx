#include "library/autodj/autodjtransition.h"

#include <gtest/gtest.h>

#include "library/autodj/track/trackattributes.h"
#include "track/track.h"

namespace {

using mixxx::audio::FramePos;

const FramePos kFromTrackEndPosition = FramePos(1000);
const FramePos kToTrackEndPosition = FramePos(2000);

AutoDJTransition makeTransition(
        double fadeBeginPosition, double fadeEndPosition, double startPosition) {
    return AutoDJTransition{TrackId(),
            TrackId(),
            FramePos(fadeBeginPosition),
            FramePos(fadeEndPosition),
            FramePos(startPosition)};
}

bool isValid(const AutoDJTransition& transition) {
    return transition.isValid(kFromTrackEndPosition, kToTrackEndPosition);
}

TrackPointer newTrack(mixxx::audio::SampleRate sampleRate, double durationSeconds) {
    TrackPointer pTrack = Track::newTemporary();
    pTrack->setAudioProperties(mixxx::audio::ChannelCount::stereo(),
            sampleRate,
            mixxx::audio::Bitrate(),
            mixxx::Duration::fromSeconds(durationSeconds));
    return pTrack;
}

} // namespace

TEST(AutoDJTransitionTest, ValidWithinTracks) {
    EXPECT_TRUE(isValid(makeTransition(500, 800, 100)));
    EXPECT_TRUE(isValid(makeTransition(0, 1000, 0)));
    // Fade begin and end may coincide for a cut.
    EXPECT_TRUE(isValid(makeTransition(800, 800, 1999)));
}

TEST(AutoDJTransitionTest, InvalidOutsideTracks) {
    EXPECT_FALSE(isValid(makeTransition(-1, 800, 100)));
    EXPECT_FALSE(isValid(makeTransition(500, 1001, 100)));
    EXPECT_FALSE(isValid(makeTransition(500, 800, -1)));
    // The incoming track must not start at its end.
    EXPECT_FALSE(isValid(makeTransition(500, 800, 2000)));
}

TEST(AutoDJTransitionTest, InvalidFadeOrder) {
    EXPECT_FALSE(isValid(makeTransition(800, 500, 100)));
}

TEST(AutoDJTransitionTest, InvalidPositions) {
    AutoDJTransition transition = makeTransition(500, 800, 100);
    transition.startPosition = FramePos();
    EXPECT_FALSE(isValid(transition));

    transition = makeTransition(500, 800, 100);
    transition.fadeBeginPosition = FramePos();
    EXPECT_FALSE(isValid(transition));

    // The track length is unknown.
    EXPECT_FALSE(makeTransition(500, 800, 100).isValid(FramePos(), kToTrackEndPosition));
}

TEST(AutoDJTransitionTest, ToTrackCoversFade) {
    EXPECT_TRUE(AutoDJTransition::toTrackCoversFade(30, 20, 100));
    // It must keep playing for a moment after the fade.
    EXPECT_TRUE(AutoDJTransition::toTrackCoversFade(79.5, 20, 100));
    EXPECT_FALSE(AutoDJTransition::toTrackCoversFade(79.9, 20, 100));
    EXPECT_FALSE(AutoDJTransition::toTrackCoversFade(90, 20, 100));
    // Also after a cut.
    EXPECT_TRUE(AutoDJTransition::toTrackCoversFade(99.5, 0, 100));
    EXPECT_FALSE(AutoDJTransition::toTrackCoversFade(99.9, 0, 100));
}

TEST(AutoDJTransitionTest, FitsTracks) {
    // The positions are frames, of which the from track has twice as many per
    // second: the fade takes 20 s from 60 s, the to track starts at 30 s.
    const TrackPointer pFromTrack = newTrack(mixxx::audio::SampleRate(96000), 100);
    const AutoDJTransition transition = makeTransition(60 * 96000, 80 * 96000, 30 * 48000);
    const auto fitsToTrackOf = [&](double durationSeconds) {
        return transition.fitsTracks(TrackAttributes(pFromTrack),
                TrackAttributes(newTrack(mixxx::audio::SampleRate(48000), durationSeconds)));
    };
    EXPECT_TRUE(fitsToTrackOf(100));
    EXPECT_TRUE(fitsToTrackOf(51));
    EXPECT_FALSE(fitsToTrackOf(49));

    // The from track ends before the fade does.
    const TrackAttributes toTrack(newTrack(mixxx::audio::SampleRate(48000), 100));
    EXPECT_FALSE(transition.fitsTracks(
            TrackAttributes(newTrack(mixxx::audio::SampleRate(96000), 79)), toTrack));
    // The sample rate is unknown.
    EXPECT_FALSE(transition.fitsTracks(
            TrackAttributes(newTrack(mixxx::audio::SampleRate(), 100)), toTrack));
}

TEST(AutoDJTransitionTest, Seconds) {
    const TrackPointer pFromTrack = newTrack(mixxx::audio::SampleRate(96000), 100);
    const TrackPointer pToTrack = newTrack(mixxx::audio::SampleRate(48000), 100);
    const AutoDJTransition::Seconds seconds{60, 80.5, 30};
    const AutoDJTransition transition =
            AutoDJTransition::fromSeconds(pFromTrack, pToTrack, seconds);
    EXPECT_EQ(makeTransition(60 * 96000, 80.5 * 96000, 30 * 48000), transition);
    EXPECT_EQ(seconds, transition.toSeconds(pFromTrack, pToTrack));
}
