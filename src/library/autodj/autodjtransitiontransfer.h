#pragma once

#include <QList>
#include <QObject>
#include <QString>
#include <optional>

#include "library/autodj/autodjtransitionfile.h"
#include "library/autodj/autodjtransitionimporter.h"
#include "preferences/usersettings.h"

class AutoDJTransitionEditorModel;
class TrackCollectionManager;

/// Exports all saved transitions to a file and imports them from one. Shows
/// the file dialogs, questions and results.
class AutoDJTransitionTransfer : public QObject {
    Q_OBJECT
  public:
    /// An import goes through the model, so that it can be undone there.
    AutoDJTransitionTransfer(QObject* pParent,
            UserSettingsPointer pConfig,
            const TrackCollectionManager* pTrackCollectionManager,
            AutoDJTransitionEditorModel* pModel);

  public slots:
    void slotExport();
    void slotImport();

  private:
    std::optional<QList<mixxx::autodjtransitionfile::Transition>> readFile();
    bool locateMusicFolder(AutoDJTransitionImporter* pImporter, const QString& folder);
    std::optional<bool> askToReplace(int changedCount);
    void showSummary(const AutoDJTransitionImporter::Result& result,
            int importedCount,
            int keptCount);
    QString lastDirectory() const;
    void setLastDirectory(const QString& filePath);

    const UserSettingsPointer m_pConfig;
    const TrackCollectionManager* const m_pTrackCollectionManager;
    AutoDJTransitionEditorModel* const m_pModel;
};
