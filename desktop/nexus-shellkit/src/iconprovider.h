#pragma once

#include <QQuickImageProvider>

/// Serves icons of the desktop's icon theme as `image://icon/NAME`. An
/// absolute path works too, because desktop files may contain one. Unknown
/// names give the generic application icon.
class IconProvider : public QQuickImageProvider
{
public:
    static constexpr auto Id = "icon";

    IconProvider();
    QPixmap requestPixmap(const QString &id, QSize *size, const QSize &requestedSize) override;
};
