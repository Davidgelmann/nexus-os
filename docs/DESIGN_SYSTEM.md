# Design system

The design system is the QML module `Nexus.UI` in `desktop/nexus-ui`. The code
is the source of truth. `Theme.qml` holds sizes and durations, and
`LightPalette.qml` and `DarkPalette.qml` hold the colours.

![Light mode](images/prototype-light.png)

## Principles

1. **Quiet surfaces, one accent.** Neutral greys carry the layout. Teal marks
   the selected, active or focused element and nothing else.
2. **Readable first.** Text meets WCAG AA contrast in both modes. A unit test
   measures it.
3. **Keyboard equal to mouse.** Every control has a visible focus ring.
4. **Motion explains.** Animations are short, and Reduce motion turns them off.

## Colours

| Role | Light | Dark | Use |
| --- | --- | --- | --- |
| `background` | `#f3f5f6` | `#0f1416` | Window, segmented control |
| `surface` | `#ffffff` | `#182023` | Cards, side bar |
| `surfaceHover` | `#e8ecee` | `#222c30` | Hovered items, switches that are off |
| `border` | `#d5dcdf` | `#2c383d` | Decorative outlines |
| `controlBorder` | `#74838a` | `#73848b` | Outlines that identify a control |
| `textPrimary` | `#12191c` | `#edf2f3` | Main text |
| `textSecondary` | `#4d5b61` | `#a5b3b9` | Supporting text |
| `accent` | `#0b6e69` | `#56cfc4` | Selection, active state |
| `onAccent` | `#ffffff` | `#06201e` | Text and switch knob on accent |
| `accentSubtle` | `#d9eeec` | `#173a38` | Selected navigation item |
| `focus` | `#0b6e69` | `#56cfc4` | Focus ring |

A palette must set every role, or QML refuses to load it.

## Typography

Inter, from Ubuntu's `fonts-inter` package. Qt uses the system font if it is
missing.

| Token | Pixels |
| --- | --- |
| `fontCaption` | 12 |
| `fontBody` | 14 |
| `fontHeading` | 18 |
| `fontTitle` | 28 |
| `fontDisplay` | 64 |

## Spacing, shape and motion

| Token | Value |
| --- | --- |
| `spaceXs`, `spaceSm`, `spaceMd`, `spaceLg`, `spaceXl` | 4, 8, 16, 24, 40 px |
| `radiusSm`, `radiusMd`, `radiusLg` | 6, 10, 16 px |
| `controlHeight` | 40 px |
| `durationFast`, `durationNormal` | 120, 200 ms, or 0 with Reduce motion |

`radiusSm`, `fontCaption` and `durationNormal` are defined but not used yet.

## Components

| Group | Types | Built on |
| --- | --- | --- |
| Controls | `NexusSwitch`, `NavigationItem`, the buttons in `SegmentedControl` | Qt Quick Templates |
| Containers | `NexusCard`, `NexusPage`, `NavigationBar`, `SegmentedControl` | Qt Quick and Qt Quick Layouts |
| Basic parts | `NexusLabel`, `FocusRing` | Qt Quick |

For the controls, Qt supplies the behaviour and NEXUS supplies the look. Arrow
keys in `NavigationBar`, `SegmentedControl` and `NexusPage` are NEXUS code.

## Known limitations

- Reduce motion is a NEXUS setting. The desktop's own setting is not read.
- The outline of `SegmentedControl` uses the decorative `border` colour. The
  selected option is marked by the accent colour and heavier text.

## Not decided yet

Logo, icon set, wallpapers, window decorations, transparency and blur, high
contrast mode, and text scaling.
