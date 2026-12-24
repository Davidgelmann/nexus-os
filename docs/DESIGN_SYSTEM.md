# Design system

The design system is the QML module `Nexus.UI` in `desktop/nexus-ui`. The code
is the source of truth. `Theme.qml` holds sizes and motion, and
`LightPalette.qml` and `DarkPalette.qml` hold the colours. The style is liquid
glass: clear panes that float over a calm wallpaper and bend it at their edges.

![Light mode](images/prototype-light.png)

## Principles

1. **Clear glass, one accent.** Panes take their colour from the wallpaper. Teal
   marks the selected, active or focused element and nothing else.
2. **Readable first.** Text meets WCAG AA contrast in both modes, on glass and
   on the wallpaper. A unit test measures it on the palette colours.
3. **Keyboard equal to mouse.** Every control has a visible focus ring.
4. **Motion explains.** Things travel to their new place instead of blinking.
   Animations are short, and Reduce motion turns them off.
5. **Glass is optional.** Reduce transparency makes every pane solid.

## Colours

| Role | Light | Dark | Use |
| --- | --- | --- | --- |
| `background` | `#f3f5f6` | `#0f1416` | Track of the segmented control |
| `surface` | `#ffffff` | `#182023` | Panes when glass is off |
| `surfaceHover` | `#e8ecee` | `#222c30` | Hovered items, switches that are off |
| `border` | `#d5dcdf` | `#2c383d` | Decorative outlines |
| `controlBorder` | `#74838a` | `#73848b` | Outlines that identify a control |
| `textPrimary` | `#12191c` | `#edf2f3` | Main text |
| `textSecondary` | `#4d5b61` | `#a5b3b9` | Supporting text |
| `accent` | `#0b6e69` | `#56cfc4` | Selection, active state |
| `onAccent` | `#ffffff` | `#06201e` | Text and switch knob on accent |
| `danger` | `#b3261e` | `#ff8f8a` | Errors and actions that cannot be undone |
| `onDanger` | `#ffffff` | `#2b0504` | Text on danger |
| `accentSubtle` | `#d9eeec` | `#173a38` | Selected navigation item |
| `focus` | `#0b6e69` | `#56cfc4` | Focus ring |
| `glassTint` | `#ffffff`, 65 % | `#202e3a`, 44 % | Body of a pane |
| `glassRim` | `#ffffff`, 90 % | `#e6fffb`, 60 % | Light on the edge |
| `glassShadow` | `#284248`, 20 % | `#000000`, 45 % | Shadow below a pane |
| `wallpaperBase` | `#eaf1f2` | `#0a1019` | Wallpaper ground, window |
| `wallpaperPrimary` | `#bfe2de` | `#0c454e` | Middle ribbon |
| `wallpaperSecondary` | `#c9daf0` | `#1b2f5e` | Back ribbon and light |
| `wallpaperHighlight` | `#f3e7dc` | `#124849` | Front ribbon |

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
| `radiusSm`, `radiusMd`, `radiusLg`, `radiusXl` | 6, 10, 16, 24 px |
| `controlHeight` | 40 px |
| `durationFast`, `durationNormal`, `durationSlow` | 120, 200, 420 ms, or 0 with Reduce motion |
| `easeGlide` | Leaves gently and settles softly. For travel |
| `easeSpring` | Passes its target slightly. For release after a press |

`radiusSm` and `fontCaption` are defined but not used yet.

## Glass

`GlassScene` fills the window, paints `NexusWallpaper` and keeps two textures of
it, one sharp and one blurred. They are drawn again only when the wallpaper
changes. Each `GlassSurface` is one shader on top of them:

- The body shows the blurred wallpaper through `glassTint`.
- The outer 20 px bend the wallpaper like a lens, with slight colour fringes.
- A thin rim catches light from the upper left.
- `elevation` sets the shadow, which is drawn outside the item.

| Situation | What `GlassSurface` draws |
| --- | --- |
| Inside a `GlassScene` | Glass that refracts the wallpaper |
| No `GlassScene`, transparent window | Tint of at least 78 %, rim and shadow. The compositor has to blur what is behind |
| Reduce transparency, or no shader support | A solid pane in `solidColor` |

Rules for use: a `GlassScene` must cover the whole window, and no item above a
`GlassSurface` may set `layer.enabled`. Otherwise panes show the wrong part of
the wallpaper.

## Liquid motion

`LiquidSpan` moves two edges at different speeds, so a shape stretches on the
way and gathers itself at the end. `SelectionPill` uses it in `NavigationBar`
and `SegmentedControl`, and `NexusSwitch` uses it for its knob. `NexusPageStack`
fades pages and slides them in the direction of travel.

## Components

| Group | Types | Built on |
| --- | --- | --- |
| Controls | `NexusSwitch`, `NexusButton`, `NexusIconButton`, `NexusTextField`, `NexusSlider`, `NexusSelect`, `NexusListItem`, `NexusProgressBar`, `NexusScrollBar`, `NavigationItem`, the buttons in `SegmentedControl` | Qt Quick Templates |
| Overlays | `NexusDialog`, `NexusMenu`, `OverlayItem`, `FocusTrap` | Qt Quick, on the overlay of a `GlassScene` |
| Icons | `NexusSymbol`, a theme icon in one colour | Qt Quick |
| Containers | `NexusCard`, `NexusPage`, `NexusPageStack`, `NavigationBar`, `SegmentedControl` | Qt Quick and Qt Quick Layouts |
| Glass | `GlassScene`, `GlassSurface`, `NexusWallpaper` | Qt Quick shaders |
| Basic parts | `NexusLabel`, `FocusRing`, `SelectionPill`, `LiquidSpan` | Qt Quick |

For the controls, Qt supplies the behaviour and NEXUS supplies the look. Arrow
keys in `NavigationBar`, `SegmentedControl` and `NexusPage` are NEXUS code.

## Known limitations

- Reduce motion and Reduce transparency are NEXUS settings. The desktop's own
  settings are not read.
- Panes refract only the wallpaper, not other windows or content below them.
- Without a `GlassScene`, secondary text can fall below 4.5:1 over a very bright
  window in dark mode. Use primary text there or a stronger tint.
- Glass is tested with OpenGL on Mesa's software renderer. Vulkan and speed on
  real graphics hardware are not tested yet.
- The outline of `SegmentedControl` uses the decorative `border` colour. The
  selected option is marked by the accent colour and heavier text.

## Not decided yet

Icon set, window decorations, high contrast mode, and text scaling.

The logo and one wallpaper, in a dark and a light version, exist in
[`branding/`](../branding/README.md). Both are first versions: the name and logo
have had no trademark search, and a choice of wallpapers is open.
