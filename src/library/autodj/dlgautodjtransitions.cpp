#include "library/autodj/dlgautodjtransitions.h"

#include <QShortcut>
#include <QStyledItemDelegate>
#include <algorithm>

#include "library/autodj/autodjprocessor.h"
#include "library/autodj/autodjtransitioneditormodel.h"
#include "library/autodj/autodjtransitionpreview.h"
#include "library/autodj/autodjtransitiontransfer.h"
#include "library/autodj/customtransitionicon.h"
#include "library/trackcollection.h"
#include "library/trackcollectionmanager.h"
#include "moc_dlgautodjtransitions.cpp"
#include "track/track.h"

namespace {

const ConfigKey kSecondsBeforeFadeConfigKey(
        QStringLiteral("[Auto DJ]"), QStringLiteral("PreviewSecondsBeforeFade"));
const ConfigKey kSecondsAfterFadeConfigKey(
        QStringLiteral("[Auto DJ]"), QStringLiteral("PreviewSecondsAfterFade"));
constexpr double kDefaultPreviewSeconds = 5.0;

/// Marks the pairs with a custom transition, grayed out if Auto DJ ignores it.
class TransitionDelegate : public QStyledItemDelegate {
  public:
    using QStyledItemDelegate::QStyledItemDelegate;

  protected:
    void initStyleOption(QStyleOptionViewItem* pOption, const QModelIndex& index) const override {
        QStyledItemDelegate::initStyleOption(pOption, index);
        const bool isIgnored =
                index.data(AutoDJTransitionEditorModel::IsIgnoredRole).toBool();
        setCustomTransitionIcon(pOption,
                isIgnored ||
                        index.data(AutoDJTransitionEditorModel::IsCustomRole).toBool(),
                isIgnored ? pOption->palette.color(QPalette::Disabled, QPalette::Text)
                          : QColor());
    }
};

void setTime(QDoubleSpinBox* pSpinBox, double second, double maximum) {
    const QSignalBlocker blocker(pSpinBox);
    pSpinBox->setMaximum(maximum);
    // Keep what the user is typing unless the value changed.
    if (pSpinBox->textFromValue(second) != pSpinBox->textFromValue(pSpinBox->value())) {
        pSpinBox->setValue(second);
    }
}

void setupUndoButton(QPushButton* pButton, QKeySequence::StandardKey key) {
    pButton->setToolTip(DlgAutoDJTransitions::tr("Shortcut: %1")
                    .arg(QKeySequence(key).toString(QKeySequence::NativeText)));
    QObject::connect(make_parented<QShortcut>(key, pButton->window()).get(),
            &QShortcut::activated,
            pButton,
            &QPushButton::click);
}

} // namespace

DlgAutoDJTransitions::DlgAutoDJTransitions(QWidget* pParent,
        UserSettingsPointer pConfig,
        AutoDJProcessor* pAutoDJProcessor,
        TrackCollectionManager* pTrackCollectionManager,
        PlayerManagerInterface* pPlayerManager,
        const WaveformSignalColors& signalColors)
        : QDialog(pParent),
          m_pConfig(pConfig),
          m_pAutoDJProcessor(pAutoDJProcessor),
          m_pModel(make_parented<AutoDJTransitionEditorModel>(
                  this, pAutoDJProcessor, pTrackCollectionManager)),
          m_pPreview(make_parented<AutoDJTransitionPreview>(this, pPlayerManager)),
          m_headphonesEnabled(QStringLiteral("[Master]"), QStringLiteral("headEnabled")),
          m_followCurrentIndex(true) {
    setupUi(this);
    setupList();
    setupForm();
    setupTimeline(signalColors);
    setupUndo();
    setupPreview(pTrackCollectionManager->internalCollection());

    const auto pTransfer = make_parented<AutoDJTransitionTransfer>(
            this, m_pConfig, pTrackCollectionManager, m_pModel.get());
    connect(pushButtonExport,
            &QPushButton::clicked,
            pTransfer.get(),
            &AutoDJTransitionTransfer::slotExport);
    connect(pushButtonImport,
            &QPushButton::clicked,
            pTransfer.get(),
            &AutoDJTransitionTransfer::slotImport);

    connect(buttonBox, &QDialogButtonBox::rejected, this, &QDialog::reject);
    // Enter commits a time field, it must not press a button.
    buttonBox->button(QDialogButtonBox::Close)->setAutoDefault(false);

    listViewTransitions->setCurrentIndex(m_pModel->index(0));
    slotUpdateForm();
}

void DlgAutoDJTransitions::setupList() {
    // Qt moves the current index off removed rows, e.g. when the rows around
    // a fade are replaced. The form stays on the selected pair instead. This
    // must be connected before the selection model connects in setModel().
    connect(m_pModel.get(),
            &QAbstractItemModel::rowsAboutToBeRemoved,
            this,
            &DlgAutoDJTransitions::slotRowsAboutToBeRemoved);
    connect(m_pModel.get(),
            &QAbstractItemModel::rowsRemoved,
            this,
            &DlgAutoDJTransitions::slotRowsChanged);
    connect(m_pModel.get(),
            &QAbstractItemModel::rowsInserted,
            this,
            &DlgAutoDJTransitions::slotRowsChanged);
    connect(m_pModel.get(),
            &QAbstractItemModel::dataChanged,
            this,
            &DlgAutoDJTransitions::slotUpdateForm);
    listViewTransitions->setModel(m_pModel.get());
    listViewTransitions->setItemDelegate(make_parented<TransitionDelegate>(listViewTransitions));
    connect(listViewTransitions->selectionModel(),
            &QItemSelectionModel::currentChanged,
            this,
            &DlgAutoDJTransitions::slotCurrentChanged);
    comboBoxSource->addItem(tr("Auto DJ queue"),
            QVariant::fromValue(AutoDJTransitionEditorModel::Source::Queue));
    comboBoxSource->addItem(tr("All saved transitions"),
            QVariant::fromValue(AutoDJTransitionEditorModel::Source::Saved));
    connect(comboBoxSource,
            &QComboBox::currentIndexChanged,
            this,
            &DlgAutoDJTransitions::slotSourceChanged);
}

void DlgAutoDJTransitions::setupForm() {
    connect(m_pAutoDJProcessor,
            &AutoDJProcessor::autoDJStateChanged,
            this,
            &DlgAutoDJTransitions::slotUpdateForm);
    const auto connectPosition = [this](QDoubleSpinBox* pSpinBox, int role) {
        connect(pSpinBox, &QDoubleSpinBox::valueChanged, this, [this, role](double second) {
            setPosition(role, second);
        });
    };
    connectPosition(spinBoxFadeBegin, AutoDJTransitionEditorModel::FadeBeginSecondRole);
    connectPosition(spinBoxFadeLength, AutoDJTransitionEditorModel::FadeLengthSecondRole);
    connectPosition(spinBoxStart, AutoDJTransitionEditorModel::StartSecondRole);
    connect(pushButtonReset,
            &QPushButton::clicked,
            this,
            &DlgAutoDJTransitions::slotResetToAutomatic);
}

void DlgAutoDJTransitions::setupTimeline(const WaveformSignalColors& signalColors) {
    transitionTimeline->setSignalColors(signalColors);
    connect(transitionTimeline, &WAutoDJTransitionTimeline::fadeMoved, this, [this](double second) {
        setPosition(AutoDJTransitionEditorModel::FadeBeginSecondRole, second);
    });
    connect(transitionTimeline,
            &WAutoDJTransitionTimeline::fadeBeginMoved,
            this,
            [this](double second) {
                setPosition(AutoDJTransitionEditorModel::FadeBeginKeepingEndSecondRole, second);
            });
    connect(transitionTimeline,
            &WAutoDJTransitionTimeline::fadeEndMoved,
            this,
            [this](double second) {
                setPosition(AutoDJTransitionEditorModel::FadeEndSecondRole, second);
            });
    connect(transitionTimeline,
            &WAutoDJTransitionTimeline::toTrackMoved,
            this,
            [this](double second) {
                setPosition(AutoDJTransitionEditorModel::StartSecondRole, second);
            });
    // A drag would save on every mouse move, so it saves once at the end.
    connect(transitionTimeline,
            &WAutoDJTransitionTimeline::dragStarted,
            m_pModel.get(),
            &AutoDJTransitionEditorModel::deferSaving);
    connect(transitionTimeline,
            &WAutoDJTransitionTimeline::dragFinished,
            m_pModel.get(),
            &AutoDJTransitionEditorModel::submit);
    connect(transitionTimeline,
            &WAutoDJTransitionTimeline::dragCanceled,
            m_pModel.get(),
            &AutoDJTransitionEditorModel::revert);
}

void DlgAutoDJTransitions::setupUndo() {
    setupUndoButton(pushButtonUndo, QKeySequence::Undo);
    setupUndoButton(pushButtonRedo, QKeySequence::Redo);
    connect(pushButtonUndo, &QPushButton::clicked, this, &DlgAutoDJTransitions::slotUndo);
    connect(pushButtonRedo, &QPushButton::clicked, this, &DlgAutoDJTransitions::slotRedo);
    connect(m_pModel->undoStack(),
            &QUndoStack::canUndoChanged,
            pushButtonUndo,
            &QPushButton::setEnabled);
    connect(m_pModel->undoStack(),
            &QUndoStack::canRedoChanged,
            pushButtonRedo,
            &QPushButton::setEnabled);
    connect(m_pModel.get(),
            &AutoDJTransitionEditorModel::transitionRestored,
            this,
            &DlgAutoDJTransitions::slotTransitionRestored);
}

void DlgAutoDJTransitions::setupPreview(const TrackCollection* pTrackCollection) {
    connect(spinBoxPreviewBefore, &QDoubleSpinBox::valueChanged, this, [this](double seconds) {
        m_pPreview->setSecondsBeforeFade(seconds);
        m_pConfig->setValue(kSecondsBeforeFadeConfigKey, seconds);
    });
    connect(spinBoxPreviewAfter, &QDoubleSpinBox::valueChanged, this, [this](double seconds) {
        m_pPreview->setSecondsAfterFade(seconds);
        m_pConfig->setValue(kSecondsAfterFadeConfigKey, seconds);
    });
    spinBoxPreviewBefore->setValue(
            m_pConfig->getValue(kSecondsBeforeFadeConfigKey, kDefaultPreviewSeconds));
    spinBoxPreviewAfter->setValue(
            m_pConfig->getValue(kSecondsAfterFadeConfigKey, kDefaultPreviewSeconds));
    // The mnemonic of the button needs Alt.
    connect(make_parented<QShortcut>(Qt::Key_P, this).get(),
            &QShortcut::activated,
            pushButtonPreview,
            &QPushButton::click);
    connect(pushButtonPreview,
            &QPushButton::clicked,
            this,
            &DlgAutoDJTransitions::slotTogglePreview);
    connect(m_pPreview.get(),
            &AutoDJTransitionPreview::activeChanged,
            this,
            &DlgAutoDJTransitions::slotUpdatePreviewButton);
    connect(m_pPreview.get(),
            &AutoDJTransitionPreview::activeChanged,
            transitionTimeline,
            &WAutoDJTransitionTimeline::clearPlayPosition);
    connect(m_pPreview.get(),
            &AutoDJTransitionPreview::positionChanged,
            transitionTimeline,
            &WAutoDJTransitionTimeline::setPlayPosition);
    connect(this, &QDialog::finished, m_pPreview.get(), &AutoDJTransitionPreview::stop);
    connect(pTrackCollection,
            &TrackCollection::tracksRemoved,
            m_pPreview.get(),
            &AutoDJTransitionPreview::stop);
    m_headphonesEnabled.connectValueChanged(this, &DlgAutoDJTransitions::slotUpdatePreviewButton);
}

void DlgAutoDJTransitions::slotSourceChanged() {
    m_pModel->setSource(
            comboBoxSource->currentData().value<AutoDJTransitionEditorModel::Source>());
    if (selectedRow() < 0) {
        listViewTransitions->setCurrentIndex(m_pModel->index(0));
    }
}

void DlgAutoDJTransitions::slotCurrentChanged(const QModelIndex& current) {
    if (!m_followCurrentIndex) {
        return;
    }
    m_pFromTrack = current.data(AutoDJTransitionEditorModel::FromTrackRole).value<TrackPointer>();
    m_pToTrack = current.data(AutoDJTransitionEditorModel::ToTrackRole).value<TrackPointer>();
    slotUpdateForm();
}

void DlgAutoDJTransitions::slotRowsAboutToBeRemoved() {
    m_followCurrentIndex = false;
}

void DlgAutoDJTransitions::slotRowsChanged() {
    m_followCurrentIndex = false;
    const int row = selectedRow();
    listViewTransitions->setCurrentIndex(row < 0 ? QModelIndex() : m_pModel->index(row));
    m_followCurrentIndex = true;
    slotUpdateForm();
}

void DlgAutoDJTransitions::slotUpdateForm() {
    const QModelIndex index = m_pModel->index(selectedRow());
    const QVariant fadeBegin = index.data(AutoDJTransitionEditorModel::FadeBeginSecondRole);
    const QVariant fadeEnd = index.data(AutoDJTransitionEditorModel::FadeEndSecondRole);
    const QVariant fadeLength = index.data(AutoDJTransitionEditorModel::FadeLengthSecondRole);
    const QVariant start = index.data(AutoDJTransitionEditorModel::StartSecondRole);
    const bool editable = fadeBegin.isValid() && m_pFromTrack->getId().isValid() &&
            m_pToTrack->getId().isValid();
    const bool isCustom = index.data(AutoDJTransitionEditorModel::IsCustomRole).toBool();
    const bool isIgnored = index.data(AutoDJTransitionEditorModel::IsIgnoredRole).toBool();
    const bool startsInCenter =
            index.data(AutoDJTransitionEditorModel::StartsInCenterRole).toBool();

    labelFromTrack->setText(index.isValid() ? m_pFromTrack->getInfo() : QString());
    labelToTrack->setText(index.isValid() ? m_pToTrack->getInfo() : QString());
    const double fromTrackDuration = index.isValid() ? m_pFromTrack->getDuration() : 0.0;
    setTime(spinBoxFadeBegin, fadeBegin.toDouble(), fromTrackDuration);
    setTime(spinBoxFadeEnd, fadeEnd.toDouble(), fromTrackDuration);
    setTime(spinBoxStart, start.toDouble(), index.isValid() ? m_pToTrack->getDuration() : 0.0);
    setTime(spinBoxFadeLength, fadeLength.toDouble(), fromTrackDuration);
    spinBoxFadeBegin->setEnabled(editable);
    spinBoxFadeLength->setEnabled(editable);
    spinBoxStart->setEnabled(editable);
    pushButtonReset->setEnabled(isCustom || isIgnored);
    if (fadeBegin.isValid()) {
        const AutoDJTransition::Seconds seconds{
                fadeBegin.toDouble(), fadeEnd.toDouble(), start.toDouble()};
        transitionTimeline->setTransition(m_pFromTrack, m_pToTrack, seconds);
        m_pPreview->setTransition({m_pFromTrack, m_pToTrack, seconds, startsInCenter});
    } else {
        transitionTimeline->clearTransition();
        // A pair that is missing for a moment keeps playing.
        if (index.isValid()) {
            m_pPreview->stop();
        }
    }
    slotUpdatePreviewButton();

    QString status;
    if (editable && isIgnored) {
        status = tr(
                "The custom transition does not fit the tracks. Auto DJ "
                "uses its fade mode instead.");
    } else if (editable && isCustom) {
        status = tr("Custom transition. It uses these times in every Auto DJ fade mode.");
        if (startsInCenter) {
            status += QChar(' ') +
                    tr("The selected mode also starts the incoming track at full volume.");
        }
    } else if (editable) {
        status = tr("Automatic transition of the Auto DJ fade mode.");
    } else if (fadeBegin.isValid()) {
        status = tr("Only transitions between library tracks can be edited.");
    } else if (index.isValid()) {
        status = tr("A track is too short for Auto DJ.");
    }
    if (editable && index.data(AutoDJTransitionEditorModel::IsCurrentRole).toBool()) {
        const AutoDJProcessor::AutoDJState state = m_pAutoDJProcessor->getState();
        if (state == AutoDJProcessor::ADJ_LEFT_FADING ||
                state == AutoDJProcessor::ADJ_RIGHT_FADING) {
            status += QChar('\n') +
                    tr("Auto DJ is fading between these tracks. Changes apply the "
                       "next time they are played.");
        } else {
            status += QChar('\n') +
                    tr("Changes apply unless the playing track is past the fade "
                       "begin already.");
        }
    }
    labelStatus->setText(status);
}

void DlgAutoDJTransitions::slotResetToAutomatic() {
    const int row = selectedRow();
    if (row >= 0) {
        m_pModel->resetToAutomatic(row);
    }
    selectRowIfPairIsUnlisted(row);
}

void DlgAutoDJTransitions::slotUndo() {
    const int row = selectedRow();
    m_pModel->undo();
    selectRowIfPairIsUnlisted(row);
}

void DlgAutoDJTransitions::slotRedo() {
    const int row = selectedRow();
    m_pModel->redo();
    selectRowIfPairIsUnlisted(row);
}

void DlgAutoDJTransitions::slotTransitionRestored(
        TrackPointer pFromTrack, TrackPointer pToTrack) {
    const int row = findRow(pFromTrack, pToTrack);
    if (row >= 0) {
        listViewTransitions->setCurrentIndex(m_pModel->index(row));
    }
}

void DlgAutoDJTransitions::slotTogglePreview() {
    // The shortcut doesn't move the focus, which would commit a typed time.
    if (auto* pSpinBox = qobject_cast<QAbstractSpinBox*>(focusWidget())) {
        pSpinBox->interpretText();
    }
    if (m_pPreview->isActive()) {
        m_pPreview->stop();
    } else {
        m_pPreview->start();
    }
}

void DlgAutoDJTransitions::slotUpdatePreviewButton() {
    const bool isActive = m_pPreview->isActive();
    const bool hasTransition = m_pModel->index(selectedRow())
                                       .data(AutoDJTransitionEditorModel::FadeBeginSecondRole)
                                       .isValid();
    pushButtonPreview->setText(isActive ? tr("Stop &Preview") : tr("&Preview in Headphones"));
    pushButtonPreview->setEnabled(
            isActive || (hasTransition && m_headphonesEnabled.toBool()));
    pushButtonPreview->setToolTip(m_headphonesEnabled.toBool()
                    ? tr("Plays the transition in the headphones only. Changing it "
                         "meanwhile plays it again.") +
                            QStringLiteral("\n\n") + tr("Shortcut: P")
                    : tr("Select a headphone output in the sound hardware "
                         "preferences to preview transitions."));
}

int DlgAutoDJTransitions::findRow(
        const TrackPointer& pFromTrack, const TrackPointer& pToTrack) const {
    for (int row = 0; row < m_pModel->rowCount(); row++) {
        const QModelIndex index = m_pModel->index(row);
        if (index.data(AutoDJTransitionEditorModel::FromTrackRole).value<TrackPointer>() ==
                        pFromTrack &&
                index.data(AutoDJTransitionEditorModel::ToTrackRole).value<TrackPointer>() ==
                        pToTrack) {
            return row;
        }
    }
    return -1;
}

int DlgAutoDJTransitions::selectedRow() const {
    return findRow(m_pFromTrack, m_pToTrack);
}

// Continues with the given row, or the last one, after deleting a transition.
void DlgAutoDJTransitions::selectRowIfPairIsUnlisted(int row) {
    if (selectedRow() < 0) {
        listViewTransitions->setCurrentIndex(
                m_pModel->index(std::min(row, m_pModel->rowCount() - 1)));
    }
}

void DlgAutoDJTransitions::setPosition(int role, double second) {
    const int row = selectedRow();
    if (row >= 0) {
        m_pModel->setData(m_pModel->index(row), second, role);
    }
    // Show the clamped value, or the previous one if the edit was rejected.
    slotUpdateForm();
}
