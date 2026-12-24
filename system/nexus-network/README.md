# nexus-network

## Purpose

Offers `io.github.davidgelmann.Nexus1.Network` on the session bus: the state of
the network, Wi-Fi networks, saved connections and devices. NetworkManager does
the work. The contract is in
`system/interfaces/io.github.davidgelmann.Nexus1.Network.xml`.

## Architecture

| File | Task |
| --- | --- |
| `service.rs` | The D-Bus object: checks the input and calls NetworkManager |
| `watcher.rs` | Follows NetworkManager's object manager and announces changes |
| `model.rs` | A copy of NetworkManager's objects and the values made from it |
| `activation.rs` | Waits until a connection is up or explains why it failed |
| `wifi.rs` | Security flags, password rules and Wi-Fi profiles |
| `nm.rs` | The D-Bus proxies and error names of NetworkManager |

- The watcher collects changes for 100 ms and sends one signal for all of them.
  If only signal strengths differ, it sends at most one signal in 3 seconds.
- `AccessPoints` has one entry for each name, with the values of its strongest
  radio. A network that offers WPA2 and WPA3 is `wpa`. NetworkManager uses WPA3
  for it where the adapter can.
- `ConnectWifi` uses the saved profile of the network if there is one. A new
  profile is deleted again if the connection fails.
- `ConnectWifi` and `ActivateConnection` return when the connection is up or has
  failed. That can take longer than the usual D-Bus limit of 25 seconds, so
  clients have to set a longer one.
- A password that is missing, impossible or wrong gives `InvalidArgument`. An
  attempt that something else ended gives `Cancelled`.
- Passwords go only to NetworkManager, which stores them for the whole system.
  Network names appear in the log at the debug level only.

## Dependencies

At run time: `network-manager`, and `wpasupplicant` for Wi-Fi. Changes to system
connections need `polkitd` and an authentication agent in the session.

For the tests: `dbus-daemon`, `python3-dbusmock` and `python3-gi`. The tests with
the real NetworkManager also need `network-manager`, `iproute2` and `util-linux`.

## Build and test

In the development container, from `system/`:

    cargo test -p nexus-network

The tests use a mock of NetworkManager that checks passwords. The tests with the
real NetworkManager need root and a privileged container:

    cargo test -p nexus-network -- --ignored --test-threads=1

They run it in network, mount and host name namespaces of its own, on a private
bus, and stop if these are not separate. The network of the computer stays as it
is.

## Known limitations

- Joining over a real radio is not tested here. That needs an adapter, or the
  kernel module `mac80211_hwsim` with `wpa_supplicant` and `hostapd`.
- Networks with enterprise sign-in can be used when they are saved already, but
  not set up.
- If a new password for a saved network is wrong, it still replaces the old one.
- There is no secret agent. A profile whose secret is not stored cannot connect.
- zbus repeats the value of `WifiEnabled` and `NetworkingEnabled` in
  `PropertiesChanged` after a client sets it.
