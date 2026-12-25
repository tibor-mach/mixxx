#pragma once

#include <QDoubleSpinBox>

/// Edits a time in seconds, shown as m:ss.cc. It also accepts plain seconds
/// and omitted minutes or fractions.
class TimeSpinBox : public QDoubleSpinBox {
    Q_OBJECT
  public:
    explicit TimeSpinBox(QWidget* pParent = nullptr);

    QString textFromValue(double value) const override;
    double valueFromText(const QString& text) const override;
    QValidator::State validate(QString& input, int& pos) const override;

  protected:
    bool event(QEvent* pEvent) override;
};
