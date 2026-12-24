#include "terminalsettings.h"

#include <QFontDatabase>
#include <QLoggingCategory>

#include <algorithm>

using namespace Qt::StringLiterals;

Q_LOGGING_CATEGORY(lcTerminalSettings, "nexus.terminal.settings")

namespace
{

QString systemFamily()
{
    return QFontDatabase::systemFont(QFontDatabase::FixedFont).family();
}

} // namespace

TerminalSettings::TerminalSettings(QObject *parent)
    : QObject(parent)
    , m_file(u"nexus-os"_s, u"NexusTerminal"_s)
    , m_fontSize(readNumber(u"fontSize"_s, 14, MinimumFontSize, MaximumFontSize))
    , m_fontFamily(m_file.value(u"fontFamily"_s).toString())
    , m_scrollbackLines(readNumber(u"scrollbackLines"_s, 10000, 0, MaximumScrollback))
    , m_cursorShape(CursorShape(readNumber(u"cursorShape"_s, Block, Block, Bar)))
{
    if (m_fontFamily.isEmpty() || !QFontDatabase::isFixedPitch(m_fontFamily)) {
        if (!m_fontFamily.isEmpty()) {
            qCWarning(lcTerminalSettings) << m_fontFamily << "is not an installed monospace font";
        }
        m_fontFamily = systemFamily();
    }
}

int TerminalSettings::readNumber(const QString &key, int fallback, int minimum, int maximum) const
{
    bool ok = false;
    const int value = m_file.value(key, fallback).toInt(&ok);
    if (!ok || value < minimum || value > maximum) {
        qCWarning(lcTerminalSettings) << "Ignoring" << key << "with value" << m_file.value(key).toString();
        return fallback;
    }
    return value;
}

void TerminalSettings::store(const QString &key, const QVariant &value)
{
    m_file.setValue(key, value);
    m_file.sync();
    if (m_file.status() != QSettings::NoError) {
        qCWarning(lcTerminalSettings) << "Cannot save" << key << "to" << m_file.fileName();
    }
}

void TerminalSettings::setFontSize(int size)
{
    size = std::clamp(size, MinimumFontSize, MaximumFontSize);
    if (m_fontSize != size) {
        m_fontSize = size;
        store(u"fontSize"_s, size);
        Q_EMIT fontSizeChanged();
    }
}

void TerminalSettings::setFontFamily(const QString &family)
{
    if (m_fontFamily != family && QFontDatabase::isFixedPitch(family)) {
        m_fontFamily = family;
        store(u"fontFamily"_s, family);
        Q_EMIT fontFamilyChanged();
    }
}

void TerminalSettings::setScrollbackLines(int lines)
{
    lines = std::clamp(lines, 0, MaximumScrollback);
    if (m_scrollbackLines != lines) {
        m_scrollbackLines = lines;
        store(u"scrollbackLines"_s, lines);
        Q_EMIT scrollbackLinesChanged();
    }
}

void TerminalSettings::setCursorShape(CursorShape shape)
{
    if (m_cursorShape != shape && shape >= Block && shape <= Bar) {
        m_cursorShape = shape;
        store(u"cursorShape"_s, int(shape));
        Q_EMIT cursorShapeChanged();
    }
}

QStringList TerminalSettings::monospaceFamilies() const
{
    QStringList families = QFontDatabase::families();
    const QString system = systemFamily();
    if (!families.contains(system)) {
        families.prepend(system);
    }
    families.removeIf([](const QString &family) {
        return QFontDatabase::isPrivateFamily(family) || !QFontDatabase::isFixedPitch(family);
    });
    return families;
}
