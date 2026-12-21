# Inkleaf branding

The mark is the **leaf i**: a cursive i whose dot is a leaf.

- **The app icon** is the same everywhere, whatever theme is chosen: the mark
  in cream (`#f4ecd8`) on dark ink (a gradient `#262a33` → `#14161b`; Android's
  adaptive background is `#1d2027`).
- **Inside the app** the mark is drawn in the chosen theme's colours: on the
  accent, in the colour that goes on it (`qt/qml/ui/Logo.qml`).

Everything is made by one script, from the paths in it:

    python3 branding/make_icons.py

It needs Python 3 with Pillow, and Node with Playwright (its Chromium draws
the SVGs; `branding/render.js`). It writes:

| File | Used for |
|---|---|
| `icon.svg` (and `qt/assets/icon.svg`) | The master: the window icon, and every rounded-square icon |
| `icon-round.svg` | Android's round launcher icon |
| `icon-foreground.svg` | Android 8+ adaptive icon: the mark inside the safe zone |
| `icon-monochrome.svg` | Android 13+ themed icons (one colour, tinted by the system) |
| `qt/android/res/mipmap-*/ic_launcher*.png` | Android, at each density |
| `qt/packaging/inkleaf.ico` | Windows (the app and its installer), 16–256 px |
| `qt/packaging/icons/inkleaf.png` | Linux (256 px) |

Changing the mark: edit `STEM`, `LEAF` and `VEIN` in `make_icons.py` (and the
same paths in `qt/qml/ui/Logo.qml`), then run the script.
