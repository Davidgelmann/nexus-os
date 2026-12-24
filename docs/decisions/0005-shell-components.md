# 0005: Five shell programs that share one library

- **Status:** accepted
- **Date:** 24 December 2026

## Context

Phase 3 replaces `plasmashell`. [Decision 0002](0002-desktop-stack.md) says that
NEXUS components are separate programs on KWin. This record says how they work
together and which KDE parts they reuse.

## Decision

1. **One program for each component:** background, panel, dock, launcher and
   notifications. They share the static library `Nexus.ShellKit`.
2. **D-Bus between components.** Each one owns
   `io.github.davidgelmann.NexusShell.NAME` with `Toggle`, `Show`, `Hide` and a
   small status. The name also stops a second copy.
3. **KDE libraries for the hard parts:** LibTaskManager for windows,
   LibNotificationManager for notifications, KService and KIO for applications,
   KGlobalAccel for shortcuts.
4. **KWin blurs, NEXUS draws.** A Wayland program cannot see what is behind it.
   `SurfaceRegion` tells KWin the shape of the glass. Without blur in KWin the
   glass gets an almost opaque tint, so text stays readable.
5. **Plasma's own start.** The session runs `startplasma-wayland`, so audio,
   network, polkit and power services work as in Plasma. Only `plasmashell` is
   left out, by a condition that the normal Plasma session does not meet.

## Alternatives

| Option | Why not |
| --- | --- |
| One program for everything | A fault in the dock would end the panel and the notifications |
| Plasma applets in `plasmashell` | Its theme and layout rules would limit the design |
| Own window list on the Wayland protocol | LibTaskManager already matches windows to applications |

## Consequences

- LibTaskManager and LibNotificationManager have no promise of a stable
  interface. Each Plasma update needs a build and the session tests.
- Five programs use more memory than one.
- Applications see "Plasma" as the name of the notification service.
