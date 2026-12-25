#pragma once

#include <QColor>
#include <QHash>

#include "library/tabledelegates/defaultdelegate.h"

class AutoDJProcessor;

/// Shows the position of a track in the Auto DJ queue and marks the tracks
/// that Auto DJ leaves with a custom transition.
class AutoDJPositionDelegate : public DefaultDelegate {
    Q_OBJECT
  public:
    AutoDJPositionDelegate(QTableView* pTableView, const AutoDJProcessor* pAutoDJProcessor);
    ~AutoDJPositionDelegate() override = default;

    void setCustomTransitionColor(const QColor& color);

    bool helpEvent(QHelpEvent* pEvent,
            QAbstractItemView* pView,
            const QStyleOptionViewItem& option,
            const QModelIndex& index) override;

  protected:
    void initStyleOption(QStyleOptionViewItem* pOption, const QModelIndex& index) const override;

  private slots:
    void slotQueueChanged();

  private:
    bool hasCustomTransition(int row) const;

    const AutoDJProcessor* const m_pAutoDJProcessor;
    QTableView* const m_pTableView;
    QColor m_customTransitionColor;
    // The rows painted since the last change, to not query the database
    // while scrolling.
    mutable QHash<int, bool> m_customTransitionByRow;
};
