"""Halo 2 and Halo 3: a Play pick for each set of files (halo2_files.c, launcher.c, halo2_mode.c).

Each pick plays its own set alone; a bare halo2/halo3 id still works; a listed game on the other set
joins by starting again in that set's pick; the older single folders move into the per-set ones at a
client's start (never a server's); a pick with no files never plays Halo in its place."""
import pathlib
import re

ROOT = pathlib.Path(__file__).resolve().parents[1]
FILES = ROOT / "port/linux/src/halo2_files.c"
HEADER = ROOT / "port/linux/src/halo2_files.h"
LAUNCHER = ROOT / "port/common/ui/host/launcher.c"
MODE = ROOT / "port/linux/game/halo2_mode.c"
BROWSER = ROOT / "port/linux/src/browser.c"
ASSETS = ROOT / "port/linux/game/game_assets.h"
STUBS = ROOT / "port/linux/game/halo2/h2_port_stubs.c"
H3_BASIC = ROOT / "port/linux/game/halo2/h3_menu_basic.c"
H2_MENU = ROOT / "port/linux/game/halo2/h2_menu.c"


def read(path):
    return path.read_text(encoding="utf-8")


def function(text, signature):
    start = text.index(signature)
    return text[start:text.index("\n}\n", start)]


def test_four_picks_each_with_its_set_and_folder():
    header = read(HEADER)
    for name, value in (("HALO2_FILES_MODE_ID_MCC", "halo2_mcc"), ("HALO2_FILES_MODE_ID_XBOX", "halo2_xbox"),
                        ("HALO3_FILES_MODE_ID_MCC", "halo3_mcc"), ("HALO3_FILES_MODE_ID_XBOX360", "halo3_xbox360")):
        assert f'#define {name} "{value}"' in header
    launcher = read(LAUNCHER)
    table = launcher[launcher.index("static const struct launcher_title launcher_titles[] ="):]
    table = table[:table.index("};")]
    for pick, folder in (("HALO2_FILES_MODE_ID_MCC", "HALO2_FILES_FOLDER_MCC"),
                         ("HALO2_FILES_MODE_ID_XBOX", "HALO2_FILES_FOLDER_XBOX"),
                         ("HALO3_FILES_MODE_ID_MCC", "HALO3_FILES_FOLDER_MCC"),
                         ("HALO3_FILES_MODE_ID_XBOX360", "HALO3_FILES_FOLDER_XBOX360")):
        row = table[table.index(pick):]
        assert folder in row[:row.index("},")], pick
    # (Delta's title numbers stay 2 and 3)
    assert len(re.findall(r"\{ 2, HALO2_FILES_MODE_ID_", table)) == 2
    assert len(re.findall(r"\{ 3, HALO3_FILES_MODE_ID_", table)) == 2


def test_a_set_asked_for_reads_that_set_alone():
    text = read(FILES)
    search = function(text, "static void search(int game, int set)")
    # (a folder of another set passed over, and MCC's install only for MCC's set or none)
    assert "wanted != CONTENT_MAP_KIND_UNKNOWN && kind != wanted" in search
    assert "if (set != SET_ANY && set != SET_MCC)\n\t\tgoto searched;" in search
    # (the run's set: its pick's, else HALO_FILES_SET, a server's)
    run_set = function(text, "static int run_set(int game)")
    assert 'config_string("game.pack_menus")' in run_set and 'getenv("HALO_FILES_SET")' in run_set


def test_bare_ids_still_name_the_game():
    text = read(FILES)
    picks = text[text.index("} picks[] ="):]
    picks = picks[:picks.index("};")]
    assert "{ HALO2_FILES_MODE_ID, 2, NULL, HALO2_FILES_FOLDER }" in picks
    assert "{ HALO3_FILES_MODE_ID, 3, NULL, HALO3_FILES_FOLDER }" in picks
    # (the launcher: a bare id, or a pick by its set, names the game's one row on PLAY, which plays
    # the set [halo2] menus or [halo3] menus names: tools/test_launcher_game_rows.py)
    launcher = read(LAUNCHER)
    find = function(launcher, "static int mode_find(const char *id)")
    assert "halo2_files_pick(launcher.modes[index].id, NULL) == game" in find


def test_join_across_sets_joins_with_own_files():
    # (a listed Halo 2 or Halo 3 game on the other set of files - MCC's and the Xbox's or the Xbox 360's - is
    # joined with this copy's own files, never by starting again in the other set's pick; the join's own check,
    # halo2_mode.c's identity_refused, lets it in or says why not. A game of another title still starts again
    # in that title's mode: halo2_mode_switch_to_title)
    sources = [read(BROWSER), read(MODE), read(STUBS), read(H2_MENU), read(H3_BASIC),
               (ROOT / "port/linux/game/halo2/h3_menu_net.inc").read_text(encoding="utf-8"),
               (ROOT / "port/linux/src/browser.h").read_text(encoding="utf-8"),
               (ROOT / "port/linux/include/halo2_mode.h").read_text(encoding="utf-8")]
    for text in sources:
        for gone in ("browser_files_switch", "browser_files_differ", "halo2_mode_switch_to_files",
                     "halo2_mode_join_switches", "starting again in the %s pick"):
            assert gone not in text
    mode = read(MODE)
    assert "launcher_switch_title(title == 3 ? HALO3_MODE_PACK_ID : HALO2_MODE_PACK_ID" in function(
        mode, "boolean halo2_mode_switch_to_title(")
    assert "delta_content_other_set_playable(title, version, mine, name)" in function(mode, "static boolean identity_refused(")
    assert "return browser_join(id, 0);" in read(STUBS)


def test_halo3_front_end_and_maps_follow_the_set_in_use():
    # a folder may hold files of both sets (MCC's maps with the disc's mainmenu.map): the set in use decides
    mode = read(MODE)
    in_use = function(mode, "static boolean halo3_mode_format_in_use(")
    assert "halo3_files_set()" in in_use
    assert "halo3_mode_format_in_use(format)" in function(mode, "boolean halo2_mode_map_installed(")
    assert "halo3_mode_format_in_use(entry.format)" in function(mode, "static boolean halo2_mode_title_files_multiplayer_map(")
    # (the definition: its prototype and the stub of the builds without the front end come first)
    text = read(H3_BASIC)
    basic = text[text.rindex("boolean h3_menu_basic_active(void)\n{"):]
    basic = basic[:basic.index("\n}\n")]
    assert "screens_ours()" in basic
    # (screens_ours: the one place the screens are picked, [halo3] menus read)
    picker = text[text.index("static boolean screens_ours(void)\n{"):]
    picker = picker[:picker.index("\n}\n")]
    assert 'halo2_mode_map_installed("levels\\\\ui\\\\mainmenu\\\\mainmenu")' in picker
    assert 'config_string("halo3.menus")' in picker
    # ("mcc": ours on any files, before the 360's mainmenu.map is looked for)
    assert picker.index('!strcmp(wanted, "mcc")') < picker.index("halo2_mode_map_installed(")
    menu = (ROOT / "port/linux/game/halo2/h3_menu.c").read_text(encoding="utf-8")
    assert "halo2_mode_multiplayer_map(h3m_maps[map])" in function(menu, "static boolean map_installed(short map)")
    missing = function(read(FILES), "static void missing_of(")
    assert 'map_kind(folder, "mainmenu.map") != shared_map_kind(folder)' in missing


def test_older_folders_move_on_a_client_only_and_never_over_one():
    text = read(FILES)
    move = function(text, "void halo2_files_move_sets(const char *root)")
    assert 'getenv("HALO_DEDICATED")' in move
    one = function(text, "static void move_one(int game, const char *root, const char *inside, const char *name)")
    # (a link, which may lead into MCC's install, is never moved; nor over a folder there)
    assert "if (posix_is_link(from))\n\t\treturn;" in one
    assert "is there already (both are read)" in one
    assert "posix_make_directory_link(target, from)" in one
    # (the Halo pack move leaves the older Halo 2 and Halo 3 folders to it)
    kept = read(ASSETS)
    kept = kept[kept.index("static const char *const game_assets_kept[]"):]
    kept = kept[:kept.index(";")]
    for name in ('"halo2"', '"halo3"', '"halo3odst"'):
        assert name in kept


def test_a_pick_without_its_files_never_plays_halo():
    mode = read(MODE)
    game = function(mode, "int halo2_mode_game(")
    # (Halo 2's and Halo 3's picks; ODST's hidden id, no pick, keeps its own)
    assert "no Halo 2 files are here (a" not in game and "no Halo 3 files are here (a" not in game
    assert game.count("halo2_mode_files_refused(") == 2
    refused = function(mode, "static void halo2_mode_files_refused(")
    assert "launcher_restart_to_setup()" in refused and "exit(EXIT_FAILURE)" in refused
    launcher = read(LAUNCHER)
    assert "the pick's files aren't here" in launcher and 'getenv("HALO_SETUP_STATUS")' in launcher
