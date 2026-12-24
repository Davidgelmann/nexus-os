#pragma once

#include "store.h"

#include <QObject>
#include <QQmlEngine>
#include <QVariantList>

/// Everything that an application's page shows, for the source chosen there.
class ApplicationDetails : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(Store *store READ store WRITE setStore NOTIFY storeChanged REQUIRED)
    Q_PROPERTY(QString key READ key WRITE setKey NOTIFY keyChanged)
    Q_PROPERTY(bool known READ known NOTIFY changed)
    Q_PROPERTY(bool loading READ loading NOTIFY changed)
    Q_PROPERTY(QString name READ name NOTIFY changed)
    Q_PROPERTY(QString summary READ summary NOTIFY changed)
    Q_PROPERTY(QString iconName READ iconName NOTIFY changed)
    Q_PROPERTY(QString developer READ developer NOTIFY changed)
    Q_PROPERTY(QString homepage READ homepage NOTIFY changed)
    /// The server alone, so nobody has to read an address to find it.
    Q_PROPERTY(QString homepageHost READ homepageHost NOTIFY changed)
    Q_PROPERTY(QString screenshotHost READ screenshotHost NOTIFY changed)
    Q_PROPERTY(QString license READ license NOTIFY changed)
    Q_PROPERTY(QString version READ version NOTIFY changed)
    /// 0 while unknown.
    Q_PROPERTY(qint64 downloadBytes READ downloadBytes NOTIFY changed)
    Q_PROPERTY(qint64 installedBytes READ installedBytes NOTIFY changed)
    Q_PROPERTY(QString released READ released NOTIFY changed)
    Q_PROPERTY(QVariantList description READ description NOTIFY changed)
    Q_PROPERTY(QVariantList screenshots READ screenshots NOTIFY changed)

    /// Sources that offer the application, "flatpak" or "ubuntu".
    Q_PROPERTY(QStringList sources READ sources NOTIFY changed)
    /// The chosen one. Starts with the source it is installed from.
    Q_PROPERTY(QString source READ source WRITE setSource NOTIFY changed)
    Q_PROPERTY(bool sourceReady READ sourceReady NOTIFY changed)
    /// Installed from the chosen source.
    Q_PROPERTY(bool installed READ installed NOTIFY changed)
    Q_PROPERTY(QString desktopId READ desktopId NOTIFY changed)

    /// The waiting or running job of this application, or 0.
    Q_PROPERTY(int job READ job NOTIFY jobChanged)
    Q_PROPERTY(double jobFraction READ jobFraction NOTIFY jobChanged)
    Q_PROPERTY(QString jobStage READ jobStage NOTIFY jobChanged)
    Q_PROPERTY(bool jobCancellable READ jobCancellable NOTIFY jobChanged)

    /// Effects of removing it. See planRemoval().
    Q_PROPERTY(bool planning READ planning NOTIFY planChanged)
    Q_PROPERTY(QStringList alsoRemoved READ alsoRemoved NOTIFY planChanged)
    Q_PROPERTY(QStringList essential READ essential NOTIFY planChanged)
    Q_PROPERTY(QString planError READ planError NOTIFY planChanged)

public:
    using QObject::QObject;

    [[nodiscard]] Store *store() const { return m_store; }
    void setStore(Store *store);
    [[nodiscard]] QString key() const { return m_key; }
    void setKey(const QString &key);
    [[nodiscard]] bool known() const { return m_known; }
    [[nodiscard]] bool loading() const { return m_loading; }
    [[nodiscard]] QString name() const { return m_entry.name; }
    [[nodiscard]] QString summary() const { return m_entry.summary; }
    [[nodiscard]] QString iconName() const { return m_entry.icon; }
    [[nodiscard]] QString developer() const { return m_texts.developer; }
    [[nodiscard]] QString homepage() const;
    [[nodiscard]] QString homepageHost() const;
    [[nodiscard]] QString screenshotHost() const;
    [[nodiscard]] QString license() const;
    [[nodiscard]] QString version() const;
    [[nodiscard]] qint64 downloadBytes() const { return qint64(m_details.downloadBytes); }
    [[nodiscard]] qint64 installedBytes() const { return qint64(m_details.installedBytes); }
    [[nodiscard]] QString released() const;
    [[nodiscard]] QVariantList description() const { return m_texts.description; }
    [[nodiscard]] QVariantList screenshots() const { return m_texts.screenshots; }
    [[nodiscard]] QStringList sources() const;
    [[nodiscard]] QString source() const { return m_source; }
    void setSource(const QString &source);
    [[nodiscard]] bool sourceReady() const;
    [[nodiscard]] bool installed() const;
    [[nodiscard]] QString desktopId() const;
    [[nodiscard]] int job() const;
    [[nodiscard]] double jobFraction() const;
    [[nodiscard]] QString jobStage() const;
    [[nodiscard]] bool jobCancellable() const;
    [[nodiscard]] bool planning() const { return m_planning; }
    [[nodiscard]] QStringList alsoRemoved() const { return m_plan.packages; }
    [[nodiscard]] QStringList essential() const { return m_plan.essential; }
    [[nodiscard]] QString planError() const;

    /// Finds out what removing the application would do.
    Q_INVOKABLE void planRemoval();

Q_SIGNALS:
    void storeChanged();
    void keyChanged();
    void changed();
    void jobChanged();
    void planChanged();

private:
    void readEntry();
    void chooseSource();
    void load();
    void combine(const EntryTexts &extra);

    Store *m_store = nullptr;
    QString m_key;
    QString m_source;
    /// By the person, so it stays.
    bool m_chosen = false;
    Entry m_entry;
    bool m_known = false;
    bool m_loading = false;
    bool m_installed = false;
    EntryTexts m_texts;
    OfferDetails m_details;
    bool m_planning = false;
    RemovalPlan m_plan;
    /// Answers to older questions are ignored.
    int m_question = 0;
    int m_planQuestion = 0;
};
