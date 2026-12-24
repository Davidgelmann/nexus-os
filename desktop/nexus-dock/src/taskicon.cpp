#include "taskicon.h"

#include <QPainter>
#include <QQuickWindow>
#include <QSGImageNode>
#include <QSGTexture>

#include <algorithm>
#include <cmath>
#include <memory>

using namespace Qt::StringLiterals;

namespace
{

bool isMostlyGrey(const QImage &image)
{
    constexpr int colourful = 40;
    int coloured = 0;
    int total = 0;
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            const QColor colour = image.pixelColor(x, y);
            if (colour.alpha() < 128) {
                continue;
            }
            const auto [low, high] = std::minmax({colour.red(), colour.green(), colour.blue()});
            ++total;
            coloured += high - low > colourful ? 1 : 0;
        }
    }
    return coloured * 2 < total;
}

} // namespace

TaskIcon::TaskIcon(QQuickItem *parent)
    : QQuickItem(parent)
{
    setFlag(ItemHasContents);
}

void TaskIcon::setIcon(const QVariant &value)
{
    const QIcon icon = value.typeId() == QMetaType::QString ? QIcon::fromTheme(value.toString()) : value.value<QIcon>();
    if (m_icon.cacheKey() == icon.cacheKey()) {
        return;
    }
    m_icon = icon;
    polish();
    Q_EMIT iconChanged();
}

void TaskIcon::setResolution(int resolution)
{
    if (m_resolution == resolution) {
        return;
    }
    m_resolution = resolution;
    polish();
    Q_EMIT resolutionChanged();
}

void TaskIcon::setTint(const QColor &tint)
{
    if (m_tint == tint) {
        return;
    }
    m_tint = tint;
    polish();
    Q_EMIT tintChanged();
}

QImage TaskIcon::render(const QIcon &icon, int pixels, const QColor &tint)
{
    const QSize size(pixels, pixels);
    QPixmap pixmap = icon.pixmap(size, 1.0);
    if (pixmap.isNull()) {
        pixmap = QIcon::fromTheme(u"application-x-executable"_s).pixmap(size, 1.0);
    }
    QImage image(size, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    if (pixmap.isNull()) {
        return image;
    }
    // Some programs only have a small picture, or one that is not square.
    const QSize scaled = pixmap.size().scaled(size, Qt::KeepAspectRatio);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    painter.drawPixmap(QRect(QPoint((pixels - scaled.width()) / 2, (pixels - scaled.height()) / 2), scaled), pixmap);
    if (tint.isValid() && tint.alpha() > 0 && isMostlyGrey(image)) {
        painter.setCompositionMode(QPainter::CompositionMode_SourceIn);
        painter.fillRect(image.rect(), tint);
    }
    return image;
}

void TaskIcon::updatePolish()
{
    if (window() == nullptr) {
        return;
    }
    const int pixels = std::max(1, int(std::ceil(m_resolution * window()->effectiveDevicePixelRatio())));
    m_image = render(m_icon, pixels, m_tint);
    m_imageChanged = true;
    update();
}

QSGNode *TaskIcon::updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *data)
{
    Q_UNUSED(data)
    if (m_image.isNull() || width() <= 0 || height() <= 0) {
        delete oldNode;
        m_imageChanged = true;
        return nullptr;
    }
    auto *node = static_cast<QSGImageNode *>(oldNode);
    if (node == nullptr) {
        node = window()->createImageNode();
        node->setOwnsTexture(true);
        m_imageChanged = true;
    }
    if (m_imageChanged) {
        node->setTexture(window()->createTextureFromImage(m_image, QQuickWindow::TextureHasAlphaChannel));
        m_imageChanged = false;
    }
    node->setFiltering(QSGTexture::Linear);
    node->setRect(boundingRect());
    return node;
}

void TaskIcon::itemChange(ItemChange change, const ItemChangeData &value)
{
    if ((change == ItemSceneChange && value.window != nullptr) || change == ItemDevicePixelRatioHasChanged) {
        polish();
    }
    QQuickItem::itemChange(change, value);
}

void TaskIcon::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry)
{
    QQuickItem::geometryChange(newGeometry, oldGeometry);
    if (newGeometry.size() != oldGeometry.size()) {
        update();
    }
}
