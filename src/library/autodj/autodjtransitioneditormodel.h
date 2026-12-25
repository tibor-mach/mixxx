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
    QHash<int, QByteArray> roleNames() const override;

    Q_INVOKABLE void setSource(AutoDJTransitionEditorModel::Source source);

    /// Keeps the following edits unsaved until submit() saves or revert()
    /// discards them, e.g. while the user drags a position.
    Q_INVOKABLE void deferSaving();
    bool submit() override;
    void revert() override;

    /// Deletes the custom transition of the given row, so that Auto DJ uses
    /// the automatic transition for its pair again. Removes the row if only
    /// stored transitions are listed.
    Q_INVOKABLE bool resetToAutomatic(int row);

    Q_INVOKABLE void undo();
    Q_INVOKABLE void redo();
    const QUndoStack* undoStack() const {
        return &m_undoStack;
    }

  signals:
    /// Undo or redo changed the transition of the given pair, which may not be
    /// listed.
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

    QList<Row> currentRows() const;
    QList<Row> queueRows() const;
    QList<Row> savedRows() const;
    std::optional<AutoDJTransition> customTransition(const Row& row) const;
    std::optional<AutoDJTransition> effectiveTransition(const Row& row) const;
    bool changeTransition(TrackId fromTrackId,
            TrackId toTrackId,
            const std::optional<AutoDJTransition>& transition,
            int mergeId);
    bool storeTransition(TrackId fromTrackId,
            TrackId toTrackId,
            const std::optional<AutoDJTransition>& transition);
    bool restoreTransition(TrackId fromTrackId,
            TrackId toTrackId,
            const std::optional<AutoDJTransition>& transition);

    AutoDJProcessor* m_pAutoDJProcessor;
    TrackCollectionManager* m_pTrackCollectionManager;
    TrackCollection* m_pTrackCollection;
    Source m_source;
    QList<Row> m_rows;
    bool m_savingDeferred;
    std::optional<AutoDJTransition> m_unsavedTransition;
    QUndoStack m_undoStack;
};
