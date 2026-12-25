#include "widget/timespinbox.h"

#include <QKeyEvent>
#include <QRegularExpression>
#include <cmath>
#include <optional>

#include "moc_timespinbox.cpp"

namespace {

constexpr double kCentisecondsPerSecond = 100;

const QRegularExpression kTimeRegex(QStringLiteral("^(?:(\\d+):)?(\\d*\\.?\\d*)$"));

std::optional<double> parseSeconds(const QString& text) {
    const QRegularExpressionMatch match = kTimeRegex.match(text.trimmed());
    if (!match.hasMatch()) {
        return std::nullopt;
    }
    bool ok = false;
    const double seconds = match.captured(2).toDouble(&ok);
    if (!ok) {
        return std::nullopt;
    }
    // Like the value that the text shows.
    return std::round((match.captured(1).toDouble() * 60 + seconds) * kCentisecondsPerSecond) /
            kCentisecondsPerSecond;
}

} // namespace

TimeSpinBox::TimeSpinBox(QWidget* pParent)
        : QDoubleSpinBox(pParent) {
    setDecimals(2);
    setSingleStep(0.1);
}

QString TimeSpinBox::textFromValue(double value) const {
    // Round instead of truncating like mixxx::Duration::formatTime(), so that
    // the text shows the value of the spin box.
    const qint64 centiseconds = qRound64(value * kCentisecondsPerSecond);
    return QStringLiteral("%1:%2.%3")
            .arg(centiseconds / 6000)
            .arg(centiseconds / 100 % 60, 2, 10, QChar('0'))
            .arg(centiseconds % 100, 2, 10, QChar('0'));
}

double TimeSpinBox::valueFromText(const QString& text) const {
    return parseSeconds(text).value_or(value());
}

QValidator::State TimeSpinBox::validate(QString& input, int&) const {
    if (parseSeconds(input)) {
        return QValidator::Acceptable;
    }
    return kTimeRegex.match(input.trimmed()).hasMatch() ? QValidator::Intermediate
                                                        : QValidator::Invalid;
}

bool TimeSpinBox::event(QEvent* pEvent) {
    if (pEvent->type() == QEvent::ShortcutOverride) {
        const auto* pKeyEvent = static_cast<QKeyEvent*>(pEvent);
        const QString typedText = pKeyEvent->text();
        // A time has no letters, leave them to the shortcuts of the window.
        const bool isLetter = !pKeyEvent->modifiers().testFlag(Qt::ControlModifier) &&
                !typedText.isEmpty() && typedText.at(0).isLetter();
        // The same applies to undo and redo, unless there is typed text to undo.
        const bool isUndoOrRedo = pKeyEvent->matches(QKeySequence::Undo) ||
                pKeyEvent->matches(QKeySequence::Redo);
        if (isLetter || (isUndoOrRedo && text() == textFromValue(value()))) {
            pEvent->ignore();
            return true;
        }
    }
    return QDoubleSpinBox::event(pEvent);
}
