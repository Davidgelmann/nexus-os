#include "nexussymbol.h"

#include <QIcon>
#include <QPainter>
#include <QPixmap>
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
    update();
    Q_EMIT nameChanged();
}

void NexusSymbol::setColor(const QColor &color)
{
    if (m_color == color) {
        return;
    }
    m_color = color;
    update();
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

void NexusSymbol::paint(QPainter *painter)
{
    const QSize wanted = boundingRect().size().toSize();
    if (m_name.isEmpty() || wanted.isEmpty()) {
        return;
    }
    const qreal scale = window() != nullptr ? window()->effectiveDevicePixelRatio() : 1.0;
    QPixmap pixmap = QIcon::fromTheme(m_name).pixmap(wanted, scale);
    if (pixmap.isNull()) {
        return;
    }
    const QRectF whole(QPointF(0, 0), pixmap.deviceIndependentSize());
    QPainter tint(&pixmap);
    tint.setCompositionMode(QPainter::CompositionMode_SourceIn);
    tint.fillRect(whole, m_color);
    tint.end();
    // The theme may only have a smaller size.
    painter->drawPixmap(boundingRect().center() - whole.center(), pixmap);
}
