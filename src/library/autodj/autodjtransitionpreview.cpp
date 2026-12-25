#include "library/autodj/autodjtransitionpreview.h"

#include <QSignalBlocker>
#include <algorithm>
#include <cmath>

#include "engine/enginexfader.h"
#include "mixer/basetrackplayer.h"
#include "mixer/playermanager.h"
#include "moc_autodjtransitionpreview.cpp"

namespace {

// The first preview deck is the one of the library and the skins.
constexpr int kFromPreviewDeckIndex = 1;
constexpr int kToPreviewDeckIndex = 2;
constexpr double kSecondsBeforeFade = 5.0;
constexpr double kSecondsAfterFade = 5.0;
// A position further away from the requested one was reported before the seek.
constexpr double kMaximumSecondsAfterSeek = 1.0;

double playBegin(double fadeBegin) {
    return std::max(fadeBegin - kSecondsBeforeFade, 0.0);
}

double endSecond(const DeckAttributes& deck) {
    return deck.trackEndPosition().value() / deck.sampleRate();
}

void loadTrack(BaseTrackPlayer* pPlayer, DeckAttributes* pDeck, const TrackPointer& pTrack) {
    if (pPlayer->getLoadedTrack() == pTrack) {
        return;
    }
    pDeck->loading = true;
    pPlayer->slotLoadTrack(pTrack,
#ifdef __STEM__
            mixxx::StemChannelSelection(),
#endif
            false);
}

} // namespace

AutoDJTransitionPreview::AutoDJTransitionPreview(
        QObject* pParent, PlayerManagerInterface* pPlayerManager)
        : QObject(pParent),
          m_pFromPlayer(pPlayerManager->getPlayer(
                  PlayerManager::groupForPreviewDeck(kFromPreviewDeckIndex))),
          m_pToPlayer(pPlayerManager->getPlayer(
                  PlayerManager::groupForPreviewDeck(kToPreviewDeckIndex))),
          m_fromDeck(kFromPreviewDeckIndex, m_pFromPlayer),
          m_toDeck(kToPreviewDeckIndex, m_pToPlayer),
          m_fromPregain(m_fromDeck.group, QStringLiteral("pregain")),
          m_toPregain(m_toDeck.group, QStringLiteral("pregain")),
          m_xFaderMode(EngineXfader::kXfaderConfigKey, QStringLiteral("xFaderMode")),
          m_xFaderCurve(EngineXfader::kXfaderConfigKey, QStringLiteral("xFaderCurve")),
          m_xFaderCalibration(EngineXfader::kXfaderConfigKey, QStringLiteral("xFaderCalibration")),
          m_transition{},
          m_state(State::Stopped) {
    connectDeck(&m_fromDeck);
    connectDeck(&m_toDeck);
    // With quantize the engine would move the tracks to the beat of the main mix.
    PollingControlProxy(m_fromDeck.group, QStringLiteral("quantize")).set(0.0);
    PollingControlProxy(m_toDeck.group, QStringLiteral("quantize")).set(0.0);
}

AutoDJTransitionPreview::~AutoDJTransitionPreview() {
    // The receivers may be partly destroyed already.
    const QSignalBlocker blocker(this);
    stop();
}

void AutoDJTransitionPreview::connectDeck(DeckAttributes* pDeck) {
    connect(pDeck,
            &DeckAttributes::trackLoaded,
            this,
            &AutoDJTransitionPreview::slotTrackLoaded);
    connect(pDeck,
            &DeckAttributes::playerEmpty,
            this,
            &AutoDJTransitionPreview::slotPlayerEmpty);
    connect(pDeck,
            &DeckAttributes::playChanged,
            this,
            &AutoDJTransitionPreview::slotPlayChanged);
    connect(pDeck,
            &DeckAttributes::playPositionChanged,
            this,
            &AutoDJTransitionPreview::slotPlayPositionChanged);
}

void AutoDJTransitionPreview::setTransition(const Transition& transition) {
    if (transition == m_transition) {
        return;
    }
    // Loading a track for the first time may correct its duration, which
    // changes the automatic transition.
    if (m_state != State::Loading || transition.pFromTrack != m_transition.pFromTrack ||
            transition.pToTrack != m_transition.pToTrack) {
        stop();
    }
    m_transition = transition;
}

void AutoDJTransitionPreview::start() {
    VERIFY_OR_DEBUG_ASSERT(m_transition.pFromTrack && m_transition.pToTrack) {
        return;
    }
    stop();
    m_state = State::Loading;
    loadTrack(m_pFromPlayer, &m_fromDeck, m_transition.pFromTrack);
    loadTrack(m_pToPlayer, &m_toDeck, m_transition.pToTrack);
    emit activeChanged(true);
    playIfLoaded();
}

void AutoDJTransitionPreview::stop() {
    if (m_state == State::Stopped) {
        return;
    }
    m_state = State::Stopped;
    m_fromDeck.stop();
    m_toDeck.stop();
    m_fromPregain.set(1.0);
    m_toPregain.set(1.0);
    emit activeChanged(false);
}

void AutoDJTransitionPreview::slotTrackLoaded(DeckAttributes* pDeck) {
    pDeck->loading = false;
    playIfLoaded();
}

void AutoDJTransitionPreview::slotPlayerEmpty(DeckAttributes* pDeck) {
    pDeck->loading = false;
    stop();
}

void AutoDJTransitionPreview::playIfLoaded() {
    if (m_state != State::Loading || m_fromDeck.loading || m_toDeck.loading) {
        return;
    }
    m_state = State::Seeking;
    setCrossfader(-1.0);
    // Both tracks play from the beginning, the to track silently until the fade
    // begins. Starting it only then would be late by the time that a change of
    // the play position takes to arrive here.
    const double begin = playBegin(m_transition.fadeBegin);
    m_fromDeck.setPlayPosition(begin / endSecond(m_fromDeck));
    m_toDeck.setPlayPosition((m_transition.start + begin - m_transition.fadeBegin) /
            endSecond(m_toDeck));
    m_fromDeck.play();
    m_toDeck.play();
}

void AutoDJTransitionPreview::slotPlayChanged(DeckAttributes* pDeck, bool playing) {
    // The from track may end with the fade, the to track plays longer.
    if (pDeck == &m_toDeck && !playing && m_state != State::Loading) {
        stop();
    }
}

void AutoDJTransitionPreview::slotPlayPositionChanged(DeckAttributes* pDeck, double playPosition) {
    if (pDeck != &m_toDeck || m_state == State::Stopped || m_state == State::Loading) {
        return;
    }
    const double second = m_transition.fadeBegin +
            playPosition * endSecond(m_toDeck) - m_transition.start;
    if (m_state == State::Seeking) {
        if (std::abs(second - playBegin(m_transition.fadeBegin)) > kMaximumSecondsAfterSeek) {
            return;
        }
        m_state = State::Playing;
    }
    emit positionChanged(second);
    if (second >= m_transition.fadeEnd + kSecondsAfterFade) {
        stop();
    } else if (second >= m_transition.fadeEnd) {
        setCrossfader(1.0);
        m_fromDeck.stop();
    } else if (second >= m_transition.fadeBegin) {
        const double progress = (second - m_transition.fadeBegin) /
                (m_transition.fadeEnd - m_transition.fadeBegin);
        setCrossfader(std::lerp(m_transition.startCenter ? 0.0 : -1.0, 1.0, progress));
    }
}

void AutoDJTransitionPreview::setCrossfader(double position) {
    CSAMPLE_GAIN fromGain;
    CSAMPLE_GAIN toGain;
    EngineXfader::getXfadeGains(position,
            m_xFaderCurve.get(),
            m_xFaderCalibration.get(),
            m_xFaderMode.get(),
            /*reverse*/ false,
            &fromGain,
            &toGain);
    m_fromPregain.set(fromGain);
    m_toPregain.set(toGain);
}
