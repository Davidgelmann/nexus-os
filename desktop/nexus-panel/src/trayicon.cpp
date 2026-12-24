#include "trayicon.h"

#include <QIcon>
#include <QPainter>
#include <QQuickWindow>

#include <algorithm>

TrayIcon::TrayIcon(QQuickItem *parent)
    : QQuickPaintedItem(parent)
{
}

void TrayIcon::setSource(const QVariant &source)
{
    // Icons cannot be compared, so every change counts as a new one.
    if (!m_source.isValid() && !source.isValid()) {
        return;
    }
    m_source = source;
    update();
    Q_EMIT sourceChanged();
}

void TrayIcon::setColor(const QColor &color)
{
    if (m_color != color) {
        m_color = color;
        update();
        Q_EMIT colorChanged();
    }
}

void TrayIcon::paint(QPainter *painter)
{
    const QSize logical = size().toSize();
    if (logical.isEmpty()) {
        return;
    }
    const qreal ratio = window() != nullptr ? window()->effectiveDevicePixelRatio() : 1.0;
    QImage image;
    if (m_source.canConvert<QIcon>()) {
        image = m_source.value<QIcon>().pixmap(logical, ratio).toImage();
    } else {
        image.loadFromData(m_source.toByteArray());
    }
    if (image.isNull()) {
        return;
    }
    if (m_color.isValid() && isMonochrome(image)) {
        image = tinted(image, m_color);
    }
    QSizeF target(image.size());
    target.scale(size(), Qt::KeepAspectRatio);
    const QPointF position((width() - target.width()) / 2, (height() - target.height()) / 2);
    painter->setRenderHint(QPainter::SmoothPixmapTransform);
    painter->drawImage(QRectF(position, target), image);
}

bool TrayIcon::isMonochrome(const QImage &image)
{
    constexpr int visibleAlpha = 96;
    constexpr int tolerance = 28;
    const QImage pixels = image.convertToFormat(QImage::Format_ARGB32);
    int darkest = 255;
    int lightest = 0;
    bool visible = false;
    for (int y = 0; y < pixels.height(); ++y) {
        const auto *line = reinterpret_cast<const QRgb *>(pixels.constScanLine(y));
        for (int x = 0; x < pixels.width(); ++x) {
            const QRgb pixel = line[x];
            if (qAlpha(pixel) < visibleAlpha) {
                continue;
            }
            const auto [low, high] = std::minmax({qRed(pixel), qGreen(pixel), qBlue(pixel)});
            darkest = std::min(darkest, low);
            lightest = std::max(lightest, high);
            visible = true;
            if (lightest - darkest > tolerance) {
                return false;
            }
        }
    }
    return visible;
}

QImage TrayIcon::tinted(const QImage &image, const QColor &color)
{
    QImage result = image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    QPainter painter(&result);
    painter.setCompositionMode(QPainter::CompositionMode_SourceIn);
    painter.fillRect(QRectF(QPointF(), result.deviceIndependentSize()), color);
    return result;
}
