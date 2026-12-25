#include "library/autodj/autodjtransitionimporter.h"

#include <gtest/gtest.h>

#include "test/librarytest.h"
#include "track/track.h"

using mixxx::autodjtransitionfile::TrackLocation;
using mixxx::autodjtransitionfile::Transition;

namespace {

const QString kPath1 = QStringLiteral("cover-test-øé~ł€˚-png.mp3");
const QString kPath2 = QStringLiteral("cover-test-øé~ł€˚-jpg.mp3");
const QString kFolderOnOtherDevice = QStringLiteral("/other device/Music");

} // namespace

class AutoDJTransitionImporterTest : public LibraryTest {
  protected:
    AutoDJTransitionImporterTest()
            : m_folder(getTestDir().filePath(QStringLiteral("id3-test-data"))),
              m_pTrack1(addTrack(kPath1)),
              m_pTrack2(addTrack(kPath2)) {
    }

    TrackPointer addTrack(const QString& path) const {
        TrackPointer pTrack = getOrAddTrackByLocation(QDir(m_folder).filePath(path));
        EXPECT_TRUE(pTrack);
        if (pTrack) {
            pTrack->setDuration(100.0);
        }
        return pTrack;
    }

    // The positions are not whole frames.
    AutoDJTransition newTransition(double startSecond) const {
        return AutoDJTransition{m_pTrack1->getId(),
                m_pTrack2->getId(),
                mixxx::audio::FramePos(60.0 * m_pTrack1->getSampleRate() + 1.0 / 3.0),
                mixxx::audio::FramePos(80.0 * m_pTrack1->getSampleRate() + 1.0 / 7.0),
                mixxx::audio::FramePos(startSecond * m_pTrack2->getSampleRate())};
    }

    const QString m_folder;
    const TrackPointer m_pTrack1;
    const TrackPointer m_pTrack2;
};

TEST_F(AutoDJTransitionImporterTest, ExportAndImport) {
    ASSERT_EQ(DirectoryDAO::AddResult::Ok,
            trackCollectionManager()->addDirectory(mixxx::FileInfo(m_folder)));
    ASSERT_TRUE(internalCollection()->saveAutoDJTransitions({newTransition(30)}));
    const QList<Transition> transitions =
            mixxx::autodjtransitionfile::readFromLibrary(*trackCollectionManager());
    ASSERT_EQ(1, transitions.size());
    EXPECT_EQ((TrackLocation{m_folder, kPath1}), transitions.first().fromTrack);
    EXPECT_EQ((TrackLocation{m_folder, kPath2}), transitions.first().toTrack);
    EXPECT_DOUBLE_EQ(30, transitions.first().seconds.start);

    const AutoDJTransitionImporter importer(trackCollectionManager(), transitions);
    EXPECT_TRUE(importer.missingFolders().isEmpty());
    EXPECT_EQ(1, importer.result().unchangedCount);
    EXPECT_TRUE(importer.result().changedTransitions.isEmpty());

    ASSERT_TRUE(internalCollection()->saveAutoDJTransitions({newTransition(31)}));
    EXPECT_EQ(0, importer.result().unchangedCount);
    ASSERT_EQ(1, importer.result().changedTransitions.size());

    ASSERT_TRUE(internalCollection()->deleteAutoDJTransitions({newTransition(30).trackIds()}));
    EXPECT_TRUE(importer.result().changedTransitions.isEmpty());
    ASSERT_EQ(1, importer.result().newTransitions.size());
    const AutoDJTransition imported = importer.result().newTransitions.first();
    EXPECT_EQ(newTransition(30).trackIds(), imported.trackIds());
    EXPECT_NEAR(newTransition(30).fadeBeginPosition.value(),
            imported.fadeBeginPosition.value(),
            1e-6);
    EXPECT_NEAR(newTransition(30).fadeEndPosition.value(),
            imported.fadeEndPosition.value(),
            1e-6);
}

TEST_F(AutoDJTransitionImporterTest, ExportTrackOutsideOfMusicFolders) {
    ASSERT_TRUE(internalCollection()->saveAutoDJTransitions({newTransition(30)}));
    const QList<Transition> transitions =
            mixxx::autodjtransitionfile::readFromLibrary(*trackCollectionManager());
    ASSERT_EQ(1, transitions.size());
    EXPECT_EQ((TrackLocation{QString(), m_pTrack1->getLocation()}), transitions.first().fromTrack);

    const AutoDJTransitionImporter importer(trackCollectionManager(), transitions);
    EXPECT_EQ(1, importer.result().unchangedCount);
}

TEST_F(AutoDJTransitionImporterTest, ReplaceFolder) {
    const TrackLocation track1{kFolderOnOtherDevice, kPath1};
    const TrackLocation track2{kFolderOnOtherDevice, kPath2};
    const TrackLocation missingTrack{kFolderOnOtherDevice, QStringLiteral("missing.mp3")};
    AutoDJTransitionImporter importer(trackCollectionManager(),
            {Transition{track1, track2, {60, 80, 30}},
                    Transition{track2, missingTrack, {60, 80, 30}}});
    EXPECT_EQ(QStringList{kFolderOnOtherDevice}, importer.missingFolders());
    EXPECT_EQ(2, importer.result().missingTracksCount);

    // The path below the folder must be the same.
    EXPECT_FALSE(importer.replaceFolder(kFolderOnOtherDevice, getTestDir().path()));
    EXPECT_EQ(QStringList{kFolderOnOtherDevice}, importer.missingFolders());

    EXPECT_TRUE(importer.replaceFolder(kFolderOnOtherDevice, m_folder));
    EXPECT_TRUE(importer.missingFolders().isEmpty());
    const AutoDJTransitionImporter::Result result = importer.result();
    ASSERT_EQ(1, result.newTransitions.size());
    EXPECT_EQ(m_pTrack1->getId(), result.newTransitions.first().fromTrackId);
    EXPECT_EQ(m_pTrack2->getId(), result.newTransitions.first().toTrackId);
    EXPECT_EQ(1, result.missingTracksCount);
    EXPECT_EQ(QStringList{QDir(m_folder).filePath(missingTrack.path)}, result.missingTracks);
}

TEST_F(AutoDJTransitionImporterTest, SkipUnfitTransitions) {
    const TrackLocation track1{m_folder, kPath1};
    const TrackLocation track2{m_folder, kPath2};
    const AutoDJTransitionImporter importer(trackCollectionManager(),
            {Transition{track1, track2, {-1, 80, 30}},
                    Transition{track1, track2, {80, 60, 30}},
                    Transition{track1, track2, {60, 101, 30}},
                    Transition{track1, track2, {60, 1e308, 30}},
                    // The to track would end during the fade.
                    Transition{track1, track2, {60, 80, 90}}});
    EXPECT_EQ(5, importer.result().unfitCount);
    EXPECT_TRUE(importer.result().newTransitions.isEmpty());
}
