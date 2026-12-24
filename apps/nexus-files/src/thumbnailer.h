#pragma once

#include <QCache>
#include <QImage>
#include <QObject>
#include <QPointer>
#include <QUrl>

#include <deque>

/// Makes small versions of pictures with KIO's preview job, which decodes them
/// in a process of its own and keeps them in the desktop's thumbnail cache.
class Thumbnailer : public QObject
{
    Q_OBJECT

public:
    static Thumbnailer &instance();

    /// Longest edge of a thumbnail in pixels.
    static constexpr int Size = 192;
    /// Larger pictures keep their icon.
    static constexpr quint64 MaximumFileSize = 64ULL * 1024 * 1024;

    /// The finished thumbnail, or a null image.
    [[nodiscard]] QImage cached(const QUrl &url, const QString &version) const;
    /// Makes one. `ready` follows. The request ends with `receiver`.
    void request(const QUrl &url, const QString &version, QObject *receiver);

Q_SIGNALS:
    void ready(const QUrl &url, const QString &version, const QImage &image);

private:
    struct Request {
        QUrl url;
        QString version;
        QPointer<QObject> receiver;
    };

    explicit Thumbnailer(QObject *parent);
    void startNext();

    QCache<QString, QImage> m_cache;
    std::deque<Request> m_queue;
    int m_running = 0;
};
