#pragma once

#include <QColor>
#include <QImage>
#include <QQuickPaintedItem>
#include <QVariant>

/// Draws a QIcon or encoded image data that came over D-Bus. Icons in one
/// colour are drawn in `color`, so they are readable in light and dark mode.
class TrayIcon : public QQuickPaintedItem
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(QVariant source READ source WRITE setSource NOTIFY sourceChanged)
    Q_PROPERTY(QColor color READ color WRITE setColor NOTIFY colorChanged)

public:
    explicit TrayIcon(QQuickItem *parent = nullptr);

    [[nodiscard]] QVariant source() const { return m_source; }
    void setSource(const QVariant &source);
    [[nodiscard]] QColor color() const { return m_color; }
    void setColor(const QColor &color);

    void paint(QPainter *painter) override;

    /// True if all visible pixels have about the same grey.
    static bool isMonochrome(const QImage &image);
    static QImage tinted(const QImage &image, const QColor &color);

Q_SIGNALS:
    void sourceChanged();
    void colorChanged();

private:
    QVariant m_source;
    QColor m_color;
};
