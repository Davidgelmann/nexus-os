#include "applicationid.h"

#include <QRegularExpression>

using namespace Qt::StringLiterals;

bool applicationid::isValid(const QString &id)
{
    static const QRegularExpression pattern(uR"(\A[A-Za-z0-9_][A-Za-z0-9._+-]{1,253}\z)"_s);
    return pattern.match(id).hasMatch() && !id.contains(".."_L1);
}

QString applicationid::key(const QString &componentId)
{
    return componentId.endsWith(".desktop"_L1) ? componentId.chopped(8) : componentId;
}

QString applicationid::fromRequest(const QString &text)
{
    // Not QUrl: it changes the host part of an address to lower case.
    QString id = text;
    if (id.startsWith("appstream:"_L1, Qt::CaseInsensitive)) {
        id.remove(0, 10);
        if (id.startsWith("//"_L1)) {
            id.remove(0, 2);
        }
        if (id.endsWith(u'/')) {
            id.chop(1);
        }
    }
    return isValid(id) ? key(id) : QString();
}
