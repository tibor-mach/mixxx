#pragma once

#include <QWidget>

#include "track/track_decl.h"
#include "track/trackid.h"
#include "util/parented_ptr.h"
#include "waveform/renderers/waveformsignalcolors.h"

class ControlProxy;
class OverviewCache;

/// Shows an Auto DJ transition: the from track above the to track, aligned at
/// the fade, with the fade highlighted and the parts that aren't played dimmed.
class WAutoDJTransitionTimeline : public QWidget {
    Q_OBJECT
  public:
    explicit WAutoDJTransitionTimeline(QWidget* pParent = nullptr);

    void setSignalColors(const WaveformSignalColors& signalColors);
    /// Positions are in seconds of the track at tempo 1.
    void setTransition(const TrackPointer& pFromTrack,
            const TrackPointer& pToTrack,
            double fadeBegin,
            double fadeEnd,
            double start);
    void clearTransition();

  protected:
    void paintEvent(QPaintEvent* pEvent) override;

  private slots:
    void slotOverviewReady(const QObject* pRequester, TrackId trackId, bool pixmapValid);
    void slotOverviewChanged(TrackId trackId);
    void slotTypeControlChanged();

  private:
    void drawLane(QPainter* pPainter,
            const QRectF& rect,
            double playedBeginX,
            double playedEndX,
            const TrackPointer& pTrack) const;
    void drawFade(QPainter* pPainter, double fadeBeginX, double fadeEndX) const;

    OverviewCache* const m_pCache;
    const parented_ptr<ControlProxy> m_pTypeControl;
    WaveformSignalColors m_signalColors;
    TrackPointer m_pFromTrack;
    TrackPointer m_pToTrack;
    double m_fadeBegin;
    double m_fadeEnd;
    double m_start;
};
