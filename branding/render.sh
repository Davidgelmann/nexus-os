#!/usr/bin/env bash
# Renders the PNG files that the boot themes and the wallpaper package need from
# the SVG sources in this folder. Run it after changing an SVG and commit both:
# the package build uses the PNG files, so that it does not depend on a renderer.
#
# Usage: branding/render.sh [--dry-run]
#
#   --dry-run   print the commands without running them
#   -h, --help  show this help
#
# Needs rsvg-convert from librsvg2-bin, and python3 with python3-numpy and
# python3-pil. The development container does not have them all. Exit codes: 0 success, 1 failed, 2 usage, 3 missing command.
set -euo pipefail
# shellcheck source=tools/lib/common.sh
source "$(dirname -- "${BASH_SOURCE[0]}")/../tools/lib/common.sh"

while [[ $# -gt 0 ]]; do
    case "$1" in
    --dry-run) DRY_RUN=1 && shift ;;
    -h | --help) print_help "$0" && exit 0 ;;
    *) die "$EXIT_USAGE" "Unknown option: $1" ;;
    esac
done
[[ "$DRY_RUN" == 1 ]] || require_commands rsvg-convert python3
cd -- "$REPO_ROOT/branding"

# render SOURCE TARGET WIDTH: the height follows from the source.
render() { run rsvg-convert --width "$3" --keep-aspect-ratio --output "$2" "$1"; }

# ribbons SOURCE TARGET WIDTH: the same for pictures with soft, dithered light.
ribbons() { run python3 ribbons.py "$1" "$2" "$3"; }

ribbons wallpapers/nexus-dark.svg wallpapers/nexus-dark.png 3840
ribbons wallpapers/nexus-light.svg wallpapers/nexus-light.png 3840
ribbons wallpapers/nexus-dark.svg wallpapers/screenshot.png 500
ribbons wallpapers/nexus-dark.svg wallpapers/preview-dark.png 600
ribbons wallpapers/nexus-light.svg wallpapers/preview-light.png 600

ribbons grub/background.svg plymouth/theme/background.png 1920
render logos/nexus-mark.svg plymouth/theme/logo.png 160
render logos/nexus-wordmark-dark.svg plymouth/theme/wordmark.png 200
render plymouth/track.svg plymouth/theme/track.png 240
render plymouth/bar.svg plymouth/theme/bar.png 240
render plymouth/entry.svg plymouth/theme/entry.png 360
render plymouth/bullet.svg plymouth/theme/bullet.png 10

ribbons grub/background.svg grub/theme/background.png 1920
render logos/nexus-wordmark-dark.svg grub/theme/logo.png 320

# GRUB builds the box of an entry from four corners, four edges and a centre.
# Entries that are not selected get an invisible box, or their text would sit
# lower than the selected one's.
# slice NAME X Y WIDTH HEIGHT: renders this part of the source, twice.
slice() {
    local part="width=\"$4\" height=\"$5\" viewBox=\"$2 $3 $4 $5\"" style colour
    for style in select item; do
        colour='#56cfc4'
        [[ "$style" == select ]] || colour=none
        if [[ "$DRY_RUN" == 1 ]]; then
            run rsvg-convert --output "grub/theme/${style}_$1.png" "$part"
            continue
        fi
        sed -e "s/width=\"28\" height=\"28\" viewBox=\"0 0 28 28\"/$part/" -e "s/#56cfc4/$colour/" grub/select.svg |
            rsvg-convert --output "grub/theme/${style}_$1.png"
    done
}
slice nw 0 0 10 10
slice n 10 0 8 10
slice ne 18 0 10 10
slice w 0 10 10 8
slice c 10 10 8 8
slice e 18 10 10 8
slice sw 0 18 10 10
slice s 10 18 8 10
slice se 18 18 10 10
