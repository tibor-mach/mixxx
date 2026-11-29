#pragma once

#include <QList>
#include <optional>

#include "library/autodj/autodjtransition.h"
#include "library/dao/dao.h"
#include "track/trackid.h"

/// Custom AutoDJ transitions, stored per ordered pair of tracks.
class AutoDJTransitionDAO : public DAO {
  public:
    std::optional<AutoDJTransition> getTransition(
            TrackId fromTrackId,
            TrackId toTrackId) const;
    /// Inserts the transition or replaces the one stored for the same pair.
    bool saveTransition(const AutoDJTransition& transition) const;
    bool deleteTransition(
            TrackId fromTrackId,
            TrackId toTrackId) const;
    /// Deletes all transitions from or to any of the tracks.
    bool onPurgingTracks(const QList<TrackId>& trackIds) const;
};
