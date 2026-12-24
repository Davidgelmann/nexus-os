# nexus-audio

## Purpose

Offers volume, mute, devices and streams of the sound server on the session bus
as `io.github.davidgelmann.Nexus1.Audio`. The contract is in
`system/interfaces/io.github.davidgelmann.Nexus1.Audio.xml`.

## Architecture

- `pulse.rs` holds one connection to the PulseAudio interface of PipeWire. The
  objects of libpulse belong to one thread, so each connection has its own. It
  sleeps until the server or a request wakes it.
- `mixer.rs` holds the state, connects again after a restart, and sends changes.
  Each volume has one request on its way at most. Newer values replace the one
  that waits, so a slider cannot build up a queue.
- `model.rs` turns what the server reports into what clients see. It leaves out
  monitors, the dummy output, level meters, loopbacks and event sounds.
- `volume.rs` keeps the balance between channels, also through zero.
- `service.rs` is the D-Bus object.

`Volume`, `Muted`, `SetVolume` and `SetMuted` check the request, queue it and
return. If the server refuses the change, that is logged and the old value comes
back with `PropertiesChanged`. `SetDefault` and `MoveStream` wait for the server.

The crate uses libpulse, not the program `pactl`. The JSON output of `pactl` 17
replaces every text that is not ASCII with `(null)`, so an output called "Küche"
would lose its name.

## Dependencies

`libpulse-binding` 2.30 and, at runtime, `libpulse0`, `pipewire`,
`pipewire-pulse` and `wireplumber`. The build uses `libpulse-dev` if it is there
and links to `libpulse.so.0` directly if not.

## Build and test

```sh
tools/container.sh cargo test --manifest-path system/Cargo.toml -p nexus-audio
```

`tests/pipewire.rs` starts real PipeWire, WirePlumber and pipewire-pulse in a
private directory with null sinks. It also needs `pulseaudio-utils`.

## Known limitations

- Not tested with a sound card, Bluetooth audio, or the systemd units.
- After a restart of the server, the wait for the next try grows from 0.25 to 5
  seconds. PipeWire has no signal that tells when it is back.
- A property setter always sends `PropertiesChanged`, even if the value stays the
  same. zbus does this.
- While a server hangs, `SetDefault` and `MoveStream` hold up other calls for up
  to three seconds.
- Ports, such as headphones and speakers of one card, are not listed.
