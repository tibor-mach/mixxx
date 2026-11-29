#include "library/autodj/autodjtransition.h"

#include <gtest/gtest.h>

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
