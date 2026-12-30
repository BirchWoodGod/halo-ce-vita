"""Halo PC's kill feed (display.kill_feed, game_engine.c's
game_engine_kill_feed_show): every player's death in the HUD's messages of
the players who took no part in it, on by default, never on Xbox content
(keep it Halo), and off for everyone where the host says so (network.kill_feed,
OpenCE's message 114: tools/test_opence_wire.py has its bytes). An AI
enemy's kill is told to clients in bits older builds ignore. Based on OpenCE
#958 by Guven and chester."""
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


def read(path):
    return (ROOT / path).read_text(encoding="utf-8")


def function(source, name):
    match = re.search(r"^(?:static )?[a-z][^;\n]*\b" + name + r"\((?:[^;{]*?)\)\s*\n\{", source, re.M | re.S)
    assert match, name
    return source[match.start():source.index("\n}\n", match.end()) + 3]


ENGINE = read("source/game/game_engine.c")


def test_on_by_default_off_on_xbox_content_and_by_the_host():
    enabled = function(ENGINE, "game_engine_kill_feed_enabled")
    assert "!map_kind_is(MAP_KIND_XBOX)" in enabled
    assert 'config_boolean("display.kill_feed")' in enabled
    assert "opence_wire_kill_feed_allowed()" in enabled
    config = read("port/linux/src/port_config.c")
    assert re.search(r'\{ "display\.kill_feed", _config_boolean, "true"', config)
    assert re.search(r'\{ "network\.kill_feed", _config_boolean, "true"', config)
    # (a host by its own setting, a client by its host's word, else allowed)
    wire = read("source/networking/opence_wire_game.c")
    allowed = function(wire, "opence_wire_kill_feed_allowed")
    assert "return network_distributed_host_allows_kill_feed();" in allowed
    assert "return opence_wire_kill_feed.allowed;" in allowed
    assert "opence_wire_kill_feed.allowed = TRUE;" in function(wire, "opence_wire_kill_feed_new_game")


def test_bystanders_get_the_dead_players_line():
    show = function(ENGINE, "game_engine_kill_feed_show")
    assert show.index("game_engine_kill_feed_enabled()") < show.index("multiplayer_message_internal(")
    # (everyone local but the dead player and the killer, in a free line only)
    assert "iterator.datum_index != dead_player_index" in show
    assert "iterator.datum_index != killing_player_index" in show
    assert "hud_print_kill_feed_message(player->local_player_index, buffer);" in show
    assert "hud_print_message(" not in show
    # (no medals ride a bystander's line)
    assert show.index("medal_hud_hold(TRUE);") < show.index("hud_print_kill_feed_message(")
    # (an AI enemy's kill a client lacks the killer of)
    assert "network_distributed_player_killed_by_biped(dead_player_index)" in show
    killed = function(ENGINE, "game_engine_player_killed")
    told = killed.index("game_show_score_extended(\n\t\t\tdead_player_index,")
    assert killed.index("game_engine_kill_feed_show(killing_player_index, dead_player_index, message);") > told
    # (the killer's own "You killed" before a multi-kill's or a spree's line)
    assert "message != _game_engine_message_killed_enemy && game_engine_kill_feed_enabled()" in killed
    # (a killer gone since, its grenade outliving it, is no object to read)
    assert "killing_object_index == NONE || !object_try_and_get(killing_object_index)" in killed


def test_a_bystander_line_never_pushes_out_another():
    hud = read("source/interface/hud_messaging.c")
    feed = function(hud, "hud_print_kill_feed_message")
    assert "if (!find_free_hud_message(datum, NONE, 0)->valid)" in feed
    assert "hud_print_message(local_player_index, message_text);" in feed


def test_the_ai_hint_is_in_bits_older_builds_ignore():
    distributed = read("port/linux/game/network_distributed.c")
    # (a dead player's state: the bit a living player's shields have)
    assert "_distributed_unit_killed_by_biped_bit = 4," in distributed
    assert "_distributed_unit_shield_depleted_bit,\n" in distributed
    assert "death->killed_by_biped = !alive && TEST_FLAG(state->flags, _distributed_unit_killed_by_biped_bit);" \
        in distributed
    sent = function(distributed, "distributed_state_from_player")
    death = sent[sent.index("if (unit_index == NONE && player_index < MAXIMUM_TRACKED_PLAYERS"):]
    assert "_distributed_unit_killed_by_biped_bit, death->killed_by_biped" in death
    # (the killing blow's flags: 3, after the telefrag's, then the boost's push at 4; static state is 7)
    damage = read("port/linux/game/network_damage.c")
    flags = damage[damage.index("_damage_event_friendly_fire_bit = 0,"):]
    flags = flags[:flags.index("};")]
    names = re.findall(r"(_damage_event_\w+_bit)", flags)
    assert names == ["_damage_event_friendly_fire_bit", "_damage_event_killed_by_vehicle_bit",
                     "_damage_event_telefragged_bit", "_damage_event_killed_by_biped_bit",
                     "_damage_event_vehicle_push_bit"]
    # (bit 4, the Spectre boost's push on an aftermath, stays OpenCE's own)
    assert "_damage_event_vehicle_push_bit = 4," in flags
    # (the network format record: the bit recorded, the version unchanged)
    record = read("port/linux/network_format.txt")
    assert "enum _distributed_unit_killed_by_biped_bit 4" in record


def test_settings_rows():
    rows = read("port/linux/src/settings_rows.c")
    assert '"KILL FEED", "display.kill_feed", _kind_toggle' in rows
    assert '"ALLOW KILL FEED"' in rows
    assert '"display.kill_feed"' in read("port/common/ui/game/menu_screens.c")
    server = read("port/common/server/host/server_config.c")
    assert '{ "kill_feed", SERVER_FIELD_BOOLEAN, 0, 1, "HALO_DEDICATED_KILL_FEED",' in server
    assert "network_distributed_set_kill_feed_allowed(allowed);" in read("port/common/server/host/dedicated.c")
