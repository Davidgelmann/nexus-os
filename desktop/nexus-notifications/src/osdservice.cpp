#include "osdservice.h"

#include "notificationtext.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QLoggingCategory>

#include <algorithm>

using namespace Qt::StringLiterals;

Q_LOGGING_CATEGORY(lcOsd, "nexus.notifications.osd")

namespace
{

QString plasmaShellName()
{
    return u"org.kde.plasmashell"_s;
}

QString onOff(const QString &what, bool enabled)
{
    return enabled ? OsdService::tr("%1 on").arg(what) : OsdService::tr("%1 off").arg(what);
}

} // namespace

OsdService::OsdService(QObject *parent)
    : QObject(parent)
{
}

void OsdService::registerOnBus()
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        return;
    }
    if (!bus.registerObject(u"/org/kde/osdService"_s, this, QDBusConnection::ExportScriptableSlots)) {
        qCWarning(lcOsd) << "Cannot register the on-screen display:" << bus.lastError().message();
        return;
    }
    m_watcher.setConnection(bus);
    m_watcher.setWatchMode(QDBusServiceWatcher::WatchForUnregistration);
    m_watcher.addWatchedService(plasmaShellName());
    connect(&m_watcher, &QDBusServiceWatcher::serviceUnregistered, this, &OsdService::claimName);
    claimName();
}

void OsdService::claimName()
{
    // A real plasmashell started with --replace may take the name back.
    const auto reply = QDBusConnection::sessionBus().interface()->registerService(
        plasmaShellName(), QDBusConnectionInterface::DontQueueService, QDBusConnectionInterface::AllowReplacement);
    if (reply.value() != QDBusConnectionInterface::ServiceRegistered) {
        qCWarning(lcOsd) << plasmaShellName() << "belongs to another process, which shows level changes instead";
    }
}

void OsdService::show(const State &state)
{
    m_state = state;
    m_state.text = m_state.text.simplified().left(200);
    m_state.iconName = nexus::safeIconName(m_state.iconName);
    if (m_state.level >= 0) {
        m_state.maximum = std::max(m_state.maximum, 1);
        m_state.level = std::min(m_state.level, m_state.maximum);
    }
    Q_EMIT changed();
    Q_EMIT shown();
}

void OsdService::brightnessChanged(int percent)
{
    show({.glyph = u"brightness"_s, .iconName = {}, .text = tr("Brightness"), .level = std::max(percent, 0)});
}

void OsdService::screenBrightnessChanged(int percent, const QString &displayId, const QString &displayLabel,
                                         int /*priority*/, const QRect & /*screenRect*/)
{
    m_screenLevels.insert(displayId, percent);
    show({.glyph = u"brightness"_s,
          .iconName = {},
          .text = m_screenLevels.size() > 1 && !displayLabel.isEmpty() ? displayLabel : tr("Brightness"),
          .level = std::max(percent, 0)});
}

void OsdService::keyboardBrightnessChanged(int percent)
{
    show({.glyph = u"keyboard"_s, .iconName = {}, .text = tr("Keyboard light"), .level = std::max(percent, 0)});
}

void OsdService::volumeChanged(int percent)
{
    volumeChanged(percent, 100);
}

void OsdService::volumeChanged(int percent, int maximumPercent)
{
    const int level = std::max(percent, 0);
    show({.glyph = level == 0    ? u"volume-muted"_s
                   : level <= 50 ? u"volume-low"_s
                                 : u"volume"_s,
          .iconName = {},
          .text = level == 0 ? tr("Muted") : tr("Volume"),
          .level = level,
          .maximum = maximumPercent});
}

void OsdService::microphoneVolumeChanged(int percent)
{
    const int level = std::max(percent, 0);
    show({.glyph = level == 0 ? u"microphone-muted"_s : u"microphone"_s,
          .iconName = {},
          .text = level == 0 ? tr("Microphone muted") : tr("Microphone"),
          .level = level});
}

void OsdService::mediaPlayerVolumeChanged(int percent, const QString &playerName, const QString &playerIconName)
{
    show({.glyph = playerIconName.isEmpty() ? u"volume"_s : QString(),
          .iconName = playerIconName,
          .text = playerName,
          .level = std::max(percent, 0)});
}

void OsdService::kbdLayoutChanged(const QString &layoutName)
{
    show({.glyph = u"keyboard"_s, .iconName = {}, .text = layoutName});
}

void OsdService::virtualDesktopChanged(const QString &currentVirtualDesktopName)
{
    show({.glyph = u"desktop"_s, .iconName = {}, .text = currentVirtualDesktopName});
}

void OsdService::touchpadEnabledChanged(bool touchpadEnabled)
{
    showText(touchpadEnabled ? u"input-touchpad-on"_s : u"input-touchpad-off"_s,
             onOff(tr("Touchpad"), touchpadEnabled));
}

void OsdService::wifiEnabledChanged(bool wifiEnabled)
{
    showText(wifiEnabled ? u"network-wireless-on"_s : u"network-wireless-off"_s, onOff(tr("Wi-Fi"), wifiEnabled));
}

void OsdService::bluetoothEnabledChanged(bool bluetoothEnabled)
{
    showText(bluetoothEnabled ? u"preferences-system-bluetooth"_s : u"preferences-system-bluetooth-inactive"_s,
             onOff(tr("Bluetooth"), bluetoothEnabled));
}

void OsdService::wwanEnabledChanged(bool wwanEnabled)
{
    showText(wwanEnabled ? u"network-mobile-on"_s : u"network-mobile-off"_s, onOff(tr("Mobile internet"), wwanEnabled));
}

void OsdService::virtualKeyboardEnabledChanged(bool virtualKeyboardEnabled)
{
    show({.glyph = u"keyboard"_s, .iconName = {}, .text = onOff(tr("On-screen keyboard"), virtualKeyboardEnabled)});
}

void OsdService::powerManagementInhibitedChanged(bool inhibited)
{
    showText(inhibited ? u"system-suspend-inhibited"_s : u"system-suspend-uninhibited"_s,
             inhibited ? tr("The computer stays awake") : tr("Sleep is allowed again"));
}

void OsdService::powerProfileChanged(const QString &profile)
{
    if (profile == "power-saver"_L1) {
        showText(u"battery-profile-powersave"_s, tr("Power saver"));
    } else if (profile == "balanced"_L1) {
        showText(u"speedometer"_s, tr("Balanced power"));
    } else if (profile == "performance"_L1) {
        showText(u"battery-profile-performance"_s, tr("Performance"));
    }
}

void OsdService::showText(const QString &icon, const QString &text)
{
    show({.glyph = {}, .iconName = icon, .text = text});
}
