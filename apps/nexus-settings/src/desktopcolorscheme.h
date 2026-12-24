#pragma once

#include <QObject>
#include <QQmlEngine>

#include <optional>

/// Switches KDE applications between light and dark with Plasma's own program.
/// Applications that ask the desktop portal, such as GTK ones and Firefox, get
/// the same preference from there.
class DesktopColorScheme : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(bool available READ available CONSTANT)

public:
    explicit DesktopColorScheme(QObject *parent = nullptr);
    /// `program` is an absolute path, or empty when it is not installed.
    explicit DesktopColorScheme(QString program, QObject *parent = nullptr);

    [[nodiscard]] bool available() const { return !m_program.isEmpty(); }
    Q_INVOKABLE void apply(bool dark);

Q_SIGNALS:
    void applied();
    void failed(const QString &message);

private:
    void applyNext();

    QString m_program;
    bool m_running = false;
    /// Chosen while the program was busy with the last choice.
    std::optional<bool> m_next;
};
