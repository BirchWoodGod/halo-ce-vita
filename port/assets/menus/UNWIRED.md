# Menu functions that are not wired yet

The PC version's menus (`ce/`, from `tools/ce_menus.py`) run functions of the game's. These do nothing
yet (`port/linux/game/menu_functions.c`), so what they fill in (lists, values) is empty, and what they
do (save a setting, join a game) does not happen; the screens open and close as the PC version's.

- The PC version's own functions, which the Xbox's game has not.
- The Xbox's functions that the PC version rewrote for its own widgets, written `unwired <name>` in the
  files: run on the PC widgets, the Xbox's would stop the game.

| Function | Uses | |
| --- | --- | --- |
| `common button bar update` | 3 | PC function |

Wired: `controls begin binding`, `direct ip connect go`, `direct ip connect init`, `direct ip connect update`, `direct ip edit field`, `emit custom activation event`, `main menu quit game`, `mouse emit accept event`, `mouse emit back event`, `profile manager select`, `profile set edit begin`, `single prev cl item activated`.
