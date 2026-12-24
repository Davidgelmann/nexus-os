#include "picturelimit.h"

#include <QImageReader>
#include <QLoggingCategory>

Q_LOGGING_CATEGORY(lcPicture, "nexus.background.picture")

bool PictureLimit::allows(const QUrl &picture, const QSize &screen) const
{
    const QSize size = QImageReader(picture.toLocalFile()).size();
    if (size.isEmpty()) {
        return true; // Unknown or damaged. The Image reports that itself.
    }
    constexpr double maximumPixels = 256.0 * 1024 * 1024 / 4;
    const QSizeF filled = QSizeF(size).scaled(QSizeF(screen), Qt::KeepAspectRatioByExpanding);
    if (filled.width() * filled.height() <= maximumPixels) {
        return true;
    }
    qCWarning(lcPicture) << "Not showing" << picture << "because its shape needs too much memory:" << size;
    return false;
}
