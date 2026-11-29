#include "widget/timespinbox.h"

#include <gtest/gtest.h>

#include <QTest>

class TimeSpinBoxTest : public ::testing::Test {
  protected:
    TimeSpinBoxTest() {
        spinBox.setRange(0, 600);
        spinBox.setKeyboardTracking(false);
    }

    QValidator::State validate(QString input) const {
        int pos = 0;
        return spinBox.validate(input, pos);
    }

    void type(const QString& text) {
        spinBox.selectAll();
        QTest::keyClicks(&spinBox, text);
        QTest::keyClick(&spinBox, Qt::Key_Return);
    }

    TimeSpinBox spinBox;
};

TEST_F(TimeSpinBoxTest, TextFromValue) {
    EXPECT_EQ(QStringLiteral("0:00.00"), spinBox.textFromValue(0));
    EXPECT_EQ(QStringLiteral("1:05.50"), spinBox.textFromValue(65.5));
    EXPECT_EQ(QStringLiteral("62:05.00"), spinBox.textFromValue(3725));
    // Rounded, unlike mixxx::Duration::formatTime().
    EXPECT_EQ(QStringLiteral("6:16.11"), spinBox.textFromValue(376.11));
    EXPECT_EQ(QStringLiteral("1:00.00"), spinBox.textFromValue(59.999));
}

TEST_F(TimeSpinBoxTest, ValueFromText) {
    EXPECT_DOUBLE_EQ(65.5, spinBox.valueFromText(QStringLiteral("1:05.50")));
    EXPECT_DOUBLE_EQ(65.5, spinBox.valueFromText(QStringLiteral("65.5")));
    EXPECT_DOUBLE_EQ(65, spinBox.valueFromText(QStringLiteral("1:05")));
    EXPECT_DOUBLE_EQ(90, spinBox.valueFromText(QStringLiteral("1:30.")));
    EXPECT_DOUBLE_EQ(0.5, spinBox.valueFromText(QStringLiteral(".5")));
    EXPECT_DOUBLE_EQ(135, spinBox.valueFromText(QStringLiteral(" 1:75 ")));
}

TEST_F(TimeSpinBoxTest, Validate) {
    EXPECT_EQ(QValidator::Acceptable, validate(QStringLiteral("1:05.50")));
    EXPECT_EQ(QValidator::Acceptable, validate(QStringLiteral("42")));
    EXPECT_EQ(QValidator::Intermediate, validate(QString()));
    EXPECT_EQ(QValidator::Intermediate, validate(QStringLiteral("1:")));
    EXPECT_EQ(QValidator::Intermediate, validate(QStringLiteral("1:.")));
    EXPECT_EQ(QValidator::Invalid, validate(QStringLiteral("1:2:3")));
    EXPECT_EQ(QValidator::Invalid, validate(QStringLiteral("-1")));
    EXPECT_EQ(QValidator::Invalid, validate(QStringLiteral("1,5")));
    EXPECT_EQ(QValidator::Invalid, validate(QStringLiteral("abc")));
}

TEST_F(TimeSpinBoxTest, Typing) {
    type(QStringLiteral("2:03.456"));
    EXPECT_DOUBLE_EQ(123.46, spinBox.value());
    EXPECT_EQ(QStringLiteral("2:03.46"), spinBox.text());

    type(QStringLiteral("75"));
    EXPECT_DOUBLE_EQ(75, spinBox.value());
    EXPECT_EQ(QStringLiteral("1:15.00"), spinBox.text());

    // Beyond the maximum
    type(QStringLiteral("20:00"));
    EXPECT_DOUBLE_EQ(600, spinBox.value());
}

TEST_F(TimeSpinBoxTest, IncompleteTextKeepsValue) {
    spinBox.setValue(75);
    type(QStringLiteral("2:"));
    EXPECT_DOUBLE_EQ(75, spinBox.value());
    EXPECT_EQ(QStringLiteral("1:15.00"), spinBox.text());
}
