#include "iconprovider.h"

#include <QIcon>
#include <QUrl>

IconProvider::IconProvider()
    : QQuickImageProvider(QQuickImageProvider::Pixmap)
{
}

QPixmap IconProvider::requestPixmap(const QString &id, QSize *size, const QSize &requestedSize)
{
    constexpr int defaultSize = 64;
    const QSize wanted(requestedSize.width() > 0 ? requestedSize.width() : defaultSize,
                       requestedSize.height() > 0 ? requestedSize.height() : defaultSize);
    const QString name = QUrl::fromPercentEncoding(id.toUtf8());

    QIcon icon = name.startsWith(u'/') ? QIcon(name) : QIcon::fromTheme(name);
    // A file that cannot be read still gives a QIcon that is not null.
    if (icon.isNull() || icon.pixmap(wanted, 1.0).isNull()) {
        icon = QIcon::fromTheme(QStringLiteral("application-x-executable"));
    }
    // The requested size already includes the screen's scale factor.
    QPixmap pixmap = icon.pixmap(wanted, 1.0);
    if (pixmap.isNull()) {
        pixmap = QPixmap(wanted);
        pixmap.fill(Qt::transparent);
    }
    if (size != nullptr) {
        *size = pixmap.size();
    }
    return pixmap;
}
