#pragma once

#include <KFileItem>
#include <KIO/DirectorySizeJob>

#include <QObject>
#include <QPointer>
#include <QQmlEngine>
#include <QUrl>
#include <QVariantList>

/// What the properties dialog shows about one or more items. The size of
/// folders is counted in the background and grows while it is counted.
class FileProperties : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    /// Setting this reads the items. An empty list stops counting.
    Q_PROPERTY(QList<QUrl> urls READ urls WRITE setUrls NOTIFY changed)
    Q_PROPERTY(QString name READ name NOTIFY changed)
    Q_PROPERTY(QString iconName READ iconName NOTIFY changed)
    /// { label, value } objects. Everything but the size.
    Q_PROPERTY(QVariantList rows READ rows NOTIFY changed)
    Q_PROPERTY(QString sizeText READ sizeText NOTIFY sizeChanged)
    Q_PROPERTY(bool counting READ counting NOTIFY sizeChanged)

public:
    using QObject::QObject;
    ~FileProperties() override;
    Q_DISABLE_COPY_MOVE(FileProperties)

    [[nodiscard]] QList<QUrl> urls() const { return m_urls; }
    void setUrls(const QList<QUrl> &urls);
    [[nodiscard]] QString name() const { return m_name; }
    [[nodiscard]] QString iconName() const { return m_iconName; }
    [[nodiscard]] QVariantList rows() const { return m_rows; }
    [[nodiscard]] QString sizeText() const { return m_sizeText; }
    [[nodiscard]] bool counting() const { return !m_job.isNull(); }

    /// "Read and write" and so on for one class of users.
    [[nodiscard]] static QString accessText(int bits, bool folder);

Q_SIGNALS:
    void changed();
    void sizeChanged();

private:
    void describe(const KFileItem &item);
    void addRow(const QString &label, const QString &value);
    void startCounting(const KFileItemList &items);
    void updateSize(bool complete);
    void stop();

    QList<QUrl> m_urls;
    QString m_name;
    QString m_iconName;
    QVariantList m_rows;
    QString m_sizeText;
    QPointer<KIO::DirectorySizeJob> m_job;
};
