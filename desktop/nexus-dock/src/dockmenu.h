#pragma once

#include <QList>
#include <QObject>
#include <QQmlEngine>
#include <QString>
#include <QStringList>

/// One line of a dock menu. The model fills it, the interface only shows it
/// and hands `action` and `argument` back when the user picks it.
struct DockMenuEntry {
    Q_GADGET
    QML_VALUE_TYPE(dockMenuEntry)

    Q_PROPERTY(QString action MEMBER action)
    Q_PROPERTY(QString argument MEMBER argument)
    Q_PROPERTY(QString text MEMBER text)
    Q_PROPERTY(QString icon MEMBER icon)
    /// A line is drawn between entries of different sections.
    Q_PROPERTY(int section MEMBER section)
    Q_PROPERTY(bool checkable MEMBER checkable)
    Q_PROPERTY(bool checked MEMBER checked)
    /// The entry shows or hides the entries that name it as `parentAction`.
    Q_PROPERTY(bool expandable MEMBER expandable)
    Q_PROPERTY(QString parentAction MEMBER parentAction)

public:
    QString action{};
    QString argument{};
    QString text{};
    QString icon{};
    int section = 0;
    bool checkable = false;
    bool checked = false;
    bool expandable = false;
    QString parentAction{};

    bool operator==(const DockMenuEntry &) const = default;
};

namespace nexus
{

struct MenuWindow {
    QString id{};
    QString title{};
    bool active = false;
    bool minimized = false;
    bool maximized = false;
    bool maximizable = true;
    bool desktopsChangeable = true;
    bool onAllDesktops = false;
    QStringList desktops{};

    bool operator==(const MenuWindow &) const = default;
};

struct MenuDesktop {
    QString id{};
    QString name{};
};

/// What a dock entry's menu depends on.
struct MenuRequest {
    /// Empty for programs without a desktop file.
    QString desktopId{};
    bool pinned = false;
    bool canLaunch = false;
    QList<MenuWindow> windows{};
    QList<MenuDesktop> desktops{};
};

[[nodiscard]] QList<DockMenuEntry> buildMenu(const MenuRequest &request);

} // namespace nexus
