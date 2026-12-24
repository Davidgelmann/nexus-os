#pragma once

#include <QImage>
#include <QQuickItem>
#include <QTimer>
#include <QUrl>

/// Shows the thumbnail of a picture, fitted into the item. Draws nothing until
/// `ready`, so the owner can show an icon in the meantime.
class Thumbnail : public QQuickItem
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(QUrl source READ source WRITE setSource NOTIFY sourceChanged)
    /// Changes with the file's content.
    Q_PROPERTY(QString version READ version WRITE setVersion NOTIFY versionChanged)
    Q_PROPERTY(bool ready READ ready NOTIFY readyChanged)

public:
    explicit Thumbnail(QQuickItem *parent = nullptr);

    [[nodiscard]] QUrl source() const { return m_source; }
    void setSource(const QUrl &source);
    [[nodiscard]] QString version() const { return m_version; }
    void setVersion(const QString &version);
    [[nodiscard]] bool ready() const { return !m_image.isNull(); }

Q_SIGNALS:
    void sourceChanged();
    void versionChanged();
    void readyChanged();

protected:
    QSGNode *updatePaintNode(QSGNode *node, UpdatePaintNodeData *data) override;
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;

private:
    void load();
    void setImage(const QImage &image);

    QUrl m_source;
    QString m_version;
    QImage m_image;
    bool m_imageChanged = false;
    /// Waits a moment, so items that only scroll past cost nothing.
    QTimer m_delay;
};
