#!/usr/bin/env python3
"""Erzeugt Icons, Mauszeiger, Sperrbilder und das Startsymbol des Windows-Reskins.

Farben und Logo stammen aus desktop/nexus-ui und branding/. Die Originale werden
nur gelesen. Aufruf: python3 windows-reskin/source/build_assets.py
Benötigt: pip install cairosvg pillow
"""
import io
import math
import re
import shutil
import struct
from pathlib import Path

import cairosvg
from PIL import Image

HERE = Path(__file__).resolve().parent
KIT = HERE.parent
REPO = KIT.parent
ASSETS = KIT / "assets"

# Farbrollen aus DarkPalette.qml und LightPalette.qml.
INK, PANEL, HOVER = "#0f1416", "#182023", "#222c30"
LIGHT, MUTED, EDGE = "#edf2f3", "#a5b3b9", "#73848b"
TEAL, TEAL_DEEP, RIBBON = "#56cfc4", "#0b6e69", "#0c454e"
DANGER = "#b3261e"


def svg(body, size):
    return f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {size} {size}">{body}</svg>'


def render(source, pixels):
    data = cairosvg.svg2png(bytestring=source.encode(), output_width=pixels, output_height=pixels)
    return Image.open(io.BytesIO(data)).convert("RGBA")


def dib(image):
    """32-Bit-Bitmap mit Maske, wie .ico und .cur sie erwarten."""
    w, h = image.size
    r, g, b, a = image.transpose(Image.Transpose.FLIP_TOP_BOTTOM).split()
    pixels = Image.merge("RGBA", (b, g, r, a)).tobytes()
    stride = (w + 31) // 32 * 4
    alpha = a.tobytes()
    mask = bytearray(stride * h)
    for y in range(h):
        for x in range(w):
            if alpha[y * w + x] == 0:
                mask[y * stride + x // 8] |= 0x80 >> (x % 8)
    header = struct.pack("<IiiHHIIiiII", 40, w, h * 2, 1, 32, 0, len(pixels) + len(mask), 0, 0, 0, 0)
    return header + pixels + bytes(mask)


def container(images, hotspot=None):
    """Baut eine .ico-Datei oder, mit hotspot in Bruchteilen der Größe, eine .cur-Datei."""
    kind = 1 if hotspot is None else 2
    head, blobs, offset = struct.pack("<HHH", 0, kind, len(images)), b"", 6 + 16 * len(images)
    for image in images:
        n = image.width
        if n == 256 and hotspot is None:
            buffer = io.BytesIO()
            image.save(buffer, "PNG")
            blob = buffer.getvalue()
        else:
            blob = dib(image)
        a, b = (1, 32) if hotspot is None else (round(hotspot[0] * n), round(hotspot[1] * n))
        head += struct.pack("<BBBBHHII", n % 256, n % 256, 0, 0, a, b, len(blob), offset)
        offset += len(blob)
        blobs += blob
    return head + blobs


def chunk(name, data):
    return name + struct.pack("<I", len(data)) + data + b"\0" * (len(data) % 2)


def animation(frames, jiffies):
    """Baut eine .ani-Datei. Ein Jiffy ist 1/60 Sekunde."""
    header = struct.pack("<9I", 36, len(frames), len(frames), 0, 0, 0, 0, jiffies, 1)
    body = b"ACON" + chunk(b"anih", header) + chunk(b"LIST", b"fram" + b"".join(chunk(b"icon", f) for f in frames))
    return b"RIFF" + struct.pack("<I", len(body)) + body


# --- Icons, 256er Raster -----------------------------------------------------

DEFS = f"""<defs>
<linearGradient id="tile" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="{HOVER}"/><stop offset="1" stop-color="{INK}"/></linearGradient>
<linearGradient id="glass" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="{TEAL}"/><stop offset="1" stop-color="#2a9b93"/></linearGradient>
<linearGradient id="back" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="{TEAL_DEEP}"/><stop offset="1" stop-color="{RIBBON}"/></linearGradient>
<linearGradient id="rim" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#e6fffb" stop-opacity="0.9"/><stop offset="1" stop-color="#e6fffb" stop-opacity="0.1"/></linearGradient>
</defs>"""

FOLDER = """<path d="M20 74a24 24 0 0 1 24-24h50a24 24 0 0 1 17 7l15 15h86a24 24 0 0 1 24 24v90H20z" fill="url(#back)"/>
<rect x="14" y="92" width="228" height="126" rx="24" fill="url(#glass)"/>
<rect x="17" y="95" width="222" height="120" rx="21" fill="none" stroke="url(#rim)" stroke-width="6"/>"""


def mark(x, y, scale):
    """Das N aus branding/logos/nexus-mark.svg, unverändert, nur verschoben und skaliert."""
    text = (REPO / "branding/logos/nexus-mark.svg").read_text()
    inner = re.sub(r"<title>.*?</title>|<!--.*?-->", "", re.search(r"<svg[^>]*>(.*)</svg>", text, re.S)[1])
    return f'<g transform="translate({x} {y}) scale({scale}) translate(-128 -128)">{inner}</g>'


BIN = f"""<path d="M56 84h144l-13 132a24 24 0 0 1-24 22H93a24 24 0 0 1-24-22z" fill="url(#tile)" stroke="{EDGE}" stroke-width="8"/>
<path d="M104 124l5 76M152 124l-5 76" stroke="{MUTED}" stroke-width="14" stroke-linecap="round"/>"""
LID = f"""<path d="M100 56V46a16 16 0 0 1 16-16h24a16 16 0 0 1 16 16v10" fill="none" stroke="{EDGE}" stroke-width="14"/>
<rect x="34" y="56" width="188" height="30" rx="15" fill="{LIGHT}" stroke="{EDGE}" stroke-width="6"/>"""

ICONS = {
    "folder": FOLDER,
    "user-folder": FOLDER + f'<g fill="{INK}"><circle cx="128" cy="134" r="20"/><path d="M88 196a40 34 0 0 1 80 0z"/></g>',
    "this-pc": f"""<path d="M104 190h48l8 34H96z" fill="{EDGE}"/><rect x="72" y="216" width="112" height="18" rx="9" fill="{MUTED}"/>
<rect x="14" y="30" width="228" height="164" rx="26" fill="url(#tile)" stroke="{EDGE}" stroke-width="8"/>""" + mark(128, 112, 0.86),
    "network": f"""<rect x="12" y="12" width="232" height="232" rx="58" fill="url(#tile)" stroke="{EDGE}" stroke-width="8"/>
<path d="M128 82L76 174H180z" fill="none" stroke="{LIGHT}" stroke-width="18" stroke-linejoin="round"/>
<g fill="{TEAL}"><circle cx="128" cy="80" r="28"/><circle cx="76" cy="174" r="28"/><circle cx="180" cy="174" r="28"/></g>""",
    "recycle-empty": BIN + LID,
    "recycle-full": f"""<g fill="url(#glass)" stroke="{TEAL_DEEP}" stroke-width="6"><rect x="68" y="22" width="62" height="80" rx="10" transform="rotate(-12 99 62)"/>
<rect x="124" y="16" width="62" height="86" rx="10" transform="rotate(10 155 59)"/></g>""" + BIN
    + f'<rect x="34" y="70" width="188" height="28" rx="14" fill="{LIGHT}" stroke="{EDGE}" stroke-width="6"/>',
}
ICON_SIZES = (16, 20, 24, 32, 40, 48, 64, 96, 256)

# --- Mauszeiger, 32er Raster --------------------------------------------------

CURSOR_SIZES = (32, 48, 64, 96, 128)
ANIMATED_SIZES = (32, 48, 64)


def line(path, width=2.0):
    """Dunkle Linie mit heller Kante: auf jedem Untergrund sichtbar."""
    common = f'd="{path}" fill="none" stroke-linecap="round" stroke-linejoin="round"'
    return f'<path {common} stroke="{LIGHT}" stroke-width="{width + 2.4}"/><path {common} stroke="{INK}" stroke-width="{width}"/>'


ARROW = f'<path d="M4 3.4V23.6L9.9 18.2L18.4 17.6Z" fill="{INK}" stroke="{LIGHT}" stroke-width="1.9" stroke-linejoin="round"/>'
RESIZE = "M16 5V27M11.5 9.5L16 5L20.5 9.5M11.5 22.5L16 27L20.5 22.5"
HAND_PARTS = [
    "M12.4 5.2V19", "M16.2 13.4V19", "M19.8 14.2V19", "M23.2 15.4V20", "M7.6 17.2L11.6 21.6",
]


def turned(body, angle):
    return f'<g transform="rotate({angle} 16 16)">{body}</g>'


def hand():
    palm = "M10.4 18H25V21.5A6.6 6.6 0 0 1 18.4 28H17A7 7 0 0 1 11.4 25L8.6 21Z"
    out = ""
    for colour, extra in ((LIGHT, 1.9), (INK, 0)):
        out += "".join(f'<path d="{p}" stroke="{colour}" stroke-width="{3.2 + extra}" stroke-linecap="round" fill="none"/>' for p in HAND_PARTS)
        out += f'<path d="{palm}" fill="{colour}" stroke="{colour}" stroke-width="{extra}" stroke-linejoin="round"/>'
    return out + f'<path d="M14.3 15.5V19M18 16V19M21.5 16.8V19" stroke="{MUTED}" stroke-width="0.7" stroke-linecap="round"/>'


def ring(cx, cy, radius, width, phase):
    """Drehender Bogen in der Akzentfarbe, denn er zeigt Aktivität."""
    length = 2 * math.pi * radius
    return f"""<circle cx="{cx}" cy="{cy}" r="{radius}" fill="none" stroke="{LIGHT}" stroke-width="{width + 1.8}"/>
<circle cx="{cx}" cy="{cy}" r="{radius}" fill="none" stroke="{INK}" stroke-width="{width}"/>
<circle cx="{cx}" cy="{cy}" r="{radius}" fill="none" stroke="{TEAL}" stroke-width="{width * 0.8}" stroke-linecap="round"
 stroke-dasharray="{length * 0.3} {length}" transform="rotate({phase} {cx} {cy})"/>"""


def badge(inner):
    return f'<circle cx="23" cy="23" r="7" fill="{INK}" stroke="{LIGHT}" stroke-width="1.6"/>{inner}'


CURSORS = {
    "arrow": (ARROW, (4, 3)),
    "help": (ARROW + badge(f'<path d="M20.9 21.4A2.2 2.2 0 1 1 23.2 23.6V24.3" fill="none" stroke="{TEAL}" stroke-width="1.7" stroke-linecap="round"/><circle cx="23.2" cy="26.9" r="1.05" fill="{TEAL}"/>'), (4, 3)),
    "pin": (ARROW + badge(f'<path d="M23 27.6C20.6 24.8 20 23.6 20 22.2A3 3 0 0 1 26 22.2C26 23.6 25.4 24.8 23 27.6Z" fill="{TEAL}"/>'), (4, 3)),
    "person": (ARROW + badge(f'<g fill="{TEAL}"><circle cx="23" cy="21" r="2"/><path d="M19.4 26.6A3.6 3.2 0 0 1 26.6 26.6Z"/></g>'), (4, 3)),
    "crosshair": (line("M16 4V28M4 16H28", 1.4), (16, 16)),
    "ibeam": (line("M12 5.5C14.5 5.5 16 6.5 16 8.5C16 6.5 17.5 5.5 20 5.5M16 8.5V23.5M12 26.5C14.5 26.5 16 25.5 16 23.5C16 25.5 17.5 26.5 20 26.5", 1.5), (16, 16)),
    "pen": (f'<path d="M4 4L6.4 12.2L20.6 26.4A3.4 3.4 0 0 0 26.4 20.6L12.2 6.4Z" fill="{INK}" stroke="{LIGHT}" stroke-width="1.9" stroke-linejoin="round"/><path d="M17.8 23.6L23.6 17.8" stroke="{TEAL}" stroke-width="2"/>', (4, 4)),
    "no": (f'<circle cx="16" cy="16" r="10" fill="none" stroke="{LIGHT}" stroke-width="5.4"/><path d="M9 9L23 23" stroke="{LIGHT}" stroke-width="5.4"/>'
           f'<circle cx="16" cy="16" r="10" fill="none" stroke="{DANGER}" stroke-width="3"/><path d="M9 9L23 23" stroke="{DANGER}" stroke-width="3"/>', (16, 16)),
    "size-ns": (line(RESIZE), (16, 16)),
    "size-we": (turned(line(RESIZE), 90), (16, 16)),
    "size-nwse": (turned(line(RESIZE), -45), (16, 16)),
    "size-nesw": (turned(line(RESIZE), 45), (16, 16)),
    "size-all": (line("M16 4V28M4 16H28M12.8 7.2L16 4L19.2 7.2M12.8 24.8L16 28L19.2 24.8M7.2 12.8L4 16L7.2 19.2M24.8 12.8L28 16L24.8 19.2", 1.8), (16, 16)),
    "up": (line("M16 4V27M10 10L16 4L22 10", 2.2), (16, 4)),
    "hand": (hand(), (12.4, 4)),
}
FRAMES = 18
ANIMATED = {
    "working": (lambda phase: ARROW + ring(23, 23, 5.4, 2.6, phase), (4, 3)),
    "busy": (lambda phase: ring(16, 16, 9.5, 4, phase), (16, 16)),
}


def build_lockscreen(mode):
    """Das Hintergrundbild mit dem Schriftzug aus dem Repository unten links."""
    picture = Image.open(REPO / f"branding/wallpapers/nexus-{mode}.png").convert("RGB")
    logo = cairosvg.svg2png(url=str(REPO / f"branding/logos/nexus-wordmark-{mode}.svg"), output_width=460)
    logo = Image.open(io.BytesIO(logo)).convert("RGBA")
    picture.paste(logo, (300, 1660), logo)
    picture.save(ASSETS / f"wallpapers/nexus-lockscreen-{mode}.png")


def main():
    for mode in ("dark", "light"):
        shutil.copyfile(REPO / f"branding/wallpapers/nexus-{mode}.png", ASSETS / f"wallpapers/nexus-{mode}.png")
        build_lockscreen(mode)

    for name, body in ICONS.items():
        source = svg(DEFS + body, 256)
        (HERE / "icons").mkdir(exist_ok=True)
        (HERE / f"icons/{name}.svg").write_text(source + "\n")
        (ASSETS / f"icons/{name}.ico").write_bytes(container([render(source, n) for n in ICON_SIZES]))
    logo = (REPO / "branding/logos/nexus-logo.svg").read_text()
    (ASSETS / "icons/nexus.ico").write_bytes(container([render(logo, n) for n in ICON_SIZES]))
    render(logo, 96).save(ASSETS / "start/nexus-start.png")

    for name, (body, spot) in CURSORS.items():
        source, hotspot = svg(body, 32), (spot[0] / 32, spot[1] / 32)
        (ASSETS / f"cursors/nexus-{name}.cur").write_bytes(container([render(source, n) for n in CURSOR_SIZES], hotspot))
    for name, (draw, spot) in ANIMATED.items():
        hotspot = (spot[0] / 32, spot[1] / 32)
        frames = [container([render(svg(draw(360 * i / FRAMES), 32), n) for n in ANIMATED_SIZES], hotspot) for i in range(FRAMES)]
        (ASSETS / f"cursors/nexus-{name}.ani").write_bytes(animation(frames, 3))


if __name__ == "__main__":
    main()
