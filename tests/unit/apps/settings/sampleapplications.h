#pragma once

#include <QDir>
#include <QFile>
#include <QStandardPaths>

/// Installs small applications in the test's own home folder.
inline void installApplication(const QString &id, const QString &name, const QString &icon, const QString &types,
                               const QString &categories = {})
{
    const QString folder =
        QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/applications");
    QDir().mkpath(folder);
    QFile file(folder + u'/' + id + QStringLiteral(".desktop"));
    if (file.open(QIODevice::WriteOnly)) {
        file.write(QStringLiteral("[Desktop Entry]\nType=Application\nName=%1\nIcon=%2\nExec=true %U\n"
                                  "MimeType=%3\nCategories=%4\n")
                       .arg(name, icon, types, categories)
                       .toUtf8());
    }
}

inline void installSampleApplications()
{
    // KService knows only the applications that the desktop's menu includes.
    const QString menus =
        QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/menus");
    QDir().mkpath(menus);
    QFile menu(menus + QStringLiteral("/applications.menu"));
    if (menu.open(QIODevice::WriteOnly)) {
        menu.write("<!DOCTYPE Menu PUBLIC \"-//freedesktop//DTD Menu 1.0//EN\" "
                   "\"http://www.freedesktop.org/standards/menu-spec/1.0/menu.dtd\">\n"
                   "<Menu><Name>Applications</Name><DefaultAppDirs/><Include><All/></Include></Menu>\n");
    }
    installApplication(QStringLiteral("firefox"), QStringLiteral("Firefox"), QStringLiteral("internet-web-browser"),
                       QStringLiteral("x-scheme-handler/http;x-scheme-handler/https;text/html;"));
    installApplication(QStringLiteral("falkon"), QStringLiteral("Falkon"), QStringLiteral("applications-internet"),
                       QStringLiteral("x-scheme-handler/http;x-scheme-handler/https;"));
    installApplication(QStringLiteral("dolphin"), QStringLiteral("Files"), QStringLiteral("system-file-manager"),
                       QStringLiteral("inode/directory;"));
    installApplication(QStringLiteral("konsole"), QStringLiteral("Terminal"), QStringLiteral("utilities-terminal"), {},
                       QStringLiteral("System;TerminalEmulator;"));
    installApplication(QStringLiteral("kate"), QStringLiteral("Text editor"), QStringLiteral("accessories-text-editor"),
                       QStringLiteral("text/plain;"));
    installApplication(QStringLiteral("gwenview"), QStringLiteral("Pictures"), QStringLiteral("applications-graphics"),
                       QStringLiteral("image/png;image/jpeg;"));
}
