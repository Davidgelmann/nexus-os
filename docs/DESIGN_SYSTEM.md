# Design system

The design system is the QML module `Nexus.UI` in `desktop/nexus-ui`. The code
is the source of truth. `Theme.qml` holds sizes and durations, and
`LightPalette.qml` and `DarkPalette.qml` hold the colours.

![Light mode](images/prototype-light.png)

## Principles

1. **Quiet surfaces, one accent.** Neutral greys carry the layout. Teal marks
   the selected or active element and nothing else.
2. **Readable first.** Text meets WCAG AA contrast in both modes. A unit test
   measures it.
3. **Keyboard equal to mouse.** Every control has a visible focus ring.
4. **Motion explains.** Animations are short, and Reduce motion turns them off.

## Colours

| Role | Light | Dark | Use |
| --- | --- | --- | --- |
| `background` | `#f3f5f6` | `#0f1416` | Window |
| `surface` | `#ffffff` | `#182023` | Cards, side bar |
| `surfaceHover` | `#e8ecee` | `#222c30` | Hovered items |
| `border` | `#d5dcdf` | `#2c383d` | Decorative outlines |
| `controlBorder` | `#74838a` | `#73848b` | Outlines that identify a control |
| `textPrimary` | `#12191c` | `#edf2f3` | Main text |
| `textSecondary` | `#4d5b61` | `#a5b3b9` | Supporting text |
| `accent` | `#0b6e69` | `#56cfc4` | Selection, active state |
| `onAccent` | `#ffffff` | `#06201e` | Text on accent |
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

## Controls

`NexusLabel`, `NexusCard`, `NexusPage`, `NexusSwitch`, `SegmentedControl`,
`NavigationItem`, `NavigationBar` and `FocusRing`. They are built on Qt Quick
Templates, so Qt supplies behaviour and NEXUS supplies the look.

## Not decided yet

Logo, icon set, wallpapers, window decorations, transparency and blur, high
contrast mode, and text scaling.
