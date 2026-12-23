# 0002: KWin, Plasma and Qt 6 as the desktop stack

- **Status:** accepted
- **Date:** 23 December 2026

## Context

The project plan sets Wayland, KWin, Plasma components, Qt 6/QML and Rust where
it helps. This record says how they are used.

## Decision

1. **KWin stays the compositor.** NEXUS does not write or fork one. Window
   behaviour is changed through KWin configuration, scripts and effects.
2. **Plasma comes first, unmodified.** NEXUS components then replace
   `plasmashell` parts one by one.
3. **NEXUS components are standalone Qt 6/QML programs**, not Plasma widgets.
   They position themselves through LayerShellQt. This keeps the design
   independent of Plasma's theme engine and isolates crashes.
4. **Controls build on Qt Quick Templates**, not on a ready-made style. This
   gives full control of the look and keeps Qt's behaviour.
5. **C++ connects QML to the system.** Rust is used for services that talk to
   the interface over D-Bus. No Rust and C++ in one process, so no binding
   layer is needed.
6. **CMake with Ninja** builds the interface, because Qt and KDE support it
   directly.

## Alternatives

| Option | Why not |
| --- | --- |
| Plasma widgets and a Plasma theme only | Quick, but NEXUS would remain a themed Plasma |
| Own compositor on wlroots or Smithay | Years of work on HDR, scaling, input and games that KWin already covers |
| Rust interface with cxx-qt | An extra binding layer for little gain in interface code |

## Consequences

- NEXUS must handle focus, multiple screens and accessibility itself for every
  Plasma part that it replaces.
- LayerShellQt and some KWin interfaces are KDE-specific. Moving to another
  compositor would take work.
- The minimum Qt version is 6.10, the version in Ubuntu 26.04.

## Verification

`tests/integration/kwin-startup.sh` starts the prototype as a Wayland client of
KWin 6.6.7. Layer-shell use is not tested yet.
