#include "widget/wautodjtransitiontimeline.h"

#include <QPainter>

#include "control/controlproxy.h"
#include "library/overviewcache.h"
#include "moc_wautodjtransitiontimeline.cpp"
#include "track/track.h"
#include "util/painterscope.h"
#include "widget/autodjtransitiontimelinegeometry.h"

namespace {

// The overview of a whole track, scaled into its lane.
constexpr QSize kOverviewSize(1920, 128);
constexpr int kLaneSpacing = 4;
constexpr int kTextMargin = 4;
constexpr int kFadeAlpha = 80;
const QColor kLaneColor(32, 32, 32);
const QColor kNotPlayedColor(0, 0, 0, 160);
const QColor kTextColor(Qt::white);

} // namespace

WAutoDJTransitionTimeline::WAutoDJTransitionTimeline(QWidget* pParent)
        : QWidget(pParent),
          m_pCache(OverviewCache::instance()),
          m_pTypeControl(make_parented<ControlProxy>(
                  QStringLiteral("[Waveform]"),
                  QStringLiteral("WaveformOverviewType"),
                  this)),
          m_fadeBegin(0.0),
          m_fadeEnd(0.0),
          m_start(0.0) {
    connect(m_pCache,
            &OverviewCache::overviewReady,
            this,
            &WAutoDJTransitionTimeline::slotOverviewReady);
    connect(m_pCache,
            &OverviewCache::overviewChanged,
            this,
            &WAutoDJTransitionTimeline::slotOverviewChanged);
    m_pTypeControl->connectValueChanged(this, &WAutoDJTransitionTimeline::slotTypeControlChanged);
}

void WAutoDJTransitionTimeline::setSignalColors(const WaveformSignalColors& signalColors) {
    m_signalColors = signalColors;
    update();
}

void WAutoDJTransitionTimeline::setTransition(const TrackPointer& pFromTrack,
        const TrackPointer& pToTrack,
        double fadeBegin,
        double fadeEnd,
        double start) {
    m_pFromTrack = pFromTrack;
    m_pToTrack = pToTrack;
    m_fadeBegin = fadeBegin;
    m_fadeEnd = fadeEnd;
    m_start = start;
    update();
}

void WAutoDJTransitionTimeline::clearTransition() {
    setTransition(TrackPointer(), TrackPointer(), 0.0, 0.0, 0.0);
}

void WAutoDJTransitionTimeline::slotOverviewReady(
        const QObject* pRequester, TrackId, bool pixmapValid) {
    if (pRequester == this && pixmapValid) {
        update();
    }
}

void WAutoDJTransitionTimeline::slotOverviewChanged(TrackId trackId) {
    if ((m_pFromTrack && m_pFromTrack->getId() == trackId) ||
            (m_pToTrack && m_pToTrack->getId() == trackId)) {
        update();
    }
}

void WAutoDJTransitionTimeline::slotTypeControlChanged() {
    update();
}

void WAutoDJTransitionTimeline::paintEvent(QPaintEvent*) {
    if (!m_pFromTrack || !m_pToTrack) {
        return;
    }
    const double fromTrackDuration = m_pFromTrack->getDuration();
    const double toTrackDuration = m_pToTrack->getDuration();
    // One pixel less, so that lines at both ends are visible.
    const mixxx::AutoDJTransitionTimelineGeometry geometry(
            fromTrackDuration, toTrackDuration, m_fadeBegin, m_start, width() - 1);
    const double laneHeight = (height() - kLaneSpacing) / 2.0;
    const QRectF fromLane(QPointF(geometry.fromTrackX(0.0), 0.0),
            QPointF(geometry.fromTrackX(fromTrackDuration), laneHeight));
    const QRectF toLane(QPointF(geometry.toTrackX(0.0), height() - laneHeight),
            QPointF(geometry.toTrackX(toTrackDuration), height()));

    QPainter painter(this);
    // The from track stops at the fade end, the to track plays from its start.
    drawLane(&painter, fromLane, fromLane.left(), geometry.fromTrackX(m_fadeEnd), m_pFromTrack);
    drawLane(&painter, toLane, geometry.toTrackX(m_start), toLane.right(), m_pToTrack);
    drawFade(&painter, geometry.fromTrackX(m_fadeBegin), geometry.fromTrackX(m_fadeEnd));
}

void WAutoDJTransitionTimeline::drawLane(QPainter* pPainter,
        const QRectF& rect,
        double playedBeginX,
        double playedEndX,
        const TrackPointer& pTrack) const {
    PainterScope painterScope(pPainter);
    pPainter->fillRect(rect, kLaneColor);

    const auto type = static_cast<mixxx::OverviewType>(static_cast<int>(m_pTypeControl->get()));
    QPixmap pixmap = m_pCache->requestCachedOverview(type, pTrack->getId(), this, kOverviewSize);
    if (pixmap.isNull()) {
        pixmap = m_pCache->requestUncachedOverview(
                type, m_signalColors, pTrack->getId(), this, kOverviewSize);
    }
    if (!pixmap.isNull()) {
        pPainter->setRenderHint(QPainter::SmoothPixmapTransform);
        pPainter->drawPixmap(rect, pixmap, pixmap.rect());
    }

    pPainter->fillRect(QRectF(rect.topLeft(), QPointF(playedBeginX, rect.bottom())),
            kNotPlayedColor);
    pPainter->fillRect(QRectF(QPointF(playedEndX, rect.top()), rect.bottomRight()),
            kNotPlayedColor);

    const QRectF textRect = rect.intersected(QRectF(this->rect()))
                                    .adjusted(kTextMargin, 0, -kTextMargin, 0);
    pPainter->setPen(kTextColor);
    pPainter->drawText(textRect,
            Qt::AlignLeft | Qt::AlignTop,
            fontMetrics().elidedText(pTrack->getInfo(),
                    Qt::ElideRight,
                    static_cast<int>(textRect.width())));
    if (pixmap.isNull()) {
        pPainter->drawText(textRect,
                Qt::AlignCenter | Qt::TextWordWrap,
                tr("Waveform not loaded yet. It appears once the track is "
                   "analyzed, e.g. when it is loaded to a deck."));
    }
}

void WAutoDJTransitionTimeline::drawFade(
        QPainter* pPainter, double fadeBeginX, double fadeEndX) const {
    PainterScope painterScope(pPainter);
    QColor color = palette().color(QPalette::Highlight);
    pPainter->setPen(color);
    pPainter->drawLine(QLineF(fadeBeginX, 0.0, fadeBeginX, height()));
    pPainter->drawLine(QLineF(fadeEndX, 0.0, fadeEndX, height()));
    color.setAlpha(kFadeAlpha);
    pPainter->fillRect(QRectF(QPointF(fadeBeginX, 0.0), QPointF(fadeEndX, height())), color);
}
