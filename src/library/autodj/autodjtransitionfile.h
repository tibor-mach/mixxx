#pragma once

#include <QByteArray>
#include <QList>
#include <QString>
#include <optional>

#include "library/autodj/autodjtransition.h"

class TrackCollectionManager;

namespace mixxx {

/// Transitions in a file, for a backup or another library. The ids of tracks
/// differ between libraries, so the file identifies them by their location.
namespace autodjtransitionfile {

struct TrackLocation {
    /// The music folder of the library, empty for a track outside of them.
    QString folder;
    /// Relative to the folder, absolute if there is none.
    QString path;

    bool operator==(const TrackLocation&) const = default;
};

struct Transition {
    TrackLocation fromTrack;
    TrackLocation toTrack;
    AutoDJTransition::Seconds seconds;

    bool operator==(const Transition&) const = default;
};

/// Returns all stored transitions of the library.
QList<Transition> readFromLibrary(const TrackCollectionManager& trackCollectionManager);

QByteArray toJson(const QList<Transition>& transitions);

/// Returns nothing if the data is damaged or has a newer format.
std::optional<QList<Transition>> fromJson(const QByteArray& json);

} // namespace autodjtransitionfile

} // namespace mixxx
