#include "displaysettings.h"

#include "kscreenbackend.h"

#include <QLocale>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <utility>

using namespace Qt::StringLiterals;

namespace
{

QString resolutionName(QSize size)
{
    return u"%1x%2"_s.arg(size.width()).arg(size.height());
}

QVariantMap option(const QVariant &value, const QString &label)
{
    return {{u"value"_s, value}, {u"label"_s, label}};
}

QVariantList resolutionOptions(const DisplayState &display)
{
    QList<QSize> sizes;
    for (const DisplayMode &mode : display.modes) {
        if (!sizes.contains(mode.size)) {
            sizes.append(mode.size);
        }
    }
    std::ranges::sort(sizes, [](QSize one, QSize other) {
        return qint64(one.width()) * one.height() > qint64(other.width()) * other.height();
    });
    QVariantList options;
    for (const QSize size : std::as_const(sizes)) {
        options.append(option(resolutionName(size), u"%1 × %2"_s.arg(size.width()).arg(size.height())));
    }
    return options;
}

QVariantList refreshRateOptions(const DisplayState &display)
{
    const DisplayMode *current = display.mode();
    if (current == nullptr) {
        return {};
    }
    QList<DisplayMode> modes = display.modes;
    modes.removeIf([current](const DisplayMode &mode) { return mode.size != current->size; });
    std::ranges::sort(
        modes, [](const DisplayMode &one, const DisplayMode &other) { return one.refreshRate > other.refreshRate; });
    QVariantList options;
    for (const DisplayMode &mode : std::as_const(modes)) {
        options.append(option(mode.id, u"%1 Hz"_s.arg(QLocale().toString(mode.refreshRate, 'f', 2))));
    }
    return options;
}

QVariantList scaleOptions(double current)
{
    QList<double> scales{1, 1.25, 1.5, 1.75, 2, 2.5, 3};
    // KWin may use a value in between.
    if (std::ranges::none_of(scales, [current](double scale) { return qFuzzyCompare(scale, current); })) {
        scales.append(current);
        std::ranges::sort(scales);
    }
    QVariantList options;
    for (const double scale : std::as_const(scales)) {
        options.append(option(scale, u"%1 %"_s.arg(qRound(scale * 100))));
    }
    return options;
}

} // namespace

DisplaySettings::DisplaySettings(QObject *parent)
    : DisplaySettings(new KScreenBackend, parent)
{
}

DisplaySettings::DisplaySettings(DisplayBackend *backend, QObject *parent)
    : QObject(parent)
    , m_backend(backend)
{
    m_backend->setParent(this);
    connect(m_backend, &DisplayBackend::loaded, this, &DisplaySettings::onLoaded);
    connect(m_backend, &DisplayBackend::applied, this, &DisplaySettings::onApplied);
    connect(m_backend, &DisplayBackend::unavailable, this, [this](const QString &reason) {
        m_ready = false;
        m_unavailableReason = reason.isEmpty() ? tr("The display service does not answer.") : reason;
        Q_EMIT stateChanged();
    });
    connect(m_backend, &DisplayBackend::changed, this, [this] {
        // Our own change is read again when it is finished.
        if (!applying()) {
            m_backend->load();
        }
    });
    m_countdown.setInterval(std::chrono::seconds(1));
    connect(&m_countdown, &QTimer::timeout, this, &DisplaySettings::onTick);
    m_answerLimit.setSingleShot(true);
    m_answerLimit.setInterval(std::chrono::seconds(10));
    connect(&m_answerLimit, &QTimer::timeout, this, [this] {
        if (m_step == Step::Applying) {
            // Maybe it worked, maybe the picture is gone. The countdown is right
            // for both.
            startConfirming();
        } else if (m_step == Step::Reverting) {
            onRevertFailed(tr("The display service does not answer."));
        }
    });
    m_retry.setSingleShot(true);
    m_retry.setInterval(std::chrono::milliseconds(500));
    connect(&m_retry, &QTimer::timeout, this, [this] {
        // Reads first, because a display can be gone.
        m_retryAfterLoad = true;
        m_answerLimit.start();
        m_backend->load();
    });
}

void DisplaySettings::load()
{
    m_backend->load();
}

void DisplaySettings::onLoaded(const DisplayConfig &config)
{
    // Choices that are not applied yet stay, unless a display came or went.
    const auto sameDisplays = [](const DisplayConfig &one, const DisplayConfig &other) {
        return std::ranges::equal(one, other, {}, &DisplayState::id, &DisplayState::id);
    };
    const bool keepEdits = modified() && sameDisplays(m_edited, config);
    m_current = config;
    if (!keepEdits) {
        m_edited = config;
    }
    m_ready = true;
    m_unavailableReason.clear();
    Q_EMIT stateChanged();
    Q_EMIT displaysChanged();
    if (std::exchange(m_retryAfterLoad, false) && m_step == Step::Reverting) {
        restoreOld();
    }
}

QVariantMap DisplaySettings::describe(const DisplayState &display) const
{
    const QRect geometry = display.geometry();
    const DisplayMode *mode = display.mode();
    return {
        {u"id"_s, display.id},
        {u"name"_s, display.name},
        {u"label"_s, display.description.isEmpty() ? display.name : display.description},
        {u"enabled"_s, display.enabled},
        {u"primary"_s, display.primary},
        {u"placed"_s, display.isPlaced()},
        {u"mirrorOf"_s, display.mirrorOf},
        {u"x"_s, geometry.x()},
        {u"y"_s, geometry.y()},
        {u"width"_s, geometry.width()},
        {u"height"_s, geometry.height()},
        {u"resolution"_s, mode == nullptr ? QString() : resolutionName(mode->size)},
        {u"resolutions"_s, resolutionOptions(display)},
        {u"modeId"_s, display.modeId},
        {u"refreshRates"_s, refreshRateOptions(display)},
        {u"scale"_s, display.scale},
        {u"scales"_s, scaleOptions(display.scale)},
        {u"rotation"_s, display.rotation},
    };
}

QVariantList DisplaySettings::displays() const
{
    QVariantList result;
    for (const DisplayState &display : m_edited) {
        result.append(describe(display));
    }
    return result;
}

template <typename Change>
void DisplaySettings::edit(int id, Change change)
{
    const auto found = std::ranges::find_if(m_edited, [id](const DisplayState &display) { return display.id == id; });
    if (found == m_edited.end() || m_step != Step::Idle) {
        return;
    }
    const QRect before = found->geometry();
    change(*found);
    m_edited = arrangement::resized(m_edited, id, before);
    Q_EMIT displaysChanged();
}

void DisplaySettings::setEnabled(int id, bool enabled)
{
    const auto isOtherInUse = [id](const DisplayState &display) { return display.id != id && display.enabled; };
    if (!enabled && std::ranges::none_of(m_edited, isOtherInUse)) {
        Q_EMIT failed(tr("At least one display must stay on."));
        Q_EMIT displaysChanged();
        return;
    }
    edit(id, [this, id, enabled](DisplayState &display) {
        display.enabled = enabled;
        display.mirrorOf = 0;
        // A copy of a display that is off would show nothing.
        for (DisplayState &other : m_edited) {
            if (!enabled && other.mirrorOf == id) {
                other.mirrorOf = 0;
            }
        }
    });
    if (std::ranges::none_of(m_edited,
                             [](const DisplayState &display) { return display.enabled && display.primary; })) {
        const auto next = std::ranges::find_if(m_edited, &DisplayState::enabled);
        if (next != m_edited.end()) {
            setPrimary(next->id);
        }
    }
}

void DisplaySettings::setPrimary(int id)
{
    edit(id, [this](DisplayState &chosen) {
        if (!chosen.enabled) {
            return;
        }
        for (DisplayState &display : m_edited) {
            display.primary = display.id == chosen.id;
        }
    });
}

void DisplaySettings::setResolution(int id, const QString &resolution)
{
    edit(id, [&resolution](DisplayState &display) {
        const double wanted = display.mode() == nullptr ? 60 : display.mode()->refreshRate;
        const DisplayMode *best = nullptr;
        for (const DisplayMode &mode : std::as_const(display.modes)) {
            if (resolutionName(mode.size) == resolution &&
                (best == nullptr || std::abs(mode.refreshRate - wanted) < std::abs(best->refreshRate - wanted))) {
                best = &mode;
            }
        }
        if (best != nullptr) {
            display.modeId = best->id;
        }
    });
}

void DisplaySettings::setMode(int id, const QString &modeId)
{
    edit(id, [&modeId](DisplayState &display) {
        if (std::ranges::any_of(display.modes, [&](const DisplayMode &mode) { return mode.id == modeId; })) {
            display.modeId = modeId;
        }
    });
}

void DisplaySettings::setScale(int id, double scale)
{
    if (scale >= 0.5 && scale <= 4) {
        edit(id, [scale](DisplayState &display) { display.scale = scale; });
    }
}

void DisplaySettings::setRotation(int id, int rotation)
{
    if (rotation == 1 || rotation == 2 || rotation == 4 || rotation == 8) {
        edit(id, [rotation](DisplayState &display) { display.rotation = rotation; });
    }
}

void DisplaySettings::moveTo(int id, int x, int y)
{
    if (m_step == Step::Idle) {
        m_edited = arrangement::moved(m_edited, id, {x, y});
        Q_EMIT displaysChanged();
    }
}

void DisplaySettings::place(int id, const QString &side, int otherId)
{
    const auto byId = [this](int wanted) {
        return std::ranges::find_if(m_edited, [wanted](const DisplayState &display) { return display.id == wanted; });
    };
    const auto moving = byId(id);
    const auto other = byId(otherId);
    if (moving == m_edited.end() || other == m_edited.end() || id == otherId || !other->isPlaced()) {
        return;
    }
    const QRect target = other->geometry();
    const QSize size = moving->geometry().size();
    QPoint position = target.topLeft();
    if (side == "left"_L1) {
        position.rx() -= size.width();
    } else if (side == "right"_L1) {
        position.rx() += target.width();
    } else if (side == "above"_L1) {
        position.ry() -= size.height();
    } else if (side == "below"_L1) {
        position.ry() += target.height();
    } else {
        return;
    }
    moveTo(id, position.x(), position.y());
}

void DisplaySettings::apply()
{
    if (m_step != Step::Idle || !modified()) {
        return;
    }
    m_before = m_current;
    setStep(Step::Applying);
    m_backend->apply(m_edited);
}

void DisplaySettings::reset()
{
    if (m_step == Step::Idle) {
        m_edited = m_current;
        Q_EMIT displaysChanged();
    }
}

void DisplaySettings::onApplied(const QString &error)
{
    switch (m_step) {
    case Step::Applying:
        if (error.isEmpty()) {
            startConfirming();
            return;
        }
        break;
    case Step::Confirming:
        // An answer after the limit. Only a failure changes anything.
        if (error.isEmpty()) {
            return;
        }
        m_countdown.stop();
        break;
    case Step::Reverting:
        if (!error.isEmpty()) {
            onRevertFailed(error);
            return;
        }
        m_current = m_before;
        m_edited = m_before;
        setStep(Step::Idle);
        m_backend->load();
        Q_EMIT reverted();
        Q_EMIT displaysChanged();
        return;
    case Step::Idle:
        m_backend->load();
        return;
    }
    setStep(Step::Idle);
    Q_EMIT failed(tr("The display settings could not be changed: %1").arg(error));
    m_backend->load();
}

void DisplaySettings::startConfirming()
{
    m_current = m_edited;
    m_secondsLeft = ConfirmSeconds;
    Q_EMIT secondsLeftChanged();
    m_countdown.start();
    setStep(Step::Confirming);
    // A display can have been unplugged in the meantime.
    m_backend->load();
    Q_EMIT displaysChanged();
}

void DisplaySettings::onTick()
{
    --m_secondsLeft;
    Q_EMIT secondsLeftChanged();
    if (m_secondsLeft <= 0) {
        revert();
    }
}

void DisplaySettings::keep()
{
    if (m_step == Step::Confirming) {
        m_countdown.stop();
        setStep(Step::Idle);
        m_backend->load();
    }
}

void DisplaySettings::revert()
{
    if (m_step == Step::Confirming) {
        m_countdown.stop();
        m_attempts = 0;
        setStep(Step::Reverting);
        restoreOld();
    }
}

void DisplaySettings::restoreOld()
{
    // A display that was unplugged since then must not stop the others from
    // coming back.
    const auto gone = m_before.removeIf([this](const DisplayState &old) {
        return std::ranges::none_of(m_current, [&old](const DisplayState &now) { return now.id == old.id; });
    });
    if (!m_before.isEmpty() && std::ranges::none_of(m_before, &DisplayState::enabled)) {
        m_before.first().enabled = true;
        m_before.first().primary = true;
    }
    if (gone > 0) {
        m_before = arrangement::arranged(m_before);
    }
    ++m_attempts;
    m_answerLimit.start();
    m_backend->apply(m_before);
}

void DisplaySettings::onRevertFailed(const QString &error)
{
    m_answerLimit.stop();
    m_retryAfterLoad = false;
    // The user may see nothing now, so this does not give up at once.
    if (m_attempts < RevertAttempts) {
        m_retry.start();
        return;
    }
    setStep(Step::Idle);
    Q_EMIT failed(tr("The old display settings could not be restored: %1").arg(error));
    m_backend->load();
    Q_EMIT reverted();
}

void DisplaySettings::setStep(Step step)
{
    m_step = step;
    m_retry.stop();
    if (applying()) {
        m_answerLimit.start();
    } else {
        m_answerLimit.stop();
    }
    Q_EMIT stateChanged();
}
