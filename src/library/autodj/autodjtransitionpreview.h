#pragma once

#include <QObject>
#include <QTimer>

#include "control/controlproxy.h"
#include "control/pollingcontrolproxy.h"
#include "library/autodj/track/deckattributes.h"
#include "track/track_decl.h"

class BaseTrackPlayer;
class PlayerManagerInterface;

/// Plays an Auto DJ transition in the headphones, from some seconds before the
/// fade until some seconds after it. It uses two preview decks, so that neither the main
/// mix nor the preview deck of the library is affected.
class AutoDJTransitionPreview : public QObject {
    Q_OBJECT
  public:
    /// Positions are in seconds of the track at tempo 1.
    struct Transition {
        TrackPointer pFromTrack;
        TrackPointer pToTrack;
        double fadeBegin;
        double fadeEnd;
        double start;
        /// The to track starts with the crossfader in the center.
        bool startCenter;

        bool operator==(const Transition&) const = default;
    };

    AutoDJTransitionPreview(QObject* pParent, PlayerManagerInterface* pPlayerManager);
    ~AutoDJTransitionPreview() override;

    /// Sets the transition to play. If it is playing already, it starts again
    /// once it no longer changes. A transition of other tracks stops.
    void setTransition(const Transition& transition);
    void setSecondsBeforeFade(double seconds);
    void setSecondsAfterFade(double seconds);
    void start();

    bool isActive() const {
        return m_state != State::Stopped;
    }

  public slots:
    void stop();

  signals:
    void activeChanged(bool active);
    /// The position in seconds of the from track, counted on after its end.
    void positionChanged(double second);

  private slots:
    void slotPlayIfLoaded();
    void slotTrackLoaded(DeckAttributes* pDeck);
    void slotPlayerEmpty(DeckAttributes* pDeck);
    void slotPlayChanged(DeckAttributes* pDeck, bool playing);
    void slotPlayPositionChanged(DeckAttributes* pDeck, double playPosition);

  private:
    enum class State {
        Stopped,
        Loading,
        Seeking,
        Playing,
    };

    void connectDeck(DeckAttributes* pDeck);
    void setCrossfader(double position);

    BaseTrackPlayer* const m_pFromPlayer;
    BaseTrackPlayer* const m_pToPlayer;
    DeckAttributes m_fromDeck;
    DeckAttributes m_toDeck;
    // The headphone mix is taken before the volume faders and the crossfader.
    ControlProxy m_fromPregain;
    ControlProxy m_toPregain;
    PollingControlProxy m_xFaderMode;
    PollingControlProxy m_xFaderCurve;
    PollingControlProxy m_xFaderCalibration;
    QTimer m_restartTimer;
    Transition m_transition;
    double m_secondsBeforeFade;
    double m_secondsAfterFade;
    double m_beginSecond;
    State m_state;
};
