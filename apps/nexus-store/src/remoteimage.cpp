#include "remoteimage.h"

#include <QBuffer>
#include <QImageReader>
#include <QLoggingCategory>
#include <QNetworkAccessManager>
#include <QNetworkRequest>
#include <QPainter>
#include <QPainterPath>
#include <QQmlEngine>
#include <QtConcurrentRun>

#include <chrono>

using namespace Qt::StringLiterals;

Q_LOGGING_CATEGORY(lcImage, "nexus.store.image")

namespace
{

constexpr int maximumSide = 1920;
constexpr qint64 maximumPixels = 50LL * 1000 * 1000;

QImage readImage(const QByteArray &data)
{
    QBuffer buffer;
    buffer.setData(data);
    if (!buffer.open(QIODevice::ReadOnly)) {
        return {};
    }
    QImageReader reader(&buffer);
    reader.setDecideFormatFromContent(true);
    // Not SVG, which can refer to other files.
    static const QList<QByteArray> formats{"png", "jpeg", "webp"};
    if (!formats.contains(reader.format())) {
        return {};
    }
    const QSize size = reader.size();
    if (size.isEmpty() || qint64(size.width()) * size.height() > maximumPixels) {
        return {};
    }
    if (size.width() > maximumSide || size.height() > maximumSide) {
        reader.setScaledSize(size.scaled(maximumSide, maximumSide, Qt::KeepAspectRatio));
    }
    return reader.read();
}

} // namespace

RemoteImage::RemoteImage(QQuickItem *parent)
    : QQuickPaintedItem(parent)
{
    setAntialiasing(true);
}

RemoteImage::~RemoteImage()
{
    stop();
}

void RemoteImage::setSource(const QUrl &source)
{
    if (m_source == source) {
        return;
    }
    stop();
    m_source = source;
    m_image = {};
    update();
    Q_EMIT sourceChanged();
    if (source.isEmpty()) {
        setStatus(Empty);
    } else if (source.scheme() != "https"_L1) {
        qCWarning(lcImage) << "Only https pictures are loaded, not" << source;
        setStatus(Failed);
    } else {
        fetch();
    }
}

void RemoteImage::stop()
{
    ++m_generation;
    if (m_reply) {
        // No signals from here on.
        m_reply->disconnect(this);
        m_reply->abort();
        m_reply->deleteLater();
        m_reply.clear();
    }
}

void RemoteImage::fetch()
{
    QQmlEngine *engine = qmlEngine(this);
    if (engine == nullptr) {
        setStatus(Failed);
        return;
    }
    setStatus(Loading);
    QNetworkRequest request(m_source);
    request.setTransferTimeout(std::chrono::seconds(20));
    // Never from https to http.
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setMaximumRedirectsAllowed(4);
    // No cookies, so a server cannot recognise the person.
    request.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
    request.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
    QNetworkReply *reply = engine->networkAccessManager()->get(request);
    m_reply = reply;
    connect(reply, &QNetworkReply::downloadProgress, this, [reply](qint64 received, qint64 total) {
        if (received > MaximumBytes || total > MaximumBytes) {
            qCWarning(lcImage) << "Picture is too large:" << reply->url();
            reply->abort();
        }
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();
        m_reply.clear();
        if (reply->error() != QNetworkReply::NoError || reply->bytesAvailable() > MaximumBytes) {
            qCInfo(lcImage) << "No picture from" << reply->url() << reply->errorString();
            setStatus(Failed);
            return;
        }
        decode(reply->readAll());
    });
}

void RemoteImage::decode(const QByteArray &data)
{
    QtConcurrent::run(&readImage, data).then(this, [this, generation = m_generation](const QImage &image) {
        if (generation != m_generation) {
            return;
        }
        m_image = image;
        setStatus(image.isNull() ? Failed : Ready);
        update();
    });
}

void RemoteImage::setStatus(Status status)
{
    m_status = status;
    Q_EMIT statusChanged();
}

double RemoteImage::aspectRatio() const
{
    return m_image.isNull() ? 0 : double(m_image.width()) / m_image.height();
}

void RemoteImage::setRadius(double radius)
{
    if (!qFuzzyCompare(m_radius, radius)) {
        m_radius = radius;
        Q_EMIT radiusChanged();
        update();
    }
}

void RemoteImage::paint(QPainter *painter)
{
    if (m_image.isNull()) {
        return;
    }
    const QSizeF size = QSizeF(m_image.size()).scaled(boundingRect().size(), Qt::KeepAspectRatio);
    QRectF target({}, size);
    target.moveCenter(boundingRect().center());
    QPainterPath outline;
    outline.addRoundedRect(target, m_radius, m_radius);
    painter->setRenderHint(QPainter::SmoothPixmapTransform);
    painter->setClipPath(outline);
    // drawImage() alone makes a much larger picture look jagged.
    const QSize pixels = (size * painter->device()->devicePixelRatioF()).toSize();
    if (pixels.isEmpty()) {
        return;
    }
    painter->drawImage(target, m_image.scaled(pixels, Qt::IgnoreAspectRatio, Qt::SmoothTransformation));
}
