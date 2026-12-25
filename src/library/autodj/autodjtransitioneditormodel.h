#pragma once

#include <QAbstractListModel>
#include <QList>
#include <QUndoStack>
#include <optional>

#include "library/autodj/autodjtransition.h"
#include "track/track_decl.h"

class AutoDJProcessor;
class TrackCollection;
class TrackCollectionManager;

/// Lists the transitions between consecutive Auto DJ tracks, or those of all
/// pairs with a stored custom transition. Each row shows the effective
/// transition of its pair of tracks, i.e. the custom transition if one is
/// stored and fits the tracks, otherwise the automatic one. Setting a position
/// stores a custom transition for the pair at once. Changes can be undone.
class AutoDJTransitionEditorModel : public QAbstractListModel {
    Q_OBJECT
  public:
    enum class Source {
        /// The transition between the decks, if any, followed by those of the
        /// queue.
        Queue,
        /// All stored transitions, sorted by their tracks.
        Saved,
    };
    Q_ENUM(Source)

    enum Roles {
        FromTrackRole = Qt::UserRole + 1,
        ToTrackRole,
        /// Positions in seconds of the track at tempo 1. Setting one clamps
        /// it, so that Auto DJ can apply the transition. Setting the fade
        /// begin moves the fade, setting its end or length keeps its begin.
        FadeBeginSecondRole,
        FadeEndSecondRole,
        FadeLengthSecondRole,
        StartSecondRole,
        /// The fade begin, setting it keeps the fade end, and the to track in
        /// its place next to the from track, so that the start moves along.
        FadeBeginKeepingEndSecondRole,
        IsCustomRole,
        /// A custom transition is stored, but does not fit the tracks, so that
        /// Auto DJ ignores it.
        IsIgnoredRole,
        /// The fade starts with the crossfader in the center. This depends on the
        /// transition mode only, also for custom transitions.
        StartsInCenterRole,
        /// The transition between the decks, which Auto DJ performs next or
        /// is performing. A change during the fade applies the next time.
        /// Only known for the transitions of the queue.
        IsCurrentRole,
    };
    Q_ENUM(Roles)

    AutoDJTransitionEditorModel(QObject* pParent,
            AutoDJProcessor* pAutoDJProcessor,
            TrackCollectionManager* pTrackCollectionManager);
    ~AutoDJTransitionEditorModel() override;

    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    bool setData(const QModelIndex& index,
            const QVariant& value,
            int role = Qt::EditRole) override;

    void setSource(Source source);

    /// Keeps the following edits unsaved until submit() saves or revert()
    /// discards them, e.g. while the user drags a position.
    void deferSaving();
    bool submit() override;
    void revert() override;

    /// Deletes the custom transition of the given row, so that Auto DJ uses
    /// the automatic transition for its pair again. Removes the row if only
    /// stored transitions are listed.
    bool resetToAutomatic(int row);

    /// Stores the transitions as one change.
    bool importTransitions(const QList<AutoDJTransition>& transitions);

    void undo();
    void redo();
    const QUndoStack* undoStack() const {
        return &m_undoStack;
    }

  signals:
    /// Undo or redo changed the transition of the given pair, which may not be
    /// listed. Not emitted if several pairs changed at once.
    void transitionRestored(TrackPointer pFromTrack, TrackPointer pToTrack);

  private slots:
    void slotUpdateRows();
    void slotUpdateTransitions();

  private:
    class ChangeCommand;

    struct Row {
        TrackPointer pFromTrack;
        TrackPointer pToTrack;
        bool isCurrent;

        bool operator==(const Row&) const = default;
    };

    struct Change {
        AutoDJTransition::TrackIds trackIds;
        // None means automatic
        std::optional<AutoDJTransition> before;
        std::optional<AutoDJTransition> after;
    };

    QList<Row> currentRows() const;
    QList<Row> queueRows() const;
    QList<Row> savedRows() const;
    std::optional<AutoDJTransition> customTransition(const Row& row) const;
    std::optional<AutoDJTransition> effectiveTransition(const Row& row) const;
    bool changeTransition(const AutoDJTransition::TrackIds& trackIds,
            const std::optional<AutoDJTransition>& transition,
            int mergeId);
    bool storeTransitions(const QList<Change>& changes,
            std::optional<AutoDJTransition> Change::* pTransition);
    bool restoreTransitions(const QList<Change>& changes,
            std::optional<AutoDJTransition> Change::* pTransition);

    AutoDJProcessor* m_pAutoDJProcessor;
    TrackCollectionManager* m_pTrackCollectionManager;
    TrackCollection* m_pTrackCollection;
    Source m_source;
    QList<Row> m_rows;
    bool m_savingDeferred;
    std::optional<AutoDJTransition> m_unsavedTransition;
    QUndoStack m_undoStack;
};
