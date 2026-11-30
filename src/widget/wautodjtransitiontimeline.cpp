#include "widget/wautodjtransitiontimeline.h"

#include <QMouseEvent>
#include <QPainter>

#include "control/controlproxy.h"
#include "library/overviewcache.h"
#include "moc_wautodjtransitiontimeline.cpp"
#include "track/track.h"
#include "util/painterscope.h"
#include "widget/autodjtransitionsnapping.h"

namespace {

// The overview of a whole track, scaled into its lane.
constexpr QSize kOverviewSize(1920, 128);
constexpr int kTextMargin = 4;
constexpr int kFadeAlpha = 80;
const QColor kLaneColor(32, 32, 32);
const QColor kNotPlayedColor(0, 0, 0, 160);
const QColor kTextColor(Qt::white);

Qt::CursorShape cursorShape(mixxx::AutoDJTransitionTimelineGeometry::Handle handle,
        bool dragging) {
    switch (handle) {
    case mixxx::AutoDJTransitionTimelineGeometry::Handle::Fade:
    case mixxx::AutoDJTransitionTimelineGeometry::Handle::ToTrack:
        return dragging ? Qt::ClosedHandCursor : Qt::OpenHandCursor;
    case mixxx::AutoDJTransitionTimelineGeometry::Handle::FadeBegin:
    case mixxx::AutoDJTransitionTimelineGeometry::Handle::FadeEnd:
        return Qt::SizeHorCursor;
    case mixxx::AutoDJTransitionTimelineGeometry::Handle::None:
        break;
    }
    return Qt::ArrowCursor;
}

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
    setMouseTracking(true);
    // Receive Escape to cancel a drag.
    setFocusPolicy(Qt::ClickFocus);
    setToolTip(tr("Drag the fade or its edges to move or resize it, and the lower "
                  "track to change where it starts.") +
            QChar('\n') +
            tr("Positions snap to the beats, hold Shift to move them freely."));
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
    const Geometry geometry = timelineGeometry();
    const QRectF fromLane = geometry.fromTrackLane();
    const QRectF toLane = geometry.toTrackLane();

    QPainter painter(this);
    // The from track stops at the fade end, the to track plays from its start.
    drawLane(&painter, fromLane, fromLane.left(), geometry.fromTrackX(m_fadeEnd), m_pFromTrack);
    drawLane(&painter, toLane, geometry.toTrackX(m_start), toLane.right(), m_pToTrack);
    drawFade(&painter, geometry.fromTrackX(m_fadeBegin), geometry.fromTrackX(m_fadeEnd));
}

void WAutoDJTransitionTimeline::mousePressEvent(QMouseEvent* pEvent) {
    if (pEvent->button() != Qt::LeftButton || !m_pFromTrack || !m_pToTrack) {
        return;
    }
    const Geometry::Handle handle = timelineGeometry().handleAt(pEvent->position());
    if (handle == Geometry::Handle::None) {
        return;
    }
    // Keep the view while dragging, even if the tracks no longer fit.
    m_drag = Drag{handle,
            pEvent->position().x(),
            fullRange(),
            m_fadeBegin,
            m_fadeEnd,
            m_start};
    updateCursor(pEvent->position());
    emit dragStarted();
}

void WAutoDJTransitionTimeline::mouseMoveEvent(QMouseEvent* pEvent) {
    if (!m_pFromTrack || !m_pToTrack) {
        return;
    }
    if (!m_drag) {
        updateCursor(pEvent->position());
        return;
    }
    const Geometry geometry = timelineGeometry();
    const double offset = geometry.fromTrackSecond(pEvent->position().x()) -
            geometry.fromTrackSecond(m_drag->pressX);
    const bool snap = !pEvent->modifiers().testFlag(Qt::ShiftModifier);
    const mixxx::BeatsPointer pFromTrackBeats = snap ? m_pFromTrack->getBeats() : nullptr;
    const mixxx::BeatsPointer pToTrackBeats = snap ? m_pToTrack->getBeats() : nullptr;
    using namespace mixxx::autodjtransitionsnapping;
    switch (m_drag->handle) {
    case Geometry::Handle::Fade:
        emit fadeMoved(snapToBeat(pFromTrackBeats, m_drag->fadeBegin + offset));
        break;
    case Geometry::Handle::FadeBegin:
        emit fadeBeginMoved(snapToBeat(pFromTrackBeats, m_drag->fadeBegin + offset));
        break;
    case Geometry::Handle::FadeEnd:
        emit fadeEndMoved(snapToBeat(pFromTrackBeats, m_drag->fadeEnd + offset));
        break;
    case Geometry::Handle::ToTrack:
        emit toTrackMoved(snapStartToBeats(pFromTrackBeats,
                pToTrackBeats,
                m_drag->fadeBegin,
                m_drag->start - offset));
        break;
    case Geometry::Handle::None:
        break;
    }
}

void WAutoDJTransitionTimeline::mouseReleaseEvent(QMouseEvent* pEvent) {
    if (pEvent->button() != Qt::LeftButton || !m_drag) {
        return;
    }
    m_drag.reset();
    emit dragFinished();
    update();
    if (m_pFromTrack && m_pToTrack) {
        updateCursor(pEvent->position());
    }
}

void WAutoDJTransitionTimeline::keyPressEvent(QKeyEvent* pEvent) {
    if (m_drag && pEvent->key() == Qt::Key_Escape) {
        m_drag.reset();
        emit dragCanceled();
        update();
        unsetCursor();
        return;
    }
    QWidget::keyPressEvent(pEvent);
}

mixxx::AutoDJTransitionTimelineGeometry::Range WAutoDJTransitionTimeline::fullRange() const {
    return Geometry::fullRange(
            m_pFromTrack->getDuration(), m_pToTrack->getDuration(), m_fadeBegin, m_start);
}

mixxx::AutoDJTransitionTimelineGeometry WAutoDJTransitionTimeline::timelineGeometry() const {
    const Geometry::Range visibleRange =
            m_drag ? m_drag->visibleRange : fullRange();
    // One pixel less, so that lines at both ends are visible.
    return Geometry(m_pFromTrack->getDuration(),
            m_pToTrack->getDuration(),
            m_fadeBegin,
            m_fadeEnd,
            m_start,
            visibleRange,
            QSizeF(width() - 1, height()));
}

void WAutoDJTransitionTimeline::updateCursor(const QPointF& point) {
    if (m_drag) {
        setCursor(cursorShape(m_drag->handle, true));
    } else {
        setCursor(cursorShape(timelineGeometry().handleAt(point), false));
    }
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
