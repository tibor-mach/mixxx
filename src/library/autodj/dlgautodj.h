#pragma once

#include <QColor>
#include <QPointer>
#include <QString>
#include <QWidget>

#include "library/autodj/autodjprocessor.h"
#include "library/autodj/ui_dlgautodj.h"
#include "library/libraryview.h"
#include "preferences/usersettings.h"
#include "track/track_decl.h"
#include "waveform/renderers/waveformsignalcolors.h"

class DlgAutoDJTransitions;
class PlayerManagerInterface;
class PlaylistTableModel;
class TrackCollectionManager;
class WLibrary;
class WTrackTableView;
class Library;
class KeyboardEventFilter;

class DlgAutoDJ : public QWidget, public Ui::DlgAutoDJ, public LibraryView {
    Q_OBJECT
  public:
    // The color of the custom transition symbol in the queue. Default: the
    // color of the text
    Q_PROPERTY(QColor customTransitionColor
                    MEMBER m_customTransitionColor
                            NOTIFY customTransitionColorChanged
                                    DESIGNABLE true);

    DlgAutoDJ(WLibrary* parent,
            UserSettingsPointer pConfig,
            Library* pLibrary,
            AutoDJProcessor* pProcessor,
            PlayerManagerInterface* pPlayerManager,
            KeyboardEventFilter* pKeyboard);
    ~DlgAutoDJ() override;

    void onShow() override;
    bool hasFocus() const override;
    void setFocus() override;
    void pasteFromSidebar() override;
    void onSearch(const QString& text) override;
    void saveCurrentViewState() override;
    bool restoreCurrentViewState() override;

  public slots:
    void shufflePlaylistButton(bool buttonChecked);
    void skipNextButton(bool buttonChecked);
    void fadeNowButton(bool buttonChecked);
    void toggleAutoDJButton(bool enable);
    void autoDJError(AutoDJProcessor::AutoDJError error);
    void transitionTimeChanged(int time);
    void transitionSliderChanged(int value);
    void queueDurationChanged(int numTracks, mixxx::Duration duration);
    void autoDJStateChanged(AutoDJProcessor::AutoDJState state);
    void updateSelectionInfo();
    void slotTransitionModeChanged(int comboboxIndex);
    void slotRepeatPlaylistChanged(bool checked);
    void slotCustomTransitionsChanged(bool checked);

  signals:
    void addRandomTrackButton(bool buttonChecked);
    void loadTrack(TrackPointer tio);
#ifdef __STEM__
    void loadTrackToPlayer(TrackPointer tio,
            const QString& group,
            mixxx::StemChannelSelection stemMask,
            bool);
#else
    void loadTrackToPlayer(TrackPointer tio, const QString& group, bool);
#endif
    void trackSelected(TrackPointer pTrack);
    void customTransitionColorChanged(const QColor& color);

  private slots:
    void slotShowTransitions();

  private:
    void setupActionButton(QPushButton* pButton,
            void (DlgAutoDJ::*pSlot)(bool),
            const QString& fallbackText);
    void keyPressEvent(QKeyEvent* pEvent) override;

    const UserSettingsPointer m_pConfig;

    AutoDJProcessor* const m_pAutoDJProcessor;
    PlayerManagerInterface* const m_pPlayerManager;
    TrackCollectionManager* const m_pTrackCollectionManager;
    WTrackTableView* const m_pTrackTableView;
    const bool m_bShowButtonText;
    const WaveformSignalColors m_overviewSignalColors;

    PlaylistTableModel* m_pAutoDJTableModel;
    QPointer<DlgAutoDJTransitions> m_pTransitionsDialog;
    QColor m_customTransitionColor;

    QString m_enableBtnTooltip;
    QString m_disableBtnTooltip;
};
