#pragma once

#include <QDBusConnection>
#include <QObject>
#include <QQmlEngine>
#include <QVariantList>

class QIODevice;

/// A keyboard layout as xkeyboard-config names it, for example "de" with the
/// variant "nodeadkeys". The variant can be empty.
struct KeyboardLayout {
    QString layout;
    QString variant;

    bool operator==(const KeyboardLayout &) const = default;
};

/// The keyboard layouts that KWin uses, from its file `kxkbrc`. KWin reads the
/// file again when it gets the signal org.kde.keyboard.reloadConfig.
class KeyboardLayouts : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    /// { value, label } of the layouts in use. The first one is used after login.
    /// Empty: KWin uses the layout of the system.
    Q_PROPERTY(QVariantList layouts READ layouts NOTIFY layoutsChanged)
    /// { value, label, detail } of every layout that can be added, after load().
    Q_PROPERTY(QVariantList available READ available NOTIFY availableChanged)
    Q_PROPERTY(bool full READ full NOTIFY layoutsChanged)

public:
    /// XKB cannot hold more at the same time.
    static constexpr int MaximumLayouts = 4;

    explicit KeyboardLayouts(QObject *parent = nullptr);
    KeyboardLayouts(const QDBusConnection &bus, QString configFile, QString rulesFile, QObject *parent = nullptr);

    [[nodiscard]] QVariantList layouts() const;
    [[nodiscard]] QVariantList available() const;
    [[nodiscard]] bool full() const { return m_layouts.size() >= MaximumLayouts; }

    /// Reads the names of the layouts and the user's choice.
    Q_INVOKABLE void load();
    /// `value` is a value from `available`.
    Q_INVOKABLE void add(const QString &value);
    /// The last layout cannot be removed.
    Q_INVOKABLE void remove(int index);
    Q_INVOKABLE void move(int from, int to);

    struct NamedLayout {
        KeyboardLayout layout;
        QString name;
    };
    /// Reads the layouts of an xkeyboard-config rules file, sorted by name.
    [[nodiscard]] static QList<NamedLayout> parseRules(QIODevice &file);

Q_SIGNALS:
    void layoutsChanged();
    void availableChanged();
    void failed(const QString &message);

private:
    void readConfig();
    void save(const QList<KeyboardLayout> &layouts);
    [[nodiscard]] QString nameOf(const KeyboardLayout &layout) const;

    QDBusConnection m_bus;
    QString m_configFile;
    QString m_rulesFile;
    QList<KeyboardLayout> m_layouts;
    QList<NamedLayout> m_known;
};
