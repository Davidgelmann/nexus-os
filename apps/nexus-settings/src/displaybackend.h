#pragma once

#include "displayconfig.h"

#include <QObject>

/// Reads and changes the displays of the running session. Behind an interface,
/// because the real one needs a compositor.
class DisplayBackend : public QObject
{
    Q_OBJECT

public:
    using QObject::QObject;

    /// Answers with `loaded` or `unavailable`.
    virtual void load() = 0;
    /// Answers with `applied`.
    virtual void apply(const DisplayConfig &config) = 0;

Q_SIGNALS:
    void loaded(const DisplayConfig &config);
    void unavailable(const QString &reason);
    /// `error` is empty when it worked.
    void applied(const QString &error);
    /// Something else changed the displays, or one was plugged in.
    void changed();
};
