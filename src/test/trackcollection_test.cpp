#include "library/trackcollection.h"

#include <gtest/gtest.h>

#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>

#include "test/librarytest.h"
#include "track/track.h"

namespace {

const QString kTrackLocationTest1 = QStringLiteral("id3-test-data/cover-test-øé~ł€˚-png.mp3");
const QString kTrackLocationTest2 = QStringLiteral("id3-test-data/cover-test-øé~ł€˚-jpg.mp3");

} // namespace

class TrackCollectionTest : public LibraryTest {
  protected:
    TrackId addTrack(const QString& trackLocation) const {
        const auto pTrack = getOrAddTrackByLocation(getTestDir().filePath(trackLocation));
        EXPECT_NE(nullptr, pTrack);
        return pTrack ? pTrack->getId() : TrackId();
    }
};

TEST_F(TrackCollectionTest, GetTrackIdByLocation) {
    const QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());
    const QString location = tempDir.filePath(QStringLiteral("track.mp3"));
    ASSERT_TRUE(QFile::copy(getTestDir().filePath(kTrackLocationTest1), location));
    EXPECT_FALSE(internalCollection()->getTrackIdByLocation(location).isValid());

    const TrackId trackId = addTrack(location);
    ASSERT_TRUE(trackId.isValid());
    EXPECT_EQ(trackId, internalCollection()->getTrackIdByLocation(location));
    // The library still knows the track if its file is unavailable.
    ASSERT_TRUE(QFile::remove(location));
    EXPECT_EQ(trackId, internalCollection()->getTrackIdByLocation(location));
}

TEST_F(TrackCollectionTest, AutoDJTransitionChanges) {
    const TrackId trackId1 = addTrack(kTrackLocationTest1);
    const TrackId trackId2 = addTrack(kTrackLocationTest2);
    const AutoDJTransition transition{trackId1,
            trackId2,
            mixxx::audio::FramePos(1000.0),
            mixxx::audio::FramePos(2000.0),
            mixxx::audio::FramePos(500.0)};
    const AutoDJTransition reverseTransition{trackId2,
            trackId1,
            mixxx::audio::FramePos(1500.0),
            mixxx::audio::FramePos(2500.0),
            mixxx::audio::FramePos(0.0)};
    const AutoDJTransitionDAO& dao = internalCollection()->getAutoDJTransitionDAO();
    const QList<AutoDJTransition::TrackIds> trackIds = {
            transition.trackIds(), reverseTransition.trackIds()};
    QSignalSpy changedSpy(internalCollection(), &TrackCollection::autoDJTransitionsChanged);

    // Several changes are signaled once.
    ASSERT_TRUE(internalCollection()->saveAutoDJTransitions({transition, reverseTransition}));
    EXPECT_EQ(transition, dao.getTransition(trackId1, trackId2));
    EXPECT_EQ(reverseTransition, dao.getTransition(trackId2, trackId1));
    ASSERT_EQ(1, changedSpy.count());
    EXPECT_EQ(trackIds, changedSpy.at(0).at(0).value<QList<AutoDJTransition::TrackIds>>());

    ASSERT_TRUE(internalCollection()->deleteAutoDJTransitions(trackIds));
    EXPECT_TRUE(dao.getTransitions().isEmpty());
    ASSERT_EQ(2, changedSpy.count());
    EXPECT_EQ(trackIds, changedSpy.at(1).at(0).value<QList<AutoDJTransition::TrackIds>>());
}
