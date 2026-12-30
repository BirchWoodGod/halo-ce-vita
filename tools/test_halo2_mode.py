"""Halo 2 mode (port/linux/game/halo2_mode.c), an early look: off unless
picked, compiled in only with HALO_HALO2, and every call the engine makes into
it behind that define, so a build without it (configure.py without --halo2)
compiles as it did. The mode is
listed in the setup screen's Play list and opens Halo 2's own front end
(Project Ark's h2_menu.c, from the player's mainmenu.map), plays offline
only, and writes no file: each Halo 2 level is made in memory
from the player's own MCC map as it loads (no level file, no cache).

These read the source."""
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
MODE = ROOT / "port" / "linux" / "game" / "halo2_mode.c"
LEVEL_HEADER = ROOT / "port" / "linux" / "game" / "halo2" / "h2_level.h"
LAUNCHER = ROOT / "port" / "common" / "ui" / "host" / "launcher.c"
SERVER = ROOT / "source" / "networking" / "network_server_manager.c"
CLIENT = ROOT / "source" / "networking" / "network_client_manager.c"
LINUX64 = ROOT / "tools" / "linux64_build.py"


def read(path):
    return path.read_text(encoding="latin-1")


def guarded_lines(text):
    """the lines inside an #ifdef/#if that names HALO_HALO2 (nested blocks
    counted, #else leaving it)"""
    inside = []
    stack = []
    for line in text.splitlines():
        stripped = line.strip()
        if stripped.startswith("#if"):
            stack.append("HALO_HALO2" in stripped and "!" not in stripped)
        elif stripped.startswith("#else") or stripped.startswith("#elif"):
            if stack:
                stack[-1] = False
        elif stripped.startswith("#endif"):
            if stack:
                stack.pop()
        inside.append(any(stack))
    return inside


def test_every_engine_call_into_the_mode_is_behind_the_define():
    calls = re.compile(r"\bhalo2_mode_\w+\s*\(")
    checked = 0
    # (the platform layer's units, in port/linux/src and in port/common's
    # host folders; the port's game units, in port/linux/game and port/common's
    # game folders, may ask the mode, which answers in every build)
    for path in list((ROOT / "source").rglob("*.c")) + list((ROOT / "port" / "linux" / "src").glob("*.c")) + \
            [unit for unit in (ROOT / "port" / "common").rglob("*.c") if unit.parent.name == "host"]:
        text = read(path)
        if not calls.search(text):
            continue
        guarded = guarded_lines(text)
        for number, line in enumerate(text.splitlines()):
            if calls.search(line) and not line.lstrip().startswith(("/*", "*")):
                # (or inside a same-line HALO2(...) hook: nothing without the mode)
                hooked = any(hook in line and line.index(hook) < calls.search(line).start()
                             for hook in ("HALO2(", "HALO2_ELSE("))
                assert guarded[number] or hooked, f"{path.relative_to(ROOT)}:{number + 1} calls the mode outside #ifdef HALO_HALO2"
                checked += 1
    assert checked >= 5


def test_the_mode_is_off_without_the_define_and_unless_picked():
    text = read(MODE)
    game = text[text.index("int halo2_mode_game("):]
    game = game[:game.index("\n}\n")]
    assert "#if !defined(HALO_HALO2)" in game and "return 0;" in game
    assert 'config_string("game.pack_menus")' in game
    # (Halo 2's mode or Halo 3's, each only with the player's own files)
    assert "halo2_files_folder(NULL" in game and "halo3_files_folder(NULL" in game
    active = text[text.index("boolean halo2_mode_active("):]
    active = active[:active.index("\n}\n")]
    assert "halo2_mode_game() != 0" in active


def test_halo3_is_a_mode_beside_halo2():
    text = read(LAUNCHER)
    guarded = guarded_lines(text)
    lines = text.splitlines()
    # (a pick for each set of its files: MCC's and the Xbox 360's)
    for name in ('"Halo 3 (MCC)"', '"Halo 3 (Xbox 360)"'):
        entry = [number for number, line in enumerate(lines) if name in line]
        assert entry and all(guarded[number] for number in entry), name
    # (each pick's files found by its set alone; PLAY shows one row for the
    # game, the pick of the set it plays: tools/test_launcher_game_rows.py)
    assert "halo2_files_set_folder(title->delta_title, title->set, NULL, 1024)" in text
    mode = read(MODE)
    # (Halo 2's front end, rules and lighting stay Halo 2 mode's own)
    for gate in ("halo2_mode_game() == 2 && h2_menu_draw()", "halo2_mode_game() == 2 && !testing)\n\t\th2_menu_main_menu_update()",
                 "halo2_mode_game() == 2 && h2_rules_update_items()"):
        assert gate in mode, gate
    # (a Halo 3 level made as Halo 2's are: in memory, from the player's map)
    assert "h3_level_direct_make(name, tags, room, header, why, why_size)" in mode


def test_the_play_list_has_it_by_its_files():
    text = read(LAUNCHER)
    guarded = guarded_lines(text)
    lines = text.splitlines()
    for name in ('"Halo 2 (MCC)"', '"Halo 2 (Xbox)"'):
        entry = [number for number, line in enumerate(lines) if name in line]
        assert entry and all(guarded[number] for number in entry), name
    assert "halo2_files_set_folder(title->delta_title, title->set, NULL, 1024)" in text


def test_offline_only():
    assert "halo2_mode_remote_machine_refused(" in read(SERVER)
    assert "halo2_mode_join_refused(" in read(CLIENT)
    text = read(MODE)
    assert "JOIN_FAILED_TITLE" in text and "platform_show_message" in text


def test_nothing_is_written():
    halo2 = ROOT / "port" / "linux" / "game" / "halo2"
    # (the levels are made as they load, not into files)
    assert re.search(r"H2_LEVEL_DIRECT_DEFAULT = 1,", read(LEVEL_HEADER))
    # (what the units write by an Xbox path is kept in memory)
    port = read(halo2 / "h2_port.h")
    for name in ("fopen", "remove", "rename"):
        assert f"#define {name} h2_files_{name}" in port
    memory = read(halo2 / "h2_memory_files.c")
    assert "memfd_create(" in memory
    writes = memory[memory.index("FILE *h2_files_fopen("):]
    writes = writes[:writes.index("\n}\n")]
    assert "!xbox_path(path)" in writes and "memory_open(path, mode)" in writes
    level = read(halo2 / "h2_level.c")
    folder = level[level.index("void h2_level_folder_create(void)"):]
    folder = folder[:folder.index("\n}\n")]
    # (but on the Vita, whose mode's files are on its card: that build's lines apart)
    folder = re.sub(r"#ifdef HALO_VITA\n.*?#endif", "", folder, flags=re.S)
    assert "CreateDirectoryA" not in folder


def test_a_level_has_no_file_in_its_cache_slot():
    text = read(ROOT / "source" / "cache" / "cache_files_windows.c")
    guarded = guarded_lines(text)
    lines = text.splitlines()
    # (its header the mode's, nothing copied, its reads the mode's)
    # (through ark_direct.h: ARK_DIRECT_LEVELS is defined only with
    # HALO_HALO2)
    direct = [stack for stack in guarded_lines(text.replace("ARK_DIRECT_LEVELS", "HALO_HALO2"))]
    for needle in ("ark_direct_header(cache_map_name", "ark_direct_read(", "direct_slot_release("):
        found = [number for number, line in enumerate(lines) if needle in line]
        assert found and all(direct[number] for number in found), needle
    assert '#include "halo2_mode.h"' in read(ROOT / "port" / "linux" / "include" / "ark_direct.h")


def test_the_map_list_has_its_maps():
    text = read(ROOT / "port" / "common" / "ui" / "game" / "ui_map_list.c")
    guarded = guarded_lines(text)
    lines = text.splitlines()
    found = [number for number, line in enumerate(lines) if "halo2_mode_list_maps(" in line]
    assert found and all(guarded[number] for number in found)
    assert '"%s@" HALO2_MODE_PACK_ID' in text


def test_split_screen_hosts_take_no_other_machine():
    # (Halo 2's menu's Split Screen: both ways the host is made, with the
    # lobby screen and without it, close it to other machines)
    text = read(ROOT / "port" / "linux" / "game" / "network_test.c")
    guarded = guarded_lines(text)
    lines = text.splitlines()
    without_lobby = [number for number, line in enumerate(lines)
        if "network_game_accept_remote_connections(!network_test.request_local);" in line]
    assert len(without_lobby) == 1 and guarded[without_lobby[0]]
    fast = [number for number, line in enumerate(lines) if "player_ui_fast_setup_network_server();" in line]
    assert len(fast) == 1
    after = lines[fast[0] + 1:fast[0] + 8]
    assert any("if (network_test.request_local)" in line for line in after)
    closed = [fast[0] + 1 + number for number, line in enumerate(after)
        if "network_game_accept_remote_connections(FALSE);" in line]
    assert closed and guarded[closed[0]]


def test_the_hooks_are_nothing_without_the_mode():
    hooks = read(ROOT / "port" / "linux" / "include" / "halo2_hooks.h")
    on, off = hooks.split("#else", 1)[0], hooks.split("#else", 1)[1]
    defined_on = set(re.findall(r"#define (HALO2_\w+)\(", on))
    defined_off = set(re.findall(r"#define (HALO2_\w+)\(", off))
    assert defined_on and defined_on == defined_off
    # (with the mode out each is empty, 0, FALSE or NULL - or its argument
    # unchanged, a value the engine had: the sampler's anisotropy; HALO2_ELSE's
    # last argument, the engine's own code as it was)
    for line in off.splitlines():
        if line.startswith("#define HALO2_"):
            parameters = line.split("(", 1)[1].split(")", 1)[0]
            value = line.split(")", 1)[1].strip()
            last = parameters.split(",")[-1].strip()
            assert value in ("", "0", "FALSE", "NULL", "(%s)" % parameters) or \
                (line.startswith("#define HALO2_ELSE(") and value == last), line
    assert '#include "halo2_hooks.h"' in read(ROOT / "port" / "linux" / "include" / "halo_linux_prefix.h")


def test_halo2_opens_its_own_front_end():
    menu = read(ROOT / "port" / "linux" / "game" / "halo2" / "h2_menu.c")
    wanted = menu[menu.index("boolean h2_menu_wanted(void)"):]
    wanted = wanted[:wanted.index("\n}\n")]
    assert "halo2_mode_active()" in wanted
    assert "HALO2_HOOK_MAIN_LOOP()" in read(ROOT / "source" / "main" / "main.c")
    assert "HALO2_HOOK_HUD_MENU()" in read(ROOT / "source" / "interface" / "hud.c")


def test_the_64_bit_builds_take_it_when_asked():
    # (configure.py --halo2: the 64-bit Linux and macOS builds as the 32-bit
    # one; off by default)
    assert 'halo2=getattr(sln, "halo2", False)' in read(LINUX64)
    assert 'halo2=getattr(sln, "halo2", False)' in read(ROOT / "tools" / "macos_build.py")


def test_a_join_checks_the_hosts_files():
    # (the host's map version names its Halo 2 files - the Xbox's, MCC's - and
    # their digest; a client of other files is refused before the game starts,
    # in a plain line; a host of 0, an older one, is checked for nothing)
    cache = read(ROOT / "source" / "cache" / "cache_files.c")
    version = cache[cache.index("unsigned long cache_files_map_version("):]
    version = version[:version.index("\n}\n")]
    assert "halo2_mode_map_identity(map_name)" in version
    guarded = guarded_lines(cache)
    lines = cache.splitlines()
    found = [number for number, line in enumerate(lines) if "halo2_mode_map_identity(" in line]
    assert found and all(guarded[number] for number in found)
    assert "(unsigned long)message_packet->map.version, client))" in read(CLIENT)
    text = read(MODE)
    refused = text[text.index("static boolean identity_refused("):]
    refused = refused[:refused.index("\n}\n")]
    # (the check and its line are the Delta content service's,
    # tools/test_delta_services.py)
    assert "if (!version" in refused and "delta_content_check(title, version, mine)" in refused
    assert "delta_content_refusal(title, verdict, version, mine," in refused
    content = read(ROOT / "port" / "linux" / "src" / "delta_services" / "delta_content.c")
    assert "This server uses %s. Yours are %s." in content and "a different version of %s." in content


def test_each_game_has_its_own_report():
    # (a joined player's game goes from its report to the lobby and on to the
    # next game with no frame of the report in between to close it: a report
    # not drawn for a while is the last game's, and is read again from this
    # one - the last game's rows and page were shown after every later game)
    menu = read(ROOT / "port" / "linux" / "game" / "halo2" / "h2_menu.c")
    draw = menu[menu.index("static int h2_menu_postgame_draw_inner(void)\n{"):]
    draw = draw[:draw.index("\n}\n")]
    stale = draw.index("now - h2_pcr.drawn >= H2_PCR_STALE_MILLISECONDS")
    assert stale < draw.index("h2_pcr.drawn = now;") < draw.index("carnage_report_read(&fresh)")
    assert "memset(&h2_pcr, 0, sizeof(h2_pcr) - sizeof(h2_pcr.report));" in draw[stale:draw.index("h2_pcr.drawn = now;")]
    up = menu[menu.index("boolean h2_menu_postgame_up(void)\n{"):]
    assert "H2_PCR_STALE_MILLISECONDS" in up[:up.index("\n}\n")]


def test_the_main_menu_between_games_has_no_held_loading_screen():
    # (a network game's end loads Halo 2's main menu - its own map, not ui -
    # with three precaches, each held for the multiplayer wait: about 12 s of
    # black before the lobby. It is the main menu's map, held for none, and
    # only in the mode)
    game = read(ROOT / "source" / "game" / "game.c")
    hold = game[game.index("static unsigned long game_loading_screen_hold_milliseconds(\n\tchar const *map_name)\n{"):]
    hold = hold[:hold.index("\n}\n")]
    ui = hold.index('!_stricmp(tag_name_strip_path(map_name), "ui")')
    shell = hold.index('HALO2(if (HALO2_MODE() && !_stricmp(map_name, HALO2_SHELL_MAP("levels\\\\ui\\\\ui"))) return 0;)')
    assert ui < shell < hold.index('config_real("display.loading_screen_multiplayer_seconds")')
    menu = read(ROOT / "source" / "main" / "main.c")
    load = menu[menu.index("void main_load_ui_scenario(\n\tboolean precache_resources)\n{"):]
    assert 'game_precache_new_map(HALO2_SHELL_MAP("levels\\\\ui\\\\ui"), TRUE);' in load[:load.index("\n}\n")]


def test_a_halo3_load_starts_its_make_at_once():
    # (#4355: a joined Halo 3 game's loading screen went up as the lobby's
    # precache read the level's header, 10 s before the host's countdown
    # ended, then Halo 1's multiplayer wait held it 4 s more before the make
    # began; and the bar showed 83% over the first frame on bgfx)
    game = read(ROOT / "source" / "game" / "game.c")
    hold = game[game.index("static unsigned long game_loading_screen_hold_milliseconds(\n\tchar const *map_name)\n{"):]
    hold = hold[:hold.index("\n}\n")]
    # (no Halo 1 wait for a Halo 3 level, asked of the mode alone)
    h3 = hold.index("HALO2(if (__extension__ ({ boolean halo3_mode_active(void); halo3_mode_active(); })) return 0;)")
    assert h3 < hold.index('config_real("display.loading_screen_multiplayer_seconds")')
    # (a blocking precache, the load, is marked around; the lobby's is not)
    marked = game[game.index("static boolean game_precache_map_marked("):]
    marked = marked[:marked.index("\n}\n")]
    assert "if (blocking) halo2_mode_level_load(map_name, TRUE);" in marked
    assert "if (blocking) halo2_mode_level_load(map_name, FALSE);" in marked
    assert "return game_precache_map_marked(map_name, blocking, FALSE);" in game
    assert "return game_precache_map_marked(map_name, TRUE, TRUE);" in game
    mode = read(MODE)
    header = mode[mode.index("boolean halo2_mode_direct_header(\n"):]
    header = header[:header.index("\n}\n")]
    # (the header read alone puts no screen up: only within a load)
    assert "if (halo2_mode_level_loading)\n\t\t\tgame_loading_screen_h3_begin(name);" in header
    load = mode[mode.index("void halo2_mode_level_load(\n"):]
    load = load[:load.index("\n}\n")]
    assert "h3_level_direct_header(name, probe)" in load and "game_loading_screen_h3_begin(name);" in load
    # (the bar's frame before the first frame shown twice: bgfx shows a frame
    # as the next begins)
    loading = read(ROOT / "port" / "linux" / "game" / "halo2" / "h2_loading.c")
    shown = loading[loading.index("void h3_loading_first_frame_shown(void)\n{"):]
    shown = shown[:shown.index("\n}\n")]
    assert "for (k = 0; k < 2; k++)" in shown and "game_loading_screen_frame(h3_load_progress());" in shown


def test_quit_goes_back_to_the_game_picker():
    # (Halo 2 mode's main menu has no hub behind it: its QUIT starts the game
    # again on the setup screen's PLAY, the game picker, as the Guide's SWITCH
    # does - quitting from there -, and quits only where that screen can't
    # open)
    menu = read(ROOT / "port" / "linux" / "game" / "halo2" / "h2_menu.c")
    quit = menu[menu.index('if (screen == H2_MENU_SCREEN_MAIN && !strcmp(id, "quit"))'):]
    quit = quit[:quit.index('h2_menu_leave_for_hub("quit");')]
    shell = quit[quit.index("if (halo2_mode_shell_active() && h2_menu_scene() && main_menu_is_active())"):]
    assert shell.index("if (pc_menu_setup_open())\n\t\t\t\treturn;") < shell.index("platform_request_quit();")
    setup = read(ROOT / "port" / "linux" / "game" / "menu_functions.c")
    opened = setup[setup.index("boolean pc_menu_setup_open(void)\n{"):]
    assert "return launcher_restart_to_setup() != 0;" in opened[:opened.index("\n}\n")]


def test_a_pick_made_in_the_setup_screen_gets_its_maps_folder():
    # (a Halo 2 or Halo 3 pick plays with an empty maps folder where the data
    # root has none, else the cache halts with "no valid map directory
    # exists": made once the pick is final, after the setup screen on every
    # renderer's path, not only when the pick was set before it - #3684)
    platform = read(ROOT / "port" / "linux" / "src" / "sdl_platform.c")
    video = platform[platform.index("BOOL platform_video_initialize(unsigned long width, unsigned long height)\n{"):]
    video = video[:video.index("\n}\n")]
    # (once before each of its three returns of TRUE)
    assert video.count("title_maps_folder_ready();") == 3
    for at in [m.start() for m in re.finditer(r"launcher_at_start\(\);", video)]:
        assert video.index("title_maps_folder_ready();", at) < video.index("return TRUE;", at)
    ready = platform[platform.index("static void title_maps_folder_ready(void)\n{"):]
    ready = ready[:ready.index("\n}\n")]
    # (by the pick as set now, game.pack_menus, and only for Halo 2's and
    # Halo 3's: Halo's own picks still need the Xbox maps there)
    assert 'halo2_mode_is_id(config_string("game.pack_menus"))' in ready
    assert "if (!title || title_maps_folder_make(" in ready
    # (one that can't be made said plainly, not the cache's halt)
    assert "SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR" in ready and "exit(EXIT_FAILURE);" in ready
    check = platform[platform.index("static void data_check_maps(void)\n{"):]
    assert "title_maps_folder_make(title, NULL, 0);" in check[:check.index("\n}\n")]
