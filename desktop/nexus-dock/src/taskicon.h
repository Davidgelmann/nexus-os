#pragma once

#include <QColor>
#include <QIcon>
#include <QImage>
#include <QQmlEngine>
#include <QQuickItem>
#include <QVariant>

/// Draws a QIcon. Windows can bring their own picture, for which the icon
/// theme has no name, so the image provider cannot serve them. It can also
/// paint symbolic icons, which are black in many themes, in a readable colour.
class TaskIcon : public QQuickItem
{
    Q_OBJECT
    QML_ELEMENT

    /// A QIcon, for which QML has no type, or the name of an icon.
    Q_PROPERTY(QVariant icon READ icon WRITE setIcon NOTIFY iconChanged)
    /// Edge length in logical pixels at which the icon is rendered. It is then
    /// stretched to the size of the item, so animating the size stays cheap.
    Q_PROPERTY(int resolution READ resolution WRITE setResolution NOTIFY resolutionChanged)
    /// Replaces the colours of a picture that is mostly black, grey or white.
    /// Invalid or transparent leaves every picture as it is.
    Q_PROPERTY(QColor tint READ tint WRITE setTint NOTIFY tintChanged)

public:
    explicit TaskIcon(QQuickItem *parent = nullptr);

    [[nodiscard]] QVariant icon() const { return m_icon; }
    void setIcon(const QVariant &value);
    [[nodiscard]] int resolution() const { return m_resolution; }
    void setResolution(int resolution);

    [[nodiscard]] QColor tint() const { return m_tint; }
    void setTint(const QColor &tint);

    /// The rendered icon, or the generic application icon.
    [[nodiscard]] static QImage render(const QIcon &icon, int pixels, const QColor &tint = {});

Q_SIGNALS:
    void iconChanged();
    void resolutionChanged();
    void tintChanged();

protected:
    void updatePolish() override;
    QSGNode *updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *data) override;
    void itemChange(ItemChange change, const ItemChangeData &value) override;
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;

private:
    QIcon m_icon;
    QColor m_tint;
    int m_resolution = 48;
    QImage m_image;
    bool m_imageChanged = false;
};
