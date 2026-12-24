#!/usr/bin/env python3
"""Renders DKrumpp's HD controller buttons (hd_buttons_v1.zip, his 4096-pixel
PNGs, unpacked) into the icons the builds embed (port/assets/buttons_hd,
committed), for the overlay's prompts (port/linux/src/ui_overlay.c):

    python3 tools/hd_button_assets.py .../hd_buttons_v1

Each icon is cut square around what it draws (its longer side, a little
room around it), then shrunk to ICON_SIZE pixels each way, as
port/assets/prompts' are. The art is used with DKrumpp's permission, with
credit; it is not under Chupathingy's license (port/assets/buttons_hd/
README.md, docs/permissions.md). Needs Pillow.

The Duke's "Dark Gems" (input.button_look = "dark_gems") come from another
source: the menus' A, B, X and Y button redraws (a_butn__0.png and the
others, 256 pixels) saulob added to OpenCE on 2026-10-02 and MrBruh adjusted
on 2026-10-10, both under CC0 1.0 before OpenCE's license change, the set
OpenH1 shows as Dark Gems. They go in port/assets/buttons_dark:

    python3 tools/hd_button_assets.py --dark-gems FOLDER
"""

import sys
from pathlib import Path

from PIL import Image, ImageFilter

ROOT = Path(__file__).resolve().parent.parent
OUTPUT = ROOT / "port/assets/buttons_hd"
# (the Dark Gems' folder: not DKrumpp's art, so not beside it)
DARK_OUTPUT = ROOT / "port/assets/buttons_dark"
ICON_SIZE = 128
# (the room around an icon, of its longer side)
MARGIN = 0.02
# the icons, by their names here and his: the Duke's (the original Xbox
# controller's) in his gem style, its face buttons flat too, then the
# PlayStation's and the Switch's face buttons, gem and flat
ICONS = {
    "duke-a-gem": "A_gem", "duke-b-gem": "B_gem", "duke-x-gem": "X_gem", "duke-y-gem": "Y_gem",
    "duke-start": "start", "duke-trigger-left": "trigger_left", "duke-trigger-right": "trigger_right",
    "duke-white": "white_button", "duke-black": "black_button", "duke-back": "back",
    "duke-a-flat": "A_simple", "duke-b-flat": "B_simple", "duke-x-flat": "X_simple", "duke-y-flat": "Y_simple",
    "ps-cross-gem": "X-PS_gem", "ps-circle-gem": "circle_gem", "ps-square-gem": "square_gem",
    "ps-triangle-gem": "triangle_gem",
    "ps-cross-flat": "X-PS_simple", "ps-circle-flat": "circle_simple", "ps-square-flat": "square_simple",
    "ps-triangle-flat": "triangle_simple",
    "switch-a-gem": "A_switch", "switch-b-gem": "B_switch", "switch-x-gem": "X_switch", "switch-y-gem": "Y_switch",
    "switch-a-flat": "A-switch_simple", "switch-b-flat": "B-switch_simple", "switch-x-flat": "X-switch_simple",
    "switch-y-flat": "Y-switch_simple",
}
# the Dark Gems, by their names here and the redraws' files
DARK_GEMS = {"duke-a-dark": "a_butn__0", "duke-b-dark": "b_butn__0", "duke-x-dark": "x_butn__0",
             "duke-y-dark": "y_butn__0"}
# the icons drawn with a light rim around them, as the others' white one:
# the black button, which is black on the menus' dark blues
RIMMED = {"duke-black"}


def rimmed(icon: Image.Image) -> Image.Image:
    """An icon over a light grey rim a few pixels wide, its shape grown"""
    alpha = icon.getchannel("A").filter(ImageFilter.MaxFilter(9))
    rim = Image.new("RGBA", icon.size, (200, 204, 212, 255))
    rim.putalpha(alpha)
    rim.alpha_composite(icon)
    return rim


def main() -> int:
    icons, output = ICONS, OUTPUT
    if len(sys.argv) == 3 and sys.argv[1] == "--dark-gems":
        icons, output = DARK_GEMS, DARK_OUTPUT
    elif len(sys.argv) != 2:
        sys.exit("usage: hd_button_assets.py [--dark-gems] FOLDER (hd_buttons_v1.zip unpacked, or the redraws)")
    source = Path(sys.argv[-1])
    output.mkdir(parents=True, exist_ok=True)
    for name, his in icons.items():
        image = Image.open(source / f"{his}.png").convert("RGBA")
        left, top, right, bottom = image.getbbox()
        side = max(right - left, bottom - top)
        side = int(side * (1 + 2 * MARGIN))
        x0 = (left + right) // 2 - side // 2
        y0 = (top + bottom) // 2 - side // 2
        square = Image.new("RGBA", (side, side), (0, 0, 0, 0))
        square.paste(image.crop((x0, y0, x0 + side, y0 + side)), (0, 0))
        icon = square.resize((ICON_SIZE, ICON_SIZE), Image.LANCZOS)
        if name in RIMMED:
            icon = rimmed(icon)
        icon.save(output / f"{name}.png", optimize=True)
        print((output / f"{name}.png").relative_to(ROOT))
    return 0


if __name__ == "__main__":
    sys.exit(main())
