#include "computerinfo.h"

#include "systemsample.h"

#include <QFileInfo>
#include <QStringList>
#include <QSysInfo>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace
{

QString meaningful(const QString &text)
{
    static const QStringList placeholders{u"To be filled by O.E.M."_s, u"System manufacturer"_s,
                                          u"System Product Name"_s,    u"Default string"_s,
                                          u"Not Specified"_s,          u"None"_s};
    const QString value = text.simplified();
    const bool placeholder = std::ranges::any_of(
        placeholders, [&](const QString &known) { return known.compare(value, Qt::CaseInsensitive) == 0; });
    return placeholder ? QString() : value;
}

} // namespace

QString joinModel(const QString &vendor, const QString &product)
{
    const QString maker = meaningful(vendor);
    const QString model = meaningful(product);
    return model.startsWith(maker, Qt::CaseInsensitive) ? model : (maker + u' ' + model).trimmed();
}

QString ComputerInfo::name()
{
    return QSysInfo::machineHostName();
}

QString ComputerInfo::model()
{
    const QString folder = u"/sys/class/dmi/id/"_s;
    return joinModel(QString::fromUtf8(readFile(folder + "sys_vendor"_L1)),
                     QString::fromUtf8(readFile(folder + "product_name"_L1)));
}

QString ComputerInfo::system()
{
    return QSysInfo::prettyProductName();
}

QString ComputerInfo::kernel()
{
    return QSysInfo::kernelVersion();
}

bool ComputerInfo::isLive()
{
    // Casper, which starts the live image, leaves this folder.
    return QFileInfo(u"/run/casper"_s).isDir();
}
