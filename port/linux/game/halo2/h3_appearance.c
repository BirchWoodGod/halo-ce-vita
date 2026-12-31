/*
H3_APPEARANCE.C

See h3_appearance.h. The network half follows h2_emblem_net.c: the same
checks (a joiner names only its own players, the host's word is taken only
from the host, the host holds each machine to a rate), a table kept from
the lobby on, for the machines still in it.
*/

#include "cseries.h"
#include "tag_files/tag_groups.h"
#include "memory/data.h"
#include "game/game.h"
#include "game/game_engine.h"
#include "game/players.h"
#include "interface/player_ui.h"
#include "saved games/saved_game_files.h"
#include "saved games/player_profile.h"
#include "models/model_definitions.h"
#include "objects/objects.h"
#include "objects/object_definitions.h"
#include "items/weapons.h"
#include "items/weapon_definitions.h"
#include "networking/network_game_globals.h"
#include "networking/network_game_manager.h"
#include "networking/network_client_manager.h"
#include "bungie_net/common/message_header.h"

#include "h3_appearance.h"
#include "h3_armor.h"
#include "../appearance_sync.h"
#include "h3_film.h"
#include "h3_emblem.h"
#include "h2_emblem_protocol.h"
#include "../title_profile.h"
#include "player_models.h"
#include "network_distributed.h"
#include "network_wire.h"
#include "halo2_mode.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

void platform_log(char const *format, ...);
unsigned long system_milliseconds(void);
int delta_peer_game_machine_is_bot(int machine_index);

/* ---------- constants */

#define H3_APPEARANCE_KIT_BIPED "characters\\cyborg_mp\\cyborg_mp"
#define H3_APPEARANCE_ELITE_BIPED "h3\\characters\\mp_elite"

enum
{
	H3_APPEARANCE_RESEND_MS = 3000,
	H3_APPEARANCE_ENTRIES_PER_MESSAGE = 4,
	H3_APPEARANCE_TEAMS = 8,
	/* the same entries on the machines' connection streams in the lobby, as
	Halo 2's emblems' 54: apart from the game's kind 60, which those streams
	carry too */
	H3_APPEARANCE_LOBBY_KIND = 61,
	H3_APPEARANCE_LOBBY_RESEND_MS = 2000,
	/* (network_game_globals.c's client states: searching, joining, pregame) */
	H3_APPEARANCE_CLIENT_PREGAME = 2,
};

/* (render-textures.md RT-3b) a team's armour colour, a new profile's colour */
static uint8_t const h3_appearance_team_colors[H3_APPEARANCE_TEAMS][3] =
{
	{ 98, 11, 11 }, { 12, 36, 98 }, { 32, 55, 3 }, { 188, 78, 0 }, { 30, 16, 83 }, { 167, 120, 8 }, { 28, 13, 2 }, { 255, 78, 139 },
};
static uint8_t const h3_appearance_new_color[3] = { 84, 110, 38 };

/* ---------- structures */

struct h3_appearance_net_message
{
	struct distributed_message_header header;
	struct h3_appearance_net_entry entries[H3_APPEARANCE_ENTRIES_PER_MESSAGE];
};

struct h3_appearance_table_entry
{
	uint8_t known;
	struct h3_appearance appearance;
	uint32_t serial;
};

static struct
{
	struct h3_appearance_table_entry entries[EMBLEM_NET_MACHINES][EMBLEM_NET_PLAYERS];
	uint32_t serial;
	struct emblem_net_rate rates[EMBLEM_NET_MACHINES];
	uint32_t sent_serial;
	struct h3_appearance own[EMBLEM_NET_PLAYERS];
	boolean own_known[EMBLEM_NET_PLAYERS];
	unsigned long told_at;
	long game;
} h3_appearance_net;

/* ---------- the appearance */

static boolean h3_appearance_log(void)
{
	static int log = -1;

	if (log < 0)
		log = getenv("HALO_H3_APPEARANCE_LOG") != NULL;
	return log != 0;
}

void h3_appearance_default(struct h3_appearance *appearance)
{
	int k;

	memset(appearance, 0, sizeof(*appearance));
	for (k = 0; k < H3_APPEARANCE_PARTS; k++)
		snprintf(appearance->armor[k], H3_APPEARANCE_NAME_SIZE, "base");
	for (k = 0; k < H3_APPEARANCE_COLORS; k++)
		memcpy(appearance->colors[k], h3_appearance_new_color, 3);
}

int h3_appearance_valid(struct h3_appearance const *appearance)
{
	int k, c;

	if (appearance->model >= H3_APPEARANCE_MODELS)
		return 0;
	for (k = 0; k < H3_APPEARANCE_PARTS; k++)
	{
		char const *name = appearance->armor[k];

		for (c = 0; c < H3_APPEARANCE_NAME_SIZE && name[c]; c++)
		{
			if (!((name[c] >= 'a' && name[c] <= 'z') || (name[c] >= '0' && name[c] <= '9') || name[c] == '_'))
				return 0;
		}
		/* (a name: one letter at least, ended, nothing after its end) */
		if (c == 0 || c == H3_APPEARANCE_NAME_SIZE)
			return 0;
		for (; c < H3_APPEARANCE_NAME_SIZE; c++)
		{
			if (name[c])
				return 0;
		}
	}
	return 1;
}

static boolean h3_appearance_color_parse(char const *text, uint8_t color[3])
{
	unsigned long value;
	char *end;

	if (strlen(text) != 6)
		return FALSE;
	value = strtoul(text, &end, 16);
	if (*end)
		return FALSE;
	color[0] = (uint8_t)(value >> 16);
	color[1] = (uint8_t)(value >> 8);
	color[2] = (uint8_t)value;
	return TRUE;
}

/* "<model> <helmet> <left> <right> <chest> <primary> <secondary> <detail>": what is there taken, the rest left */
static void h3_appearance_parse(char const *text, struct h3_appearance *appearance)
{
	struct h3_appearance wanted = *appearance;
	char model[16] = "", armor[H3_APPEARANCE_PARTS][H3_APPEARANCE_NAME_SIZE], colors[H3_APPEARANCE_COLORS][8];
	int count, k;

	memset(armor, 0, sizeof(armor));
	memset(colors, 0, sizeof(colors));
	count = sscanf(text, "%15s %15s %15s %15s %15s %7s %7s %7s", model, armor[0], armor[1], armor[2], armor[3], colors[0], colors[1], colors[2]);
	if (count >= 1)
		wanted.model = !strcmp(model, "elite") ? 1 : 0;
	for (k = 0; k < H3_APPEARANCE_PARTS && count >= 2 + k; k++)
	{
		memset(wanted.armor[k], 0, H3_APPEARANCE_NAME_SIZE);
		snprintf(wanted.armor[k], H3_APPEARANCE_NAME_SIZE, "%s", armor[k]);
	}
	for (k = 0; k < H3_APPEARANCE_COLORS && count >= 6 + k; k++)
		h3_appearance_color_parse(colors[k], wanted.colors[k]);
	if (h3_appearance_valid(&wanted))
		*appearance = wanted;
}

void h3_appearance_profile_get(long profile_index, struct h3_appearance *appearance)
{
	char text[TITLE_PROFILE_VALUE_LENGTH];
	struct h3_appearance wanted;

	h3_appearance_default(appearance);
	if (profile_index == NONE)
		return;
	wanted = *appearance;
	if (title_profile_get(profile_index, TITLE_PROFILE_HALO3, "model", text, sizeof(text)))
		wanted.model = !strcmp(text, "elite") ? 1 : 0;
	if (title_profile_get(profile_index, TITLE_PROFILE_HALO3, "armor", text, sizeof(text)))
	{
		char armor[H3_APPEARANCE_PARTS][H3_APPEARANCE_NAME_SIZE];
		int k;

		memset(armor, 0, sizeof(armor));
		if (sscanf(text, "%15s %15s %15s %15s", armor[0], armor[1], armor[2], armor[3]) == H3_APPEARANCE_PARTS)
		{
			for (k = 0; k < H3_APPEARANCE_PARTS; k++)
				memcpy(wanted.armor[k], armor[k], H3_APPEARANCE_NAME_SIZE);
		}
	}
	if (title_profile_get(profile_index, TITLE_PROFILE_HALO3, "colors", text, sizeof(text)))
	{
		char colors[H3_APPEARANCE_COLORS][8];
		int k;

		memset(colors, 0, sizeof(colors));
		if (sscanf(text, "%7s %7s %7s", colors[0], colors[1], colors[2]) == H3_APPEARANCE_COLORS)
		{
			for (k = 0; k < H3_APPEARANCE_COLORS; k++)
				h3_appearance_color_parse(colors[k], wanted.colors[k]);
		}
	}
	if (title_profile_get(profile_index, TITLE_PROFILE_HALO3, "emblem", text, sizeof(text)))
	{
		unsigned int v[H3_APPEARANCE_EMBLEM];
		int k;

		if (sscanf(text, "%u %u %u %u %u %u", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5]) == H3_APPEARANCE_EMBLEM)
		{
			for (k = 0; k < H3_APPEARANCE_EMBLEM; k++)
				wanted.emblem[k] = (uint8_t)v[k];
		}
	}
	if (h3_appearance_valid(&wanted))
		*appearance = wanted;
}

static void h3_appearance_kept_forget(void);

boolean h3_appearance_profile_set(long profile_index, struct h3_appearance const *appearance)
{
	char text[TITLE_PROFILE_VALUE_LENGTH];
	uint8_t const (*c)[3] = appearance->colors;

	if (profile_index == NONE || !h3_appearance_valid(appearance))
		return FALSE;
	/* (Halo 3's name is the profile's own, as both front ends show it: kept as it is now, not as it was when the look was
	first kept - a profile renamed since kept its old name for Halo 3's Delta card) */
	{
		struct player_profile profile;
		char name[MAXIMUM_PLAYER_PROFILE_NAME_LENGTH];
		int k;

		if (player_profile_get(profile_index, &profile) && profile.player_name[0])
		{
			for (k = 0; k < MAXIMUM_PLAYER_PROFILE_NAME_LENGTH - 1 && profile.player_name[k]; k++)
				name[k] = profile.player_name[k] >= 0x20 && profile.player_name[k] < 0x80 ? (char)profile.player_name[k] : '?';
			name[k] = 0;
			title_profile_set(profile_index, TITLE_PROFILE_HALO3, "name", name);
		}
	}
	if (!title_profile_set(profile_index, TITLE_PROFILE_HALO3, "model", appearance->model ? "elite" : "spartan"))
		return FALSE;
	snprintf(text, sizeof(text), "%s %s %s %s", appearance->armor[0], appearance->armor[1], appearance->armor[2], appearance->armor[3]);
	title_profile_set(profile_index, TITLE_PROFILE_HALO3, "armor", text);
	snprintf(text, sizeof(text), "%02X%02X%02X %02X%02X%02X %02X%02X%02X", c[0][0], c[0][1], c[0][2], c[1][0], c[1][1], c[1][2],
		c[2][0], c[2][1], c[2][2]);
	title_profile_set(profile_index, TITLE_PROFILE_HALO3, "colors", text);
	snprintf(text, sizeof(text), "%u %u %u %u %u %u", appearance->emblem[0], appearance->emblem[1], appearance->emblem[2],
		appearance->emblem[3], appearance->emblem[4], appearance->emblem[5]);
	h3_appearance_kept_forget();
	if (!title_profile_set(profile_index, TITLE_PROFILE_HALO3, "emblem", text))
		return FALSE;
	/* (Delta's copy a few seconds later: appearance_sync.c) */
	appearance_sync_edited(profile_index, TITLE_PROFILE_HALO3);
	return TRUE;
}

/* (tests, HALO_H3_TEST_PROFILE="<appearance>[;<appearance>...]": a copy with no profile makes one for its first player and
keeps an appearance in its store - the one its place among the copies picks, by its address's last number - so the
store's file is written and read as a player's is) */
static void h3_appearance_test_profile(void)
{
	static boolean tried;
	/* (asked with every local player's appearance, every frame) */
	char const *setting = HALO_ENV_TICK("HALO_H3_TEST_PROFILE"), *address, *dot;
	char text[512], *entry, *rest;
	char const *picked[8];
	struct h3_appearance appearance;
	wchar_t name[128];
	long profile_index, count = 0;

	if (tried || !setting || !*setting)
		return;
	address = getenv("HALO_NET_ADDRESS");
	tried = TRUE;
	if (player_models_first_profile() != NONE)
		return;
	snprintf(text, sizeof(text), "%s", setting);
	for (entry = strtok_r(text, ";", &rest); entry && count < 8; entry = strtok_r(NULL, ";", &rest))
		picked[count++] = entry;
	if (!count)
		return;
	dot = address ? strrchr(address, '.') : NULL;
	saved_game_file_get_useable_untitled_profile_name(name);
	name[11] = L'\0';
	profile_index = player_profile_new(0, name);
	if (profile_index == NONE)
	{
		platform_log("h3 appearance: the test's profile could not be made");
		return;
	}
	h3_appearance_default(&appearance);
	h3_appearance_parse(picked[(dot ? atoi(dot + 1) : 0) % count], &appearance);
	platform_log("h3 appearance: the test's profile %ld made, its appearance %s", profile_index,
		h3_appearance_profile_set(profile_index, &appearance) ? "kept in its store" : "not kept");
}

/* a local player's appearance as last read, kept: the game asks for it every tick (what its network sends, the
model's parts), and finding the profile (the memory card's list of saved files, the last profile used) and reading
its store are files read each time - on a memory card about 0.2 s of every tick. Read again when the player's
active profile changes, after the store is written here (h3_appearance_profile_set), at a game's start, and outside
a game - where profiles are made and deleted - once it is two seconds old */
static struct
{
	boolean valid;
	boolean in_game;
	long active_profile_index;
	time_t read_at;
	struct h3_appearance appearance;
} h3_appearance_kept[MAXIMUM_NUMBER_OF_LOCAL_PLAYERS];
static volatile long h3_appearance_kept_lock;

static void h3_appearance_kept_forget(void)
{
	int k;

	while (__sync_lock_test_and_set(&h3_appearance_kept_lock, 1))
		;
	for (k = 0; k < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS; k++)
		h3_appearance_kept[k].valid = FALSE;
	__sync_lock_release(&h3_appearance_kept_lock);
}

/* (tests) the appearance asked for a local player: HALO_H3_APPEARANCE_<its
number from 1>, else everyone's, HALO_H3_APPEARANCE; NULL none */
static char const *h3_appearance_test_text(short local_player_index)
{
	char name[32];
	char const *test;

	snprintf(name, sizeof(name), "HALO_H3_APPEARANCE_%d", (int)local_player_index + 1);
	test = getenv(name);
	return test ? test : getenv("HALO_H3_APPEARANCE");
}

void h3_appearance_local(short local_player_index, struct h3_appearance *appearance)
{
	/* (asked for every frame: the tests' text is read from the environment
	once for each of the four local players, and again when the settings
	change) */
	static unsigned long seen[4];
	static char const *kept[4];
	unsigned long now = halo_settings_generation;
	char const *test;
	boolean keep = local_player_index >= 0 && local_player_index < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS;
	boolean in_game = game_in_progress();
	long active_profile_index = player_ui_get_active_player_profile_index(local_player_index);
	time_t read_at = time(NULL);

	if (keep)
	{
		boolean kept_now;

		/* (the tick's thread and the frame's both ask) */
		while (__sync_lock_test_and_set(&h3_appearance_kept_lock, 1))
			;
		kept_now = h3_appearance_kept[local_player_index].valid && h3_appearance_kept[local_player_index].in_game == in_game &&
			h3_appearance_kept[local_player_index].active_profile_index == active_profile_index &&
			(in_game || (read_at >= h3_appearance_kept[local_player_index].read_at &&
				read_at - h3_appearance_kept[local_player_index].read_at < 2));
		if (kept_now)
			*appearance = h3_appearance_kept[local_player_index].appearance;
		__sync_lock_release(&h3_appearance_kept_lock);
		if (kept_now)
			return;
	}
	if (local_player_index == 0)
		h3_appearance_test_profile();
	h3_appearance_profile_get(local_player_index == 0 ? player_models_first_profile() : active_profile_index, appearance);
	if (local_player_index < 0 || local_player_index >= 4)
		test = h3_appearance_test_text(local_player_index);
	else
	{
		if (seen[local_player_index] != now)
		{
			kept[local_player_index] = h3_appearance_test_text(local_player_index);
			seen[local_player_index] = now;
		}
		test = kept[local_player_index];
	}
	if (test)
		h3_appearance_parse(test, appearance);
	/* (a piece its player can't prove worn as base: h3_armor.c - offline and on system link too, where only a signed
	proof of its own opens one) */
#ifdef HALO_IDENTITY_TEST_KEY
	/* (a test's build alone: HALO_H3_ARMOR_TEST_UNGATED=1 sends the look as asked, a changed copy's, for its host to
	put back) */
	if (!getenv("HALO_H3_ARMOR_TEST_UNGATED"))
#endif
	h3_armor_gate(appearance, h3_armor_proofs_local(local_player_index), "a local player");
	if (keep)
	{
		while (__sync_lock_test_and_set(&h3_appearance_kept_lock, 1))
			;
		h3_appearance_kept[local_player_index].appearance = *appearance;
		h3_appearance_kept[local_player_index].in_game = in_game;
		h3_appearance_kept[local_player_index].active_profile_index = active_profile_index;
		h3_appearance_kept[local_player_index].read_at = read_at;
		h3_appearance_kept[local_player_index].valid = TRUE;
		__sync_lock_release(&h3_appearance_kept_lock);
	}
}

static struct h3_appearance const *h3_appearance_table_get(int machine, int controller)
{
	if (machine < 0 || machine >= EMBLEM_NET_MACHINES || controller < 0 || controller >= EMBLEM_NET_PLAYERS ||
		!h3_appearance_net.entries[machine][controller].known)
	{
		return NULL;
	}
	return &h3_appearance_net.entries[machine][controller].appearance;
}

/* a bot's own look (Halo 3 has no bots, so the rule is this engine's): its armour colours and its emblem's three
colours from the level's profile colours (its globals' list), stepped by the bot's player number so bots differ from each
other and from a new profile's green; its emblem's icon and background the next ones along. Every machine works it out
the same way from the same level and player. No profile colours read: a new profile's look */
static void h3_appearance_bot(long player_index, struct h3_appearance *appearance)
{
	unsigned long palette[H3_EMBLEM_PALETTE];
	long count = h3_emblem_level_palette(palette, H3_EMBLEM_PALETTE);
	long number = DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index);
	long picked[H3_APPEARANCE_COLORS];
	int k;

	h3_appearance_default(appearance);
	if (count <= 1)
		return;
	/* (steps of 7 through the list - none of its sizes a multiple of 7 -, the three colours a third of it apart) */
	for (k = 0; k < H3_APPEARANCE_COLORS; k++)
	{
		picked[k] = (1 + 7 * number + k * (count / 3)) % count;
		appearance->colors[k][0] = (uint8_t)(palette[picked[k]] >> 16);
		appearance->colors[k][1] = (uint8_t)(palette[picked[k]] >> 8);
		appearance->colors[k][2] = (uint8_t)palette[picked[k]];
	}
	appearance->emblem[0] = (uint8_t)(1 + number % 32);
	appearance->emblem[1] = (uint8_t)(1 + number % 23);
	appearance->emblem[2] = 0;
	appearance->emblem[3] = (uint8_t)picked[1];
	appearance->emblem[4] = (uint8_t)picked[2];
	appearance->emblem[5] = (uint8_t)picked[0];
}

boolean h3_appearance_player(long player_index, struct h3_appearance *appearance)
{
	struct player_datum *player = player_index != NONE ? player_get(player_index) : NULL;
	struct h3_appearance const *known;

	h3_appearance_default(appearance);
	if (!player)
		return FALSE;
	/* (a film played back: the appearances it recorded, h3_film.c) */
	if (h3_film_appearance(player_index, appearance))
		return TRUE;
	/* (the multiplayer bots: this machine's own, or a host's as a joiner's Delta link tells it) */
	if (player->local_player_index == NONE && delta_peer_game_machine_is_bot((int)player->network_player_data.machine_index))
	{
		h3_appearance_bot(player_index, appearance);
		/* (tests: every bot's) */
		if (getenv("HALO_H3_BOT_APPEARANCE"))
			h3_appearance_parse(getenv("HALO_H3_BOT_APPEARANCE"), appearance);
		return TRUE;
	}
	known = h3_appearance_table_get(player->network_player_data.machine_index, player->network_player_data.controller_index);
	/* (a joiner's own players: as its host has them, once it has told them, so a piece the host put back is base on
	this machine too; till then, and on the host or offline, its own look, checked by its own proofs) */
	if (player->local_player_index != NONE && !(game_connection() == _game_connection_network_client && known))
	{
		h3_appearance_local(player->local_player_index, appearance);
		return TRUE;
	}
	if (known)
		*appearance = *known;
	return known != NULL;
}

/* ---------- the game */

long h3_appearance_unit(long player_index, long unit_definition_index)
{
	struct h3_appearance appearance;
	long elite;

	if (halo2_mode_game() != 3 || player_index == NONE || unit_definition_index == NONE)
		return unit_definition_index;
	/* (the host decides: a network game's units are the server's) */
	if (game_connection() != _game_connection_local && game_connection() != _game_connection_network_server)
		return unit_definition_index;
	/* (a mission's co-op: the second player the Arbiter, the third and fourth the Elite, where the level made their
	bodies - h3_characters.c) */
	{
		boolean h3_coop_active(void);
		short h3_coop_player_slot(long player_index);
		short slot = h3_coop_active() ? h3_coop_player_slot(player_index) : NONE;
		long body = slot >= 1 ? tag_loaded('bipd', slot == 1 ? "h3\\characters\\coop_dervish" : "h3\\characters\\coop_elite_sp") : NONE;

		if (body != NONE)
		{
			platform_log("h3 coop: player %d spawns as the %s", (int)slot, slot == 1 ? "Arbiter" : "Elite");
			return body;
		}
	}
	elite = tag_loaded('bipd', H3_APPEARANCE_ELITE_BIPED);
	if (elite == NONE || unit_definition_index != tag_loaded('bipd', H3_APPEARANCE_KIT_BIPED))
		return unit_definition_index;
	h3_appearance_player(player_index, &appearance);
	if (h3_appearance_log())
		platform_log("h3 appearance: player %ld spawns as the %s", (long)DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index),
			appearance.model ? "Elite" : "Spartan");
	return appearance.model ? elite : unit_definition_index;
}

/* whether a definition is a player's biped with a model h3_players.inc made (its first region the body's, then the
armour's) - not the kit's own cyborg; asked each draw (h3_object_light.c), so the last answers are kept for the map */
boolean h3_appearance_player_model(long definition_index)
{
	extern unsigned long halo_map_generation;
	static unsigned long generation;
	static long known[2] = { NONE, NONE };
	static boolean made[2];
	struct object_definition const *definition;
	struct model const *model;
	int slot;

	if (definition_index == NONE || halo2_mode_game() != 3)
		return FALSE;
	if (generation != halo_map_generation)
	{
		generation = halo_map_generation;
		known[0] = tag_loaded('bipd', H3_APPEARANCE_KIT_BIPED);
		known[1] = tag_loaded('bipd', H3_APPEARANCE_ELITE_BIPED);
		for (slot = 0; slot < 2; slot++)
		{
			made[slot] = FALSE;
			if (known[slot] == NONE || !(definition = object_definition_get(known[slot])) || definition->object.model.index == NONE ||
				!(model = model_definition_get(definition->object.model.index)))
			{
				continue;
			}
			made[slot] = model->regions.count >= 2 && !strcmp(TAG_BLOCK_GET_ELEMENT(&model->regions, 0, struct model_region)->name, "body");
		}
	}
	return (definition_index == known[0] && made[0]) || (definition_index == known[1] && made[1]);
}

/* the kit's and the Elite's bipeds on this map (NONE: not on it), found by name once a map: tag_loaded walks every
tag's name, and these are asked for with each held weapon each tick and with each frame */
static long h3_appearance_biped(int which)
{
	extern unsigned long halo_map_generation;
	static unsigned long generation;
	static long known[2] = { NONE, NONE };

	if (generation != halo_map_generation)
	{
		known[0] = tag_loaded('bipd', H3_APPEARANCE_KIT_BIPED);
		known[1] = tag_loaded('bipd', H3_APPEARANCE_ELITE_BIPED);
		generation = halo_map_generation;
	}
	return known[which];
}

/* (first_person_weapons.c, h2_dual_fp.c) a held weapon's definition as its holder sees it in first person: an Elite's
copy names the weapon's second first-person set, his own arms and the graph made for them (h3_weapons.c). The copies go
round, more of them than a frame's weapons */
struct weapon_definition *h3_first_person_definition(struct weapon_datum const *weapon)
{
	enum { COPIES = 16 };
	static struct weapon_definition copies[COPIES];
	static int next;
	struct weapon_definition *definition = weapon_definition_get(weapon->definition_index), *copy;
	struct object_datum const *holder;
	long model, animations;

	if (halo2_mode_game() != 3)
		return definition;
	model = definition->weapon.port_elite_first_person_model;
	animations = definition->weapon.port_elite_first_person_animations;
	if (!model || model == NONE || !animations || animations == NONE || weapon->object.parent_object_index == NONE ||
		!(holder = object_try_and_get(weapon->object.parent_object_index)) || holder->object.type != _object_type_biped ||
		holder->definition_index != h3_appearance_biped(1))
	{
		return definition;
	}
	copy = &copies[next];
	next = (next + 1) % COPIES;
	*copy = *definition;
	copy->weapon.interface_definition.first_person_model.index = model;
	copy->weapon.interface_definition.first_person_animations.index = animations;
	return copy;
}

/* a region of a made model (h3_players.inc: named as the map's model names it): the part of the appearance it wears,
NONE none */
static int h3_appearance_region_part(char const *name)
{
	if (strstr(name, "helmet") || !strcmp(name, "head"))
		return 0;
	if (strstr(name, "shoulder"))
		return strstr(name, "left") || !strncmp(name, "l_", 2) ? 1 : 2;
	if (strstr(name, "chest"))
		return 3;
	return NONE;
}

/* whether a model's permutation is the armour named: MCC's files name theirs "mp_cqb" where the Xbox 360's say
"cqb" (and the menus keep the name without "mp_"), so either side's "mp_" is let go of */
static boolean h3_appearance_armor_same(char const *permutation, char const *wanted)
{
	if (!strncmp(permutation, "mp_", 3))
		permutation += 3;
	if (!strncmp(wanted, "mp_", 3))
		wanted += 3;
	return !strcmp(permutation, wanted);
}

void h3_appearance_update(void)
{
	struct data_iterator iterator;
	struct player_datum *player;
	long kit, elite;

	if (halo2_mode_game() != 3 || !player_data || !game_in_progress())
		return;
	kit = h3_appearance_biped(0);
	elite = h3_appearance_biped(1);
	if (kit == NONE)
		return;
	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		struct h3_appearance appearance;
		struct object_datum *object;
		struct object_definition const *definition;
		struct model const *model;
		long r, p;
		int k;

		if (player->unit_index == NONE || !(object = object_try_and_get_and_verify_type(player->unit_index, _object_mask_unit)) ||
			(object->definition_index != kit && object->definition_index != elite))
		{
			continue;
		}
		if (!h3_appearance_player_model(object->definition_index))
			continue;
		definition = object_definition_get(object->definition_index);
		model = model_definition_get(definition->object.model.index);
		h3_appearance_player(iterator.datum_index, &appearance);
		for (r = 1; r < model->regions.count && r < MAXIMUM_REGIONS_PER_OBJECT; r++)
		{
			struct model_region const *region = TAG_BLOCK_GET_ELEMENT(&model->regions, r, struct model_region);
			int part = h3_appearance_region_part(region->name);
			byte wanted = 0;

			for (p = 1; part != NONE && p < region->permutations.count; p++)
			{
				if (h3_appearance_armor_same(TAG_BLOCK_GET_ELEMENT(&region->permutations, p, struct model_region_permutation)->name, appearance.armor[part]))
					wanted = (byte)p;
			}
			/* (a part this map has no permutation of - MCC's armour on the Xbox 360's files, say -: its base) */
			if (part != NONE && !wanted && strcmp(appearance.armor[part], "base") && h3_appearance_log())
			{
				static unsigned long told[16];
				long slot = DATUM_INDEX_TO_ABSOLUTE_INDEX(iterator.datum_index) & 15;

				if (r < 32 && !(told[slot] >> r & 1))
				{
					told[slot] |= 1UL << r;
					char names[400];
					size_t used = 0;
					long q;

					names[0] = 0;
					for (q = 0; q < region->permutations.count && used + 40 < sizeof(names); q++)
						used += (size_t)snprintf(names + used, sizeof(names) - used, " %s",
							TAG_BLOCK_GET_ELEMENT(&region->permutations, q, struct model_region_permutation)->name);
					platform_log("h3 appearance: player %ld's %s: no %s in this map, its base (it has%s)", slot, region->name,
						appearance.armor[part], names);
				}
			}
			if (object->object.region_permutations[r] != wanted)
			{
				object->object.region_permutations[r] = wanted;
				if (h3_appearance_log())
					platform_log("h3 appearance: player %ld's %s: %s", (long)DATUM_INDEX_TO_ABSOLUTE_INDEX(iterator.datum_index), region->name,
						TAG_BLOCK_GET_ELEMENT(&region->permutations, wanted, struct model_region_permutation)->name);
			}
		}
		/* (the change colour materials' primary and secondary: the unit's C and D, as the older model pass and the
		per-pixel program's player mode take them - h3_obj8.inc, h3_object_light.c -, the third its B; a team's colour its
		primary) */
		{
			static int const slots[H3_APPEARANCE_COLORS] = { 2, 3, 1 };

			for (k = 0; k < H3_APPEARANCE_COLORS; k++)
			{
				uint8_t const *c = appearance.colors[k];
				real_rgb_color color;

				if (k == 0 && game_engine_has_teams() && player->team_index >= 0 && player->team_index < H3_APPEARANCE_TEAMS)
					c = h3_appearance_team_colors[player->team_index];
				color.red = (real)c[0] / 255.0f;
				color.green = (real)c[1] / 255.0f;
				color.blue = (real)c[2] / 255.0f;
				if (k == 0 && h3_appearance_log() && (object->object.base_change_colors[2].red != color.red ||
					object->object.base_change_colors[2].green != color.green || object->object.base_change_colors[2].blue != color.blue))
				{
					platform_log("h3 appearance: player %ld (local %d)'s armour %02X%02X%02X / %02X%02X%02X, the %s",
						(long)DATUM_INDEX_TO_ABSOLUTE_INDEX(iterator.datum_index), (int)player->local_player_index, c[0], c[1], c[2],
						appearance.colors[1][0], appearance.colors[1][1], appearance.colors[1][2],
						object->definition_index == elite ? "Elite" : "Spartan");
				}
				object->object.base_change_colors[slots[k]] = object->object.outgoing_change_colors[slots[k]] = color;
			}
		}
	}
}

/* ---------- the network */

/* (a new game: everything told again. What the lobby knew of the machines still in the game stays: the host picks each
player's model at its first spawn, before a joiner's first word in the game) */
static void h3_appearance_net_keep_present(void)
{
	struct network_game *game = network_game_get_game();
	int machine;
	short k;

	if (!game)
	{
		memset(h3_appearance_net.entries, 0, sizeof(h3_appearance_net.entries));
		h3_appearance_net.serial = 0;
		return;
	}
	for (machine = 0; machine < EMBLEM_NET_MACHINES; machine++)
	{
		for (k = 0; k < game->player_count && game->players[k].machine_index != machine; k++)
			;
		if (k >= game->player_count)
			memset(h3_appearance_net.entries[machine], 0, sizeof(h3_appearance_net.entries[machine]));
	}
}

static void h3_appearance_net_game_check(void)
{
	extern unsigned long halo_map_generation;

	if (h3_appearance_net.game != (long)halo_map_generation)
	{
		h3_appearance_net.game = (long)halo_map_generation;
		h3_appearance_net_keep_present();
		h3_appearance_net.sent_serial = 0;
		memset(h3_appearance_net.own_known, 0, sizeof(h3_appearance_net.own_known));
		h3_appearance_net.told_at = 0;
	}
}

static boolean h3_appearance_net_wanted(void)
{
	return halo2_mode_game() == 3 && !network_wire_crossplay() && game_in_progress();
}

/* FALSE when it is what the table has */
static boolean h3_appearance_table_set(int machine, int controller, struct h3_appearance const *appearance)
{
	struct h3_appearance_table_entry *entry;

	if (machine < 0 || machine >= EMBLEM_NET_MACHINES || controller < 0 || controller >= EMBLEM_NET_PLAYERS)
		return FALSE;
	entry = &h3_appearance_net.entries[machine][controller];
	if (entry->known && !memcmp(&entry->appearance, appearance, sizeof(*appearance)))
		return FALSE;
	entry->known = 1;
	entry->appearance = *appearance;
	entry->serial = ++h3_appearance_net.serial;
	return TRUE;
}

static void h3_appearance_net_encode(struct h3_appearance_net_entry *entry, int machine, int controller, struct h3_appearance const *appearance)
{
	memset(entry, 0, sizeof(*entry));
	entry->version = H3_APPEARANCE_VERSION;
	entry->machine = (uint8_t)machine;
	entry->controller = (uint8_t)controller;
	entry->present = 1;
	entry->appearance = *appearance;
}

static boolean h3_appearance_net_decode(struct h3_appearance_net_entry const *entry, int *machine, int *controller,
	struct h3_appearance *appearance)
{
	if (entry->version != H3_APPEARANCE_VERSION || entry->machine >= EMBLEM_NET_MACHINES || entry->controller >= EMBLEM_NET_PLAYERS ||
		entry->present != 1 || entry->reserved || !h3_appearance_valid(&entry->appearance))
	{
		return FALSE;
	}
	*machine = entry->machine;
	*controller = entry->controller;
	*appearance = entry->appearance;
	return TRUE;
}

unsigned short h3_appearance_net_entry_size(void)
{
	return (unsigned short)sizeof(struct h3_appearance_net_entry);
}

static void h3_appearance_net_send(struct h3_appearance_net_message *message, short count, short destination, long machine_index)
{
	word size = (word)(sizeof(message->header) + (size_t)count * sizeof(struct h3_appearance_net_entry));

	if (count <= 0)
		return;
	if (machine_index != NONE)
		distributed_send_to_machine_reliably(machine_index, message, _distributed_message_h3_appearance, count, size);
	else
		distributed_send(message, _distributed_message_h3_appearance, count, size, destination);
}

/* (the host) entries of the table newer than since, to its joiners or one of them */
static void h3_appearance_net_send_table(uint32_t since, long machine_index)
{
	struct h3_appearance_net_message message;
	short count = 0;
	int machine, controller;

	for (machine = 0; machine < EMBLEM_NET_MACHINES; machine++)
	{
		for (controller = 0; controller < EMBLEM_NET_PLAYERS; controller++)
		{
			struct h3_appearance_table_entry const *entry = &h3_appearance_net.entries[machine][controller];

			if (!entry->known || entry->serial <= since)
				continue;
			h3_appearance_net_encode(&message.entries[count++], machine, controller, &entry->appearance);
			if (count == H3_APPEARANCE_ENTRIES_PER_MESSAGE)
			{
				h3_appearance_net_send(&message, count, _distributed_to_clients_reliably, machine_index);
				count = 0;
			}
		}
	}
	h3_appearance_net_send(&message, count, _distributed_to_clients_reliably, machine_index);
}

void h3_appearance_net_host_tick(void)
{
	struct data_iterator iterator;
	struct player_datum *player;

	h3_appearance_net_game_check();
	if (!h3_appearance_net_wanted())
		return;
	/* (its own players, as this machine draws them) */
	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		struct h3_appearance appearance;
		int machine = player->network_player_data.machine_index, controller = player->network_player_data.controller_index;

		if (player->local_player_index == NONE)
			continue;
		h3_appearance_local(player->local_player_index, &appearance);
		if (h3_appearance_table_set(machine, controller, &appearance) && h3_appearance_log())
			platform_log("h3 appearance net: the host's machine %d player %d: %s, armor %s %s %s %s", machine, controller,
				appearance.model ? "elite" : "spartan", appearance.armor[0], appearance.armor[1], appearance.armor[2], appearance.armor[3]);
	}
	if (h3_appearance_net.serial != h3_appearance_net.sent_serial)
	{
		h3_appearance_net_send_table(h3_appearance_net.sent_serial, NONE);
		h3_appearance_net.sent_serial = h3_appearance_net.serial;
	}
}

void h3_appearance_net_send_all(long machine_index)
{
	h3_appearance_net_game_check();
	if (!h3_appearance_net_wanted() || machine_index == NONE)
		return;
	h3_appearance_net_send_table(0, machine_index);
}

void h3_appearance_net_client_tick(void)
{
	struct h3_appearance_net_message message;
	struct data_iterator iterator;
	struct player_datum *player;
	unsigned long now = system_milliseconds();
	boolean changed = FALSE;
	short count = 0;

	h3_appearance_net_game_check();
	if (!h3_appearance_net_wanted())
		return;
	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		struct h3_appearance appearance;
		int controller = player->network_player_data.controller_index;

		if (player->local_player_index == NONE || controller < 0 || controller >= EMBLEM_NET_PLAYERS)
			continue;
		h3_appearance_local(player->local_player_index, &appearance);
		if (!h3_appearance_net.own_known[controller] || memcmp(&h3_appearance_net.own[controller], &appearance, sizeof(appearance)))
			changed = TRUE;
		h3_appearance_net.own[controller] = appearance;
		h3_appearance_net.own_known[controller] = TRUE;
		/* (its machine the host's to fill: the host takes it from the connection) */
		h3_appearance_net_encode(&message.entries[count++], 0, controller, &appearance);
		if (count == H3_APPEARANCE_ENTRIES_PER_MESSAGE)
			break;
	}
	if (!count || (!changed && h3_appearance_net.told_at && now - h3_appearance_net.told_at < H3_APPEARANCE_RESEND_MS))
		return;
	h3_appearance_net.told_at = now;
	h3_appearance_net_send(&message, count, _distributed_to_host_reliably, NONE);
	if (changed && h3_appearance_log())
		platform_log("h3 appearance net: %d of this machine's players' appearances told the host", (int)count);
}

void h3_appearance_net_handle(void const *entries, short count, long machine_index)
{
	struct h3_appearance_net_entry const *entry = (struct h3_appearance_net_entry const *)entries;
	boolean host = global_network_game_server_get() != NULL;
	short index;

	h3_appearance_net_game_check();
	if (network_wire_crossplay() || halo2_mode_game() != 3)
		return;
	for (index = 0; index < count; index++)
	{
		struct h3_appearance appearance;
		int machine, controller;

		if (!h3_appearance_net_decode(&entry[index], &machine, &controller, &appearance))
			continue;
		if (machine_index != NONE)
		{
			/* (a joiner's own players: its machine as this host has it, at its rate) */
			if (!host || machine_index < 0 || machine_index >= EMBLEM_NET_MACHINES ||
				!emblem_net_rate_take(&h3_appearance_net.rates[machine_index], (uint32_t)system_milliseconds()))
			{
				continue;
			}
			machine = (int)machine_index;
			/* (the host's word: a piece its player can't prove is base, so a changed copy's reaches no one -
			h3_armor.c) */
			{
				char who[48];

				snprintf(who, sizeof(who), "machine %d player %d", machine, controller);
				h3_armor_gate(&appearance, h3_armor_proofs_player(machine, (short)controller), who);
			}
		}
		else if (host)
			continue;
		if (h3_appearance_table_set(machine, controller, &appearance) && h3_appearance_log())
		{
			platform_log("h3 appearance net: %s machine %d player %d: %s, armor %s %s %s %s, colors %02X%02X%02X %02X%02X%02X %02X%02X%02X",
				machine_index != NONE ? "from" : "the host says", machine, controller, appearance.model ? "elite" : "spartan",
				appearance.armor[0], appearance.armor[1], appearance.armor[2], appearance.armor[3], appearance.colors[0][0],
				appearance.colors[0][1], appearance.colors[0][2], appearance.colors[1][0], appearance.colors[1][1], appearance.colors[1][2],
				appearance.colors[2][0], appearance.colors[2][1], appearance.colors[2][2]);
		}
	}
}

/* ---------- the lobby

The distributed netcode runs only in a game, so a joiner's appearance reached
the host only once it had loaded the level, after the host had spawned its
players: the first spawn was the default Spartan. A joiner tells its own in
the lobby too, on its connection stream (h2_emblem_net.c's lobby messages, the
same way); the host's table then has it at the first spawn. Every machine is
told the whole table as the game begins. */

boolean network_distributed_client_send_reliably(void *message, word size);
int network_distributed_share_widen(boolean hosting, void const *message, int size, void *out, int room);
int network_distributed_share_narrow(boolean hosting, void const *message, int size, void *out, int room);

/* (halo2_mode.c, each frame of the menus) */
void h3_appearance_net_lobby_tick(void)
{
	static unsigned long told_at;
	static short told_count;
	struct network_game *game = network_game_get_game();
	struct network_game_client *client = global_network_game_client_get();
	struct h3_appearance_net_message message;
	byte wide[sizeof(message) + 64];
	unsigned long now = system_milliseconds();
	boolean playing[EMBLEM_NET_PLAYERS], changed = FALSE;
	short own, k, count = 0, players = 0;
	word size, header = 0;
	int wide_size;

	/* (a joiner whose client is in the lobby: the level may be loaded, the game not begun) */
	if (halo2_mode_game() != 3 || network_wire_crossplay() || !game || !client || global_network_game_server_get() ||
		network_game_client_get_state(client, NULL) != H3_APPEARANCE_CLIENT_PREGAME ||
		(own = network_game_client_get_machine_index(client)) < 0)
	{
		/* (the next lobby is told at once) */
		told_at = 0;
		return;
	}
	h3_appearance_net_game_check();
	/* (its players, and those it is about to ask for: a joiner of a game in progress loads its level as soon as the host
	takes its player, before a frame that finds it listed) */
	for (k = 0; k < EMBLEM_NET_PLAYERS; k++)
		playing[k] = k == 0 || player_ui_get_active_player_profile_index(k) != NONE;
	for (k = 0; k < game->player_count; k++)
	{
		struct network_player const *player = &game->players[k];

		if (player->machine_index == own && player->controller_index >= 0 && player->controller_index < EMBLEM_NET_PLAYERS)
			playing[player->controller_index] = TRUE;
	}
	for (k = 0; k < EMBLEM_NET_PLAYERS && count < H3_APPEARANCE_ENTRIES_PER_MESSAGE; k++)
	{
		struct h3_appearance appearance;

		if (!playing[k])
			continue;
		players++;
		h3_appearance_local(k, &appearance);
		if (!h3_appearance_valid(&appearance))
			continue;
		if (!h3_appearance_net.own_known[k] || memcmp(&h3_appearance_net.own[k], &appearance, sizeof(appearance)))
			changed = TRUE;
		h3_appearance_net.own[k] = appearance;
		h3_appearance_net.own_known[k] = TRUE;
		h3_appearance_net_encode(&message.entries[count++], 0, k, &appearance);
	}
	if (!count || (told_at && !changed && players == told_count && now - told_at < H3_APPEARANCE_LOBBY_RESEND_MS))
		return;
	size = (word)(sizeof(message.header) + (size_t)count * sizeof(struct h3_appearance_net_entry));
	build_message_header(&header, size, 2, 0);
	memcpy(&message.header.header, &header, sizeof(header));
	message.header.type = H3_APPEARANCE_LOBBY_KIND;
	message.header.count = (byte)count;
	message.header.game_time = 0;
	wide_size = network_distributed_share_widen(FALSE, &message, (int)size, wide, (int)sizeof(wide));
	if (!wide_size)
		return;
	if (h3_appearance_log() && (!told_at || changed || players != told_count))
		platform_log("h3 appearance net: %d of this machine's players' appearances told the lobby's host", (int)count);
	told_at = now;
	told_count = players;
	network_distributed_client_send_reliably(wide, (word)wide_size);
}

/* (h2_emblem_net.c's h2_emblem_net_lobby_message: a machine's stream message, machine_index NONE on a joiner) TRUE if
it was a joiner's lobby appearances (taken or dropped) */
boolean h3_appearance_net_lobby_message(long machine_index, void const *message, long size)
{
	byte narrow[sizeof(struct h3_appearance_net_message) + 64];
	struct distributed_message_header const *header;
	int narrow_size;

	if (halo2_mode_game() != 3 || size < (long)sizeof(struct distributed_message_header) || size > (long)sizeof(narrow))
		return FALSE;
	narrow_size = network_distributed_share_narrow(machine_index != NONE, message, (int)size, narrow, (int)sizeof(narrow));
	if (narrow_size < (int)sizeof(struct distributed_message_header))
		return FALSE;
	header = (struct distributed_message_header const *)narrow;
	if (header->type != H3_APPEARANCE_LOBBY_KIND)
		return FALSE;
	if (machine_index != NONE && header->count <= H3_APPEARANCE_ENTRIES_PER_MESSAGE &&
		narrow_size >= (int)(sizeof(*header) + (size_t)header->count * sizeof(struct h3_appearance_net_entry)))
	{
		h3_appearance_net_handle(narrow + sizeof(*header), header->count, machine_index);
	}
	return TRUE;
}
