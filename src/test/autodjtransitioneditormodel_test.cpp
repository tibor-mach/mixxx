#include "library/autodj/autodjtransitioneditormodel.h"

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <QPersistentModelIndex>
#include <QSignalSpy>

#include "test/autodjprocessortest.h"
#include "util/fpclassify.h"

class AutoDJTransitionEditorModelTest : public AutoDJTrackPairTest {
  protected:
    AutoDJTransitionEditorModelTest()
            : model(nullptr, pProcessor.data(), trackCollectionManager()) {
    }

    QVariant dataAt(int row, int role) const {
        return model.data(model.index(row), role);
    }

    bool setDataAt(int row, int role, double second) {
        return model.setData(model.index(row), second, role);
    }

    void expectTransitionAt(int row,
            double fadeBeginSecond,
            double fadeEndSecond,
            double startSecond) {
        EXPECT_DOUBLE_EQ(fadeBeginSecond,
                dataAt(row, AutoDJTransitionEditorModel::FadeBeginSecondRole).toDouble());
        EXPECT_DOUBLE_EQ(fadeEndSecond,
                dataAt(row, AutoDJTransitionEditorModel::FadeEndSecondRole).toDouble());
        EXPECT_DOUBLE_EQ(startSecond,
                dataAt(row, AutoDJTransitionEditorModel::StartSecondRole).toDouble());
    }

    AutoDJTransitionEditorModel model;
};

TEST_F(AutoDJTransitionEditorModelTest, QueuePairs) {
    EXPECT_EQ(0, model.rowCount());

    queueTracks({pFirstTrack, pSecondTrack, pFirstTrack});
    ASSERT_EQ(2, model.rowCount());
    EXPECT_EQ(pFirstTrack,
            dataAt(0, AutoDJTransitionEditorModel::FromTrackRole)
                    .value<TrackPointer>());
    EXPECT_EQ(pSecondTrack,
            dataAt(0, AutoDJTransitionEditorModel::ToTrackRole)
                    .value<TrackPointer>());
    EXPECT_EQ(pSecondTrack,
            dataAt(1, AutoDJTransitionEditorModel::FromTrackRole)
                    .value<TrackPointer>());
    EXPECT_EQ(pFirstTrack,
            dataAt(1, AutoDJTransitionEditorModel::ToTrackRole)
                    .value<TrackPointer>());
    EXPECT_FALSE(dataAt(0, AutoDJTransitionEditorModel::IsCurrentRole).toBool());
    EXPECT_FALSE(dataAt(0, AutoDJTransitionEditorModel::IsCustomRole).toBool());
    // The automatic transition fades during the last 10 seconds.
    expectTransitionAt(0, 90, 100, 0);
}

TEST_F(AutoDJTransitionEditorModelTest, QueueChangesKeepUnchangedRows) {
    PlaylistTableModel* pAutoDJTableModel = pProcessor->getTableModel();
    queueTracks({pFirstTrack, pSecondTrack});
    ASSERT_EQ(1, model.rowCount());
    const QPersistentModelIndex firstPair(model.index(0));

    QSignalSpy resetSpy(&model, &QAbstractItemModel::modelReset);
    queueTracks({pFirstTrack});
    ASSERT_EQ(2, model.rowCount());
    EXPECT_EQ(0, firstPair.row());
    const QPersistentModelIndex secondPair(model.index(1));

    pAutoDJTableModel->removeTrack(pAutoDJTableModel->index(0, 0));
    ASSERT_EQ(1, model.rowCount());
    EXPECT_FALSE(firstPair.isValid());
    EXPECT_EQ(0, secondPair.row());
    EXPECT_EQ(pSecondTrack,
            dataAt(0, AutoDJTransitionEditorModel::FromTrackRole)
                    .value<TrackPointer>());

    // Moving the top track to the end replaces all rows.
    queueTracks({pSecondTrack});
    pAutoDJTableModel->moveTrack(pAutoDJTableModel->index(0, 0), pAutoDJTableModel->index(2, 0));
    ASSERT_EQ(2, model.rowCount());
    EXPECT_EQ(pFirstTrack,
            dataAt(0, AutoDJTransitionEditorModel::FromTrackRole)
                    .value<TrackPointer>());
    EXPECT_EQ(pSecondTrack,
            dataAt(1, AutoDJTransitionEditorModel::ToTrackRole)
                    .value<TrackPointer>());
    EXPECT_TRUE(resetSpy.isEmpty());
}

TEST_F(AutoDJTransitionEditorModelTest, CurrentPair) {
    saveCustomTransition(pFirstTrack, pSecondTrack, 60, 80, 30);

    enableAutoDJAndLoadNextTrack(pFirstTrack, pSecondTrack);
    // The loaded to track still waits at the top of the queue.
    queueTracks({pFirstTrack});
    ASSERT_EQ(2, model.rowCount());
    EXPECT_EQ(pFirstTrack,
            dataAt(0, AutoDJTransitionEditorModel::FromTrackRole)
                    .value<TrackPointer>());
    EXPECT_EQ(pSecondTrack,
            dataAt(0, AutoDJTransitionEditorModel::ToTrackRole)
                    .value<TrackPointer>());
    EXPECT_TRUE(dataAt(0, AutoDJTransitionEditorModel::IsCurrentRole).toBool());
    EXPECT_EQ(pSecondTrack,
            dataAt(1, AutoDJTransitionEditorModel::FromTrackRole)
                    .value<TrackPointer>());
    EXPECT_EQ(pFirstTrack,
            dataAt(1, AutoDJTransitionEditorModel::ToTrackRole)
                    .value<TrackPointer>());
    EXPECT_FALSE(dataAt(1, AutoDJTransitionEditorModel::IsCurrentRole).toBool());

    // An edit of the current pair applies at once.
    EXPECT_DOUBLE_EQ(0.3, deck2.playposition.get());
    ASSERT_TRUE(setDataAt(0, AutoDJTransitionEditorModel::StartSecondRole, 40));
    EXPECT_DOUBLE_EQ(0.4, deck2.playposition.get());

    // After the fade, the next pair becomes current when its to track is
    // loaded.
    EXPECT_CALL(*pProcessor, emitAutoDJStateChanged(AutoDJProcessor::ADJ_LEFT_FADING));
    deck1.playposition.set(0.6);
    deck1.playposition.set(0.8);
    deck1.playposition.set(0.81);
    EXPECT_CALL(*pProcessor, emitAutoDJStateChanged(AutoDJProcessor::ADJ_IDLE));
    EXPECT_CALL(*pProcessor, emitLoadTrackToPlayer(_, QString("[Channel1]"), false));
    deck2.playposition.set(0.5);
    EXPECT_EQ(0, model.rowCount());
    deck1.slotLoadTrack(pFirstTrack,
#ifdef __STEM__
            mixxx::StemChannelSelection(),
#endif
            false);
    deck1.fakeTrackLoadedEvent(pFirstTrack);
    ASSERT_EQ(1, model.rowCount());
    EXPECT_EQ(pSecondTrack,
            dataAt(0, AutoDJTransitionEditorModel::FromTrackRole)
                    .value<TrackPointer>());
    EXPECT_TRUE(dataAt(0, AutoDJTransitionEditorModel::IsCurrentRole).toBool());
}

TEST_F(AutoDJTransitionEditorModelTest, SetPositions) {
    queueTracks({pFirstTrack, pSecondTrack});

    QSignalSpy dataChangedSpy(&model, &QAbstractItemModel::dataChanged);
    // Moving the fade keeps its length.
    ASSERT_TRUE(setDataAt(0, AutoDJTransitionEditorModel::FadeBeginSecondRole, 60));
    EXPECT_FALSE(dataChangedSpy.isEmpty());
    EXPECT_TRUE(dataAt(0, AutoDJTransitionEditorModel::IsCustomRole).toBool());
    expectTransitionAt(0, 60, 70, 0);
    ASSERT_TRUE(setDataAt(0, AutoDJTransitionEditorModel::FadeLengthSecondRole, 20));
    EXPECT_DOUBLE_EQ(20, dataAt(0, AutoDJTransitionEditorModel::FadeLengthSecondRole).toDouble());
    ASSERT_TRUE(setDataAt(0, AutoDJTransitionEditorModel::StartSecondRole, 30));
    expectTransitionAt(0, 60, 80, 30);

    expectStoredTransition(pFirstTrack, pSecondTrack, 60, 80, 30);
    EXPECT_NEAR(130.0, pProcessor->getQueueDuration().toDoubleSeconds(), 1e-6);

    EXPECT_FALSE(model.setData(model.index(0),
            QStringLiteral("soon"),
            AutoDJTransitionEditorModel::FadeBeginSecondRole));
    EXPECT_FALSE(setDataAt(0, AutoDJTransitionEditorModel::FadeBeginSecondRole, util_double_nan()));
    EXPECT_FALSE(setDataAt(0, AutoDJTransitionEditorModel::IsCustomRole, 1));
    EXPECT_FALSE(setDataAt(1, AutoDJTransitionEditorModel::FadeBeginSecondRole, 60));
    expectTransitionAt(0, 60, 80, 30);
}

TEST_F(AutoDJTransitionEditorModelTest, ClampPositions) {
    saveCustomTransition(pFirstTrack, pSecondTrack, 60, 80, 30);
    queueTracks({pFirstTrack, pSecondTrack});

    // The second track must keep playing for 0.2 seconds after the fade.
    ASSERT_TRUE(setDataAt(0, AutoDJTransitionEditorModel::StartSecondRole, 1000));
    expectTransitionAt(0, 60, 80, 79.8);
    ASSERT_TRUE(setDataAt(0, AutoDJTransitionEditorModel::FadeEndSecondRole, 1000));
    expectTransitionAt(0, 60, 80, 79.8);
    ASSERT_TRUE(setDataAt(0, AutoDJTransitionEditorModel::FadeLengthSecondRole, 1000));
    expectTransitionAt(0, 60, 80, 79.8);
    // The fade moves within the first track.
    ASSERT_TRUE(setDataAt(0, AutoDJTransitionEditorModel::FadeBeginSecondRole, -5));
    expectTransitionAt(0, 0, 20, 79.8);
    ASSERT_TRUE(setDataAt(0, AutoDJTransitionEditorModel::FadeBeginSecondRole, 1000));
    expectTransitionAt(0, 80, 100, 79.8);
    ASSERT_TRUE(setDataAt(0, AutoDJTransitionEditorModel::FadeLengthSecondRole, -5));
    expectTransitionAt(0, 80, 80, 79.8);

    ASSERT_TRUE(setDataAt(0, AutoDJTransitionEditorModel::StartSecondRole, -5));
    ASSERT_TRUE(setDataAt(0, AutoDJTransitionEditorModel::FadeLengthSecondRole, 1000));
    expectTransitionAt(0, 80, 100, 0);
    ASSERT_TRUE(setDataAt(0, AutoDJTransitionEditorModel::FadeBeginSecondRole, -5));
    ASSERT_TRUE(setDataAt(0, AutoDJTransitionEditorModel::FadeLengthSecondRole, 1000));
    expectTransitionAt(0, 0, 99.8, 0);
    ASSERT_TRUE(setDataAt(0, AutoDJTransitionEditorModel::FadeLengthSecondRole, 40));
    ASSERT_TRUE(setDataAt(0, AutoDJTransitionEditorModel::FadeBeginSecondRole, 1000));
    expectTransitionAt(0, 60, 100, 0);
    // Auto DJ applies the transitions at the limits.
    EXPECT_TRUE(dataAt(0, AutoDJTransitionEditorModel::IsCustomRole).toBool());
    EXPECT_NEAR(160.0, pProcessor->getQueueDuration().toDoubleSeconds(), 1e-6);
    ASSERT_TRUE(setDataAt(0, AutoDJTransitionEditorModel::FadeLengthSecondRole, 20));
    ASSERT_TRUE(setDataAt(0, AutoDJTransitionEditorModel::FadeBeginSecondRole, 1000));
    ASSERT_TRUE(setDataAt(0, AutoDJTransitionEditorModel::StartSecondRole, 1000));
    expectTransitionAt(0, 80, 100, 79.8);
    EXPECT_NEAR(100.2, pProcessor->getQueueDuration().toDoubleSeconds(), 1e-6);
}

TEST_F(AutoDJTransitionEditorModelTest, ClampAutomaticPause) {
    queueTracks({pFirstTrack, pSecondTrack});

    // A negative transition time pauses by starting the second track before
    // its beginning, which a custom transition cannot.
    pProcessor->setTransitionTime(-5);
    expectTransitionAt(0, 100, 100, -5);
    ASSERT_TRUE(setDataAt(0, AutoDJTransitionEditorModel::FadeBeginSecondRole, 90));
    expectTransitionAt(0, 90, 90, 0);
}

TEST_F(AutoDJTransitionEditorModelTest, IgnoreUnfitCustomTransition) {
    // The second track would end during the fade.
    saveCustomTransition(pFirstTrack, pSecondTrack, 60, 80, 90);
    queueTracks({pFirstTrack, pSecondTrack});

    EXPECT_FALSE(dataAt(0, AutoDJTransitionEditorModel::IsCustomRole).toBool());
    EXPECT_TRUE(dataAt(0, AutoDJTransitionEditorModel::IsIgnoredRole).toBool());
    expectTransitionAt(0, 90, 100, 0);
    // An edit starts from the automatic transition.
    ASSERT_TRUE(setDataAt(0, AutoDJTransitionEditorModel::StartSecondRole, 30));
    EXPECT_TRUE(dataAt(0, AutoDJTransitionEditorModel::IsCustomRole).toBool());
    EXPECT_FALSE(dataAt(0, AutoDJTransitionEditorModel::IsIgnoredRole).toBool());
    expectTransitionAt(0, 90, 100, 30);
}

TEST_F(AutoDJTransitionEditorModelTest, ResetToAutomatic) {
    saveCustomTransition(pFirstTrack, pSecondTrack, 60, 80, 30);
    queueTracks({pFirstTrack, pSecondTrack});
    EXPECT_TRUE(dataAt(0, AutoDJTransitionEditorModel::IsCustomRole).toBool());

    EXPECT_FALSE(model.resetToAutomatic(1));
    ASSERT_TRUE(model.resetToAutomatic(0));
    EXPECT_FALSE(dataAt(0, AutoDJTransitionEditorModel::IsCustomRole).toBool());
    expectTransitionAt(0, 90, 100, 0);
    EXPECT_EQ(std::nullopt, storedTransition(pFirstTrack, pSecondTrack));
}

TEST_F(AutoDJTransitionEditorModelTest, SetFadeBeginKeepingEnd) {
    saveCustomTransition(pFirstTrack, pSecondTrack, 60, 80, 30);
    queueTracks({pFirstTrack, pSecondTrack});

    // The second track keeps playing from 30 s before the fade begin.
    ASSERT_TRUE(setDataAt(0, AutoDJTransitionEditorModel::FadeBeginKeepingEndSecondRole, 50));
    expectTransitionAt(0, 50, 80, 20);
    EXPECT_DOUBLE_EQ(50,
            dataAt(0, AutoDJTransitionEditorModel::FadeBeginKeepingEndSecondRole).toDouble());
    ASSERT_TRUE(setDataAt(0, AutoDJTransitionEditorModel::FadeBeginKeepingEndSecondRole, 70));
    expectTransitionAt(0, 70, 80, 40);
    // The fade begins neither before the second track nor after its end.
    ASSERT_TRUE(setDataAt(0, AutoDJTransitionEditorModel::FadeBeginKeepingEndSecondRole, 0));
    expectTransitionAt(0, 30, 80, 0);
    ASSERT_TRUE(setDataAt(0, AutoDJTransitionEditorModel::FadeBeginKeepingEndSecondRole, 1000));
    expectTransitionAt(0, 80, 80, 50);
}

TEST_F(AutoDJTransitionEditorModelTest, DeferSaving) {
    queueTracks({pFirstTrack, pSecondTrack});

    // The row shows the edits, which are neither stored nor used by Auto DJ.
    const double queueDuration = pProcessor->getQueueDuration().toDoubleSeconds();
    model.deferSaving();
    QSignalSpy dataChangedSpy(&model, &QAbstractItemModel::dataChanged);
    ASSERT_TRUE(setDataAt(0, AutoDJTransitionEditorModel::FadeBeginSecondRole, 50));
    ASSERT_TRUE(setDataAt(0, AutoDJTransitionEditorModel::StartSecondRole, 40));
    EXPECT_EQ(2, dataChangedSpy.count());
    expectTransitionAt(0, 50, 60, 40);
    EXPECT_TRUE(dataAt(0, AutoDJTransitionEditorModel::IsCustomRole).toBool());
    EXPECT_EQ(std::nullopt, storedTransition(pFirstTrack, pSecondTrack));
    EXPECT_NEAR(queueDuration, pProcessor->getQueueDuration().toDoubleSeconds(), 1e-6);

    EXPECT_TRUE(model.submit());
    expectStoredTransition(pFirstTrack, pSecondTrack, 50, 60, 40);
    EXPECT_NEAR(110.0, pProcessor->getQueueDuration().toDoubleSeconds(), 1e-6);
    // Afterwards, edits are stored at once again.
    ASSERT_TRUE(setDataAt(0, AutoDJTransitionEditorModel::StartSecondRole, 30));
    expectStoredTransition(pFirstTrack, pSecondTrack, 50, 60, 30);

    model.deferSaving();
    ASSERT_TRUE(setDataAt(0, AutoDJTransitionEditorModel::StartSecondRole, 10));
    expectTransitionAt(0, 50, 60, 10);
    dataChangedSpy.clear();
    model.revert();
    EXPECT_FALSE(dataChangedSpy.isEmpty());
    expectTransitionAt(0, 50, 60, 30);
    expectStoredTransition(pFirstTrack, pSecondTrack, 50, 60, 30);
    EXPECT_TRUE(model.submit());
    expectStoredTransition(pFirstTrack, pSecondTrack, 50, 60, 30);
}

TEST_F(AutoDJTransitionEditorModelTest, UndoRedo) {
    queueTracks({pFirstTrack, pSecondTrack});
    model.undo();
    model.redo();
    expectTransitionAt(0, 90, 100, 0);

    // An edit, a drag and a reset.
    ASSERT_TRUE(setDataAt(0, AutoDJTransitionEditorModel::FadeBeginSecondRole, 50));
    model.deferSaving();
    ASSERT_TRUE(setDataAt(0, AutoDJTransitionEditorModel::StartSecondRole, 20));
    ASSERT_TRUE(setDataAt(0, AutoDJTransitionEditorModel::StartSecondRole, 30));
    // The drag must not end up on another transition.
    model.undo();
    expectTransitionAt(0, 50, 60, 30);
    ASSERT_TRUE(model.submit());
    ASSERT_TRUE(model.resetToAutomatic(0));
    EXPECT_EQ(3, model.undoStack()->count());

    QSignalSpy restoredSpy(&model, &AutoDJTransitionEditorModel::transitionRestored);
    model.undo();
    expectTransitionAt(0, 50, 60, 30);
    ASSERT_EQ(1, restoredSpy.count());
    EXPECT_EQ(pFirstTrack, restoredSpy.at(0).at(0).value<TrackPointer>());
    EXPECT_EQ(pSecondTrack, restoredSpy.at(0).at(1).value<TrackPointer>());
    model.undo();
    expectTransitionAt(0, 50, 60, 0);
    model.undo();
    EXPECT_FALSE(dataAt(0, AutoDJTransitionEditorModel::IsCustomRole).toBool());
    expectTransitionAt(0, 90, 100, 0);
    EXPECT_FALSE(model.undoStack()->canUndo());

    model.redo();
    model.redo();
    expectTransitionAt(0, 50, 60, 30);
    model.redo();
    EXPECT_FALSE(dataAt(0, AutoDJTransitionEditorModel::IsCustomRole).toBool());
    EXPECT_FALSE(model.undoStack()->canRedo());

    // A new change replaces those that were undone.
    model.undo();
    model.undo();
    ASSERT_TRUE(setDataAt(0, AutoDJTransitionEditorModel::StartSecondRole, 10));
    EXPECT_FALSE(model.undoStack()->canRedo());
    model.undo();
    expectTransitionAt(0, 50, 60, 0);
}

TEST_F(AutoDJTransitionEditorModelTest, UndoSpinBoxStepsTogether) {
    saveCustomTransition(pFirstTrack, pSecondTrack, 60, 80, 30);
    saveCustomTransition(pSecondTrack, pFirstTrack, 60, 80, 30);
    queueTracks({pFirstTrack, pSecondTrack, pFirstTrack});

    ASSERT_TRUE(setDataAt(0, AutoDJTransitionEditorModel::StartSecondRole, 31));
    ASSERT_TRUE(setDataAt(0, AutoDJTransitionEditorModel::StartSecondRole, 32));
    ASSERT_TRUE(setDataAt(0, AutoDJTransitionEditorModel::StartSecondRole, 33));
    EXPECT_EQ(1, model.undoStack()->count());
    // Neither those of another position nor those of another pair.
    ASSERT_TRUE(setDataAt(0, AutoDJTransitionEditorModel::FadeBeginSecondRole, 50));
    ASSERT_TRUE(setDataAt(1, AutoDJTransitionEditorModel::FadeBeginSecondRole, 50));
    EXPECT_EQ(3, model.undoStack()->count());
    // An edit without an effect leaves nothing to undo.
    ASSERT_TRUE(setDataAt(1, AutoDJTransitionEditorModel::FadeBeginSecondRole, 50));
    EXPECT_EQ(3, model.undoStack()->count());
    ASSERT_TRUE(setDataAt(1, AutoDJTransitionEditorModel::FadeBeginSecondRole, 60));
    EXPECT_EQ(2, model.undoStack()->count());

    model.undo();
    expectTransitionAt(0, 60, 80, 33);
    model.undo();
    expectTransitionAt(0, 60, 80, 30);
    model.redo();
    expectTransitionAt(0, 60, 80, 33);
}

TEST_F(AutoDJTransitionEditorModelTest, UndoRestoresIgnoredTransition) {
    // The second track would end during the fade.
    saveCustomTransition(pFirstTrack, pSecondTrack, 60, 80, 90);
    model.setSource(AutoDJTransitionEditorModel::Source::Saved);

    ASSERT_TRUE(model.resetToAutomatic(0));
    EXPECT_EQ(0, model.rowCount());
    model.undo();
    ASSERT_EQ(1, model.rowCount());
    EXPECT_TRUE(dataAt(0, AutoDJTransitionEditorModel::IsIgnoredRole).toBool());
}

TEST_F(AutoDJTransitionEditorModelTest, UndoSkipsPurgedTracks) {
    pFirstTrack->setArtist(QStringLiteral("A"));
    pSecondTrack->setArtist(QStringLiteral("B"));
    saveCustomTransition(pFirstTrack, pFirstTrack, 50, 70, 10);
    saveCustomTransition(pFirstTrack, pSecondTrack, 60, 80, 20);
    model.setSource(AutoDJTransitionEditorModel::Source::Saved);
    ASSERT_EQ(2, model.rowCount());
    ASSERT_TRUE(setDataAt(0, AutoDJTransitionEditorModel::StartSecondRole, 15));
    ASSERT_TRUE(setDataAt(1, AutoDJTransitionEditorModel::StartSecondRole, 25));
    ASSERT_TRUE(model.resetToAutomatic(1));

    trackCollectionManager()->purgeTracks({TrackRef::fromFilePath(
            pSecondTrack->getLocation(), pSecondTrack->getId())});
    model.undo();
    ASSERT_EQ(1, internalCollection()->getAutoDJTransitionDAO().getTransitions().size());
    expectTransitionAt(0, 50, 70, 10);
    EXPECT_FALSE(model.undoStack()->canUndo());
    EXPECT_EQ(1, model.undoStack()->count());
}

TEST_F(AutoDJTransitionEditorModelTest, UndoImport) {
    saveCustomTransition(pFirstTrack, pSecondTrack, 60, 80, 30);
    enableAutoDJAndLoadNextTrack(pFirstTrack, pSecondTrack);
    queueTracks({pFirstTrack});
    ASSERT_EQ(2, model.rowCount());
    const auto newTransition = [](const TrackPointer& pFromTrack, const TrackPointer& pToTrack) {
        return AutoDJTransition::fromSeconds(pFromTrack, pToTrack, {50, 70, 20});
    };

    ASSERT_TRUE(model.importTransitions({}));
    EXPECT_FALSE(model.undoStack()->canUndo());

    // One replaces a transition, which Auto DJ applies at once, the other is new.
    ASSERT_TRUE(model.importTransitions({newTransition(pSecondTrack, pFirstTrack),
            newTransition(pFirstTrack, pSecondTrack)}));
    expectTransitionAt(0, 50, 70, 20);
    expectTransitionAt(1, 50, 70, 20);
    EXPECT_DOUBLE_EQ(0.2, deck2.playposition.get());

    model.undo();
    expectTransitionAt(0, 60, 80, 30);
    EXPECT_FALSE(dataAt(1, AutoDJTransitionEditorModel::IsCustomRole).toBool());
    EXPECT_FALSE(model.undoStack()->canUndo());
    model.redo();
    expectTransitionAt(0, 50, 70, 20);
    expectTransitionAt(1, 50, 70, 20);
}

TEST_F(AutoDJTransitionEditorModelTest, TransitionModeChange) {
    queueTracks({pFirstTrack, pSecondTrack});

    QSignalSpy dataChangedSpy(&model, &QAbstractItemModel::dataChanged);
    pProcessor->setTransitionTime(20);
    EXPECT_FALSE(dataChangedSpy.isEmpty());
    expectTransitionAt(0, 80, 100, 0);
}

TEST_F(AutoDJTransitionEditorModelTest, StartsInCenter) {
    queueTracks({pFirstTrack, pSecondTrack});
    EXPECT_FALSE(dataAt(0, AutoDJTransitionEditorModel::StartsInCenterRole).toBool());
    pProcessor->setTransitionMode(AutoDJProcessor::TransitionMode::FixedStartCenterSkipSilence);
    EXPECT_TRUE(dataAt(0, AutoDJTransitionEditorModel::StartsInCenterRole).toBool());
    // The mode also applies to custom transitions.
    saveCustomTransition(pFirstTrack, pSecondTrack, 60, 80, 30);
    EXPECT_TRUE(dataAt(0, AutoDJTransitionEditorModel::IsCustomRole).toBool());
    EXPECT_TRUE(dataAt(0, AutoDJTransitionEditorModel::StartsInCenterRole).toBool());
}

TEST_F(AutoDJTransitionEditorModelTest, SavedTransitions) {
    pFirstTrack->setArtist(QStringLiteral("artist b"));
    pSecondTrack->setArtist(QStringLiteral("Artist A"));
    saveCustomTransition(pFirstTrack, pSecondTrack, 60, 80, 30);
    saveCustomTransition(pFirstTrack, pFirstTrack, 50, 70, 20);
    EXPECT_EQ(0, model.rowCount());

    // Sorted by the from track, then by the to track.
    model.setSource(AutoDJTransitionEditorModel::Source::Saved);
    ASSERT_EQ(2, model.rowCount());
    expectTransitionAt(0, 60, 80, 30);
    expectTransitionAt(1, 50, 70, 20);
    saveCustomTransition(pSecondTrack, pFirstTrack, 40, 60, 10);
    ASSERT_EQ(3, model.rowCount());
    EXPECT_EQ(pSecondTrack,
            dataAt(0, AutoDJTransitionEditorModel::FromTrackRole)
                    .value<TrackPointer>());
    EXPECT_EQ(pFirstTrack,
            dataAt(0, AutoDJTransitionEditorModel::ToTrackRole)
                    .value<TrackPointer>());
    expectTransitionAt(0, 40, 60, 10);

    ASSERT_TRUE(setDataAt(0, AutoDJTransitionEditorModel::StartSecondRole, 15));
    ASSERT_EQ(3, model.rowCount());
    expectTransitionAt(0, 40, 60, 15);
    ASSERT_TRUE(model.resetToAutomatic(0));
    ASSERT_EQ(2, model.rowCount());
    expectTransitionAt(0, 60, 80, 30);

    trackCollectionManager()->purgeTracks({TrackRef::fromFilePath(
            pSecondTrack->getLocation(), pSecondTrack->getId())});
    ASSERT_EQ(1, model.rowCount());
    expectTransitionAt(0, 50, 70, 20);

    model.setSource(AutoDJTransitionEditorModel::Source::Queue);
    EXPECT_EQ(0, model.rowCount());
}

TEST_F(AutoDJTransitionEditorModelTest, SavedTransitionOfCurrentPair) {
    saveCustomTransition(pFirstTrack, pSecondTrack, 60, 80, 30);
    enableAutoDJAndLoadNextTrack(pFirstTrack, pSecondTrack);
    model.setSource(AutoDJTransitionEditorModel::Source::Saved);
    ASSERT_EQ(1, model.rowCount());

    // An edit applies at once, like that of a queue transition.
    ASSERT_TRUE(setDataAt(0, AutoDJTransitionEditorModel::StartSecondRole, 40));
    EXPECT_DOUBLE_EQ(0.4, deck2.playposition.get());
    model.setSource(AutoDJTransitionEditorModel::Source::Queue);
    ASSERT_EQ(1, model.rowCount());
    EXPECT_TRUE(dataAt(0, AutoDJTransitionEditorModel::IsCurrentRole).toBool());
    expectTransitionAt(0, 60, 80, 40);
}

TEST_F(AutoDJTransitionEditorModelTest, CustomTransitionsSwitchedOff) {
    saveCustomTransition(pFirstTrack, pSecondTrack, 60, 80, 30);
    queueTracks({pFirstTrack, pSecondTrack});
    pProcessor->setCustomTransitionsEnabled(false);

    // Auto DJ ignores the change, but views must update.
    QSignalSpy dataChangedSpy(&model, &QAbstractItemModel::dataChanged);
    ASSERT_TRUE(model.resetToAutomatic(0));
    EXPECT_FALSE(dataChangedSpy.isEmpty());
}
