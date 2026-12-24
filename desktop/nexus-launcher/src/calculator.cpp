#include "calculator.h"

#include <cmath>

namespace
{

constexpr qsizetype MaximumLength = 200;
constexpr int MaximumDepth = 40;

/// A recursive descent parser. Every function reads one part and moves on, or
/// sets `failed`.
class Parser
{
public:
    Parser(QStringView text, QChar decimalPoint)
        : m_text(text)
        , m_decimalPoint(decimalPoint)
    {
    }

    std::optional<double> run()
    {
        const Operand result = sum();
        skipSpace();
        if (m_failed || m_position != m_text.size() || !m_calculated || !std::isfinite(result.value)) {
            return std::nullopt;
        }
        return result.value;
    }

private:
    struct Operand {
        double value = 0;
        bool percent = false;
    };

    void skipSpace()
    {
        while (m_position < m_text.size() && m_text[m_position].isSpace()) {
            ++m_position;
        }
    }

    bool take(QStringView symbols)
    {
        skipSpace();
        if (m_position < m_text.size() && symbols.contains(m_text[m_position])) {
            ++m_position;
            return true;
        }
        return false;
    }

    Operand fail()
    {
        m_failed = true;
        return {};
    }

    Operand sum()
    {
        Operand left = product();
        while (!m_failed) {
            const bool add = take(u"+");
            if (!add && !take(u"-\u2212")) {
                break;
            }
            const Operand right = product();
            // As on a pocket calculator, 200 + 10% is 220.
            const double amount = right.percent ? left.value * right.value : right.value;
            left = {.value = add ? left.value + amount : left.value - amount};
            m_calculated = true;
        }
        return left;
    }

    Operand product()
    {
        Operand left = signedValue();
        while (!m_failed) {
            const bool multiply = take(u"*\u00d7x");
            if (!multiply && !take(u"/\u00f7")) {
                break;
            }
            const Operand right = signedValue();
            left = {.value = multiply ? left.value * right.value : left.value / right.value};
            m_calculated = true;
        }
        return left;
    }

    Operand signedValue()
    {
        if (++m_depth > MaximumDepth) {
            return fail();
        }
        Operand result;
        if (take(u"-\u2212")) {
            result = signedValue();
            result.value = -result.value;
        } else if (take(u"+")) {
            result = signedValue();
        } else {
            result = power();
        }
        --m_depth;
        return result;
    }

    Operand power()
    {
        const Operand base = percentage();
        if (m_failed || !take(u"^")) {
            return base;
        }
        const Operand exponent = signedValue();
        m_calculated = true;
        return {.value = std::pow(base.value, exponent.value)};
    }

    Operand percentage()
    {
        Operand result = primary();
        if (!m_failed && take(u"%")) {
            m_calculated = true;
            result = {.value = result.value / 100, .percent = true};
        }
        return result;
    }

    Operand primary()
    {
        if (!take(u"(")) {
            return number();
        }
        const Operand result = sum();
        if (m_failed || !take(u")")) {
            return fail();
        }
        return {.value = result.value};
    }

    Operand number()
    {
        skipSpace();
        QByteArray digits;
        bool hasPoint = false;
        bool hasDigit = false;
        for (; m_position < m_text.size(); ++m_position) {
            const QChar character = m_text[m_position];
            if (character >= u'0' && character <= u'9') {
                digits += char(character.unicode());
                hasDigit = true;
            } else if (!hasPoint && (character == u'.' || character == m_decimalPoint)) {
                digits += '.';
                hasPoint = true;
            } else {
                break;
            }
        }
        return hasDigit ? Operand{.value = digits.toDouble()} : fail();
    }

    QStringView m_text;
    QChar m_decimalPoint;
    qsizetype m_position = 0;
    int m_depth = 0;
    bool m_failed = false;
    bool m_calculated = false;
};

} // namespace

std::optional<double> nexus::calculate(QStringView expression, QChar decimalPoint)
{
    if (expression.size() > MaximumLength) {
        return std::nullopt;
    }
    return Parser(expression, decimalPoint).run();
}

QString nexus::formatNumber(double value, QChar decimalPoint)
{
    constexpr double largestExact = 1e15;
    if (value == 0) {
        return QStringLiteral("0"); // Never "-0".
    }
    if (std::abs(value) < largestExact && std::trunc(value) == value) {
        return QString::number(value, 'f', 0);
    }
    return QString::number(value, 'g', 12).replace(u'.', decimalPoint);
}
