#pragma once

#include <QHash>
#include <QSet>
#include <QString>
#include <QStringList>

/// Where a service lives and what it offers, read from system/interfaces.
struct InterfaceDescription {
    struct Property {
        QString type;
        bool writable = false;
    };
    struct Method {
        QStringList inputNames;
        QStringList inputTypes;
        /// Returns the ID of a job that goes on after the reply.
        bool startsJob = false;
    };

    bool systemBus = false;
    QString busName;
    QString path;
    QString interface;
    QHash<QString, Property> properties;
    QHash<QString, Method> methods;
    QSet<QString> signalNames;

    /// False if there is no such service.
    [[nodiscard]] bool isValid() const { return !interface.isEmpty(); }

    /// `service` is the short name, such as "Network" or "Recovery".
    [[nodiscard]] static InterfaceDescription load(const QString &service);
    /// The short names of all services.
    [[nodiscard]] static QStringList services();
};
