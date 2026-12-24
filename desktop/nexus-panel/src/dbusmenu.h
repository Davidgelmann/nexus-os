#pragma once

#include <QObject>
#include <QQmlEngine>
#include <QTimer>
#include <QVariantList>

/// A menu that another application offers as `com.canonical.dbusmenu`.
///
/// `items` is the menu as nested lists. Each entry has id, label, enabled,
/// separator, check ("", "checkmark" or "radio"), checked, icon and submenu.
class DBusMenu : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(QVariantList items READ items NOTIFY itemsChanged)
    /// The first answer has not arrived yet.
    Q_PROPERTY(bool loading READ loading NOTIFY itemsChanged)

public:
    explicit DBusMenu(QObject *parent = nullptr);

    [[nodiscard]] QVariantList items() const { return m_items; }
    [[nodiscard]] bool loading() const { return m_loading; }

    /// Connects to a menu and tells the application that it is on screen.
    Q_INVOKABLE void open(const QString &service, const QString &path);
    Q_INVOKABLE void close();
    /// A submenu appears. The application may fill it now.
    Q_INVOKABLE void openSubmenu(int id);
    Q_INVOKABLE void trigger(int id);

    /// Children of a layout node: (id, properties, children). Entries beyond a
    /// limit for the whole menu are left out.
    static QVariantList parseChildren(const QVariant &node);
    /// Underscores mark the access key. Two of them are a real one.
    static QString plainLabel(const QString &label);

Q_SIGNALS:
    void itemsChanged();
    void failed();

private Q_SLOTS:
    // Does not start again, or an application that never rests is never read.
    void scheduleRefresh()
    {
        if (!m_refreshTimer.isActive()) {
            m_refreshTimer.start();
        }
    }

private:
    void refresh();
    void connectSignals(bool connect);
    void sendEvent(int id, const QString &event);
    void aboutToShow(int id);

    QString m_service;
    QString m_path;
    QVariantList m_items;
    bool m_loading = false;
    int m_request = 0;
    QTimer m_refreshTimer;
};
