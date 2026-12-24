"""The NetworkManager mock of python-dbusmock with the parts of 1.54 that NEXUS
uses. Unlike the original, it checks passwords and reports failures the way
NetworkManager does.

Parameters: "Passwords" maps network names to the right password. "Slow" makes
connections end after the reply of the method, not before it. "Stuck" makes the
switch for all networks accept a change without making it.
"""

import dbus
import dbusmock
from dbusmock.templates import networkmanager as base
from dbusmock.templates.networkmanager import *  # noqa: F403
from gi.repository import GLib

ACTIVATING = 1
ACTIVATED = 2
DEACTIVATED = 4
REASON_NO_SECRETS = 7
# NMSettingsConnectionFlags
UNSAVED = 1
VOLATILE = 4
# NMSettingsUpdate2Flags
TO_DISK = 1


def ssid_of(settings):
    ssid = settings.get("802-11-wireless", {}).get("ssid", [])
    return bytes(int(byte) for byte in ssid).decode("utf-8", "replace")


def end_connection(manager, active, device, right):
    active_object = dbusmock.get_object(active)
    if right:
        active_object.Set(base.ACTIVE_CONNECTION_IFACE, "State", dbus.UInt32(ACTIVATED))
        active_object.EmitSignal(base.ACTIVE_CONNECTION_IFACE, "StateChanged", "uu", [ACTIVATED, 1])
        manager.Set(base.MANAGER_IFACE, "PrimaryConnection", dbus.ObjectPath(active))
        return
    dbusmock.get_object(device).EmitSignal(
        base.DEVICE_IFACE, "StateChanged", "uuu", [120, 60, REASON_NO_SECRETS]
    )
    active_object.EmitSignal(base.ACTIVE_CONNECTION_IFACE, "StateChanged", "uu", [DEACTIVATED, 3])
    connection = active_object.Get(base.ACTIVE_CONNECTION_IFACE, "Connection")
    manager.RemoveActiveConnection(device, active)
    connection_object = dbusmock.get_object(connection)
    if connection_object.Get(base.CSETTINGS_IFACE, "Flags") & VOLATILE:
        connection_object.Delete()


def activate(manager, connection, device, access_point):
    settings = dbusmock.get_object(connection).settings
    if device == "/":
        device = manager.GetDevices()[0]
    manager.connection_count += 1
    active = manager.AddActiveConnection(
        [device], connection, access_point, f"nexus{manager.connection_count}", ACTIVATING
    )
    expected = manager.passwords.get(ssid_of(settings))
    given = settings.get("802-11-wireless-security", {}).get("psk")
    right = expected is None or given == expected

    def end():
        end_connection(manager, active, device, right)
        return False

    if manager.slow:
        GLib.idle_add(end)
    else:
        end()
    return dbus.ObjectPath(active)


def update2(connection, settings, flags):
    if settings:
        connection.ConnectionUpdate(connection, settings)
    if flags & TO_DISK:
        connection.UpdateProperties(base.CSETTINGS_IFACE, {"Flags": dbus.UInt32(0)})


def add_connection(settings_object, settings, flags=0):
    path = settings_object.SettingsAddConnection(settings)
    connection = dbusmock.get_object(path)
    connection.update2 = update2
    connection.AddProperty(base.CSETTINGS_IFACE, "Flags", dbus.UInt32(flags))
    connection.UpdateProperties(base.CSETTINGS_IFACE, {"Flags": dbus.UInt32(flags)})
    connection.AddMethod(
        base.CSETTINGS_IFACE,
        "Update2",
        "a{sa{sv}}ua{sv}",
        "a{sv}",
        "self.update2(self, args[0], args[1]); ret = dbus.Dictionary({}, signature='sv')",
    )
    return dbus.ObjectPath(path)


def add_and_activate(manager, settings, device, access_point, options):
    flags = UNSAVED | VOLATILE if options.get("persist") == "volatile" else 0
    connection = add_connection(dbusmock.get_object(base.SETTINGS_OBJ), settings, flags)
    active = activate(manager, connection, device, access_point)
    return (connection, active, dbus.Dictionary({}, signature="sv"))


def load(mock, parameters):
    base.load(mock, parameters)
    manager = dbusmock.get_object(base.MANAGER_OBJ)
    manager.passwords = parameters.get("Passwords", {})
    manager.slow = parameters.get("Slow", False)
    manager.connection_count = 0
    manager.activate = activate
    manager.add_and_activate = add_and_activate
    manager.AddProperty(base.MANAGER_IFACE, "PrimaryConnection", dbus.ObjectPath("/"))
    manager.AddMethods(
        base.MANAGER_IFACE,
        [
            ("ActivateConnection", "ooo", "o", "ret = self.activate(self, *args)"),
            (
                "AddAndActivateConnection2",
                "a{sa{sv}}ooa{sv}",
                "ooa{sv}",
                "ret = self.add_and_activate(self, *args)",
            ),
        ],
    )
    if parameters.get("Stuck", False):
        manager.AddMethod(base.MANAGER_IFACE, "Enable", "b", "", "")
    settings = dbusmock.get_object(base.SETTINGS_OBJ)
    settings.add_connection = add_connection
    settings.AddMethod(
        base.SETTINGS_IFACE, "AddConnection", "a{sa{sv}}", "o", "ret = self.add_connection(self, args[0])"
    )
