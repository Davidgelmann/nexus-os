#pragma once

#include <QObject>
#include <QQmlEngine>
#include <QUrl>

class QMimeData;

/// Files in the system clipboard, in the formats that KDE and GNOME programs
/// use, so copy and paste works between file managers.
class FileClipboard : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(bool hasFiles READ hasFiles NOTIFY changed)
    /// Files that were cut and not pasted yet.
    Q_PROPERTY(QList<QUrl> cutUrls READ cutUrls NOTIFY changed)

public:
    explicit FileClipboard(QObject *parent = nullptr);

    [[nodiscard]] bool hasFiles() const { return !m_urls.isEmpty(); }
    [[nodiscard]] QList<QUrl> cutUrls() const { return m_cut ? m_urls : QList<QUrl>(); }

    [[nodiscard]] Q_INVOKABLE QList<QUrl> urls() const { return m_urls; }
    [[nodiscard]] Q_INVOKABLE bool isCut() const { return m_cut; }
    Q_INVOKABLE void set(const QList<QUrl> &urls, bool cut);
    /// Removes files that were cut and have moved. Something else that was
    /// copied since stays.
    Q_INVOKABLE void clearMoved(const QList<QUrl> &urls);

    /// The clipboard content for these files.
    [[nodiscard]] static QMimeData *makeData(const QList<QUrl> &urls, bool cut);
    /// Files in `data`. Sets `cut` to whether they are to be moved.
    [[nodiscard]] static QList<QUrl> readData(const QMimeData *data, bool &cut);

Q_SIGNALS:
    void changed();

private:
    void read();

    QList<QUrl> m_urls;
    bool m_cut = false;
};
