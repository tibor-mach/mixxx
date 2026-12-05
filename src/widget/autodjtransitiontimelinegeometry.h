#pragma once

#include <QPointF>
#include <QRectF>
#include <QSizeF>

namespace mixxx {

/// Places the two tracks of an Auto DJ transition on one horizontal axis,
/// the from track in the upper lane and the to track in the lower lane, with
/// the start of the to track at the fade begin of the from track. Positions
/// are in seconds of the track at tempo 1, the axis is in seconds of the from
/// track.
class AutoDJTransitionTimelineGeometry {
  public:
    /// The parts of the timeline that can be dragged.
    enum class Handle {
        None,
        Fade,
        FadeBegin,
        FadeEnd,
        ToTrack,
    };

    struct Range {
        double begin;
        double end;

        bool operator==(const Range&) const = default;
    };

    /// The part of the axis that shows both tracks.
    static Range fullRange(double fromTrackDuration,
            double toTrackDuration,
            double fadeBegin,
            double start);

    AutoDJTransitionTimelineGeometry(double fromTrackDuration,
            double toTrackDuration,
            double fadeBegin,
            double fadeEnd,
            double start,
            Range visibleRange,
            const QSizeF& size);

    double fromTrackX(double second) const;
    double toTrackX(double second) const;
    /// The inverse of fromTrackX().
    double fromTrackSecond(double x) const;
    QRectF fromTrackLane() const;
    QRectF toTrackLane() const;
    /// The fade edges extend over both lanes, the fade itself is dragged in
    /// the lane of the from track.
    Handle handleAt(const QPointF& point) const;
    /// Returns the visible range magnified by the given factor around x,
    /// within the full range.
    Range zoomed(double factor, double x) const;
    /// Returns the visible range moved by dx pixels, within the full range.
    Range scrolled(double dx) const;

  private:
    double laneHeight() const;
    Range withinFullRange(double begin, double length) const;

    double m_fromTrackDuration;
    double m_toTrackDuration;
    double m_fadeBegin;
    double m_fadeEnd;
    double m_toTrackOffset;
    Range m_fullRange;
    Range m_visibleRange;
    QSizeF m_size;
    double m_pixelsPerSecond;
};

} // namespace mixxx
