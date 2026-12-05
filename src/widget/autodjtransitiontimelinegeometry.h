#pragma once

#include <algorithm>

namespace mixxx {

/// Places the two tracks of an Auto DJ transition on one horizontal axis,
/// with the start of the to track at the fade begin of the from track. The
/// axis spans both tracks. Positions are in seconds of the track at tempo 1.
class AutoDJTransitionTimelineGeometry {
  public:
    AutoDJTransitionTimelineGeometry(double fromTrackDuration,
            double toTrackDuration,
            double fadeBegin,
            double start,
            double width)
            : m_toTrackOffset(fadeBegin - start),
              m_begin(std::min(0.0, m_toTrackOffset)),
              m_pixelsPerSecond(0.0) {
        const double length =
                std::max(fromTrackDuration, m_toTrackOffset + toTrackDuration) - m_begin;
        if (length > 0.0) {
            m_pixelsPerSecond = width / length;
        }
    }

    double fromTrackX(double second) const {
        return (second - m_begin) * m_pixelsPerSecond;
    }

    double toTrackX(double second) const {
        return fromTrackX(second + m_toTrackOffset);
    }

  private:
    double m_toTrackOffset;
    double m_begin;
    double m_pixelsPerSecond;
};

} // namespace mixxx
