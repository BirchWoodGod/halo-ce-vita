"""Infection's rules (docs/modes.md, Infection).

Infection is team Slayer with the further options' mode byte 2, as OpenCE's
hosts and clients have it since their version 35. Checked here, from
port/linux/game/network_rules.c, against our own specification of their
rules:

- a player's identity: the hash of their network record's name, machine,
  controller and place in the list, with the specification's examples;
- the state's 1,556 bytes: the specification's example header and entry,
  written and read back, and every state a client must drop whole (a wrong
  size, phase, winner, score, role, identity, reserved byte, game number,
  or an older revision);
- a slot's entry is a player's only with that player's identity;
- the teams' scores, the roles' teams and the clock;
- the host's round: waiting for two living players, the countdown, the
  first zombies (never everyone, never more than the option says), who
  turns on a death and who scores, joins and leaves, and how it ends
  (zombies win with no human left, humans with no zombie left or at the
  time limit, nobody when everyone left or the map has no ball; the last
  human turned beats the clock);
- the option bytes of the built-in, where the mode plays (team Slayer
  alone), its kind byte and name;
- a zombie's blow with its skull at a human riding a vehicle's seat that
  shows strikes the rider, not the vehicle (in the active round alone);
- this build plays it, and who is refused from a host's Infection.

The rules are compiled as the builds with the layer have them
(HALO_GAME_BROWSER). Needs a C compiler; no game assets.
"""

import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent

PROGRAM = r"""
#include "port/linux/include/halo_port_limits.h"
#include "port/linux/game/network_rules.h"

#include <stdio.h>
#include <string.h>

static int failures;

#define CHECK(condition, text) do { if (!(condition)) { printf("FAIL: %s\n", text); failures++; } } while (0)

static unsigned next_choice;
static unsigned choose(void *context, unsigned count) { (void)context; return next_choice++ % count; }

/* a name as a network player record carries it: 12 UTF-16 units, little-endian */
static void name_units(char const *name, uint8_t *units)
{
	int index;

	memset(units, 0, 24);
	for (index = 0; name[index] && index < 12; index++)
		units[index * 2] = (uint8_t)name[index];
}

static uint8_t bytes[NETWORK_RULES_INFECTION_STATE_SIZE + 1];
static struct network_rules_infection_state state, taken;
static struct network_rules_infection_round round_;

/* the specification's example: game 3, revision 17, active since tick 900, slot 0 a zombie with 4 */
static void example(void)
{
	memset(&state, 0, sizeof(state));
	state.game = 3;
	state.revision = 17;
	state.phase = NETWORK_RULES_INFECTION_ACTIVE;
	state.phase_tick = 900;
	state.winner = NETWORK_RULES_INFECTION_NO_WINNER;
	state.entries[0].identity = 0x192369DCu;
	state.entries[0].score = 4;
	state.entries[0].role = NETWORK_RULES_INFECTION_ZOMBIE;
	network_rules_infection_write(&state, bytes);
}

static int reads(size_t size, int32_t game, int first, int32_t last)
{
	return network_rules_infection_read(bytes, size, game, first, last, &taken);
}

static int count_role(int role)
{
	int count = 0, slot;

	for (slot = 0; slot < NETWORK_RULES_INFECTION_SLOTS; slot++)
		count += round_.state.entries[slot].role == role;
	return count;
}

int main(void)
{
	static uint8_t const header[0x14] = { 0x03, 0, 0, 0, 0x11, 0, 0, 0, 0x02, 0, 0, 0, 0x84, 0x03, 0, 0, 0xFF, 0xFF, 0xFF, 0xFF };
	static uint8_t const entry[12] = { 0xDC, 0x69, 0x23, 0x19, 0x04, 0, 0, 0, 0x02, 0, 0, 0 };
	static uint8_t const built_in[16] = { 0x02, 0x00, 0x01, 0x96, 0xC8, 0x05, 0x0A, 0x01, 0x00, 0x01 };
	uint8_t options[NETWORK_RULES_EXTENDED_OPTIONS_SIZE];
	uint8_t units[24], alive[NETWORK_RULES_INFECTION_SLOTS], picked[16];
	int picked_count, hardcore = 0, slot, result;
	long tick;

	/* identities */
	name_units("Milenko", units);
	CHECK(network_rules_infection_identity(units, 0, 0, 0) == 0x192369DCu, "Milenko, 0, 0, 0 is 0x192369DC");
	CHECK(network_rules_infection_identity(units, 1, 0, 1) == 0x570A1B94u, "Milenko, 1, 0, 1 is 0x570A1B94");
	name_units("", units);
	CHECK(network_rules_infection_identity(units, 0, 0, 0) == 0x05537A07u, "an empty name, 0, 0, 0 is 0x05537A07");
	/* (what follows the name's end counts: the record's bytes as they are) */
	name_units("Milenko", units);
	units[20] = 'x';
	CHECK(network_rules_infection_identity(units, 0, 0, 0) != 0x192369DCu, "units after the name's end are hashed too");

	/* the state's bytes */
	CHECK(NETWORK_RULES_INFECTION_STATE_SIZE == 0x614, "the state is 1,556 bytes");
	example();
	CHECK(!memcmp(bytes, header, sizeof(header)), "the example's header");
	CHECK(!memcmp(bytes + 0x14, entry, sizeof(entry)), "the example's first entry");
	CHECK(reads(0x614, 3, 1, 0), "the example is taken");
	CHECK(taken.game == 3 && taken.revision == 17 && taken.phase == 2 && taken.phase_tick == 900 && taken.winner == -1 &&
		taken.entries[0].identity == 0x192369DCu && taken.entries[0].score == 4 && taken.entries[0].role == 2 &&
		taken.entries[1].role == 0, "... as it was written");
	/* what a client drops */
	CHECK(!reads(0x613, 3, 1, 0) && !reads(0x615, 3, 1, 0), "a state a byte short or long is dropped");
	CHECK(!reads(0x614, 4, 1, 0), "a state of another game is dropped");
	CHECK(reads(0x614, 3, 0, 17) && !reads(0x614, 3, 0, 18), "a revision under the last taken is dropped");
	CHECK(reads(0x614, 3, 1, 18), "... but not the first state of a game");
	example(); bytes[0x08] = 4;
	CHECK(!reads(0x614, 3, 1, 0), "phase 4 is dropped");
	example(); bytes[0x10] = 0; bytes[0x11] = 0; bytes[0x12] = 0; bytes[0x13] = 0;
	CHECK(!reads(0x614, 3, 1, 0), "a winner while the round is active is dropped");
	bytes[0x08] = 3;
	CHECK(reads(0x614, 3, 1, 0) && taken.winner == 0, "... a winner of a finished round is taken");
	bytes[0x10] = 2;
	CHECK(!reads(0x614, 3, 1, 0), "winner 2 is dropped");
	example(); bytes[0x14 + 4] = 0x41; bytes[0x14 + 5] = 0x42; bytes[0x14 + 6] = 0x0F;
	CHECK(!reads(0x614, 3, 1, 0), "a score of 1,000,001 is dropped");
	bytes[0x14 + 4] = 0x40;
	CHECK(reads(0x614, 3, 1, 0) && taken.entries[0].score == 1000000, "... 1,000,000 is taken");
	example(); bytes[0x14 + 8] = 3;
	CHECK(!reads(0x614, 3, 1, 0), "role 3 is dropped");
	example(); bytes[0x14 + 12 + 8] = 1;
	CHECK(!reads(0x614, 3, 1, 0), "a human with identity 0 is dropped");
	for (slot = 9; slot < 12; slot++)
	{
		example(); bytes[0x14 + 127 * 12 + slot] = 1;
		CHECK(!reads(0x614, 3, 1, 0), "a reserved byte not 0 is dropped");
	}
	example(); bytes[0x04 + 3] = 0x80;
	CHECK(!reads(0x614, 3, 1, 0), "a revision below 0 is dropped");
	example(); bytes[0x0C + 3] = 0x80;
	CHECK(!reads(0x614, 3, 1, 0), "a phase tick below 0 is dropped");
	/* (a dropped state leaves the last taken as it was) */
	example(); reads(0x614, 3, 1, 0); bytes[0x08] = 4; reads(0x614, 3, 1, 0);
	CHECK(taken.phase == 2, "a dropped state changes nothing");

	/* whose entry */
	example();
	CHECK(network_rules_infection_entry_of(&state, 0, 0x192369DCu) == &state.entries[0], "a slot's entry with the player's identity is theirs");
	CHECK(network_rules_infection_entry_of(&state, 0, 0x570A1B94u) == NULL, "... with another's is not");
	CHECK(network_rules_infection_entry_of(&state, 1, 0) == NULL && network_rules_infection_entry_of(&state, 128, 1) == NULL &&
		network_rules_infection_entry_of(&state, -1, 1) == NULL, "an empty slot or none has no entry");

	/* scores, teams and the clock */
	state.entries[1].identity = 5; state.entries[1].role = NETWORK_RULES_INFECTION_HUMAN; state.entries[1].score = 2;
	state.entries[2].identity = 6; state.entries[2].role = NETWORK_RULES_INFECTION_ZOMBIE; state.entries[2].score = 3;
	CHECK(network_rules_infection_team_score(&state, NETWORK_RULES_INFECTION_HUMAN) == 2 &&
		network_rules_infection_team_score(&state, NETWORK_RULES_INFECTION_ZOMBIE) == 7, "a team's score is its role's entries' sum");
	CHECK(network_rules_infection_role_team(NETWORK_RULES_INFECTION_HUMAN) == 0 &&
		network_rules_infection_role_team(NETWORK_RULES_INFECTION_ZOMBIE) == 1 &&
		network_rules_infection_role_team(NETWORK_RULES_INFECTION_NOBODY) == -1, "humans are team 0, zombies team 1");
	CHECK(network_rules_infection_ticks_left(&state, 9000, 900) == 9000 &&
		network_rules_infection_ticks_left(&state, 9000, 1200) == 8700 &&
		network_rules_infection_ticks_left(&state, 9000, 20000) == 0, "the clock runs from the round's becoming active");
	state.phase = NETWORK_RULES_INFECTION_COUNTDOWN;
	CHECK(network_rules_infection_ticks_left(&state, 9000, 1200) == 9000, "... and shows the whole limit before");
	CHECK(network_rules_infection_ticks_left(&state, 0, 1200) == 0, "no limit, no clock");

	/* the round: waiting, the countdown, the first zombies */
	memset(alive, 0, sizeof(alive));
	network_rules_infection_round_new(&round_, 7, 2, 10, 9000, 30, 0);
	CHECK(round_.state.game == 7 && round_.state.phase == NETWORK_RULES_INFECTION_WAITING &&
		round_.state.winner == NETWORK_RULES_INFECTION_NO_WINNER && round_.state.revision == 0, "a new round waits");
	for (slot = 0; slot < 5; slot++)
		network_rules_infection_round_joined(&round_, slot, 100u + (unsigned)slot);
	CHECK(count_role(NETWORK_RULES_INFECTION_HUMAN) == 5 && round_.state.revision == 5, "who joins before the round is a human, and each join is a revision");
	alive[0] = 1;
	CHECK(network_rules_infection_round_tick(&round_, 10, alive, 1, choose, NULL, picked, &picked_count) ==
		NETWORK_RULES_INFECTION_NOTHING && round_.state.phase == NETWORK_RULES_INFECTION_WAITING, "one living player: waiting");
	for (slot = 0; slot < 5; slot++)
		alive[slot] = 1;
	CHECK(network_rules_infection_round_tick(&round_, 20, alive, 1, choose, NULL, picked, &picked_count) ==
		NETWORK_RULES_INFECTION_COUNTING && round_.state.phase == NETWORK_RULES_INFECTION_COUNTDOWN &&
		round_.state.phase_tick == 20, "two living players: the countdown");
	CHECK(network_rules_infection_round_tick(&round_, 319, alive, 1, choose, NULL, picked, &picked_count) ==
		NETWORK_RULES_INFECTION_NOTHING, "the countdown takes its seconds");
	next_choice = 3;
	CHECK(network_rules_infection_round_tick(&round_, 320, alive, 1, choose, NULL, picked, &picked_count) ==
		NETWORK_RULES_INFECTION_PICKED && picked_count == 2 && round_.state.phase == NETWORK_RULES_INFECTION_ACTIVE &&
		round_.state.phase_tick == 320, "then the first zombies are picked and the round is active");
	CHECK(picked[0] != picked[1] && round_.state.entries[picked[0]].role == NETWORK_RULES_INFECTION_ZOMBIE &&
		round_.state.entries[picked[1]].role == NETWORK_RULES_INFECTION_ZOMBIE &&
		count_role(NETWORK_RULES_INFECTION_ZOMBIE) == 2 && count_role(NETWORK_RULES_INFECTION_HUMAN) == 3,
		"... as many as the option says, each once");

	/* deaths */
	{
		int zombie = picked[0], other_zombie = picked[1], human = -1, other_human = -1, third = -1;
		int32_t revision;

		for (slot = 0; slot < 5; slot++)
		{
			if (round_.state.entries[slot].role != NETWORK_RULES_INFECTION_HUMAN)
				continue;
			if (human < 0) human = slot; else if (other_human < 0) other_human = slot; else third = slot;
		}
		revision = round_.state.revision;
		CHECK(!network_rules_infection_round_killed(&round_, human, other_human) &&
			round_.state.entries[human].role == NETWORK_RULES_INFECTION_HUMAN &&
			round_.state.entries[other_human].score == 0 && round_.state.revision == revision,
			"a human killed by a human stays one, and nobody scores");
		CHECK(!network_rules_infection_round_killed(&round_, zombie, human) && round_.state.entries[human].score == 1 &&
			round_.state.entries[zombie].role == NETWORK_RULES_INFECTION_ZOMBIE && round_.state.revision > revision,
			"a human's kill of a zombie scores 1, and the zombie stays one");
		CHECK(!network_rules_infection_round_killed(&round_, zombie, other_zombie) && round_.state.entries[other_zombie].score == 0,
			"a zombie's kill of a zombie scores nothing");
		CHECK(network_rules_infection_round_killed(&round_, human, zombie) && round_.state.entries[zombie].score == 1 &&
			round_.state.entries[human].role == NETWORK_RULES_INFECTION_ZOMBIE && round_.state.entries[human].score == 1,
			"a human killed by a zombie turns (keeping their score), and the zombie scores 1");
		CHECK(network_rules_infection_round_killed(&round_, other_human, other_human) &&
			round_.state.entries[other_human].role == NETWORK_RULES_INFECTION_ZOMBIE, "a human who kills themselves turns");
		CHECK(network_rules_infection_round_tick(&round_, 400, alive, 1, choose, NULL, picked, &picked_count) ==
			NETWORK_RULES_INFECTION_NOTHING, "a human left: the round goes on");
		CHECK(network_rules_infection_round_killed(&round_, third, -1) &&
			round_.state.entries[third].role == NETWORK_RULES_INFECTION_ZOMBIE, "a human the world kills turns");
		CHECK(network_rules_infection_round_tick(&round_, 401, alive, 1, choose, NULL, picked, &picked_count) ==
			NETWORK_RULES_INFECTION_OVER && round_.state.phase == NETWORK_RULES_INFECTION_FINISHED &&
			round_.state.winner == 1, "no human left: the zombies win");
		revision = round_.state.revision;
		CHECK(!network_rules_infection_round_killed(&round_, zombie, human) && round_.state.revision == revision,
			"a death after the round changes nothing");
		CHECK(network_rules_infection_round_tick(&round_, 500, alive, 1, choose, NULL, picked, &picked_count) ==
			NETWORK_RULES_INFECTION_NOTHING && round_.state.revision == revision, "a finished round stays finished");
	}

	/* joins and leaves in the round; the humans' wins */
	network_rules_infection_round_new(&round_, 8, 1, 0, 9000, 30, 0);
	for (slot = 0; slot < 3; slot++)
		network_rules_infection_round_joined(&round_, slot, 200u + (unsigned)slot);
	network_rules_infection_round_tick(&round_, 1, alive, 1, choose, NULL, picked, &picked_count);
	next_choice = 0;
	result = network_rules_infection_round_tick(&round_, 2, alive, 1, choose, NULL, picked, &picked_count);
	CHECK(result == NETWORK_RULES_INFECTION_PICKED && picked_count == 1, "a countdown of 0 picks on the next tick");
	network_rules_infection_round_joined(&round_, 9, 300);
	CHECK(round_.state.entries[9].role == NETWORK_RULES_INFECTION_ZOMBIE, "who joins an active round is a zombie");
	network_rules_infection_round_left(&round_, 9);
	CHECK(round_.state.entries[9].role == 0 && round_.state.entries[9].identity == 0, "who leaves has no entry");
	network_rules_infection_round_left(&round_, picked[0]);
	CHECK(network_rules_infection_round_tick(&round_, 3, alive, 1, choose, NULL, picked, &picked_count) ==
		NETWORK_RULES_INFECTION_OVER && round_.state.winner == 0, "no zombie left: the humans win");

	network_rules_infection_round_new(&round_, 9, 16, 0, 9000, 30, 0);
	for (slot = 0; slot < 3; slot++)
		network_rules_infection_round_joined(&round_, slot, 200u + (unsigned)slot);
	network_rules_infection_round_tick(&round_, 1, alive, 1, choose, NULL, picked, &picked_count);
	network_rules_infection_round_tick(&round_, 2, alive, 1, choose, NULL, picked, &picked_count);
	CHECK(picked_count == 2 && count_role(NETWORK_RULES_INFECTION_HUMAN) == 1, "never everyone: one living player stays human");
	CHECK(network_rules_infection_round_tick(&round_, 9001, alive, 1, choose, NULL, picked, &picked_count) ==
		NETWORK_RULES_INFECTION_NOTHING, "a tick before the limit: the round goes on");
	CHECK(network_rules_infection_round_tick(&round_, 9002, alive, 1, choose, NULL, picked, &picked_count) ==
		NETWORK_RULES_INFECTION_OVER && round_.state.winner == 0, "the time limit from the round's becoming active: the humans win");

	/* the last human turned on the limit's tick: the zombies' */
	network_rules_infection_round_new(&round_, 10, 1, 0, 9000, 30, 0);
	for (slot = 0; slot < 2; slot++)
		network_rules_infection_round_joined(&round_, slot, 200u + (unsigned)slot);
	network_rules_infection_round_tick(&round_, 1, alive, 1, choose, NULL, picked, &picked_count);
	network_rules_infection_round_tick(&round_, 2, alive, 1, choose, NULL, picked, &picked_count);
	network_rules_infection_round_killed(&round_, 1 - picked[0], picked[0]);
	CHECK(network_rules_infection_round_tick(&round_, 9002, alive, 1, choose, NULL, picked, &picked_count) ==
		NETWORK_RULES_INFECTION_OVER && round_.state.winner == 1, "the last human turned beats the clock");

	/* everyone left; a map with no ball; a skull that cannot be given */
	network_rules_infection_round_new(&round_, 11, 1, 0, 0, 30, 0);
	for (slot = 0; slot < 2; slot++)
		network_rules_infection_round_joined(&round_, slot, 200u + (unsigned)slot);
	network_rules_infection_round_tick(&round_, 1, alive, 1, choose, NULL, picked, &picked_count);
	network_rules_infection_round_tick(&round_, 2, alive, 1, choose, NULL, picked, &picked_count);
	for (tick = 3; tick < 100000; tick += 9000)
		CHECK(network_rules_infection_round_tick(&round_, tick, alive, 1, choose, NULL, picked, &picked_count) ==
			NETWORK_RULES_INFECTION_NOTHING, "no time limit: the round goes on");
	network_rules_infection_round_left(&round_, 0);
	network_rules_infection_round_left(&round_, 1);
	CHECK(network_rules_infection_round_tick(&round_, 100000, alive, 1, choose, NULL, picked, &picked_count) ==
		NETWORK_RULES_INFECTION_OVER && round_.state.winner == NETWORK_RULES_INFECTION_NO_WINNER, "everyone left: nobody wins");
	network_rules_infection_round_new(&round_, 12, 1, 0, 0, 30, 0);
	for (slot = 0; slot < 2; slot++)
		network_rules_infection_round_joined(&round_, slot, 200u + (unsigned)slot);
	network_rules_infection_round_tick(&round_, 1, alive, 0, choose, NULL, picked, &picked_count);
	CHECK(network_rules_infection_round_tick(&round_, 2, alive, 0, choose, NULL, picked, &picked_count) ==
		NETWORK_RULES_INFECTION_OVER && round_.state.winner == NETWORK_RULES_INFECTION_NO_WINNER && picked_count == 0,
		"a map with no ball: the round ends with no winner");
	network_rules_infection_round_new(&round_, 13, 1, 0, 0, 30, 0);
	network_rules_infection_round_abandon(&round_, 5);
	CHECK(round_.state.phase == NETWORK_RULES_INFECTION_FINISHED && round_.state.winner == NETWORK_RULES_INFECTION_NO_WINNER,
		"a skull that cannot be given: the round ends with no winner");
	/* (the players it counted down for died: waiting again) */
	network_rules_infection_round_new(&round_, 14, 1, 5, 0, 30, 0);
	for (slot = 0; slot < 2; slot++)
		network_rules_infection_round_joined(&round_, slot, 200u + (unsigned)slot);
	network_rules_infection_round_tick(&round_, 1, alive, 1, choose, NULL, picked, &picked_count);
	alive[1] = 0;
	network_rules_infection_round_tick(&round_, 151, alive, 1, choose, NULL, picked, &picked_count);
	CHECK(round_.state.phase == NETWORK_RULES_INFECTION_WAITING && picked_count == 0, "one living player at the countdown's end: waiting again");
	alive[1] = 1;

	/* a zombie's blow at a rider: the rider's, not the vehicle's */
	{
		struct network_rules_infection_blow blow = {NETWORK_RULES_INFECTION_ACTIVE, NETWORK_RULES_INFECTION_ZOMBIE, 1,
			NETWORK_RULES_INFECTION_HUMAN, 1, 1, 0};
		struct network_rules_infection_blow other;

		CHECK(network_rules_infection_blow_strikes_rider(&blow), "a zombie's skull blow strikes a human in a seat");
		other = blow; other.seat_hidden = 1;
		CHECK(!network_rules_infection_blow_strikes_rider(&other), "... not in a hidden seat");
		other = blow; other.striker_holds_skull = 0;
		CHECK(!network_rules_infection_blow_strikes_rider(&other), "... not without its skull");
		other = blow; other.striker_role = NETWORK_RULES_INFECTION_HUMAN;
		CHECK(!network_rules_infection_blow_strikes_rider(&other), "... not a human's blow");
		other = blow; other.rider_role = NETWORK_RULES_INFECTION_ZOMBIE;
		CHECK(!network_rules_infection_blow_strikes_rider(&other), "... not at a zombie");
		other = blow; other.rider_alive = 0;
		CHECK(!network_rules_infection_blow_strikes_rider(&other), "... not at a dead rider");
		other = blow; other.rider_in_vehicle_seat = 0;
		CHECK(!network_rules_infection_blow_strikes_rider(&other), "... not at one in no vehicle's seat");
		other = blow; other.phase = NETWORK_RULES_INFECTION_COUNTDOWN;
		CHECK(!network_rules_infection_blow_strikes_rider(&other), "... not before the round");
		other = blow; other.phase = NETWORK_RULES_INFECTION_FINISHED;
		CHECK(!network_rules_infection_blow_strikes_rider(&other), "... not after it");
	}

	/* the option bytes, and where the mode plays */
	network_rules_mode_options_builtin(NETWORK_RULES_MODE_INFECTION, 0, options);
	CHECK(!memcmp(options, built_in, sizeof(built_in)), "the built-in's option bytes are the specification's");
	CHECK(network_rules_extended_options_mode(options, 1, 1, &hardcore) == NETWORK_RULES_MODE_INFECTION,
		"mode 2 on team Slayer is Infection");
	CHECK(network_rules_extended_options_mode(options, 1, 0, &hardcore) == NETWORK_RULES_MODE_NONE,
		"mode 2 on free for all Slayer plays plain Slayer");
	CHECK(network_rules_modes_needed(options, NETWORK_RULES_ENGINE_SLAYER, 1) == NETWORK_RULES_MODES_INFECTION,
		"an Infection game needs the Infection bit");
	CHECK(network_rules_kind_of(options, NETWORK_RULES_ENGINE_SLAYER, 1) == 2, "its kind byte is 2");
	CHECK(!strcmp(network_rules_kind_name(2, NETWORK_RULES_ENGINE_SLAYER, 0), "INFECTION"), "its name");

	/* this build plays it, and who plays a host's Infection */
	CHECK(NETWORK_RULES_MODES_PLAYED & NETWORK_RULES_MODES_INFECTION, "this build plays Infection");
	CHECK(network_rules_modes_unplayed(NETWORK_RULES_MODES_INFECTION) == NULL, "a client does not leave an Infection game");
	network_rules_mode_options_host(options);
	CHECK(options[NETWORK_RULES_OPTION_MODE] == NETWORK_RULES_MODE_INFECTION, "a host sends its Infection's mode byte");
	CHECK(network_rules_mode_refusal(NETWORK_RULES_MODES_INFECTION, 1, 1, NETWORK_RULES_MODES_PLAYED, 32) ==
		NETWORK_RULES_MODE_PLAYS, "a Delta machine of this build plays, whatever the host announces");
	CHECK(network_rules_mode_refusal(NETWORK_RULES_MODES_INFECTION, 1, 1,
		NETWORK_RULES_MODES_SWAT | NETWORK_RULES_MODES_HARDCORE | NETWORK_RULES_MODES_GUN_GAME, 44) ==
		NETWORK_RULES_MODE_REFUSE_BUILD, "a Delta machine of a build before Infection is refused for its build");
	CHECK(network_rules_mode_refusal(NETWORK_RULES_MODES_INFECTION, 0, 0, 0, 44) == NETWORK_RULES_MODE_PLAYS,
		"a machine without Delta plays on a host announcing 35 or later");
	CHECK(network_rules_mode_refusal(NETWORK_RULES_MODES_INFECTION, 0, 0, 0, 34) == NETWORK_RULES_MODE_REFUSE_VERSION,
		"... and is refused on one announcing less");
	printf("%d failures\n", failures);
	return failures != 0;
}
"""


def test_infection_rules(tmp_path):
    compiler = shutil.which("cc") or shutil.which("clang") or shutil.which("gcc")
    if not compiler:
        pytest.skip("no C compiler")
    source = tmp_path / "infection_rules.c"
    source.write_text(PROGRAM)
    binary = tmp_path / "infection_rules"
    subprocess.run([compiler, "-std=c11", "-Wall", "-DHALO_GAME_BROWSER", "-I", str(ROOT), "-I", str(ROOT / "port/linux/game"), str(source),
                    str(ROOT / "port/linux/game/network_rules.c"), str(ROOT / "source/networking/opence_wire.c"),
                    "-o", str(binary)], check=True)
    result = subprocess.run([str(binary)], capture_output=True, text=True)
    assert result.returncode == 0, result.stdout
