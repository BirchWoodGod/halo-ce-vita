# Dark Gems buttons

The original Xbox controller's (the Duke's) A, B, X and Y as the menus' own
button art, for `input.button_look = "dark_gems"` (the prompts in the menus
and the Delta Guide, `port/linux/src/ui_overlay.c`). Its other buttons keep
DKrumpp's gems (`port/assets/buttons_hd`).

These are the menus' button redraws (`a_butn__0.png` and the others, from
`a_butn.svg` and the others) that saulob added to OpenCE on 2026-10-02 and
MrBruh adjusted on 2026-10-10, both before OpenCE's license change, while
OpenCE was under CC0 1.0. OpenH1 carries the same files and shows them as its
"Dark Gems" button style. They stay CC0 1.0 (`LICENSES/CC0-1.0.txt`); thanks
to saulob, MrBruh and OpenH1.

`tools/hd_button_assets.py --dark-gems FOLDER` renders the PNGs here
(128x128, committed) from the four 256-pixel PNGs, cut square around what
they draw.
