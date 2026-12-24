#include <QColor>
#include <QFile>
#include <QGuiApplication>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QTest>

#include <algorithm>
#include <cmath>
#include <memory>

using namespace Qt::StringLiterals;

/// The colour schemes for Plasma are made from the NEXUS palettes. This test
/// makes them again and compares them with the files in the repository.
class TestColorSchemes : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void matchPalettes_data()
    {
        QTest::addColumn<QString>("id");
        QTest::addColumn<QString>("palette");
        QTest::newRow("light") << "NexusLight" << "lightPalette";
        QTest::newRow("dark") << "NexusDark" << "darkPalette";
    }

    void matchPalettes()
    {
        QFETCH(QString, id);
        QFETCH(QString, palette);
        const QByteArray expected = scheme(id, load(palette), load(u"darkPalette"_s));
        QFile file(QStringLiteral(COLOR_SCHEMES) + u'/' + id + u".colors"_s);
        if (qEnvironmentVariableIsSet("NEXUS_UPDATE_COLOR_SCHEMES")) {
            QVERIFY(file.open(QIODevice::WriteOnly));
            QCOMPARE(file.write(expected), expected.size());
            QSKIP("Wrote the file again");
        }
        QVERIFY(file.open(QIODevice::ReadOnly));
        QVERIFY2(file.readAll() == expected,
                 "The palettes have changed. Run this test with NEXUS_UPDATE_COLOR_SCHEMES=1 and commit the files.");
    }

    void isReadable_data() { matchPalettes_data(); }

    // The message colours are not in the palette, so their contrast is
    // measured here. 4.5 is the limit of WCAG AA.
    void isReadable()
    {
        QFETCH(QString, palette);
        const Palette colors = load(palette);
        const Messages messages = messagesFor(colors);
        for (const QString &background : {u"surface"_s, u"background"_s}) {
            for (const QColor text : {messages.negative, messages.neutral, messages.positive, messages.visited,
                                      colors["textPrimary"], colors["textSecondary"], colors["accent"]}) {
                QVERIFY2(contrast(text, colors[background]) >= 4.5,
                         qPrintable(text.name() + " on "_L1 + background + ": "_L1 +
                                    QString::number(contrast(text, colors[background]))));
            }
        }
        QVERIFY(contrast(colors["onAccent"], colors["accent"]) >= 4.5);
    }

private:
    using Palette = QHash<QString, QColor>;

    struct Messages {
        QColor negative;
        QColor neutral;
        QColor positive;
        QColor visited;
    };

    static double luminance(const QColor &color)
    {
        const auto linear = [](double value) {
            return value <= 0.04045 ? value / 12.92 : std::pow((value + 0.055) / 1.055, 2.4);
        };
        return 0.2126 * linear(color.redF()) + 0.7152 * linear(color.greenF()) + 0.0722 * linear(color.blueF());
    }

    static double contrast(const QColor &one, const QColor &other)
    {
        const auto [low, high] = std::minmax({luminance(one), luminance(other)});
        return (high + 0.05) / (low + 0.05);
    }

    static Messages messagesFor(const Palette &colors)
    {
        if (colors["background"].lightnessF() < 0.5F) {
            return {.negative = "#ff8a80", .neutral = "#f2c14e", .positive = "#7bd88f", .visited = "#b9a2f0"};
        }
        return {.negative = "#b3261e", .neutral = "#8a5300", .positive = "#1b6e3c", .visited = "#6a4fa0"};
    }

    Palette load(const QString &name)
    {
        QQmlComponent component(&m_engine);
        component.setData(
            "import QtQml\nimport Nexus.UI\nQtObject { property var value: Theme." + name.toLatin1() + " }", QUrl());
        const std::unique_ptr<QObject> object(component.create());
        Palette palette;
        if (!object) {
            qWarning() << component.errorString();
            return palette;
        }
        const auto *source = object->property("value").value<QObject *>();
        for (int i = 0; i < source->metaObject()->propertyCount(); ++i) {
            const QMetaProperty property = source->metaObject()->property(i);
            if (property.metaType() == QMetaType::fromType<QColor>()) {
                palette.insert(QString::fromLatin1(property.name()), property.read(source).value<QColor>());
            }
        }
        return palette;
    }

    static QByteArray value(const QColor &color)
    {
        // Applications draw opaque windows, so transparency is left out.
        return QByteArray::number(color.red()) + ',' + QByteArray::number(color.green()) + ',' +
               QByteArray::number(color.blue());
    }

    /// A [Colors:...] group. KDE needs every key.
    static QByteArray group(const QByteArray &name, const Palette &colors, const QColor &normal,
                            const QColor &alternate)
    {
        const Messages messages = messagesFor(colors);
        return '[' + name + "]\nBackgroundAlternate=" + value(alternate) + "\nBackgroundNormal=" + value(normal) +
               "\nDecorationFocus=" + value(colors["focus"]) + "\nDecorationHover=" + value(colors["accent"]) +
               "\nForegroundActive=" + value(colors["accent"]) +
               "\nForegroundInactive=" + value(colors["textSecondary"]) +
               "\nForegroundLink=" + value(colors["accent"]) + "\nForegroundNegative=" + value(messages.negative) +
               "\nForegroundNeutral=" + value(messages.neutral) + "\nForegroundNormal=" + value(colors["textPrimary"]) +
               "\nForegroundPositive=" + value(messages.positive) + "\nForegroundVisited=" + value(messages.visited) +
               "\n\n";
    }

    static QByteArray scheme(const QString &id, const Palette &colors, const Palette &dark)
    {
        const bool isDark = id.endsWith("Dark"_L1);
        QByteArray text = "# Made from the palettes of Nexus.UI by tests/unit/background/tst_colorschemes.cpp.\n"
                          "# Do not edit. Run that test with NEXUS_UPDATE_COLOR_SCHEMES=1 instead.\n\n";
        text += "[ColorEffects:Disabled]\nColor=" + value(colors["controlBorder"]) +
                "\nColorAmount=0\nColorEffect=0\nContrastAmount=0.55\nContrastEffect=1\nIntensityAmount=0.1\n"
                "IntensityEffect=0\n\n";
        text += "[ColorEffects:Inactive]\nChangeSelectionColor=false\nColor=" + value(colors["controlBorder"]) +
                "\nColorAmount=0\nColorEffect=0\nContrastAmount=0\nContrastEffect=0\nEnable=false\n"
                "IntensityAmount=0\nIntensityEffect=0\n\n";
        text += group("Colors:Button", colors, colors["surface"], colors["accentSubtle"]);
        // Dark areas in both modes, for example the logout screen.
        text += group("Colors:Complementary", dark, dark["background"], dark["surface"]);
        text += group("Colors:Header", colors, colors["background"], colors["surface"]);
        text += group("Colors:Header][Inactive", colors, colors["background"], colors["surface"]);
        // Everything on the accent colour uses the text colour made for it.
        const QByteArray on = value(colors["onAccent"]);
        text += "[Colors:Selection]\nBackgroundAlternate=" + value(colors["accent"]) +
                "\nBackgroundNormal=" + value(colors["accent"]) + "\nDecorationFocus=" + value(colors["focus"]) +
                "\nDecorationHover=" + value(colors["accent"]) + "\n";
        for (const char *role :
             {"Active", "Inactive", "Link", "Negative", "Neutral", "Normal", "Positive", "Visited"}) {
            text += QByteArray("Foreground") + role + '=' + on + '\n';
        }
        text += '\n';
        text += group("Colors:Tooltip", colors, colors["surface"], colors["background"]);
        text += group("Colors:View", colors, colors["surface"], colors["background"]);
        text += group("Colors:Window", colors, colors["background"], colors["surfaceHover"]);
        text += "[General]\nColorScheme=" + id.toLatin1() + "\nName=NEXUS " + (isDark ? "Dark" : "Light") +
                "\nshadeSortColumn=true\n\n[KDE]\ncontrast=4\n\n";
        text += "[WM]\nactiveBackground=" + value(colors["background"]) +
                "\nactiveBlend=" + value(colors["textPrimary"]) + "\nactiveForeground=" + value(colors["textPrimary"]) +
                "\ninactiveBackground=" + value(colors["background"]) +
                "\ninactiveBlend=" + value(colors["textSecondary"]) +
                "\ninactiveForeground=" + value(colors["textSecondary"]) + '\n';
        return text;
    }

    QQmlEngine m_engine;
};

QTEST_MAIN(TestColorSchemes)
#include "tst_colorschemes.moc"
