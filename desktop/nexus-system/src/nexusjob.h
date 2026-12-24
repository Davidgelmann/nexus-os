#pragma once

#include "nexusservice.h"

#include <QObject>
#include <QPointer>
#include <QQmlEngine>
#include <QQmlParserStatus>

/// Follows one job of a service. Set `jobId` to what the method returned. It
/// does not matter if the job has ended by then: `finished` still follows once.
/// A job that the service does not know ends with the error "NotFound".
class NexusJob : public QObject, public QQmlParserStatus
{
    Q_OBJECT
    Q_INTERFACES(QQmlParserStatus)
    QML_ELEMENT

    Q_PROPERTY(NexusService *service READ service WRITE setService NOTIFY serviceChanged)
    Q_PROPERTY(QString jobId READ jobId WRITE setJobId NOTIFY jobIdChanged)
    /// 0..1, or -1 while unknown.
    Q_PROPERTY(double fraction READ fraction NOTIFY fractionChanged)
    /// Short text of the service about the current step.
    Q_PROPERTY(QString stage READ stage NOTIFY stageChanged)
    Q_PROPERTY(bool running READ isRunning NOTIFY runningChanged)

public:
    explicit NexusJob(QObject *parent = nullptr);

    [[nodiscard]] NexusService *service() const { return m_service; }
    void setService(NexusService *service);
    [[nodiscard]] QString jobId() const { return m_jobId; }
    void setJobId(const QString &jobId);
    [[nodiscard]] double fraction() const { return m_fraction; }
    [[nodiscard]] QString stage() const { return m_stage; }
    [[nodiscard]] bool isRunning() const { return m_running; }

    void classBegin() override {}
    void componentComplete() override;

Q_SIGNALS:
    void serviceChanged();
    void jobIdChanged();
    void fractionChanged();
    void stageChanged();
    void runningChanged();
    /// `error` is empty on success, otherwise a short name such as "Cancelled".
    void finished(bool success, const QString &error, const QString &message);

private:
    void follow();
    void update(const NexusService::JobState &state, bool running);
    void end(const NexusService::JobState &state);
    void endLater(const NexusService::JobState &state);
    void giveUpIfUnknown();
    void onNotified(const QString &name, const QJSValue &args);
    void onLost();

    QPointer<NexusService> m_service;
    QString m_jobId;
    double m_fraction = -1;
    QString m_stage;
    bool m_running = false;
    bool m_complete = false;
    // The result of this job is reported or on its way.
    bool m_ended = false;
    // Counts changes of the followed job, so that a late report is dropped.
    int m_generation = 0;
};
