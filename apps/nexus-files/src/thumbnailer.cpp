#include "thumbnailer.h"

#include <KFileItem>
#include <KIO/PreviewJob>

#include <QCoreApplication>
#include <QLoggingCategory>
#include <QPainter>
#include <QPainterPath>

#include <algorithm>

Q_LOGGING_CATEGORY(lcThumbnailer, "nexus.files.thumbnailer")

namespace
{

constexpr int MaximumRunning = 3;
constexpr int CacheKilobytes = 48 * 1024;
constexpr qreal CornerRadius = 12;

QString cacheKey(const QUrl &url, const QString &version)
{
    return version + u' ' + url.toString();
}

QImage finish(const QImage &image)
{
    const QImage scaled =
        image.width() > Thumbnailer::Size || image.height() > Thumbnailer::Size
            ? image.scaled(Thumbnailer::Size, Thumbnailer::Size, Qt::KeepAspectRatio, Qt::SmoothTransformation)
            : image;
    QImage rounded(scaled.size(), QImage::Format_ARGB32_Premultiplied);
    rounded.fill(Qt::transparent);
    QPainter painter(&rounded);
    painter.setRenderHint(QPainter::Antialiasing);
    const qreal radius = std::min(CornerRadius, std::min(scaled.width(), scaled.height()) / 8.0);
    QPainterPath outline;
    outline.addRoundedRect(QRectF(QPointF(0, 0), scaled.deviceIndependentSize()), radius, radius);
    painter.setClipPath(outline);
    painter.drawImage(0, 0, scaled);
    return rounded;
}

} // namespace

Thumbnailer::Thumbnailer(QObject *parent)
    : QObject(parent)
    , m_cache(CacheKilobytes)
{
}

Thumbnailer &Thumbnailer::instance()
{
    // Ends with the application, before the parts of Qt that its jobs need.
    static const QPointer<Thumbnailer> thumbnailer(new Thumbnailer(QCoreApplication::instance()));
    return *thumbnailer;
}

QImage Thumbnailer::cached(const QUrl &url, const QString &version) const
{
    const QImage *image = m_cache.object(cacheKey(url, version));
    return image != nullptr ? *image : QImage();
}

void Thumbnailer::request(const QUrl &url, const QString &version, QObject *receiver)
{
    // The newest first, because it is for what the user looks at now.
    m_queue.push_front({url, version, receiver});
    startNext();
}

void Thumbnailer::startNext()
{
    while (m_running < MaximumRunning && !m_queue.empty()) {
        const Request request = std::move(m_queue.front());
        m_queue.pop_front();
        if (!request.receiver) {
            continue;
        }
        const KFileItem item(request.url);
        if (item.size() > MaximumFileSize) {
            continue;
        }
        const QStringList plugins = KIO::PreviewJob::defaultPlugins();
        auto *job = new KIO::PreviewJob(KFileItemList{item}, QSize(Size, Size), &plugins);
        ++m_running;
        connect(job, &KIO::PreviewJob::generated, this,
                [this, request](const KFileItem & /*item*/, const QImage &image) {
                    const QImage thumbnail = finish(image);
                    m_cache.insert(cacheKey(request.url, request.version), new QImage(thumbnail),
                                   std::max(1, static_cast<int>(thumbnail.sizeInBytes() / 1024)));
                    Q_EMIT ready(request.url, request.version, thumbnail);
                });
        connect(job, &KIO::PreviewJob::failed, this,
                [request] { qCDebug(lcThumbnailer) << "No thumbnail for" << request.url; });
        connect(job, &KJob::result, this, [this] {
            --m_running;
            startNext();
        });
        job->start();
    }
}
