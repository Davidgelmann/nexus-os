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
    // QVariant::toBool() would read any other text as true.
    const QString storedMotion = m_settings.value(reducedMotionKey(), false).toString();
    if (storedMotion == "true"_L1 || storedMotion == "1"_L1) {
        m_reducedMotion = true;
    } else if (storedMotion != "false"_L1 && storedMotion != "0"_L1) {
        qCWarning(lcAppearance) << "Ignoring unknown reduced motion value" << storedMotion;
    }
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

void AppearanceSettings::store(const QString &key, const QVariant &value)
{
    m_settings.setValue(key, value);
    m_settings.sync();
    if (m_settings.status() != QSettings::NoError) {
        qCWarning(lcAppearance) << "Cannot save" << key << "to" << m_settings.fileName();
    }
}
