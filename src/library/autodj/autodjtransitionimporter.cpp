#include "library/autodj/autodjtransitionimporter.h"

#include <QDir>
#include <algorithm>
#include <cmath>
#include <optional>

#include "library/trackcollection.h"
#include "library/trackcollectionmanager.h"
#include "track/track.h"

namespace {

// Converting positions to seconds and back may not restore the last digits.
bool isSamePosition(mixxx::audio::FramePos lhs, mixxx::audio::FramePos rhs) {
    return lhs.isValid() && rhs.isValid() && std::abs(lhs - rhs) < 0.5;
}

bool isSameTransition(const AutoDJTransition& lhs, const AutoDJTransition& rhs) {
    return isSamePosition(lhs.fadeBeginPosition, rhs.fadeBeginPosition) &&
            isSamePosition(lhs.fadeEndPosition, rhs.fadeEndPosition) &&
            isSamePosition(lhs.startPosition, rhs.startPosition);
}

} // namespace

AutoDJTransitionImporter::AutoDJTransitionImporter(
        const TrackCollectionManager* pTrackCollectionManager,
        const QList<mixxx::autodjtransitionfile::Transition>& transitions)
        : m_pTrackCollectionManager(pTrackCollectionManager),
          m_transitions(transitions) {
}

QStringList AutoDJTransitionImporter::missingFolders() const {
    QStringList folders;
    for (const auto& transition : m_transitions) {
        folders << transition.fromTrack.folder << transition.toTrack.folder;
    }
    folders.removeDuplicates();
    folders.removeIf([this](const QString& folder) {
        return folder.isEmpty() || hasTrackInFolder(folder);
    });
    return folders;
}

bool AutoDJTransitionImporter::replaceFolder(const QString& folder, const QString& newFolder) {
    m_replacedFolders.insert(folder, newFolder);
    if (!hasTrackInFolder(folder)) {
        m_replacedFolders.remove(folder);
        return false;
    }
    return true;
}

AutoDJTransitionImporter::Result AutoDJTransitionImporter::result() const {
    Result result{};
    for (const auto& transition : m_transitions) {
        const TrackPointer pFromTrack =
                m_pTrackCollectionManager->getTrackById(findTrack(transition.fromTrack));
        const TrackPointer pToTrack =
                m_pTrackCollectionManager->getTrackById(findTrack(transition.toTrack));
        if (!pFromTrack || !pToTrack) {
            result.missingTracksCount++;
            if (!pFromTrack) {
                result.missingTracks << trackLocation(transition.fromTrack);
            }
            if (!pToTrack) {
                result.missingTracks << trackLocation(transition.toTrack);
            }
            continue;
        }
        const AutoDJTransition imported{pFromTrack->getId(),
                pToTrack->getId(),
                mixxx::audio::FramePos(transition.fadeBeginSecond * pFromTrack->getSampleRate()),
                mixxx::audio::FramePos(transition.fadeEndSecond * pFromTrack->getSampleRate()),
                mixxx::audio::FramePos(transition.startSecond * pToTrack->getSampleRate())};
        const std::optional<AutoDJTransition> stored =
                m_pTrackCollectionManager->internalCollection()
                        ->getAutoDJTransitionDAO()
                        .getTransition(imported.fromTrackId, imported.toTrackId);
        if (stored && isSameTransition(*stored, imported)) {
            result.unchangedCount++;
        } else if (!pFromTrack->getSampleRate().isValid() ||
                !pToTrack->getSampleRate().isValid() ||
                !imported.fitsTracks(pFromTrack, pToTrack)) {
            result.unfitCount++;
        } else if (stored) {
            result.changedTransitions.append(imported);
        } else {
            result.newTransitions.append(imported);
        }
    }
    result.missingTracks.removeDuplicates();
    result.missingTracks.sort();
    return result;
}

QString AutoDJTransitionImporter::trackLocation(
        const mixxx::autodjtransitionfile::Track& track) const {
    if (track.folder.isEmpty()) {
        return track.path;
    }
    return QDir(m_replacedFolders.value(track.folder, track.folder)).filePath(track.path);
}

TrackId AutoDJTransitionImporter::findTrack(
        const mixxx::autodjtransitionfile::Track& track) const {
    return m_pTrackCollectionManager->internalCollection()->getTrackIdByLocation(
            trackLocation(track));
}

bool AutoDJTransitionImporter::hasTrackInFolder(const QString& folder) const {
    const auto isTrackInFolder = [this, &folder](const auto& track) {
        return track.folder == folder && findTrack(track).isValid();
    };
    return std::any_of(m_transitions.begin(),
            m_transitions.end(),
            [&isTrackInFolder](const auto& transition) {
                return isTrackInFolder(transition.fromTrack) ||
                        isTrackInFolder(transition.toTrack);
            });
}
