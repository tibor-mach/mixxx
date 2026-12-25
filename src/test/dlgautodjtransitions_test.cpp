#include "library/autodj/dlgautodjtransitions.h"

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <QLineEdit>
#include <QMouseEvent>
#include <QTest>
#include <QWheelEvent>
#include <memory>

#include "library/overviewcache.h"
#include "test/autodjprocessortest.h"
#include "track/beats.h"
#include "waveform/renderers/waveformsignalcolors.h"
#include "widget/wautodjtransitiontimeline.h"

class DlgAutoDJTransitionsTest : public AutoDJTrackPairTest {
  protected:
    // The timeline needs what Mixxx creates at startup.
    DlgAutoDJTransitionsTest()
            : overviewType(ConfigKey(QStringLiteral("[Waveform]"),
                      QStringLiteral("WaveformOverviewType"))) {
        OverviewCache::createInstance(config(), dbConnectionPooler());
    }

    ~DlgAutoDJTransitionsTest() override {
        pDialog.reset();
        OverviewCache::destroy();
    }

    void openDialog() {
        pDialog = std::make_unique<DlgAutoDJTransitions>(nullptr,
                config(),
                pProcessor.data(),
                trackCollectionManager(),
                pPlayerManager.data(),
                WaveformSignalColors());
    }

    ControlPushButton overviewType;
    std::unique_ptr<DlgAutoDJTransitions> pDialog;
};

TEST_F(DlgAutoDJTransitionsTest, KeepSelectedPairDuringFade) {
    saveCustomTransition(pFirstTrack, pSecondTrack, 60, 80, 30);
    saveCustomTransition(pSecondTrack, pFirstTrack, 70, 90, 20);
    enableAutoDJAndLoadNextTrack(pFirstTrack, pSecondTrack);
    queueTracks({pFirstTrack, pSecondTrack});

    openDialog();
    QAbstractItemModel* pModel = pDialog->listViewTransitions->model();
    ASSERT_EQ(3, pModel->rowCount());
    pDialog->listViewTransitions->setCurrentIndex(pModel->index(1, 0));
    EXPECT_DOUBLE_EQ(20, pDialog->spinBoxStart->value());

    // The pair is not listed between the fade and loading the next track.
    // Meanwhile Qt moves the current index to the last row.
    EXPECT_CALL(*pProcessor, emitAutoDJStateChanged(AutoDJProcessor::ADJ_LEFT_FADING));
    deck1.playposition.set(0.6);
    deck1.playposition.set(0.8);
    deck1.playposition.set(0.81);
    EXPECT_CALL(*pProcessor, emitAutoDJStateChanged(AutoDJProcessor::ADJ_IDLE));
    EXPECT_CALL(*pProcessor, emitLoadTrackToPlayer(_, QString("[Channel1]"), false));
    deck2.playposition.set(0.5);
    ASSERT_EQ(1, pModel->rowCount());
    EXPECT_FALSE(pDialog->spinBoxStart->isEnabled());

    deck1.slotLoadTrack(pFirstTrack,
#ifdef __STEM__
            mixxx::StemChannelSelection(),
#endif
            false);
    deck1.fakeTrackLoadedEvent(pFirstTrack);
    ASSERT_EQ(2, pModel->rowCount());
    EXPECT_EQ(0, pDialog->listViewTransitions->currentIndex().row());
    EXPECT_TRUE(pDialog->spinBoxStart->isEnabled());
    EXPECT_DOUBLE_EQ(20, pDialog->spinBoxStart->value());

    pDialog->spinBoxStart->setValue(25);
    expectStoredTransition(pSecondTrack, pFirstTrack, 70, 90, 25);
}

TEST_F(DlgAutoDJTransitionsTest, EnterStoresTypedTime) {
    saveCustomTransition(pFirstTrack, pSecondTrack, 60, 80, 30);
    queueTracks({pFirstTrack, pSecondTrack});

    openDialog();
    pDialog->show();
    QLineEdit* pLineEdit = pDialog->spinBoxStart->findChild<QLineEdit*>();
    ASSERT_TRUE(pLineEdit);

    // Enter must not press a button of the dialog, e.g. Reset to Automatic.
    pLineEdit->selectAll();
    QTest::keyClicks(pLineEdit, QStringLiteral("0:45"));
    QTest::keyClick(pLineEdit, Qt::Key_Return);
    expectStoredTransition(pFirstTrack, pSecondTrack, 60, 80, 45);

    pLineEdit->selectAll();
    QTest::keyClicks(pLineEdit, QStringLiteral("50"));
    QTest::keyClick(pLineEdit, Qt::Key_Enter);
    expectStoredTransition(pFirstTrack, pSecondTrack, 60, 80, 50);
    EXPECT_TRUE(pDialog->isVisible());
}

namespace {

// Moves the mouse over the timeline with the left button pressed.
void dragTimeline(WAutoDJTransitionTimeline* pTimeline,
        const QPointF& from,
        const QPointF& to,
        Qt::KeyboardModifiers modifiers = Qt::NoModifier) {
    QMouseEvent pressEvent(QEvent::MouseButtonPress,
            from,
            pTimeline->mapToGlobal(from),
            Qt::LeftButton,
            Qt::LeftButton,
            modifiers);
    QApplication::sendEvent(pTimeline, &pressEvent);
    QMouseEvent moveEvent(QEvent::MouseMove,
            to,
            pTimeline->mapToGlobal(to),
            Qt::NoButton,
            Qt::LeftButton,
            modifiers);
    QApplication::sendEvent(pTimeline, &moveEvent);
}

void releaseTimeline(WAutoDJTransitionTimeline* pTimeline, const QPointF& point) {
    QMouseEvent releaseEvent(QEvent::MouseButtonRelease,
            point,
            pTimeline->mapToGlobal(point),
            Qt::LeftButton,
            Qt::NoButton,
            Qt::NoModifier);
    QApplication::sendEvent(pTimeline, &releaseEvent);
}

void turnWheel(WAutoDJTransitionTimeline* pTimeline, const QPointF& point, const QPoint& steps) {
    QWheelEvent event(point,
            pTimeline->mapToGlobal(point),
            QPoint(),
            steps * QWheelEvent::DefaultDeltasPerStep,
            Qt::NoButton,
            Qt::NoModifier,
            Qt::NoScrollPhase,
            /*inverted*/ false);
    QApplication::sendEvent(pTimeline, &event);
}

} // namespace

// The timeline is 1301 pixels wide, so that the axis of the tracks below
// spans 1300 pixels. The from track fills the upper half, the to track the
// lower one. During a drag, the dialog shows the unsaved transition.
TEST_F(DlgAutoDJTransitionsTest, DragTimeline) {
    saveCustomTransition(pFirstTrack, pSecondTrack, 60, 80, 30);
    queueTracks({pFirstTrack, pSecondTrack});

    openDialog();
    WAutoDJTransitionTimeline* pTimeline = pDialog->transitionTimeline;
    pTimeline->resize(1301, 120);

    // The axis spans 0..130 s, 10 pixels per second. Dragging the to track
    // 10 s to the left starts it 10 s later. It is stored on release.
    dragTimeline(pTimeline, QPointF(900, 80), QPointF(800, 80));
    EXPECT_DOUBLE_EQ(40, pDialog->spinBoxStart->value());
    expectStoredTransition(pFirstTrack, pSecondTrack, 60, 80, 30);
    releaseTimeline(pTimeline, QPointF(800, 80));
    expectStoredTransition(pFirstTrack, pSecondTrack, 60, 80, 40);

    // Now the axis spans 0..120 s, 1300 / 120 pixels per second.
    const double pixelsPerSecond = 1300.0 / 120;
    dragTimeline(pTimeline, QPointF(80 * pixelsPerSecond, 20), QPointF(85 * pixelsPerSecond, 20));
    releaseTimeline(pTimeline, QPointF(85 * pixelsPerSecond, 20));
    expectStoredTransition(pFirstTrack, pSecondTrack, 60, 85, 40);
    // The begin edge keeps the to track in place.
    dragTimeline(pTimeline, QPointF(60 * pixelsPerSecond, 20), QPointF(55 * pixelsPerSecond, 20));
    releaseTimeline(pTimeline, QPointF(55 * pixelsPerSecond, 20));
    expectStoredTransition(pFirstTrack, pSecondTrack, 55, 85, 35);
    dragTimeline(pTimeline, QPointF(70 * pixelsPerSecond, 20), QPointF(75 * pixelsPerSecond, 20));
    releaseTimeline(pTimeline, QPointF(75 * pixelsPerSecond, 20));
    expectStoredTransition(pFirstTrack, pSecondTrack, 60, 90, 35);
}

TEST_F(DlgAutoDJTransitionsTest, CancelTimelineDrag) {
    saveCustomTransition(pFirstTrack, pSecondTrack, 60, 80, 30);
    queueTracks({pFirstTrack, pSecondTrack});

    openDialog();
    WAutoDJTransitionTimeline* pTimeline = pDialog->transitionTimeline;
    pTimeline->resize(1301, 120);

    dragTimeline(pTimeline, QPointF(900, 80), QPointF(800, 80));
    EXPECT_DOUBLE_EQ(40, pDialog->spinBoxStart->value());
    QTest::keyClick(pTimeline, Qt::Key_Escape);
    EXPECT_DOUBLE_EQ(30, pDialog->spinBoxStart->value());
    releaseTimeline(pTimeline, QPointF(800, 80));
    EXPECT_DOUBLE_EQ(30, pDialog->spinBoxStart->value());
    expectStoredTransition(pFirstTrack, pSecondTrack, 60, 80, 30);
}

TEST_F(DlgAutoDJTransitionsTest, SnapTimelineDragToBeats) {
    // A beat every half second.
    ASSERT_TRUE(pFirstTrack->trySetBeats(mixxx::Beats::fromConstTempo(
            pFirstTrack->getSampleRate(), mixxx::audio::kStartFramePos, mixxx::Bpm(120))));
    saveCustomTransition(pFirstTrack, pSecondTrack, 60, 80, 30);
    queueTracks({pFirstTrack, pSecondTrack});

    openDialog();
    WAutoDJTransitionTimeline* pTimeline = pDialog->transitionTimeline;
    pTimeline->resize(1301, 120);

    // The axis spans 0..130 s, 10 pixels per second.
    dragTimeline(pTimeline, QPointF(800, 20), QPointF(873, 20));
    releaseTimeline(pTimeline, QPointF(873, 20));
    expectStoredTransition(pFirstTrack, pSecondTrack, 60, 87.5, 30);
    dragTimeline(pTimeline, QPointF(875, 20), QPointF(883, 20), Qt::ShiftModifier);
    releaseTimeline(pTimeline, QPointF(883, 20));
    EXPECT_NEAR(88.3,
            storedTransition(pFirstTrack, pSecondTrack)
                    ->toSeconds(pFirstTrack, pSecondTrack)
                    .fadeEnd,
            1e-9);
    // The second track has no beats to align.
    dragTimeline(pTimeline, QPointF(800, 80), QPointF(797, 80));
    releaseTimeline(pTimeline, QPointF(797, 80));
    EXPECT_NEAR(30.3,
            storedTransition(pFirstTrack, pSecondTrack)
                    ->toSeconds(pFirstTrack, pSecondTrack)
                    .start,
            1e-9);
}

TEST_F(DlgAutoDJTransitionsTest, ZoomTimeline) {
    saveCustomTransition(pFirstTrack, pSecondTrack, 60, 80, 30);
    queueTracks({pFirstTrack, pSecondTrack});

    openDialog();
    WAutoDJTransitionTimeline* pTimeline = pDialog->transitionTimeline;
    pTimeline->resize(1301, 120);

    // The axis spans 0..130 s. Zooming in at 60 s magnifies it by 1.25, so
    // that 12..116 s are visible, 12.5 pixels per second.
    turnWheel(pTimeline, QPointF(600, 20), QPoint(0, 1));
    dragTimeline(pTimeline, QPointF((80 - 12) * 12.5, 20), QPointF((90 - 12) * 12.5, 20));
    releaseTimeline(pTimeline, QPointF((90 - 12) * 12.5, 20));
    expectStoredTransition(pFirstTrack, pSecondTrack, 60, 90, 30);

    // Scrolling moves it by an eighth of the width, here to the right end.
    turnWheel(pTimeline, QPointF(600, 20), QPoint(-5, 0));
    dragTimeline(pTimeline, QPointF((60 - 26) * 12.5, 20), QPointF((50 - 26) * 12.5, 20));
    releaseTimeline(pTimeline, QPointF((50 - 26) * 12.5, 20));
    expectStoredTransition(pFirstTrack, pSecondTrack, 50, 90, 20);

    // A double-click shows the whole tracks again.
    QTest::mouseDClick(pTimeline, Qt::LeftButton, Qt::NoModifier, QPoint(1200, 10));
    dragTimeline(pTimeline, QPointF(500, 20), QPointF(550, 20));
    releaseTimeline(pTimeline, QPointF(550, 20));
    expectStoredTransition(pFirstTrack, pSecondTrack, 55, 90, 25);
}

TEST_F(DlgAutoDJTransitionsTest, SavedTransitions) {
    pFirstTrack->setArtist(QStringLiteral("A"));
    pSecondTrack->setArtist(QStringLiteral("B"));
    saveCustomTransition(pFirstTrack, pFirstTrack, 50, 70, 10);
    saveCustomTransition(pFirstTrack, pSecondTrack, 60, 80, 20);
    // The second track would end during the fade.
    saveCustomTransition(pSecondTrack, pFirstTrack, 60, 80, 90);
    queueTracks({pFirstTrack, pSecondTrack});

    openDialog();
    QListView* pListView = pDialog->listViewTransitions;
    ASSERT_EQ(1, pListView->model()->rowCount());

    // The selected pair stays selected.
    pDialog->comboBoxSource->setCurrentIndex(1);
    ASSERT_EQ(3, pListView->model()->rowCount());
    EXPECT_EQ(1, pListView->currentIndex().row());
    EXPECT_DOUBLE_EQ(20, pDialog->spinBoxStart->value());

    // Deleting a transition selects the next one, which can be deleted
    // although Auto DJ ignores it.
    pDialog->pushButtonReset->click();
    ASSERT_EQ(2, pListView->model()->rowCount());
    EXPECT_EQ(1, pListView->currentIndex().row());
    EXPECT_DOUBLE_EQ(0, pDialog->spinBoxStart->value());
    pDialog->pushButtonReset->click();
    ASSERT_EQ(1, pListView->model()->rowCount());
    EXPECT_EQ(0, pListView->currentIndex().row());
    EXPECT_DOUBLE_EQ(10, pDialog->spinBoxStart->value());

    // The selected pair is not in the queue.
    pDialog->comboBoxSource->setCurrentIndex(0);
    ASSERT_EQ(1, pListView->model()->rowCount());
    EXPECT_EQ(0, pListView->currentIndex().row());
    EXPECT_DOUBLE_EQ(90, pDialog->spinBoxFadeBegin->value());

    pDialog->comboBoxSource->setCurrentIndex(1);
    pDialog->pushButtonReset->click();
    EXPECT_EQ(0, pListView->model()->rowCount());
    EXPECT_FALSE(pDialog->pushButtonReset->isEnabled());
}

TEST_F(DlgAutoDJTransitionsTest, UndoSelectsChangedPair) {
    pFirstTrack->setArtist(QStringLiteral("A"));
    pSecondTrack->setArtist(QStringLiteral("B"));
    saveCustomTransition(pFirstTrack, pFirstTrack, 50, 70, 10);
    saveCustomTransition(pFirstTrack, pSecondTrack, 60, 80, 20);
    saveCustomTransition(pSecondTrack, pFirstTrack, 60, 80, 30);

    openDialog();
    pDialog->comboBoxSource->setCurrentIndex(1);
    QListView* pListView = pDialog->listViewTransitions;
    ASSERT_EQ(3, pListView->model()->rowCount());
    EXPECT_FALSE(pDialog->pushButtonUndo->isEnabled());
    EXPECT_FALSE(pDialog->pushButtonRedo->isEnabled());

    pDialog->pushButtonReset->click();
    pListView->setCurrentIndex(pListView->model()->index(1, 0));
    EXPECT_DOUBLE_EQ(30, pDialog->spinBoxStart->value());
    EXPECT_TRUE(pDialog->pushButtonUndo->isEnabled());
    pDialog->pushButtonUndo->click();
    ASSERT_EQ(3, pListView->model()->rowCount());
    EXPECT_EQ(0, pListView->currentIndex().row());
    EXPECT_DOUBLE_EQ(10, pDialog->spinBoxStart->value());
    EXPECT_FALSE(pDialog->pushButtonUndo->isEnabled());

    // Deleting it again continues with the next one, like the first time.
    pDialog->pushButtonRedo->click();
    ASSERT_EQ(2, pListView->model()->rowCount());
    EXPECT_EQ(0, pListView->currentIndex().row());
    EXPECT_DOUBLE_EQ(20, pDialog->spinBoxStart->value());
    EXPECT_FALSE(pDialog->pushButtonRedo->isEnabled());

    // The pair is not in the queue.
    pDialog->comboBoxSource->setCurrentIndex(0);
    pDialog->pushButtonUndo->click();
    EXPECT_EQ(3, internalCollection()->getAutoDJTransitionDAO().getTransitions().size());
}

TEST_F(DlgAutoDJTransitionsTest, UndoShortcutInTimeField) {
    saveCustomTransition(pFirstTrack, pSecondTrack, 60, 80, 30);
    queueTracks({pFirstTrack, pSecondTrack});

    openDialog();
    pDialog->show();
    pDialog->activateWindow();
    ASSERT_TRUE(QTest::qWaitForWindowActive(pDialog.get()));
    TimeSpinBox* pSpinBox = pDialog->spinBoxStart;
    pSpinBox->setFocus();

    pSpinBox->selectAll();
    QTest::keyClicks(pSpinBox, QStringLiteral("0:45.00"));
    QTest::keyClick(pSpinBox, Qt::Key_Return);
    expectStoredTransition(pFirstTrack, pSecondTrack, 60, 80, 45);

    // Typed text is undone first, it is not stored yet.
    QTest::keyClicks(pSpinBox, QStringLiteral("1"));
    ASSERT_NE(QStringLiteral("0:45.00"), pSpinBox->text());
    QTest::keySequence(pSpinBox, QKeySequence::Undo);
    EXPECT_EQ(QStringLiteral("0:45.00"), pSpinBox->text());
    expectStoredTransition(pFirstTrack, pSecondTrack, 60, 80, 45);

    QTest::keySequence(pSpinBox, QKeySequence::Undo);
    expectStoredTransition(pFirstTrack, pSecondTrack, 60, 80, 30);
    EXPECT_EQ(QStringLiteral("0:30.00"), pSpinBox->text());
    QTest::keySequence(pSpinBox, QKeySequence::Redo);
    expectStoredTransition(pFirstTrack, pSecondTrack, 60, 80, 45);
    EXPECT_EQ(QStringLiteral("0:45.00"), pSpinBox->text());
}

TEST_F(DlgAutoDJTransitionsTest, Preview) {
    saveCustomTransition(pFirstTrack, pSecondTrack, 60, 80, 30);
    PlaylistTableModel* pAutoDJTableModel = pProcessor->getTableModel();
    queueTracks({pFirstTrack, pSecondTrack, pFirstTrack});

    openDialog();
    ASSERT_EQ(2, pDialog->listViewTransitions->model()->rowCount());

    // Without a headphone output there is nothing to hear.
    mixer.headphonesEnabled.set(0.0);
    EXPECT_FALSE(pDialog->pushButtonPreview->isEnabled());
    mixer.headphonesEnabled.set(1.0);
    EXPECT_TRUE(pDialog->pushButtonPreview->isEnabled());

    const auto startPreview = [&] {
        pDialog->pushButtonPreview->click();
        previewDeck2.fakeTrackLoadedEvent(previewDeck2.loadedTrack);
        previewDeck3.fakeTrackLoadedEvent(previewDeck3.loadedTrack);
        return previewDeck2.play.toBool();
    };
    ASSERT_TRUE(startPreview());
    EXPECT_EQ(pFirstTrack, previewDeck2.loadedTrack);
    EXPECT_EQ(pSecondTrack, previewDeck3.loadedTrack);
    pDialog->pushButtonPreview->click();
    EXPECT_FALSE(previewDeck2.play.toBool());

    // Editing the transition starts it again.
    ASSERT_TRUE(startPreview());
    pDialog->spinBoxStart->setValue(25);
    EXPECT_FALSE(previewDeck2.play.toBool());
    ASSERT_TRUE(QTest::qWaitFor([&] { return previewDeck2.play.toBool(); }));
    EXPECT_DOUBLE_EQ(0.2, previewDeck3.playposition.get());

    // Selecting another pair stops it.
    pDialog->listViewTransitions->setCurrentIndex(
            pDialog->listViewTransitions->model()->index(1, 0));
    EXPECT_FALSE(previewDeck2.play.toBool());

    // A pair that is no longer listed keeps playing until it is stopped.
    ASSERT_TRUE(startPreview());
    pAutoDJTableModel->removeTrack(pAutoDJTableModel->index(2, 0));
    ASSERT_EQ(1, pDialog->listViewTransitions->model()->rowCount());
    EXPECT_TRUE(previewDeck2.play.toBool());
    EXPECT_TRUE(pDialog->pushButtonPreview->isEnabled());
    pDialog->reject();
    EXPECT_FALSE(previewDeck2.play.toBool());

    pDialog->listViewTransitions->setCurrentIndex(
            pDialog->listViewTransitions->model()->index(0, 0));
    ASSERT_TRUE(startPreview());
    trackCollectionManager()->purgeTracks({TrackRef::fromFilePath(
            pSecondTrack->getLocation(), pSecondTrack->getId())});
    EXPECT_FALSE(previewDeck2.play.toBool());
}

TEST_F(DlgAutoDJTransitionsTest, PreviewCustomTransitionStartingInCenter) {
    pProcessor->setTransitionMode(AutoDJProcessor::TransitionMode::FixedStartCenterSkipSilence);
    saveCustomTransition(pFirstTrack, pSecondTrack, 60, 80, 30);
    queueTracks({pFirstTrack, pSecondTrack});

    openDialog();
    pDialog->pushButtonPreview->click();
    previewDeck2.fakeTrackLoadedEvent(pFirstTrack);
    previewDeck3.fakeTrackLoadedEvent(pSecondTrack);
    ASSERT_TRUE(previewDeck3.play.toBool());
    previewDeck3.playposition.set(0.255);
    EXPECT_NEAR(0.0, previewDeck3.pregain.get(), 1e-6);
    // The incoming track starts at full volume, like Auto DJ does it.
    previewDeck3.playposition.set(0.3);
    EXPECT_NEAR(1.0, previewDeck2.pregain.get(), 1e-6);
    EXPECT_NEAR(1.0, previewDeck3.pregain.get(), 1e-6);

    // With another transition mode, the preview starts again and fades it in.
    pProcessor->setTransitionMode(AutoDJProcessor::TransitionMode::FixedFullTrack);
    EXPECT_FALSE(previewDeck3.play.toBool());
    ASSERT_TRUE(QTest::qWaitFor([&] { return previewDeck3.play.toBool(); }));
    previewDeck3.playposition.set(0.255);
    previewDeck3.playposition.set(0.3);
    EXPECT_NEAR(0.0, previewDeck3.pregain.get(), 1e-6);
}

TEST_F(DlgAutoDJTransitionsTest, StatusTellsEffectOfTransitionMode) {
    saveCustomTransition(pFirstTrack, pSecondTrack, 60, 80, 30);
    queueTracks({pFirstTrack, pSecondTrack});

    openDialog();
    const QString status = pDialog->labelStatus->text();
    EXPECT_FALSE(status.isEmpty());
    pProcessor->setTransitionMode(AutoDJProcessor::TransitionMode::FixedSkipSilence);
    EXPECT_EQ(status, pDialog->labelStatus->text());

    // Only this mode has an effect on custom transitions.
    pProcessor->setTransitionMode(AutoDJProcessor::TransitionMode::FixedStartCenterSkipSilence);
    EXPECT_NE(status, pDialog->labelStatus->text());
    EXPECT_TRUE(pDialog->labelStatus->text().startsWith(status));
}

TEST_F(DlgAutoDJTransitionsTest, PreviewShortcut) {
    saveCustomTransition(pFirstTrack, pSecondTrack, 60, 80, 30);
    queueTracks({pFirstTrack, pSecondTrack});

    openDialog();
    pDialog->show();
    pDialog->activateWindow();
    ASSERT_TRUE(QTest::qWaitForWindowActive(pDialog.get()));
    pDialog->spinBoxPreviewBefore->setValue(9);
    pDialog->spinBoxPreviewBefore->stepUp();

    // In a time field the shortcut also applies the typed time.
    pDialog->spinBoxStart->setFocus();
    pDialog->spinBoxStart->selectAll();
    QTest::keyClicks(pDialog->spinBoxStart, QStringLiteral("0:25"));
    QTest::keyClick(pDialog->spinBoxStart, Qt::Key_P);
    previewDeck2.fakeTrackLoadedEvent(pFirstTrack);
    previewDeck3.fakeTrackLoadedEvent(pSecondTrack);
    EXPECT_TRUE(previewDeck2.play.toBool());
    EXPECT_DOUBLE_EQ(0.5, previewDeck2.playposition.get());
    EXPECT_DOUBLE_EQ(0.15, previewDeck3.playposition.get());

    pDialog->listViewTransitions->setFocus();
    QTest::keyClick(pDialog->listViewTransitions, Qt::Key_P);
    EXPECT_FALSE(previewDeck2.play.toBool());

    // The next dialog uses the same times.
    openDialog();
    EXPECT_DOUBLE_EQ(10, pDialog->spinBoxPreviewBefore->value());
    EXPECT_DOUBLE_EQ(5, pDialog->spinBoxPreviewAfter->value());
}
