#include "library/autodj/autodjtransitioneditormodel.h"

#include <QElapsedTimer>
#include <algorithm>
#include <chrono>
#include <utility>

#include "library/autodj/autodjprocessor.h"
#include "library/autodj/track/trackattributes.h"
#include "library/trackcollection.h"
#include "library/trackcollectionmanager.h"
#include "moc_autodjtransitioneditormodel.cpp"
#include "track/track.h"
#include "util/fpclassify.h"
#include "util/string.h"

namespace {

const QHash<int, QByteArray> kRoleNames = {
        {AutoDJTransitionEditorModel::FromTrackRole, "fromTrack"},
        {AutoDJTransitionEditorModel::ToTrackRole, "toTrack"},
        {AutoDJTransitionEditorModel::FadeBeginSecondRole, "fadeBeginSecond"},
        {AutoDJTransitionEditorModel::FadeEndSecondRole, "fadeEndSecond"},
        {AutoDJTransitionEditorModel::FadeLengthSecondRole, "fadeLengthSecond"},
        {AutoDJTransitionEditorModel::StartSecondRole, "startSecond"},
        {AutoDJTransitionEditorModel::FadeBeginKeepingEndSecondRole, "fadeBeginKeepingEndSecond"},
        {AutoDJTransitionEditorModel::IsCustomRole, "isCustom"},
        {AutoDJTransitionEditorModel::IsIgnoredRole, "isIgnored"},
        {AutoDJTransitionEditorModel::IsCurrentRole, "isCurrent"},
};

// Steps of a spin box that follow each other faster are undone together.
constexpr std::chrono::milliseconds kMergeInterval(1000);
constexpr int kNeverMerge = -1;

double positionToSecond(mixxx::audio::FramePos position, const TrackPointer& pTrack) {
    return position.value() / pTrack->getSampleRate();
}

// The estimated end of a track may lie behind its last frame. Rounding it down
// keeps a fade that ends at the end within the track that Auto DJ loads.
mixxx::audio::FramePos lastTrackPosition(const TrackPointer& pTrack) {
    return TrackAttributes(pTrack).trackEndPosition().toLowerFrameBoundary();
}

bool fitsTracks(const AutoDJTransition& transition,
        const TrackPointer& pFromTrack,
        const TrackPointer& pToTrack) {
    const mixxx::audio::FramePos toTrackEndPosition = TrackAttributes(pToTrack).trackEndPosition();
    return transition.isValid(TrackAttributes(pFromTrack).trackEndPosition(), toTrackEndPosition) &&
            AutoDJTransition::toTrackCoversFade(
                    positionToSecond(transition.startPosition, pToTrack),
                    positionToSecond(transition.fadeEndPosition, pFromTrack) -
                            positionToSecond(transition.fadeBeginPosition, pFromTrack),
                    positionToSecond(toTrackEndPosition, pToTrack));
}

// Sets the position of the given role and clamps it to the range that the
// other positions allow, after clamping those to fit the tracks.
AutoDJTransition editedTransition(const AutoDJTransition& transition,
        const TrackPointer& pFromTrack,
        const TrackPointer& pToTrack,
        int role,
        double second) {
    const double toFramesPerFromFrame = pToTrack->getSampleRate() / pFromTrack->getSampleRate();
    const double fromTrackEnd = lastTrackPosition(pFromTrack).value();
    const double latestStart = std::max(0.0,
            lastTrackPosition(pToTrack).value() -
                    AutoDJTransition::kMinimumPlaySecondsAfterFade *
                            pToTrack->getSampleRate());

    double fadeEnd = std::clamp(transition.fadeEndPosition.value(), 0.0, fromTrackEnd);
    double start = std::clamp(transition.startPosition.value(), 0.0, latestStart);
    // The to track must not end before the fade does.
    const double maxFadeLength = (latestStart - start) / toFramesPerFromFrame;
    const double earliestFadeBegin = std::max(0.0, fadeEnd - maxFadeLength);
    double fadeBegin = std::clamp(transition.fadeBeginPosition.value(), earliestFadeBegin, fadeEnd);
    switch (role) {
    case AutoDJTransitionEditorModel::FadeBeginSecondRole: {
        const double fadeLength = fadeEnd - fadeBegin;
        fadeBegin = std::clamp(second * pFromTrack->getSampleRate(),
                0.0,
                fromTrackEnd - fadeLength);
        fadeEnd = std::min(fadeBegin + fadeLength, fromTrackEnd);
        break;
    }
    case AutoDJTransitionEditorModel::FadeEndSecondRole:
    case AutoDJTransitionEditorModel::FadeLengthSecondRole: {
        const double position = second * pFromTrack->getSampleRate() +
                (role == AutoDJTransitionEditorModel::FadeLengthSecondRole ? fadeBegin : 0.0);
        fadeEnd = std::clamp(position,
                fadeBegin,
                std::min(fromTrackEnd, fadeBegin + maxFadeLength));
        break;
    }
    case AutoDJTransitionEditorModel::StartSecondRole:
        start = std::clamp(second * pToTrack->getSampleRate(),
                0.0,
                std::max(0.0, latestStart - (fadeEnd - fadeBegin) * toFramesPerFromFrame));
        break;
    case AutoDJTransitionEditorModel::FadeBeginKeepingEndSecondRole: {
        // The to track keeps playing until the same position after the fade.
        const double toTrackOffset = fadeBegin - start / toFramesPerFromFrame;
        fadeBegin = std::clamp(second * pFromTrack->getSampleRate(),
                std::max(0.0, toTrackOffset),
                fadeEnd);
        start = (fadeBegin - toTrackOffset) * toFramesPerFromFrame;
        break;
    }
    default:
        DEBUG_ASSERT(!"unexpected role");
    }
    return AutoDJTransition{transition.fromTrackId,
            transition.toTrackId,
            mixxx::audio::FramePos(fadeBegin),
            mixxx::audio::FramePos(fadeEnd),
            mixxx::audio::FramePos(start)};
}

void moveInHistory(QUndoStack* pUndoStack, void (QUndoStack::*undoOrRedo)()) {
    // The stack drops a change that can no longer be restored. Continue with
    // the next one, so that every call has an effect.
    int count;
    do {
        count = pUndoStack->count();
        (pUndoStack->*undoOrRedo)();
    } while (pUndoStack->count() < count);
}

} // namespace

/// Changes the stored transition of a pair, where none means automatic.
class AutoDJTransitionEditorModel::ChangeCommand : public QUndoCommand {
  public:
    ChangeCommand(AutoDJTransitionEditorModel* pModel,
            TrackId fromTrackId,
            TrackId toTrackId,
            const std::optional<AutoDJTransition>& before,
            const std::optional<AutoDJTransition>& after,
            int mergeId)
            : m_pModel(pModel),
              m_fromTrackId(fromTrackId),
              m_toTrackId(toTrackId),
              m_before(before),
              m_after(after),
              m_mergeId(mergeId),
              m_pushed(false) {
        m_changed.start();
    }

    void undo() override {
        setObsolete(!m_pModel->restoreTransition(m_fromTrackId, m_toTrackId, m_before));
    }

    void redo() override {
        // Pushing the command calls this, but the change is stored already.
        if (std::exchange(m_pushed, true)) {
            setObsolete(!m_pModel->restoreTransition(m_fromTrackId, m_toTrackId, m_after));
        }
    }

    int id() const override {
        return m_mergeId;
    }

    bool mergeWith(const QUndoCommand* pCommand) override {
        const auto* pNext = static_cast<const ChangeCommand*>(pCommand);
        if (pNext->m_fromTrackId != m_fromTrackId || pNext->m_toTrackId != m_toTrackId ||
                m_changed.msecsTo(pNext->m_changed) > kMergeInterval.count()) {
            return false;
        }
        m_after = pNext->m_after;
        m_changed = pNext->m_changed;
        setObsolete(m_after == m_before);
        return true;
    }

  private:
    AutoDJTransitionEditorModel* const m_pModel;
    const TrackId m_fromTrackId;
    const TrackId m_toTrackId;
    const std::optional<AutoDJTransition> m_before;
    std::optional<AutoDJTransition> m_after;
    const int m_mergeId;
    bool m_pushed;
    QElapsedTimer m_changed;
};

AutoDJTransitionEditorModel::AutoDJTransitionEditorModel(QObject* pParent,
        AutoDJProcessor* pAutoDJProcessor,
        TrackCollectionManager* pTrackCollectionManager)
        : QAbstractListModel(pParent),
          m_pAutoDJProcessor(pAutoDJProcessor),
          m_pTrackCollectionManager(pTrackCollectionManager),
          m_pTrackCollection(pTrackCollectionManager->internalCollection()),
          m_source(Source::Queue),
          m_rows(currentRows()),
          m_savingDeferred(false) {
    // Auto DJ recalculates the queue duration whenever an input of the
    // transitions changes: the queue, the transition mode or time, or a track.
    connect(m_pAutoDJProcessor,
            &AutoDJProcessor::queueDurationChanged,
            this,
            &AutoDJTransitionEditorModel::slotUpdateTransitions);
    connect(m_pAutoDJProcessor,
            &AutoDJProcessor::transitionCalculated,
            this,
            &AutoDJTransitionEditorModel::slotUpdateRows);
    connect(m_pAutoDJProcessor,
            &AutoDJProcessor::autoDJStateChanged,
            this,
            &AutoDJTransitionEditorModel::slotUpdateRows);
    // Auto DJ does not care about custom transitions while they are switched
    // off, nor about tracks outside of the queue.
    connect(m_pTrackCollection,
            &TrackCollection::autoDJTransitionChanged,
            this,
            &AutoDJTransitionEditorModel::slotUpdateTransitions);
    connect(m_pTrackCollection,
            &TrackCollection::tracksRemoved,
            this,
            &AutoDJTransitionEditorModel::slotUpdateRows);
}

AutoDJTransitionEditorModel::~AutoDJTransitionEditorModel() {
    // The stack signals that it becomes empty, when the widgets that show its
    // state may be half destroyed.
    m_undoStack.disconnect();
}

int AutoDJTransitionEditorModel::rowCount(const QModelIndex& parent) const {
    if (parent.isValid()) {
        return 0;
    }
    return static_cast<int>(m_rows.size());
}

QVariant AutoDJTransitionEditorModel::data(const QModelIndex& index, int role) const {
    if (index.row() < 0 || index.row() >= m_rows.size()) {
        return QVariant();
    }
    const Row& row = m_rows.at(index.row());
    switch (role) {
    case Qt::DisplayRole:
        return QStringLiteral("%1 → %2").arg(row.pFromTrack->getInfo(), row.pToTrack->getInfo());
    case FromTrackRole:
        return QVariant::fromValue(row.pFromTrack);
    case ToTrackRole:
        return QVariant::fromValue(row.pToTrack);
    case FadeBeginSecondRole:
    case FadeEndSecondRole:
    case FadeLengthSecondRole:
    case StartSecondRole:
    case FadeBeginKeepingEndSecondRole: {
        const std::optional<AutoDJTransition> transition = effectiveTransition(row);
        if (!transition) {
            return QVariant();
        }
        if (role == FadeBeginSecondRole || role == FadeBeginKeepingEndSecondRole) {
            return positionToSecond(transition->fadeBeginPosition, row.pFromTrack);
        }
        if (role == FadeEndSecondRole) {
            return positionToSecond(transition->fadeEndPosition, row.pFromTrack);
        }
        if (role == FadeLengthSecondRole) {
            return positionToSecond(transition->fadeEndPosition, row.pFromTrack) -
                    positionToSecond(transition->fadeBeginPosition, row.pFromTrack);
        }
        return positionToSecond(transition->startPosition, row.pToTrack);
    }
    case IsCustomRole:
        return customTransition(row).has_value();
    case IsIgnoredRole:
        return !customTransition(row) &&
                m_pTrackCollection->getAutoDJTransitionDAO()
                        .getTransition(row.pFromTrack->getId(), row.pToTrack->getId())
                        .has_value();
    case IsCurrentRole:
        return row.isCurrent;
    default:
        return QVariant();
    }
}

bool AutoDJTransitionEditorModel::setData(
        const QModelIndex& index, const QVariant& value, int role) {
    if (index.row() < 0 || index.row() >= m_rows.size() ||
            (role != FadeBeginSecondRole && role != FadeEndSecondRole &&
                    role != FadeLengthSecondRole && role != StartSecondRole &&
                    role != FadeBeginKeepingEndSecondRole)) {
        return false;
    }
    bool ok = false;
    const double second = value.toDouble(&ok);
    if (!ok || !util_isfinite(second)) {
        return false;
    }
    const Row& row = m_rows.at(index.row());
    if (!row.pFromTrack->getId().isValid() || !row.pToTrack->getId().isValid()) {
        return false;
    }
    const std::optional<AutoDJTransition> transition = effectiveTransition(row);
    if (!transition) {
        return false;
    }
    const AutoDJTransition edited =
            editedTransition(*transition, row.pFromTrack, row.pToTrack, role, second);
    if (m_savingDeferred) {
        m_unsavedTransition = edited;
        emit dataChanged(this->index(0), this->index(rowCount() - 1));
        return true;
    }
    return changeTransition(edited.fromTrackId, edited.toTrackId, edited, role);
}

QHash<int, QByteArray> AutoDJTransitionEditorModel::roleNames() const {
    return kRoleNames;
}

void AutoDJTransitionEditorModel::setSource(Source source) {
    m_source = source;
    slotUpdateRows();
}

void AutoDJTransitionEditorModel::deferSaving() {
    m_savingDeferred = true;
}

bool AutoDJTransitionEditorModel::submit() {
    m_savingDeferred = false;
    const std::optional<AutoDJTransition> transition =
            std::exchange(m_unsavedTransition, std::nullopt);
    return !transition ||
            changeTransition(transition->fromTrackId,
                    transition->toTrackId,
                    transition,
                    kNeverMerge);
}

void AutoDJTransitionEditorModel::revert() {
    m_savingDeferred = false;
    if (std::exchange(m_unsavedTransition, std::nullopt)) {
        slotUpdateTransitions();
    }
}

bool AutoDJTransitionEditorModel::resetToAutomatic(int row) {
    if (row < 0 || row >= m_rows.size()) {
        return false;
    }
    return changeTransition(m_rows.at(row).pFromTrack->getId(),
            m_rows.at(row).pToTrack->getId(),
            std::nullopt,
            kNeverMerge);
}

void AutoDJTransitionEditorModel::undo() {
    if (!m_savingDeferred) {
        moveInHistory(&m_undoStack, &QUndoStack::undo);
    }
}

void AutoDJTransitionEditorModel::redo() {
    if (!m_savingDeferred) {
        moveInHistory(&m_undoStack, &QUndoStack::redo);
    }
}

void AutoDJTransitionEditorModel::slotUpdateRows() {
    const QList<Row> rows = currentRows();
    // Only replace the rows between the unchanged ones at both ends, so that
    // views keep their selection on the rows that stay.
    qsizetype unchangedFront = 0;
    while (unchangedFront < rows.size() && unchangedFront < m_rows.size() &&
            rows.at(unchangedFront) == m_rows.at(unchangedFront)) {
        unchangedFront++;
    }
    qsizetype unchangedBack = 0;
    while (unchangedBack < rows.size() - unchangedFront &&
            unchangedBack < m_rows.size() - unchangedFront &&
            rows.at(rows.size() - 1 - unchangedBack) ==
                    m_rows.at(m_rows.size() - 1 - unchangedBack)) {
        unchangedBack++;
    }
    const qsizetype removedCount = m_rows.size() - unchangedFront - unchangedBack;
    if (removedCount > 0) {
        beginRemoveRows(QModelIndex(),
                static_cast<int>(unchangedFront),
                static_cast<int>(unchangedFront + removedCount - 1));
        m_rows.remove(unchangedFront, removedCount);
        endRemoveRows();
    }
    const qsizetype insertedCount = rows.size() - unchangedFront - unchangedBack;
    if (insertedCount > 0) {
        beginInsertRows(QModelIndex(),
                static_cast<int>(unchangedFront),
                static_cast<int>(unchangedFront + insertedCount - 1));
        for (qsizetype i = 0; i < insertedCount; i++) {
            m_rows.insert(unchangedFront + i, rows.at(unchangedFront + i));
        }
        endInsertRows();
    }
}

void AutoDJTransitionEditorModel::slotUpdateTransitions() {
    slotUpdateRows();
    if (!m_rows.isEmpty()) {
        emit dataChanged(index(0), index(rowCount() - 1));
    }
}

QList<AutoDJTransitionEditorModel::Row> AutoDJTransitionEditorModel::currentRows() const {
    return m_source == Source::Queue ? queueRows() : savedRows();
}

QList<AutoDJTransitionEditorModel::Row> AutoDJTransitionEditorModel::queueRows() const {
    // The tracks in the order that Auto DJ plays them. The track on the to
    // deck usually waits at the top of the queue.
    TrackPointerList tracks;
    const auto [pFromTrack, pToTrack] = m_pAutoDJProcessor->getCurrentTransitionTracks();
    if (pFromTrack) {
        tracks << pFromTrack << pToTrack;
    }
    PlaylistTableModel* pQueue = m_pAutoDJProcessor->getTableModel();
    for (int i = 0; i < pQueue->rowCount(); i++) {
        TrackPointer pTrack = pQueue->getTrack(pQueue->index(i, 0));
        if (pTrack && !(i == 0 && pToTrack && pTrack->getId() == pToTrack->getId())) {
            tracks << pTrack;
        }
    }
    QList<Row> rows;
    for (qsizetype i = 1; i < tracks.size(); i++) {
        rows.append(Row{tracks.at(i - 1), tracks.at(i), i == 1 && pFromTrack != nullptr});
    }
    return rows;
}

QList<AutoDJTransitionEditorModel::Row> AutoDJTransitionEditorModel::savedRows() const {
    QList<Row> rows;
    const QList<AutoDJTransition> transitions =
            m_pTrackCollection->getAutoDJTransitionDAO().getTransitions();
    for (const auto& transition : transitions) {
        TrackPointer pFromTrack = m_pTrackCollectionManager->getTrackById(transition.fromTrackId);
        TrackPointer pToTrack = m_pTrackCollectionManager->getTrackById(transition.toTrackId);
        if (pFromTrack && pToTrack) {
            rows.append(Row{pFromTrack, pToTrack, false});
        }
    }
    const mixxx::StringCollator collator;
    std::stable_sort(rows.begin(),
            rows.end(),
            [&collator](const Row& lhs, const Row& rhs) {
                const int fromTrackOrder = collator.compare(
                        lhs.pFromTrack->getInfo(), rhs.pFromTrack->getInfo());
                return fromTrackOrder < 0 ||
                        (fromTrackOrder == 0 &&
                                collator.compare(lhs.pToTrack->getInfo(),
                                        rhs.pToTrack->getInfo()) < 0);
            });
    return rows;
}

std::optional<AutoDJTransition> AutoDJTransitionEditorModel::customTransition(
        const Row& row) const {
    if (!row.pFromTrack->getId().isValid() || !row.pToTrack->getId().isValid() ||
            !row.pFromTrack->getSampleRate().isValid() ||
            !row.pToTrack->getSampleRate().isValid()) {
        return std::nullopt;
    }
    if (m_unsavedTransition && m_unsavedTransition->fromTrackId == row.pFromTrack->getId() &&
            m_unsavedTransition->toTrackId == row.pToTrack->getId()) {
        return m_unsavedTransition;
    }
    const std::optional<AutoDJTransition> transition =
            m_pTrackCollection->getAutoDJTransitionDAO().getTransition(
                    row.pFromTrack->getId(), row.pToTrack->getId());
    if (!transition || !fitsTracks(*transition, row.pFromTrack, row.pToTrack)) {
        return std::nullopt;
    }
    return transition;
}

std::optional<AutoDJTransition> AutoDJTransitionEditorModel::effectiveTransition(
        const Row& row) const {
    const std::optional<AutoDJTransition> transition = customTransition(row);
    if (transition) {
        return transition;
    }
    return m_pAutoDJProcessor->calculateAutomaticTransition(row.pFromTrack, row.pToTrack);
}

bool AutoDJTransitionEditorModel::changeTransition(TrackId fromTrackId,
        TrackId toTrackId,
        const std::optional<AutoDJTransition>& transition,
        int mergeId) {
    const std::optional<AutoDJTransition> before =
            m_pTrackCollection->getAutoDJTransitionDAO().getTransition(fromTrackId, toTrackId);
    if (transition == before) {
        return true;
    }
    if (!storeTransition(fromTrackId, toTrackId, transition)) {
        return false;
    }
    m_undoStack.push(new ChangeCommand(
            this, fromTrackId, toTrackId, before, transition, mergeId));
    return true;
}

bool AutoDJTransitionEditorModel::storeTransition(TrackId fromTrackId,
        TrackId toTrackId,
        const std::optional<AutoDJTransition>& transition) {
    // The track collection notifies about the change, see slotUpdateTransitions().
    return transition
            ? m_pTrackCollection->saveAutoDJTransition(*transition)
            : m_pTrackCollection->deleteAutoDJTransition(fromTrackId, toTrackId);
}

bool AutoDJTransitionEditorModel::restoreTransition(TrackId fromTrackId,
        TrackId toTrackId,
        const std::optional<AutoDJTransition>& transition) {
    // A track may have been purged since the change.
    TrackPointer pFromTrack = m_pTrackCollectionManager->getTrackById(fromTrackId);
    TrackPointer pToTrack = m_pTrackCollectionManager->getTrackById(toTrackId);
    if (!pFromTrack || !pToTrack || !storeTransition(fromTrackId, toTrackId, transition)) {
        return false;
    }
    emit transitionRestored(pFromTrack, pToTrack);
    return true;
}
