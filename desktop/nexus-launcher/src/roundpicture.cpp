#include "roundpicture.h"

#include <QImageReader>
#include <QPainter>
#include <QPainterPath>

#include <algorithm>

void RoundPicture::setPath(const QString &path)
{
    // The file can be a new one with the old path, so it is always read again.
    m_path = path;
    m_image = {};
    if (!path.isEmpty()) {
        // Large enough for this small picture on any screen.
        constexpr QSize largest(256, 256);
        QImageReader reader(path);
        reader.setAutoTransform(true);
        const QSize size = reader.size();
        if (size.width() > largest.width() || size.height() > largest.height()) {
            reader.setScaledSize(size.scaled(largest, Qt::KeepAspectRatioByExpanding));
        }
        m_image = reader.read();
    }
    Q_EMIT pathChanged();
    update();
}

void RoundPicture::paint(QPainter *painter)
{
    if (m_image.isNull()) {
        return;
    }
    const int side = std::min(m_image.width(), m_image.height());
    const QRect middle((m_image.width() - side) / 2, (m_image.height() - side) / 2, side, side);
    QPainterPath circle;
    circle.addEllipse(boundingRect());
    painter->setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    painter->setClipPath(circle);
    painter->drawImage(boundingRect(), m_image, middle);
}
