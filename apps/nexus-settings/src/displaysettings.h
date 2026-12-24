#pragma once

#include "displaybackend.h"

#include <QQmlEngine>
#include <QTimer>
#include <QVariantList>

#include <chrono>

/// Edits the displays. Changes are collected until apply(). After that the user
/// has 15 seconds to keep them, or the old settings come back, because a wrong
/// setting can leave nothing to see.
class DisplaySettings : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(bool ready READ ready NOTIFY stateChanged)
    /// Why the displays cannot be read, or empty.
    Q_PROPERTY(QString unavailableReason READ unavailableReason NOTIFY stateChanged)
    /// There are changes to apply.
    Q_PROPERTY(bool modified READ modified NOTIFY displaysChanged)
    Q_PROPERTY(bool applying READ applying NOTIFY stateChanged)
    /// The user has to say whether the new settings are good.
    Q_PROPERTY(bool confirming READ confirming NOTIFY stateChanged)
    Q_PROPERTY(int secondsLeft READ secondsLeft NOTIFY secondsLeftChanged)
    /// One object for each connected display. See describe().
    Q_PROPERTY(QVariantList displays READ displays NOTIFY displaysChanged)

public:
    static constexpr int ConfirmSeconds = 15;
    /// How often the old settings are tried when they cannot be restored.
    static constexpr int RevertAttempts = 3;

    explicit DisplaySettings(QObject *parent = nullptr);
    /// Takes ownership of `backend`.
    explicit DisplaySettings(DisplayBackend *backend, QObject *parent = nullptr);

    [[nodiscard]] bool ready() const { return m_ready; }
    [[nodiscard]] QString unavailableReason() const { return m_unavailableReason; }
    [[nodiscard]] bool modified() const { return m_edited != m_current; }
    [[nodiscard]] bool applying() const { return m_step == Step::Applying || m_step == Step::Reverting; }
    [[nodiscard]] bool confirming() const { return m_step == Step::Confirming; }
    [[nodiscard]] int secondsLeft() const { return m_secondsLeft; }
    [[nodiscard]] QVariantList displays() const;
    [[nodiscard]] const DisplayConfig &config() const { return m_edited; }

    /// How long the display service may take for a change.
    void setAnswerLimit(std::chrono::milliseconds limit) { m_answerLimit.setInterval(limit); }

    Q_INVOKABLE void load();
    Q_INVOKABLE void setEnabled(int id, bool enabled);
    Q_INVOKABLE void setPrimary(int id);
    /// `resolution` is "1920x1080". Keeps a similar refresh rate.
    Q_INVOKABLE void setResolution(int id, const QString &resolution);
    Q_INVOKABLE void setMode(int id, const QString &modeId);
    Q_INVOKABLE void setScale(int id, double scale);
    Q_INVOKABLE void setRotation(int id, int rotation);
    Q_INVOKABLE void moveTo(int id, int x, int y);
    /// Puts a display "left", "right", "above" or "below" another one.
    Q_INVOKABLE void place(int id, const QString &side, int otherId);

    Q_INVOKABLE void apply();
    /// Forgets the changes that are not applied.
    Q_INVOKABLE void reset();
    Q_INVOKABLE void keep();
    Q_INVOKABLE void revert();

Q_SIGNALS:
    void stateChanged();
    void displaysChanged();
    void secondsLeftChanged();
    void failed(const QString &message);
    /// The old settings are back.
    void reverted();

private:
    enum class Step {
        Idle,
        Applying,
        Confirming,
        Reverting
    };

    void onLoaded(const DisplayConfig &config);
    void onApplied(const QString &error);
    void startConfirming();
    void restoreOld();
    void onRevertFailed(const QString &error);
    void onTick();
    void setStep(Step step);
    /// Changes one display. When its size changes, the others make room.
    template <typename Change>
    void edit(int id, Change change);
    [[nodiscard]] QVariantMap describe(const DisplayState &display) const;

    DisplayBackend *m_backend;
    DisplayConfig m_current;
    DisplayConfig m_edited;
    /// Used by revert().
    DisplayConfig m_before;
    Step m_step = Step::Idle;
    bool m_ready = false;
    QString m_unavailableReason;
    QTimer m_countdown;
    int m_secondsLeft = 0;
    QTimer m_answerLimit;
    QTimer m_retry;
    int m_attempts = 0;
    /// The old settings are tried again as soon as the displays are read.
    bool m_retryAfterLoad = false;
};
