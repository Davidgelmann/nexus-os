#pragma once

#include <QObject>
#include <QQmlEngine>
#include <QSettings>
#include <QStringList>

/// The user's preferences, kept in nexus-os/NexusTerminal.conf. Values from the
/// file are checked.
class TerminalSettings : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    /// In pixels, like all sizes of Nexus.UI.
    Q_PROPERTY(int fontSize READ fontSize WRITE setFontSize NOTIFY fontSizeChanged)
    Q_PROPERTY(QString fontFamily READ fontFamily WRITE setFontFamily NOTIFY fontFamilyChanged)
    Q_PROPERTY(int scrollbackLines READ scrollbackLines WRITE setScrollbackLines NOTIFY scrollbackLinesChanged)
    Q_PROPERTY(CursorShape cursorShape READ cursorShape WRITE setCursorShape NOTIFY cursorShapeChanged)
    Q_PROPERTY(int minimumFontSize READ minimumFontSize CONSTANT)
    Q_PROPERTY(int maximumFontSize READ maximumFontSize CONSTANT)

public:
    enum CursorShape {
        Block,
        Underline,
        Bar,
    };
    Q_ENUM(CursorShape)

    static constexpr int MinimumFontSize = 8;
    static constexpr int MaximumFontSize = 40;
    static constexpr int MaximumScrollback = 100000;

    explicit TerminalSettings(QObject *parent = nullptr);

    [[nodiscard]] int fontSize() const { return m_fontSize; }
    void setFontSize(int size);
    [[nodiscard]] QString fontFamily() const { return m_fontFamily; }
    void setFontFamily(const QString &family);
    [[nodiscard]] int scrollbackLines() const { return m_scrollbackLines; }
    void setScrollbackLines(int lines);
    [[nodiscard]] CursorShape cursorShape() const { return m_cursorShape; }
    void setCursorShape(CursorShape shape);
    [[nodiscard]] int minimumFontSize() const { return MinimumFontSize; }
    [[nodiscard]] int maximumFontSize() const { return MaximumFontSize; }

    /// Installed fonts whose characters all have the same width.
    Q_INVOKABLE [[nodiscard]] QStringList monospaceFamilies() const;

Q_SIGNALS:
    void fontSizeChanged();
    void fontFamilyChanged();
    void scrollbackLinesChanged();
    void cursorShapeChanged();

private:
    void store(const QString &key, const QVariant &value);
    [[nodiscard]] int readNumber(const QString &key, int fallback, int minimum, int maximum) const;

    QSettings m_file;
    int m_fontSize = 14;
    QString m_fontFamily;
    int m_scrollbackLines = 10000;
    CursorShape m_cursorShape = Block;
};
