#pragma once

#include <QObject>
#include <QQmlEngine>
#include <QVariantList>

/// Which application opens web pages, folders, pictures and so on. Stored where
/// every desktop looks: `mimeapps.list`, and `kdeglobals` for the terminal,
/// which has no MIME type.
class DefaultApplications : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    /// { id, label, symbol, current, icon, options: [{ value, label }] }, after
    /// load(). `current` is a desktop file ID without ".desktop", or empty.
    Q_PROPERTY(QVariantList roles READ roles NOTIFY rolesChanged)

public:
    using QObject::QObject;

    [[nodiscard]] QVariantList roles() const { return m_roles; }

    Q_INVOKABLE void load();
    /// Uses `application` for everything in the role that it can open.
    Q_INVOKABLE void setDefault(const QString &role, const QString &application);

Q_SIGNALS:
    void rolesChanged();
    void failed(const QString &message);

private:
    QVariantList m_roles;
};
