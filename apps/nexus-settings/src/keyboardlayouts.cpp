#include "keyboardlayouts.h"

#include <KConfig>
#include <KConfigGroup>

#include <QDBusMessage>
#include <QFile>
#include <QLoggingCategory>
#include <QXmlStreamReader>

#include <algorithm>
#include <utility>

using namespace Qt::StringLiterals;

Q_LOGGING_CATEGORY(lcKeyboard, "nexus.settings.keyboard")

namespace
{

QString toValue(const KeyboardLayout &layout)
{
    return layout.variant.isEmpty() ? layout.layout : layout.layout + u'|' + layout.variant;
}

struct Item {
    QString name;
    QString description;
};

/// Reads <configItem>, which names a layout or a variant.
Item readItem(QXmlStreamReader &xml)
{
    Item item;
    while (xml.readNextStartElement()) {
        if (xml.name() == "name"_L1) {
            item.name = xml.readElementText();
        } else if (xml.name() == "description"_L1) {
            item.description = xml.readElementText();
        } else {
            xml.skipCurrentElement();
        }
    }
    return item;
}

void readLayout(QXmlStreamReader &xml, QList<KeyboardLayouts::NamedLayout> &result)
{
    QString layout;
    while (xml.readNextStartElement()) {
        if (xml.name() == "configItem"_L1) {
            const Item item = readItem(xml);
            layout = item.name;
            result.append({.layout = {.layout = layout, .variant = {}}, .name = item.description});
        } else if (xml.name() == "variantList"_L1) {
            while (xml.readNextStartElement()) {
                while (xml.readNextStartElement()) {
                    const Item item = readItem(xml);
                    result.append({.layout = {.layout = layout, .variant = item.name}, .name = item.description});
                }
            }
        } else {
            xml.skipCurrentElement();
        }
    }
}

} // namespace

KeyboardLayouts::KeyboardLayouts(QObject *parent)
    : KeyboardLayouts(QDBusConnection::sessionBus(), u"kxkbrc"_s, u"/usr/share/X11/xkb/rules/evdev.xml"_s, parent)
{
}

KeyboardLayouts::KeyboardLayouts(const QDBusConnection &bus, QString configFile, QString rulesFile, QObject *parent)
    : QObject(parent)
    , m_bus(bus)
    , m_configFile(std::move(configFile))
    , m_rulesFile(std::move(rulesFile))
{
}

QList<KeyboardLayouts::NamedLayout> KeyboardLayouts::parseRules(QIODevice &file)
{
    QList<NamedLayout> result;
    QXmlStreamReader xml(&file);
    while (!xml.atEnd()) {
        if (xml.readNext() == QXmlStreamReader::StartElement && xml.name() == "layout"_L1) {
            readLayout(xml, result);
        }
    }
    if (xml.hasError()) {
        qCWarning(lcKeyboard) << "Cannot read the list of layouts:" << xml.errorString();
    }
    // "custom" stands for a file that the user has to write first.
    result.removeIf([](const NamedLayout &known) {
        return known.layout.layout.isEmpty() || known.name.isEmpty() || known.layout.layout == "custom"_L1;
    });
    std::ranges::stable_sort(result, [](const NamedLayout &one, const NamedLayout &other) {
        return one.name.localeAwareCompare(other.name) < 0;
    });
    return result;
}

void KeyboardLayouts::load()
{
    if (m_known.isEmpty()) {
        QFile file(m_rulesFile);
        if (file.open(QIODevice::ReadOnly)) {
            m_known = parseRules(file);
        } else {
            qCWarning(lcKeyboard) << "Cannot open" << m_rulesFile << file.errorString();
        }
        Q_EMIT availableChanged();
    }
    readConfig();
}

void KeyboardLayouts::readConfig()
{
    const KConfig config(m_configFile, KConfig::NoGlobals);
    const KConfigGroup group = config.group(u"Layout"_s);
    m_layouts.clear();
    if (group.readEntry("Use", false)) {
        // Read as text like KWin does: KConfig lists cannot hold one empty text.
        const QStringList layouts = group.readEntry("LayoutList", QString()).split(u',', Qt::SkipEmptyParts);
        const QStringList variants = group.readEntry("VariantList", QString()).split(u',');
        for (qsizetype i = 0; i < layouts.size(); ++i) {
            m_layouts.append({.layout = layouts.at(i), .variant = variants.value(i)});
        }
    }
    Q_EMIT layoutsChanged();
}

QString KeyboardLayouts::nameOf(const KeyboardLayout &layout) const
{
    const auto found = std::ranges::find_if(m_known, [&](const NamedLayout &known) { return known.layout == layout; });
    return found == m_known.end() ? toValue(layout) : found->name;
}

QVariantList KeyboardLayouts::layouts() const
{
    QVariantList result;
    for (const KeyboardLayout &layout : m_layouts) {
        result.append(QVariantMap{{u"value"_s, toValue(layout)}, {u"label"_s, nameOf(layout)}});
    }
    return result;
}

QVariantList KeyboardLayouts::available() const
{
    QVariantList result;
    for (const NamedLayout &known : m_known) {
        result.append(QVariantMap{{u"value"_s, toValue(known.layout)},
                                  {u"label"_s, known.name},
                                  {u"detail"_s, known.layout.variant.isEmpty()
                                                    ? known.layout.layout
                                                    : known.layout.layout + u" · "_s + known.layout.variant}});
    }
    return result;
}

void KeyboardLayouts::add(const QString &value)
{
    const auto known =
        std::ranges::find_if(m_known, [&](const NamedLayout &named) { return toValue(named.layout) == value; });
    if (known == m_known.end() || full() || m_layouts.contains(known->layout)) {
        return;
    }
    QList<KeyboardLayout> layouts = m_layouts;
    layouts.append(known->layout);
    save(layouts);
}

void KeyboardLayouts::remove(int index)
{
    if (index < 0 || index >= m_layouts.size() || m_layouts.size() < 2) {
        return;
    }
    QList<KeyboardLayout> layouts = m_layouts;
    layouts.removeAt(index);
    save(layouts);
}

void KeyboardLayouts::move(int from, int to)
{
    if (from < 0 || to < 0 || from >= m_layouts.size() || to >= m_layouts.size() || from == to) {
        return;
    }
    QList<KeyboardLayout> layouts = m_layouts;
    layouts.move(from, to);
    save(layouts);
}

void KeyboardLayouts::save(const QList<KeyboardLayout> &layouts)
{
    QStringList names;
    QStringList variants;
    for (const KeyboardLayout &layout : layouts) {
        names.append(layout.layout);
        variants.append(layout.variant);
    }
    KConfig config(m_configFile, KConfig::NoGlobals);
    KConfigGroup group = config.group(u"Layout"_s);
    group.writeEntry("Use", true);
    group.writeEntry("LayoutList", names.join(u','));
    group.writeEntry("VariantList", variants.join(u','));
    // Short names that belong to the old list, if Plasma's settings wrote any.
    group.deleteEntry("DisplayNames");
    if (!config.sync()) {
        qCWarning(lcKeyboard) << "Cannot save" << config.name();
        Q_EMIT failed(tr("The keyboard layouts could not be saved. Check that your settings folder can be written."));
        readConfig();
        return;
    }
    m_layouts = layouts;
    Q_EMIT layoutsChanged();
    m_bus.send(QDBusMessage::createSignal(u"/Layouts"_s, u"org.kde.keyboard"_s, u"reloadConfig"_s));
}
