#include "library/trackcollection.h"

#include <gtest/gtest.h>

#include <QSignalSpy>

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

TEST_F(TrackCollectionTest, AutoDJTransitionChanges) {
    const TrackId fromTrackId = addTrack(kTrackLocationTest1);
    const TrackId toTrackId = addTrack(kTrackLocationTest2);
    const AutoDJTransition transition{fromTrackId,
            toTrackId,
            mixxx::audio::FramePos(1000.0),
            mixxx::audio::FramePos(2000.0),
            mixxx::audio::FramePos(500.0)};
    QSignalSpy changedSpy(internalCollection(), &TrackCollection::autoDJTransitionChanged);

    ASSERT_TRUE(internalCollection()->saveAutoDJTransition(transition));
    EXPECT_EQ(transition,
            internalCollection()->getAutoDJTransitionDAO().getTransition(
                    fromTrackId, toTrackId));
    ASSERT_EQ(1, changedSpy.count());
    EXPECT_EQ(fromTrackId, changedSpy.at(0).at(0).value<TrackId>());
    EXPECT_EQ(toTrackId, changedSpy.at(0).at(1).value<TrackId>());

    ASSERT_TRUE(internalCollection()->deleteAutoDJTransition(fromTrackId, toTrackId));
    EXPECT_EQ(std::nullopt,
            internalCollection()->getAutoDJTransitionDAO().getTransition(
                    fromTrackId, toTrackId));
    ASSERT_EQ(2, changedSpy.count());
    EXPECT_EQ(fromTrackId, changedSpy.at(1).at(0).value<TrackId>());
    EXPECT_EQ(toTrackId, changedSpy.at(1).at(1).value<TrackId>());
}
