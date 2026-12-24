#include "thumbnail.h"

#include "thumbnailer.h"

#include <QQuickWindow>
#include <QSGImageNode>

#include <chrono>
#include <memory>

Thumbnail::Thumbnail(QQuickItem *parent)
    : QQuickItem(parent)
{
    setFlag(ItemHasContents);
    m_delay.setSingleShot(true);
    m_delay.setInterval(std::chrono::milliseconds(60));
    connect(&m_delay, &QTimer::timeout, this,
            [this] { Thumbnailer::instance().request(m_source, m_version, this); });
    connect(&Thumbnailer::instance(), &Thumbnailer::ready, this,
            [this](const QUrl &url, const QString &version, const QImage &image) {
                if (url == m_source && version == m_version) {
                    setImage(image);
                }
            });
}

void Thumbnail::setSource(const QUrl &source)
{
    if (m_source != source) {
        m_source = source;
        Q_EMIT sourceChanged();
        load();
    }
}

void Thumbnail::setVersion(const QString &version)
{
    if (m_version != version) {
        m_version = version;
        Q_EMIT versionChanged();
        load();
    }
}

void Thumbnail::load()
{
    m_delay.stop();
    if (m_source.isEmpty() || m_version.isEmpty()) {
        setImage({});
        return;
    }
    const QImage image = Thumbnailer::instance().cached(m_source, m_version);
    setImage(image);
    if (image.isNull()) {
        m_delay.start();
    }
}

void Thumbnail::setImage(const QImage &image)
{
    const bool wasReady = ready();
    m_image = image;
    m_imageChanged = true;
    update();
    if (wasReady != ready()) {
        Q_EMIT readyChanged();
    }
}

void Thumbnail::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry)
{
    QQuickItem::geometryChange(newGeometry, oldGeometry);
    update();
}

QSGNode *Thumbnail::updatePaintNode(QSGNode *node, UpdatePaintNodeData * /*data*/)
{
    std::unique_ptr<QSGNode> old(node);
    if (m_image.isNull() || width() <= 0 || height() <= 0) {
        return nullptr;
    }
    auto *imageNode = static_cast<QSGImageNode *>(old.release());
    if (imageNode == nullptr) {
        imageNode = window()->createImageNode();
        imageNode->setOwnsTexture(true);
        imageNode->setFiltering(QSGTexture::Linear);
        m_imageChanged = true;
    }
    if (m_imageChanged) {
        imageNode->setTexture(window()->createTextureFromImage(m_image));
        m_imageChanged = false;
    }
    // Small pictures keep their size.
    QSizeF size = m_image.size() / window()->effectiveDevicePixelRatio();
    if (size.width() > width() || size.height() > height()) {
        size.scale(width(), height(), Qt::KeepAspectRatio);
    }
    imageNode->setRect(QRectF(QPointF((width() - size.width()) / 2, (height() - size.height()) / 2), size));
    return imageNode;
}
