#include "calculator.h"

#include <QTest>

using nexus::calculate;
using nexus::formatNumber;

class TestCalculator : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void calculates_data()
    {
        QTest::addColumn<QString>("expression");
        QTest::addColumn<QString>("result");
        QTest::newRow("sum") << "2+3" << "5";
        QTest::newRow("order") << "2 + 3 * 4" << "14";
        QTest::newRow("left to right") << "10 - 4 - 3" << "3";
        QTest::newRow("brackets") << "(2+3)*(4-1)" << "15";
        QTest::newRow("decimals") << "0.1 + 0.2" << "0,3";
        QTest::newRow("comma") << "1,5 * 2,25" << "3,375";
        QTest::newRow("point is always read") << "1.5 * 2" << "3";
        QTest::newRow("sign") << "-4 * -2" << "8";
        QTest::newRow("power binds tighter than the sign") << "-2^2" << "-4";
        QTest::newRow("power from the right") << "2^3^2" << "512";
        QTest::newRow("percent of a sum") << "200 + 10%" << "220";
        QTest::newRow("percent as a factor") << "15% * 80" << "12";
        QTest::newRow("typographic signs") << QStringLiteral("6 \u00f7 2 \u00d7 3 \u2212 1") << "8";
        QTest::newRow("large") << "123456789 * 1000" << "123456789000";
        QTest::newRow("no negative zero") << "0 * -1" << "0";
    }

    void calculates()
    {
        QFETCH(QString, expression);
        QFETCH(QString, result);
        const auto value = calculate(expression, u',');
        QVERIFY(value.has_value());
        QCOMPARE(formatNumber(value.value_or(0), u','), result);
    }

    void refusesOtherText_data()
    {
        QTest::addColumn<QString>("expression");
        for (const char *text : {"", "42", "-5", "(7)", "firefox", "2+", "2 3", "(1+2", "1+2)", "1/0", "0/0", "1..2+1",
                                 "9^9999", "Math.exp(1)", "1+alert(1)", ".+.", "10 % 3", "++"}) {
            QTest::newRow(text) << text;
        }
    }

    void refusesOtherText()
    {
        QFETCH(QString, expression);
        QVERIFY(!calculate(expression).has_value());
    }

    void refusesExtremeInput()
    {
        QVERIFY(!calculate(QString(100, u'(') + "1+1" + QString(100, u')')).has_value());
        QVERIFY(!calculate("1+" + QString(150, u'-') + "1").has_value());
        QVERIFY(!calculate(QString("1+").repeated(5000) + "1").has_value());
    }
};

QTEST_GUILESS_MAIN(TestCalculator)
#include "tst_calculator.moc"
