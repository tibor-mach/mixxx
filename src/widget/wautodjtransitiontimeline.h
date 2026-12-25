#pragma once

#include <QWidget>
#include <optional>

#include "library/autodj/autodjtransition.h"
#include "track/track_decl.h"
#include "track/trackid.h"
#include "util/parented_ptr.h"
#include "waveform/renderers/waveformsignalcolors.h"
#include "widget/autodjtransitiontimelinegeometry.h"

class ControlProxy;
class OverviewCache;

/// Shows an Auto DJ transition: the from track above the to track, aligned at
/// the fade, with the fade highlighted and the parts that aren't played dimmed.
/// The fade, its edges and the to track can be dragged, the view zoomed.
class WAutoDJTransitionTimeline : public QWidget {
    Q_OBJECT
  public:
    explicit WAutoDJTransitionTimeline(QWidget* pParent = nullptr);

    void setSignalColors(const WaveformSignalColors& signalColors);
    void setTransition(const TrackPointer& pFromTrack,
            const TrackPointer& pToTrack,
            const AutoDJTransition::Seconds& transition);
    void clearTransition();

  public slots:
    /// Shows a line at the given second of the from track.
    void setPlayPosition(double second);
    void clearPlayPosition();

  signals:
    void dragStarted();
    /// Dragging requests a position, in seconds of the track at tempo 1 and
    /// snapped to the beats unless Shift is held. It shows once it is set
    /// with setTransition().
    void fadeMoved(double fadeBegin);
    void fadeBeginMoved(double fadeBegin);
    void fadeEndMoved(double fadeEnd);
    void toTrackMoved(double start);
    void dragFinished();
    void dragCanceled();

  protected:
    void paintEvent(QPaintEvent* pEvent) override;
    void mousePressEvent(QMouseEvent* pEvent) override;
    void mouseMoveEvent(QMouseEvent* pEvent) override;
    void mouseReleaseEvent(QMouseEvent* pEvent) override;
    void mouseDoubleClickEvent(QMouseEvent* pEvent) override;
    void wheelEvent(QWheelEvent* pEvent) override;
    void keyPressEvent(QKeyEvent* pEvent) override;

  private slots:
    void slotOverviewReady(const QObject* pRequester, TrackId trackId, bool pixmapValid);
    void slotOverviewChanged(TrackId trackId);
    void slotTypeControlChanged();

  private:
    using Geometry = mixxx::AutoDJTransitionTimelineGeometry;

    struct Drag {
        Geometry::Handle handle;
        double pressX;
        Geometry::Range visibleRange;
        AutoDJTransition::Seconds transition;
    };

    Geometry::Range fullRange() const;
    Geometry timelineGeometry() const;
    void updateCursor(const QPointF& point);
    void drawLane(QPainter* pPainter,
            const QRectF& rect,
            double playedBeginX,
            double playedEndX,
            const TrackPointer& pTrack) const;
    void drawBeats(QPainter* pPainter,
            const QRectF& rect,
            const QRectF& visibleRect,
            const TrackPointer& pTrack) const;
    void drawFade(QPainter* pPainter, double fadeBeginX, double fadeEndX) const;

    OverviewCache* const m_pCache;
    const parented_ptr<ControlProxy> m_pTypeControl;
    WaveformSignalColors m_signalColors;
    TrackPointer m_pFromTrack;
    TrackPointer m_pToTrack;
    AutoDJTransition::Seconds m_transition;
    std::optional<double> m_playPosition;
    // The visible part of the axis, if zoomed in.
    std::optional<Geometry::Range> m_zoomedRange;
    std::optional<Drag> m_drag;
};
