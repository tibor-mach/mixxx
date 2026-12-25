#include "library/autodj/autodjtransitionpreview.h"

#include <QSignalBlocker>
#include <algorithm>
#include <chrono>
#include <cmath>

#include "engine/enginexfader.h"
#include "mixer/basetrackplayer.h"
#include "mixer/playermanager.h"
#include "moc_autodjtransitionpreview.cpp"

namespace {

// The first preview deck is the one of the library and the skins.
constexpr int kFromPreviewDeckIndex = 1;
constexpr int kToPreviewDeckIndex = 2;
// Dragging a position or stepping through values must not start it every time.
constexpr std::chrono::milliseconds kRestartDelay(400);
// A position further away from the requested one was reported before the seek.
constexpr double kMaximumSecondsAfterSeek = 1.0;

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
          m_secondsBeforeFade(0.0),
          m_secondsAfterFade(0.0),
          m_beginSecond(0.0),
          m_state(State::Stopped) {
    connectDeck(&m_fromDeck);
    connectDeck(&m_toDeck);
    m_restartTimer.setSingleShot(true);
    m_restartTimer.setInterval(kRestartDelay);
    connect(&m_restartTimer, &QTimer::timeout, this, &AutoDJTransitionPreview::slotPlayIfLoaded);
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
    if (transition.pFromTrack != m_transition.pFromTrack ||
            transition.pToTrack != m_transition.pToTrack) {
        stop();
    }
    m_transition = transition;
    if (m_state != State::Stopped) {
        m_state = State::Loading;
        m_fromDeck.stop();
        m_toDeck.stop();
        m_restartTimer.start();
    }
}

void AutoDJTransitionPreview::setSecondsBeforeFade(double seconds) {
    m_secondsBeforeFade = seconds;
}

void AutoDJTransitionPreview::setSecondsAfterFade(double seconds) {
    m_secondsAfterFade = seconds;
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
    slotPlayIfLoaded();
}

void AutoDJTransitionPreview::stop() {
    if (m_state == State::Stopped) {
        return;
    }
    m_state = State::Stopped;
    m_restartTimer.stop();
    m_fromDeck.stop();
    m_toDeck.stop();
    m_fromPregain.set(1.0);
    m_toPregain.set(1.0);
    emit activeChanged(false);
}

void AutoDJTransitionPreview::slotTrackLoaded(DeckAttributes* pDeck) {
    pDeck->loading = false;
    slotPlayIfLoaded();
}

void AutoDJTransitionPreview::slotPlayerEmpty(DeckAttributes* pDeck) {
    pDeck->loading = false;
    stop();
}

void AutoDJTransitionPreview::slotPlayIfLoaded() {
    if (m_state != State::Loading || m_fromDeck.loading || m_toDeck.loading ||
            m_restartTimer.isActive()) {
        return;
    }
    m_state = State::Seeking;
    setCrossfader(-1.0);
    // Both tracks play from the beginning, the to track silently until the fade
    // begins. Starting it only then would be late by the time that a change of
    // the play position takes to arrive here.
    const AutoDJTransition::Seconds& seconds = m_transition.seconds;
    m_beginSecond = std::max(seconds.fadeBegin - m_secondsBeforeFade, 0.0);
    m_fromDeck.setPlayPosition(m_beginSecond / endSecond(m_fromDeck));
    m_toDeck.setPlayPosition((seconds.start + m_beginSecond - seconds.fadeBegin) /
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
    const AutoDJTransition::Seconds& seconds = m_transition.seconds;
    const double second = seconds.fadeBegin +
            playPosition * endSecond(m_toDeck) - seconds.start;
    if (m_state == State::Seeking) {
        if (std::abs(second - m_beginSecond) > kMaximumSecondsAfterSeek) {
            return;
        }
        m_state = State::Playing;
    }
    emit positionChanged(second);
    if (second >= seconds.fadeEnd + m_secondsAfterFade) {
        stop();
    } else if (second >= seconds.fadeEnd) {
        setCrossfader(1.0);
        m_fromDeck.stop();
    } else if (second >= seconds.fadeBegin) {
        const double progress = (second - seconds.fadeBegin) /
                (seconds.fadeEnd - seconds.fadeBegin);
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
