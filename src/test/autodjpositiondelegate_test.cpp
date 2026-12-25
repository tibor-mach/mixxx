#include "library/autodj/autodjpositiondelegate.h"

#include <gtest/gtest.h>

#include <QImage>
#include <QTableView>

#include "test/autodjprocessortest.h"

class AutoDJPositionDelegateTest : public AutoDJTrackPairTest {
};

TEST_F(AutoDJPositionDelegateTest, MarkCustomTransitions) {
    PlaylistTableModel* pAutoDJTableModel = pProcessor->getTableModel();
    queueTracks({pFirstTrack, pSecondTrack});

    QTableView view;
    view.setModel(pAutoDJTableModel);
    view.setItemDelegate(new AutoDJPositionDelegate(&view, pProcessor.data()));
    const int positionColumn =
            pAutoDJTableModel->fieldIndex(ColumnCache::COLUMN_PLAYLISTTRACKSTABLE_POSITION);
    const auto grabCell = [&view, positionColumn](int row) {
        return view.viewport()
                ->grab(view.visualRect(view.model()->index(row, positionColumn)))
                .toImage();
    };
    const QImage firstUnmarked = grabCell(0);
    const QImage secondUnmarked = grabCell(1);

    // The marks follow changes of the transitions and of the queue.
    saveCustomTransition(pFirstTrack, pSecondTrack, 60, 80, 30);
    EXPECT_NE(firstUnmarked, grabCell(0));
    EXPECT_EQ(secondUnmarked, grabCell(1));
    pAutoDJTableModel->moveTrack(pAutoDJTableModel->index(1, 0), pAutoDJTableModel->index(0, 0));
    EXPECT_EQ(firstUnmarked, grabCell(0));
}
