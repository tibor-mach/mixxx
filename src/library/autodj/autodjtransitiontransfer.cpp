#include "library/autodj/autodjtransitiontransfer.h"

#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QMessageBox>
#include <QPushButton>
#include <QStandardPaths>

#include "library/autodj/autodjtransitioneditormodel.h"
#include "moc_autodjtransitiontransfer.cpp"
#include "util/file.h"

using mixxx::autodjtransitionfile::Transition;

namespace {

const ConfigKey kLastDirectoryConfigKey(
        QStringLiteral("[Auto DJ]"), QStringLiteral("LastTransitionsDirectory"));

} // namespace

AutoDJTransitionTransfer::AutoDJTransitionTransfer(QObject* pParent,
        UserSettingsPointer pConfig,
        const TrackCollectionManager* pTrackCollectionManager,
        AutoDJTransitionEditorModel* pModel)
        : QObject(pParent),
          m_pConfig(pConfig),
          m_pTrackCollectionManager(pTrackCollectionManager),
          m_pModel(pModel) {
}

void AutoDJTransitionTransfer::slotExport() {
    const QList<Transition> transitions =
            mixxx::autodjtransitionfile::readFromLibrary(*m_pTrackCollectionManager);
    if (transitions.isEmpty()) {
        QMessageBox::information(nullptr,
                tr("Export Transitions"),
                tr("There are no saved transitions."));
        return;
    }
    const QString fileFilter = tr("Auto DJ Transitions (*.json)");
    const QString filePath = getFilePathWithVerifiedExtensionFromFileDialog(
            tr("Export Transitions"),
            QDir(lastDirectory()).filePath(QStringLiteral("transitions.json")),
            fileFilter,
            fileFilter);
    if (filePath.isEmpty()) {
        return;
    }
    setLastDirectory(filePath);

    QFile file(filePath);
    const QByteArray json = mixxx::autodjtransitionfile::toJson(transitions);
    if (!file.open(QIODevice::WriteOnly) || file.write(json) != json.size() || !file.flush()) {
        QMessageBox::warning(nullptr,
                tr("Export Transitions"),
                tr("Could not write the transitions to '%1'.").arg(filePath) +
                        QStringLiteral("\n\n") + file.errorString());
        return;
    }
    QMessageBox::information(nullptr,
            tr("Export Transitions"),
            tr("%n transition(s) exported to '%1'.",
                    "",
                    static_cast<int>(transitions.size()))
                    .arg(filePath));
}

void AutoDJTransitionTransfer::slotImport() {
    const std::optional<QList<Transition>> transitions = readFile();
    if (!transitions) {
        return;
    }
    AutoDJTransitionImporter importer(m_pTrackCollectionManager, *transitions);
    const QStringList missingFolders = importer.missingFolders();
    for (const auto& folder : missingFolders) {
        if (!locateMusicFolder(&importer, folder)) {
            return;
        }
    }

    const AutoDJTransitionImporter::Result result = importer.result();
    QList<AutoDJTransition> importedTransitions = result.newTransitions;
    int keptCount = 0;
    if (!result.changedTransitions.isEmpty()) {
        const int changedCount = static_cast<int>(result.changedTransitions.size());
        const std::optional<bool> replace = askToReplace(changedCount);
        if (!replace) {
            return;
        }
        if (*replace) {
            importedTransitions += result.changedTransitions;
        } else {
            keptCount = changedCount;
        }
    }
    if (!m_pModel->importTransitions(importedTransitions)) {
        QMessageBox::warning(nullptr,
                tr("Import Transitions"),
                tr("Could not save the transitions."));
        return;
    }
    showSummary(result, static_cast<int>(importedTransitions.size()), keptCount);
}

// Returns nothing if the user cancels or the file has no transitions to read.
std::optional<QList<Transition>> AutoDJTransitionTransfer::readFile() {
    const QString filePath = QFileDialog::getOpenFileName(nullptr,
            tr("Import Transitions"),
            lastDirectory(),
            tr("Auto DJ Transitions (*.json)"));
    if (filePath.isEmpty()) {
        return std::nullopt;
    }
    setLastDirectory(filePath);

    QFile file(filePath);
    const std::optional<QList<Transition>> transitions =
            file.open(QIODevice::ReadOnly)
            ? mixxx::autodjtransitionfile::fromJson(file.readAll())
            : std::nullopt;
    if (!transitions) {
        QMessageBox::warning(nullptr,
                tr("Import Transitions"),
                tr("Could not read transitions from '%1'. The file is damaged, "
                   "has other content or was made by a newer version of Mixxx.")
                        .arg(filePath));
        return std::nullopt;
    }
    return transitions;
}

// Asks for another location of a music folder until it has a track of the
// file. Returns false if the user cancels the import.
bool AutoDJTransitionTransfer::locateMusicFolder(
        AutoDJTransitionImporter* pImporter, const QString& folder) {
    QString triedFolder = folder;
    while (true) {
        QMessageBox messageBox(QMessageBox::Question,
                tr("Import Transitions"),
                tr("The library has none of the tracks in the folder '%1'.")
                                .arg(triedFolder) +
                        QStringLiteral("\n\n") +
                        tr("If it has the same files in another folder, choose the "
                           "one that corresponds to '%1'.")
                                .arg(folder),
                QMessageBox::Cancel);
        const auto* pChooseButton =
                messageBox.addButton(tr("Choose Folder…"), QMessageBox::AcceptRole);
        messageBox.addButton(tr("Skip These Tracks"), QMessageBox::DestructiveRole);
        if (messageBox.exec() == QMessageBox::Cancel) {
            return false;
        }
        if (messageBox.clickedButton() != pChooseButton) {
            return true;
        }
        const QString newFolder = QFileDialog::getExistingDirectory(nullptr,
                tr("Choose the Folder That Corresponds to '%1'").arg(folder),
                QStandardPaths::writableLocation(QStandardPaths::MusicLocation));
        if (newFolder.isEmpty()) {
            continue;
        }
        if (pImporter->replaceFolder(folder, newFolder)) {
            return true;
        }
        triedFolder = newFolder;
    }
}

// Returns nothing if the user cancels the import.
std::optional<bool> AutoDJTransitionTransfer::askToReplace(int changedCount) {
    QMessageBox messageBox(QMessageBox::Question,
            tr("Import Transitions"),
            tr("%n transition(s) in the file differ from the saved ones of the "
               "same tracks. Do you want to replace the saved ones?",
                    "",
                    changedCount),
            QMessageBox::Cancel);
    const auto* pReplaceButton =
            messageBox.addButton(tr("Replace"), QMessageBox::YesRole);
    messageBox.addButton(tr("Keep"), QMessageBox::NoRole);
    if (messageBox.exec() == QMessageBox::Cancel) {
        return std::nullopt;
    }
    return messageBox.clickedButton() == pReplaceButton;
}

void AutoDJTransitionTransfer::showSummary(const AutoDJTransitionImporter::Result& result,
        int importedCount,
        int keptCount) {
    QStringList summary = {tr("%n transition(s) imported.",
            "",
            importedCount)};
    if (result.unchangedCount > 0) {
        summary << tr("%n transition(s) already saved.", "", result.unchangedCount);
    }
    if (keptCount > 0) {
        summary << tr("%n saved transition(s) kept.", "", keptCount);
    }
    if (result.unfitCount > 0) {
        summary << tr("%n transition(s) skipped, because they do not fit the tracks.",
                "",
                result.unfitCount);
    }
    if (result.missingTracksCount > 0) {
        summary << tr("%n transition(s) skipped, because a track is not in the library.",
                "",
                result.missingTracksCount);
    }
    QMessageBox messageBox(QMessageBox::Information,
            tr("Import Transitions"),
            summary.join(QChar('\n')),
            QMessageBox::Ok);
    messageBox.setDetailedText(result.missingTracks.join(QChar('\n')));
    messageBox.exec();
}

QString AutoDJTransitionTransfer::lastDirectory() const {
    return m_pConfig->getValue(kLastDirectoryConfigKey,
            QStandardPaths::writableLocation(QStandardPaths::MusicLocation));
}

void AutoDJTransitionTransfer::setLastDirectory(const QString& filePath) {
    m_pConfig->setValue(kLastDirectoryConfigKey, QFileInfo(filePath).absolutePath());
}
