#pragma once

#include <QObject>

#include "control/controlproxy.h"
#include "control/pollingcontrolproxy.h"
#include "library/autodj/track/deckattributes.h"
#include "track/track_decl.h"

class BaseTrackPlayer;
class PlayerManagerInterface;

/// Plays an Auto DJ transition in the headphones, from shortly before the fade
/// until shortly after it. It uses two preview decks, so that neither the main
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

    /// Sets the transition to play. Stops if another one is playing.
    void setTransition(const Transition& transition);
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
    void playIfLoaded();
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
    Transition m_transition;
    State m_state;
};
