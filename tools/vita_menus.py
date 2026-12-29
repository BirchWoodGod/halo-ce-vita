#!/usr/bin/env python3
"""The Vita's own menu files, embedded in the program in the game's place.

    python3 tools/vita_menus.py --out build/vita/menus

The game's menus are XML files embedded in it (chupathingyce/port/assets/
menus, tools/embed_assets.py). The Vita keeps to the Chupathingy menus and
the console rows the game marks for every console (platform="console"), but
writes the four files it needs its own of, with the game's generator
(chupathingyce/tools/port_settings.py) and its rows, as the Switch's port
does (its tools/switch_menus.py). port/vita/build.py embeds them in place
of the game's (tools/vita_embed_assets.py), so nothing has to be copied to
the memory card; a file of the same name in the data folder's menus/ still
replaces one, as on every platform.

- The settings pages (chupathingy/settings_pages.xml): each page with the
  rows the Vita has, packed with no gaps, and Video Setup with its own:
  RESOLUTION (display.resolution_limit, 480 or 544 lines) and DYNAMIC
  RESOLUTION (display.dynamic_resolution), which the game declares for the
  Vita (port_config.c's HALO_VITA_CONSOLE block) and port/vita/platform/
  d3d8_gxm.c reads. SHADOW RESOLUTION and PER-PIXEL LIGHTING are left out:
  the Vita's renderer has no shadow map to size (vita_glue.c's
  halo_shadow_map_scale) and lights models as the Xbox did whatever the
  setting says (OpenGL's per-pixel lighting is d3d8_gl.c's). Anti-aliasing
  is the desktop's and Android's alone already. SOFT SHADOWS stays: the
  game's own convolution draws it. The pages place rows whose widgets the
  PC version's screen files define, so Video Setup's file
  (ce/...video_settings.xml) is written too.
- Controls Setup's controller gets a row of its own on its first page, whose
  the paired controllers are (input.paired_controllers), and two more pages
  under SHOW (port/vita/host/vita_input.c and vita_controls.c read their
  settings). TOUCH: the touch controls on or off, what each touch zone
  presses (input.touch_*) and the rear touch pad's guard, in the view the
  desktop's button rows have, which the consoles leave empty
  (HALO_CONSOLE_NO_CONTROLS). GYRO: gyro aim always, only on zoom or off,
  its sensitivity and its vertical invert, in the desktop's view of that name
  (menu_functions.c's controls_page_view). VIBRATION is left out: the Vita has no
  motor. The pages place rows whose widgets the PC version's Controls Setup
  file defines, so that file (ce/...controls_setup.xml) is written too.
- Network Setup's UPDATES list with the Vita's rows (port/vita/host/
  vita_update.c, the app's own updater: docs/vita-updater.md): CHECK FOR
  UPDATES (update.auto), CHANNEL (update.channel: STABLE, BETA or NIGHTLY), CHECK NOW
  and INSTALL UPDATE, the last two rows that act (the game's
  menu_functions.c, HALO_CONSOLE_PORT_UPDATER). The game's own rows there
  are the desktop's. Network Setup's file (ce/...network_setup.xml) is
  written for them.
- Network Setup's own list ends with SWITCH GAME (CHOOSE A GAME,
  port/vita/setup/setup_pick.c), YOUR GAMES and COPY OLD SAVES, the first
  start's screens again (port/vita/setup/setup_first.c): rows that act
  (the game's menu_functions.c, HALO_CONSOLE_PORT_SCREENS).
- VITA SETUP, a page of the Vita's own (VITA_SETUP_ROWS): what Halo CE
  Vita's settings panel had that the game's pages have no row for, each a
  setting the game declares for the Vita (port_config.c's HALO_VITA_CONSOLE
  block): the brightness and the frame counter, the render resolution, the
  dynamic resolution's minimum, the aspect ratio and the upscale filter
  (port/vita/platform/d3d8_gxm.c), the fourth core's helpers
  (port/vita/host/vita_fourth_core.c) and the volumes of the voices, the
  ambience and the main menu's music (the game's sound_manager.c,
  HALO_CONSOLE_SOUND_CLASS_VOLUMES). Its page is one of the pages' file's
  own, as Delta Profile's PRIVACY is; its title's picture is this
  repository's (port/vita/menus, EXTRA_FILES: drawn as the game's tools
  draw its titles). SETTINGS (chupathingy/settings.xml) opens it from the
  row where the desktop has ADVANCED SETUP, which no console has: the
  list's seventh place, whose words and picture the game's code gives the
  row there. For that the game must find no ADVANCED SETUP row at all (a
  child named setup_entry: menu_tags.c then counts the rows after it a
  place higher), so the PC style's settings screen, which the Vita never
  shows, is written without its ADVANCED SETUP button too
  (ce/...player_profile_edit.xml).
- The main menu (chupathingy/main_menu.xml) as the game has it, with its
  DELTA row for the consoles too: the game puts the row before QUIT when
  delta.menu_item is on, the Vita's default, as there is no Guide button,
  but its file has the row for the desktop and Android alone.
"""

import argparse
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
GAME = ROOT / "chupathingyce"
MENUS = GAME / "port" / "assets" / "menus"

sys.path.insert(0, str(GAME / "tools"))
import port_settings  # noqa: E402

CONTROLS_NAME = f"{port_settings.PE}/{port_settings.CONTROLS_SCREEN}".replace("/", ".") + ".xml"
CONTROLS = f"ce/{CONTROLS_NAME}"
SETTINGS_PAGES = "chupathingy/settings_pages.xml"
VIDEO_NAME = f"{port_settings.PE}/video_settings".replace("/", ".") + ".xml"
VIDEO = f"ce/{VIDEO_NAME}"
NETWORK_NAME = f"{port_settings.PE}/network_setup".replace("/", ".") + ".xml"
NETWORK = f"ce/{NETWORK_NAME}"
MAIN_MENU = "chupathingy/main_menu.xml"
SETTINGS = "chupathingy/settings.xml"
PROFILE_EDIT = f"ce/{port_settings.PE}".replace("/", ".").replace("ce.", "ce/", 1) + ".xml"
# the main menu's DELTA row and its picture (each an element's name)
DELTA_ROW = ("chupathingy/main_menu/menu_delta", "chupathingy/main_menu_delta")

# the Vita's rows of Video Setup, after the rows it shares with the others
# (label, setting, choices, help, platform): the settings are the game's
# (HALO_VITA_CONSOLE), their values read by port/vita/platform/d3d8_gxm.c
VITA_VIDEO_ROWS = [
    ("RESOLUTION:", "display.resolution_limit", [("480 (XBOX)", "480"), ("544 (VITA)", "544")],
     "How many lines the game draws.\nEither fills the screen.", None),
    ("DYNAMIC RESOLUTION:", "display.dynamic_resolution", port_settings.ON_OFF,
     "Draw fewer pixels when the graphics chip falls\nbehind, and more again once it keeps up.", None),
]
# and of its ADVANCED page, first: what Halo CE Vita's graphics settings had
# (HALO_CONSOLE_HANDHELD_DETAIL, HALO_CONSOLE_LIGHT_LIMITS)
VITA_ADVANCED_ROWS = [
    ("MODEL DETAIL:", "display.model_detail", [("LOW", "0.5"), ("MEDIUM", "0.75"), ("HIGH (XBOX)", "1")],
     "How detailed characters and vehicles are\nwhen they are small on the screen.", None),
    ("DYNAMIC LIGHTS:", "display.dynamic_light_limit",
     [("2", "2"), ("4", "4"), ("8", "8"), ("16", "16"), ("ALL (XBOX)", "0")],
     "How many shots, flashes and explosions\nlight the level at once.", None),
    ("OBJECT SHADOWS:", "display.object_shadows", port_settings.ON_OFF,
     "The shadows of characters, vehicles and objects.\nOn looks like the Xbox. Off is faster.", None),
]
# Network Setup's UPDATES list: the app's own updater (the settings are the
# game's for a console port with one, HALO_CONSOLE_PORT_UPDATER; the two rows
# that act run menu_functions.c's "port update check" and "port update
# install")
VITA_UPDATE_ROWS = [
    ("CHECK FOR UPDATES:", "update.auto", port_settings.ON_OFF,
     "Look for a new version each time Warthog starts.", None),
    ("CHANNEL:", "update.channel", [("STABLE", "stable"), ("BETA", "beta"), ("NIGHTLY", "nightly")],
     "Beta and Nightly are newer and may have bugs.", None),
    port_settings.Action("CHECK NOW:", "check_update", "port update check",
                         "Look for a new version now.", None),
    port_settings.Action("INSTALL UPDATE:", "install_update", "port update install",
                         "Download it. It starts when you next open Warthog.", None),
]
# Network Setup's own rows, after the game's: the first start's screens
# again (port/vita/setup/setup_first.c). Both run menu_functions.c's "port
# console screen" (HALO_CONSOLE_PORT_SCREENS: a row named op_port_screen_...),
# which hands the row's name to port/vita/host/vita_setup.c's
# console_port_screen
VITA_SETUP_ROWS = [
    port_settings.Action("SWITCH GAME:", "port_screen_pick", "port console screen",
                         "Choose Halo, Halo 2 or Halo 3. Warthog starts again.", None),
    port_settings.Action("YOUR GAMES:", "port_screen_games", "port console screen",
                         "What is ready to play. Warthog starts again to show it.", None),
    port_settings.Action("COPY OLD SAVES:", "port_screen_saves", "port console screen",
                         "Copy profiles from older Halo apps. Warthog starts again.", None),
]
# VITA SETUP: the page's folder (its widgets' names), its title's bitmap and
# the picture's file below the menus folder (EXTRA_FILES)
VITA_SETUP = "vita_setup"
VITA_SETUP_HEADER = "chupathingy/vita/header_vita_setup"
VITA_SETUP_HEADER_PNG = f"ce/port/{VITA_SETUP_HEADER}.png"
# its rows: Halo CE Vita's labels and help where it had the row. The render
# resolution is a share of RESOLUTION's lines, used while DYNAMIC RESOLUTION
# (Video Setup's rows) is off; the volumes are on top of Audio Setup's
VITA_SETUP_ROWS = [
    ("BRIGHTNESS:", "display.brightness", [(str(step), str(step)) for step in range(11)],
     "Lifts or deepens the 3D picture.\n5 is as drawn.", None),
    ("FPS COUNTER:", "display.fps_counter", [("OFF", "off"), ("ON", "fps"), ("DETAILED", "full")],
     "Frames per second, at the top right.\nDetailed adds the frame's times and the cores.", None),
    ("RENDER RESOLUTION:", "display.render_scale",
     [("100%", "1"), ("88%", "0.875"), ("75%", "0.75"), ("63%", "0.625"), ("50%", "0.5")],
     "With DYNAMIC RESOLUTION off: how much of\nRESOLUTION is drawn. Lower is faster, softer.", None),
    ("DYNAMIC MINIMUM:", "display.dynamic_resolution_minimum", [("50%", "0.5"), ("63%", "0.625"), ("75%", "0.75")],
     "The lowest DYNAMIC RESOLUTION goes\nin heavy scenes.", None),
    ("ASPECT RATIO:", "display.aspect", [("16:9", "16:9"), ("4:3", "4:3")],
     "4:3: the Xbox's framing, black bars.", None),
    ("UPSCALE FILTER:", "display.upscale_filter", [("SMOOTH", "smooth"), ("SHARP", "sharp")],
     "Scaling to the screen: Sharp = crisp pixels.", None),
    ("FOURTH CORE HELPERS:", "tuning.fourth_core_helpers", [("OFF", "off"), ("AUDIO", "audio"), ("ALL ASYNC", "all")],
     "Needs CapUnlocker: audio, or all background\nwork. Takes effect on restart.", None),
    ("DIALOGUE VOLUME:", "audio.dialogue_volume", port_settings.VOLUMES,
     "Voices: the characters and the story.\nOn top of EFFECTS VOLUME.", None),
    ("AMBIENCE VOLUME:", "audio.ambience_volume", port_settings.VOLUMES,
     "The levels' ambience: wind, machines, computers.\nOn top of EFFECTS VOLUME.", None),
    ("MENU MUSIC:", "audio.menu_music_volume", port_settings.VOLUMES,
     "The main menu's music.\nOn top of MUSIC VOLUME.", None),
]
VITA_SETUP_SPEC = {
    "screen": "vita_settings_screen",
    "header": ("header_vita_setup", VITA_SETUP_HEADER),
    # (ten rows, and two help lines under them clear of the buttons' bar)
    "spacing": 27,
    "help_top": 350,
    "rows": VITA_SETUP_ROWS,
}
# SETTINGS' row that opens it, in ADVANCED SETUP's place (a row of the
# desktop's: chupathingy/setup_entry.xml), and the row's words
VITA_SETUP_ITEM = "chupathingy/settings/vita_setup_item"
VITA_SETUP_WORDS = "Adjust the Vita's screen,\\nspeed and sound settings.\\n\\nCurrent Profile:"
# files of this repository's own embedded beside the game's: by their paths
# below the menus folder, where each is (tools/vita_embed_assets.py)
EXTRA_FILES = {VITA_SETUP_HEADER_PNG: ROOT / "port" / "vita" / "menus" / VITA_SETUP_HEADER_PNG}
# help texts that name what a TV console has
HELP_TEXTS = {"display.max_fps": "The frame rate; 30 is the Xbox's. Auto is the screen's."}
# (the gyro rows' widgets named apart from the desktop's GYRO page's, which
# the file defines too)
GYRO_SENSITIVITIES = [(f"{value:g}", f"{value:g}") for value in
                      (0.25, 0.5, 0.75, 1, 1.25, 1.5, 2, 2.5, 3, 4, 5, 6, 7, 8, 9, 10)]
# what a touch zone presses, the Xbox buttons by what they do in the default
# layout (vita_controls.h's VITA_XBOX_VALUES)
TOUCH_BUTTONS = [("OFF", "off"), ("JUMP", "a"), ("MELEE", "b"), ("RELOAD", "x"), ("SWAP WEAPON", "y"),
                 ("GRENADE TYPE", "black"), ("FLASHLIGHT", "white"), ("GRENADE", "lt"), ("FIRE", "rt"),
                 ("CROUCH", "ls"), ("ZOOM", "rs"), ("SCORES", "back")]


def touch_row(label: str, key: str, where: str) -> tuple:
    return (label, f"input.{key}", TOUCH_BUTTONS, f"What {where} does in a game.", None)


# the controller's first page, after the rows every platform has
VITA_GAMEPAD_ROWS = [
    ("PAIRED CONTROLLERS:", "input.paired_controllers", [("PLAYER 1", "first"), ("OWN PLAYER", "own")],
     "Play with one as Player 1, or give each\nto another player for split screen.", None),
]
# the second, TOUCH
VITA_TOUCH_ROWS = [
    ("TOUCH CONTROLS:", "input.touch_controls", [("ON", "on"), ("OFF", "off")],
     "The touch screen's and the rear touch pad's buttons.", None),
    touch_row("TOP LEFT:", "touch_top_left", "the screen's top left corner"),
    touch_row("TOP RIGHT:", "touch_top_right", "the screen's top right corner"),
    touch_row("LEFT EDGE:", "touch_left_edge", "the screen's left edge"),
    touch_row("RIGHT EDGE:", "touch_right_edge", "the screen's right edge"),
    touch_row("REAR LEFT:", "touch_rear_left", "the rear pad's left half"),
    touch_row("REAR RIGHT:", "touch_rear_right", "the rear pad's right half"),
    ("REAR TOUCH GUARD:", "input.rear_touch_guard",
     [("OFF", "off"), ("LIGHT", "light"), ("NORMAL", "normal"), ("STRONG", "strong")],
     "Ignore the rear pad's edges, where your\nfingers rest while you hold the Vita.", None),
]
# and the third, GYRO
VITA_GYRO_ROWS = [
    ("GYRO AIM:", "input.gyro_aim", port_settings.ON_OFF + [("ONLY ON ZOOM", "zoom"), ("WHILE HOLDING", "hold")],
     "Turn the view by turning the Vita: always,\nwhile zoomed in, or while GYRO BUTTON is held.", None,
     "vita_gyro_aim"),
    ("GYRO BUTTON:", "input.gyro_button",
     [("CROSS", "cross"), ("CIRCLE", "circle"), ("SQUARE", "square"), ("TRIANGLE", "triangle"), ("L", "l"),
      ("R", "r"), ("D-PAD UP", "up"), ("D-PAD DOWN", "down"), ("D-PAD LEFT", "left"), ("D-PAD RIGHT", "right"),
      ("SELECT", "select")],
     "While holding: aims while held,\nand does nothing else in play.", None, "vita_gyro_button"),
    ("GYRO SENSITIVITY:", "input.gyro_sensitivity_horizontal", GYRO_SENSITIVITIES,
     "How far the view turns.\n1 is the Vita's own turn.", None, "vita_gyro_sensitivity"),
    ("GYRO INVERT VERTICAL:", "input.gyro_invert_vertical", port_settings.YES_NO,
     "Tilting the Vita up looks down.", None, "vita_gyro_invert"),
    ("GYRO TURNING:", "input.gyro_horizontal_axis", [("TURN", "yaw"), ("TILT", "roll")],
     "Turn the Vita left and right,\nor tilt it like a steering wheel.", None, "vita_gyro_turning"),
    ("GYRO AIM ASSIST:", "input.gyro_aim_assist", port_settings.ON_OFF,
     "Off: no aim assist at all\nwhile the gyro is on.", None, "vita_gyro_assist"),
]
# the fourth, BUTTONS: Halo's buttons, the Vita button of each action as Halo
# CE Vita's Button layout page had them (port/vita/host/vita_controls.c:
# [vita_buttons_halo]; "default" is the button as shipped). Halo 2's and Halo
# 3's own rows are in the Guide's settings while those games are played
VITA_BUTTONS = [("DEFAULT", "default"), ("CROSS", "cross"), ("CIRCLE", "circle"), ("SQUARE", "square"),
                ("TRIANGLE", "triangle"), ("L", "l"), ("R", "r"), ("D-PAD UP", "up"), ("D-PAD DOWN", "down"),
                ("D-PAD LEFT", "left"), ("D-PAD RIGHT", "right"), ("SELECT", "select"), ("NONE", "none")]


def button_row(label: str, key: str, does: str) -> tuple:
    return (label, f"vita_buttons_halo.{key}", VITA_BUTTONS, f"The Vita button that {does}, in play.", None,
            f"vita_button_{key}")


VITA_BUTTON_ROWS = [
    button_row("JUMP:", "jump", "jumps"),
    button_row("MELEE:", "melee", "melees"),
    button_row("ACTION, RELOAD:", "action", "reloads, picks up and enters vehicles"),
    button_row("SWITCH WEAPON:", "switch_weapon", "switches weapons"),
    button_row("THROW GRENADE:", "grenade", "throws a grenade"),
    button_row("FIRE:", "fire", "fires"),
    button_row("ZOOM:", "zoom", "zooms"),
    button_row("CROUCH:", "crouch", "crouches"),
    button_row("GRENADE TYPE:", "switch_grenade", "switches grenades"),
    button_row("FLASHLIGHT:", "flashlight", "lights the flashlight"),
    button_row("SCOREBOARD:", "scoreboard", "shows the scores"),
]
# and the fifth, STICKS: the sticks, the crouch, and Halo 2's and Halo 3's
# buttons' presets and a paired controller's layout there
VITA_PRESETS = [("VITA", "vita"), ("REAR TOUCH", "rear_touch"), ("JUMPER", "jumper")]
VITA_STICK_ROWS = [
    ("STICK SENSITIVITY:", "input.look_sensitivity",
     [("50%", "50"), ("75%", "75"), ("100%", "100"), ("125%", "125"), ("150%", "150"), ("200%", "200")],
     "How far the look stick counts as pushed.\nLOOK SENSITIVITY sets the top speed.", None, "vita_look_sensitivity"),
    ("INVERT LOOK STICK:", "input.invert_look", port_settings.YES_NO,
     "Reverse the look stick's up and down,\non top of INVERT LOOK.", None, "vita_invert_look"),
    ("STICK DEAD ZONE:", "input.stick_dead_zone",
     [("SMALL", "small"), ("MEDIUM", "medium"), ("XBOX", "xbox"), ("XBOX +5%", "5"), ("XBOX +10%", "10"),
      ("XBOX +15%", "15")],
     "How far a stick is pushed before the game moves.\nRaise it if the sticks drift.", None, "vita_stick_dead_zone"),
    ("STICK CENTRE:", "input.stick_centre", [("HALO 2 AND 3", "halo2_3"), ("AUTO", "auto"), ("OFF", "off")],
     "Auto learns where a worn stick rests and\nmeasures from there; or in Halo 2 and 3 only.", None,
     "vita_stick_centre"),
    ("CROUCH:", "input.crouch_toggle", [("TOGGLE", "true"), ("HOLD", "false")],
     "Toggle: a press crouches, the next one stands.", None, "vita_crouch_toggle"),
    ("HALO 2 BUTTONS:", "vita_buttons_halo2.preset", VITA_PRESETS,
     "Vita: Halo's places. Rear touch: the rear pad\ncrouches and zooms too. Jumper: L jumps.", None,
     "vita_halo2_preset"),
    ("HALO 3 BUTTONS:", "vita_buttons_halo3.preset", VITA_PRESETS,
     "As Halo 2's. Square reloads,\nD-pad right uses equipment.", None, "vita_halo3_preset"),
    ("PAIRED LAYOUT:", "input.paired_layout", [("ORIGINAL", "original"), ("AS THE VITA", "vita")],
     "A paired controller in Halo 2 and Halo 3:\nthe Xbox's buttons, or the Vita's.", None, "vita_paired_layout"),
]
# (the generator adds GYRO, the desktop's third page, to the two; BUTTONS and
# STICKS, the Vita's own, follow it: controls_rows_for_vita)
VITA_PAGES = ["SETTINGS", "TOUCH"]
VITA_OWN_PAGES = ["BUTTONS", "STICKS"]
# rows of every platform's or every console's the Vita leaves out: no shadow
# map to size, no per-pixel lighting, no rumble (the module's text)
ROWS_LEFT_OUT = {"display.shadow_resolution", "display.per_pixel_lighting", "profile.vibration"}


def vita_rows(rows: list) -> list:
    """the rows the Vita shows, with no platform: a row's platform names the
    platforms it is on, separated by spaces (port_settings.py). The Vita
    keeps the rows for every platform and those for the consoles"""
    kept = []
    for row in rows:
        label, setting, choices, help_text, platform, *named = row
        if setting in ROWS_LEFT_OUT:
            continue
        names = platform.split() if platform else None
        if names is not None and port_settings.CONSOLE not in names:
            continue
        if isinstance(row, port_settings.Action):
            kept.append(port_settings.Action(label, named[0], choices, help_text, None))
        else:
            kept.append((label, setting, choices, HELP_TEXTS.get(setting, help_text), None, *named))
    return kept


def vita_spec(spec: dict, extra_rows: list, extra_views: dict) -> dict:
    """a screen's spec with the Vita's rows: the others' pared down and its
    own added (extra_views: a nested list's, before the others'), with no row taking another's place, and no nested list left
    with no rows. (A shallow copy: the rows are tuples, replaced.)"""
    spec = dict(spec)
    spec["rows"] = vita_rows(spec["rows"]) + extra_rows
    spec["same_place"] = []
    views = [(name, label, help_text, extra_views.get(name, []) + vita_rows(rows)) for name, label, help_text, rows in spec.get("views", [])]
    spec["views"] = [view for view in views if view[3]]
    return spec


def controls_rows_for_vita(original):
    """Controls Setup's rows and widgets for the Vita: SHOW with its three
    pages at the top, the controller's settings below it (BUTTON LAYOUT and
    the rows every platform has) on the first, TOUCH's and GYRO's on the
    others. The keyboard's and the
    mouse's rows, and DEVICE, are left out, as on every console"""
    def rows_and_extra():
        base = f"{port_settings.PE}/{port_settings.CONTROLS_SCREEN}"
        rows, extra = original()
        gamepad = [f"{base}/op_layout"] + [f"{base}/op_{port_settings._row_key(row)}"
                                           for row in port_settings.GAMEPAD_ROWS]
        packed = [(f"{base}/view_gamepad_buttons_gyro_handheldbuttons_handheldsticks", None, 0),
                  (f"{base}/op_page", None, 0), (f"{base}/view_gamepad", None, 0)]
        packed += [(widget, None, place) for place, widget in enumerate(gamepad, 1)]
        packed.append((f"{base}/view_buttons", None, 0))
        added = []
        start = extra.index(f'\t<strings name="{base}/labels">')
        end = extra.index("\t</strings>", start)
        first_label = end - start - 1
        label = first_label
        # (SHOW's mark names every page's view, and its spinner the Vita's own two after GYRO)
        extra += port_settings._mark(base, "gamepad_buttons_gyro_handheldbuttons_handheldsticks")
        shown = "|".join([*VITA_PAGES, "GYRO"])
        spinner = [index for index, line in enumerate(extra) if f'strings="{shown}"' in line]
        if len(spinner) != 1:
            sys.exit(f"{CONTROLS}: SHOW's spinner is not the element this expects (tools/vita_menus.py)")
        extra[spinner[0]] = extra[spinner[0]].replace(f'strings="{shown}"',
                                                      'strings="' + "|".join([*VITA_PAGES, "GYRO", *VITA_OWN_PAGES]) + '"')
        vita_pages = (VITA_TOUCH_ROWS, VITA_GYRO_ROWS, VITA_BUTTON_ROWS, VITA_STICK_ROWS)
        for page in vita_pages:
            if page is VITA_GYRO_ROWS:
                packed.append((f"{base}/view_gyro", None, 0))
            elif page is VITA_BUTTON_ROWS:
                packed.append((f"{base}/view_handheldbuttons", None, 0))
                extra += port_settings._mark(base, "handheldbuttons")
            elif page is VITA_STICK_ROWS:
                packed.append((f"{base}/view_handheldsticks", None, 0))
                extra += port_settings._mark(base, "handheldsticks")
            for place, row in enumerate(page, 1):
                key = port_settings._row_key(row)
                packed.append((f"{base}/op_{key}", None, place))
                added += port_settings._setting_row(base, row, key, label)
                label += 1
        labels_at = extra.index(f'\t<strings name="{base}/labels">')
        extra = extra[:labels_at] + added + extra[labels_at:]
        every = [row for page in vita_pages for row in page]
        for name, texts in (("labels", [label for label, *_ in every]),
                            ("help_strings", [row[3].replace("\n", "\\n") for row in every])):
            start = extra.index(f'\t<strings name="{base}/{name}">')
            end = extra.index("\t</strings>", start)
            extra[end:end] = [f"\t\t<string{port_settings.attributes([('text', text)])}/>" for text in texts]
        return packed, extra
    return rows_and_extra


def main_menu_for_vita() -> list:
    """the game's main menu, its DELTA row and the row's picture on the
    consoles too (menu_tags.c puts the row in the list)"""
    lines = (MENUS / MAIN_MENU).read_text().split("\n")
    for name in DELTA_ROW:
        found = [index for index, line in enumerate(lines) if f' name="{name}"' in line]
        if len(found) != 1 or 'platform="desktop android"' not in lines[found[0]]:
            sys.exit(f"{MAIN_MENU}: {name} is not the element this expects (tools/vita_menus.py)")
        lines[found[0]] = lines[found[0]].replace('platform="desktop android"',
                                                  f'platform="desktop android {port_settings.CONSOLE}"')
    return lines


def replace_one(lines: list, name: str, old: str, new) -> list:
    """the lines with the one line that has old changed: old made new, or
    with new None the line left out"""
    found = [index for index, line in enumerate(lines) if old in line]
    if len(found) != 1:
        sys.exit(f"{name}: {old!r} is in {len(found)} lines, not the one this expects (tools/vita_menus.py)")
    index = found[0]
    return lines[:index] + ([] if new is None else [lines[index].replace(old, new)]) + lines[index + 1:]


def settings_for_vita() -> list:
    """the game's SETTINGS with VITA SETUP's row in ADVANCED SETUP's place:
    the row, its words, and no picture (as VIDEO SETUP and AUDIO SETUP)"""
    lines = (MENUS / SETTINGS).read_text().split("\n")
    lines = replace_one(lines, SETTINGS, '<child widget="chupathingy/settings/setup_entry"/>',
                        f'<child widget="{VITA_SETUP_ITEM}"/>')
    lines = replace_one(lines, SETTINGS, 'text="Opens the setup screen.\\nChupathingy restarts.\\n\\nCurrent Profile:"',
                        f'text="{VITA_SETUP_WORDS}"')
    lines = replace_one(lines, SETTINGS,
                        '<frame map="ui\\shell\\main_menu\\multiplayer_type_select\\mp_options" index="3" '
                        'width="420" height="210" x="22" y="0"/>',
                        '<frame png="ce/port/blank__0.png" width="4" height="4"/>')
    screen = f"{port_settings.CHUPATHINGY}/{VITA_SETUP}_screen"
    row = port_settings._widget(
        VITA_SETUP_ITEM,
        [("type", "text"), ("left", 51), ("top", 276), ("width", 232), ("height", 32),
         ("bitmap", "bitmaps/list_item_bkd"), ("text", "VITA SETUP"), ("font", "ui\\large_ui"),
         ("color", "#FF2896FF"), ("text_x", 13), ("text_y", 5)],
        [f'<on event="a" open="{screen}"/>', f'<on event="start" open="{screen}"/>',
         '<on event="left_mouse" run="mouse emit accept event"/>'])
    end = lines.index("</menus>")
    return lines[:end] + row + lines[end:]


def profile_edit_for_vita() -> list:
    """the PC style's settings screen without its ADVANCED SETUP button (the
    module's text: no row named setup_entry in any of the Vita's menus)"""
    lines = (MENUS / PROFILE_EDIT).read_text().split("\n")
    return replace_one(lines, PROFILE_EDIT, '<child widget="gearbox/setup_entry"', None)


def settings_pages_for_vita() -> list:
    """the pages' file with VITA SETUP's page, and its title's bitmap"""
    port_settings.CHUPATHINGY_ONLY[VITA_SETUP] = VITA_SETUP_SPEC
    lines = port_settings.chupathingy_settings_pages()
    bitmap = [f'\t<bitmap{port_settings.attributes([("name", VITA_SETUP_HEADER)])}>',
              f'\t\t<frame{port_settings.attributes([("png", VITA_SETUP_HEADER_PNG), ("width", 512), ("height", 64)])}/>',
              "\t</bitmap>"]
    end = lines.index("</menus>")
    return lines[:end] + bitmap + lines[end:]


def files() -> dict:
    """the files, by their paths below the menus folder"""
    port_settings.CONTROLLER_PAGES = list(VITA_PAGES)
    port_settings.GAMEPAD_ROWS = vita_rows(port_settings.GAMEPAD_ROWS) + VITA_GAMEPAD_ROWS
    port_settings._controls_rows = controls_rows_for_vita(port_settings._controls_rows)
    for folder, spec in port_settings.SCREENS.items():
        port_settings.SCREENS[folder] = vita_spec(
            spec, *((VITA_VIDEO_ROWS, {"advanced": VITA_ADVANCED_ROWS}) if folder == "video_settings" else
                    (VITA_SETUP_ROWS, {"updates": VITA_UPDATE_ROWS}) if folder == "network_setup" else ([], {})))
    return {
        SETTINGS_PAGES: settings_pages_for_vita(),
        VIDEO: port_settings.settings_files()[VIDEO_NAME],
        CONTROLS: port_settings.settings_files()[CONTROLS_NAME],
        NETWORK: port_settings.settings_files()[NETWORK_NAME],
        MAIN_MENU: main_menu_for_vita(),
        SETTINGS: settings_for_vita(),
        PROFILE_EDIT: profile_edit_for_vita(),
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--out", type=Path, default=ROOT / "build" / "vita" / "menus",
                        help="the folder to write (default: build/vita/menus)")
    args = parser.parse_args()
    written = files()
    for name, lines in written.items():
        if not (MENUS / name).is_file():
            print(f"{name}: not a file the game embeds, so it would replace nothing", file=sys.stderr)
            return 1
        path = args.out / name
        path.parent.mkdir(parents=True, exist_ok=True)
        text = "\n".join(lines)
        if not text.endswith("\n"):
            text += "\n"
        if not path.is_file() or path.read_text() != text:
            path.write_text(text)
    for stale in sorted(args.out.rglob("*.xml")):
        if stale.relative_to(args.out).as_posix() not in written:
            stale.unlink()
    print(f"{args.out}: {len(written)} menu files")
    return 0


if __name__ == "__main__":
    sys.exit(main())
