#pragma once

#include <QImage>
#include <QQuickPaintedItem>

/// An image file cut to a circle. Drawn without shaders, so it also works
/// without a GPU.
class RoundPicture : public QQuickPaintedItem
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(QString path READ path WRITE setPath NOTIFY pathChanged)
    /// False without a file and for a file that is not a picture.
    Q_PROPERTY(bool available READ available NOTIFY pathChanged)

public:
    using QQuickPaintedItem::QQuickPaintedItem;

    [[nodiscard]] QString path() const { return m_path; }
    void setPath(const QString &path);
    [[nodiscard]] bool available() const { return !m_image.isNull(); }

    void paint(QPainter *painter) override;

Q_SIGNALS:
    void pathChanged();

private:
    QString m_path;
    QImage m_image;
};
