# Branding

Visual assets for NEXUS OS. Colours and typography for programs live in
`desktop/nexus-ui`, described in [DESIGN_SYSTEM.md](../docs/DESIGN_SYSTEM.md).
The package `nexus-branding` installs these files, see
[distribution/README.md](../distribution/README.md).

| Folder | Content |
| --- | --- |
| `logos/` | `nexus-logo.svg` on a tile for icons, `nexus-mark.svg` without it for dark backgrounds, and a wordmark for dark and light backgrounds |
| `wallpapers/` | One wallpaper in a dark and a light version. Plasma follows the colour scheme |
| `plymouth/` | Boot splash with progress bar, passphrase field and messages. `theme/` is what gets installed |
| `grub/` | Boot menu theme. `theme/` is what gets installed |
| `icons/`, `themes/` | Empty until Phase 3: icon theme, window decorations |
| `fonts/` | Empty. Inter comes from the `fonts-inter` package |

## Changing an image

The SVG files are the sources. Edit them, run `branding/render.sh`, look at the
result and commit both. The script needs `rsvg-convert` from `librsvg2-bin`, and
`python3-numpy` and `python3-pil`, which the development container does not all
have. Another version of them can write
different bytes for the same picture, so the PNG files are committed instead of
being made by the package build.

`ribbons.py` draws the wallpapers and the boot background. Their SVG files hold
colours and curves only, so another program shows them as flat shapes. The
script uses the formulas of `desktop/nexus-ui/shaders/wallpaper.frag` and dithers
the result, so that dark gradients show no bands.

## GRUB theme

A `grub.cfg` must load `inter-18.pf2` and `inter-24.pf2` with `loadfont` and
switch to `gfxterm` before it sets `theme`. The fonts are made during the
package build. On an installed system `grub-mkconfig` does all this, because the
package puts `GRUB_THEME` into `/etc/default/grub.d/50-nexus.cfg`.

## Authors and licences

| Files | Author | Licence |
| --- | --- | --- |
| All `.svg` and `.png` files | NEXUS OS contributors | CC-BY-SA-4.0 |
| Scripts, `theme.txt`, `nexus.script`, other text files | NEXUS OS contributors | GPL-3.0-or-later |
| `inter-*.pf2`, only in the built package | The Inter Project Authors | OFL-1.1 |

All artwork is original. Add the author and licence of every new asset to this
table. Do not add Ubuntu, Canonical or KDE trademarks.

## Known limitations

- The name and logo have had no trademark search.
- The wallpaper is one 3840x2160 picture. Plasma scales and crops it.
