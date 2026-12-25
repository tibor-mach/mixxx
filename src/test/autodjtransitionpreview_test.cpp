#include "library/autodj/autodjtransitionpreview.h"

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <QSignalSpy>
#include <QTest>

#include "test/autodjprocessortest.h"

class AutoDJTransitionPreviewTest : public AutoDJTrackPairTest {
  protected:
    AutoDJTransitionPreviewTest()
            : preview(nullptr, pPlayerManager.data()) {
        preview.setSecondsBeforeFade(5);
        preview.setSecondsAfterFade(5);
    }

    void SetUp() override {
        AutoDJTrackPairTest::SetUp();
        pSecondTrack->setDuration(200);
    }

    void startAndLoad(double fadeBegin, double fadeEnd, double start, bool startCenter = false) {
        preview.setTransition({pFirstTrack,
                pSecondTrack,
                {fadeBegin, fadeEnd, start},
                startCenter});
        preview.start();
        EXPECT_FALSE(previewDeck2.play.toBool());
        previewDeck2.fakeTrackLoadedEvent(pFirstTrack);
        EXPECT_FALSE(previewDeck2.play.toBool());
        previewDeck3.fakeTrackLoadedEvent(pSecondTrack);
        EXPECT_TRUE(previewDeck2.play.toBool());
        EXPECT_TRUE(previewDeck3.play.toBool());
        expectGains(1.0, 0.0);
    }

    void expectGains(double fromGain, double toGain) {
        EXPECT_NEAR(fromGain, previewDeck2.pregain.get(), 1e-6);
        EXPECT_NEAR(toGain, previewDeck3.pregain.get(), 1e-6);
    }

    AutoDJTransitionPreview preview;
};

TEST_F(AutoDJTransitionPreviewTest, FadesBetweenTheTracks) {
    QSignalSpy positionSpy(&preview, &AutoDJTransitionPreview::positionChanged);
    startAndLoad(60, 80, 30);
    EXPECT_DOUBLE_EQ(0.55, previewDeck2.playposition.get());
    EXPECT_DOUBLE_EQ(0.125, previewDeck3.playposition.get());

    // The to track is 200 seconds long.
    previewDeck3.playposition.set(25.5 / 200);
    EXPECT_NEAR(55.5, positionSpy.last().at(0).toDouble(), 1e-6);
    expectGains(1.0, 0.0);
    previewDeck3.playposition.set(35.0 / 200);
    expectGains(1.0, 0.5);
    previewDeck3.playposition.set(45.0 / 200);
    expectGains(0.5, 1.0);
    EXPECT_TRUE(previewDeck2.play.toBool());

    previewDeck3.playposition.set(51.0 / 200);
    EXPECT_NEAR(81, positionSpy.last().at(0).toDouble(), 1e-6);
    expectGains(0.0, 1.0);
    EXPECT_FALSE(previewDeck2.play.toBool());
    EXPECT_TRUE(previewDeck3.play.toBool());

    previewDeck3.playposition.set(55.1 / 200);
    EXPECT_FALSE(previewDeck3.play.toBool());
    EXPECT_FALSE(preview.isActive());
    expectGains(1.0, 1.0);
}

TEST_F(AutoDJTransitionPreviewTest, StartsFadeInCenter) {
    startAndLoad(60, 80, 30, true);
    previewDeck3.playposition.set(25.5 / 200);
    previewDeck3.playposition.set(30.0 / 200);
    expectGains(1.0, 1.0);
    previewDeck3.playposition.set(40.0 / 200);
    expectGains(0.5, 1.0);
}

TEST_F(AutoDJTransitionPreviewTest, FadeAtTrackStart) {
    startAndLoad(2, 2, 0);
    EXPECT_DOUBLE_EQ(0, previewDeck2.playposition.get());
    // The to track waits in front of its start.
    EXPECT_DOUBLE_EQ(-0.01, previewDeck3.playposition.get());
    previewDeck3.playposition.set(-0.0075);
    expectGains(1.0, 0.0);
    previewDeck3.playposition.set(0);
    expectGains(0.0, 1.0);
}

TEST_F(AutoDJTransitionPreviewTest, IgnoresPositionFromBeforeSeek) {
    startAndLoad(60, 80, 30);
    // The deck still reports where it was before.
    previewDeck3.playposition.set(0.9);
    EXPECT_TRUE(preview.isActive());
    expectGains(1.0, 0.0);
    previewDeck3.playposition.set(25.1 / 200);
    previewDeck3.playposition.set(35.0 / 200);
    expectGains(1.0, 0.5);
}

TEST_F(AutoDJTransitionPreviewTest, RestartsOnceTransitionStopsChanging) {
    startAndLoad(60, 80, 30);
    preview.setTransition({pFirstTrack, pSecondTrack, {61, 81, 30}, false});
    EXPECT_FALSE(previewDeck2.play.toBool());
    QTest::qWait(200);
    preview.setTransition({pFirstTrack, pSecondTrack, {62, 82, 30}, false});
    QTest::qWait(250);
    EXPECT_FALSE(previewDeck2.play.toBool());
    EXPECT_TRUE(preview.isActive());
    ASSERT_TRUE(QTest::qWaitFor([&] { return previewDeck2.play.toBool(); }));
    EXPECT_DOUBLE_EQ(0.57, previewDeck2.playposition.get());

    // Stopping it in the meantime keeps it stopped.
    preview.setTransition({pFirstTrack, pSecondTrack, {63, 83, 30}, false});
    preview.stop();
    QTest::qWait(500);
    EXPECT_FALSE(previewDeck2.play.toBool());

    preview.setTransition({pFirstTrack, pSecondTrack, {64, 84, 30}, false});
    QTest::qWait(500);
    EXPECT_FALSE(previewDeck2.play.toBool());
}

TEST_F(AutoDJTransitionPreviewTest, StopsAtEndOfToTrack) {
    startAndLoad(80, 100, 178);
    previewDeck3.playposition.set(173.1 / 200);
    // The from track may end before the fade is over.
    previewDeck2.play.set(0.0);
    EXPECT_TRUE(preview.isActive());
    previewDeck3.play.set(0.0);
    EXPECT_FALSE(preview.isActive());
}

TEST_F(AutoDJTransitionPreviewTest, StopsWhileLoading) {
    preview.setTransition({pFirstTrack, pSecondTrack, {60, 80, 30}, false});
    preview.start();
    previewDeck2.fakeTrackLoadedEvent(pFirstTrack);
    preview.stop();
    previewDeck3.fakeTrackLoadedEvent(pSecondTrack);
    EXPECT_FALSE(previewDeck2.play.toBool());

    // Both tracks are loaded already.
    preview.start();
    EXPECT_TRUE(previewDeck2.play.toBool());
}

TEST_F(AutoDJTransitionPreviewTest, StopsIfTrackFailsToLoad) {
    preview.setTransition({pFirstTrack, pSecondTrack, {60, 80, 30}, false});
    preview.start();
    previewDeck2.fakeTrackLoadedEvent(pFirstTrack);
    EXPECT_TRUE(preview.isActive());
    previewDeck3.fakeTrackLoadFailedEvent(pSecondTrack);
    EXPECT_FALSE(preview.isActive());
    EXPECT_FALSE(previewDeck2.play.toBool());
}
