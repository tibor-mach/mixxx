#include "library/autodj/autodjpositiondelegate.h"

#include <QHelpEvent>
#include <QToolTip>

#include "library/autodj/autodjprocessor.h"
#include "library/autodj/customtransitionicon.h"
#include "moc_autodjpositiondelegate.cpp"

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

void AutoDJPositionDelegate::setCustomTransitionColor(const QColor& color) {
    m_customTransitionColor = color;
    m_pTableView->viewport()->update();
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

void AutoDJPositionDelegate::initStyleOption(
        QStyleOptionViewItem* pOption, const QModelIndex& index) const {
    DefaultDelegate::initStyleOption(pOption, index);
    if (hasCustomTransition(index.row())) {
        setCustomTransitionIcon(pOption, true, m_customTransitionColor);
    }
}

void AutoDJPositionDelegate::slotQueueChanged() {
    m_customTransitionByRow.clear();
    m_pTableView->viewport()->update();
}

bool AutoDJPositionDelegate::hasCustomTransition(int row) const {
    const auto it = m_customTransitionByRow.constFind(row);
    if (it != m_customTransitionByRow.constEnd()) {
        return it.value();
    }
    const bool isCustom = m_pAutoDJProcessor->hasCustomTransitionToNextTrack(row);
    m_customTransitionByRow.insert(row, isCustom);
    return isCustom;
}
