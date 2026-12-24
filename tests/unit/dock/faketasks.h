#pragma once

#include "pinnedapps.h"

#include <KSycoca>

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QIcon>
#include <QStandardItemModel>
#include <QTemporaryDir>
#include <QTest>

#include <abstracttasksmodel.h>
#include <abstracttasksmodeliface.h>

/// Rows as TasksModel provides them, and a record of what was requested.
class FakeTasks : public QStandardItemModel, public TaskManager::AbstractTasksModelIface
{
public:
    using Tasks = TaskManager::AbstractTasksModel;

    QStandardItem *addLauncher(const QString &app) { return add(app, Tasks::IsLauncher); }
    QStandardItem *addStartup(const QString &app) { return add(app, Tasks::IsStartup); }
    QStandardItem *addWindow(const QString &app, const QString &title, QStandardItem *group = nullptr)
    {
        QStandardItem *item = add(app, Tasks::IsWindow, group);
        item->setText(title);
        item->setData(QVariantList{title}, Tasks::WinIdList);
        item->setData(true, Tasks::IsMaximizable);
        return item;
    }
    QStandardItem *addGroup(const QString &app) { return add(app, Tasks::IsGroupParent); }

    QStringList requests;

    void requestActivate(const QModelIndex &index) override { record("activate", index); }
    void requestNewInstance(const QModelIndex &index) override { record("new", index); }
    void requestOpenUrls(const QModelIndex &index, const QList<QUrl> &urls) override
    {
        record("open " + urls.value(0).toString(), index);
    }
    void requestClose(const QModelIndex &index) override { record("close", index); }
    void requestMove(const QModelIndex &) override {}
    void requestResize(const QModelIndex &) override {}
    void requestToggleMinimized(const QModelIndex &index) override { record("minimize", index); }
    void requestToggleMaximized(const QModelIndex &index) override { record("maximize", index); }
    void requestToggleKeepAbove(const QModelIndex &) override {}
    void requestToggleKeepBelow(const QModelIndex &) override {}
    void requestToggleFullScreen(const QModelIndex &) override {}
    void requestToggleShaded(const QModelIndex &) override {}
    void requestVirtualDesktops(const QModelIndex &index, const QVariantList &desktops) override
    {
        record("desktop " + desktops.value(0).toString(), index);
    }
    void requestNewVirtualDesktop(const QModelIndex &) override {}
    void requestActivities(const QModelIndex &, const QStringList &) override {}
    void requestPublishDelegateGeometry(const QModelIndex &index, const QRect &, QObject *) override
    {
        published.append(index.data().toString());
    }
    void requestToggleNoBorder(const QModelIndex &) override {}
    void requestToggleExcludeFromCapture(const QModelIndex &) override {}

    QStringList published;

private:
    void record(const QString &request, const QModelIndex &index)
    {
        requests.append(request + ": " + index.data().toString());
    }

    QStandardItem *add(const QString &app, int kind, QStandardItem *group = nullptr)
    {
        auto *item = new QStandardItem(app);
        item->setData(app, Tasks::AppId);
        item->setData(app, Tasks::AppName);
        // "tool" stands for a program without a desktop file.
        if (app != QLatin1String("tool")) {
            item->setData(QUrl(nexus::launcherUrl(app)), Tasks::LauncherUrlWithoutIcon);
        }
        item->setData(true, Tasks::CanLaunchNewInstance);
        item->setData(true, kind);
        if (group != nullptr) {
            group->appendRow(item);
        } else {
            appendRow(item);
        }
        return item;
    }
};

/// Installs the applications a, b, c and d for this process only. Create it
/// before the application object.
class FakeApplications
{
public:
    FakeApplications()
    {
        qputenv("XDG_DATA_HOME", (m_directory.path() + "/data").toUtf8());
        qputenv("XDG_DATA_DIRS", (m_directory.path() + "/system").toUtf8());
        qputenv("XDG_CONFIG_HOME", (m_directory.path() + "/config").toUtf8());
        qputenv("XDG_CACHE_HOME", (m_directory.path() + "/cache").toUtf8());
        write("/config/menus/applications.menu",
              "<!DOCTYPE Menu PUBLIC \"-//freedesktop//DTD Menu 1.0//EN\" "
              "\"http://www.freedesktop.org/standards/menu-spec/1.0/menu.dtd\">"
              "<Menu><Name>All</Name><DefaultAppDirs/><Include><All/></Include></Menu>");
        for (const QByteArray name : {"a", "b", "c", "d"}) {
            write("/data/applications/" + name + ".desktop",
                  "[Desktop Entry]\nType=Application\nExec=true\nName=" + name +
                      "\nActions=" + (name == "b" ? "new-window;" : "extra;") +
                      "\n[Desktop Action extra]\nName=Extra\nExec=true\n"
                      "[Desktop Action new-window]\nName=New window\nExec=true\n");
        }
    }

private:
    void write(const QByteArray &path, const QByteArray &content)
    {
        QFile file(m_directory.path() + QString::fromUtf8(path));
        QDir().mkpath(QFileInfo(file).path());
        if (!file.open(QIODevice::WriteOnly) || file.write(content) != content.size()) {
            qFatal("Cannot write %s", path.constData());
        }
    }

    QTemporaryDir m_directory;
};
