#!/usr/bin/env python3
"""Makes every Inkleaf icon from one drawing: the leaf i (a cursive i whose dot
is a leaf), cream on dark ink. The app icon is the same everywhere; inside the
app the mark is drawn in the theme's colours (qt/qml/ui/Logo.qml, the same
paths as MARK below).

Needs Python 3 with Pillow, and Node with Playwright (its Chromium draws the
SVGs). From the repository's root:  python3 branding/make_icons.py
"""
import json
import os
import subprocess
import sys
import tempfile

from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BRANDING = os.path.join(ROOT, "branding")

# The colours: dark ink (a top-left to bottom-right gradient), the cream mark,
# and the leaf's vein in the ink (cut out of the leaf where SVG masks work).
INK_TOP, INK_BOTTOM, INK = "#262a33", "#14161b", "#1d2027"
CREAM = "#f4ecd8"

# The mark, in a 1024 square: the i's stroke, and the leaf (its dot) with its vein.
STEM = "M394 560 C440 512 482 470 512 462 C524 560 506 660 500 716 C494 782 562 790 628 734"
STEM_WIDTH = 74
LEAF_AT = "translate(548,304) rotate(38)"
LEAF = "M0,-112 C76,-66 86,38 0,98 C-86,38 -76,-66 0,-112 Z"
VEIN = "M0,-76 C5,-24 4,28 0,72"
VEIN_WIDTH = 15
# Its middle and height (stroke included), to place it.
MARK_CX, MARK_CY, MARK_H = 515, 501, 630


def mark(scale, fg, vein, cut=False):
    """The mark centred in the square, `scale` times its drawn size."""
    place = f"translate(512 516) scale({scale}) translate({-MARK_CX} {-MARK_CY})"
    stem = f'<path d="{STEM}" fill="none" stroke="{fg}" stroke-width="{STEM_WIDTH}" stroke-linecap="round" stroke-linejoin="round"/>'
    if cut:  # the vein see-through (for Android's one-colour icon)
        leaf = (f'<mask id="vein" maskUnits="userSpaceOnUse" x="-200" y="-200" width="400" height="400">'
                f'<rect x="-200" y="-200" width="400" height="400" fill="#fff"/>'
                f'<path d="{VEIN}" fill="none" stroke="#000" stroke-width="{VEIN_WIDTH}" stroke-linecap="round"/></mask>'
                f'<path d="{LEAF}" fill="{fg}" mask="url(#vein)"/>')
    else:  # (Qt's SVG has no masks: the vein is drawn in the background's colour)
        leaf = f'<path d="{LEAF}" fill="{fg}"/><path d="{VEIN}" fill="none" stroke="{vein}" stroke-width="{VEIN_WIDTH}" stroke-linecap="round"/>'
    return f'<g transform="{place}">{stem}<g transform="{LEAF_AT}">{leaf}</g></g>'


def svg(body, comment):
    return f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 1024 1024">\n  <!-- {comment} -->\n  {body}\n</svg>\n'


GRADIENT = (f'<defs><linearGradient id="ink" x1="0.2" y1="0" x2="0.8" y2="1">'
            f'<stop offset="0" stop-color="{INK_TOP}"/><stop offset="1" stop-color="{INK_BOTTOM}"/></linearGradient></defs>')

ICONS = {
    # The master: the rounded square (the window icon, Windows, Linux, Android before 8).
    "icon.svg": svg(GRADIENT + '<rect x="48" y="48" width="928" height="928" rx="224" fill="url(#ink)"/>' + mark(1.08, CREAM, INK),
                    "Inkleaf app icon: the leaf i, cream on dark ink. Made by branding/make_icons.py."),
    # Android's round launcher icon.
    "icon-round.svg": svg(GRADIENT + '<circle cx="512" cy="512" r="464" fill="url(#ink)"/>' + mark(0.98, CREAM, INK),
                          "Inkleaf round launcher icon (Android). Made by branding/make_icons.py."),
    # Android 8+: the mark alone, inside the safe zone (66 of 108 dp), on the ink background colour.
    "icon-foreground.svg": svg(mark(0.86, CREAM, INK), "Inkleaf adaptive icon foreground (Android). Made by branding/make_icons.py."),
    # Android 13+ themed icons: one colour, which the system tints.
    "icon-monochrome.svg": svg(mark(0.86, "#ffffff", None, cut=True), "Inkleaf themed icon (Android 13+). Made by branding/make_icons.py."),
}

ANDROID = {"mdpi": 1, "hdpi": 1.5, "xhdpi": 2, "xxhdpi": 3, "xxxhdpi": 4}


def main():
    for name, text in ICONS.items():
        with open(os.path.join(BRANDING, name), "w") as f:
            f.write(text)
    # (The app's own copy: its window icon.)
    with open(os.path.join(ROOT, "qt", "assets", "icon.svg"), "w") as f:
        f.write(ICONS["icon.svg"])

    res = os.path.join(ROOT, "qt", "android", "res")
    jobs = []
    for density, k in ANDROID.items():
        d = os.path.join(res, f"mipmap-{density}")
        jobs += [("icon.svg", round(48 * k), os.path.join(d, "ic_launcher.png")),
                 ("icon-round.svg", round(48 * k), os.path.join(d, "ic_launcher_round.png")),
                 ("icon-foreground.svg", round(108 * k), os.path.join(d, "ic_launcher_foreground.png")),
                 ("icon-monochrome.svg", round(108 * k), os.path.join(d, "ic_launcher_monochrome.png"))]
    tmp = tempfile.mkdtemp()
    ico_sizes = [16, 20, 24, 32, 40, 48, 64, 128, 256]
    jobs += [("icon.svg", s, os.path.join(tmp, f"ico-{s}.png")) for s in ico_sizes]
    jobs += [("icon.svg", 256, os.path.join(ROOT, "qt", "packaging", "icons", "inkleaf.png"))]
    jobs = [{"svg": os.path.join(BRANDING, s), "size": n, "out": o} for s, n, o in jobs]
    listing = os.path.join(tmp, "jobs.json")
    with open(listing, "w") as f:
        json.dump(jobs, f)
    subprocess.run(["node", os.path.join(BRANDING, "render.js"), listing], check=True)

    # Windows: one .ico with every size (each drawn at its own size, not scaled down).
    images = [Image.open(os.path.join(tmp, f"ico-{s}.png")).convert("RGBA") for s in ico_sizes]
    images[-1].save(os.path.join(ROOT, "qt", "packaging", "inkleaf.ico"), sizes=[(s, s) for s in ico_sizes], append_images=images[:-1])
    print(f"made {len(jobs) - len(ico_sizes) + 1} pictures and inkleaf.ico")


if __name__ == "__main__":
    sys.exit(main())
