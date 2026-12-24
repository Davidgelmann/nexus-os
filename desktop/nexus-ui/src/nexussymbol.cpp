#include "nexussymbol.h"

#include <QIcon>
#include <QPainter>
#include <QQuickWindow>

NexusSymbol::NexusSymbol(QQuickItem *parent)
    : QQuickPaintedItem(parent)
{
    setImplicitSize(m_size, m_size);
}

void NexusSymbol::setName(const QString &name)
{
    if (m_name == name) {
        return;
    }
    m_name = name;
    polish();
    Q_EMIT nameChanged();
}

void NexusSymbol::setColor(const QColor &color)
{
    if (m_color == color) {
        return;
    }
    m_color = color;
    polish();
    Q_EMIT colorChanged();
}

void NexusSymbol::setSize(int size)
{
    if (m_size == size) {
        return;
    }
    m_size = size;
    setImplicitSize(size, size);
    Q_EMIT sizeChanged();
}

void NexusSymbol::updatePolish()
{
    // Not in paint(), which runs in the render thread: KDE's icon engine sets up
    // objects at its first use that belong to the main thread.
    m_pixmap = {};
    update();
    const QSize wanted = boundingRect().size().toSize();
    if (m_name.isEmpty() || wanted.isEmpty()) {
        return;
    }
    const qreal scale = window() != nullptr ? window()->effectiveDevicePixelRatio() : 1.0;
    m_pixmap = QIcon::fromTheme(m_name).pixmap(wanted, scale);
    if (m_pixmap.isNull()) {
        return;
    }
    QPainter tint(&m_pixmap);
    tint.setCompositionMode(QPainter::CompositionMode_SourceIn);
    tint.fillRect(QRectF(QPointF(0, 0), m_pixmap.deviceIndependentSize()), m_color);
}

void NexusSymbol::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry)
{
    QQuickPaintedItem::geometryChange(newGeometry, oldGeometry);
    if (newGeometry.size() != oldGeometry.size()) {
        polish();
    }
}

void NexusSymbol::itemChange(ItemChange change, const ItemChangeData &value)
{
    if (change == ItemSceneChange || change == ItemDevicePixelRatioHasChanged) {
        polish();
    }
    QQuickPaintedItem::itemChange(change, value);
}

void NexusSymbol::paint(QPainter *painter)
{
    if (!m_pixmap.isNull()) {
        // The theme may only have a smaller size.
        const QRectF whole(QPointF(0, 0), m_pixmap.deviceIndependentSize());
        painter->drawPixmap(boundingRect().center() - whole.center(), m_pixmap);
    }
}
