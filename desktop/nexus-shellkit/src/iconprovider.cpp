#include "iconprovider.h"

#include <QIcon>
#include <QImage>
#include <QUrl>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace
{

/// Symbols such as those of Breeze are dark grey lines. On a dark surface they
/// need the opposite lightness. Icons with colours stay as they are.
QPixmap lightenedSymbol(const QPixmap &pixmap)
{
    constexpr int visibleAlpha = 32;
    constexpr int colourful = 40;
    constexpr int bright = 140;
    QImage image = pixmap.toImage().convertToFormat(QImage::Format_ARGB32);
    for (int y = 0; y < image.height(); ++y) {
        auto *line = reinterpret_cast<QRgb *>(image.scanLine(y));
        for (int x = 0; x < image.width(); ++x) {
            const auto [low, high] = std::minmax({qRed(line[x]), qGreen(line[x]), qBlue(line[x])});
            if (qAlpha(line[x]) >= visibleAlpha && (high - low > colourful || high > bright)) {
                return pixmap;
            }
            line[x] = qRgba(255 - qRed(line[x]), 255 - qGreen(line[x]), 255 - qBlue(line[x]), qAlpha(line[x]));
        }
    }
    return QPixmap::fromImage(image);
}

} // namespace

IconProvider::IconProvider()
    : QQuickImageProvider(QQuickImageProvider::Pixmap)
{
}

QPixmap IconProvider::requestPixmap(const QString &id, QSize *size, const QSize &requestedSize)
{
    constexpr int defaultSize = 64;
    const QSize wanted(requestedSize.width() > 0 ? requestedSize.width() : defaultSize,
                       requestedSize.height() > 0 ? requestedSize.height() : defaultSize);
    // A question mark in a name arrives encoded.
    const bool onDark = id.endsWith("?dark"_L1);
    const QString name = QUrl::fromPercentEncoding((onDark ? id.chopped(5) : id).toUtf8());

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
    if (onDark) {
        pixmap = lightenedSymbol(pixmap);
    }
    if (size != nullptr) {
        *size = pixmap.size();
    }
    return pixmap;
}
