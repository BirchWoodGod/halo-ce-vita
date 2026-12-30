"""Halo 3 mode's host migration (port/linux/game/halo2/h3_host_migration.c):
with network.host_migration on, a player-hosted Halo 3 game goes on when its
host leaves. The host keeps an order of the clients that offered to take the
game over and sends it with their addresses (the roster); when the host is
gone the first in the order becomes the host of the game it is already
running, and the others move their connections to it and get the game's
state the way a late joiner does.

The host's bots go to the new host, and a lobby or a scores screen is
taken over the same way (in the lobby the roster rides the connection
streams).

On by default, Halo 3 levels and Halo 3 mode's lobby alone, never a dedicated
server: with the setting off no machine sends the kind, and a client that
loses its host leaves the game as it always did.

These read the source. tools/h2_loopback_match.py plays the match."""
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
GAME = ROOT / "port" / "linux" / "game"
MIGRATION = GAME / "halo2" / "h3_host_migration.c"
DISTRIBUTED = GAME / "network_distributed.c"
SOURCE = ROOT / "source"


def read(path):
    return path.read_text(encoding="utf-8", errors="replace")


def function(text, start):
    body = text[text.index(start):]
    return body[:body.index("\n}\n")]


def define(name):
    return int(re.search(r"\b%s = (\d+)," % name, read(MIGRATION)).group(1))


def test_the_setting_is_on_by_default():
    row = re.search(r'\{[^{}]*"network\.host_migration"[^{}]*\}', read(ROOT / "port" / "linux" / "src" / "port_config.c")).group(0)
    assert "HALO_NET_HOST_MIGRATION" in row and '"true"' in row
    assert "network.host_migration" in read(ROOT / "docs" / "settings.md")


def test_it_is_halo_3_levels_in_halo_3_mode_and_never_a_dedicated_server():
    on = function(read(MIGRATION), "static boolean h3hm_on(void)")
    for need in ("h3hm_here()", "!dedicated_server_active()", 'config_boolean("network.host_migration")'):
        assert need in on
    # (a Halo 3 level's game, or Halo 3 mode's lobby: this machine's client in its pregame)
    here = function(read(MIGRATION), "static boolean h3hm_here(void)")
    assert "halo3_mode_active() && (h3_level_direct_loaded() || h3hm_lobby())" in here
    lobby = function(read(MIGRATION), "static boolean h3hm_lobby(void)")
    assert "halo3_mode_active()" in lobby and "h3hm_phase() == H3HM_PHASE_LOBBY" in lobby


def test_every_way_in_asks_the_setting_or_the_mode():
    text = read(MIGRATION)
    assert "!h3hm_on()" in function(text, "void h3_host_migration_host_tick(void)")
    assert "!h3hm_on()" in function(text, "boolean h3_host_migration_host_lost(void)")
    handle = function(text, "void h3_host_migration_handle(")
    assert "!h3hm_here()" in handle
    # (a client with the setting off hears the roster and offers nothing)
    assert "if (h3hm_on() && own_order == H3HM_NOT_IN_ORDER" in handle
    rejoin = function(text, "boolean h3_host_migration_rejoin_message(")
    assert "!h3hm_here()" in rejoin and "!h3hm_on()" in rejoin
    # (a client's tick does nothing unless this machine is moving, which only a lost host with the setting on starts)
    assert "if (h3hm.state != _h3hm_moving)\n\t\treturn;" in function(text, "static void h3hm_moving_step(void)\n{")
    assert "!h3hm_streams()" in function(text, "void h3_host_migration_lobby_tick(void)\n{")
    assert "!h3hm_streams()" in function(text, "boolean h3_host_migration_lobby_message(")
    # (the streams carry the kind out of a game alone: Halo 3 mode, this machine's client in its lobby or at the scores)
    streams = function(text, "static boolean h3hm_streams(void)")
    assert "halo3_mode_active()" in streams and "H3HM_PHASE_LOBBY" in streams and "H3HM_PHASE_SCORES" in streams


def test_it_is_a_kind_of_the_modes_alone():
    kinds = function(read(GAME / "halo2" / "h2_net_kinds.c"), "boolean h2_net_kind(int type)")
    assert "case _distributed_message_h3_host_migration:" in kinds
    assert "_distributed_message_h3_host_migration = 63," in read(GAME / "network_distributed.h")


def test_the_layout_is_whole_entries():
    assert define("H3HM_ENTRY_SIZE") == 16
    # (the rejoin: the 8-byte header, "H3HM", version, machine, two zero bytes, the 8-byte key)
    assert define("H3HM_REJOIN_SIZE") == 24
    rejoin = function(read(MIGRATION), "static boolean h3hm_send_rejoin(long machine_index)")
    assert 'memcpy(&message.bytes[8], "H3HM", 4);' in rejoin and "memcpy(&message.bytes[16], h3hm.key" in rejoin


def test_the_order_is_those_that_offered_and_have_the_game():
    build = function(read(MIGRATION), "static short h3hm_roster_build(")
    assert "!h3hm.offered[machine_index] || (ready && !network_distributed_machine_is_ready(machine_index))" in build
    assert "trip / H3HM_ROUND_TRIP_STEP" in build
    # (a split-screen game of one machine has no order)
    assert "network_game_is_splitscreen_local()" in function(read(MIGRATION), "void h3_host_migration_host_tick(void)")
    assert "network_game_is_splitscreen_local()" in function(read(MIGRATION), "void h3_host_migration_lobby_tick(void)\n{")


def test_a_lost_host_is_told_from_a_refused_join():
    lost = function(read(MIGRATION), "boolean h3_host_migration_host_lost(void)")
    assert "global_network_game_server_get()" in lost and "h3hm_phase() == H3HM_PHASE_NONE" in lost
    assert "!h3hm_roster_usable()" in lost
    refused = lost[lost.index("if (error == H3HM_ERROR_FAILED_TO_JOIN)"):]
    assert refused.index("display_error_when_main_menu_loaded(error);") < refused.index("return FALSE;")
    main = read(SOURCE / "main" / "main.c")
    assert ("if (!network_game_client_start_frame() "
            "HALO2(&& !(halo3_mode_active() && h3_host_migration_host_lost())))") in main


def test_the_new_host_takes_the_game_it_is_running():
    take = function(read(MIGRATION), "static boolean h3hm_take_over(void)")
    order = ["create_global_network_game_server()", "update_server_port_take_over()",
             "network_game_server_port_adopt_game(game, update_number, phase)",
             "game_connection_set(_game_connection_network_server);", "network_distributed_take_over();",
             "network_game_client_port_move_to_host(IPV4_LOOPBACK_ADDRESS"]
    places = [take.index(step) for step in order]
    assert places == sorted(places)
    # (a late joiner's state goes to every machine: a boundary of the next epoch)
    over = function(read(DISTRIBUTED), "void network_distributed_take_over(")
    assert "network_objects_take_over();" in over
    queues = function(read(SOURCE / "game" / "player_queues_new.c"), "long update_server_port_take_over(")
    assert "next_update_number_to_build" in queues and "latest_update_number_received" in queues


def test_a_rejoin_needs_the_games_key_and_a_place_that_is_waited_for():
    rejoin = function(read(MIGRATION), "boolean h3_host_migration_rejoin_message(")
    for need in ("h3hm.state != _h3hm_gathering", "bytes[12] != H3HM_VERSION", "!h3hm.key_known",
                 "memcmp(&bytes[16], h3hm.key, sizeof(h3hm.key))", "machine_index >= HALO_PORT_MAXIMUM_NETWORK_MACHINES",
                 "!h3hm.expected[machine_index]"):
        assert need in rejoin
    # (any other message from a connection that has not joined: unread, as before)
    assert rejoin.index("return TRUE;") < rejoin.index("machine_index = bytes[13];")
    handler = read(SOURCE / "networking" / "network_server_message_handler.c")
    assert ("HALO2(if (halo3_mode_active() && "
            "!network_game_server_client_machine_is_joined_to_game(server, machine))") in handler


def test_those_that_do_not_come_leave_the_game():
    gather = function(read(MIGRATION), "static void h3hm_gather_tick(void)\n{")
    assert "index != h3hm.old_host_machine_index" in gather and "H3HM_REJOIN_WAIT" in gather
    assert "network_game_server_port_remove_virtual_machine(index);" in gather
    client = function(read(MIGRATION), "static void h3hm_moving_step(void)\n{")
    assert "H3HM_ANSWER_WAIT" in client and "network_game_abort();" in client


def test_the_hosts_bots_go_to_the_new_host():
    text = read(MIGRATION)
    build = function(text, "static short h3hm_roster_build(")
    assert "entry[0] = H3HM_ENTRY_BOT;" in build and "network_game_server_port_machine_is_virtual(machine_index)" in build
    take = function(text, "static boolean h3hm_take_over(void)")
    # (a bot's machine is not waited for: it has no connection, and this machine runs it from now on)
    bots = take[take.index("#if HALO_MPBOTS"):take.index("#endif")]
    assert bots.index("h3hm.expected[machine_index] = FALSE;") < bots.index("mpbots_set_machine(h3hm.bots[index].bot_index, machine_index);")
    assert "mpbots_lobby_take_over(bots);" in bots
    lobby = read(ROOT / "port" / "common" / "modes" / "mpbots" / "game" / "mpbots_lobby.c")
    kept = function(lobby, "void mpbots_lobby_take_over(long count)")
    assert "mpbots_lobby.server = global_network_game_server_get();" in kept
    # (the Halo 2 / Halo 3 mode builds alone: a build without the modes has none of it)
    before = lobby[:lobby.index("void mpbots_lobby_take_over(long count)")]
    assert before.rindex("#ifdef HALO_HALO2") > before.rindex("#endif")


def test_the_lobby_and_the_scores_are_taken_over_in_their_own_states():
    text = read(MIGRATION)
    take = function(text, "static boolean h3hm_take_over(void)")
    assert "if (phase != H3HM_PHASE_LOBBY)\n\t\tupdate_number = update_server_port_take_over();" in take
    assert "if (phase != H3HM_PHASE_LOBBY)\n\t\tnetwork_distributed_take_over();" in take
    server = function(read(SOURCE / "networking" / "network_server_manager.c"), "boolean network_game_server_port_adopt_game(")
    assert "server->state = scores ? _network_game_server_state_postgame : _network_game_server_state_ingame;" in server
    assert "server->sent_start_game_message = !lobby;" in server
    # (the lobby's roster goes over the connection streams, to each machine with a connection but this one's own)
    roster = function(text, "static void h3hm_stream_roster(long only_machine)")
    assert "index != own && network_game_server_port_machine_address(index)" in roster and "h3hm_lobby_send(&message, count" in roster
    assert "h3hm_stream_roster(NONE);" in function(text, "void h3_host_migration_lobby_tick(void)\n{")
    # (and never twice: the game's tick leaves the lobby and the scores to it)
    assert "network_game_server_get_state(server, NULL) != H3HM_SERVER_GAME" in function(text, "void h3_host_migration_host_tick(void)")
    # (a machine taken back out of a game gets the roster at once: its answer)
    rejoin = function(text, "boolean h3_host_migration_rejoin_message(")
    assert "if (h3hm_streams())\n\t\th3hm_stream_roster(machine_index);" in rejoin
    assert "h3_host_migration_lobby_message(machine_index, message, size)" in read(GAME / "halo2" / "h2_emblem_net.c")
    assert "h3_host_migration_lobby_tick();" in read(GAME / "halo2_mode.c")


def test_the_setting_has_its_row_in_the_settings_menu():
    rows = read(ROOT / "port" / "linux" / "src" / "settings_rows.c")
    assert '{ "network.host_migration", "HOST MIGRATION",' in rows
    assert '{ "network.host_migration", "not finished' not in rows


def test_a_machine_the_new_host_refused_does_not_host_a_game_of_its_own():
    text = read(MIGRATION)
    lost = function(text, "boolean h3_host_migration_host_lost(void)")
    assert "if (h3hm.connected)\n\t\t\th3hm.refused = TRUE;" in lost and "h3hm.refused = FALSE;" in lost
    nxt = function(text, "static boolean h3hm_next(void)")
    assert nxt.index("if (h3hm.refused)") < nxt.index("if (h3hm_take_over())")


def test_a_machine_keeps_trying_the_new_host_from_its_tick():
    # (at the scores a client's frame fails once, then waits out its timeout: the tries cannot hang on failed frames)
    step = function(read(MIGRATION), "static void h3hm_moving_step(void)\n{")
    assert "if (system_milliseconds() - h3hm.tried_at >= H3HM_CONNECT_INTERVAL)\n\t\t\th3hm_connect();" in step
    server = function(read(SOURCE / "networking" / "network_server_manager.c"), "boolean network_game_server_port_adopt_connection(")
    # (a machine that comes after the game went to its scores or its lobby is told so)
    assert "_message_server_game_over" in server and "_message_server_switch_to_pregame" in server


def test_a_host_that_quits_in_the_lobby_or_at_the_scores_leaves_its_game_to_the_next_host():
    # (its graceful exit: kept for the next host when the takeover can run, else the shutdown as before)
    handler = read(SOURCE / "networking" / "network_client_message_handler.c")
    hook = "HALO2(if (!__extension__ ({ boolean h3_host_migration_host_leaving(void); h3_host_migration_host_leaving(); })))"
    for start in ("static boolean network_game_client_handle_message_server_graceful_game_exit_pregame(\n\tstruct network_game_client *client,\n\tword *message,\n\tshort message_size,\n\tstruct transport_address *source_address)\n{",
                  "static boolean network_game_client_handle_message_server_graceful_game_exit_postgame(\n\tstruct network_game_client *client,\n\tword *message,\n\tshort message_size,\n\tstruct transport_address *source_address)\n{"):
        body = function(handler, start)
        assert body.index(hook) < body.index("network_game_client_game_shutdown(client);")
    leaving = function(read(MIGRATION), "boolean h3_host_migration_host_leaving(void)")
    for need in ("!h3hm_on()", "global_network_game_server_get()", "h3hm.state != _h3hm_idle", "!h3hm_roster_usable()"):
        assert need in leaving
