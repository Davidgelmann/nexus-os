#include "surfaceregion.h"

#include <KWindowEffects>

#include <QHash>
#include <QQuickWindow>

#include <algorithm>
#include <cmath>
#include <optional>

namespace
{

/// Collects the shapes of one window and passes them on when they change.
class WindowRegions : public QObject
{
    Q_OBJECT

public:
    explicit WindowRegions(QQuickWindow *window)
        : QObject(window)
        , m_window(window)
    {
        // Emitted for every frame before drawing, so shapes follow animations.
        connect(window, &QQuickWindow::afterAnimating, this, &WindowRegions::update);
        // Hiding a window destroys its Wayland surface and the shapes with it.
        connect(window, &QWindow::visibleChanged, this, [this] {
            m_blur.reset();
            m_input.reset();
        });
    }

    static WindowRegions *of(QQuickWindow *window)
    {
        auto *regions = window->findChild<WindowRegions *>(Qt::FindDirectChildrenOnly);
        return regions != nullptr ? regions : new WindowRegions(window);
    }

    void add(SurfaceRegion *item) { m_items.append(item); }
    void remove(SurfaceRegion *item)
    {
        m_items.removeAll(item);
        if (m_window->isVisible()) {
            m_window->update();
        }
    }

private:
    void update()
    {
        if (!m_window->isVisible()) {
            return;
        }
        QRegion blur;
        QRegion input;
        bool limitInput = false;
        for (const SurfaceRegion *item : std::as_const(m_items)) {
            const QRegion region = item->region();
            if (item->blur()) {
                blur += region;
            }
            if (item->input()) {
                limitInput = true;
                input += region;
            }
        }
        if (m_blur != blur) {
            m_blur = blur;
            KWindowEffects::enableBlurBehind(m_window, !blur.isEmpty(), blur);
        }
        if (limitInput && input.isEmpty()) {
            // Qt reads an empty mask as "no limit". A pixel outside the window
            // means that nothing takes input.
            input = QRegion(-1, -1, 1, 1);
        }
        if (m_input != input) {
            m_input = input;
            m_window->setMask(input);
        }
    }

    QQuickWindow *m_window;
    QList<SurfaceRegion *> m_items;
    std::optional<QRegion> m_blur;
    std::optional<QRegion> m_input;
};

} // namespace

QRegion nexus::roundedRegion(const QRect &rect, int radius)
{
    if (rect.isEmpty()) {
        return {};
    }
    const int r = std::clamp(radius, 0, std::min(rect.width(), rect.height()) / 2);
    QRegion region(rect.adjusted(0, r, 0, -r));
    for (int row = 0; row < r; ++row) {
        const double distance = r - row - 0.5;
        const int inset = r - int(std::lround(std::sqrt(double(r) * r - distance * distance)));
        const int width = rect.width() - 2 * inset;
        region += QRect(rect.left() + inset, rect.top() + row, width, 1);
        region += QRect(rect.left() + inset, rect.bottom() - row, width, 1);
    }
    return region;
}

SurfaceRegion::SurfaceRegion(QQuickItem *parent)
    : QQuickItem(parent)
{
}

SurfaceRegion::~SurfaceRegion()
{
    setTrackedWindow(nullptr);
}

void SurfaceRegion::setRadius(qreal radius)
{
    if (m_radius == radius) {
        return;
    }
    m_radius = radius;
    Q_EMIT radiusChanged();
}

void SurfaceRegion::setBlur(bool blur)
{
    if (m_blur == blur) {
        return;
    }
    m_blur = blur;
    Q_EMIT blurChanged();
}

bool SurfaceRegion::blurSupported()
{
    static const bool supported = KWindowEffects::isEffectAvailable(KWindowEffects::BlurBehind);
    return supported;
}

void SurfaceRegion::setInput(bool input)
{
    if (m_input == input) {
        return;
    }
    m_input = input;
    Q_EMIT inputChanged();
}

QRegion SurfaceRegion::region() const
{
    // The blur itself cannot fade, so it ends once the surface is mostly gone.
    constexpr qreal visibleOpacity = 0.4;
    qreal opacity = 1;
    for (const QQuickItem *item = this; item != nullptr; item = item->parentItem()) {
        opacity *= item->opacity();
    }
    if (!isVisible() || opacity < visibleOpacity) {
        return {};
    }
    const QRectF rect = mapRectToScene(boundingRect());
    const qreal scale = width() > 0 ? rect.width() / width() : 1;
    return nexus::roundedRegion(rect.toAlignedRect(), int(std::lround(m_radius * scale)));
}

void SurfaceRegion::itemChange(ItemChange change, const ItemChangeData &value)
{
    if (change == ItemSceneChange) {
        setTrackedWindow(value.window);
    }
    QQuickItem::itemChange(change, value);
}

void SurfaceRegion::setTrackedWindow(QQuickWindow *window)
{
    if (m_window == window) {
        return;
    }
    if (m_window != nullptr) {
        WindowRegions::of(m_window)->remove(this);
    }
    m_window = window;
    if (m_window != nullptr) {
        WindowRegions::of(m_window)->add(this);
    }
}

#include "surfaceregion.moc"
