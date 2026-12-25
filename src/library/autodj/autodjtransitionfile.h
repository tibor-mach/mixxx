#pragma once

#include <QByteArray>
#include <QList>
#include <QString>
#include <optional>

class TrackCollectionManager;

namespace mixxx {

/// Transitions in a file, for a backup or another library. The ids of tracks
/// differ between libraries, so the file identifies them by their location.
namespace autodjtransitionfile {

struct Track {
    /// The music folder of the library, empty for a track outside of them.
    QString folder;
    /// Relative to the folder, absolute if there is none.
    QString path;

    bool operator==(const Track&) const = default;
};

/// Seconds are those of the track at tempo 1.
struct Transition {
    Track fromTrack;
    Track toTrack;
    double fadeBeginSecond;
    double fadeEndSecond;
    double startSecond;

    bool operator==(const Transition&) const = default;
};

/// Returns all stored transitions of the library.
QList<Transition> readFromLibrary(const TrackCollectionManager& trackCollectionManager);

QByteArray toJson(const QList<Transition>& transitions);

/// Returns nothing if the data is damaged or has a newer format.
std::optional<QList<Transition>> fromJson(const QByteArray& json);

} // namespace autodjtransitionfile

} // namespace mixxx
