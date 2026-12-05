#include "widget/autodjtransitiontimelinegeometry.h"

#include <gtest/gtest.h>

using mixxx::AutoDJTransitionTimelineGeometry;
using Handle = AutoDJTransitionTimelineGeometry::Handle;
using Range = AutoDJTransitionTimelineGeometry::Range;

namespace {

// Lanes of 50 pixels with 4 pixels between them.
constexpr double kHeight = 104;

AutoDJTransitionTimelineGeometry showingBothTracks(double fromTrackDuration,
        double toTrackDuration,
        double fadeBegin,
        double fadeEnd,
        double start,
        double width) {
    return AutoDJTransitionTimelineGeometry(fromTrackDuration,
            toTrackDuration,
            fadeBegin,
            fadeEnd,
            start,
            AutoDJTransitionTimelineGeometry::fullRange(
                    fromTrackDuration, toTrackDuration, fadeBegin, start),
            QSizeF(width, kHeight));
}

} // namespace

TEST(AutoDJTransitionTimelineGeometryTest, ToTrackEndsAfterFromTrack) {
    // 100 s from track with the fade at 60 s, 100 s to track starting at 20 s:
    // the axis spans 0..140 s of the from track.
    const auto geometry = showingBothTracks(100, 100, 60, 80, 20, 700);
    EXPECT_DOUBLE_EQ(0, geometry.fromTrackX(0));
    EXPECT_DOUBLE_EQ(500, geometry.fromTrackX(100));
    EXPECT_DOUBLE_EQ(200, geometry.toTrackX(0));
    EXPECT_DOUBLE_EQ(geometry.fromTrackX(60), geometry.toTrackX(20));
    EXPECT_DOUBLE_EQ(700, geometry.toTrackX(100));
    EXPECT_EQ(QRectF(0, 0, 500, 50), geometry.fromTrackLane());
    EXPECT_EQ(QRectF(200, 54, 500, 50), geometry.toTrackLane());
}

TEST(AutoDJTransitionTimelineGeometryTest, ToTrackBeginsBeforeFromTrack) {
    // The to track starts at 50 s, 30 s into the from track: the axis begins
    // 20 s before the from track.
    const auto geometry = showingBothTracks(100, 100, 30, 40, 50, 120);
    EXPECT_DOUBLE_EQ(0, geometry.toTrackX(0));
    EXPECT_DOUBLE_EQ(20, geometry.fromTrackX(0));
    EXPECT_DOUBLE_EQ(geometry.fromTrackX(30), geometry.toTrackX(50));
    EXPECT_DOUBLE_EQ(100, geometry.toTrackX(100));
    EXPECT_DOUBLE_EQ(120, geometry.fromTrackX(100));
}

TEST(AutoDJTransitionTimelineGeometryTest, ToTrackEndsWithinFromTrack) {
    const auto geometry = showingBothTracks(100, 20, 10, 15, 0, 100);
    EXPECT_DOUBLE_EQ(0, geometry.fromTrackX(0));
    EXPECT_DOUBLE_EQ(100, geometry.fromTrackX(100));
    EXPECT_DOUBLE_EQ(10, geometry.toTrackX(0));
    EXPECT_DOUBLE_EQ(30, geometry.toTrackX(20));
}

TEST(AutoDJTransitionTimelineGeometryTest, EmptyTracks) {
    const auto geometry = showingBothTracks(0, 0, 0, 0, 0, 100);
    EXPECT_DOUBLE_EQ(0, geometry.fromTrackX(0));
    EXPECT_DOUBLE_EQ(0, geometry.toTrackX(0));
    EXPECT_DOUBLE_EQ(0, geometry.fromTrackSecond(50));
}

TEST(AutoDJTransitionTimelineGeometryTest, ZoomedInRange) {
    const AutoDJTransitionTimelineGeometry geometry(
            100, 100, 60, 80, 20, Range{50, 70}, QSizeF(200, kHeight));
    EXPECT_DOUBLE_EQ(100, geometry.fromTrackX(60));
    EXPECT_DOUBLE_EQ(60, geometry.fromTrackSecond(100));
    EXPECT_DOUBLE_EQ(-500, geometry.fromTrackX(0));
    EXPECT_DOUBLE_EQ(0, geometry.fromTrackSecond(-500));
}

TEST(AutoDJTransitionTimelineGeometryTest, HandleAt) {
    // The fade spans 300..400 pixels, the to track 200..700 pixels.
    const auto geometry = showingBothTracks(100, 100, 60, 80, 20, 700);
    EXPECT_EQ(Handle::FadeBegin, geometry.handleAt(QPointF(300, 10)));
    EXPECT_EQ(Handle::FadeBegin, geometry.handleAt(QPointF(303, 90)));
    EXPECT_EQ(Handle::FadeEnd, geometry.handleAt(QPointF(397, 10)));
    EXPECT_EQ(Handle::FadeEnd, geometry.handleAt(QPointF(404, 52)));
    EXPECT_EQ(Handle::Fade, geometry.handleAt(QPointF(350, 10)));
    EXPECT_EQ(Handle::ToTrack, geometry.handleAt(QPointF(350, 90)));
    EXPECT_EQ(Handle::ToTrack, geometry.handleAt(QPointF(600, 60)));
    EXPECT_EQ(Handle::None, geometry.handleAt(QPointF(350, 52)));
    EXPECT_EQ(Handle::None, geometry.handleAt(QPointF(100, 10)));
    EXPECT_EQ(Handle::None, geometry.handleAt(QPointF(100, 90)));
    EXPECT_EQ(Handle::None, geometry.handleAt(QPointF(600, 10)));
}

TEST(AutoDJTransitionTimelineGeometryTest, HandleAtShortFade) {
    // A fade of 2 pixels: the side of the point picks the edge.
    const auto shortFade = showingBothTracks(100, 100, 60, 60.4, 20, 700);
    EXPECT_EQ(Handle::FadeBegin, shortFade.handleAt(QPointF(299, 10)));
    EXPECT_EQ(Handle::FadeBegin, shortFade.handleAt(QPointF(300.5, 10)));
    EXPECT_EQ(Handle::FadeEnd, shortFade.handleAt(QPointF(301.5, 10)));
    EXPECT_EQ(Handle::FadeEnd, shortFade.handleAt(QPointF(303, 10)));

    const auto noFade = showingBothTracks(100, 100, 60, 60, 20, 700);
    EXPECT_EQ(Handle::FadeBegin, noFade.handleAt(QPointF(299, 10)));
    EXPECT_EQ(Handle::FadeEnd, noFade.handleAt(QPointF(300, 10)));
    EXPECT_EQ(Handle::FadeEnd, noFade.handleAt(QPointF(301, 10)));
}

TEST(AutoDJTransitionTimelineGeometryTest, Zoomed) {
    // The axis spans 0..140 s.
    const auto geometry = showingBothTracks(100, 100, 60, 80, 20, 700);
    // The second under the cursor stays in place.
    EXPECT_EQ((Range{35, 105}), geometry.zoomed(2, 350));
    EXPECT_EQ((Range{0, 70}), geometry.zoomed(2, 0));
    EXPECT_EQ((Range{70, 140}), geometry.zoomed(2, 700));
    EXPECT_EQ((Range{67.5, 72.5}), geometry.zoomed(1000, 350));
    EXPECT_EQ((Range{0, 140}), geometry.zoomed(0.5, 350));

    const AutoDJTransitionTimelineGeometry zoomedIn(
            100, 100, 60, 80, 20, Range{100, 140}, QSizeF(700, kHeight));
    EXPECT_EQ((Range{0, 140}), zoomedIn.zoomed(0.25, 0));
    // The range moves back into the axis.
    EXPECT_EQ((Range{60, 140}), zoomedIn.zoomed(0.5, 0));
}

TEST(AutoDJTransitionTimelineGeometryTest, Scrolled) {
    const AutoDJTransitionTimelineGeometry geometry(
            100, 100, 60, 80, 20, Range{35, 105}, QSizeF(700, kHeight));
    EXPECT_EQ((Range{45, 115}), geometry.scrolled(100));
    EXPECT_EQ((Range{25, 95}), geometry.scrolled(-100));
    EXPECT_EQ((Range{70, 140}), geometry.scrolled(1000));
    EXPECT_EQ((Range{0, 70}), geometry.scrolled(-1000));
}
