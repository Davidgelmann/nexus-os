#pragma once

#include <QObject>
#include <QQmlEngine>
#include <QUrl>
#include <QVariantList>

/// Where the window is: the folder shown, the way back and forward, and the
/// parts of the path.
class Navigation : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(QUrl url READ url NOTIFY urlChanged)
    Q_PROPERTY(bool canGoBack READ canGoBack NOTIFY urlChanged)
    Q_PROPERTY(bool canGoForward READ canGoForward NOTIFY urlChanged)
    Q_PROPERTY(bool canGoUp READ canGoUp NOTIFY urlChanged)
    /// Parts of the path as { label, url, symbol } objects, the root first.
    /// Starts at the home folder when the folder is inside it.
    Q_PROPERTY(QVariantList crumbs READ crumbs NOTIFY urlChanged)
    /// Path for the address field.
    Q_PROPERTY(QString location READ location NOTIFY urlChanged)
    Q_PROPERTY(bool inTrash READ inTrash NOTIFY urlChanged)
    /// The trash itself, not a folder in it.
    Q_PROPERTY(bool atTrashRoot READ atTrashRoot NOTIFY urlChanged)

public:
    explicit Navigation(QObject *parent = nullptr);

    [[nodiscard]] QUrl url() const { return m_history.at(m_position); }
    [[nodiscard]] bool canGoBack() const { return m_position > 0; }
    [[nodiscard]] bool canGoForward() const { return m_position + 1 < m_history.size(); }
    [[nodiscard]] bool canGoUp() const;
    [[nodiscard]] QVariantList crumbs() const;
    [[nodiscard]] QString location() const;
    [[nodiscard]] bool inTrash() const;
    [[nodiscard]] bool atTrashRoot() const;

    Q_INVOKABLE void open(const QUrl &url);
    /// Opens what the user or the command line named: a path, also relative to
    /// `directory` or with ~, or a file:// or trash: address. For a file it
    /// opens the folder around it. Returns false after `failed`.
    Q_INVOKABLE bool openText(const QString &text, const QString &directory);
    Q_INVOKABLE void back();
    Q_INVOKABLE void forward();
    Q_INVOKABLE void up();
    Q_INVOKABLE void home();
    /// The folder shown has another address now.
    Q_INVOKABLE void replace(const QUrl &url);

Q_SIGNALS:
    void urlChanged();
    void failed(const QString &message);
    /// An item of the new folder that should be selected: the folder that the
    /// user came from or the file that was named.
    void focusRequested(const QUrl &url);

private:
    void goTo(qsizetype position);

    QList<QUrl> m_history;
    qsizetype m_position = 0;
};
