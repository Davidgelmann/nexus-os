#include "exposurewatch.h"

#include <QEvent>

void ExposureWatch::setWindow(QQuickWindow *window)
{
    if (m_window == window) {
        return;
    }
    if (m_window) {
        m_window->removeEventFilter(this);
    }
    m_window = window;
    if (m_window) {
        m_window->installEventFilter(this);
    }
    Q_EMIT windowChanged();
    update();
}

bool ExposureWatch::eventFilter(QObject *watched, QEvent *event)
{
    // The window has its new state before it gets the event.
    if (watched == m_window && event->type() == QEvent::Expose) {
        update();
    }
    return QObject::eventFilter(watched, event);
}

void ExposureWatch::update()
{
    const bool exposed = m_window && m_window->isExposed();
    if (m_exposed != exposed) {
        m_exposed = exposed;
        Q_EMIT exposedChanged();
    }
}
