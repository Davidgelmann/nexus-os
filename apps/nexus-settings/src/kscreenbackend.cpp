#include "kscreenbackend.h"

#include <KScreen/Config>
#include <KScreen/ConfigMonitor>
#include <KScreen/GetConfigOperation>
#include <KScreen/Mode>
#include <KScreen/Output>
#include <KScreen/SetConfigOperation>

#include <QLoggingCategory>

#include <algorithm>

using namespace Qt::StringLiterals;

Q_LOGGING_CATEGORY(lcDisplays, "nexus.settings.displays")

namespace
{

DisplayState fromOutput(const KScreen::Output &output)
{
    DisplayState display;
    display.id = output.id();
    display.name = output.name();
    display.description = QString(output.vendor() + u' ' + output.model()).simplified();
    if (output.type() == KScreen::Output::Panel) {
        display.description = KScreenBackend::tr("Built-in display");
    }
    display.enabled = output.isEnabled();
    display.primary = output.isEnabled() && output.priority() == 1;
    display.position = output.pos();
    display.modeId = output.currentModeId();
    display.scale = output.scale();
    display.rotation = output.rotation();
    display.mirrorOf = output.replicationSource();
    const KScreen::ModeList modes = output.modes();
    for (const KScreen::ModePtr &mode : modes) {
        display.modes.append({.id = mode->id(), .size = mode->size(), .refreshRate = mode->refreshRate()});
    }
    // A display that is off can have no mode yet, but needs one to be used.
    if (display.mode() == nullptr) {
        display.modeId = output.preferredModeId();
    }
    return display;
}

void toOutput(const DisplayState &display, KScreen::Output &output)
{
    output.setEnabled(display.enabled);
    if (!display.enabled) {
        return;
    }
    output.setCurrentModeId(display.modeId);
    output.setPos(display.position);
    output.setScale(display.scale);
    output.setRotation(KScreen::Output::Rotation(display.rotation));
    output.setReplicationSource(display.mirrorOf);
}

/// Never empty, because an empty text means that it worked.
QString errorOf(const KScreen::ConfigOperation &operation)
{
    const QString error = operation.errorString();
    return error.isEmpty() ? KScreenBackend::tr("The display service did not say why.") : error;
}

} // namespace

KScreenBackend::KScreenBackend(QObject *parent)
    : DisplayBackend(parent)
{
    connect(KScreen::ConfigMonitor::instance(), &KScreen::ConfigMonitor::configurationChanged, this,
            &DisplayBackend::changed);
}

void KScreenBackend::watch(const KScreen::ConfigPtr &config)
{
    if (m_watched) {
        KScreen::ConfigMonitor::instance()->removeConfig(m_watched);
    }
    m_watched = config;
    KScreen::ConfigMonitor::instance()->addConfig(config);
}

void KScreenBackend::load()
{
    auto *operation = new KScreen::GetConfigOperation(KScreen::ConfigOperation::NoEDID, this);
    connect(operation, &KScreen::ConfigOperation::finished, this, [this, operation] {
        const KScreen::ConfigPtr config = operation->config();
        if (operation->hasError() || !config) {
            qCWarning(lcDisplays) << "Cannot read the displays:" << operation->errorString();
            Q_EMIT unavailable(operation->errorString());
            return;
        }
        if (!config->supportedFeatures().testFlag(KScreen::Config::Feature::Writable)) {
            Q_EMIT unavailable(tr("This session does not let programs change the displays."));
            return;
        }
        watch(config);
        DisplayConfig displays;
        const KScreen::OutputList outputs = config->connectedOutputs();
        for (const KScreen::OutputPtr &output : outputs) {
            displays.append(fromOutput(*output));
        }
        Q_EMIT loaded(displays);
    });
}

void KScreenBackend::apply(const DisplayConfig &displays)
{
    // Changes a fresh configuration, so settings that this program does not
    // know, such as HDR, stay as they are.
    auto *read = new KScreen::GetConfigOperation(KScreen::ConfigOperation::NoEDID, this);
    connect(read, &KScreen::ConfigOperation::finished, this, [this, read, displays] {
        const KScreen::ConfigPtr config = read->config();
        if (read->hasError() || !config) {
            Q_EMIT applied(errorOf(*read));
            return;
        }
        KScreen::OutputPtr primary;
        for (const DisplayState &display : displays) {
            const KScreen::OutputPtr output = config->output(display.id);
            if (!output) {
                Q_EMIT applied(tr("A display was disconnected."));
                return;
            }
            toOutput(display, *output);
            if (display.primary && display.enabled) {
                primary = output;
            }
        }
        config->adjustPriorities();
        if (primary) {
            config->setOutputPriority(primary, 1);
        }
        if (!KScreen::Config::canBeApplied(config, KScreen::Config::ValidityFlag::RequireAtLeastOneEnabledScreen)) {
            Q_EMIT applied(tr("The displays do not support this combination."));
            return;
        }
        auto *write = new KScreen::SetConfigOperation(config, this);
        connect(write, &KScreen::ConfigOperation::finished, this, [this, write] {
            if (write->hasError()) {
                qCWarning(lcDisplays) << "Cannot change the displays:" << write->errorString();
            }
            Q_EMIT applied(write->hasError() ? errorOf(*write) : QString());
        });
    });
}
