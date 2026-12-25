#include "library/dao/autodjtransitiondao.h"

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <QSqlQuery>

#include "test/librarytest.h"
#include "track/track.h"

namespace {

const QString kTrackLocationTest1 = QStringLiteral("id3-test-data/cover-test-øé~ł€˚-png.mp3");
const QString kTrackLocationTest2 = QStringLiteral("id3-test-data/cover-test-øé~ł€˚-vbr.mp3");
const QString kTrackLocationTest3 = QStringLiteral("id3-test-data/cover-test-øé~ł€˚-jpg.mp3");

AutoDJTransition newTransition(
        TrackId fromTrackId,
        TrackId toTrackId,
        double fadeBeginFrame) {
    return AutoDJTransition{
            fromTrackId,
            toTrackId,
            mixxx::audio::FramePos(fadeBeginFrame),
            mixxx::audio::FramePos(fadeBeginFrame + 882000.25),
            mixxx::audio::FramePos(1323000.5)};
}

} // namespace

class AutoDJTransitionDAOTest : public LibraryTest {
  protected:
    AutoDJTransitionDAOTest()
            : m_trackId1(addTrack(kTrackLocationTest1)),
              m_trackId2(addTrack(kTrackLocationTest2)),
              m_trackId3(addTrack(kTrackLocationTest3)) {
        m_dao.initialize(dbConnection());
    }

    TrackId addTrack(const QString& trackLocation) const {
        const auto pTrack = getOrAddTrackByLocation(getTestDir().filePath(trackLocation));
        EXPECT_NE(nullptr, pTrack);
        return pTrack ? pTrack->getId() : TrackId();
    }

    AutoDJTransitionDAO& dao() {
        return m_dao;
    }

    QList<QVariant> selectRowIds() const {
        QSqlQuery query(dbConnection());
        EXPECT_TRUE(query.exec(QStringLiteral("SELECT id FROM autodj_transitions ORDER BY id")));
        QList<QVariant> ids;
        while (query.next()) {
            ids.append(query.value(0));
        }
        return ids;
    }

    const TrackId m_trackId1;
    const TrackId m_trackId2;
    const TrackId m_trackId3;
    AutoDJTransitionDAO m_dao;
};

TEST_F(AutoDJTransitionDAOTest, SaveAndGet) {
    const auto transition = newTransition(m_trackId1, m_trackId2, 2646000.75);
    ASSERT_TRUE(dao().saveTransition(transition));

    EXPECT_EQ(transition, dao().getTransition(m_trackId1, m_trackId2));
}

TEST_F(AutoDJTransitionDAOTest, GetMissing) {
    EXPECT_EQ(std::nullopt, dao().getTransition(m_trackId1, m_trackId2));
}

TEST_F(AutoDJTransitionDAOTest, SaveAgainUpdatesExistingRow) {
    ASSERT_TRUE(dao().saveTransition(newTransition(m_trackId1, m_trackId2, 1000.0)));
    const auto rowIds = selectRowIds();
    ASSERT_EQ(1, rowIds.size());

    const auto updatedTransition = newTransition(m_trackId1, m_trackId2, 2000.0);
    ASSERT_TRUE(dao().saveTransition(updatedTransition));

    EXPECT_EQ(updatedTransition, dao().getTransition(m_trackId1, m_trackId2));
    // The row must keep its id, because it might be referenced later
    EXPECT_EQ(rowIds, selectRowIds());
}

TEST_F(AutoDJTransitionDAOTest, PairsAreOrdered) {
    const auto forward = newTransition(m_trackId1, m_trackId2, 1000.0);
    const auto backward = newTransition(m_trackId2, m_trackId1, 2000.0);
    const auto repeat = newTransition(m_trackId1, m_trackId1, 3000.0);
    ASSERT_TRUE(dao().saveTransition(forward));
    ASSERT_TRUE(dao().saveTransition(backward));
    ASSERT_TRUE(dao().saveTransition(repeat));

    EXPECT_EQ(forward, dao().getTransition(m_trackId1, m_trackId2));
    EXPECT_EQ(backward, dao().getTransition(m_trackId2, m_trackId1));
    EXPECT_EQ(repeat, dao().getTransition(m_trackId1, m_trackId1));
}

TEST_F(AutoDJTransitionDAOTest, GetTransitions) {
    EXPECT_TRUE(dao().getTransitions().isEmpty());

    const auto forward = newTransition(m_trackId1, m_trackId2, 1000.0);
    const auto backward = newTransition(m_trackId2, m_trackId1, 2000.0);
    ASSERT_TRUE(dao().saveTransition(forward));
    ASSERT_TRUE(dao().saveTransition(backward));

    EXPECT_THAT(dao().getTransitions(), testing::UnorderedElementsAre(forward, backward));
}

TEST_F(AutoDJTransitionDAOTest, DeleteTransition) {
    const auto backward = newTransition(m_trackId2, m_trackId1, 2000.0);
    ASSERT_TRUE(dao().saveTransition(newTransition(m_trackId1, m_trackId2, 1000.0)));
    ASSERT_TRUE(dao().saveTransition(backward));

    EXPECT_TRUE(dao().deleteTransition(m_trackId1, m_trackId2));

    EXPECT_EQ(std::nullopt, dao().getTransition(m_trackId1, m_trackId2));
    EXPECT_EQ(backward, dao().getTransition(m_trackId2, m_trackId1));
    // Deleting a missing transition is not an error
    EXPECT_TRUE(dao().deleteTransition(m_trackId1, m_trackId2));
}

TEST_F(AutoDJTransitionDAOTest, PurgeTracksDeletesTransitionsFromAndToTrack) {
    const auto remaining = newTransition(m_trackId3, m_trackId1, 3000.0);
    ASSERT_TRUE(dao().saveTransition(newTransition(m_trackId1, m_trackId2, 1000.0)));
    ASSERT_TRUE(dao().saveTransition(newTransition(m_trackId2, m_trackId3, 2000.0)));
    ASSERT_TRUE(dao().saveTransition(remaining));

    trackCollectionManager()->purgeTracks({TrackRef::fromFilePath(
            getTestDir().filePath(kTrackLocationTest2), m_trackId2)});

    EXPECT_EQ(std::nullopt, dao().getTransition(m_trackId1, m_trackId2));
    EXPECT_EQ(std::nullopt, dao().getTransition(m_trackId2, m_trackId3));
    EXPECT_EQ(remaining, dao().getTransition(m_trackId3, m_trackId1));
}
