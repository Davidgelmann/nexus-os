#include "appearancefile.h"

#include <QLoggingCategory>
#include <QSettings>
#include <QStandardPaths>

#include <utility>

using namespace Qt::StringLiterals;

Q_LOGGING_CATEGORY(lcAppearance, "nexus.welcome.appearance")

AppearanceFile::AppearanceFile()
    : AppearanceFile(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) +
                     "/nexus-os/nexus-shell.conf"_L1)
{
}

AppearanceFile::AppearanceFile(QString path)
    : m_path(std::move(path))
{
}

bool AppearanceFile::setColorMode(ColorMode mode) const
{
    const auto name = [mode] {
        switch (mode) {
        case ColorMode::Light:
            return u"Light"_s;
        case ColorMode::Dark:
            return u"Dark"_s;
        case ColorMode::System:
            break;
        }
        return u"System"_s;
    };
    return store(u"appearance/colorMode"_s, name());
}

bool AppearanceFile::setReducedMotion(bool reduced) const
{
    return store(u"appearance/reducedMotion"_s, reduced);
}

bool AppearanceFile::setReducedTransparency(bool reduced) const
{
    return store(u"appearance/reducedTransparency"_s, reduced);
}

bool AppearanceFile::store(const QString &key, const QVariant &value) const
{
    QSettings settings(m_path, QSettings::IniFormat);
    settings.setValue(key, value);
    settings.sync();
    if (settings.status() != QSettings::NoError) {
        qCWarning(lcAppearance) << "Cannot save" << key << "to" << m_path;
        return false;
    }
    return true;
}
