#include "library/autodj/autodjpositiondelegate.h"

#include <QHelpEvent>
#include <QPainter>
#include <QToolTip>

#include "library/autodj/autodjprocessor.h"
#include "moc_autodjpositiondelegate.cpp"

namespace {

constexpr int kMarkerHeight = 3;
// The color of the transition on the waveforms of the official skins.
const QColor kMarkerColor(255, 208, 0);

} // namespace

AutoDJPositionDelegate::AutoDJPositionDelegate(
        QTableView* pTableView, const AutoDJProcessor* pAutoDJProcessor)
        : DefaultDelegate(pTableView),
          m_pAutoDJProcessor(pAutoDJProcessor),
          m_pTableView(pTableView) {
    // Auto DJ recalculates the queue duration whenever the queue or a custom
    // transition changes.
    connect(m_pAutoDJProcessor,
            &AutoDJProcessor::queueDurationChanged,
            this,
            &AutoDJPositionDelegate::slotQueueChanged);
}

void AutoDJPositionDelegate::paint(
        QPainter* pPainter,
        const QStyleOptionViewItem& option,
        const QModelIndex& index) const {
    DefaultDelegate::paint(pPainter, option, index);
    if (hasCustomTransition(index.row())) {
        // At the border to the next track.
        QRect markerRect = option.rect;
        markerRect.setTop(markerRect.bottom() + 1 - kMarkerHeight);
        pPainter->fillRect(markerRect, kMarkerColor);
    }
}

bool AutoDJPositionDelegate::helpEvent(QHelpEvent* pEvent,
        QAbstractItemView* pView,
        const QStyleOptionViewItem& option,
        const QModelIndex& index) {
    if (pEvent->type() == QEvent::ToolTip && index.isValid() &&
            hasCustomTransition(index.row())) {
        QToolTip::showText(pEvent->globalPos(),
                tr("Custom transition to the next track"),
                pView);
        return true;
    }
    return DefaultDelegate::helpEvent(pEvent, pView, option, index);
}

void AutoDJPositionDelegate::slotQueueChanged() {
    m_customTransitionByRow.clear();
    m_pTableView->viewport()->update();
}

bool AutoDJPositionDelegate::hasCustomTransition(int row) const {
    auto it = m_customTransitionByRow.constFind(row);
    if (it == m_customTransitionByRow.constEnd()) {
        it = m_customTransitionByRow.insert(
                row, m_pAutoDJProcessor->hasCustomTransitionToNextTrack(row));
    }
    return it.value();
}
