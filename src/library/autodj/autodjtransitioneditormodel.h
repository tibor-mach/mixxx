#pragma once

#include <QAbstractListModel>
#include <QList>
#include <optional>

#include "library/autodj/autodjtransition.h"
#include "track/track_decl.h"

class AutoDJProcessor;
class TrackCollection;

/// Lists the transitions between consecutive Auto DJ tracks: the transition
/// between the decks, if any, followed by those of the queue. Each row shows
/// the effective transition of its pair of tracks, i.e. the custom transition
/// if one is stored and fits the tracks, otherwise the automatic one. Setting
/// a position stores a custom transition for the pair at once.
class AutoDJTransitionEditorModel : public QAbstractListModel {
    Q_OBJECT
  public:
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
        /// The transition between the decks, which Auto DJ performs next or
        /// is performing. A change during the fade applies the next time.
        IsCurrentRole,
    };
    Q_ENUM(Roles)

    AutoDJTransitionEditorModel(QObject* pParent,
            AutoDJProcessor* pAutoDJProcessor,
            TrackCollection* pTrackCollection);
    ~AutoDJTransitionEditorModel() override = default;

    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    bool setData(const QModelIndex& index,
            const QVariant& value,
            int role = Qt::EditRole) override;
    QHash<int, QByteArray> roleNames() const override;

    /// Keeps the following edits unsaved until submit() saves or revert()
    /// discards them, e.g. while the user drags a position.
    Q_INVOKABLE void deferSaving();
    bool submit() override;
    void revert() override;

    /// Deletes the custom transition of the given row, so that Auto DJ uses
    /// the automatic transition for its pair again.
    Q_INVOKABLE bool resetToAutomatic(int row);

  private slots:
    void slotUpdateRows();
    void slotUpdateTransitions();

  private:
    struct Row {
        TrackPointer pFromTrack;
        TrackPointer pToTrack;
        bool isCurrent;

        bool operator==(const Row&) const = default;
    };

    QList<Row> currentRows() const;
    std::optional<AutoDJTransition> customTransition(const Row& row) const;
    std::optional<AutoDJTransition> effectiveTransition(const Row& row) const;

    AutoDJProcessor* m_pAutoDJProcessor;
    TrackCollection* m_pTrackCollection;
    QList<Row> m_rows;
    bool m_savingDeferred;
    std::optional<AutoDJTransition> m_unsavedTransition;
};
