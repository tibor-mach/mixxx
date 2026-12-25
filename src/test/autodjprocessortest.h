#pragma once

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <QScopedPointer>
#include <QString>
#include <initializer_list>
#include <optional>

#include "control/controllinpotmeter.h"
#include "control/controlpotmeter.h"
#include "control/controlpushbutton.h"
#include "engine/engine.h"
#include "library/autodj/autodjprocessor.h"
#include "library/dao/trackschema.h"
#include "library/playlisttablemodel.h"
#include "mixer/basetrackplayer.h"
#include "mixer/playerinfo.h"
#include "mixer/playermanager.h"
#include "sources/soundsourceproxy.h"
#include "test/librarytest.h"
#include "track/track.h"

using ::testing::_;
using ::testing::AnyNumber;
using ::testing::Matcher;
using ::testing::Return;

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

    void setupEqControls() override {};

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
            : numDecks(ConfigKey(QStringLiteral("[App]"), QStringLiteral("num_decks")), true),
              numSamplers(ConfigKey(QStringLiteral("[App]"), QStringLiteral("num_samplers")), true),
              numPreviewDecks(ConfigKey(QStringLiteral("[App]"),
                                      QStringLiteral("num_preview_decks")),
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
            : AutoDJProcessor(pParent,
                      pConfig,
                      pPlayerManager,
                      pTrackCollectionManager,
                      iAutoDJPlaylistId) {
    }

    virtual ~MockAutoDJProcessor() {
    }

    MOCK_METHOD3(emitLoadTrackToPlayer, void(TrackPointer, const QString&, bool));
    MOCK_METHOD1(emitAutoDJStateChanged, void(AutoDJProcessor::AutoDJState));
};

class AutoDJProcessorTest : public LibraryTest {
  protected:
    static inline const QString kTrackLocationTest =
            QStringLiteral("id3-test-data/cover-test-øé~ł€˚-png.mp3");
    static inline const QString kOtherTrackLocationTest =
            QStringLiteral("id3-test-data/cover-test-øé~ł€˚-jpg.mp3");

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

/// Two tracks of 100 seconds in the library, for the transitions between them.
/// Without a stored one, Auto DJ fades during the last 10 seconds.
class AutoDJTrackPairTest : public AutoDJProcessorTest {
  protected:
    void SetUp() override {
        // The mock only records the state changes.
        ON_CALL(*pProcessor, emitAutoDJStateChanged(_))
                .WillByDefault([this](AutoDJProcessor::AutoDJState state) {
                    emit pProcessor->autoDJStateChanged(state);
                });
        pProcessor->setTransitionMode(AutoDJProcessor::TransitionMode::FixedFullTrack);
        pFirstTrack = addTrackToCollectionWithDuration(kTrackLocationTest, 100);
        pSecondTrack = addTrackToCollectionWithDuration(kOtherTrackLocationTest, 100);
        ASSERT_TRUE(pFirstTrack && pSecondTrack);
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

    std::optional<AutoDJTransition> storedTransition(
            const TrackPointer& pFromTrack, const TrackPointer& pToTrack) const {
        return internalCollection()->getAutoDJTransitionDAO().getTransition(
                pFromTrack->getId(), pToTrack->getId());
    }

    void expectStoredTransition(const TrackPointer& pFromTrack,
            const TrackPointer& pToTrack,
            double fadeBeginSecond,
            double fadeEndSecond,
            double startSecond) const {
        const std::optional<AutoDJTransition> transition = storedTransition(pFromTrack, pToTrack);
        ASSERT_TRUE(transition);
        const double fromSampleRate = pFromTrack->getSampleRate();
        const double toSampleRate = pToTrack->getSampleRate();
        EXPECT_DOUBLE_EQ(fadeBeginSecond, transition->fadeBeginPosition.value() / fromSampleRate);
        EXPECT_DOUBLE_EQ(fadeEndSecond, transition->fadeEndPosition.value() / fromSampleRate);
        EXPECT_DOUBLE_EQ(startSecond, transition->startPosition.value() / toSampleRate);
    }

    void queueTracks(std::initializer_list<TrackPointer> tracks) {
        for (const auto& pTrack : tracks) {
            pProcessor->getTableModel()->appendTrack(pTrack->getId());
        }
    }

    TrackPointer pFirstTrack;
    TrackPointer pSecondTrack;
};
