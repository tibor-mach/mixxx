#include "library/autodj/autodjtransitionfile.h"

#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include "library/trackcollection.h"
#include "library/trackcollectionmanager.h"
#include "track/track.h"
#include "util/fileinfo.h"

namespace {

constexpr int kFormatVersion = 1;

const QString kVersionKey = QStringLiteral("autoDJTransitionsVersion");
const QString kTransitionsKey = QStringLiteral("transitions");
const QString kFromTrackKey = QStringLiteral("fromTrack");
const QString kToTrackKey = QStringLiteral("toTrack");
const QString kFolderKey = QStringLiteral("folder");
const QString kPathKey = QStringLiteral("path");
const QString kFadeBeginSecondKey = QStringLiteral("fadeBeginSecond");
const QString kFadeEndSecondKey = QStringLiteral("fadeEndSecond");
const QString kStartSecondKey = QStringLiteral("startSecond");

} // anonymous namespace

namespace mixxx {

namespace autodjtransitionfile {

namespace {

Track splitLocation(const QString& location, const QList<FileInfo>& rootDirs) {
    for (const auto& rootDir : rootDirs) {
        if (FileInfo::isRootSubCanonicalLocation(rootDir.location(), location)) {
            return Track{rootDir.location(),
                    QDir(rootDir.location()).relativeFilePath(location)};
        }
    }
    return Track{QString(), location};
}

QJsonObject trackToJson(const Track& track) {
    return QJsonObject{{kFolderKey, track.folder}, {kPathKey, track.path}};
}

std::optional<Track> trackFromJson(const QJsonValue& json) {
    const QJsonValue folder = json[kFolderKey];
    const QJsonValue path = json[kPathKey];
    if (!folder.isString() || !path.isString()) {
        return std::nullopt;
    }
    return Track{folder.toString(), path.toString()};
}

std::optional<Transition> transitionFromJson(const QJsonValue& json) {
    const std::optional<Track> fromTrack = trackFromJson(json[kFromTrackKey]);
    const std::optional<Track> toTrack = trackFromJson(json[kToTrackKey]);
    const QJsonValue fadeBeginSecond = json[kFadeBeginSecondKey];
    const QJsonValue fadeEndSecond = json[kFadeEndSecondKey];
    const QJsonValue startSecond = json[kStartSecondKey];
    if (!fromTrack || !toTrack || !fadeBeginSecond.isDouble() ||
            !fadeEndSecond.isDouble() || !startSecond.isDouble()) {
        return std::nullopt;
    }
    return Transition{*fromTrack,
            *toTrack,
            fadeBeginSecond.toDouble(),
            fadeEndSecond.toDouble(),
            startSecond.toDouble()};
}

} // anonymous namespace

QList<Transition> readFromLibrary(const TrackCollectionManager& trackCollectionManager) {
    const TrackCollection* pTrackCollection = trackCollectionManager.internalCollection();
    const QList<FileInfo> rootDirs = pTrackCollection->loadRootDirs();
    const QList<AutoDJTransition> storedTransitions =
            pTrackCollection->getAutoDJTransitionDAO().getTransitions();
    QList<Transition> transitions;
    transitions.reserve(storedTransitions.size());
    for (const auto& transition : storedTransitions) {
        const TrackPointer pFromTrack = trackCollectionManager.getTrackById(transition.fromTrackId);
        const TrackPointer pToTrack = trackCollectionManager.getTrackById(transition.toTrackId);
        if (!pFromTrack || !pToTrack || !pFromTrack->getSampleRate().isValid() ||
                !pToTrack->getSampleRate().isValid()) {
            continue;
        }
        transitions.append(Transition{splitLocation(pFromTrack->getLocation(), rootDirs),
                splitLocation(pToTrack->getLocation(), rootDirs),
                transition.fadeBeginPosition.value() / pFromTrack->getSampleRate(),
                transition.fadeEndPosition.value() / pFromTrack->getSampleRate(),
                transition.startPosition.value() / pToTrack->getSampleRate()});
    }
    return transitions;
}

QByteArray toJson(const QList<Transition>& transitions) {
    QJsonArray array;
    for (const auto& transition : transitions) {
        array.append(QJsonObject{{kFromTrackKey, trackToJson(transition.fromTrack)},
                {kToTrackKey, trackToJson(transition.toTrack)},
                {kFadeBeginSecondKey, transition.fadeBeginSecond},
                {kFadeEndSecondKey, transition.fadeEndSecond},
                {kStartSecondKey, transition.startSecond}});
    }
    return QJsonDocument(QJsonObject{{kVersionKey, kFormatVersion}, {kTransitionsKey, array}})
            .toJson();
}

std::optional<QList<Transition>> fromJson(const QByteArray& json) {
    const QJsonDocument document = QJsonDocument::fromJson(json);
    const int version = document[kVersionKey].toInt();
    const QJsonValue array = document[kTransitionsKey];
    if (version < 1 || version > kFormatVersion || !array.isArray()) {
        return std::nullopt;
    }
    QList<Transition> transitions;
    for (const auto& value : array.toArray()) {
        const std::optional<Transition> transition = transitionFromJson(value);
        if (!transition) {
            return std::nullopt;
        }
        transitions.append(*transition);
    }
    return transitions;
}

} // namespace autodjtransitionfile

} // namespace mixxx
