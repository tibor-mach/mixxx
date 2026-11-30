#include "widget/autodjtransitiontimelinegeometry.h"

#include <gtest/gtest.h>

using mixxx::AutoDJTransitionTimelineGeometry;

TEST(AutoDJTransitionTimelineGeometryTest, ToTrackEndsAfterFromTrack) {
    // 100 s from track with the fade at 60 s, 100 s to track starting at 20 s:
    // the axis spans 0..140 s of the from track.
    const AutoDJTransitionTimelineGeometry geometry(100, 100, 60, 20, 700);
    EXPECT_DOUBLE_EQ(0, geometry.fromTrackX(0));
    EXPECT_DOUBLE_EQ(500, geometry.fromTrackX(100));
    EXPECT_DOUBLE_EQ(200, geometry.toTrackX(0));
    EXPECT_DOUBLE_EQ(geometry.fromTrackX(60), geometry.toTrackX(20));
    EXPECT_DOUBLE_EQ(700, geometry.toTrackX(100));
}

TEST(AutoDJTransitionTimelineGeometryTest, ToTrackBeginsBeforeFromTrack) {
    // The to track starts at 50 s, 30 s into the from track: the axis begins
    // 20 s before the from track.
    const AutoDJTransitionTimelineGeometry geometry(100, 100, 30, 50, 120);
    EXPECT_DOUBLE_EQ(0, geometry.toTrackX(0));
    EXPECT_DOUBLE_EQ(20, geometry.fromTrackX(0));
    EXPECT_DOUBLE_EQ(geometry.fromTrackX(30), geometry.toTrackX(50));
    EXPECT_DOUBLE_EQ(100, geometry.toTrackX(100));
    EXPECT_DOUBLE_EQ(120, geometry.fromTrackX(100));
}

TEST(AutoDJTransitionTimelineGeometryTest, ToTrackEndsWithinFromTrack) {
    const AutoDJTransitionTimelineGeometry geometry(100, 20, 10, 0, 100);
    EXPECT_DOUBLE_EQ(0, geometry.fromTrackX(0));
    EXPECT_DOUBLE_EQ(100, geometry.fromTrackX(100));
    EXPECT_DOUBLE_EQ(10, geometry.toTrackX(0));
    EXPECT_DOUBLE_EQ(30, geometry.toTrackX(20));
}

TEST(AutoDJTransitionTimelineGeometryTest, EmptyTracks) {
    const AutoDJTransitionTimelineGeometry geometry(0, 0, 0, 0, 100);
    EXPECT_DOUBLE_EQ(0, geometry.fromTrackX(0));
    EXPECT_DOUBLE_EQ(0, geometry.toTrackX(0));
}
