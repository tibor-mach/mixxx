#include "widget/autodjtransitiontimelinegeometry.h"

#include <algorithm>
#include <cmath>

namespace mixxx {

namespace {

constexpr double kLaneSpacing = 4;
constexpr double kHandleTolerance = 4;
constexpr double kMinimumVisibleSeconds = 5;

} // namespace

// static
AutoDJTransitionTimelineGeometry::Range AutoDJTransitionTimelineGeometry::fullRange(
        double fromTrackDuration,
        double toTrackDuration,
        const AutoDJTransition::Seconds& transition) {
    const double toTrackOffset = transition.fadeBegin - transition.start;
    return Range{std::min(0.0, toTrackOffset),
            std::max(fromTrackDuration, toTrackOffset + toTrackDuration)};
}

AutoDJTransitionTimelineGeometry::AutoDJTransitionTimelineGeometry(double fromTrackDuration,
        double toTrackDuration,
        const AutoDJTransition::Seconds& transition,
        Range visibleRange,
        const QSizeF& size)
        : m_fromTrackDuration(fromTrackDuration),
          m_toTrackDuration(toTrackDuration),
          m_fadeBegin(transition.fadeBegin),
          m_fadeEnd(transition.fadeEnd),
          m_toTrackOffset(transition.fadeBegin - transition.start),
          m_fullRange(fullRange(fromTrackDuration, toTrackDuration, transition)),
          m_visibleRange(visibleRange),
          m_size(size),
          m_pixelsPerSecond(0.0) {
    const double length = visibleRange.end - visibleRange.begin;
    if (length > 0.0) {
        m_pixelsPerSecond = size.width() / length;
    }
}

double AutoDJTransitionTimelineGeometry::fromTrackX(double second) const {
    return (second - m_visibleRange.begin) * m_pixelsPerSecond;
}

double AutoDJTransitionTimelineGeometry::toTrackX(double second) const {
    return fromTrackX(second + m_toTrackOffset);
}

double AutoDJTransitionTimelineGeometry::fromTrackSecond(double x) const {
    if (m_pixelsPerSecond <= 0.0) {
        return m_visibleRange.begin;
    }
    return m_visibleRange.begin + x / m_pixelsPerSecond;
}

QRectF AutoDJTransitionTimelineGeometry::fromTrackLane() const {
    return QRectF(QPointF(fromTrackX(0.0), 0.0),
            QPointF(fromTrackX(m_fromTrackDuration), laneHeight()));
}

QRectF AutoDJTransitionTimelineGeometry::toTrackLane() const {
    return QRectF(QPointF(toTrackX(0.0), m_size.height() - laneHeight()),
            QPointF(toTrackX(m_toTrackDuration), m_size.height()));
}

AutoDJTransitionTimelineGeometry::Handle AutoDJTransitionTimelineGeometry::handleAt(
        const QPointF& point) const {
    const double fadeBeginX = fromTrackX(m_fadeBegin);
    const double fadeEndX = fromTrackX(m_fadeEnd);
    const double beginDistance = std::abs(point.x() - fadeBeginX);
    const double endDistance = std::abs(point.x() - fadeEndX);
    if (std::min(beginDistance, endDistance) <= kHandleTolerance) {
        // The edges of a short fade are told apart by the side of the point.
        if (point.x() < fadeBeginX || (point.x() <= fadeEndX && beginDistance < endDistance)) {
            return Handle::FadeBegin;
        }
        return Handle::FadeEnd;
    }
    if (point.y() <= laneHeight() && point.x() > fadeBeginX && point.x() < fadeEndX) {
        return Handle::Fade;
    }
    if (toTrackLane().contains(point)) {
        return Handle::ToTrack;
    }
    return Handle::None;
}

AutoDJTransitionTimelineGeometry::Range AutoDJTransitionTimelineGeometry::zoomed(
        double factor, double x) const {
    const double fullLength = m_fullRange.end - m_fullRange.begin;
    const double length = std::clamp((m_visibleRange.end - m_visibleRange.begin) / factor,
            std::min(kMinimumVisibleSeconds, fullLength),
            fullLength);
    // Keep the second at x in place.
    const double ratio = m_size.width() > 0.0 ? x / m_size.width() : 0.0;
    return withinFullRange(fromTrackSecond(x) - ratio * length, length);
}

AutoDJTransitionTimelineGeometry::Range AutoDJTransitionTimelineGeometry::scrolled(
        double dx) const {
    return withinFullRange(fromTrackSecond(dx), m_visibleRange.end - m_visibleRange.begin);
}

double AutoDJTransitionTimelineGeometry::laneHeight() const {
    return (m_size.height() - kLaneSpacing) / 2.0;
}

AutoDJTransitionTimelineGeometry::Range AutoDJTransitionTimelineGeometry::withinFullRange(
        double begin, double length) const {
    if (length >= m_fullRange.end - m_fullRange.begin) {
        return m_fullRange;
    }
    begin = std::clamp(begin, m_fullRange.begin, m_fullRange.end - length);
    return Range{begin, begin + length};
}

} // namespace mixxx
