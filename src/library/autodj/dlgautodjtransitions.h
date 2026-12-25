#pragma once

#include <QDialog>

#include "control/controlproxy.h"
#include "library/autodj/ui_dlgautodjtransitions.h"
#include "preferences/usersettings.h"
#include "track/track_decl.h"
#include "util/parented_ptr.h"

class AutoDJProcessor;
class AutoDJTransitionEditorModel;
class AutoDJTransitionImporter;
class AutoDJTransitionPreview;
class PlayerManagerInterface;
class TrackCollectionManager;
class WaveformSignalColors;

/// Edits the transitions between the tracks that Auto DJ plays next, or all
/// saved ones.
class DlgAutoDJTransitions : public QDialog, public Ui::DlgAutoDJTransitions {
    Q_OBJECT
  public:
    DlgAutoDJTransitions(QWidget* pParent,
            UserSettingsPointer pConfig,
            AutoDJProcessor* pAutoDJProcessor,
            TrackCollectionManager* pTrackCollectionManager,
            PlayerManagerInterface* pPlayerManager,
            const WaveformSignalColors& signalColors);
    ~DlgAutoDJTransitions() override = default;

  private slots:
    void slotSourceChanged();
    void slotCurrentChanged(const QModelIndex& current);
    void slotRowsAboutToBeRemoved();
    void slotRowsChanged();
    void slotUpdateForm();
    void slotResetToAutomatic();
    void slotUndo();
    void slotRedo();
    void slotTransitionRestored(TrackPointer pFromTrack, TrackPointer pToTrack);
    void slotExport();
    void slotImport();
    void slotTogglePreview();
    void slotUpdatePreviewButton();

  private:
    int findRow(const TrackPointer& pFromTrack, const TrackPointer& pToTrack) const;
    int selectedRow() const;
    void selectRowIfPairIsUnlisted(int row);
    void setPosition(int role, double second);
    QString lastDirectory() const;
    void setLastDirectory(const QString& filePath);
    bool locateMusicFolder(AutoDJTransitionImporter* pImporter, const QString& folder);

    const UserSettingsPointer m_pConfig;
    AutoDJProcessor* const m_pAutoDJProcessor;
    TrackCollectionManager* const m_pTrackCollectionManager;
    const parented_ptr<AutoDJTransitionEditorModel> m_pModel;
    const parented_ptr<AutoDJTransitionPreview> m_pPreview;
    ControlProxy m_headphonesEnabled;
    // The selected pair, which may be missing from the model for a moment.
    TrackPointer m_pFromTrack;
    TrackPointer m_pToTrack;
    bool m_followCurrentIndex;
};
