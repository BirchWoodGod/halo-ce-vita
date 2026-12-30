# Xbox 360 and Xbox Slim buttons (chester)

chester's redraws of the Xbox 360 controller's buttons and the original
Xbox Controller S's (the Slim's), for `input.button_style = "xbox_360"` and
`"xbox_slim"` (`port/linux/src/ui_overlay.c`: the menus' and the Delta
Guide's prompts, and a game's with `input.hud_buttons = "hd"`). The Slim
style uses the 360's A, B, X and Y, as the Controller S's look the same,
with its own white and black buttons, Start and Back, and the Duke's
triggers. The 360 style's bumpers and triggers are snapchipper's
(`port/assets/prompts`).

**By chester (chestahh), credit chester.** He drew them for OpenCE (pull
request #953, commit 98f339e89, 2026-12-22) and relicensed his own work to
GPL-3.0-or-later for us ([docs/permissions.md](../../../docs/permissions.md)).
Only his 360 and Slim redraws are here, not the other button sets in that
folder of OpenCE's.

`source/svg` holds his SVGs and `source/redraw` their 512-pixel PNG exports,
as they are in OpenCE. `tools/hd_button_assets.py` renders the PNGs here
(128x128, committed) from the exports:

    python3 tools/hd_button_assets.py --chester port/assets/buttons_360/source/redraw

| Files | Buttons |
| --- | --- |
| `x360-{a,b,x,y}` | A, B, X, Y (the 360's and the Slim's) |
| `x360-start`, `x360-back` | The 360's Start and Back |
| `slim-white`, `slim-black` | The Slim's white and black buttons (LB and RB) |
| `slim-start`, `slim-back` | The Slim's Start and Back |
