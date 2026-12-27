"""The settings pages drawn on the overlay (port/common/ui/game/menu_screens.c,
menu_controls.c, menu_find_game.c) take every row's looks from one widget of
the pages of widgets: its picture, its label and its spinner. A widget the
menus build only for some platforms (platform="desktop") is not there on the
others, and there no row is drawn at all: Android's VIDEO SETUP showed its
title, its help line and its prompts and no rows (#4246), its row widget
DISPLAY MODE's, the desktop's alone.

Each widget the overlay reads its looks from is checked against the menus'
files (port/assets/menus): it is defined, and on every platform the overlay
runs on (the Guide's builds: the desktop and Android, halo_console_features.h's
HALO_GUIDE), as are the label and spinner a row widget has."""
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
UI = ROOT / "port" / "common" / "ui" / "game"
MENUS = ROOT / "port" / "assets" / "menus"

# (the platforms the overlay's pages are drawn on)
OVERLAY_PLATFORMS = ("desktop", "android")


def defines(source):
    """the file's #defines of a string, its prefix macro expanded"""
    found = {}
    for name, prefix, text in re.findall(r'^#define (\w+) (?:(\w+) )?"([^"]*)"', source, re.M):
        found[name] = (found.get(prefix, "") if prefix else "") + text
    return found


def tag_to_widget(tag):
    """a widget's tag name as the C source spells it ("pc\\\\a\\\\b") as the
    menus' files name it ("a/b")"""
    name = tag.replace("\\\\", "/")
    assert name.startswith("pc/"), tag
    return name[3:]


def overlay_widgets():
    """(widget, is a row widget, where) for each widget the overlay reads"""
    widgets = []
    screens = (UI / "menu_screens.c").read_text(encoding="utf-8")
    prefix = defines(screens)["SETTINGS_WIDGETS"]
    table = screens[screens.index("static struct screen const screens["):]
    table = table[:table.index("};")]
    for row, help_widget in re.findall(r'SETTINGS_WIDGETS "([^"]*)", SETTINGS_WIDGETS "([^"]*)"', table):
        widgets.append((prefix + row, True, "menu_screens.c screens[]"))
        widgets.append((prefix + help_widget, False, "menu_screens.c screens[]"))
    controls = defines((UI / "menu_controls.c").read_text(encoding="utf-8"))
    for name in ("ROW_CHOOSER", "ROW_SETTING", "ROW_BUTTON", "ROW_KEY"):
        widgets.append((controls[name], True, f"menu_controls.c {name}"))
    widgets.append((controls["HELP_WIDGET"], False, "menu_controls.c HELP_WIDGET"))
    find_game = defines((UI / "menu_find_game.c").read_text(encoding="utf-8"))
    widgets.append((find_game["PAGE_ROW_WIDGET"], True, "menu_find_game.c PAGE_ROW_WIDGET"))
    return widgets


def menu_widgets():
    """every widget the menus' files define: its platform attribute (None:
    every platform) and its children's (name, platform)"""
    found = {}
    for path in MENUS.rglob("*.xml"):
        text = path.read_text(encoding="utf-8")
        for match in re.finditer(r'<widget name="([^"]*)"([^>]*?)(/?)>', text):
            name, attributes, empty = match.groups()
            platform = re.search(r'\bplatform="([^"]*)"', attributes)
            children = []
            if not empty:
                body = text[match.end():text.index("</widget>", match.end())]
                for child in re.finditer(r'<child widget="([^"]*)"([^>]*)/>', body):
                    child_platform = re.search(r'\bplatform="([^"]*)"', child.group(2))
                    children.append((child.group(1), child_platform.group(1) if child_platform else None))
            found[name] = (platform.group(1) if platform else None, children)
    return found


def on_overlay_platforms(platform):
    return platform is None or all(name in platform.split() for name in OVERLAY_PLATFORMS)


def test_the_overlay_reads_widgets():
    widgets = overlay_widgets()
    # (three settings screens and Delta Privacy, CONTROLS SETUP's four rows
    # and its help, ONLINE GAMES' page row)
    assert len(widgets) >= 13, widgets


def test_overlay_widgets_are_on_every_overlay_platform():
    menus = menu_widgets()
    problems = []
    for tag, row, where in overlay_widgets():
        widget = tag_to_widget(tag)
        if widget not in menus:
            problems.append(f"{where}: {widget} is not in the menus' files")
            continue
        platform, children = menus[widget]
        if not on_overlay_platforms(platform):
            problems.append(f'{where}: {widget} is only on platform="{platform}"')
        if row:
            # (the row's label and spinner, its first two children)
            for child, child_platform in children[:2]:
                if child not in menus:
                    problems.append(f"{where}: {widget}'s child {child} is not in the menus' files")
                elif not on_overlay_platforms(child_platform) or not on_overlay_platforms(menus[child][0]):
                    problems.append(f"{where}: {widget}'s child {child} is not on every overlay platform")
            if len(children) < 2:
                problems.append(f"{where}: {widget} has no label and spinner")
    assert not problems, "\n".join(problems)
