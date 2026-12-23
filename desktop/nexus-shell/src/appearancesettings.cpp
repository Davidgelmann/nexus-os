#include "appearancesettings.h"

#include <QLoggingCategory>
#include <QMetaEnum>

using namespace Qt::StringLiterals;

Q_LOGGING_CATEGORY(lcAppearance, "nexus.shell.appearance")

namespace
{

QString colorModeKey()
{
    return QStringLiteral("appearance/colorMode");
}

QString reducedMotionKey()
{
    return QStringLiteral("appearance/reducedMotion");
}

QString reducedTransparencyKey()
{
    return QStringLiteral("appearance/reducedTransparency");
}

} // namespace

AppearanceSettings::AppearanceSettings(QObject *parent)
    : QObject(parent)
{
    const QString storedMode = m_settings.value(colorModeKey()).toString();
    if (!storedMode.isEmpty()) {
        bool ok = false;
        const int value = QMetaEnum::fromType<ColorMode>().keyToValue(storedMode.toLatin1().constData(), &ok);
        if (ok) {
            m_colorMode = static_cast<ColorMode>(value);
        } else {
            qCWarning(lcAppearance) << "Ignoring unknown colour mode" << storedMode;
        }
    }
    m_reducedMotion = storedFlag(reducedMotionKey());
    m_reducedTransparency = storedFlag(reducedTransparencyKey());
}

/// Reads a switch that is off by default. QVariant::toBool() would read any
/// unknown text as true.
bool AppearanceSettings::storedFlag(const QString &key) const
{
    const QString stored = m_settings.value(key, false).toString();
    if (stored == "true"_L1 || stored == "1"_L1) {
        return true;
    }
    if (stored != "false"_L1 && stored != "0"_L1) {
        qCWarning(lcAppearance) << "Ignoring unknown value of" << key << stored;
    }
    return false;
}

void AppearanceSettings::setColorMode(ColorMode mode)
{
    const char *name = QMetaEnum::fromType<ColorMode>().valueToKey(static_cast<int>(mode));
    if (name == nullptr) {
        qCWarning(lcAppearance) << "Rejecting invalid colour mode" << static_cast<int>(mode);
        return;
    }
    if (m_colorMode == mode) {
        return;
    }
    m_colorMode = mode;
    store(colorModeKey(), QString::fromLatin1(name));
    Q_EMIT colorModeChanged();
}

void AppearanceSettings::setReducedMotion(bool reduced)
{
    if (m_reducedMotion == reduced) {
        return;
    }
    m_reducedMotion = reduced;
    store(reducedMotionKey(), reduced);
    Q_EMIT reducedMotionChanged();
}

void AppearanceSettings::setReducedTransparency(bool reduced)
{
    if (m_reducedTransparency == reduced) {
        return;
    }
    m_reducedTransparency = reduced;
    store(reducedTransparencyKey(), reduced);
    Q_EMIT reducedTransparencyChanged();
}

void AppearanceSettings::store(const QString &key, const QVariant &value)
{
    m_settings.setValue(key, value);
    m_settings.sync();
    if (m_settings.status() != QSettings::NoError) {
        qCWarning(lcAppearance) << "Cannot save" << key << "to" << m_settings.fileName();
    }
}
