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
  If only signal strengths differ, it sends at most one signal in 3 seconds. Any
  other change goes out at once, together with the strengths that waited.
- `AccessPoints` has one entry for each name. A network that offers WPA2 and
  WPA3 is `wpa`. NetworkManager uses WPA3 for it where the adapter can.
- Anyone can send out a network name, so the strongest radio does not decide.
  `AccessPoints` shows, and `ConnectWifi` joins, the strongest radio among those
  that have the security of the saved profile. If the network is not saved, the
  order is WPA3, WPA, WEP, enterprise, OWE, open. Enterprise networks cannot be
  set up, so they come after the ones with a password, but before open ones.
- A saved profile never gets weaker security. If only a weaker network with its
  name is in range, `ConnectWifi` gives `Failed`. If the network really changed,
  delete the profile first. Stronger security needs the new password.
- `ConnectWifi` uses the saved profile of the network if there is one. A new
  profile is volatile until the connection is up, and only then saved to the
  disk. NetworkManager deletes a volatile profile when its connection ends, also
  if this service or NetworkManager itself stopped in between.
- Joining needs no permission of an administrator. Saving a new profile does. On
  Ubuntu, members of `sudo` and `netdev` have it. Others are asked once, after
  the connection is up. If they refuse, it stays up but is not saved.
- Requests for `WifiEnabled` or `NetworkingEnabled` take turns, so the last one
  wins. A setter returns `Failed` if the value has not changed after 5 seconds.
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
  Putting the old one back would mean reading it from NetworkManager first, which
  needs the permission of an administrator.
- A network that has separate radios for WPA2 and WPA3 under one name is joined
  with WPA3 when it is new. An adapter without WPA3 cannot do that.
- A protected network that is out of range or not found yet cannot be told from
  an open one with its name, unless it is saved.
- The permission prompts were checked in the source of NetworkManager 1.54.3, not
  with a real polkit.
- There is no secret agent. A profile whose secret is not stored cannot connect.
- zbus repeats the value of `WifiEnabled` and `NetworkingEnabled` in
  `PropertiesChanged` after a client sets it.
