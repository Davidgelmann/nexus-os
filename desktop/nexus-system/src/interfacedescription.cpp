#include "interfacedescription.h"

#include <QDir>
#include <QFile>
#include <QXmlStreamReader>

namespace
{
const QString resourceDir = QStringLiteral(":/nexus/interfaces/");
const QString sessionName = QStringLiteral("io.github.davidgelmann.Nexus1");
const QString recoveryName = QStringLiteral("io.github.davidgelmann.NexusRecovery1");
const QString recoveryService = QStringLiteral("Recovery");

void readMethod(QXmlStreamReader &xml, InterfaceDescription &description)
{
    InterfaceDescription::Method method;
    const QString name = xml.attributes().value(u"name").toString();
    while (xml.readNextStartElement()) {
        const QXmlStreamAttributes attributes = xml.attributes();
        // An argument of a method without a direction is an input.
        if (xml.name() == u"arg" && attributes.value(u"direction") != u"out") {
            method.inputNames.append(attributes.value(u"name").toString());
            method.inputTypes.append(attributes.value(u"type").toString());
        } else if (xml.name() == u"arg" && attributes.value(u"name") == u"job") {
            method.startsJob = true;
        }
        xml.skipCurrentElement();
    }
    description.methods.insert(name, method);
}

void readInterface(QXmlStreamReader &xml, InterfaceDescription &description)
{
    while (xml.readNextStartElement()) {
        const QXmlStreamAttributes attributes = xml.attributes();
        const QString name = attributes.value(u"name").toString();
        if (xml.name() == u"method") {
            readMethod(xml, description);
            continue;
        }
        if (xml.name() == u"property") {
            description.properties.insert(name, {.type = attributes.value(u"type").toString(),
                                                 .writable = attributes.value(u"access") != u"read"});
        } else if (xml.name() == u"signal") {
            description.signalNames.insert(name);
        }
        xml.skipCurrentElement();
    }
}
} // namespace

InterfaceDescription InterfaceDescription::load(const QString &service)
{
    if (!services().contains(service)) {
        return {};
    }
    InterfaceDescription description;
    description.systemBus = service == recoveryService;
    description.busName = description.systemBus ? recoveryName : sessionName;
    description.interface = description.systemBus ? recoveryName : sessionName + u'.' + service;
    // Object paths are the interface name with slashes.
    description.path = u'/' + QString(description.interface).replace(u'.', u'/');

    QFile file(resourceDir + description.interface + QStringLiteral(".xml"));
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    QXmlStreamReader xml(&file);
    bool found = false;
    if (xml.readNextStartElement()) {
        while (xml.readNextStartElement()) {
            if (xml.name() == u"interface" && xml.attributes().value(u"name") == description.interface) {
                found = true;
                readInterface(xml, description);
            } else {
                xml.skipCurrentElement();
            }
        }
    }
    if (!found || xml.hasError()) {
        return {};
    }
    return description;
}

QStringList InterfaceDescription::services()
{
    const QString prefix = sessionName + u'.';
    const QString suffix = QStringLiteral(".xml");
    QStringList names;
    const QStringList files = QDir(resourceDir).entryList(QDir::Files, QDir::Name);
    for (const QString &file : files) {
        const QString interface = file.chopped(suffix.size());
        if (interface == recoveryName) {
            names.append(recoveryService);
        } else if (interface.startsWith(prefix)) {
            names.append(interface.sliced(prefix.size()));
        }
    }
    return names;
}
