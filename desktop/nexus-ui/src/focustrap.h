#pragma once

#include <QPointer>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>

/// Keeps the Tab key among the items below it while `active`. Used by dialogs
/// and menus. The trap that became active last wins.
class FocusTrap : public QQuickItem
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)

public:
    using QQuickItem::QQuickItem;

    [[nodiscard]] bool active() const { return m_active; }
    void setActive(bool active);

    /// Moves the focus to the next or previous item inside the trap.
    Q_INVOKABLE void moveFocus(bool forward);

    bool eventFilter(QObject *watched, QEvent *event) override;

Q_SIGNALS:
    void activeChanged();

protected:
    void itemChange(ItemChange change, const ItemChangeData &value) override;

private:
    void updateFilter();

    QPointer<QQuickWindow> m_filtered;
    bool m_active = false;
};
