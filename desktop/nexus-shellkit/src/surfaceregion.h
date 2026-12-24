#pragma once

#include <QPointer>
#include <QQuickItem>
#include <QQuickWindow>
#include <QRegion>

/// Tells the compositor which part of a transparent window is a real surface.
/// Fill a rounded shape with this item. All items in a window add up.
///
/// - `blur` asks KWin to blur what is behind the shape. This is what makes
///   glass on the desktop, because a program cannot see the windows behind it.
/// - `input` limits mouse and touch to the shape. As soon as one item in a
///   window sets it, clicks everywhere else go to the window below.
class SurfaceRegion : public QQuickItem
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(qreal radius READ radius WRITE setRadius NOTIFY radiusChanged)
    Q_PROPERTY(bool blur READ blur WRITE setBlur NOTIFY blurChanged)
    /// Whether this compositor blurs at all. KWin does not without OpenGL or
    /// with the effect turned off. Glass then needs a stronger tint.
    Q_PROPERTY(bool blurSupported READ blurSupported CONSTANT)
    Q_PROPERTY(bool input READ input WRITE setInput NOTIFY inputChanged)

public:
    explicit SurfaceRegion(QQuickItem *parent = nullptr);
    ~SurfaceRegion() override;

    [[nodiscard]] qreal radius() const { return m_radius; }
    void setRadius(qreal radius);
    [[nodiscard]] bool blur() const { return m_blur; }
    void setBlur(bool blur);
    [[nodiscard]] static bool blurSupported();
    [[nodiscard]] bool input() const { return m_input; }
    void setInput(bool input);

    /// The shape in window coordinates, empty while the item is hidden.
    [[nodiscard]] QRegion region() const;

Q_SIGNALS:
    void radiusChanged();
    void blurChanged();
    void inputChanged();

protected:
    void itemChange(ItemChange change, const ItemChangeData &value) override;

private:
    void setTrackedWindow(QQuickWindow *window);

    QPointer<QQuickWindow> m_window;
    qreal m_radius = 0;
    bool m_blur = true;
    bool m_input = false;
};

namespace nexus
{
/// A rectangle with circular corners as a region of whole pixels.
[[nodiscard]] QRegion roundedRegion(const QRect &rect, int radius);
} // namespace nexus
