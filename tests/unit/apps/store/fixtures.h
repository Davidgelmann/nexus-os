#pragma once

#include <QDir>
#include <QFile>
#include <QImage>
#include <QPainter>
#include <QProcess>
#include <QString>

/// Puts the catalogues from fixtures/ where the store reads them.
namespace fixtures
{

/// Makes a folder with Ubuntu's catalogue and, if wanted, the one of Flathub.
inline QString catalogueFolder(const QString &home, bool withFlathub)
{
    const QString folder = home + QStringLiteral("/catalogue");
    QDir().mkpath(folder);
    QFile::copy(QStringLiteral(FIXTURES_DIR "/ubuntu.xml"), folder + QStringLiteral("/ubuntu.xml"));
    if (withFlathub) {
        QFile::copy(QStringLiteral(FIXTURES_DIR "/flathub.xml"), folder + QStringLiteral("/flathub.xml"));
    }
    return folder;
}

/// Puts Flathub's catalogue where Flatpak keeps it for a remote that a person
/// added without the administrator.
inline bool installFlathub(const QString &home)
{
    const QString flatpak = home + QStringLiteral("/data/flatpak");
    const QString folder = flatpak + QStringLiteral("/appstream/flathub/x86_64/active");
    if (!QDir().mkpath(folder)) {
        return false;
    }
    // Flatpak packs the file, and AppStream only looks for the packed one.
    QProcess gzip;
    gzip.setStandardInputFile(QStringLiteral(FIXTURES_DIR "/flathub.xml"));
    gzip.setStandardOutputFile(folder + QStringLiteral("/appstream.xml.gz"));
    gzip.start(QStringLiteral("gzip"), {QStringLiteral("-c")});
    return gzip.waitForFinished() && gzip.exitCode() == 0;
}

/// Pretended screenshot of a text editor.
inline QImage screenshot(QSize size, const QColor &ground, const QColor &accent)
{
    QImage image(size, QImage::Format_RGB32);
    image.fill(ground);
    QPainter painter(&image);
    painter.setPen(Qt::NoPen);
    painter.setBrush(accent.darker(180));
    painter.drawRect(0, 0, size.width() / 5, size.height());
    painter.setBrush(accent);
    painter.drawRect(0, 0, size.width(), size.height() / 14);
    for (int line = 0; line < 18; ++line) {
        painter.setBrush(line % 4 == 0 ? accent.lighter(130) : QColor(150, 160, 165));
        const int indent = (line % 3) * size.width() / 30;
        painter.drawRoundedRect(size.width() / 4 + indent, size.height() / 8 + line * size.height() / 22,
                                size.width() / 6 + (line * 97) % (size.width() / 3), size.height() / 60, 4, 4);
    }
    return image;
}

} // namespace fixtures
