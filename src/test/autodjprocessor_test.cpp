#include "library/autodj/autodjprocessor.h"

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <QLineEdit>
#include <QScopedPointer>
#include <QSignalSpy>
#include <QString>
#include <QTableView>
#include <QTest>

#include "control/controllinpotmeter.h"
#include "control/controlpotmeter.h"
#include "control/controlpushbutton.h"
#include "engine/engine.h"
#include "library/autodj/autodjpositiondelegate.h"
#include "library/autodj/autodjtransitioneditormodel.h"
#include "library/autodj/autodjtransitionpreview.h"
#include "library/autodj/dlgautodjtransitions.h"
#include "library/dao/trackschema.h"
#include "library/overviewcache.h"
#include "library/playlisttablemodel.h"
#include "mixer/basetrackplayer.h"
#include "mixer/playerinfo.h"
#include "mixer/playermanager.h"
#include "sources/soundsourceproxy.h"
#include "test/librarytest.h"
#include "track/track.h"
#include "util/fpclassify.h"
#include "waveform/renderers/waveformsignalcolors.h"
#include "widget/wautodjtransitiontimeline.h"

using ::testing::_;
using ::testing::AnyNumber;
using ::testing::Matcher;
using ::testing::Return;

namespace {
const int kDefaultTransitionTime = 10;
const mixxx::audio::ChannelCount kChannelCount = mixxx::kEngineChannelOutputCount;
const QString kTrackLocationTest = QStringLiteral("id3-test-data/cover-test-øé~ł€˚-png.mp3");
const QString kOtherTrackLocationTest = QStringLiteral("id3-test-data/cover-test-øé~ł€˚-jpg.mp3");
const QString kAppGroup = QStringLiteral("[App]");
} // namespace

class FakeMixer {
  public:
    FakeMixer()
            : crossfader(ConfigKey("[Master]", "crossfader"), -1.0, 1.0),
              crossfaderReverse(ConfigKey("[Mixer Profile]", "xFaderReverse")),
              crossfaderMode(ConfigKey("[Mixer Profile]", "xFaderMode")),
              crossfaderCurve(ConfigKey("[Mixer Profile]", "xFaderCurve")),
              crossfaderCalibration(ConfigKey("[Mixer Profile]", "xFaderCalibration")),
              headphonesEnabled(ConfigKey("[Master]", "headEnabled")) {
        crossfaderReverse.setButtonMode(mixxx::control::ButtonMode::Toggle);
        crossfaderCurve.set(1.0);
        crossfaderCalibration.set(1.0);
        headphonesEnabled.set(1.0);
    }

    ControlPotmeter crossfader;
    ControlPushButton crossfaderReverse;
    ControlObject crossfaderMode;
    ControlObject crossfaderCurve;
    ControlObject crossfaderCalibration;
    ControlObject headphonesEnabled;
};

class FakeDeck : public BaseTrackPlayer {
  public:
    FakeDeck(const QString& group, EngineChannel::ChannelOrientation orient)
            : BaseTrackPlayer(NULL, group),
              trackSamples(ConfigKey(group, "track_samples")),
              samplerate(ConfigKey(group, "track_samplerate")),
              rateratio(ConfigKey(group, "rate_ratio"), true, false, false, 1.0),
              playposition(ConfigKey(group, "playposition"), 0.0, 1.0, 0, 0, true),
              play(ConfigKey(group, "play")),
              repeat(ConfigKey(group, "repeat")),
              pregain(ConfigKey(group, "pregain")),
              quantize(ConfigKey(group, "quantize")),
              introStartPos(ConfigKey(group, "intro_start_position")),
              introEndPos(ConfigKey(group, "intro_end_position")),
              outroStartPos(ConfigKey(group, "outro_start_position")),
              outroEndPos(ConfigKey(group, "outro_end_position")),
              orientation(ConfigKey(group, "orientation")),
              transitionStartPos(ConfigKey(group, "autodj_transition_start_position")),
              transitionEndPos(ConfigKey(group, "autodj_transition_end_position")) {
        play.setButtonMode(mixxx::control::ButtonMode::Toggle);
        repeat.setButtonMode(mixxx::control::ButtonMode::Toggle);
        outroStartPos.set(Cue::kNoPosition);
        outroEndPos.set(Cue::kNoPosition);
        orientation.set(orient);
        transitionStartPos.set(Cue::kNoPosition);
        transitionEndPos.set(Cue::kNoPosition);
    }

    void fakeTrackLoadedEvent(TrackPointer pTrack) {
        loadedTrack = pTrack;
        trackSamples.set(pTrack->getDuration() * pTrack->getSampleRate() * 2);
        samplerate.set(pTrack->getSampleRate());
        emit newTrackLoaded(pTrack);
    }

    void fakeTrackLoadFailedEvent(TrackPointer pTrack) {
        // The real EngineBuffer ejects the track first which clears a variety
        // of controls (play, track_samples, track_samplerate, playposition,
        // etc.).
        fakeUnloadingTrackEvent(pTrack);
    }

    void fakeUnloadingTrackEvent(TrackPointer pTrack) {
        play.set(0.0);
        emit loadingTrack(TrackPointer(), pTrack);
        loadedTrack.reset();
        emit playerEmpty();
    }

    TrackPointer getLoadedTrack() const override {
        return loadedTrack;
    }

    void setupEqControls() override{};

    // This method emulates requesting a track load to a player and emits no
    // signals. Normally, the reader thread attempts to load the file and emits
    // a success or failure signal. To simulate a load success, call
    // fakeTrackLoadedEvent. To simulate a failure, call
    // fakeTrackLoadFailedEvent.
    void slotLoadTrack(TrackPointer pTrack,
#ifdef __STEM__
            mixxx::StemChannelSelection,
#endif
            bool bPlay) override {
        loadedTrack = pTrack;
        samplerate.set(pTrack->getSampleRate());
        play.set(bPlay);
    }

    void slotEjectTrack(double val) override {
        if (val > 0) {
            loadedTrack = nullptr;
        }
    }

    MOCK_METHOD1(slotCloneFromGroup, void(const QString& group));
    MOCK_METHOD0(slotCloneDeck, void());

    TrackPointer loadedTrack;
    ControlObject trackSamples;
    ControlObject samplerate;
    ControlObject rateratio;
    ControlLinPotmeter playposition;
    ControlPushButton play;
    ControlPushButton repeat;
    ControlObject pregain;
    ControlPushButton quantize;
    ControlObject introStartPos;
    ControlObject introEndPos;
    ControlObject outroStartPos;
    ControlObject outroEndPos;
    ControlObject orientation;
    ControlObject transitionStartPos;
    ControlObject transitionEndPos;
};

class MockPlayerManager : public PlayerManagerInterface {
  public:
    MockPlayerManager()
            : numDecks(ConfigKey(kAppGroup, QStringLiteral("num_decks")), true),
              numSamplers(ConfigKey(kAppGroup, QStringLiteral("num_samplers")), true),
              numPreviewDecks(ConfigKey(kAppGroup, QStringLiteral("num_preview_decks")),
                      true) {
    }

    virtual ~MockPlayerManager() {
    }

    MOCK_CONST_METHOD1(getPlayer, BaseTrackPlayer*(const QString&));
    MOCK_CONST_METHOD1(getPlayer, BaseTrackPlayer*(const ChannelHandle&));
    MOCK_CONST_METHOD1(getDeckBase, BaseTrackPlayer*(int));
    MOCK_CONST_METHOD1(getPreviewDeck, PreviewDeck*(int));
    MOCK_CONST_METHOD1(getSampler, Sampler*(int));

    int numberOfDecks() const {
        return static_cast<int>(numDecks.get());
    }

    int numberOfSamplers() const {
        return static_cast<int>(numSamplers.get());
    }

    int numberOfPreviewDecks() const {
        return static_cast<int>(numPreviewDecks.get());
    }

    ControlObject numDecks;
    ControlObject numSamplers;
    ControlObject numPreviewDecks;
};

class MockAutoDJProcessor : public AutoDJProcessor {
  public:
    MockAutoDJProcessor(QObject* pParent,
                        UserSettingsPointer pConfig,
                        PlayerManagerInterface* pPlayerManager,
                        TrackCollectionManager* pTrackCollectionManager,
                        int iAutoDJPlaylistId)
            : AutoDJProcessor(pParent, pConfig, pPlayerManager,
                              pTrackCollectionManager, iAutoDJPlaylistId) {
    }

    virtual ~MockAutoDJProcessor() {
    }

    MOCK_METHOD3(emitLoadTrackToPlayer, void(TrackPointer, const QString&, bool));
    MOCK_METHOD1(emitAutoDJStateChanged, void(AutoDJProcessor::AutoDJState));
};

class AutoDJProcessorTest : public LibraryTest {
  protected:
    TrackPointer newTestTrack(TrackId trackId = {}) const {
        TrackPointer pTrack(
                Track::newDummy(getTestDir().filePath(kTrackLocationTest), trackId));
        EXPECT_EQ(
                SoundSourceProxy::UpdateTrackFromSourceResult::MetadataImportedAndUpdated,
                SoundSourceProxy(pTrack).updateTrackFromSource(
                        SoundSourceProxy::UpdateTrackFromSourceMode::Once,
                        SyncTrackMetadataParams{}));
        return pTrack;
    }

    AutoDJProcessorTest()
            : deck1("[Channel1]", EngineChannel::LEFT),
              deck2("[Channel2]", EngineChannel::RIGHT),
              deck3("[Channel3]", EngineChannel::LEFT),
              deck4("[Channel4]", EngineChannel::RIGHT),
              previewDeck2("[PreviewDeck2]", EngineChannel::CENTER),
              previewDeck3("[PreviewDeck3]", EngineChannel::CENTER) {
        qRegisterMetaType<TrackPointer>("TrackPointer");

        PlaylistDAO& playlistDao = internalCollection()->getPlaylistDAO();
        m_iAutoDJPlaylistId = playlistDao.getPlaylistIdFromName(AUTODJ_TABLE);
        // If the AutoDJ playlist does not exist yet then create it.
        if (m_iAutoDJPlaylistId < 0) {
            m_iAutoDJPlaylistId = playlistDao.createPlaylist(
                    AUTODJ_TABLE, PlaylistDAO::PLHT_AUTO_DJ);
        }

        pPlayerManager.reset(new MockPlayerManager());
        PlayerInfo::create();

        // Setup 4 fake decks.
        ON_CALL(*pPlayerManager, getDeckBase(0))
                .WillByDefault(Return(&deck1));
        ON_CALL(*pPlayerManager, getDeckBase(1))
                .WillByDefault(Return(&deck2));
        ON_CALL(*pPlayerManager, getDeckBase(2))
                .WillByDefault(Return(&deck3));
        ON_CALL(*pPlayerManager, getDeckBase(3))
                .WillByDefault(Return(&deck4));
        pPlayerManager->numDecks.set(4);

        EXPECT_CALL(*pPlayerManager, getDeckBase(0)).Times(1);
        EXPECT_CALL(*pPlayerManager, getDeckBase(1)).Times(1);
        EXPECT_CALL(*pPlayerManager, getDeckBase(2)).Times(1);
        EXPECT_CALL(*pPlayerManager, getDeckBase(3)).Times(1);

        EXPECT_CALL(*pPlayerManager,
                getPlayer(Matcher<const QString&>(QStringLiteral("[PreviewDeck2]"))))
                .Times(AnyNumber())
                .WillRepeatedly(Return(&previewDeck2));
        EXPECT_CALL(*pPlayerManager,
                getPlayer(Matcher<const QString&>(QStringLiteral("[PreviewDeck3]"))))
                .Times(AnyNumber())
                .WillRepeatedly(Return(&previewDeck3));

        pProcessor.reset(new MockAutoDJProcessor(nullptr,
                config(),
                pPlayerManager.data(),
                trackCollectionManager(),
                m_iAutoDJPlaylistId));
    }

    virtual ~AutoDJProcessorTest() {
        PlayerInfo::destroy();
    }

    TrackId addTrackToCollection(const QString& trackLocation) {
        TrackPointer pTrack =
                getOrAddTrackByLocation(getTestDir().filePath(trackLocation));
        return pTrack ? pTrack->getId() : TrackId();
    }

    TrackPointer addTrackToCollectionWithDuration(
            const QString& trackLocation, double durationSeconds) {
        TrackPointer pTrack =
                getOrAddTrackByLocation(getTestDir().filePath(trackLocation));
        EXPECT_TRUE(pTrack);
        if (pTrack) {
            pTrack->setDuration(durationSeconds);
        }
        return pTrack;
    }

    void saveCustomTransition(const TrackPointer& pFromTrack,
            const TrackPointer& pToTrack,
            double fadeBeginSecond,
            double fadeEndSecond,
            double startSecond) {
        const double fromSampleRate = pFromTrack->getSampleRate();
        const double toSampleRate = pToTrack->getSampleRate();
        EXPECT_TRUE(internalCollection()->saveAutoDJTransitions(
                {AutoDJTransition{pFromTrack->getId(),
                        pToTrack->getId(),
                        mixxx::audio::FramePos(fadeBeginSecond * fromSampleRate),
                        mixxx::audio::FramePos(fadeEndSecond * fromSampleRate),
                        mixxx::audio::FramePos(startSecond * toSampleRate)}}));
    }

    // Plays pFromTrack on deck 1, enables Auto DJ with pToTrack in the queue
    // and loads it on deck 2, which calculates the transition.
    void enableAutoDJAndLoadNextTrack(
            const TrackPointer& pFromTrack, const TrackPointer& pToTrack) {
        mixer.crossfader.set(-1.0);
        deck1.slotLoadTrack(pFromTrack,
#ifdef __STEM__
                mixxx::StemChannelSelection(),
#endif
                true);
        deck1.fakeTrackLoadedEvent(pFromTrack);
        pProcessor->getTableModel()->appendTrack(pToTrack->getId());

        EXPECT_CALL(*pProcessor, emitAutoDJStateChanged(AutoDJProcessor::ADJ_IDLE));
        EXPECT_CALL(*pProcessor, emitLoadTrackToPlayer(_, QString("[Channel2]"), false));
        EXPECT_EQ(AutoDJProcessor::ADJ_OK, pProcessor->toggleAutoDJ(true));

        deck2.slotLoadTrack(pToTrack,
#ifdef __STEM__
                mixxx::StemChannelSelection(),
#endif
                false);
        deck2.fakeTrackLoadedEvent(pToTrack);
        EXPECT_EQ(AutoDJProcessor::ADJ_IDLE, pProcessor->getState());
    }

    FakeMixer mixer;
    FakeDeck deck1;
    FakeDeck deck2;
    FakeDeck deck3;
    FakeDeck deck4;
    FakeDeck previewDeck2;
    FakeDeck previewDeck3;
    QScopedPointer<MockPlayerManager> pPlayerManager;
    int m_iAutoDJPlaylistId;
    QScopedPointer<MockAutoDJProcessor> pProcessor;
};

TEST_F(AutoDJProcessorTest, FullIntroOutro_LongerIntro) {
    pProcessor->setTransitionMode(AutoDJProcessor::TransitionMode::FullIntroOutro);

    TrackId testId = addTrackToCollection(kTrackLocationTest);
    ASSERT_TRUE(testId.isValid());

    // Crossfader starts on the left.
    mixer.crossfader.set(-1.0);
    // Pretend a track is playing on deck 1.
    TrackPointer pTrack = newTestTrack();
    // Pretend that track is 1 minute and 40 seconds long.
    pTrack->setDuration(100);
    // Load track and mark it playing.
    deck1.slotLoadTrack(pTrack,
#ifdef __STEM__
            mixxx::StemChannelSelection(),
#endif
            true);
    // Indicate the track loaded successfully.
    deck1.fakeTrackLoadedEvent(pTrack);

    PlaylistTableModel* pAutoDJTableModel = pProcessor->getTableModel();
    pAutoDJTableModel->appendTrack(testId);

    EXPECT_EQ(AutoDJProcessor::ADJ_DISABLED, pProcessor->getState());

    EXPECT_CALL(*pProcessor, emitLoadTrackToPlayer(_, QString("[Channel2]"), false));
    EXPECT_CALL(*pProcessor, emitAutoDJStateChanged(AutoDJProcessor::ADJ_IDLE));

    // Enable AutoDJ, we immediately transition into IDLE and request a track
    // load on deck2.
    AutoDJProcessor::AutoDJError err = pProcessor->toggleAutoDJ(true);
    EXPECT_EQ(AutoDJProcessor::ADJ_OK, err);
    EXPECT_EQ(AutoDJProcessor::ADJ_IDLE, pProcessor->getState());

    // Pretend the track load succeeds.
    deck2.slotLoadTrack(pTrack,
#ifdef __STEM__
            mixxx::StemChannelSelection(),
#endif
            false);

    // Set intro + outro cues. Outro is 10 seconds long; intro is 30 seconds.
    const double kSamplesPerSecond = kChannelCount * pTrack->getSampleRate();
    deck1.outroStartPos.set(60 * kSamplesPerSecond);
    deck1.outroEndPos.set(70 * kSamplesPerSecond);
    deck2.introStartPos.set(10 * kSamplesPerSecond);
    deck2.introEndPos.set(40 * kSamplesPerSecond);

    // AutoDJProcessor calculates the transition when the newTrackLoaded signal
    // is emitted.
    deck2.fakeTrackLoadedEvent(pTrack);
    // The incoming track should seek to the intro start
    EXPECT_DOUBLE_EQ(0.1, deck2.playposition.get());

    // No change to the mode, crossfader or play states.
    EXPECT_EQ(AutoDJProcessor::ADJ_IDLE, pProcessor->getState());
    EXPECT_DOUBLE_EQ(-1.0, mixer.crossfader.get());
    EXPECT_DOUBLE_EQ(1.0, deck1.play.get());
    EXPECT_DOUBLE_EQ(0.0, deck2.play.get());

    EXPECT_CALL(*pProcessor, emitAutoDJStateChanged(AutoDJProcessor::ADJ_LEFT_FADING));

    // Seek the outgoing track to where outro start cue is placed. It should
    // start fading.
    deck1.playposition.set(0.6);
    EXPECT_EQ(AutoDJProcessor::ADJ_LEFT_FADING, pProcessor->getState());

    EXPECT_DOUBLE_EQ(0.1, deck2.playposition.get());

    EXPECT_DOUBLE_EQ(1.0, deck1.play.get());
    EXPECT_DOUBLE_EQ(1.0, deck2.play.get());

    deck1.playposition.set(0.7);
    deck1.play.set(0.0);

    // Expect that we will transition into IDLE mode and request a track load on deck1.
    EXPECT_CALL(*pProcessor, emitAutoDJStateChanged(AutoDJProcessor::ADJ_IDLE));
    EXPECT_CALL(*pProcessor, emitLoadTrackToPlayer(_, QString("[Channel1]"), false));

    // Advance track to the point where crossfading should be over (intro end)
    deck2.playposition.set(0.4);
    EXPECT_EQ(AutoDJProcessor::ADJ_IDLE, pProcessor->getState());
    EXPECT_DOUBLE_EQ(1.0, mixer.crossfader.get());
}

TEST_F(AutoDJProcessorTest, FullIntroOutro_LongerOutro) {
    pProcessor->setTransitionMode(AutoDJProcessor::TransitionMode::FullIntroOutro);

    TrackId testId = addTrackToCollection(kTrackLocationTest);
    ASSERT_TRUE(testId.isValid());

    // Crossfader starts on the left.
    mixer.crossfader.set(-1.0);
    // Pretend a track is playing on deck 1.
    TrackPointer pTrack = newTestTrack();
    // Pretend that track is 1 minute and 40 seconds long.
    pTrack->setDuration(100);
    // Load track and mark it playing.
    deck1.slotLoadTrack(pTrack,
#ifdef __STEM__
            mixxx::StemChannelSelection(),
#endif
            true);
    // Indicate the track loaded successfully.
    deck1.fakeTrackLoadedEvent(pTrack);

    PlaylistTableModel* pAutoDJTableModel = pProcessor->getTableModel();
    pAutoDJTableModel->appendTrack(testId);

    EXPECT_EQ(AutoDJProcessor::ADJ_DISABLED, pProcessor->getState());
    EXPECT_CALL(*pProcessor, emitLoadTrackToPlayer(_, QString("[Channel2]"), false));

    // Enable AutoDJ, we immediately transition into IDLE and request a track
    // load on deck2.
    AutoDJProcessor::AutoDJError err = pProcessor->toggleAutoDJ(true);
    EXPECT_EQ(AutoDJProcessor::ADJ_OK, err);
    EXPECT_EQ(AutoDJProcessor::ADJ_IDLE, pProcessor->getState());

    // Pretend the track load succeeds.
    deck2.slotLoadTrack(pTrack,
#ifdef __STEM__
            mixxx::StemChannelSelection(),
#endif
            false);

    // Set intro + outro cues. Outro is 20 seconds long; intro is 10 seconds.
    const double kSamplesPerSecond = kChannelCount * pTrack->getSampleRate();
    deck1.outroStartPos.set(70 * kSamplesPerSecond);
    deck1.outroEndPos.set(90 * kSamplesPerSecond);
    deck2.introStartPos.set(10 * kSamplesPerSecond);
    deck2.introEndPos.set(20 * kSamplesPerSecond);

    // AutoDJProcessor calculates the transition when the newTrackLoaded signal
    // is emitted.
    deck2.fakeTrackLoadedEvent(pTrack);

    // The incoming track should be at intro start
    EXPECT_DOUBLE_EQ(0.1, deck2.playposition.get());

    // No change to the mode, crossfader or play states.
    EXPECT_EQ(AutoDJProcessor::ADJ_IDLE, pProcessor->getState());
    EXPECT_DOUBLE_EQ(-1.0, mixer.crossfader.get());
    EXPECT_DOUBLE_EQ(1.0, deck1.play.get());
    EXPECT_DOUBLE_EQ(0.0, deck2.play.get());

    // Seek the outgoing track to where outro start cue is placed. It should not
    // be fading yet.
    deck1.playposition.set(0.7);
    EXPECT_EQ(AutoDJProcessor::ADJ_IDLE, pProcessor->getState());

    // Seek the outgoing track to where the transition should start
    // outro end (90 s) - intro length (10 s)
    deck1.playposition.set(0.8);
    EXPECT_EQ(AutoDJProcessor::ADJ_LEFT_FADING, pProcessor->getState());

    EXPECT_DOUBLE_EQ(0.1, deck2.playposition.get());

    EXPECT_DOUBLE_EQ(1.0, deck1.play.get());
    EXPECT_DOUBLE_EQ(1.0, deck2.play.get());

    deck1.playposition.set(0.9);
    deck1.play.set(0.0);

    // Expect that we will transition into IDLE mode and request a track load on deck1.
    EXPECT_CALL(*pProcessor, emitAutoDJStateChanged(AutoDJProcessor::ADJ_IDLE));
    EXPECT_CALL(*pProcessor, emitLoadTrackToPlayer(_, QString("[Channel1]"), false));

    // Advance track to the point where crossfading should be over.
    deck2.playposition.set(0.2);
    EXPECT_EQ(AutoDJProcessor::ADJ_IDLE, pProcessor->getState());
    EXPECT_DOUBLE_EQ(1.0, mixer.crossfader.get());
}

TEST_F(AutoDJProcessorTest, FadeAtOutroStart_LongerIntro) {
    pProcessor->setTransitionMode(AutoDJProcessor::TransitionMode::FadeAtOutroStart);

    TrackId testId = addTrackToCollection(kTrackLocationTest);
    ASSERT_TRUE(testId.isValid());

    // Crossfader starts on the left.
    mixer.crossfader.set(-1.0);
    // Pretend a track is playing on deck 1.
    TrackPointer pTrack = newTestTrack();
    // Pretend that track is 1 minute and 40 seconds long.
    pTrack->setDuration(100);
    // Load track and mark it playing.
    deck1.slotLoadTrack(pTrack,
#ifdef __STEM__
            mixxx::StemChannelSelection(),
#endif
            true);
    // Indicate the track loaded successfully.
    deck1.fakeTrackLoadedEvent(pTrack);

    PlaylistTableModel* pAutoDJTableModel = pProcessor->getTableModel();
    pAutoDJTableModel->appendTrack(testId);

    EXPECT_EQ(AutoDJProcessor::ADJ_DISABLED, pProcessor->getState());
    EXPECT_CALL(*pProcessor, emitLoadTrackToPlayer(_, QString("[Channel2]"), false));

    // Enable AutoDJ, we immediately transition into IDLE and request a track
    // load on deck2.
    AutoDJProcessor::AutoDJError err = pProcessor->toggleAutoDJ(true);
    EXPECT_EQ(AutoDJProcessor::ADJ_OK, err);
    EXPECT_EQ(AutoDJProcessor::ADJ_IDLE, pProcessor->getState());

    // Pretend the track load succeeds.
    deck2.slotLoadTrack(pTrack,
#ifdef __STEM__
            mixxx::StemChannelSelection(),
#endif
            false);

    // Set intro + outro cues. Outro is 10 seconds long; intro is 20 seconds.
    const double kSamplesPerSecond = kChannelCount * pTrack->getSampleRate();
    deck1.outroStartPos.set(80 * kSamplesPerSecond);
    deck1.outroEndPos.set(90 * kSamplesPerSecond);
    deck2.introStartPos.set(10 * kSamplesPerSecond);
    deck2.introEndPos.set(30 * kSamplesPerSecond);

    // AutoDJProcessor calculates the transition when the newTrackLoaded signal
    // is emitted.
    deck2.fakeTrackLoadedEvent(pTrack);

    // The incoming track should be at intro start
    EXPECT_DOUBLE_EQ(0.1, deck2.playposition.get());

    // No change to the mode, crossfader or play states.
    EXPECT_EQ(AutoDJProcessor::ADJ_IDLE, pProcessor->getState());
    EXPECT_DOUBLE_EQ(-1.0, mixer.crossfader.get());
    EXPECT_DOUBLE_EQ(1.0, deck1.play.get());
    EXPECT_DOUBLE_EQ(0.0, deck2.play.get());

    // Seek the outgoing track to where outro start cue is placed. It should
    // start fading.
    deck1.playposition.set(0.8);
    EXPECT_EQ(AutoDJProcessor::ADJ_LEFT_FADING, pProcessor->getState());

    EXPECT_DOUBLE_EQ(0.1, deck2.playposition.get());

    EXPECT_DOUBLE_EQ(1.0, deck1.play.get());
    EXPECT_DOUBLE_EQ(1.0, deck2.play.get());

    // Seek the outgoing track to where fading should end
    deck1.playposition.set(0.90);
    deck1.play.set(0.0);

    // Expect that we will transition into IDLE mode and request a track load on deck1.
    EXPECT_CALL(*pProcessor, emitAutoDJStateChanged(AutoDJProcessor::ADJ_IDLE));
    EXPECT_CALL(*pProcessor, emitLoadTrackToPlayer(_, QString("[Channel1]"), false));

    // Advance track to the point where crossfading should be over.
    deck2.playposition.set(0.3);
    EXPECT_EQ(AutoDJProcessor::ADJ_IDLE, pProcessor->getState());
    EXPECT_DOUBLE_EQ(1.0, mixer.crossfader.get());
}

TEST_F(AutoDJProcessorTest, FadeAtOutroStart_LongerOutro) {
    pProcessor->setTransitionMode(AutoDJProcessor::TransitionMode::FadeAtOutroStart);

    TrackId testId = addTrackToCollection(kTrackLocationTest);
    ASSERT_TRUE(testId.isValid());

    // Crossfader starts on the left.
    mixer.crossfader.set(-1.0);
    // Pretend a track is playing on deck 1.
    TrackPointer pTrack = newTestTrack();
    // Pretend that track is 1 minute and 40 seconds long.
    pTrack->setDuration(100);
    // Load track and mark it playing.
    deck1.slotLoadTrack(pTrack,
#ifdef __STEM__
            mixxx::StemChannelSelection(),
#endif
            true);
    // Indicate the track loaded successfully.
    deck1.fakeTrackLoadedEvent(pTrack);

    PlaylistTableModel* pAutoDJTableModel = pProcessor->getTableModel();
    pAutoDJTableModel->appendTrack(testId);

    EXPECT_EQ(AutoDJProcessor::ADJ_DISABLED, pProcessor->getState());
    EXPECT_CALL(*pProcessor, emitLoadTrackToPlayer(_, QString("[Channel2]"), false));

    // Enable AutoDJ, we immediately transition into IDLE and request a track
    // load on deck2.
    AutoDJProcessor::AutoDJError err = pProcessor->toggleAutoDJ(true);
    EXPECT_EQ(AutoDJProcessor::ADJ_OK, err);
    EXPECT_EQ(AutoDJProcessor::ADJ_IDLE, pProcessor->getState());

    // Pretend the track load succeeds.
    deck2.slotLoadTrack(pTrack,
#ifdef __STEM__
            mixxx::StemChannelSelection(),
#endif
            false);

    // Set intro + outro cues. Outro is 20 seconds long; intro is 10 seconds.
    const double kSamplesPerSecond = kChannelCount * pTrack->getSampleRate();
    deck1.outroStartPos.set(60 * kSamplesPerSecond);
    deck1.outroEndPos.set(80 * kSamplesPerSecond);
    deck2.introStartPos.set(10 * kSamplesPerSecond);
    deck2.introEndPos.set(20 * kSamplesPerSecond);

    // AutoDJProcessor calculates the transition when the newTrackLoaded signal
    // is emitted.
    deck2.fakeTrackLoadedEvent(pTrack);

    // The incoming track should be at intro start
    EXPECT_DOUBLE_EQ(0.1, deck2.playposition.get());

    // No change to the mode, crossfader or play states.
    EXPECT_EQ(AutoDJProcessor::ADJ_IDLE, pProcessor->getState());
    EXPECT_DOUBLE_EQ(-1.0, mixer.crossfader.get());
    EXPECT_DOUBLE_EQ(1.0, deck1.play.get());
    EXPECT_DOUBLE_EQ(0.0, deck2.play.get());

    // Seek the outgoing track to where outro start cue is placed. It should
    // start fading.
    deck1.playposition.set(0.6);
    EXPECT_EQ(AutoDJProcessor::ADJ_LEFT_FADING, pProcessor->getState());

    EXPECT_DOUBLE_EQ(1.0, deck1.play.get());
    EXPECT_DOUBLE_EQ(1.0, deck2.play.get());

    // Seek the outgoing track to where fading should end. The rest of the outro
    // should be cut off.
    deck1.playposition.set(0.7);
    deck1.play.set(0.0);

    // Expect that we will transition into IDLE mode and request a track load on deck1.
    EXPECT_CALL(*pProcessor, emitAutoDJStateChanged(AutoDJProcessor::ADJ_IDLE));
    EXPECT_CALL(*pProcessor, emitLoadTrackToPlayer(_, QString("[Channel1]"), false));

    // Advance track to the point where crossfading should be over.
    deck2.playposition.set(0.2);

    EXPECT_EQ(AutoDJProcessor::ADJ_IDLE, pProcessor->getState());
    EXPECT_DOUBLE_EQ(1.0, mixer.crossfader.get());
}

TEST_F(AutoDJProcessorTest, TransitionTimeLoadedFromConfig) {
    EXPECT_EQ(kDefaultTransitionTime, pProcessor->getTransitionTime());
    config()->set(ConfigKey("[Auto DJ]", "Transition"), QString("25"));
    // Creating a new MockAutoDJProcessor will get each player from player
    // manager.
    EXPECT_CALL(*pPlayerManager, getDeckBase(0)).Times(1);
    EXPECT_CALL(*pPlayerManager, getDeckBase(1)).Times(1);
    EXPECT_CALL(*pPlayerManager, getDeckBase(2)).Times(1);
    EXPECT_CALL(*pPlayerManager, getDeckBase(3)).Times(1);

    // We need to call reset *before* constructing a new MockAutoDJProcessor,
    // because otherwise the new object will try to create COs that already
    // exist because they were created by the previous instance.
    pProcessor.reset();
    pProcessor.reset(new MockAutoDJProcessor(nullptr,
            config(),
            pPlayerManager.data(),
            trackCollectionManager(),
            m_iAutoDJPlaylistId));
    EXPECT_EQ(25, pProcessor->getTransitionTime());
}

TEST_F(AutoDJProcessorTest, DecksPlayingWarning) {
    deck1.play.set(1);
    deck2.play.set(1);
    AutoDJProcessor::AutoDJError err = pProcessor->toggleAutoDJ(true);
    EXPECT_EQ(AutoDJProcessor::ADJ_BOTH_DECKS_PLAYING, err);
}

TEST_F(AutoDJProcessorTest, Decks34PlayingWarning) {
    deck3.play.set(1);
    AutoDJProcessor::AutoDJError err = pProcessor->toggleAutoDJ(true);
    EXPECT_EQ(AutoDJProcessor::ADJ_UNUSED_DECK_PLAYING, err);

    deck3.play.set(0);
    deck4.play.set(1);
    err = pProcessor->toggleAutoDJ(true);
    EXPECT_EQ(AutoDJProcessor::ADJ_UNUSED_DECK_PLAYING, err);
}

TEST_F(AutoDJProcessorTest, QueueEmpty) {
    AutoDJProcessor::AutoDJError err = pProcessor->toggleAutoDJ(true);
    EXPECT_EQ(AutoDJProcessor::ADJ_QUEUE_EMPTY, err);
}

TEST_F(AutoDJProcessorTest, EnabledSuccess_DecksStopped) {
    TrackId testId = addTrackToCollection(kTrackLocationTest);
    ASSERT_TRUE(testId.isValid());

    PlaylistTableModel* pAutoDJTableModel = pProcessor->getTableModel();
    // Need two tracks -- one to be loaded in the left deck and one to load in
    // the right deck.
    pAutoDJTableModel->appendTrack(testId);
    pAutoDJTableModel->appendTrack(testId);

    // Expect that we switch into ADJ_ENABLE_P1LOADED first.
    EXPECT_CALL(*pProcessor, emitAutoDJStateChanged(AutoDJProcessor::ADJ_ENABLE_P1LOADED));
    // Expect that we get a load-and-play signal for [Channel1].
    EXPECT_CALL(*pProcessor, emitLoadTrackToPlayer(_, QString("[Channel1]"), true));

    AutoDJProcessor::AutoDJError err = pProcessor->toggleAutoDJ(true);
    EXPECT_EQ(AutoDJProcessor::ADJ_OK, err);
    EXPECT_EQ(AutoDJProcessor::ADJ_ENABLE_P1LOADED, pProcessor->getState());
    // Sets crossfader left and deck 1 playing.
    EXPECT_DOUBLE_EQ(-1.0, mixer.crossfader.get());
    // ADJ_ENABLE_P1LOADED logic does not set play directly. It waits for the
    // engine to load the track and set the deck playing.
    EXPECT_DOUBLE_EQ(0.0, deck1.play.get());
    EXPECT_DOUBLE_EQ(0.0, deck2.play.get());

    // Expect that we transition to ADJ_IDLE.
    EXPECT_CALL(*pProcessor, emitAutoDJStateChanged(AutoDJProcessor::ADJ_IDLE));
    // Expect that we will receive a load call for [Channel2] after we get the
    // first playposition update from deck 1.
    EXPECT_CALL(*pProcessor, emitLoadTrackToPlayer(_, QString("[Channel2]"), false));

    // Pretend a track loaded successfully and that it is now playing. This
    // triggers a call to AutoDJProcessor::playerPlayChanged and
    // AutoDJProcessor::playerPlaypositionChanged. We should switch to ADJ_IDLE
    // and queue a track to deck 2.

    // Load the track and mark it playing (as the loadTrackToPlayer signal would
    // have connected to this eventually).
    TrackPointer pTrack = trackCollectionManager()->getTrackById(testId);
    deck1.slotLoadTrack(pTrack,
#ifdef __STEM__
            mixxx::StemChannelSelection(),
#endif
            true);

    // Signal that the request to load pTrack succeeded.
    deck1.fakeTrackLoadedEvent(pTrack);

    // Pretend the engine moved forward on the deck.
    deck1.playposition.set(0.1);

    // By now we will have transitioned to idle and requested a load to deck 2.
    EXPECT_EQ(AutoDJProcessor::ADJ_IDLE, pProcessor->getState());
}

TEST_F(AutoDJProcessorTest, EnabledSuccess_DecksStopped_TrackLoadFails) {
    TrackId testId = addTrackToCollection(kTrackLocationTest);
    ASSERT_TRUE(testId.isValid());

    PlaylistTableModel* pAutoDJTableModel = pProcessor->getTableModel();
    // Need three tracks -- one to be loaded in the left deck (failing to load),
    // one to load in the left deck (succeeding) and one to load in the right
    // deck (succeeding).
    pAutoDJTableModel->appendTrack(testId);
    pAutoDJTableModel->appendTrack(testId);
    pAutoDJTableModel->appendTrack(testId);

    // Expect that we switch into ADJ_ENABLE_P1LOADED first.
    EXPECT_CALL(*pProcessor, emitAutoDJStateChanged(AutoDJProcessor::ADJ_ENABLE_P1LOADED));
    // Expect that we get a load-and-play signal for [Channel1].
    EXPECT_CALL(*pProcessor, emitLoadTrackToPlayer(_, QString("[Channel1]"), true));

    AutoDJProcessor::AutoDJError err = pProcessor->toggleAutoDJ(true);
    EXPECT_EQ(AutoDJProcessor::ADJ_OK, err);
    EXPECT_EQ(AutoDJProcessor::ADJ_ENABLE_P1LOADED, pProcessor->getState());
    // Sets crossfader left.
    EXPECT_DOUBLE_EQ(-1.0, mixer.crossfader.get());
    // ADJ_ENABLE_P1LOADED logic does not set play directly. It waits for the
    // engine to load the track and set the deck playing.
    EXPECT_DOUBLE_EQ(0.0, deck1.play.get());
    EXPECT_DOUBLE_EQ(0.0, deck2.play.get());

    // Once the track load fails, we should get another load-and-play request
    // for Deck 1.
    EXPECT_CALL(*pProcessor, emitLoadTrackToPlayer(_, QString("[Channel1]"), true));

    // Load the track and mark it playing (as the loadTrackToPlayer signal would
    // have connected to this eventually).
    TrackPointer pTrack(newTestTrack(testId));
    deck1.slotLoadTrack(pTrack,
#ifdef __STEM__
            mixxx::StemChannelSelection(),
#endif
            true);

    // Signal that the request to load pTrack failed.
    deck1.fakeTrackLoadFailedEvent(pTrack);

    // Check that we are still in ADJ_ENABLE_P1LOADED mode since we haven't
    // received a playposition update from a successfully loaded track yet.
    EXPECT_EQ(AutoDJProcessor::ADJ_ENABLE_P1LOADED, pProcessor->getState());

    // Check the crossfader is the same.
    EXPECT_DOUBLE_EQ(-1.0, mixer.crossfader.get());

    // The deck1 play state was cleared by the engine after the failure to
    // load. Check that the AutoDJProcessor didn't set either deck to playing.
    EXPECT_DOUBLE_EQ(0.0, deck1.play.get());
    EXPECT_DOUBLE_EQ(0.0, deck2.play.get());

    // Now pretend that the follow-up load request succeeded.
    deck1.slotLoadTrack(pTrack,
#ifdef __STEM__
            mixxx::StemChannelSelection(),
#endif
            true);
    deck1.fakeTrackLoadedEvent(pTrack);

    // Expect that we will receive a load call for [Channel2] after we get the
    // first playposition update from deck 1.
    EXPECT_CALL(*pProcessor, emitLoadTrackToPlayer(_, QString("[Channel2]"), false));

    // Expect that we will switch into ADJ_IDLE.
    EXPECT_CALL(*pProcessor, emitAutoDJStateChanged(AutoDJProcessor::ADJ_IDLE));

    // Pretend the engine moved forward on the deck. This will request a track
    // load on deck 2 and put us in IDLE mode.
    deck1.playposition.set(0.1);

    // By now we will have transitioned to idle and requested a load to deck 2.
    EXPECT_EQ(AutoDJProcessor::ADJ_IDLE, pProcessor->getState());
}

TEST_F(AutoDJProcessorTest, EnabledSuccess_DecksStopped_TrackLoadFailsRightDeck) {
    TrackId testId = addTrackToCollection(kTrackLocationTest);
    ASSERT_TRUE(testId.isValid());

    PlaylistTableModel* pAutoDJTableModel = pProcessor->getTableModel();
    // Need three tracks -- one to be loaded in the left deck (succeeding), one
    // to load in the right deck (failing) and one to load in the right deck
    // (succeeding).
    pAutoDJTableModel->appendTrack(testId);
    pAutoDJTableModel->appendTrack(testId);
    pAutoDJTableModel->appendTrack(testId);

    // Expect that we switch into ADJ_ENABLE_P1LOADED first.
    EXPECT_CALL(*pProcessor, emitAutoDJStateChanged(AutoDJProcessor::ADJ_ENABLE_P1LOADED));
    // Expect that we get a load-and-play signal for [Channel1].
    EXPECT_CALL(*pProcessor, emitLoadTrackToPlayer(_, QString("[Channel1]"), true));

    AutoDJProcessor::AutoDJError err = pProcessor->toggleAutoDJ(true);
    EXPECT_EQ(AutoDJProcessor::ADJ_OK, err);
    EXPECT_EQ(AutoDJProcessor::ADJ_ENABLE_P1LOADED, pProcessor->getState());
    // Sets crossfader left.
    EXPECT_DOUBLE_EQ(-1.0, mixer.crossfader.get());
    // ADJ_ENABLE_P1LOADED logic does not set play directly. It waits for the
    // engine to load the track and set the deck playing.
    EXPECT_DOUBLE_EQ(0.0, deck1.play.get());
    EXPECT_DOUBLE_EQ(0.0, deck2.play.get());

    // Load the track and mark it playing (as the loadTrackToPlayer signal would
    // have connected to this eventually).
    TrackPointer pTrack(newTestTrack(testId));
    deck1.slotLoadTrack(pTrack,
#ifdef __STEM__
            mixxx::StemChannelSelection(),
#endif
            true);

    // Signal that the request to load pTrack to deck1 succeeded.
    deck1.fakeTrackLoadedEvent(pTrack);

    // Expect that we will switch into ADJ_IDLE.
    EXPECT_CALL(*pProcessor, emitAutoDJStateChanged(AutoDJProcessor::ADJ_IDLE));

    // Expect that we will receive a load call for [Channel2] after we get the
    // first playposition update from deck 1.
    EXPECT_CALL(*pProcessor, emitLoadTrackToPlayer(_, QString("[Channel2]"), false));

    // Pretend the engine moved forward on the deck. This will request a track
    // load on deck 2 and put us in IDLE mode.
    deck1.playposition.set(0.1);

    // Check that we are now in ADJ_IDLE mode.
    EXPECT_EQ(AutoDJProcessor::ADJ_IDLE, pProcessor->getState());

    // Expect that we will receive another load call for [Channel2] after we get
    // the track load failed signal.
    EXPECT_CALL(*pProcessor, emitLoadTrackToPlayer(_, QString("[Channel2]"), false));

    // Now pretend that the deck2 load request failed.
    deck2.slotLoadTrack(pTrack,
#ifdef __STEM__
            mixxx::StemChannelSelection(),
#endif
            false);
    deck2.fakeTrackLoadFailedEvent(pTrack);

    // Check that we are still in ADJ_IDLE mode.
    EXPECT_EQ(AutoDJProcessor::ADJ_IDLE, pProcessor->getState());

    // Pretend the deck2 load request succeeded.
    deck2.slotLoadTrack(pTrack,
#ifdef __STEM__
            mixxx::StemChannelSelection(),
#endif
            false);
    deck2.fakeTrackLoadedEvent(pTrack);

    // Check that we are still in ADJ_IDLE mode and the left deck is playing.
    EXPECT_EQ(AutoDJProcessor::ADJ_IDLE, pProcessor->getState());
    EXPECT_DOUBLE_EQ(-1.0, mixer.crossfader.get());
    EXPECT_DOUBLE_EQ(1.0, deck1.play.get());
    EXPECT_DOUBLE_EQ(0.0, deck2.play.get());
}

TEST_F(AutoDJProcessorTest, EnabledSuccess_PlayingDeck1) {
    TrackId testId = addTrackToCollection(kTrackLocationTest);
    ASSERT_TRUE(testId.isValid());

    // Pretend a track is playing on deck 1.
    TrackPointer pTrack = newTestTrack();
    // Load track and mark it playing.
    deck1.slotLoadTrack(pTrack,
#ifdef __STEM__
            mixxx::StemChannelSelection(),
#endif
            true);
    // Indicate the track loaded successfully.
    deck1.fakeTrackLoadedEvent(pTrack);

    // Arbitrary to check that it was unchanged.
    mixer.crossfader.set(0.2447);

    PlaylistTableModel* pAutoDJTableModel = pProcessor->getTableModel();
    pAutoDJTableModel->appendTrack(testId);

    EXPECT_CALL(*pProcessor, emitAutoDJStateChanged(AutoDJProcessor::ADJ_IDLE));
    EXPECT_CALL(*pProcessor, emitLoadTrackToPlayer(_, QString("[Channel2]"), false));

    AutoDJProcessor::AutoDJError err = pProcessor->toggleAutoDJ(true);
    EXPECT_EQ(AutoDJProcessor::ADJ_OK, err);
    EXPECT_EQ(AutoDJProcessor::ADJ_IDLE, pProcessor->getState());

    EXPECT_DOUBLE_EQ(-1, mixer.crossfader.get());
    EXPECT_DOUBLE_EQ(1.0, deck1.play.get());
    EXPECT_DOUBLE_EQ(0.0, deck2.play.get());

    // Pretend the track load succeeds.
    deck2.slotLoadTrack(pTrack,
#ifdef __STEM__
            mixxx::StemChannelSelection(),
#endif
            false);
    deck2.fakeTrackLoadedEvent(pTrack);

    // No change to the mode, crossfader or play states.
    EXPECT_EQ(AutoDJProcessor::ADJ_IDLE, pProcessor->getState());
    EXPECT_DOUBLE_EQ(-1, mixer.crossfader.get());
    EXPECT_DOUBLE_EQ(1.0, deck1.play.get());
    EXPECT_DOUBLE_EQ(0.0, deck2.play.get());
}

TEST_F(AutoDJProcessorTest, EnabledSuccess_PlayingDeck1_TrackLoadFailed) {
    TrackId testId = addTrackToCollection(kTrackLocationTest);
    ASSERT_TRUE(testId.isValid());

    // Pretend a track is playing on deck 1.
    TrackPointer pTrack = newTestTrack();
    // Load track and mark it playing.
    deck1.slotLoadTrack(pTrack,
#ifdef __STEM__
            mixxx::StemChannelSelection(),
#endif
            true);
    // Indicate the track loaded successfully.
    deck1.fakeTrackLoadedEvent(pTrack);

    // Arbitrary to check that it was unchanged.
    mixer.crossfader.set(0.2447);

    PlaylistTableModel* pAutoDJTableModel = pProcessor->getTableModel();
    // The first track will fail to load and the second will succeed.
    pAutoDJTableModel->appendTrack(testId);
    pAutoDJTableModel->appendTrack(testId);

    EXPECT_CALL(*pProcessor, emitAutoDJStateChanged(AutoDJProcessor::ADJ_IDLE));
    EXPECT_CALL(*pProcessor, emitLoadTrackToPlayer(_, QString("[Channel2]"), false));

    AutoDJProcessor::AutoDJError err = pProcessor->toggleAutoDJ(true);
    EXPECT_EQ(AutoDJProcessor::ADJ_OK, err);
    EXPECT_EQ(AutoDJProcessor::ADJ_IDLE, pProcessor->getState());

    // No change to the crossfader or play states.
    EXPECT_DOUBLE_EQ(-1, mixer.crossfader.get());
    EXPECT_DOUBLE_EQ(1.0, deck1.play.get());
    EXPECT_DOUBLE_EQ(0.0, deck2.play.get());

    // After the load failed signal we will receive another track load signal
    // for deck 2.
    EXPECT_CALL(*pProcessor, emitLoadTrackToPlayer(_, QString("[Channel2]"), false));

    // Pretend the track load fails.
    deck2.slotLoadTrack(pTrack,
#ifdef __STEM__
            mixxx::StemChannelSelection(),
#endif
            false);
    deck2.fakeTrackLoadFailedEvent(pTrack);

    // No change to the mode, crossfader, or play states.
    EXPECT_EQ(AutoDJProcessor::ADJ_IDLE, pProcessor->getState());
    EXPECT_DOUBLE_EQ(-1, mixer.crossfader.get());
    EXPECT_DOUBLE_EQ(1.0, deck1.play.get());
    EXPECT_DOUBLE_EQ(0.0, deck2.play.get());

    // Pretend the track load succeeds.
    deck2.slotLoadTrack(pTrack,
#ifdef __STEM__
            mixxx::StemChannelSelection(),
#endif
            false);
    deck2.fakeTrackLoadedEvent(pTrack);

    // No change to the mode, crossfader, or play states.
    EXPECT_EQ(AutoDJProcessor::ADJ_IDLE, pProcessor->getState());
    EXPECT_DOUBLE_EQ(-1, mixer.crossfader.get());
    EXPECT_DOUBLE_EQ(1.0, deck1.play.get());
    EXPECT_DOUBLE_EQ(0.0, deck2.play.get());
}

TEST_F(AutoDJProcessorTest, EnabledSuccess_PlayingDeck2) {
    TrackId testId = addTrackToCollection(kTrackLocationTest);
    ASSERT_TRUE(testId.isValid());

    // Pretend a track is playing on deck 2.
    TrackPointer pTrack = newTestTrack();
    // Load track and mark it playing.
    deck2.slotLoadTrack(pTrack,
#ifdef __STEM__
            mixxx::StemChannelSelection(),
#endif
            true);
    // Indicate the track loaded successfully.
    deck2.fakeTrackLoadedEvent(pTrack);

    // Arbitrary to check that it was unchanged.
    mixer.crossfader.set(0.2447);

    PlaylistTableModel* pAutoDJTableModel = pProcessor->getTableModel();
    pAutoDJTableModel->appendTrack(testId);

    EXPECT_CALL(*pProcessor, emitAutoDJStateChanged(AutoDJProcessor::ADJ_IDLE));
    EXPECT_CALL(*pProcessor, emitLoadTrackToPlayer(_, QString("[Channel1]"), false));

    AutoDJProcessor::AutoDJError err = pProcessor->toggleAutoDJ(true);
    EXPECT_EQ(AutoDJProcessor::ADJ_OK, err);
    EXPECT_EQ(AutoDJProcessor::ADJ_IDLE, pProcessor->getState());

    // No change to the crossfader or play states.
    EXPECT_DOUBLE_EQ(1.0, mixer.crossfader.get());
    EXPECT_DOUBLE_EQ(0.0, deck1.play.get());
    EXPECT_DOUBLE_EQ(1.0, deck2.play.get());

    // Pretend the track load succeeds.
    deck1.slotLoadTrack(pTrack,
#ifdef __STEM__
            mixxx::StemChannelSelection(),
#endif
            false);
    deck1.fakeTrackLoadedEvent(pTrack);

    // No change to the mode, crossfader or play states.
    EXPECT_EQ(AutoDJProcessor::ADJ_IDLE, pProcessor->getState());
    EXPECT_DOUBLE_EQ(1.0, mixer.crossfader.get());
    EXPECT_DOUBLE_EQ(0.0, deck1.play.get());
    EXPECT_DOUBLE_EQ(1.0, deck2.play.get());
}

TEST_F(AutoDJProcessorTest, EnabledSuccess_PlayingDeck2_TrackLoadFailed) {
    TrackId testId = addTrackToCollection(kTrackLocationTest);
    ASSERT_TRUE(testId.isValid());

    // Pretend a track is playing on deck 2.
    TrackPointer pTrack = newTestTrack();
    // Load track and mark it playing.
    deck2.slotLoadTrack(pTrack,
#ifdef __STEM__
            mixxx::StemChannelSelection(),
#endif
            true);
    // Indicate the track loaded successfully.
    deck2.fakeTrackLoadedEvent(pTrack);

    // Arbitrary to check that it was unchanged.
    mixer.crossfader.set(0.2447);

    PlaylistTableModel* pAutoDJTableModel = pProcessor->getTableModel();
    // The first track will fail to load and the second will succeed.
    pAutoDJTableModel->appendTrack(testId);
    pAutoDJTableModel->appendTrack(testId);

    EXPECT_CALL(*pProcessor, emitAutoDJStateChanged(AutoDJProcessor::ADJ_IDLE));
    EXPECT_CALL(*pProcessor, emitLoadTrackToPlayer(_, QString("[Channel1]"), false));

    AutoDJProcessor::AutoDJError err = pProcessor->toggleAutoDJ(true);
    EXPECT_EQ(AutoDJProcessor::ADJ_OK, err);
    EXPECT_EQ(AutoDJProcessor::ADJ_IDLE, pProcessor->getState());

    // No change to the crossfader or play states.
    EXPECT_DOUBLE_EQ(1, mixer.crossfader.get());
    EXPECT_DOUBLE_EQ(0.0, deck1.play.get());
    EXPECT_DOUBLE_EQ(1.0, deck2.play.get());

    // After the load failed signal we will receive another track load signal
    // for deck 1.
    EXPECT_CALL(*pProcessor, emitLoadTrackToPlayer(_, QString("[Channel1]"), false));

    // Pretend the track load fails.
    deck1.slotLoadTrack(pTrack,
#ifdef __STEM__
            mixxx::StemChannelSelection(),
#endif
            false);
    deck1.fakeTrackLoadFailedEvent(pTrack);

    // No change to the mode, crossfader, or play states.
    EXPECT_EQ(AutoDJProcessor::ADJ_IDLE, pProcessor->getState());
    EXPECT_DOUBLE_EQ(1, mixer.crossfader.get());
    EXPECT_DOUBLE_EQ(0.0, deck1.play.get());
    EXPECT_DOUBLE_EQ(1.0, deck2.play.get());

    // Pretend the track load succeeds.
    deck1.slotLoadTrack(pTrack,
#ifdef __STEM__
            mixxx::StemChannelSelection(),
#endif
            false);
    deck1.fakeTrackLoadedEvent(pTrack);

    // No change to the mode, crossfader, or play states.
    EXPECT_EQ(AutoDJProcessor::ADJ_IDLE, pProcessor->getState());
    EXPECT_DOUBLE_EQ(1.0, mixer.crossfader.get());
    EXPECT_DOUBLE_EQ(0.0, deck1.play.get());
    EXPECT_DOUBLE_EQ(1.0, deck2.play.get());
}

TEST_F(AutoDJProcessorTest, EnabledDisabledSuccess) {
    TrackId testId = addTrackToCollection(kTrackLocationTest);
    ASSERT_TRUE(testId.isValid());

    PlaylistTableModel* pAutoDJTableModel = pProcessor->getTableModel();
    pAutoDJTableModel->appendTrack(testId);

    AutoDJProcessor::AutoDJError err = pProcessor->toggleAutoDJ(true);
    EXPECT_EQ(AutoDJProcessor::ADJ_OK, err);
    EXPECT_EQ(AutoDJProcessor::ADJ_ENABLE_P1LOADED, pProcessor->getState());

    err = pProcessor->toggleAutoDJ(false);
    EXPECT_EQ(AutoDJProcessor::ADJ_OK, err);
    EXPECT_EQ(AutoDJProcessor::ADJ_DISABLED, pProcessor->getState());
}

TEST_F(AutoDJProcessorTest, FadeToDeck1_LoadOnDeck2_TrackLoadSuccess) {
    TrackId testId = addTrackToCollection(kTrackLocationTest);
    ASSERT_TRUE(testId.isValid());

    // Crossfader starts on the right.
    mixer.crossfader.set(1.0);
    // Pretend a track is playing on deck 2.
    TrackPointer pTrack = newTestTrack();
    // Load track and mark it playing.
    deck2.slotLoadTrack(pTrack,
#ifdef __STEM__
            mixxx::StemChannelSelection(),
#endif
            true);
    // Indicate the track loaded successfully.
    deck2.fakeTrackLoadedEvent(pTrack);

    PlaylistTableModel* pAutoDJTableModel = pProcessor->getTableModel();
    // The first track is loaded into deck 1 and the second track is loaded into
    // deck 2 after we fade to deck 1.
    pAutoDJTableModel->appendTrack(testId);
    pAutoDJTableModel->appendTrack(testId);

    EXPECT_CALL(*pProcessor, emitAutoDJStateChanged(AutoDJProcessor::ADJ_IDLE));
    EXPECT_CALL(*pProcessor, emitLoadTrackToPlayer(_, QString("[Channel1]"), false));

    // Enable AutoDJ, we immediately transition into IDLE and request a track
    // load on deck1.
    AutoDJProcessor::AutoDJError err = pProcessor->toggleAutoDJ(true);
    EXPECT_EQ(AutoDJProcessor::ADJ_OK, err);
    EXPECT_EQ(AutoDJProcessor::ADJ_IDLE, pProcessor->getState());

    // No change to the crossfader or play states.
    EXPECT_DOUBLE_EQ(1.0, mixer.crossfader.get());
    EXPECT_DOUBLE_EQ(0.0, deck1.play.get());
    EXPECT_DOUBLE_EQ(1.0, deck2.play.get());

    // Pretend the track load succeeds.
    deck1.slotLoadTrack(pTrack,
#ifdef __STEM__
            mixxx::StemChannelSelection(),
#endif
            false);
    deck1.fakeTrackLoadedEvent(pTrack);

    // No change to the mode, crossfader or play states.
    EXPECT_EQ(AutoDJProcessor::ADJ_IDLE, pProcessor->getState());
    EXPECT_DOUBLE_EQ(1.0, mixer.crossfader.get());
    EXPECT_DOUBLE_EQ(0.0, deck1.play.get());
    EXPECT_DOUBLE_EQ(1.0, deck2.play.get());

    // Expect that we will transition into RIGHT_FADING mode.
    EXPECT_CALL(*pProcessor, emitAutoDJStateChanged(AutoDJProcessor::ADJ_RIGHT_FADING));

    // Pretend the track is over (should trigger an instant-fade).
    deck2.playposition.set(1.0);

    EXPECT_EQ(AutoDJProcessor::ADJ_RIGHT_FADING, pProcessor->getState());
    EXPECT_DOUBLE_EQ(-1.0, mixer.crossfader.get());
    EXPECT_DOUBLE_EQ(1.0, deck1.play.get());
    // Deck is still playing, because the crossfader is processed in the next audio
    // callback.
    EXPECT_DOUBLE_EQ(1.0, deck2.play.get());

    // Fake a final callback, normally in this case the engine
    // stops the deck
    deck2.playposition.set(9.9999);
    EXPECT_DOUBLE_EQ(0.0, deck2.play.get());

    // Expect that we will transition into IDLE mode and receive a track-load
    // request for deck 2 after deck 1 starts playing.
    EXPECT_CALL(*pProcessor, emitAutoDJStateChanged(AutoDJProcessor::ADJ_IDLE));
    EXPECT_CALL(*pProcessor, emitLoadTrackToPlayer(_, QString("[Channel2]"), false));

    // Now start deck1 playing.
    deck1.playposition.set(0.1);

    // Check we are in IDLE mode, the crossfader is fully left, and deck 1 is
    // playing.
    EXPECT_EQ(AutoDJProcessor::ADJ_IDLE, pProcessor->getState());
    EXPECT_DOUBLE_EQ(-1.0, mixer.crossfader.get());
    EXPECT_DOUBLE_EQ(1.0, deck1.play.get());
    EXPECT_DOUBLE_EQ(0.0, deck2.play.get());

    // Pretend the track load request succeeds.
    deck2.slotLoadTrack(pTrack,
#ifdef __STEM__
            mixxx::StemChannelSelection(),
#endif
            false);
    deck2.fakeTrackLoadedEvent(pTrack);

    // No change to the mode, crossfader, or play states.
    EXPECT_EQ(AutoDJProcessor::ADJ_IDLE, pProcessor->getState());
    EXPECT_DOUBLE_EQ(-1.0, mixer.crossfader.get());
    EXPECT_DOUBLE_EQ(1.0, deck1.play.get());
    EXPECT_DOUBLE_EQ(0.0, deck2.play.get());
}

TEST_F(AutoDJProcessorTest, FadeToDeck1_LoadOnDeck2_TrackLoadFailed) {
    TrackId testId = addTrackToCollection(kTrackLocationTest);
    ASSERT_TRUE(testId.isValid());

    // Crossfader starts on the right.
    mixer.crossfader.set(1.0);
    // Pretend a track is playing on deck 2.
    TrackPointer pTrack = newTestTrack();
    // Load track and mark it playing.
    deck2.slotLoadTrack(pTrack,
#ifdef __STEM__
            mixxx::StemChannelSelection(),
#endif
            true);
    // Indicate the track loaded successfully.
    deck2.fakeTrackLoadedEvent(pTrack);

    PlaylistTableModel* pAutoDJTableModel = pProcessor->getTableModel();
    // The first track is loaded into deck 1, the second track is loaded into
    // deck 2 (fails) after we fade to deck 1, and the third is loaded into deck
    // 2 (succeeds).
    pAutoDJTableModel->appendTrack(testId);
    pAutoDJTableModel->appendTrack(testId);
    pAutoDJTableModel->appendTrack(testId);

    EXPECT_CALL(*pProcessor, emitAutoDJStateChanged(AutoDJProcessor::ADJ_IDLE));
    EXPECT_CALL(*pProcessor, emitLoadTrackToPlayer(_, QString("[Channel1]"), false));

    // Enable AutoDJ, we immediately transition into IDLE and request a track
    // load on deck1.
    AutoDJProcessor::AutoDJError err = pProcessor->toggleAutoDJ(true);
    EXPECT_EQ(AutoDJProcessor::ADJ_OK, err);
    EXPECT_EQ(AutoDJProcessor::ADJ_IDLE, pProcessor->getState());

    // No change to the crossfader or play states.
    EXPECT_DOUBLE_EQ(1.0, mixer.crossfader.get());
    EXPECT_DOUBLE_EQ(0.0, deck1.play.get());
    EXPECT_DOUBLE_EQ(1.0, deck2.play.get());

    // Pretend the track load succeeds.
    deck1.slotLoadTrack(pTrack,
#ifdef __STEM__
            mixxx::StemChannelSelection(),
#endif
            false);
    deck1.fakeTrackLoadedEvent(pTrack);

    // No change to the mode, crossfader or play states.
    EXPECT_EQ(AutoDJProcessor::ADJ_IDLE, pProcessor->getState());
    EXPECT_DOUBLE_EQ(1.0, mixer.crossfader.get());
    EXPECT_DOUBLE_EQ(0.0, deck1.play.get());
    EXPECT_DOUBLE_EQ(1.0, deck2.play.get());

    // Expect that we will transition into RIGHT_FADING mode.
    EXPECT_CALL(*pProcessor, emitAutoDJStateChanged(AutoDJProcessor::ADJ_RIGHT_FADING));

    // Pretend the track is over (should trigger an instant-fade).
    deck2.playposition.set(1.0);

    EXPECT_EQ(AutoDJProcessor::ADJ_RIGHT_FADING, pProcessor->getState());
    EXPECT_DOUBLE_EQ(-1.0, mixer.crossfader.get());
    EXPECT_DOUBLE_EQ(1.0, deck1.play.get());
    // Deck is still playing, because the crossfader is processed in the next audio
    // callback.
    EXPECT_DOUBLE_EQ(1.0, deck2.play.get());

    // Fake a final callback, normally in this case the engine
    // stops the deck
    deck2.playposition.set(9.9999);
    EXPECT_DOUBLE_EQ(0.0, deck2.play.get());

    // Expect that we will transition into IDLE mode and receive a track-load
    // request for deck 2 after deck 1 starts playing.
    EXPECT_CALL(*pProcessor, emitAutoDJStateChanged(AutoDJProcessor::ADJ_IDLE));
    EXPECT_CALL(*pProcessor, emitLoadTrackToPlayer(_, QString("[Channel2]"), false));

    // Now start deck1 playing.
    deck1.playposition.set(0.1);

    // Check we are in IDLE mode, the crossfader is fully left, and deck 1 is
    // playing.
    EXPECT_EQ(AutoDJProcessor::ADJ_IDLE, pProcessor->getState());
    EXPECT_DOUBLE_EQ(-1.0, mixer.crossfader.get());
    EXPECT_DOUBLE_EQ(1.0, deck1.play.get());
    EXPECT_DOUBLE_EQ(0.0, deck2.play.get());

    // Expect we will receive another track load request for deck 2 after we
    // fail the first request.
    EXPECT_CALL(*pProcessor, emitLoadTrackToPlayer(_, QString("[Channel2]"), false));

    // Pretend the track load request fails.
    deck2.slotLoadTrack(pTrack,
#ifdef __STEM__
            mixxx::StemChannelSelection(),
#endif
            false);
    deck2.fakeTrackLoadFailedEvent(pTrack);

    // No change to the mode, crossfader, or play states.
    EXPECT_EQ(AutoDJProcessor::ADJ_IDLE, pProcessor->getState());
    EXPECT_DOUBLE_EQ(-1.0, mixer.crossfader.get());
    EXPECT_DOUBLE_EQ(1.0, deck1.play.get());
    EXPECT_DOUBLE_EQ(0.0, deck2.play.get());

    // Pretend the second track load request succeeds.
    deck2.slotLoadTrack(pTrack,
#ifdef __STEM__
            mixxx::StemChannelSelection(),
#endif
            false);
    deck2.fakeTrackLoadedEvent(pTrack);

    // No change to the mode, crossfader, or play states.
    EXPECT_EQ(AutoDJProcessor::ADJ_IDLE, pProcessor->getState());
    EXPECT_DOUBLE_EQ(-1.0, mixer.crossfader.get());
    EXPECT_DOUBLE_EQ(1.0, deck1.play.get());
    EXPECT_DOUBLE_EQ(0.0, deck2.play.get());
}

TEST_F(AutoDJProcessorTest, FadeToDeck2_LoadOnDeck1_TrackLoadSuccess) {
    TrackId testId = addTrackToCollection(kTrackLocationTest);
    ASSERT_TRUE(testId.isValid());

    // Crossfader starts on the left.
    mixer.crossfader.set(-1.0);
    // Pretend a track is playing on deck 1.
    TrackPointer pTrack = newTestTrack();
    // Load track and mark it playing.
    deck1.slotLoadTrack(pTrack,
#ifdef __STEM__
            mixxx::StemChannelSelection(),
#endif
            true);
    // Indicate the track loaded successfully.
    deck1.fakeTrackLoadedEvent(pTrack);

    PlaylistTableModel* pAutoDJTableModel = pProcessor->getTableModel();
    // The first track is loaded into deck 2 and the second track is loaded into
    // deck 1 after we fade to deck 2.
    pAutoDJTableModel->appendTrack(testId);
    pAutoDJTableModel->appendTrack(testId);

    EXPECT_CALL(*pProcessor, emitAutoDJStateChanged(AutoDJProcessor::ADJ_IDLE));
    EXPECT_CALL(*pProcessor, emitLoadTrackToPlayer(_, QString("[Channel2]"), false));

    // Enable AutoDJ, we immediately transition into IDLE and request a track
    // load on deck2.
    AutoDJProcessor::AutoDJError err = pProcessor->toggleAutoDJ(true);
    EXPECT_EQ(AutoDJProcessor::ADJ_OK, err);
    EXPECT_EQ(AutoDJProcessor::ADJ_IDLE, pProcessor->getState());

    // No change to the crossfader or play states.
    EXPECT_DOUBLE_EQ(-1.0, mixer.crossfader.get());
    EXPECT_DOUBLE_EQ(1.0, deck1.play.get());
    EXPECT_DOUBLE_EQ(0.0, deck2.play.get());

    // Pretend the track load succeeds.
    deck2.slotLoadTrack(pTrack,
#ifdef __STEM__
            mixxx::StemChannelSelection(),
#endif
            false);
    deck2.fakeTrackLoadedEvent(pTrack);

    // No change to the mode, crossfader or play states.
    EXPECT_EQ(AutoDJProcessor::ADJ_IDLE, pProcessor->getState());
    EXPECT_DOUBLE_EQ(-1.0, mixer.crossfader.get());
    EXPECT_DOUBLE_EQ(1.0, deck1.play.get());
    EXPECT_DOUBLE_EQ(0.0, deck2.play.get());

    // Expect that we will transition into LEFT_FADING mode.
    EXPECT_CALL(*pProcessor, emitAutoDJStateChanged(AutoDJProcessor::ADJ_LEFT_FADING));

    // Pretend the track is over (should trigger an instant-fade).
    deck1.playposition.set(1.0);

    EXPECT_EQ(AutoDJProcessor::ADJ_LEFT_FADING, pProcessor->getState());
    EXPECT_DOUBLE_EQ(1.0, mixer.crossfader.get());
    // Deck is still playing, because the crossfader is processed in the next audio
    // callback.
    EXPECT_DOUBLE_EQ(1.0, deck1.play.get());
    EXPECT_DOUBLE_EQ(1.0, deck2.play.get());

    // Fake a final callback, normally in this case the engine
    // stops the deck
    deck1.playposition.set(9.9999);
    EXPECT_DOUBLE_EQ(0.0, deck1.play.get());

    // Expect that we will transition into IDLE mode and receive a track-load
    // request for deck 1 after deck 2 starts playing.
    EXPECT_CALL(*pProcessor, emitAutoDJStateChanged(AutoDJProcessor::ADJ_IDLE));
    EXPECT_CALL(*pProcessor, emitLoadTrackToPlayer(_, QString("[Channel1]"), false));

    // Now start deck2 playing.
    deck2.playposition.set(0.1);

    // Check we are in IDLE mode, the crossfader is fully right, and deck 2 is
    // playing.
    EXPECT_EQ(AutoDJProcessor::ADJ_IDLE, pProcessor->getState());
    EXPECT_DOUBLE_EQ(1.0, mixer.crossfader.get());
    EXPECT_DOUBLE_EQ(0.0, deck1.play.get());
    EXPECT_DOUBLE_EQ(1.0, deck2.play.get());

    // Pretend the track load request succeeds.
    deck1.slotLoadTrack(pTrack,
#ifdef __STEM__
            mixxx::StemChannelSelection(),
#endif
            false);
    deck1.fakeTrackLoadedEvent(pTrack);

    // No change to the mode, crossfader, or play states.
    EXPECT_EQ(AutoDJProcessor::ADJ_IDLE, pProcessor->getState());
    EXPECT_DOUBLE_EQ(1.0, mixer.crossfader.get());
    EXPECT_DOUBLE_EQ(0.0, deck1.play.get());
    EXPECT_DOUBLE_EQ(1.0, deck2.play.get());
}

TEST_F(AutoDJProcessorTest, FadeToDeck2_LoadOnDeck1_TrackLoadFailed) {
    TrackId testId = addTrackToCollection(kTrackLocationTest);
    ASSERT_TRUE(testId.isValid());

    // Crossfader starts on the left.
    mixer.crossfader.set(-1.0);
    // Pretend a track is playing on deck 1.
    TrackPointer pTrack = newTestTrack();
    // Load track and mark it playing.
    deck1.slotLoadTrack(pTrack,
#ifdef __STEM__
            mixxx::StemChannelSelection(),
#endif
            true);
    // Indicate the track loaded successfully.
    deck1.fakeTrackLoadedEvent(pTrack);

    PlaylistTableModel* pAutoDJTableModel = pProcessor->getTableModel();
    // The first track is loaded into deck 2, the second track is loaded into
    // deck 1 (fails) after we fade to deck 2, and the third is loaded into deck
    // 1 (succeeds).
    pAutoDJTableModel->appendTrack(testId);
    pAutoDJTableModel->appendTrack(testId);
    pAutoDJTableModel->appendTrack(testId);

    EXPECT_CALL(*pProcessor, emitAutoDJStateChanged(AutoDJProcessor::ADJ_IDLE));
    EXPECT_CALL(*pProcessor, emitLoadTrackToPlayer(_, QString("[Channel2]"), false));

    // Enable AutoDJ, we immediately transition into IDLE and request a track
    // load on deck2.
    AutoDJProcessor::AutoDJError err = pProcessor->toggleAutoDJ(true);
    EXPECT_EQ(AutoDJProcessor::ADJ_OK, err);
    EXPECT_EQ(AutoDJProcessor::ADJ_IDLE, pProcessor->getState());

    // No change to the crossfader or play states.
    EXPECT_DOUBLE_EQ(-1.0, mixer.crossfader.get());
    EXPECT_DOUBLE_EQ(1.0, deck1.play.get());
    EXPECT_DOUBLE_EQ(0.0, deck2.play.get());

    // Pretend the track load succeeds.
    deck2.slotLoadTrack(pTrack,
#ifdef __STEM__
            mixxx::StemChannelSelection(),
#endif
            false);
    deck2.fakeTrackLoadedEvent(pTrack);

    // No change to the mode, crossfader or play states.
    EXPECT_EQ(AutoDJProcessor::ADJ_IDLE, pProcessor->getState());
    EXPECT_DOUBLE_EQ(-1.0, mixer.crossfader.get());
    EXPECT_DOUBLE_EQ(1.0, deck1.play.get());
    EXPECT_DOUBLE_EQ(0.0, deck2.play.get());

    // Expect that we will transition into LEFT_FADING mode.
    EXPECT_CALL(*pProcessor, emitAutoDJStateChanged(AutoDJProcessor::ADJ_LEFT_FADING));

    // Pretend the track is over (should trigger an instant-fade).
    deck1.playposition.set(1.0);

    EXPECT_EQ(AutoDJProcessor::ADJ_LEFT_FADING, pProcessor->getState());
    EXPECT_DOUBLE_EQ(1.0, mixer.crossfader.get());
    // Deck is still playing, because the crossfader is processed in the next audio
    // callback.
    EXPECT_DOUBLE_EQ(1.0, deck1.play.get());
    EXPECT_DOUBLE_EQ(1.0, deck2.play.get());

    // Fake a final callback, normally in this case the engine
    // stops the deck
    deck1.playposition.set(9.9999);
    EXPECT_DOUBLE_EQ(0.0, deck1.play.get());

    // Expect that we will transition into IDLE mode and receive a track-load
    // request for deck 1 after deck 2 starts playing.
    EXPECT_CALL(*pProcessor, emitAutoDJStateChanged(AutoDJProcessor::ADJ_IDLE));
    EXPECT_CALL(*pProcessor, emitLoadTrackToPlayer(_, QString("[Channel1]"), false));

    // Now start deck2 playing.
    deck2.playposition.set(0.1);

    // Check we are in IDLE mode, the crossfader is fully right, and deck 2 is
    // playing.
    EXPECT_EQ(AutoDJProcessor::ADJ_IDLE, pProcessor->getState());
    EXPECT_DOUBLE_EQ(1.0, mixer.crossfader.get());
    EXPECT_DOUBLE_EQ(0.0, deck1.play.get());
    EXPECT_DOUBLE_EQ(1.0, deck2.play.get());

    // Expect we will receive another track load request for deck 1 after we
    // fail the first request.
    EXPECT_CALL(*pProcessor, emitLoadTrackToPlayer(_, QString("[Channel1]"), false));

    // Pretend the track load request fails.
    deck1.slotLoadTrack(pTrack,
#ifdef __STEM__
            mixxx::StemChannelSelection(),
#endif
            false);
    deck1.fakeTrackLoadFailedEvent(pTrack);

    // No change to the mode, crossfader, or play states.
    EXPECT_EQ(AutoDJProcessor::ADJ_IDLE, pProcessor->getState());
    EXPECT_DOUBLE_EQ(1.0, mixer.crossfader.get());
    EXPECT_DOUBLE_EQ(0.0, deck1.play.get());
    EXPECT_DOUBLE_EQ(1.0, deck2.play.get());

    // Pretend the track load request succeeds.
    deck1.slotLoadTrack(pTrack,
#ifdef __STEM__
            mixxx::StemChannelSelection(),
#endif
            false);
    deck1.fakeTrackLoadedEvent(pTrack);

    // No change to the mode, crossfader, or play states.
    EXPECT_EQ(AutoDJProcessor::ADJ_IDLE, pProcessor->getState());
    EXPECT_DOUBLE_EQ(1.0, mixer.crossfader.get());
    EXPECT_DOUBLE_EQ(0.0, deck1.play.get());
    EXPECT_DOUBLE_EQ(1.0, deck2.play.get());
}


TEST_F(AutoDJProcessorTest, FadeToDeck2_Long_Transition) {
    pProcessor->setTransitionMode(AutoDJProcessor::TransitionMode::FixedFullTrack);

    TrackId testId = addTrackToCollection(kTrackLocationTest);
    ASSERT_TRUE(testId.isValid());

    // Crossfader starts on the left.
    mixer.crossfader.set(-1.0);
    // Pretend a track is playing on deck 1.
    TrackPointer pTrack = newTestTrack();
    // Load track and mark it playing.
    deck1.slotLoadTrack(pTrack,
#ifdef __STEM__
            mixxx::StemChannelSelection(),
#endif
            true);
    // Indicate the track loaded successfully.
    deck1.fakeTrackLoadedEvent(pTrack);

    PlaylistTableModel* pAutoDJTableModel = pProcessor->getTableModel();
    pAutoDJTableModel->appendTrack(testId);

    EXPECT_CALL(*pProcessor, emitAutoDJStateChanged(AutoDJProcessor::ADJ_IDLE));
    EXPECT_CALL(*pProcessor, emitLoadTrackToPlayer(_, QString("[Channel2]"), false));

    // Enable AutoDJ, we immediately transition into IDLE and request a track
    // load on deck2.
    AutoDJProcessor::AutoDJError err = pProcessor->toggleAutoDJ(true);
    EXPECT_EQ(AutoDJProcessor::ADJ_OK, err);
    EXPECT_EQ(AutoDJProcessor::ADJ_IDLE, pProcessor->getState());

    // Pretend the track load succeeds.
    deck2.slotLoadTrack(pTrack,
#ifdef __STEM__
            mixxx::StemChannelSelection(),
#endif
            false);
    deck2.fakeTrackLoadedEvent(pTrack);

    // Set a long transition time
    // The test tracks are only 30s
    pProcessor->setTransitionTime(60);

    // We expect that fading starts at the middle of the track
    // And Auto-DJ should keep running

    // No change to the mode, crossfader or play states.
    EXPECT_EQ(AutoDJProcessor::ADJ_IDLE, pProcessor->getState());
    EXPECT_DOUBLE_EQ(-1.0, mixer.crossfader.get());
    EXPECT_DOUBLE_EQ(1.0, deck1.play.get());
    EXPECT_DOUBLE_EQ(0.0, deck2.play.get());

    // Seek track to 45 % it should not fade
    deck1.playposition.set(0.45);
    EXPECT_EQ(AutoDJProcessor::ADJ_IDLE, pProcessor->getState());
    EXPECT_DOUBLE_EQ(-1.0, mixer.crossfader.get());

    // Expect that we will transition into LEFT_FADING mode.
    EXPECT_CALL(*pProcessor, emitAutoDJStateChanged(AutoDJProcessor::ADJ_LEFT_FADING));

    // Seek track to 55 % it should fade
    deck1.playposition.set(0.55);
    EXPECT_EQ(AutoDJProcessor::ADJ_LEFT_FADING, pProcessor->getState());

    EXPECT_LT(-1.0, mixer.crossfader.get());

    EXPECT_DOUBLE_EQ(1.0, deck1.play.get());
    EXPECT_DOUBLE_EQ(1.0, deck2.play.get());

    // Now start deck2 playing.
    deck2.playposition.set(0.1);

    // Seek track to End
    deck1.playposition.set(1.0);
    EXPECT_EQ(AutoDJProcessor::ADJ_LEFT_FADING, pProcessor->getState());

    EXPECT_DOUBLE_EQ(1.0, mixer.crossfader.get());
    // Deck is still playing, because the crossfader is processed in the next audio
    // callback.
    EXPECT_DOUBLE_EQ(1.0, deck1.play.get());
    EXPECT_DOUBLE_EQ(1.0, deck2.play.get());

    // Fake a final callback, normally in this case the engine
    // stops the deck
    deck1.playposition.set(9.9999);
    EXPECT_DOUBLE_EQ(0.0, deck1.play.get());

    // Expect that we will transition into IDLE mode and receive a track-load
    // request for deck 1 after deck 2 starts playing.
    EXPECT_CALL(*pProcessor, emitAutoDJStateChanged(AutoDJProcessor::ADJ_IDLE));
    EXPECT_CALL(*pProcessor, emitLoadTrackToPlayer(_, QString("[Channel1]"), false));

    deck2.playposition.set(0.5);
}

TEST_F(AutoDJProcessorTest, FadeToDeck2_Pause_Transition) {
    pProcessor->setTransitionMode(AutoDJProcessor::TransitionMode::FixedFullTrack);

    TrackId testId = addTrackToCollection(kTrackLocationTest);
    ASSERT_TRUE(testId.isValid());

    // Crossfader starts on the left.
    mixer.crossfader.set(-1.0);
    // Pretend a track is playing on deck 1.
    TrackPointer pTrack = newTestTrack();
    // Pretend that track is 2 minutes long.
    pTrack->setDuration(120);
    // Load track and mark it playing.
    deck1.slotLoadTrack(pTrack,
#ifdef __STEM__
            mixxx::StemChannelSelection(),
#endif
            true);
    // Indicate the track loaded successfully.
    deck1.fakeTrackLoadedEvent(pTrack);

    PlaylistTableModel* pAutoDJTableModel = pProcessor->getTableModel();
    pAutoDJTableModel->appendTrack(testId);

    EXPECT_CALL(*pProcessor, emitLoadTrackToPlayer(_, QString("[Channel2]"), false));

    // Enable AutoDJ, we immediately transition into IDLE and request a track
    // load on deck2.
    AutoDJProcessor::AutoDJError err = pProcessor->toggleAutoDJ(true);
    EXPECT_EQ(AutoDJProcessor::ADJ_OK, err);
    EXPECT_EQ(AutoDJProcessor::ADJ_IDLE, pProcessor->getState());

    // Pretend the track load succeeds.
    deck2.slotLoadTrack(pTrack,
#ifdef __STEM__
            mixxx::StemChannelSelection(),
#endif
            false);
    deck2.fakeTrackLoadedEvent(pTrack);

    // The track should have been cued at 0.0.
    EXPECT_DOUBLE_EQ(0.0, deck2.playposition.get());

    // Pause transition. Set a negative transition time.
    pProcessor->setTransitionTime(-12);

    // changing the transition time does not re-cue the track
    // The user may has adjusted the cue-ing of the track manually in the mean time
    EXPECT_DOUBLE_EQ(0.0, deck2.playposition.get());

    // Pretend the track load succeeds.
    deck2.slotLoadTrack(pTrack,
#ifdef __STEM__
            mixxx::StemChannelSelection(),
#endif
            false);
    deck2.fakeTrackLoadedEvent(pTrack);

    // The newly loaded track should have been seeked back by the trackSamples of transition.
    EXPECT_DOUBLE_EQ(-0.1, deck2.playposition.get());

    // No change to the mode, crossfader or play states.
    EXPECT_EQ(AutoDJProcessor::ADJ_IDLE, pProcessor->getState());
    EXPECT_DOUBLE_EQ(-1.0, mixer.crossfader.get());
    EXPECT_DOUBLE_EQ(1.0, deck1.play.get());
    EXPECT_DOUBLE_EQ(0.0, deck2.play.get());

    // Expect that we will transition into LEFT_FADING mode.
    EXPECT_CALL(*pProcessor, emitAutoDJStateChanged(AutoDJProcessor::ADJ_LEFT_FADING));

    // Seek track in deck1 to its end.
    deck1.playposition.set(1.0);

    // We should have transitioned into LEFT_FADING.
    EXPECT_EQ(AutoDJProcessor::ADJ_LEFT_FADING, pProcessor->getState());

    // Deck is still playing, because the crossfader is processed in the next audio
    // callback.
    EXPECT_DOUBLE_EQ(0.0, deck1.play.get());
    EXPECT_DOUBLE_EQ(1.0, deck2.play.get());

    // Fake a final callback, normally in this case the engine
    // stops the deck
    deck1.play.set(0.0);

    // Expect that we will transition into IDLE mode and request a track load
    // on deck1.
    EXPECT_CALL(*pProcessor, emitAutoDJStateChanged(AutoDJProcessor::ADJ_IDLE));
    EXPECT_CALL(*pProcessor, emitLoadTrackToPlayer(_, QString("[Channel1]"), false));

    // Advance track to the point where crossfading should be over.
    deck2.playposition.set(0.0);
    EXPECT_EQ(AutoDJProcessor::ADJ_IDLE, pProcessor->getState());
    EXPECT_DOUBLE_EQ(1.0, mixer.crossfader.get());
}

TEST_F(AutoDJProcessorTest, FadeToDeck2_SeekEnd) {
    TrackId testId = addTrackToCollection(kTrackLocationTest);
    ASSERT_TRUE(testId.isValid());

    // Crossfader starts on the left.
    mixer.crossfader.set(-1.0);
    // Pretend a track is playing on deck 1.
    TrackPointer pTrack = newTestTrack();
    // Load track and mark it playing.
    deck1.slotLoadTrack(pTrack,
#ifdef __STEM__
            mixxx::StemChannelSelection(),
#endif
            true);
    // Indicate the track loaded successfully.
    deck1.fakeTrackLoadedEvent(pTrack);

    PlaylistTableModel* pAutoDJTableModel = pProcessor->getTableModel();
    pAutoDJTableModel->appendTrack(testId);

    EXPECT_CALL(*pProcessor, emitAutoDJStateChanged(AutoDJProcessor::ADJ_IDLE));
    EXPECT_CALL(*pProcessor, emitLoadTrackToPlayer(_, QString("[Channel2]"), false));

    // Enable AutoDJ, we immediately transition into IDLE and request a track
    // load on deck2.
    AutoDJProcessor::AutoDJError err = pProcessor->toggleAutoDJ(true);
    EXPECT_EQ(AutoDJProcessor::ADJ_OK, err);
    EXPECT_EQ(AutoDJProcessor::ADJ_IDLE, pProcessor->getState());

    // Pretend the track load succeeds.
    deck2.slotLoadTrack(pTrack,
#ifdef __STEM__
            mixxx::StemChannelSelection(),
#endif
            false);
    deck2.fakeTrackLoadedEvent(pTrack);

    // No change to the mode, crossfader or play states.
    EXPECT_EQ(AutoDJProcessor::ADJ_IDLE, pProcessor->getState());
    EXPECT_DOUBLE_EQ(-1.0, mixer.crossfader.get());
    EXPECT_DOUBLE_EQ(1.0, deck1.play.get());
    EXPECT_DOUBLE_EQ(0.0, deck2.play.get());

    // Seek deck 2 to the very end 99 %
    deck2.playposition.set(0.99);

    // Expect that we will transition into LEFT_FADING mode.
    EXPECT_CALL(*pProcessor, emitAutoDJStateChanged(AutoDJProcessor::ADJ_LEFT_FADING));

    // Seek track to 99.9 % it should fade
    // not 100 % because the final step is done by deck2
    deck1.playposition.set(0.999);
    EXPECT_EQ(AutoDJProcessor::ADJ_LEFT_FADING, pProcessor->getState());

    EXPECT_LT(-1.0, mixer.crossfader.get());

    EXPECT_DOUBLE_EQ(1.0, deck1.play.get());
    EXPECT_DOUBLE_EQ(1.0, deck2.play.get());
}

TEST_F(AutoDJProcessorTest, FadeToDeck2_SeekBeforeTransition) {
    TrackId testId = addTrackToCollection(kTrackLocationTest);
    ASSERT_TRUE(testId.isValid());

    // Crossfader starts on the left.
    mixer.crossfader.set(-1.0);
    // Pretend a track is playing on deck 1.
    TrackPointer pTrack = newTestTrack();
    // Load track and mark it playing.
    deck1.slotLoadTrack(pTrack,
#ifdef __STEM__
            mixxx::StemChannelSelection(),
#endif
            true);
    // Indicate the track loaded successfully.
    deck1.fakeTrackLoadedEvent(pTrack);

    PlaylistTableModel* pAutoDJTableModel = pProcessor->getTableModel();
    pAutoDJTableModel->appendTrack(testId);

    EXPECT_CALL(*pProcessor, emitAutoDJStateChanged(AutoDJProcessor::ADJ_IDLE));
    EXPECT_CALL(*pProcessor, emitLoadTrackToPlayer(_, QString("[Channel2]"), false));

    // Enable AutoDJ, we immediately transition into IDLE and request a track
    // load on deck2.
    AutoDJProcessor::AutoDJError err = pProcessor->toggleAutoDJ(true);
    EXPECT_EQ(AutoDJProcessor::ADJ_OK, err);
    EXPECT_EQ(AutoDJProcessor::ADJ_IDLE, pProcessor->getState());

    // Pretend the track load succeeds.
    deck2.slotLoadTrack(pTrack,
#ifdef __STEM__
            mixxx::StemChannelSelection(),
#endif
            false);
    deck2.fakeTrackLoadedEvent(pTrack);

    // No change to the mode, crossfader or play states.
    EXPECT_EQ(AutoDJProcessor::ADJ_IDLE, pProcessor->getState());
    EXPECT_DOUBLE_EQ(-1.0, mixer.crossfader.get());
    EXPECT_DOUBLE_EQ(1.0, deck1.play.get());
    EXPECT_DOUBLE_EQ(0.0, deck2.play.get());

    // Play "to deck" near end
    deck2.play.set(1.0);
    deck2.playposition.set(0.95);

    // Expect that we will transition into LEFT_FADING mode.
    EXPECT_CALL(*pProcessor, emitAutoDJStateChanged(AutoDJProcessor::ADJ_LEFT_FADING));

    // Seek track to 99.9 % it should fade
    // not 100 % because the final step is done by deck2
    deck1.playposition.set(0.999);
    EXPECT_EQ(AutoDJProcessor::ADJ_LEFT_FADING, pProcessor->getState());

    EXPECT_LT(-1.0, mixer.crossfader.get());

    EXPECT_DOUBLE_EQ(0.999, deck1.playposition.get());
    // We expect that the "to Deck" has been seeked to the beginning"
    EXPECT_DOUBLE_EQ(0, deck2.playposition.get());
}

TEST_F(AutoDJProcessorTest, TrackZeroLength) {
    TrackId testId = addTrackToCollection(kTrackLocationTest);
    ASSERT_TRUE(testId.isValid());

    PlaylistTableModel* pAutoDJTableModel = pProcessor->getTableModel();
    // Need two tracks -- one to be loaded in the left deck and one to load in
    // the right deck.
    pAutoDJTableModel->appendTrack(testId);
    pAutoDJTableModel->appendTrack(testId);

    // Expect that we switch into ADJ_ENABLE_P1LOADED first.
    EXPECT_CALL(*pProcessor, emitAutoDJStateChanged(AutoDJProcessor::ADJ_ENABLE_P1LOADED));
    // Expect that we get a load-and-play signal for [Channel1].
    EXPECT_CALL(*pProcessor, emitLoadTrackToPlayer(_, QString("[Channel1]"), true)).Times(2);

    AutoDJProcessor::AutoDJError err = pProcessor->toggleAutoDJ(true);
    EXPECT_EQ(AutoDJProcessor::ADJ_OK, err);
    EXPECT_EQ(AutoDJProcessor::ADJ_ENABLE_P1LOADED, pProcessor->getState());
    // Sets crossfader left and deck 1 playing.
    EXPECT_DOUBLE_EQ(-1.0, mixer.crossfader.get());
    // ADJ_ENABLE_P1LOADED logic does not set play directly. It waits for the
    // engine to load the track and set the deck playing.
    EXPECT_DOUBLE_EQ(0.0, deck1.play.get());
    EXPECT_DOUBLE_EQ(0.0, deck2.play.get());

    // Pretend to load a faulty track with Duration = 0

    // Load the track and mark it playing (as the loadTrackToPlayer signal would
    // have connected to this eventually).
    TrackPointer pTrack(newTestTrack(testId));
    pTrack->setDuration(0);
    deck1.slotLoadTrack(pTrack,
#ifdef __STEM__
            mixxx::StemChannelSelection(),
#endif
            true);

    // Expect that the track is rejected an a new one is loaded
    // Signal that the request to load pTrack succeeded.
    deck1.fakeTrackLoadedEvent(pTrack);
}

TEST_F(AutoDJProcessorTest, FadeToDeck2_ZeroTransition_PlayStopsBeforeEnd) {
    // Reproduces the engine EOF race: play is cleared before playposition
    // reaches fadeBeginPos (1.0 for Full Track / 0 s). Auto DJ must start the
    // next deck instead of treating this as a cueing seek that swaps roles.
    pProcessor->setTransitionMode(AutoDJProcessor::TransitionMode::FixedFullTrack);
    pProcessor->setTransitionTime(0);

    TrackId testId = addTrackToCollection(kTrackLocationTest);
    ASSERT_TRUE(testId.isValid());

    mixer.crossfader.set(-1.0);
    TrackPointer pTrack = newTestTrack();
    pTrack->setDuration(120);
    deck1.slotLoadTrack(pTrack,
#ifdef __STEM__
            mixxx::StemChannelSelection(),
#endif
            true);
    deck1.fakeTrackLoadedEvent(pTrack);

    PlaylistTableModel* pAutoDJTableModel = pProcessor->getTableModel();
    pAutoDJTableModel->appendTrack(testId);

    EXPECT_CALL(*pProcessor, emitAutoDJStateChanged(AutoDJProcessor::ADJ_IDLE));
    EXPECT_CALL(*pProcessor, emitLoadTrackToPlayer(_, QString("[Channel2]"), false));

    AutoDJProcessor::AutoDJError err = pProcessor->toggleAutoDJ(true);
    EXPECT_EQ(AutoDJProcessor::ADJ_OK, err);
    EXPECT_EQ(AutoDJProcessor::ADJ_IDLE, pProcessor->getState());

    deck2.slotLoadTrack(pTrack,
#ifdef __STEM__
            mixxx::StemChannelSelection(),
#endif
            false);
    deck2.fakeTrackLoadedEvent(pTrack);

    EXPECT_EQ(AutoDJProcessor::ADJ_IDLE, pProcessor->getState());
    EXPECT_DOUBLE_EQ(-1.0, mixer.crossfader.get());
    EXPECT_DOUBLE_EQ(1.0, deck1.play.get());
    EXPECT_DOUBLE_EQ(0.0, deck2.play.get());

    // Last playposition tick before EOF, still playing. Fade begins at 1.0.
    deck1.playposition.set(0.999);
    EXPECT_EQ(AutoDJProcessor::ADJ_IDLE, pProcessor->getState());
    EXPECT_DOUBLE_EQ(0.0, deck2.play.get());

    EXPECT_CALL(*pProcessor, emitAutoDJStateChanged(AutoDJProcessor::ADJ_LEFT_FADING));

    // Engine stops play at EOF before playposition reaches 1.0.
    deck1.play.set(0.0);

    EXPECT_EQ(AutoDJProcessor::ADJ_LEFT_FADING, pProcessor->getState());
    EXPECT_DOUBLE_EQ(1.0, mixer.crossfader.get());
    EXPECT_DOUBLE_EQ(0.0, deck1.play.get());
    EXPECT_DOUBLE_EQ(1.0, deck2.play.get());

    // A delayed playposition callback at 0.999 must not swap from/to roles.
    deck1.playposition.set(0.999);
    EXPECT_EQ(AutoDJProcessor::ADJ_LEFT_FADING, pProcessor->getState());
    EXPECT_DOUBLE_EQ(0.0, deck1.play.get());
    EXPECT_DOUBLE_EQ(1.0, deck2.play.get());
}

TEST_F(AutoDJProcessorTest, FadeToDeck2_ZeroTransition_MidTrackPauseDoesNotFade) {
    pProcessor->setTransitionMode(AutoDJProcessor::TransitionMode::FixedFullTrack);
    pProcessor->setTransitionTime(0);

    TrackId testId = addTrackToCollection(kTrackLocationTest);
    ASSERT_TRUE(testId.isValid());

    mixer.crossfader.set(-1.0);
    TrackPointer pTrack = newTestTrack();
    pTrack->setDuration(120);
    deck1.slotLoadTrack(pTrack,
#ifdef __STEM__
            mixxx::StemChannelSelection(),
#endif
            true);
    deck1.fakeTrackLoadedEvent(pTrack);

    PlaylistTableModel* pAutoDJTableModel = pProcessor->getTableModel();
    pAutoDJTableModel->appendTrack(testId);

    EXPECT_CALL(*pProcessor, emitAutoDJStateChanged(AutoDJProcessor::ADJ_IDLE));
    EXPECT_CALL(*pProcessor, emitLoadTrackToPlayer(_, QString("[Channel2]"), false));

    AutoDJProcessor::AutoDJError err = pProcessor->toggleAutoDJ(true);
    EXPECT_EQ(AutoDJProcessor::ADJ_OK, err);
    EXPECT_EQ(AutoDJProcessor::ADJ_IDLE, pProcessor->getState());

    deck2.slotLoadTrack(pTrack,
#ifdef __STEM__
            mixxx::StemChannelSelection(),
#endif
            false);
    deck2.fakeTrackLoadedEvent(pTrack);

    deck1.playposition.set(0.5);
    EXPECT_EQ(AutoDJProcessor::ADJ_IDLE, pProcessor->getState());

    // Pausing the from-deck in the middle of the track is not EOF.
    deck1.play.set(0.0);
    EXPECT_EQ(AutoDJProcessor::ADJ_IDLE, pProcessor->getState());
    EXPECT_DOUBLE_EQ(-1.0, mixer.crossfader.get());
    EXPECT_DOUBLE_EQ(0.0, deck1.play.get());
    EXPECT_DOUBLE_EQ(0.0, deck2.play.get());
}

TEST_F(AutoDJProcessorTest, FadeToDeck2_ZeroTransition_DelayedPlaypositionAfterStop) {
    // Engine may emit play=0 first, then a delayed playposition near EOF.
    // That must start the transition, not a cueing-seek role swap.
    pProcessor->setTransitionMode(AutoDJProcessor::TransitionMode::FixedFullTrack);
    pProcessor->setTransitionTime(0);

    TrackId testId = addTrackToCollection(kTrackLocationTest);
    ASSERT_TRUE(testId.isValid());

    mixer.crossfader.set(-1.0);
    TrackPointer pTrack = newTestTrack();
    pTrack->setDuration(120);
    deck1.slotLoadTrack(pTrack,
#ifdef __STEM__
            mixxx::StemChannelSelection(),
#endif
            true);
    deck1.fakeTrackLoadedEvent(pTrack);

    PlaylistTableModel* pAutoDJTableModel = pProcessor->getTableModel();
    pAutoDJTableModel->appendTrack(testId);

    EXPECT_CALL(*pProcessor, emitAutoDJStateChanged(AutoDJProcessor::ADJ_IDLE));
    EXPECT_CALL(*pProcessor, emitLoadTrackToPlayer(_, QString("[Channel2]"), false));

    AutoDJProcessor::AutoDJError err = pProcessor->toggleAutoDJ(true);
    EXPECT_EQ(AutoDJProcessor::ADJ_OK, err);
    EXPECT_EQ(AutoDJProcessor::ADJ_IDLE, pProcessor->getState());

    deck2.slotLoadTrack(pTrack,
#ifdef __STEM__
            mixxx::StemChannelSelection(),
#endif
            false);
    deck2.fakeTrackLoadedEvent(pTrack);

    deck1.playposition.set(0.5);
    deck1.play.set(0.0);
    EXPECT_EQ(AutoDJProcessor::ADJ_IDLE, pProcessor->getState());
    EXPECT_DOUBLE_EQ(0.0, deck2.play.get());

    EXPECT_CALL(*pProcessor, emitAutoDJStateChanged(AutoDJProcessor::ADJ_LEFT_FADING));

    deck1.playposition.set(0.999);

    EXPECT_EQ(AutoDJProcessor::ADJ_LEFT_FADING, pProcessor->getState());
    EXPECT_DOUBLE_EQ(1.0, mixer.crossfader.get());
    EXPECT_DOUBLE_EQ(0.0, deck1.play.get());
    EXPECT_DOUBLE_EQ(1.0, deck2.play.get());
}

TEST_F(AutoDJProcessorTest, CustomTransition_Applied) {
    pProcessor->setTransitionMode(AutoDJProcessor::TransitionMode::FixedFullTrack);
    TrackPointer pFromTrack = addTrackToCollectionWithDuration(kTrackLocationTest, 100);
    TrackPointer pToTrack = addTrackToCollectionWithDuration(kOtherTrackLocationTest, 100);
    ASSERT_TRUE(pFromTrack && pToTrack);
    // Fade from 60 s to 80 s, instead of the automatic 90 s to 100 s.
    saveCustomTransition(pFromTrack, pToTrack, 60, 80, 30);

    enableAutoDJAndLoadNextTrack(pFromTrack, pToTrack);
    // The incoming track is cued at the custom start position.
    EXPECT_DOUBLE_EQ(0.3, deck2.playposition.get());

    deck1.playposition.set(0.55);
    EXPECT_EQ(AutoDJProcessor::ADJ_IDLE, pProcessor->getState());

    EXPECT_CALL(*pProcessor, emitAutoDJStateChanged(AutoDJProcessor::ADJ_LEFT_FADING));
    deck1.playposition.set(0.6);
    EXPECT_EQ(AutoDJProcessor::ADJ_LEFT_FADING, pProcessor->getState());
    EXPECT_DOUBLE_EQ(1.0, deck2.play.get());

    // Halfway through the fade.
    deck1.playposition.set(0.7);
    EXPECT_NEAR(0.0, mixer.crossfader.get(), 1e-9);
    deck1.playposition.set(0.8);
    EXPECT_DOUBLE_EQ(1.0, mixer.crossfader.get());
}

TEST_F(AutoDJProcessorTest, CustomTransition_CueingSeekKeepsFade) {
    pProcessor->setTransitionMode(AutoDJProcessor::TransitionMode::FixedFullTrack);
    TrackPointer pFromTrack = addTrackToCollectionWithDuration(kTrackLocationTest, 100);
    TrackPointer pToTrack = addTrackToCollectionWithDuration(kOtherTrackLocationTest, 100);
    ASSERT_TRUE(pFromTrack && pToTrack);
    saveCustomTransition(pFromTrack, pToTrack, 60, 80, 30);

    enableAutoDJAndLoadNextTrack(pFromTrack, pToTrack);
    EXPECT_DOUBLE_EQ(0.3, deck2.playposition.get());

    // The user cues the incoming track elsewhere. Its position is kept, like
    // with automatic transitions, and the custom fade still applies.
    deck2.playposition.set(0.1);

    EXPECT_CALL(*pProcessor, emitAutoDJStateChanged(AutoDJProcessor::ADJ_LEFT_FADING));
    deck1.playposition.set(0.6);
    EXPECT_EQ(AutoDJProcessor::ADJ_LEFT_FADING, pProcessor->getState());
    EXPECT_DOUBLE_EQ(0.1, deck2.playposition.get());
}

TEST_F(AutoDJProcessorTest, CustomTransition_OutOfRange) {
    pProcessor->setTransitionMode(AutoDJProcessor::TransitionMode::FixedFullTrack);
    TrackPointer pFromTrack = addTrackToCollectionWithDuration(kTrackLocationTest, 100);
    TrackPointer pToTrack = addTrackToCollectionWithDuration(kOtherTrackLocationTest, 100);
    ASSERT_TRUE(pFromTrack && pToTrack);
    // The fade would end after the end of the outgoing track.
    saveCustomTransition(pFromTrack, pToTrack, 60, 120, 30);

    enableAutoDJAndLoadNextTrack(pFromTrack, pToTrack);
    // The automatic transition is used instead.
    EXPECT_DOUBLE_EQ(0.0, deck2.playposition.get());

    deck1.playposition.set(0.8);
    EXPECT_EQ(AutoDJProcessor::ADJ_IDLE, pProcessor->getState());

    EXPECT_CALL(*pProcessor, emitAutoDJStateChanged(AutoDJProcessor::ADJ_LEFT_FADING));
    deck1.playposition.set(0.9);
    EXPECT_EQ(AutoDJProcessor::ADJ_LEFT_FADING, pProcessor->getState());
}

TEST_F(AutoDJProcessorTest, CustomTransition_BehindPlayPosition) {
    pProcessor->setTransitionMode(AutoDJProcessor::TransitionMode::FixedFullTrack);
    TrackPointer pFromTrack = addTrackToCollectionWithDuration(kTrackLocationTest, 100);
    TrackPointer pToTrack = addTrackToCollectionWithDuration(kOtherTrackLocationTest, 100);
    ASSERT_TRUE(pFromTrack && pToTrack);
    saveCustomTransition(pFromTrack, pToTrack, 60, 80, 30);

    // The outgoing track has already passed the custom fade begin.
    deck1.playposition.set(0.7);
    enableAutoDJAndLoadNextTrack(pFromTrack, pToTrack);
    // The automatic transition is used instead.
    EXPECT_DOUBLE_EQ(0.0, deck2.playposition.get());

    deck1.playposition.set(0.8);
    EXPECT_EQ(AutoDJProcessor::ADJ_IDLE, pProcessor->getState());

    EXPECT_CALL(*pProcessor, emitAutoDJStateChanged(AutoDJProcessor::ADJ_LEFT_FADING));
    deck1.playposition.set(0.9);
    EXPECT_EQ(AutoDJProcessor::ADJ_LEFT_FADING, pProcessor->getState());
}

TEST_F(AutoDJProcessorTest, CustomTransition_ReversedPairNotApplied) {
    pProcessor->setTransitionMode(AutoDJProcessor::TransitionMode::FixedFullTrack);
    TrackPointer pFromTrack = addTrackToCollectionWithDuration(kTrackLocationTest, 100);
    TrackPointer pToTrack = addTrackToCollectionWithDuration(kOtherTrackLocationTest, 100);
    ASSERT_TRUE(pFromTrack && pToTrack);
    saveCustomTransition(pToTrack, pFromTrack, 60, 80, 30);

    enableAutoDJAndLoadNextTrack(pFromTrack, pToTrack);
    EXPECT_DOUBLE_EQ(0.0, deck2.playposition.get());

    deck1.playposition.set(0.8);
    EXPECT_EQ(AutoDJProcessor::ADJ_IDLE, pProcessor->getState());
}

TEST_F(AutoDJProcessorTest, CustomTransition_QueueDuration) {
    TrackPointer pFirstTrack = addTrackToCollectionWithDuration(kTrackLocationTest, 100);
    TrackPointer pSecondTrack = addTrackToCollectionWithDuration(kOtherTrackLocationTest, 100);
    ASSERT_TRUE(pFirstTrack && pSecondTrack);
    // The fade cuts 40 s off the first track, the start 30 s off the second.
    saveCustomTransition(pFirstTrack, pSecondTrack, 60, 80, 30);

    pProcessor->setTransitionMode(AutoDJProcessor::TransitionMode::FixedFullTrack);
    PlaylistTableModel* pAutoDJTableModel = pProcessor->getTableModel();
    pAutoDJTableModel->appendTrack(pFirstTrack->getId());
    pAutoDJTableModel->appendTrack(pSecondTrack->getId());
    EXPECT_DOUBLE_EQ(130.0, pProcessor->getQueueDuration().toDoubleSeconds());

    pProcessor->setTransitionMode(AutoDJProcessor::TransitionMode::FullIntroOutro);
    EXPECT_DOUBLE_EQ(130.0, pProcessor->getQueueDuration().toDoubleSeconds());
}

TEST_F(AutoDJProcessorTest, CustomTransition_StartTooLateForFade) {
    pProcessor->setTransitionMode(AutoDJProcessor::TransitionMode::FixedFullTrack);
    TrackPointer pFromTrack = addTrackToCollectionWithDuration(kTrackLocationTest, 100);
    TrackPointer pToTrack = addTrackToCollectionWithDuration(kOtherTrackLocationTest, 100);
    ASSERT_TRUE(pFromTrack && pToTrack);
    // The incoming track would end 10 s into the 20 s fade.
    saveCustomTransition(pFromTrack, pToTrack, 60, 80, 90);

    enableAutoDJAndLoadNextTrack(pFromTrack, pToTrack);
    // The automatic transition is used instead.
    EXPECT_DOUBLE_EQ(0.0, deck2.playposition.get());

    deck1.playposition.set(0.8);
    EXPECT_EQ(AutoDJProcessor::ADJ_IDLE, pProcessor->getState());
}

TEST_F(AutoDJProcessorTest, CustomTransition_CueingSeekTooLateForFade) {
    pProcessor->setTransitionMode(AutoDJProcessor::TransitionMode::FixedFullTrack);
    TrackPointer pFromTrack = addTrackToCollectionWithDuration(kTrackLocationTest, 100);
    TrackPointer pToTrack = addTrackToCollectionWithDuration(kOtherTrackLocationTest, 100);
    ASSERT_TRUE(pFromTrack && pToTrack);
    saveCustomTransition(pFromTrack, pToTrack, 60, 80, 30);

    enableAutoDJAndLoadNextTrack(pFromTrack, pToTrack);
    // Keep a track in the queue for the deck that becomes free.
    pProcessor->getTableModel()->appendTrack(pFromTrack->getId());
    // The user cues the incoming track too close to its end for the fade.
    deck2.playposition.set(0.95);

    // It is re-cued to the custom start when the fade begins.
    EXPECT_CALL(*pProcessor, emitAutoDJStateChanged(AutoDJProcessor::ADJ_LEFT_FADING));
    deck1.playposition.set(0.6);
    EXPECT_EQ(AutoDJProcessor::ADJ_LEFT_FADING, pProcessor->getState());
    EXPECT_DOUBLE_EQ(0.3, deck2.playposition.get());

    // The fade completes and Auto DJ continues.
    deck1.playposition.set(0.8);
    EXPECT_DOUBLE_EQ(1.0, mixer.crossfader.get());
    // The next callback stops the outgoing track.
    deck1.playposition.set(0.81);
    EXPECT_DOUBLE_EQ(0.0, deck1.play.get());

    EXPECT_CALL(*pProcessor, emitAutoDJStateChanged(AutoDJProcessor::ADJ_IDLE));
    EXPECT_CALL(*pProcessor, emitLoadTrackToPlayer(_, QString("[Channel1]"), false));
    deck2.playposition.set(0.5);
    EXPECT_EQ(AutoDJProcessor::ADJ_IDLE, pProcessor->getState());
}

TEST_F(AutoDJProcessorTest, CustomTransition_SavedForLoadedPair) {
    pProcessor->setTransitionMode(AutoDJProcessor::TransitionMode::FixedFullTrack);
    TrackPointer pFromTrack = addTrackToCollectionWithDuration(kTrackLocationTest, 100);
    TrackPointer pToTrack = addTrackToCollectionWithDuration(kOtherTrackLocationTest, 100);
    ASSERT_TRUE(pFromTrack && pToTrack);

    enableAutoDJAndLoadNextTrack(pFromTrack, pToTrack);
    EXPECT_DOUBLE_EQ(0.0, deck2.playposition.get());

    // The new transition applies at once, and the incoming track is re-cued.
    saveCustomTransition(pFromTrack, pToTrack, 60, 80, 30);
    EXPECT_DOUBLE_EQ(0.3, deck2.playposition.get());

    EXPECT_CALL(*pProcessor, emitAutoDJStateChanged(AutoDJProcessor::ADJ_LEFT_FADING));
    deck1.playposition.set(0.6);
    EXPECT_EQ(AutoDJProcessor::ADJ_LEFT_FADING, pProcessor->getState());
}

TEST_F(AutoDJProcessorTest, CustomTransition_DeletedForLoadedPair) {
    pProcessor->setTransitionMode(AutoDJProcessor::TransitionMode::FixedFullTrack);
    TrackPointer pFromTrack = addTrackToCollectionWithDuration(kTrackLocationTest, 100);
    TrackPointer pToTrack = addTrackToCollectionWithDuration(kOtherTrackLocationTest, 100);
    ASSERT_TRUE(pFromTrack && pToTrack);
    saveCustomTransition(pFromTrack, pToTrack, 60, 80, 30);

    enableAutoDJAndLoadNextTrack(pFromTrack, pToTrack);
    EXPECT_DOUBLE_EQ(0.3, deck2.playposition.get());

    // The automatic transition applies again.
    ASSERT_TRUE(internalCollection()->deleteAutoDJTransitions(
            {{pFromTrack->getId(), pToTrack->getId()}}));
    EXPECT_DOUBLE_EQ(0.0, deck2.playposition.get());

    deck1.playposition.set(0.6);
    EXPECT_EQ(AutoDJProcessor::ADJ_IDLE, pProcessor->getState());

    EXPECT_CALL(*pProcessor, emitAutoDJStateChanged(AutoDJProcessor::ADJ_LEFT_FADING));
    deck1.playposition.set(0.9);
    EXPECT_EQ(AutoDJProcessor::ADJ_LEFT_FADING, pProcessor->getState());
}

TEST_F(AutoDJProcessorTest, CustomTransition_SavedWhileToDeckPlays) {
    pProcessor->setTransitionMode(AutoDJProcessor::TransitionMode::FixedFullTrack);
    TrackPointer pFromTrack = addTrackToCollectionWithDuration(kTrackLocationTest, 100);
    TrackPointer pToTrack = addTrackToCollectionWithDuration(kOtherTrackLocationTest, 100);
    ASSERT_TRUE(pFromTrack && pToTrack);

    enableAutoDJAndLoadNextTrack(pFromTrack, pToTrack);
    // The user previews the incoming track.
    deck2.play.set(1.0);
    deck2.playposition.set(0.1);

    // The new fade applies, but the playing track is not re-cued.
    saveCustomTransition(pFromTrack, pToTrack, 60, 80, 30);
    EXPECT_DOUBLE_EQ(0.1, deck2.playposition.get());

    EXPECT_CALL(*pProcessor, emitAutoDJStateChanged(AutoDJProcessor::ADJ_LEFT_FADING));
    deck1.playposition.set(0.6);
    EXPECT_EQ(AutoDJProcessor::ADJ_LEFT_FADING, pProcessor->getState());
    EXPECT_DOUBLE_EQ(0.1, deck2.playposition.get());
}

TEST_F(AutoDJProcessorTest, CustomTransition_SavedDuringFade) {
    pProcessor->setTransitionMode(AutoDJProcessor::TransitionMode::FixedFullTrack);
    TrackPointer pFromTrack = addTrackToCollectionWithDuration(kTrackLocationTest, 100);
    TrackPointer pToTrack = addTrackToCollectionWithDuration(kOtherTrackLocationTest, 100);
    ASSERT_TRUE(pFromTrack && pToTrack);
    saveCustomTransition(pFromTrack, pToTrack, 60, 80, 30);

    enableAutoDJAndLoadNextTrack(pFromTrack, pToTrack);
    EXPECT_CALL(*pProcessor, emitAutoDJStateChanged(AutoDJProcessor::ADJ_LEFT_FADING));
    deck1.playposition.set(0.6);
    EXPECT_EQ(AutoDJProcessor::ADJ_LEFT_FADING, pProcessor->getState());

    // The running fade is not changed.
    saveCustomTransition(pFromTrack, pToTrack, 70, 90, 10);
    EXPECT_EQ(AutoDJProcessor::ADJ_LEFT_FADING, pProcessor->getState());
    EXPECT_DOUBLE_EQ(0.3, deck2.playposition.get());
    deck1.playposition.set(0.7);
    EXPECT_NEAR(0.0, mixer.crossfader.get(), 1e-9);
}

TEST_F(AutoDJProcessorTest, CustomTransition_SavedForQueuedPair) {
    TrackPointer pFirstTrack = addTrackToCollectionWithDuration(kTrackLocationTest, 100);
    TrackPointer pSecondTrack = addTrackToCollectionWithDuration(kOtherTrackLocationTest, 100);
    ASSERT_TRUE(pFirstTrack && pSecondTrack);
    // Without intro and outro cues, the automatic fade takes the 10 s
    // transition time.
    pProcessor->setTransitionMode(AutoDJProcessor::TransitionMode::FullIntroOutro);
    PlaylistTableModel* pAutoDJTableModel = pProcessor->getTableModel();
    pAutoDJTableModel->appendTrack(pFirstTrack->getId());
    pAutoDJTableModel->appendTrack(pSecondTrack->getId());
    EXPECT_DOUBLE_EQ(190.0, pProcessor->getQueueDuration().toDoubleSeconds());

    saveCustomTransition(pFirstTrack, pSecondTrack, 60, 80, 30);
    EXPECT_DOUBLE_EQ(130.0, pProcessor->getQueueDuration().toDoubleSeconds());

    ASSERT_TRUE(internalCollection()->deleteAutoDJTransitions(
            {{pFirstTrack->getId(), pSecondTrack->getId()}}));
    EXPECT_DOUBLE_EQ(190.0, pProcessor->getQueueDuration().toDoubleSeconds());
}

TEST_F(AutoDJProcessorTest, CustomTransition_SwitchedOffAndOn) {
    pProcessor->setTransitionMode(AutoDJProcessor::TransitionMode::FixedFullTrack);
    TrackPointer pFromTrack = addTrackToCollectionWithDuration(kTrackLocationTest, 100);
    TrackPointer pToTrack = addTrackToCollectionWithDuration(kOtherTrackLocationTest, 100);
    ASSERT_TRUE(pFromTrack && pToTrack);
    saveCustomTransition(pFromTrack, pToTrack, 60, 80, 30);

    enableAutoDJAndLoadNextTrack(pFromTrack, pToTrack);
    EXPECT_DOUBLE_EQ(0.3, deck2.playposition.get());

    // The incoming track returns to its automatic start position.
    pProcessor->setCustomTransitionsEnabled(false);
    EXPECT_DOUBLE_EQ(0.0, deck2.playposition.get());

    // Edits don't re-cue it while custom transitions are off.
    deck2.playposition.set(0.1);
    saveCustomTransition(pFromTrack, pToTrack, 60, 80, 40);
    EXPECT_DOUBLE_EQ(0.1, deck2.playposition.get());

    // The stored transition is kept.
    pProcessor->setCustomTransitionsEnabled(true);
    EXPECT_DOUBLE_EQ(0.4, deck2.playposition.get());

    pProcessor->setCustomTransitionsEnabled(false);
    deck1.playposition.set(0.6);
    EXPECT_EQ(AutoDJProcessor::ADJ_IDLE, pProcessor->getState());
    EXPECT_CALL(*pProcessor, emitAutoDJStateChanged(AutoDJProcessor::ADJ_LEFT_FADING));
    deck1.playposition.set(0.9);
    EXPECT_EQ(AutoDJProcessor::ADJ_LEFT_FADING, pProcessor->getState());
}

TEST_F(AutoDJProcessorTest, CustomTransition_SwitchKeepsCueOfOtherPairs) {
    pProcessor->setTransitionMode(AutoDJProcessor::TransitionMode::FixedFullTrack);
    TrackPointer pFromTrack = addTrackToCollectionWithDuration(kTrackLocationTest, 100);
    TrackPointer pToTrack = addTrackToCollectionWithDuration(kOtherTrackLocationTest, 100);
    ASSERT_TRUE(pFromTrack && pToTrack);

    enableAutoDJAndLoadNextTrack(pFromTrack, pToTrack);
    deck2.playposition.set(0.1);
    pProcessor->setCustomTransitionsEnabled(false);
    EXPECT_DOUBLE_EQ(0.1, deck2.playposition.get());
    pProcessor->setCustomTransitionsEnabled(true);
    EXPECT_DOUBLE_EQ(0.1, deck2.playposition.get());
}

TEST_F(AutoDJProcessorTest, CustomTransition_SwitchedOffQueueDuration) {
    pProcessor->setTransitionMode(AutoDJProcessor::TransitionMode::FullIntroOutro);
    TrackPointer pFirstTrack = addTrackToCollectionWithDuration(kTrackLocationTest, 100);
    TrackPointer pSecondTrack = addTrackToCollectionWithDuration(kOtherTrackLocationTest, 100);
    ASSERT_TRUE(pFirstTrack && pSecondTrack);
    saveCustomTransition(pFirstTrack, pSecondTrack, 60, 80, 30);
    PlaylistTableModel* pAutoDJTableModel = pProcessor->getTableModel();
    pAutoDJTableModel->appendTrack(pFirstTrack->getId());
    pAutoDJTableModel->appendTrack(pSecondTrack->getId());
    EXPECT_DOUBLE_EQ(130.0, pProcessor->getQueueDuration().toDoubleSeconds());

    pProcessor->setCustomTransitionsEnabled(false);
    EXPECT_DOUBLE_EQ(190.0, pProcessor->getQueueDuration().toDoubleSeconds());
}

TEST_F(AutoDJProcessorTest, CustomTransition_QueuedPairs) {
    TrackPointer pFirstTrack = addTrackToCollectionWithDuration(kTrackLocationTest, 100);
    TrackPointer pSecondTrack = addTrackToCollectionWithDuration(kOtherTrackLocationTest, 100);
    ASSERT_TRUE(pFirstTrack && pSecondTrack);
    PlaylistTableModel* pAutoDJTableModel = pProcessor->getTableModel();
    pAutoDJTableModel->appendTrack(pFirstTrack->getId());
    pAutoDJTableModel->appendTrack(pSecondTrack->getId());
    pAutoDJTableModel->appendTrack(pFirstTrack->getId());
    EXPECT_FALSE(pProcessor->hasCustomTransitionToNextTrack(0));

    // Only the pair in this order has a transition, and the last track has no
    // next one.
    saveCustomTransition(pFirstTrack, pSecondTrack, 60, 80, 30);
    EXPECT_TRUE(pProcessor->hasCustomTransitionToNextTrack(0));
    EXPECT_FALSE(pProcessor->hasCustomTransitionToNextTrack(1));
    EXPECT_FALSE(pProcessor->hasCustomTransitionToNextTrack(2));

    pProcessor->setCustomTransitionsEnabled(false);
    EXPECT_FALSE(pProcessor->hasCustomTransitionToNextTrack(0));
}

TEST_F(AutoDJProcessorTest, CustomTransition_MarkedInQueue) {
    TrackPointer pFirstTrack = addTrackToCollectionWithDuration(kTrackLocationTest, 100);
    TrackPointer pSecondTrack = addTrackToCollectionWithDuration(kOtherTrackLocationTest, 100);
    ASSERT_TRUE(pFirstTrack && pSecondTrack);
    PlaylistTableModel* pAutoDJTableModel = pProcessor->getTableModel();
    pAutoDJTableModel->appendTrack(pFirstTrack->getId());
    pAutoDJTableModel->appendTrack(pSecondTrack->getId());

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

TEST_F(AutoDJProcessorTest, TransitionRanges) {
    pProcessor->setTransitionMode(AutoDJProcessor::TransitionMode::FixedFullTrack);
    TrackPointer pFromTrack = addTrackToCollectionWithDuration(kTrackLocationTest, 100);
    TrackPointer pToTrack = addTrackToCollectionWithDuration(kOtherTrackLocationTest, 200);
    ASSERT_TRUE(pFromTrack && pToTrack);
    saveCustomTransition(pFromTrack, pToTrack, 60, 80, 30);

    const auto expectRange = [](const FakeDeck& deck, double start, double end) {
        SCOPED_TRACE(deck.getGroup().toStdString());
        EXPECT_NEAR(start, deck.transitionStartPos.get(), 1e-3);
        EXPECT_NEAR(end, deck.transitionEndPos.get(), 1e-3);
    };
    const double fromSecond = pFromTrack->getSampleRate() * 2.0;
    const double toSecond = pToTrack->getSampleRate() * 2.0;
    expectRange(deck1, Cue::kNoPosition, Cue::kNoPosition);
    expectRange(deck2, Cue::kNoPosition, Cue::kNoPosition);

    enableAutoDJAndLoadNextTrack(pFromTrack, pToTrack);
    expectRange(deck1, 60 * fromSecond, 80 * fromSecond);
    expectRange(deck2, 30 * toSecond, 50 * toSecond);

    // Automatic transitions are shown as well.
    pProcessor->setCustomTransitionsEnabled(false);
    expectRange(deck1, 90 * fromSecond, 100 * fromSecond);
    expectRange(deck2, 0, 10 * toSecond);
    pProcessor->setCustomTransitionsEnabled(true);

    // The ranges stay during the fade and disappear once it is complete.
    pProcessor->getTableModel()->appendTrack(pFromTrack->getId());
    EXPECT_CALL(*pProcessor, emitAutoDJStateChanged(AutoDJProcessor::ADJ_LEFT_FADING));
    deck1.playposition.set(0.6);
    expectRange(deck1, 60 * fromSecond, 80 * fromSecond);
    expectRange(deck2, 30 * toSecond, 50 * toSecond);
    deck1.playposition.set(0.8);
    deck1.playposition.set(0.81);
    EXPECT_CALL(*pProcessor, emitAutoDJStateChanged(AutoDJProcessor::ADJ_IDLE));
    EXPECT_CALL(*pProcessor, emitLoadTrackToPlayer(_, QString("[Channel1]"), false));
    deck2.playposition.set(0.3);
    expectRange(deck1, Cue::kNoPosition, Cue::kNoPosition);
    expectRange(deck2, Cue::kNoPosition, Cue::kNoPosition);
}

TEST_F(AutoDJProcessorTest, TransitionRanges_AutoDJDisabled) {
    pProcessor->setTransitionMode(AutoDJProcessor::TransitionMode::FixedFullTrack);
    TrackPointer pFromTrack = addTrackToCollectionWithDuration(kTrackLocationTest, 100);
    TrackPointer pToTrack = addTrackToCollectionWithDuration(kOtherTrackLocationTest, 100);
    ASSERT_TRUE(pFromTrack && pToTrack);

    enableAutoDJAndLoadNextTrack(pFromTrack, pToTrack);
    EXPECT_NE(Cue::kNoPosition, deck1.transitionStartPos.get());

    EXPECT_CALL(*pProcessor, emitAutoDJStateChanged(AutoDJProcessor::ADJ_DISABLED));
    pProcessor->toggleAutoDJ(false);
    EXPECT_DOUBLE_EQ(Cue::kNoPosition, deck1.transitionStartPos.get());
}

TEST_F(AutoDJProcessorTest, AutomaticTransition_MatchesDecks) {
    pProcessor->setTransitionMode(AutoDJProcessor::TransitionMode::FullIntroOutro);
    TrackPointer pFromTrack = addTrackToCollectionWithDuration(kTrackLocationTest, 100);
    TrackPointer pToTrack = addTrackToCollectionWithDuration(kOtherTrackLocationTest, 100);
    ASSERT_TRUE(pFromTrack && pToTrack);
    // The outro is 10 seconds long, the intro 15 seconds.
    const double fromSampleRate = pFromTrack->getSampleRate();
    const double toSampleRate = pToTrack->getSampleRate();
    pFromTrack->createAndAddCue(mixxx::CueType::Outro,
            Cue::kNoHotCue,
            mixxx::audio::FramePos(80 * fromSampleRate),
            mixxx::audio::FramePos(90 * fromSampleRate));
    pToTrack->createAndAddCue(mixxx::CueType::Intro,
            Cue::kNoHotCue,
            mixxx::audio::FramePos(5 * toSampleRate),
            mixxx::audio::FramePos(20 * toSampleRate));

    const std::optional<AutoDJTransition> transition =
            pProcessor->calculateAutomaticTransition(pFromTrack, pToTrack);
    ASSERT_TRUE(transition);
    EXPECT_EQ(pFromTrack->getId(), transition->fromTrackId);
    EXPECT_EQ(pToTrack->getId(), transition->toTrackId);
    EXPECT_DOUBLE_EQ(80 * fromSampleRate, transition->fadeBeginPosition.value());
    EXPECT_DOUBLE_EQ(90 * fromSampleRate, transition->fadeEndPosition.value());
    EXPECT_DOUBLE_EQ(5 * toSampleRate, transition->startPosition.value());

    // The decks get the same transition from their cue controls.
    deck1.outroStartPos.set(80 * kChannelCount * fromSampleRate);
    deck1.outroEndPos.set(90 * kChannelCount * fromSampleRate);
    deck2.introStartPos.set(5 * kChannelCount * toSampleRate);
    deck2.introEndPos.set(20 * kChannelCount * toSampleRate);
    enableAutoDJAndLoadNextTrack(pFromTrack, pToTrack);
    EXPECT_DOUBLE_EQ(0.05, deck2.playposition.get());

    deck1.playposition.set(0.79);
    EXPECT_EQ(AutoDJProcessor::ADJ_IDLE, pProcessor->getState());
    EXPECT_CALL(*pProcessor, emitAutoDJStateChanged(AutoDJProcessor::ADJ_LEFT_FADING));
    deck1.playposition.set(0.8);
    EXPECT_EQ(AutoDJProcessor::ADJ_LEFT_FADING, pProcessor->getState());
    deck1.playposition.set(0.85);
    EXPECT_NEAR(0.0, mixer.crossfader.get(), 1e-9);
}

TEST_F(AutoDJProcessorTest, AutomaticTransition_IgnoresCustomTransition) {
    pProcessor->setTransitionMode(AutoDJProcessor::TransitionMode::FixedFullTrack);
    TrackPointer pFromTrack = addTrackToCollectionWithDuration(kTrackLocationTest, 100);
    TrackPointer pToTrack = addTrackToCollectionWithDuration(kOtherTrackLocationTest, 100);
    ASSERT_TRUE(pFromTrack && pToTrack);
    saveCustomTransition(pFromTrack, pToTrack, 60, 80, 30);

    const std::optional<AutoDJTransition> transition =
            pProcessor->calculateAutomaticTransition(pFromTrack, pToTrack);
    ASSERT_TRUE(transition);
    const double sampleRate = pFromTrack->getSampleRate();
    EXPECT_DOUBLE_EQ(90 * sampleRate, transition->fadeBeginPosition.value());
    EXPECT_DOUBLE_EQ(100 * sampleRate, transition->fadeEndPosition.value());
    EXPECT_DOUBLE_EQ(0.0, transition->startPosition.value());
}

TEST_F(AutoDJProcessorTest, AutomaticTransition_TrackTooShort) {
    TrackPointer pFromTrack = addTrackToCollectionWithDuration(kTrackLocationTest, 100);
    TrackPointer pToTrack = addTrackToCollectionWithDuration(kOtherTrackLocationTest, 0.1);
    ASSERT_TRUE(pFromTrack && pToTrack);

    EXPECT_EQ(std::nullopt, pProcessor->calculateAutomaticTransition(pFromTrack, pToTrack));
    EXPECT_EQ(std::nullopt, pProcessor->calculateAutomaticTransition(pToTrack, pFromTrack));
}

TEST_F(AutoDJProcessorTest, CurrentTransitionTracks) {
    pProcessor->setTransitionMode(AutoDJProcessor::TransitionMode::FixedFullTrack);
    TrackPointer pFromTrack = addTrackToCollectionWithDuration(kTrackLocationTest, 100);
    TrackPointer pToTrack = addTrackToCollectionWithDuration(kOtherTrackLocationTest, 100);
    ASSERT_TRUE(pFromTrack && pToTrack);
    saveCustomTransition(pFromTrack, pToTrack, 60, 80, 30);
    const auto noTracks = std::make_pair(TrackPointer(), TrackPointer());
    EXPECT_EQ(noTracks, pProcessor->getCurrentTransitionTracks());

    QSignalSpy transitionCalculatedSpy(
            pProcessor.data(), &AutoDJProcessor::transitionCalculated);
    enableAutoDJAndLoadNextTrack(pFromTrack, pToTrack);
    EXPECT_FALSE(transitionCalculatedSpy.isEmpty());
    EXPECT_EQ(std::make_pair(pFromTrack, pToTrack), pProcessor->getCurrentTransitionTracks());

    // Keep a track in the queue for the deck that becomes free.
    pProcessor->getTableModel()->appendTrack(pFromTrack->getId());
    EXPECT_CALL(*pProcessor, emitAutoDJStateChanged(AutoDJProcessor::ADJ_LEFT_FADING));
    deck1.playposition.set(0.6);
    EXPECT_EQ(std::make_pair(pFromTrack, pToTrack), pProcessor->getCurrentTransitionTracks());

    // Once the fade is complete, there is no transition until the next track
    // is loaded.
    deck1.playposition.set(0.8);
    deck1.playposition.set(0.81);
    EXPECT_CALL(*pProcessor, emitAutoDJStateChanged(AutoDJProcessor::ADJ_IDLE));
    EXPECT_CALL(*pProcessor, emitLoadTrackToPlayer(_, QString("[Channel1]"), false));
    deck2.playposition.set(0.5);
    EXPECT_EQ(AutoDJProcessor::ADJ_IDLE, pProcessor->getState());
    EXPECT_EQ(noTracks, pProcessor->getCurrentTransitionTracks());
}

// The editor model reads Auto DJ, so its tests share the Auto DJ fixture.
class AutoDJTransitionEditorModelTest : public AutoDJProcessorTest {
  protected:
    AutoDJTransitionEditorModelTest()
            : model(nullptr, pProcessor.data(), trackCollectionManager()) {
        // The mock only records the state changes, which the model needs.
        ON_CALL(*pProcessor, emitAutoDJStateChanged(_))
                .WillByDefault([this](AutoDJProcessor::AutoDJState state) {
                    emit pProcessor->autoDJStateChanged(state);
                });
        pProcessor->setTransitionMode(AutoDJProcessor::TransitionMode::FixedFullTrack);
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
    TrackPointer pFirstTrack = addTrackToCollectionWithDuration(kTrackLocationTest, 100);
    TrackPointer pSecondTrack = addTrackToCollectionWithDuration(kOtherTrackLocationTest, 100);
    ASSERT_TRUE(pFirstTrack && pSecondTrack);
    EXPECT_EQ(0, model.rowCount());

    PlaylistTableModel* pAutoDJTableModel = pProcessor->getTableModel();
    pAutoDJTableModel->appendTrack(pFirstTrack->getId());
    pAutoDJTableModel->appendTrack(pSecondTrack->getId());
    pAutoDJTableModel->appendTrack(pFirstTrack->getId());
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
    TrackPointer pFirstTrack = addTrackToCollectionWithDuration(kTrackLocationTest, 100);
    TrackPointer pSecondTrack = addTrackToCollectionWithDuration(kOtherTrackLocationTest, 100);
    ASSERT_TRUE(pFirstTrack && pSecondTrack);
    PlaylistTableModel* pAutoDJTableModel = pProcessor->getTableModel();
    pAutoDJTableModel->appendTrack(pFirstTrack->getId());
    pAutoDJTableModel->appendTrack(pSecondTrack->getId());
    ASSERT_EQ(1, model.rowCount());
    const QPersistentModelIndex firstPair(model.index(0));

    QSignalSpy resetSpy(&model, &QAbstractItemModel::modelReset);
    pAutoDJTableModel->appendTrack(pFirstTrack->getId());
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
    pAutoDJTableModel->appendTrack(pSecondTrack->getId());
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
    TrackPointer pFromTrack = addTrackToCollectionWithDuration(kTrackLocationTest, 100);
    TrackPointer pToTrack = addTrackToCollectionWithDuration(kOtherTrackLocationTest, 100);
    ASSERT_TRUE(pFromTrack && pToTrack);
    saveCustomTransition(pFromTrack, pToTrack, 60, 80, 30);

    enableAutoDJAndLoadNextTrack(pFromTrack, pToTrack);
    // The loaded to track still waits at the top of the queue.
    pProcessor->getTableModel()->appendTrack(pFromTrack->getId());
    ASSERT_EQ(2, model.rowCount());
    EXPECT_EQ(pFromTrack,
            dataAt(0, AutoDJTransitionEditorModel::FromTrackRole)
                    .value<TrackPointer>());
    EXPECT_EQ(pToTrack, dataAt(0, AutoDJTransitionEditorModel::ToTrackRole).value<TrackPointer>());
    EXPECT_TRUE(dataAt(0, AutoDJTransitionEditorModel::IsCurrentRole).toBool());
    EXPECT_EQ(pToTrack,
            dataAt(1, AutoDJTransitionEditorModel::FromTrackRole)
                    .value<TrackPointer>());
    EXPECT_EQ(pFromTrack,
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
    deck1.slotLoadTrack(pFromTrack,
#ifdef __STEM__
            mixxx::StemChannelSelection(),
#endif
            false);
    deck1.fakeTrackLoadedEvent(pFromTrack);
    ASSERT_EQ(1, model.rowCount());
    EXPECT_EQ(pToTrack,
            dataAt(0, AutoDJTransitionEditorModel::FromTrackRole)
                    .value<TrackPointer>());
    EXPECT_TRUE(dataAt(0, AutoDJTransitionEditorModel::IsCurrentRole).toBool());
}

TEST_F(AutoDJTransitionEditorModelTest, SetPositions) {
    TrackPointer pFirstTrack = addTrackToCollectionWithDuration(kTrackLocationTest, 100);
    TrackPointer pSecondTrack = addTrackToCollectionWithDuration(kOtherTrackLocationTest, 100);
    ASSERT_TRUE(pFirstTrack && pSecondTrack);
    PlaylistTableModel* pAutoDJTableModel = pProcessor->getTableModel();
    pAutoDJTableModel->appendTrack(pFirstTrack->getId());
    pAutoDJTableModel->appendTrack(pSecondTrack->getId());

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

    const std::optional<AutoDJTransition> transition =
            internalCollection()->getAutoDJTransitionDAO().getTransition(
                    pFirstTrack->getId(), pSecondTrack->getId());
    ASSERT_TRUE(transition);
    EXPECT_DOUBLE_EQ(60 * pFirstTrack->getSampleRate(), transition->fadeBeginPosition.value());
    EXPECT_DOUBLE_EQ(80 * pFirstTrack->getSampleRate(), transition->fadeEndPosition.value());
    EXPECT_DOUBLE_EQ(30 * pSecondTrack->getSampleRate(), transition->startPosition.value());
    EXPECT_DOUBLE_EQ(130.0, pProcessor->getQueueDuration().toDoubleSeconds());

    EXPECT_FALSE(model.setData(model.index(0),
            QStringLiteral("soon"),
            AutoDJTransitionEditorModel::FadeBeginSecondRole));
    EXPECT_FALSE(setDataAt(0, AutoDJTransitionEditorModel::FadeBeginSecondRole, util_double_nan()));
    EXPECT_FALSE(setDataAt(0, AutoDJTransitionEditorModel::IsCustomRole, 1));
    EXPECT_FALSE(setDataAt(1, AutoDJTransitionEditorModel::FadeBeginSecondRole, 60));
    expectTransitionAt(0, 60, 80, 30);
}

TEST_F(AutoDJTransitionEditorModelTest, ClampPositions) {
    TrackPointer pFirstTrack = addTrackToCollectionWithDuration(kTrackLocationTest, 100);
    TrackPointer pSecondTrack = addTrackToCollectionWithDuration(kOtherTrackLocationTest, 100);
    ASSERT_TRUE(pFirstTrack && pSecondTrack);
    saveCustomTransition(pFirstTrack, pSecondTrack, 60, 80, 30);
    PlaylistTableModel* pAutoDJTableModel = pProcessor->getTableModel();
    pAutoDJTableModel->appendTrack(pFirstTrack->getId());
    pAutoDJTableModel->appendTrack(pSecondTrack->getId());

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
    EXPECT_DOUBLE_EQ(160.0, pProcessor->getQueueDuration().toDoubleSeconds());
    ASSERT_TRUE(setDataAt(0, AutoDJTransitionEditorModel::FadeLengthSecondRole, 20));
    ASSERT_TRUE(setDataAt(0, AutoDJTransitionEditorModel::FadeBeginSecondRole, 1000));
    ASSERT_TRUE(setDataAt(0, AutoDJTransitionEditorModel::StartSecondRole, 1000));
    expectTransitionAt(0, 80, 100, 79.8);
    EXPECT_DOUBLE_EQ(100.2, pProcessor->getQueueDuration().toDoubleSeconds());
}

TEST_F(AutoDJTransitionEditorModelTest, ClampAutomaticPause) {
    TrackPointer pFirstTrack = addTrackToCollectionWithDuration(kTrackLocationTest, 100);
    TrackPointer pSecondTrack = addTrackToCollectionWithDuration(kOtherTrackLocationTest, 100);
    ASSERT_TRUE(pFirstTrack && pSecondTrack);
    PlaylistTableModel* pAutoDJTableModel = pProcessor->getTableModel();
    pAutoDJTableModel->appendTrack(pFirstTrack->getId());
    pAutoDJTableModel->appendTrack(pSecondTrack->getId());

    // A negative transition time pauses by starting the second track before
    // its beginning, which a custom transition cannot.
    pProcessor->setTransitionTime(-5);
    expectTransitionAt(0, 100, 100, -5);
    ASSERT_TRUE(setDataAt(0, AutoDJTransitionEditorModel::FadeBeginSecondRole, 90));
    expectTransitionAt(0, 90, 90, 0);
}

TEST_F(AutoDJTransitionEditorModelTest, IgnoreUnfitCustomTransition) {
    TrackPointer pFirstTrack = addTrackToCollectionWithDuration(kTrackLocationTest, 100);
    TrackPointer pSecondTrack = addTrackToCollectionWithDuration(kOtherTrackLocationTest, 100);
    ASSERT_TRUE(pFirstTrack && pSecondTrack);
    // The second track would end during the fade.
    saveCustomTransition(pFirstTrack, pSecondTrack, 60, 80, 90);
    PlaylistTableModel* pAutoDJTableModel = pProcessor->getTableModel();
    pAutoDJTableModel->appendTrack(pFirstTrack->getId());
    pAutoDJTableModel->appendTrack(pSecondTrack->getId());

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
    TrackPointer pFirstTrack = addTrackToCollectionWithDuration(kTrackLocationTest, 100);
    TrackPointer pSecondTrack = addTrackToCollectionWithDuration(kOtherTrackLocationTest, 100);
    ASSERT_TRUE(pFirstTrack && pSecondTrack);
    saveCustomTransition(pFirstTrack, pSecondTrack, 60, 80, 30);
    PlaylistTableModel* pAutoDJTableModel = pProcessor->getTableModel();
    pAutoDJTableModel->appendTrack(pFirstTrack->getId());
    pAutoDJTableModel->appendTrack(pSecondTrack->getId());
    EXPECT_TRUE(dataAt(0, AutoDJTransitionEditorModel::IsCustomRole).toBool());

    EXPECT_FALSE(model.resetToAutomatic(1));
    ASSERT_TRUE(model.resetToAutomatic(0));
    EXPECT_FALSE(dataAt(0, AutoDJTransitionEditorModel::IsCustomRole).toBool());
    expectTransitionAt(0, 90, 100, 0);
    EXPECT_EQ(std::nullopt,
            internalCollection()->getAutoDJTransitionDAO().getTransition(
                    pFirstTrack->getId(), pSecondTrack->getId()));
}

TEST_F(AutoDJTransitionEditorModelTest, SetFadeBeginKeepingEnd) {
    TrackPointer pFirstTrack = addTrackToCollectionWithDuration(kTrackLocationTest, 100);
    TrackPointer pSecondTrack = addTrackToCollectionWithDuration(kOtherTrackLocationTest, 100);
    ASSERT_TRUE(pFirstTrack && pSecondTrack);
    saveCustomTransition(pFirstTrack, pSecondTrack, 60, 80, 30);
    PlaylistTableModel* pAutoDJTableModel = pProcessor->getTableModel();
    pAutoDJTableModel->appendTrack(pFirstTrack->getId());
    pAutoDJTableModel->appendTrack(pSecondTrack->getId());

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
    TrackPointer pFirstTrack = addTrackToCollectionWithDuration(kTrackLocationTest, 100);
    TrackPointer pSecondTrack = addTrackToCollectionWithDuration(kOtherTrackLocationTest, 100);
    ASSERT_TRUE(pFirstTrack && pSecondTrack);
    PlaylistTableModel* pAutoDJTableModel = pProcessor->getTableModel();
    pAutoDJTableModel->appendTrack(pFirstTrack->getId());
    pAutoDJTableModel->appendTrack(pSecondTrack->getId());
    const auto storedTransition = [&]() {
        return internalCollection()->getAutoDJTransitionDAO().getTransition(
                pFirstTrack->getId(), pSecondTrack->getId());
    };

    // The row shows the edits, which are neither stored nor used by Auto DJ.
    const double queueDuration = pProcessor->getQueueDuration().toDoubleSeconds();
    model.deferSaving();
    QSignalSpy dataChangedSpy(&model, &QAbstractItemModel::dataChanged);
    ASSERT_TRUE(setDataAt(0, AutoDJTransitionEditorModel::FadeBeginSecondRole, 50));
    ASSERT_TRUE(setDataAt(0, AutoDJTransitionEditorModel::StartSecondRole, 40));
    EXPECT_EQ(2, dataChangedSpy.count());
    expectTransitionAt(0, 50, 60, 40);
    EXPECT_TRUE(dataAt(0, AutoDJTransitionEditorModel::IsCustomRole).toBool());
    EXPECT_EQ(std::nullopt, storedTransition());
    EXPECT_DOUBLE_EQ(queueDuration, pProcessor->getQueueDuration().toDoubleSeconds());

    EXPECT_TRUE(model.submit());
    ASSERT_TRUE(storedTransition());
    EXPECT_DOUBLE_EQ(50 * pFirstTrack->getSampleRate(),
            storedTransition()->fadeBeginPosition.value());
    EXPECT_DOUBLE_EQ(40 * pSecondTrack->getSampleRate(), storedTransition()->startPosition.value());
    EXPECT_DOUBLE_EQ(110.0, pProcessor->getQueueDuration().toDoubleSeconds());
    // Afterwards, edits are stored at once again.
    ASSERT_TRUE(setDataAt(0, AutoDJTransitionEditorModel::StartSecondRole, 30));
    EXPECT_DOUBLE_EQ(30 * pSecondTrack->getSampleRate(), storedTransition()->startPosition.value());

    model.deferSaving();
    ASSERT_TRUE(setDataAt(0, AutoDJTransitionEditorModel::StartSecondRole, 10));
    expectTransitionAt(0, 50, 60, 10);
    dataChangedSpy.clear();
    model.revert();
    EXPECT_FALSE(dataChangedSpy.isEmpty());
    expectTransitionAt(0, 50, 60, 30);
    EXPECT_DOUBLE_EQ(30 * pSecondTrack->getSampleRate(), storedTransition()->startPosition.value());
    EXPECT_TRUE(model.submit());
    EXPECT_DOUBLE_EQ(30 * pSecondTrack->getSampleRate(), storedTransition()->startPosition.value());
}

TEST_F(AutoDJTransitionEditorModelTest, UndoRedo) {
    TrackPointer pFirstTrack = addTrackToCollectionWithDuration(kTrackLocationTest, 100);
    TrackPointer pSecondTrack = addTrackToCollectionWithDuration(kOtherTrackLocationTest, 100);
    ASSERT_TRUE(pFirstTrack && pSecondTrack);
    PlaylistTableModel* pAutoDJTableModel = pProcessor->getTableModel();
    pAutoDJTableModel->appendTrack(pFirstTrack->getId());
    pAutoDJTableModel->appendTrack(pSecondTrack->getId());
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
    TrackPointer pFirstTrack = addTrackToCollectionWithDuration(kTrackLocationTest, 100);
    TrackPointer pSecondTrack = addTrackToCollectionWithDuration(kOtherTrackLocationTest, 100);
    ASSERT_TRUE(pFirstTrack && pSecondTrack);
    saveCustomTransition(pFirstTrack, pSecondTrack, 60, 80, 30);
    saveCustomTransition(pSecondTrack, pFirstTrack, 60, 80, 30);
    PlaylistTableModel* pAutoDJTableModel = pProcessor->getTableModel();
    pAutoDJTableModel->appendTrack(pFirstTrack->getId());
    pAutoDJTableModel->appendTrack(pSecondTrack->getId());
    pAutoDJTableModel->appendTrack(pFirstTrack->getId());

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
    TrackPointer pFirstTrack = addTrackToCollectionWithDuration(kTrackLocationTest, 100);
    TrackPointer pSecondTrack = addTrackToCollectionWithDuration(kOtherTrackLocationTest, 100);
    ASSERT_TRUE(pFirstTrack && pSecondTrack);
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
    TrackPointer pFirstTrack = addTrackToCollectionWithDuration(kTrackLocationTest, 100);
    TrackPointer pSecondTrack = addTrackToCollectionWithDuration(kOtherTrackLocationTest, 100);
    ASSERT_TRUE(pFirstTrack && pSecondTrack);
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
    TrackPointer pFirstTrack = addTrackToCollectionWithDuration(kTrackLocationTest, 100);
    TrackPointer pSecondTrack = addTrackToCollectionWithDuration(kOtherTrackLocationTest, 100);
    ASSERT_TRUE(pFirstTrack && pSecondTrack);
    saveCustomTransition(pFirstTrack, pSecondTrack, 60, 80, 30);
    enableAutoDJAndLoadNextTrack(pFirstTrack, pSecondTrack);
    pProcessor->getTableModel()->appendTrack(pFirstTrack->getId());
    ASSERT_EQ(2, model.rowCount());
    const auto newTransition = [](const TrackPointer& pFromTrack, const TrackPointer& pToTrack) {
        return AutoDJTransition{pFromTrack->getId(),
                pToTrack->getId(),
                mixxx::audio::FramePos(50 * pFromTrack->getSampleRate()),
                mixxx::audio::FramePos(70 * pFromTrack->getSampleRate()),
                mixxx::audio::FramePos(20 * pToTrack->getSampleRate())};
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
    TrackPointer pFirstTrack = addTrackToCollectionWithDuration(kTrackLocationTest, 100);
    TrackPointer pSecondTrack = addTrackToCollectionWithDuration(kOtherTrackLocationTest, 100);
    ASSERT_TRUE(pFirstTrack && pSecondTrack);
    PlaylistTableModel* pAutoDJTableModel = pProcessor->getTableModel();
    pAutoDJTableModel->appendTrack(pFirstTrack->getId());
    pAutoDJTableModel->appendTrack(pSecondTrack->getId());

    QSignalSpy dataChangedSpy(&model, &QAbstractItemModel::dataChanged);
    pProcessor->setTransitionTime(20);
    EXPECT_FALSE(dataChangedSpy.isEmpty());
    expectTransitionAt(0, 80, 100, 0);
}

TEST_F(AutoDJTransitionEditorModelTest, SavedTransitions) {
    TrackPointer pFirstTrack = addTrackToCollectionWithDuration(kTrackLocationTest, 100);
    TrackPointer pSecondTrack = addTrackToCollectionWithDuration(kOtherTrackLocationTest, 100);
    ASSERT_TRUE(pFirstTrack && pSecondTrack);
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
    TrackPointer pFromTrack = addTrackToCollectionWithDuration(kTrackLocationTest, 100);
    TrackPointer pToTrack = addTrackToCollectionWithDuration(kOtherTrackLocationTest, 100);
    ASSERT_TRUE(pFromTrack && pToTrack);
    saveCustomTransition(pFromTrack, pToTrack, 60, 80, 30);
    enableAutoDJAndLoadNextTrack(pFromTrack, pToTrack);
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
    TrackPointer pFirstTrack = addTrackToCollectionWithDuration(kTrackLocationTest, 100);
    TrackPointer pSecondTrack = addTrackToCollectionWithDuration(kOtherTrackLocationTest, 100);
    ASSERT_TRUE(pFirstTrack && pSecondTrack);
    saveCustomTransition(pFirstTrack, pSecondTrack, 60, 80, 30);
    PlaylistTableModel* pAutoDJTableModel = pProcessor->getTableModel();
    pAutoDJTableModel->appendTrack(pFirstTrack->getId());
    pAutoDJTableModel->appendTrack(pSecondTrack->getId());
    pProcessor->setCustomTransitionsEnabled(false);

    // Auto DJ ignores the change, but views must update.
    QSignalSpy dataChangedSpy(&model, &QAbstractItemModel::dataChanged);
    ASSERT_TRUE(model.resetToAutomatic(0));
    EXPECT_FALSE(dataChangedSpy.isEmpty());
}

// The dialog binds to the editor model, so its tests share that fixture.
class DlgAutoDJTransitionsTest : public AutoDJTransitionEditorModelTest {
  protected:
    // The timeline needs what Mixxx creates at startup.
    DlgAutoDJTransitionsTest()
            : overviewType(ConfigKey(QStringLiteral("[Waveform]"),
                      QStringLiteral("WaveformOverviewType"))) {
        OverviewCache::createInstance(config(), dbConnectionPooler());
    }

    ~DlgAutoDJTransitionsTest() override {
        OverviewCache::destroy();
    }

    ControlPushButton overviewType;
};

TEST_F(DlgAutoDJTransitionsTest, KeepSelectedPairDuringFade) {
    TrackPointer pFirstTrack = addTrackToCollectionWithDuration(kTrackLocationTest, 100);
    TrackPointer pSecondTrack = addTrackToCollectionWithDuration(kOtherTrackLocationTest, 100);
    ASSERT_TRUE(pFirstTrack && pSecondTrack);
    saveCustomTransition(pFirstTrack, pSecondTrack, 60, 80, 30);
    saveCustomTransition(pSecondTrack, pFirstTrack, 70, 90, 20);
    enableAutoDJAndLoadNextTrack(pFirstTrack, pSecondTrack);
    pProcessor->getTableModel()->appendTrack(pFirstTrack->getId());
    pProcessor->getTableModel()->appendTrack(pSecondTrack->getId());

    DlgAutoDJTransitions dialog(nullptr,
            config(),
            pProcessor.data(),
            trackCollectionManager(),
            pPlayerManager.data(),
            WaveformSignalColors());
    QAbstractItemModel* pModel = dialog.listViewTransitions->model();
    ASSERT_EQ(3, pModel->rowCount());
    dialog.listViewTransitions->setCurrentIndex(pModel->index(1, 0));
    EXPECT_DOUBLE_EQ(20, dialog.spinBoxStart->value());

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
    EXPECT_FALSE(dialog.spinBoxStart->isEnabled());

    deck1.slotLoadTrack(pFirstTrack,
#ifdef __STEM__
            mixxx::StemChannelSelection(),
#endif
            false);
    deck1.fakeTrackLoadedEvent(pFirstTrack);
    ASSERT_EQ(2, pModel->rowCount());
    EXPECT_EQ(0, dialog.listViewTransitions->currentIndex().row());
    EXPECT_TRUE(dialog.spinBoxStart->isEnabled());
    EXPECT_DOUBLE_EQ(20, dialog.spinBoxStart->value());

    dialog.spinBoxStart->setValue(25);
    expectTransitionAt(0, 70, 90, 25);
}

TEST_F(DlgAutoDJTransitionsTest, EnterStoresTypedTime) {
    TrackPointer pFirstTrack = addTrackToCollectionWithDuration(kTrackLocationTest, 100);
    TrackPointer pSecondTrack = addTrackToCollectionWithDuration(kOtherTrackLocationTest, 100);
    ASSERT_TRUE(pFirstTrack && pSecondTrack);
    saveCustomTransition(pFirstTrack, pSecondTrack, 60, 80, 30);
    PlaylistTableModel* pAutoDJTableModel = pProcessor->getTableModel();
    pAutoDJTableModel->appendTrack(pFirstTrack->getId());
    pAutoDJTableModel->appendTrack(pSecondTrack->getId());

    DlgAutoDJTransitions dialog(nullptr,
            config(),
            pProcessor.data(),
            trackCollectionManager(),
            pPlayerManager.data(),
            WaveformSignalColors());
    dialog.show();
    QLineEdit* pLineEdit = dialog.spinBoxStart->findChild<QLineEdit*>();
    ASSERT_TRUE(pLineEdit);

    // Enter must not press a button of the dialog, e.g. Reset to Automatic.
    pLineEdit->selectAll();
    QTest::keyClicks(pLineEdit, QStringLiteral("0:45"));
    QTest::keyClick(pLineEdit, Qt::Key_Return);
    expectTransitionAt(0, 60, 80, 45);
    EXPECT_TRUE(dataAt(0, AutoDJTransitionEditorModel::IsCustomRole).toBool());

    pLineEdit->selectAll();
    QTest::keyClicks(pLineEdit, QStringLiteral("50"));
    QTest::keyClick(pLineEdit, Qt::Key_Enter);
    expectTransitionAt(0, 60, 80, 50);
    EXPECT_TRUE(dialog.isVisible());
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

} // namespace

// The timeline is 1301 pixels wide, so that the axis of the tracks below
// spans 1300 pixels. The from track fills the upper half, the to track the
// lower one. During a drag, the dialog shows the unsaved transition.
TEST_F(DlgAutoDJTransitionsTest, DragTimeline) {
    TrackPointer pFirstTrack = addTrackToCollectionWithDuration(kTrackLocationTest, 100);
    TrackPointer pSecondTrack = addTrackToCollectionWithDuration(kOtherTrackLocationTest, 100);
    ASSERT_TRUE(pFirstTrack && pSecondTrack);
    saveCustomTransition(pFirstTrack, pSecondTrack, 60, 80, 30);
    PlaylistTableModel* pAutoDJTableModel = pProcessor->getTableModel();
    pAutoDJTableModel->appendTrack(pFirstTrack->getId());
    pAutoDJTableModel->appendTrack(pSecondTrack->getId());
    const auto storedStart = [&]() {
        return internalCollection()
                       ->getAutoDJTransitionDAO()
                       .getTransition(pFirstTrack->getId(), pSecondTrack->getId())
                       ->startPosition.value() /
                pSecondTrack->getSampleRate();
    };

    DlgAutoDJTransitions dialog(nullptr,
            config(),
            pProcessor.data(),
            trackCollectionManager(),
            pPlayerManager.data(),
            WaveformSignalColors());
    WAutoDJTransitionTimeline* pTimeline = dialog.transitionTimeline;
    pTimeline->resize(1301, 120);

    // The axis spans 0..130 s, 10 pixels per second. Dragging the to track
    // 10 s to the left starts it 10 s later. It is stored on release.
    dragTimeline(pTimeline, QPointF(900, 80), QPointF(800, 80));
    EXPECT_DOUBLE_EQ(40, dialog.spinBoxStart->value());
    EXPECT_DOUBLE_EQ(30, storedStart());
    releaseTimeline(pTimeline, QPointF(800, 80));
    expectTransitionAt(0, 60, 80, 40);

    // Now the axis spans 0..120 s, 1300 / 120 pixels per second.
    const double pixelsPerSecond = 1300.0 / 120;
    dragTimeline(pTimeline, QPointF(80 * pixelsPerSecond, 20), QPointF(85 * pixelsPerSecond, 20));
    releaseTimeline(pTimeline, QPointF(85 * pixelsPerSecond, 20));
    expectTransitionAt(0, 60, 85, 40);
    // The begin edge keeps the to track in place.
    dragTimeline(pTimeline, QPointF(60 * pixelsPerSecond, 20), QPointF(55 * pixelsPerSecond, 20));
    releaseTimeline(pTimeline, QPointF(55 * pixelsPerSecond, 20));
    expectTransitionAt(0, 55, 85, 35);
    dragTimeline(pTimeline, QPointF(70 * pixelsPerSecond, 20), QPointF(75 * pixelsPerSecond, 20));
    releaseTimeline(pTimeline, QPointF(75 * pixelsPerSecond, 20));
    expectTransitionAt(0, 60, 90, 35);
    EXPECT_DOUBLE_EQ(35, storedStart());
}

TEST_F(DlgAutoDJTransitionsTest, CancelTimelineDrag) {
    TrackPointer pFirstTrack = addTrackToCollectionWithDuration(kTrackLocationTest, 100);
    TrackPointer pSecondTrack = addTrackToCollectionWithDuration(kOtherTrackLocationTest, 100);
    ASSERT_TRUE(pFirstTrack && pSecondTrack);
    saveCustomTransition(pFirstTrack, pSecondTrack, 60, 80, 30);
    PlaylistTableModel* pAutoDJTableModel = pProcessor->getTableModel();
    pAutoDJTableModel->appendTrack(pFirstTrack->getId());
    pAutoDJTableModel->appendTrack(pSecondTrack->getId());

    DlgAutoDJTransitions dialog(nullptr,
            config(),
            pProcessor.data(),
            trackCollectionManager(),
            pPlayerManager.data(),
            WaveformSignalColors());
    WAutoDJTransitionTimeline* pTimeline = dialog.transitionTimeline;
    pTimeline->resize(1301, 120);

    dragTimeline(pTimeline, QPointF(900, 80), QPointF(800, 80));
    EXPECT_DOUBLE_EQ(40, dialog.spinBoxStart->value());
    QTest::keyClick(pTimeline, Qt::Key_Escape);
    EXPECT_DOUBLE_EQ(30, dialog.spinBoxStart->value());
    releaseTimeline(pTimeline, QPointF(800, 80));
    EXPECT_DOUBLE_EQ(30, dialog.spinBoxStart->value());
    expectTransitionAt(0, 60, 80, 30);
}

TEST_F(DlgAutoDJTransitionsTest, SnapTimelineDragToBeats) {
    TrackPointer pFirstTrack = addTrackToCollectionWithDuration(kTrackLocationTest, 100);
    TrackPointer pSecondTrack = addTrackToCollectionWithDuration(kOtherTrackLocationTest, 100);
    ASSERT_TRUE(pFirstTrack && pSecondTrack);
    // A beat every half second.
    ASSERT_TRUE(pFirstTrack->trySetBeats(mixxx::Beats::fromConstTempo(
            pFirstTrack->getSampleRate(), mixxx::audio::kStartFramePos, mixxx::Bpm(120))));
    saveCustomTransition(pFirstTrack, pSecondTrack, 60, 80, 30);
    PlaylistTableModel* pAutoDJTableModel = pProcessor->getTableModel();
    pAutoDJTableModel->appendTrack(pFirstTrack->getId());
    pAutoDJTableModel->appendTrack(pSecondTrack->getId());

    DlgAutoDJTransitions dialog(nullptr,
            config(),
            pProcessor.data(),
            trackCollectionManager(),
            pPlayerManager.data(),
            WaveformSignalColors());
    WAutoDJTransitionTimeline* pTimeline = dialog.transitionTimeline;
    pTimeline->resize(1301, 120);

    // The axis spans 0..130 s, 10 pixels per second.
    dragTimeline(pTimeline, QPointF(800, 20), QPointF(873, 20));
    releaseTimeline(pTimeline, QPointF(873, 20));
    expectTransitionAt(0, 60, 87.5, 30);
    dragTimeline(pTimeline, QPointF(875, 20), QPointF(883, 20), Qt::ShiftModifier);
    releaseTimeline(pTimeline, QPointF(883, 20));
    EXPECT_NEAR(88.3,
            dataAt(0, AutoDJTransitionEditorModel::FadeEndSecondRole).toDouble(),
            1e-9);
    // The second track has no beats to align.
    dragTimeline(pTimeline, QPointF(800, 80), QPointF(797, 80));
    releaseTimeline(pTimeline, QPointF(797, 80));
    EXPECT_NEAR(30.3, dataAt(0, AutoDJTransitionEditorModel::StartSecondRole).toDouble(), 1e-9);
}

TEST_F(DlgAutoDJTransitionsTest, SavedTransitions) {
    TrackPointer pFirstTrack = addTrackToCollectionWithDuration(kTrackLocationTest, 100);
    TrackPointer pSecondTrack = addTrackToCollectionWithDuration(kOtherTrackLocationTest, 100);
    ASSERT_TRUE(pFirstTrack && pSecondTrack);
    pFirstTrack->setArtist(QStringLiteral("A"));
    pSecondTrack->setArtist(QStringLiteral("B"));
    saveCustomTransition(pFirstTrack, pFirstTrack, 50, 70, 10);
    saveCustomTransition(pFirstTrack, pSecondTrack, 60, 80, 20);
    // The second track would end during the fade.
    saveCustomTransition(pSecondTrack, pFirstTrack, 60, 80, 90);
    PlaylistTableModel* pAutoDJTableModel = pProcessor->getTableModel();
    pAutoDJTableModel->appendTrack(pFirstTrack->getId());
    pAutoDJTableModel->appendTrack(pSecondTrack->getId());

    DlgAutoDJTransitions dialog(nullptr,
            config(),
            pProcessor.data(),
            trackCollectionManager(),
            pPlayerManager.data(),
            WaveformSignalColors());
    QListView* pListView = dialog.listViewTransitions;
    ASSERT_EQ(1, pListView->model()->rowCount());

    // The selected pair stays selected.
    dialog.comboBoxSource->setCurrentIndex(1);
    ASSERT_EQ(3, pListView->model()->rowCount());
    EXPECT_EQ(1, pListView->currentIndex().row());
    EXPECT_DOUBLE_EQ(20, dialog.spinBoxStart->value());

    // Deleting a transition selects the next one, which can be deleted
    // although Auto DJ ignores it.
    dialog.pushButtonReset->click();
    ASSERT_EQ(2, pListView->model()->rowCount());
    EXPECT_EQ(1, pListView->currentIndex().row());
    EXPECT_DOUBLE_EQ(0, dialog.spinBoxStart->value());
    dialog.pushButtonReset->click();
    ASSERT_EQ(1, pListView->model()->rowCount());
    EXPECT_EQ(0, pListView->currentIndex().row());
    EXPECT_DOUBLE_EQ(10, dialog.spinBoxStart->value());

    // The selected pair is not in the queue.
    dialog.comboBoxSource->setCurrentIndex(0);
    ASSERT_EQ(1, pListView->model()->rowCount());
    EXPECT_EQ(0, pListView->currentIndex().row());
    EXPECT_DOUBLE_EQ(90, dialog.spinBoxFadeBegin->value());

    dialog.comboBoxSource->setCurrentIndex(1);
    dialog.pushButtonReset->click();
    EXPECT_EQ(0, pListView->model()->rowCount());
    EXPECT_FALSE(dialog.pushButtonReset->isEnabled());
}

TEST_F(DlgAutoDJTransitionsTest, UndoSelectsChangedPair) {
    TrackPointer pFirstTrack = addTrackToCollectionWithDuration(kTrackLocationTest, 100);
    TrackPointer pSecondTrack = addTrackToCollectionWithDuration(kOtherTrackLocationTest, 100);
    ASSERT_TRUE(pFirstTrack && pSecondTrack);
    pFirstTrack->setArtist(QStringLiteral("A"));
    pSecondTrack->setArtist(QStringLiteral("B"));
    saveCustomTransition(pFirstTrack, pFirstTrack, 50, 70, 10);
    saveCustomTransition(pFirstTrack, pSecondTrack, 60, 80, 20);
    saveCustomTransition(pSecondTrack, pFirstTrack, 60, 80, 30);

    DlgAutoDJTransitions dialog(nullptr,
            config(),
            pProcessor.data(),
            trackCollectionManager(),
            pPlayerManager.data(),
            WaveformSignalColors());
    dialog.comboBoxSource->setCurrentIndex(1);
    QListView* pListView = dialog.listViewTransitions;
    ASSERT_EQ(3, pListView->model()->rowCount());
    EXPECT_FALSE(dialog.pushButtonUndo->isEnabled());
    EXPECT_FALSE(dialog.pushButtonRedo->isEnabled());

    dialog.pushButtonReset->click();
    pListView->setCurrentIndex(pListView->model()->index(1, 0));
    EXPECT_DOUBLE_EQ(30, dialog.spinBoxStart->value());
    EXPECT_TRUE(dialog.pushButtonUndo->isEnabled());
    dialog.pushButtonUndo->click();
    ASSERT_EQ(3, pListView->model()->rowCount());
    EXPECT_EQ(0, pListView->currentIndex().row());
    EXPECT_DOUBLE_EQ(10, dialog.spinBoxStart->value());
    EXPECT_FALSE(dialog.pushButtonUndo->isEnabled());

    // Deleting it again continues with the next one, like the first time.
    dialog.pushButtonRedo->click();
    ASSERT_EQ(2, pListView->model()->rowCount());
    EXPECT_EQ(0, pListView->currentIndex().row());
    EXPECT_DOUBLE_EQ(20, dialog.spinBoxStart->value());
    EXPECT_FALSE(dialog.pushButtonRedo->isEnabled());

    // The pair is not in the queue.
    dialog.comboBoxSource->setCurrentIndex(0);
    dialog.pushButtonUndo->click();
    EXPECT_EQ(3, internalCollection()->getAutoDJTransitionDAO().getTransitions().size());
}

TEST_F(DlgAutoDJTransitionsTest, UndoShortcutInTimeField) {
    TrackPointer pFirstTrack = addTrackToCollectionWithDuration(kTrackLocationTest, 100);
    TrackPointer pSecondTrack = addTrackToCollectionWithDuration(kOtherTrackLocationTest, 100);
    ASSERT_TRUE(pFirstTrack && pSecondTrack);
    saveCustomTransition(pFirstTrack, pSecondTrack, 60, 80, 30);
    PlaylistTableModel* pAutoDJTableModel = pProcessor->getTableModel();
    pAutoDJTableModel->appendTrack(pFirstTrack->getId());
    pAutoDJTableModel->appendTrack(pSecondTrack->getId());

    DlgAutoDJTransitions dialog(nullptr,
            config(),
            pProcessor.data(),
            trackCollectionManager(),
            pPlayerManager.data(),
            WaveformSignalColors());
    dialog.show();
    dialog.activateWindow();
    ASSERT_TRUE(QTest::qWaitForWindowActive(&dialog));
    TimeSpinBox* pSpinBox = dialog.spinBoxStart;
    pSpinBox->setFocus();

    pSpinBox->selectAll();
    QTest::keyClicks(pSpinBox, QStringLiteral("0:45.00"));
    QTest::keyClick(pSpinBox, Qt::Key_Return);
    expectTransitionAt(0, 60, 80, 45);

    // Typed text is undone first, it is not stored yet.
    QTest::keyClicks(pSpinBox, QStringLiteral("1"));
    ASSERT_NE(QStringLiteral("0:45.00"), pSpinBox->text());
    QTest::keySequence(pSpinBox, QKeySequence::Undo);
    EXPECT_EQ(QStringLiteral("0:45.00"), pSpinBox->text());
    expectTransitionAt(0, 60, 80, 45);

    QTest::keySequence(pSpinBox, QKeySequence::Undo);
    expectTransitionAt(0, 60, 80, 30);
    EXPECT_EQ(QStringLiteral("0:30.00"), pSpinBox->text());
    QTest::keySequence(pSpinBox, QKeySequence::Redo);
    expectTransitionAt(0, 60, 80, 45);
    EXPECT_EQ(QStringLiteral("0:45.00"), pSpinBox->text());
}

TEST_F(DlgAutoDJTransitionsTest, Preview) {
    TrackPointer pFirstTrack = addTrackToCollectionWithDuration(kTrackLocationTest, 100);
    TrackPointer pSecondTrack = addTrackToCollectionWithDuration(kOtherTrackLocationTest, 100);
    ASSERT_TRUE(pFirstTrack && pSecondTrack);
    saveCustomTransition(pFirstTrack, pSecondTrack, 60, 80, 30);
    PlaylistTableModel* pAutoDJTableModel = pProcessor->getTableModel();
    pAutoDJTableModel->appendTrack(pFirstTrack->getId());
    pAutoDJTableModel->appendTrack(pSecondTrack->getId());
    pAutoDJTableModel->appendTrack(pFirstTrack->getId());

    DlgAutoDJTransitions dialog(nullptr,
            config(),
            pProcessor.data(),
            trackCollectionManager(),
            pPlayerManager.data(),
            WaveformSignalColors());
    ASSERT_EQ(2, dialog.listViewTransitions->model()->rowCount());

    // Without a headphone output there is nothing to hear.
    mixer.headphonesEnabled.set(0.0);
    EXPECT_FALSE(dialog.pushButtonPreview->isEnabled());
    mixer.headphonesEnabled.set(1.0);
    EXPECT_TRUE(dialog.pushButtonPreview->isEnabled());

    const auto startPreview = [&] {
        dialog.pushButtonPreview->click();
        previewDeck2.fakeTrackLoadedEvent(previewDeck2.loadedTrack);
        previewDeck3.fakeTrackLoadedEvent(previewDeck3.loadedTrack);
        return previewDeck2.play.toBool();
    };
    ASSERT_TRUE(startPreview());
    EXPECT_EQ(pFirstTrack, previewDeck2.loadedTrack);
    EXPECT_EQ(pSecondTrack, previewDeck3.loadedTrack);
    dialog.pushButtonPreview->click();
    EXPECT_FALSE(previewDeck2.play.toBool());

    // Editing the transition starts it again.
    ASSERT_TRUE(startPreview());
    dialog.spinBoxStart->setValue(25);
    EXPECT_FALSE(previewDeck2.play.toBool());
    ASSERT_TRUE(QTest::qWaitFor([&] { return previewDeck2.play.toBool(); }));
    EXPECT_DOUBLE_EQ(0.2, previewDeck3.playposition.get());

    // Selecting another pair stops it.
    dialog.listViewTransitions->setCurrentIndex(
            dialog.listViewTransitions->model()->index(1, 0));
    EXPECT_FALSE(previewDeck2.play.toBool());

    // A pair that is no longer listed keeps playing until it is stopped.
    ASSERT_TRUE(startPreview());
    pAutoDJTableModel->removeTrack(pAutoDJTableModel->index(2, 0));
    ASSERT_EQ(1, dialog.listViewTransitions->model()->rowCount());
    EXPECT_TRUE(previewDeck2.play.toBool());
    EXPECT_TRUE(dialog.pushButtonPreview->isEnabled());
    dialog.reject();
    EXPECT_FALSE(previewDeck2.play.toBool());

    dialog.listViewTransitions->setCurrentIndex(
            dialog.listViewTransitions->model()->index(0, 0));
    ASSERT_TRUE(startPreview());
    trackCollectionManager()->purgeTracks({TrackRef::fromFilePath(
            pSecondTrack->getLocation(), pSecondTrack->getId())});
    EXPECT_FALSE(previewDeck2.play.toBool());
}

TEST_F(DlgAutoDJTransitionsTest, PreviewShortcut) {
    TrackPointer pFirstTrack = addTrackToCollectionWithDuration(kTrackLocationTest, 100);
    TrackPointer pSecondTrack = addTrackToCollectionWithDuration(kOtherTrackLocationTest, 100);
    ASSERT_TRUE(pFirstTrack && pSecondTrack);
    saveCustomTransition(pFirstTrack, pSecondTrack, 60, 80, 30);
    PlaylistTableModel* pAutoDJTableModel = pProcessor->getTableModel();
    pAutoDJTableModel->appendTrack(pFirstTrack->getId());
    pAutoDJTableModel->appendTrack(pSecondTrack->getId());

    DlgAutoDJTransitions dialog(nullptr,
            config(),
            pProcessor.data(),
            trackCollectionManager(),
            pPlayerManager.data(),
            WaveformSignalColors());
    dialog.show();
    dialog.activateWindow();
    ASSERT_TRUE(QTest::qWaitForWindowActive(&dialog));
    dialog.spinBoxPreviewBefore->setValue(9);
    dialog.spinBoxPreviewBefore->stepUp();

    // In a time field the shortcut also applies the typed time.
    dialog.spinBoxStart->setFocus();
    dialog.spinBoxStart->selectAll();
    QTest::keyClicks(dialog.spinBoxStart, QStringLiteral("0:25"));
    QTest::keyClick(dialog.spinBoxStart, Qt::Key_P);
    previewDeck2.fakeTrackLoadedEvent(pFirstTrack);
    previewDeck3.fakeTrackLoadedEvent(pSecondTrack);
    EXPECT_TRUE(previewDeck2.play.toBool());
    EXPECT_DOUBLE_EQ(0.5, previewDeck2.playposition.get());
    EXPECT_DOUBLE_EQ(0.15, previewDeck3.playposition.get());

    dialog.listViewTransitions->setFocus();
    QTest::keyClick(dialog.listViewTransitions, Qt::Key_P);
    EXPECT_FALSE(previewDeck2.play.toBool());

    // The next dialog uses the same times.
    DlgAutoDJTransitions nextDialog(nullptr,
            config(),
            pProcessor.data(),
            trackCollectionManager(),
            pPlayerManager.data(),
            WaveformSignalColors());
    EXPECT_DOUBLE_EQ(10, nextDialog.spinBoxPreviewBefore->value());
    EXPECT_DOUBLE_EQ(5, nextDialog.spinBoxPreviewAfter->value());
}

class AutoDJTransitionPreviewTest : public AutoDJProcessorTest {
  protected:
    AutoDJTransitionPreviewTest()
            : pFromTrack(addTrackToCollectionWithDuration(kTrackLocationTest, 100)),
              pToTrack(addTrackToCollectionWithDuration(kOtherTrackLocationTest, 200)),
              preview(nullptr, pPlayerManager.data()) {
        preview.setSecondsBeforeFade(5);
        preview.setSecondsAfterFade(5);
    }

    void startAndLoad(double fadeBegin, double fadeEnd, double start, bool startCenter = false) {
        preview.setTransition({pFromTrack, pToTrack, fadeBegin, fadeEnd, start, startCenter});
        preview.start();
        EXPECT_FALSE(previewDeck2.play.toBool());
        previewDeck2.fakeTrackLoadedEvent(pFromTrack);
        EXPECT_FALSE(previewDeck2.play.toBool());
        previewDeck3.fakeTrackLoadedEvent(pToTrack);
        EXPECT_TRUE(previewDeck2.play.toBool());
        EXPECT_TRUE(previewDeck3.play.toBool());
        expectGains(1.0, 0.0);
    }

    void expectGains(double fromGain, double toGain) {
        EXPECT_NEAR(fromGain, previewDeck2.pregain.get(), 1e-6);
        EXPECT_NEAR(toGain, previewDeck3.pregain.get(), 1e-6);
    }

    TrackPointer pFromTrack;
    TrackPointer pToTrack;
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
    preview.setTransition({pFromTrack, pToTrack, 61, 81, 30, false});
    EXPECT_FALSE(previewDeck2.play.toBool());
    QTest::qWait(200);
    preview.setTransition({pFromTrack, pToTrack, 62, 82, 30, false});
    QTest::qWait(250);
    EXPECT_FALSE(previewDeck2.play.toBool());
    EXPECT_TRUE(preview.isActive());
    ASSERT_TRUE(QTest::qWaitFor([&] { return previewDeck2.play.toBool(); }));
    EXPECT_DOUBLE_EQ(0.57, previewDeck2.playposition.get());

    // Stopping it in the meantime keeps it stopped.
    preview.setTransition({pFromTrack, pToTrack, 63, 83, 30, false});
    preview.stop();
    QTest::qWait(500);
    EXPECT_FALSE(previewDeck2.play.toBool());

    preview.setTransition({pFromTrack, pToTrack, 64, 84, 30, false});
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
    preview.setTransition({pFromTrack, pToTrack, 60, 80, 30, false});
    preview.start();
    previewDeck2.fakeTrackLoadedEvent(pFromTrack);
    preview.stop();
    previewDeck3.fakeTrackLoadedEvent(pToTrack);
    EXPECT_FALSE(previewDeck2.play.toBool());

    // Both tracks are loaded already.
    preview.start();
    EXPECT_TRUE(previewDeck2.play.toBool());
}

TEST_F(AutoDJTransitionPreviewTest, StopsIfTrackFailsToLoad) {
    preview.setTransition({pFromTrack, pToTrack, 60, 80, 30, false});
    preview.start();
    previewDeck2.fakeTrackLoadedEvent(pFromTrack);
    EXPECT_TRUE(preview.isActive());
    previewDeck3.fakeTrackLoadFailedEvent(pToTrack);
    EXPECT_FALSE(preview.isActive());
    EXPECT_FALSE(previewDeck2.play.toBool());
}
