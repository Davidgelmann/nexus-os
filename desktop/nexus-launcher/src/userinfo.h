#pragma once

#include <QObject>
#include <QQmlEngine>

/// Name and picture of the person who is logged in. AccountsService knows both.
/// Without it, the name comes from the system's user list and the picture from
/// `~/.face`.
class UserInfo : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(QString name READ name NOTIFY changed)
    /// Path of an image, or empty.
    Q_PROPERTY(QString picture READ picture NOTIFY changed)

public:
    explicit UserInfo(QObject *parent = nullptr);

    [[nodiscard]] QString name() const { return m_name; }
    [[nodiscard]] QString picture() const { return m_picture; }

Q_SIGNALS:
    void changed();

private Q_SLOTS:
    void readAccount();

private:
    void set(const QString &name, const QString &picture);

    QString m_account;
    QString m_name;
    QString m_picture;
};
