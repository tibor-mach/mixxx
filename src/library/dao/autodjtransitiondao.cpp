#include "library/dao/autodjtransitiondao.h"

#include "util/db/fwdsqlquery.h"

namespace {

const QString kTable = QStringLiteral("autodj_transitions");
const QString kFromTrackIdColumn = QStringLiteral("from_track_id");
const QString kToTrackIdColumn = QStringLiteral("to_track_id");
const QString kFadeBeginPositionColumn = QStringLiteral("fade_begin_position");
const QString kFadeEndPositionColumn = QStringLiteral("fade_end_position");
const QString kStartPositionColumn = QStringLiteral("start_position");

} // anonymous namespace

std::optional<AutoDJTransition> AutoDJTransitionDAO::getTransition(
        TrackId fromTrackId,
        TrackId toTrackId) const {
    const auto statement =
            QStringLiteral("SELECT %1,%2,%3 FROM %4 WHERE %5=:fromTrackId AND %6=:toTrackId")
                    .arg(kFadeBeginPositionColumn,
                            kFadeEndPositionColumn,
                            kStartPositionColumn,
                            kTable,
                            kFromTrackIdColumn,
                            kToTrackIdColumn);
    FwdSqlQuery query(m_database, statement);
    query.bindValue(QStringLiteral(":fromTrackId"), fromTrackId);
    query.bindValue(QStringLiteral(":toTrackId"), toTrackId);
    if (!query.execPrepared() || !query.next()) {
        return std::nullopt;
    }
    return AutoDJTransition{
            fromTrackId,
            toTrackId,
            mixxx::audio::FramePos::fromEngineSamplePos(query.fieldValue(0).toDouble()),
            mixxx::audio::FramePos::fromEngineSamplePos(query.fieldValue(1).toDouble()),
            mixxx::audio::FramePos::fromEngineSamplePos(query.fieldValue(2).toDouble())};
}

bool AutoDJTransitionDAO::saveTransition(const AutoDJTransition& transition) const {
    VERIFY_OR_DEBUG_ASSERT(transition.fromTrackId.isValid() &&
            transition.toTrackId.isValid()) {
        return false;
    }
    // Update in place on conflict to keep the id of an existing row
    const auto statement =
            QStringLiteral(
                    "INSERT INTO %1 (%2,%3,%4,%5,%6) "
                    "VALUES (:fromTrackId,:toTrackId,:fadeBegin,:fadeEnd,:start) "
                    "ON CONFLICT (%2,%3) DO UPDATE SET "
                    "%4=excluded.%4,%5=excluded.%5,%6=excluded.%6")
                    .arg(kTable,
                            kFromTrackIdColumn,
                            kToTrackIdColumn,
                            kFadeBeginPositionColumn,
                            kFadeEndPositionColumn,
                            kStartPositionColumn);
    FwdSqlQuery query(m_database, statement);
    query.bindValue(QStringLiteral(":fromTrackId"), transition.fromTrackId);
    query.bindValue(QStringLiteral(":toTrackId"), transition.toTrackId);
    query.bindValue(QStringLiteral(":fadeBegin"),
            QVariant(transition.fadeBeginPosition.toEngineSamplePos()));
    query.bindValue(QStringLiteral(":fadeEnd"),
            QVariant(transition.fadeEndPosition.toEngineSamplePos()));
    query.bindValue(QStringLiteral(":start"),
            QVariant(transition.startPosition.toEngineSamplePos()));
    return query.execPrepared();
}

bool AutoDJTransitionDAO::deleteTransition(
        TrackId fromTrackId,
        TrackId toTrackId) const {
    const auto statement =
            QStringLiteral("DELETE FROM %1 WHERE %2=:fromTrackId AND %3=:toTrackId")
                    .arg(kTable,
                            kFromTrackIdColumn,
                            kToTrackIdColumn);
    FwdSqlQuery query(m_database, statement);
    query.bindValue(QStringLiteral(":fromTrackId"), fromTrackId);
    query.bindValue(QStringLiteral(":toTrackId"), toTrackId);
    return query.execPrepared();
}

bool AutoDJTransitionDAO::onPurgingTracks(const QList<TrackId>& trackIds) const {
    const auto statement =
            QStringLiteral("DELETE FROM %1 WHERE %2=:trackId OR %3=:trackId")
                    .arg(kTable,
                            kFromTrackIdColumn,
                            kToTrackIdColumn);
    FwdSqlQuery query(m_database, statement);
    if (!query.isPrepared()) {
        return false;
    }
    for (const auto& trackId : trackIds) {
        query.bindValue(QStringLiteral(":trackId"), trackId);
        if (!query.execPrepared()) {
            return false;
        }
    }
    return true;
}
