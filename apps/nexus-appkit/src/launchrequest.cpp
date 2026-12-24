#include "launchrequest.h"

LaunchRequest &LaunchRequest::instance()
{
    static LaunchRequest request;
    return request;
}

LaunchRequest *LaunchRequest::create(QQmlEngine * /*qmlEngine*/, QJSEngine * /*jsEngine*/)
{
    // The engine must not delete the static object.
    QJSEngine::setObjectOwnership(&instance(), QJSEngine::CppOwnership);
    return &instance();
}

void LaunchRequest::set(const QString &page, const QStringList &arguments, const QString &directory)
{
    m_page = page;
    m_arguments = arguments;
    m_directory = directory;
    Q_EMIT changed();
}
