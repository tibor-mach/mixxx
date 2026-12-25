#pragma once

#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>

#include "library/autodj/autodjtransition.h"
#include "library/autodj/autodjtransitionfile.h"
#include "track/trackid.h"

class TrackCollectionManager;

/// Finds the tracks of the transitions from a file in the library and compares
/// the transitions with the stored ones. Does not change the library.
class AutoDJTransitionImporter {
  public:
    struct Result {
        /// Transitions of pairs without a stored one.
        QList<AutoDJTransition> newTransitions;
        /// Transitions that differ from the stored one of their pair.
        QList<AutoDJTransition> changedTransitions;
        int unchangedCount;
        /// Auto DJ would ignore these, as they do not fit the tracks.
        int unfitCount;
        int missingTracksCount;
        /// The locations of all tracks that are not in the library.
        QStringList missingTracks;
    };

    AutoDJTransitionImporter(const TrackCollectionManager* pTrackCollectionManager,
            const QList<mixxx::autodjtransitionfile::Transition>& transitions);

    /// Returns the music folders in the file of which the library has no track.
    QStringList missingFolders() const;
    /// Takes the tracks of the given folder in the file from another folder,
    /// where they must have the same relative path. Returns false, without an
    /// effect, if the library has none of them there.
    bool replaceFolder(const QString& folder, const QString& newFolder);

    Result result() const;

  private:
    QString absolutePath(const mixxx::autodjtransitionfile::TrackLocation& track) const;
    TrackId findTrack(const mixxx::autodjtransitionfile::TrackLocation& track) const;
    bool hasTrackInFolder(const QString& folder) const;

    const TrackCollectionManager* const m_pTrackCollectionManager;
    const QList<mixxx::autodjtransitionfile::Transition> m_transitions;
    QHash<QString, QString> m_replacedFolders;
};
