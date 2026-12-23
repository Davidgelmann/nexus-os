#pragma once

#include <QObject>
#include <QQmlEngine>
#include <QStringList>

/// What the program was asked to open on its command line. A second start of a
/// single-instance application changes it and sends `activated`.
class LaunchRequest : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    /// Value of --page, or empty. Not checked: it comes from outside.
    Q_PROPERTY(QString page READ page NOTIFY changed)
    Q_PROPERTY(QStringList arguments READ arguments NOTIFY changed)
    /// Folder that relative paths in `arguments` belong to.
    Q_PROPERTY(QString directory READ directory NOTIFY changed)

public:
    /// Used by QML. There is one request in a process.
    static LaunchRequest *create(QQmlEngine *qmlEngine, QJSEngine *jsEngine);
    static LaunchRequest &instance();

    [[nodiscard]] QString page() const { return m_page; }
    [[nodiscard]] QStringList arguments() const { return m_arguments; }
    [[nodiscard]] QString directory() const { return m_directory; }
    void set(const QString &page, const QStringList &arguments, const QString &directory);

Q_SIGNALS:
    void changed();
    /// The user started the program again. Show the window.
    void activated();

private:
    // Private, because QML prefers a public one over create().
    LaunchRequest() = default;

    QString m_page;
    QStringList m_arguments;
    QString m_directory;
};
