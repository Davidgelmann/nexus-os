#include "notificationimage.h"

#include <QPainter>
#include <QPainterPath>

#include <algorithm>

NotificationImage::NotificationImage(QQuickItem *parent)
    : QQuickPaintedItem(parent)
{
    setAntialiasing(true);
}

void NotificationImage::setImage(const QImage &image)
{
    // A notification that is replaced often sends the same picture again.
    if (m_image.cacheKey() == image.cacheKey()) {
        return;
    }
    m_image = image;
    Q_EMIT imageChanged();
    update();
}

void NotificationImage::setRadius(qreal radius)
{
    if (m_radius == radius) {
        return;
    }
    m_radius = radius;
    Q_EMIT radiusChanged();
    update();
}

void NotificationImage::paint(QPainter *painter)
{
    if (m_image.isNull()) {
        return;
    }
    const QRectF target = boundingRect();
    const qreal side = std::min(m_image.width(), m_image.height());
    const QRectF source((m_image.width() - side) / 2, (m_image.height() - side) / 2, side, side);
    QPainterPath shape;
    shape.addRoundedRect(target, m_radius, m_radius);
    painter->setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    painter->setClipPath(shape);
    painter->drawImage(target, m_image, source);
}
