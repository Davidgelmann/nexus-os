#include "focustrap.h"

#include <QKeyEvent>

void FocusTrap::setActive(bool active)
{
    if (m_active == active) {
        return;
    }
    m_active = active;
    updateFilter();
    Q_EMIT activeChanged();
}

void FocusTrap::moveFocus(bool forward)
{
    if (window() == nullptr) {
        return;
    }
    const QQuickItem *start = window()->activeFocusItem();
    if (start == nullptr || !isAncestorOf(start)) {
        start = this;
    }
    // The chain runs through the whole window and returns to its start.
    const QQuickItem *item = start;
    constexpr int longestChain = 10000;
    for (int step = 0; step < longestChain; ++step) {
        QQuickItem *next = const_cast<QQuickItem *>(item)->nextItemInFocusChain(forward);
        if (next == nullptr || next == start) {
            return;
        }
        if (isAncestorOf(next)) {
            next->forceActiveFocus(forward ? Qt::TabFocusReason : Qt::BacktabFocusReason);
            return;
        }
        item = next;
    }
}

bool FocusTrap::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() == QEvent::KeyPress) {
        const auto *key = static_cast<QKeyEvent *>(event);
        const bool other = (key->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier)) != 0;
        if (!other && (key->key() == Qt::Key_Tab || key->key() == Qt::Key_Backtab)) {
            moveFocus(key->key() == Qt::Key_Tab && (key->modifiers() & Qt::ShiftModifier) == 0);
            return true;
        }
    }
    return QQuickItem::eventFilter(watched, event);
}

void FocusTrap::itemChange(ItemChange change, const ItemChangeData &value)
{
    if (change == ItemSceneChange) {
        updateFilter();
    }
    QQuickItem::itemChange(change, value);
}

void FocusTrap::updateFilter()
{
    if (m_filtered != nullptr) {
        m_filtered->removeEventFilter(this);
    }
    m_filtered = m_active ? window() : nullptr;
    if (m_filtered != nullptr) {
        // The filter installed last is asked first.
        m_filtered->installEventFilter(this);
    }
}
