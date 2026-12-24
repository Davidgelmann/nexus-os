#pragma once

#include <QImage>
#include <QNetworkReply>
#include <QPointer>
#include <QQmlEngine>
#include <QQuickPaintedItem>
#include <QUrl>

/// A picture from the internet, such as a screenshot. It is only fetched over
/// https and has limits on its size, because the address and the file come
/// from strangers. Nothing is sent before `source` is set.
class RemoteImage : public QQuickPaintedItem
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(QUrl source READ source WRITE setSource NOTIFY sourceChanged)
    Q_PROPERTY(Status status READ status NOTIFY statusChanged)
    /// Width divided by height, or 0 before the picture is there.
    Q_PROPERTY(double aspectRatio READ aspectRatio NOTIFY statusChanged)
    Q_PROPERTY(double radius READ radius WRITE setRadius NOTIFY radiusChanged)

public:
    enum Status {
        Empty,
        Loading,
        Ready,
        Failed,
    };
    Q_ENUM(Status)

    static constexpr qint64 MaximumBytes = 8LL * 1024 * 1024;

    explicit RemoteImage(QQuickItem *parent = nullptr);
    ~RemoteImage() override;

    [[nodiscard]] QUrl source() const { return m_source; }
    void setSource(const QUrl &source);
    [[nodiscard]] Status status() const { return m_status; }
    [[nodiscard]] double aspectRatio() const;
    [[nodiscard]] double radius() const { return m_radius; }
    void setRadius(double radius);

    void paint(QPainter *painter) override;

Q_SIGNALS:
    void sourceChanged();
    void statusChanged();
    void radiusChanged();

private:
    void fetch();
    void stop();
    void decode(const QByteArray &data);
    void setStatus(Status status);

    QUrl m_source;
    Status m_status = Empty;
    double m_radius = 0;
    QImage m_image;
    QPointer<QNetworkReply> m_reply;
    int m_generation = 0;
};
