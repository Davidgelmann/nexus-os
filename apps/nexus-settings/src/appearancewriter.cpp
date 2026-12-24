#include "appearancewriter.h"

#include <QDir>
#include <QLoggingCategory>
#include <QSettings>
#include <QStandardPaths>

#include <array>
#include <utility>

using namespace Qt::StringLiterals;

Q_LOGGING_CATEGORY(lcAppearance, "nexus.settings.appearance")

AppearanceWriter::AppearanceWriter(QObject *parent)
    : AppearanceWriter(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/nexus-os"_L1, parent)
{
}

AppearanceWriter::AppearanceWriter(QString directory, QObject *parent)
    : QObject(parent)
    , m_directory(std::move(directory))
{
}

bool AppearanceWriter::setColorMode(int mode)
{
    constexpr std::array names{"System"_L1, "Light"_L1, "Dark"_L1};
    if (mode < 0 || mode >= int(names.size())) {
        qCWarning(lcAppearance) << "Rejecting invalid colour mode" << mode;
        return false;
    }
    return store(u"appearance/colorMode"_s, QString(names.at(size_t(mode))));
}

bool AppearanceWriter::setReducedMotion(bool reduced)
{
    return store(u"appearance/reducedMotion"_s, reduced);
}

bool AppearanceWriter::setReducedTransparency(bool reduced)
{
    return store(u"appearance/reducedTransparency"_s, reduced);
}

bool AppearanceWriter::store(const QString &key, const QVariant &value)
{
    QDir().mkpath(m_directory);
    // Opened for each change, because the shell writes the same file.
    QSettings settings(m_directory + "/nexus-shell.conf"_L1, QSettings::IniFormat);
    settings.setValue(key, value);
    settings.sync();
    if (settings.status() != QSettings::NoError) {
        qCWarning(lcAppearance) << "Cannot save" << key << "to" << settings.fileName();
        Q_EMIT failed(tr("The setting could not be saved. Check that %1 can be written.").arg(settings.fileName()));
        return false;
    }
    return true;
}
