#pragma once

#include <QObject>
#include <QPointer>
#include <QQmlEngine>
#include <QQuickWindow>

/// Tells whether a window can be seen. On Wayland a program does not learn that
/// its window was minimised, only that the compositor wants no more pictures.
class ExposureWatch : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(QQuickWindow *window READ window WRITE setWindow NOTIFY windowChanged)
    Q_PROPERTY(bool exposed READ isExposed NOTIFY exposedChanged)

public:
    using QObject::QObject;

    [[nodiscard]] QQuickWindow *window() const { return m_window; }
    void setWindow(QQuickWindow *window);
    [[nodiscard]] bool isExposed() const { return m_exposed; }

    bool eventFilter(QObject *watched, QEvent *event) override;

Q_SIGNALS:
    void windowChanged();
    void exposedChanged();

private:
    void update();

    QPointer<QQuickWindow> m_window;
    bool m_exposed = false;
};
