"""The vote every Delta vote runs on (port/linux/src/vote_rules.h): the
lobby's ballot with Revote, matchmaking's veto and the chat votes, each
scenario in tools/tests/vote_rules_test.c, built as C89 and as C99; and its
messages, VOTE_STATE and VOTE_CHOICE (delta_wire.c), written and read back,
with what a host or client drops."""
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
SCENARIOS = [
	"ballot_most_votes_win",
	"ballot_tie_goes_to_the_later_choice",
	"ballot_vote_changed_and_left",
	"ballot_revote",
	"veto_passes_at_the_share",
	"veto_after_the_last_one_plays",
	"kick_passes_and_target_cant_vote",
	"yes_no_fails",
	"clock_wraps",
	"deal_different_and_fresh",
	"settings_clamped",
]


def compiler():
	for name in ("cc", "clang", "gcc"):
		if shutil.which(name):
			return name
	pytest.skip("needs a C compiler")


@pytest.fixture(scope="module", params=["gnu89", "c99"])
def program(request, tmp_path_factory):
	built = tmp_path_factory.mktemp("vote_rules") / f"vote_rules_test_{request.param}"
	subprocess.run([compiler(), f"-std={request.param}", "-Wall", "-Werror", "-I", str(ROOT / "port/linux/src"),
		str(ROOT / "tools/tests/vote_rules_test.c"), "-o", str(built)], check=True)
	return built


@pytest.mark.parametrize("scenario", SCENARIOS)
def test_scenario(program, scenario):
	run = subprocess.run([str(program), scenario], capture_output=True, text=True)
	assert run.returncode == 0 and run.stdout.strip() == "ok", run.stdout


def test_every_scenario_is_listed():
	source = (ROOT / "tools/tests/vote_rules_test.c").read_text()
	named = [line.split('"')[1] for line in source.splitlines() if line.strip().startswith('{ "')]
	assert sorted(named) == sorted(SCENARIOS)


WIRE = r"""
#include "delta_wire.h"
#include <stdio.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { printf("line %d: %s\n", __LINE__, #condition); return 1; } } while (0)

int main(void)
{
	unsigned char data[DELTA_WIRE_MAXIMUM_DATAGRAM];
	unsigned char *payload = data + DELTA_WIRE_HEADER_SIZE;
	struct delta_wire_vote_state state, read;
	struct delta_wire_vote_choice choice, heard;
	int size;

	memset(&state, 0, sizeof(state));
	state.kind = _delta_vote_ballot;
	state.state = _delta_vote_voting;
	state.generation = 7;
	state.seconds_left = 12;
	state.choices = 4;
	state.winner = DELTA_WIRE_VOTE_NONE;
	state.flags = DELTA_WIRE_VOTE_REVOTE_OFFERED;
	state.deals_again = 1;
	state.voters = 5;
	memset(state.mine, DELTA_WIRE_VOTE_NONE, sizeof(state.mine));
	state.mine[1] = 2;
	strcpy(state.entries[0].first, "bloodgulch");
	strcpy(state.entries[0].second, "Slayer");
	/* (a name another cut short, in a two-byte character: cut before it;
	a whole one kept) */
	snprintf(state.entries[1].first, sizeof(state.entries[1].first), "%s", "abcdefghijklmnopqrstuvwxyzabc\xc3\xa9");
	strcpy(state.entries[2].first, "abcdefghijklmnopqrstuvwxyza\xc3\xa9");
	state.entries[4].votes = 3;
	size = delta_wire_write_vote_state(data, 1, &state);
	CHECK(size == DELTA_WIRE_HEADER_SIZE + DELTA_WIRE_VOTE_STATE_SIZE + 5 * DELTA_WIRE_VOTE_ENTRY_SIZE);
	CHECK(delta_wire_read_vote_state(payload, size - DELTA_WIRE_HEADER_SIZE, &read));
	CHECK(read.generation == 7 && read.choices == 4 && read.seconds_left == 12 && read.voters == 5);
	CHECK(read.winner == DELTA_WIRE_VOTE_NONE && read.flags == DELTA_WIRE_VOTE_REVOTE_OFFERED && read.mine[1] == 2);
	CHECK(!strcmp(read.entries[0].first, "bloodgulch") && !strcmp(read.entries[0].second, "Slayer"));
	CHECK(!strcmp(read.entries[1].first, "abcdefghijklmnopqrstuvwxyzabc") && read.entries[4].votes == 3);
	CHECK(!strcmp(read.entries[2].first, "abcdefghijklmnopqrstuvwxyza\xc3\xa9"));
	/* (a state short of its entries, of generation 0, past its choices or
	of a kind this build doesn't know: dropped) */
	CHECK(!delta_wire_read_vote_state(payload, size - DELTA_WIRE_HEADER_SIZE - 1, &read));
	payload[9] = 7;
	CHECK(!delta_wire_read_vote_state(payload, size - DELTA_WIRE_HEADER_SIZE, &read));
	payload[9] = 4;
	payload[1] = NUMBER_OF_DELTA_VOTE_KINDS;
	CHECK(!delta_wire_read_vote_state(payload, size - DELTA_WIRE_HEADER_SIZE, &read));
	payload[1] = 0;
	payload[4] = payload[5] = payload[6] = payload[7] = 0;
	CHECK(!delta_wire_read_vote_state(payload, size - DELTA_WIRE_HEADER_SIZE, &read));
	state.winner = 4;
	CHECK(!delta_wire_write_vote_state(data, 1, &state));

	memset(&choice, 0, sizeof(choice));
	choice.sequence = 2;
	choice.generation = 7;
	choice.player = 3;
	choice.choice = DELTA_WIRE_VOTE_REVOTE;
	size = delta_wire_write_vote_choice(data, 1, &choice);
	CHECK(size == DELTA_WIRE_HEADER_SIZE + DELTA_WIRE_VOTE_CHOICE_SIZE);
	CHECK(delta_wire_read_vote_choice(payload, DELTA_WIRE_VOTE_CHOICE_SIZE, &heard));
	CHECK(heard.sequence == 2 && heard.generation == 7 && heard.player == 3 && heard.choice == DELTA_WIRE_VOTE_REVOTE);
	/* (a fifth local player, a choice past Revote: dropped; 255 takes it back) */
	payload[8] = 4;
	CHECK(!delta_wire_read_vote_choice(payload, DELTA_WIRE_VOTE_CHOICE_SIZE, &heard));
	payload[8] = 0;
	payload[9] = 7;
	CHECK(!delta_wire_read_vote_choice(payload, DELTA_WIRE_VOTE_CHOICE_SIZE, &heard));
	payload[9] = DELTA_WIRE_VOTE_NONE;
	CHECK(delta_wire_read_vote_choice(payload, DELTA_WIRE_VOTE_CHOICE_SIZE, &heard));
	printf("ok\n");
	return 0;
}
"""


def test_vote_messages(tmp_path):
	source = tmp_path / "vote_wire.c"
	source.write_text(WIRE)
	binary = tmp_path / "vote_wire"
	subprocess.run([compiler(), "-std=gnu89", "-w", "-D__HALO_LINUX_PLATFORM_H", "-iquote", str(ROOT / "port/linux/include"),
		"-iquote", str(ROOT / "port/linux/src"), str(source), str(ROOT / "port/linux/src/delta_wire.c"), "-o", str(binary)],
		check=True)
	run = subprocess.run([str(binary)], capture_output=True, text=True)
	assert run.returncode == 0 and run.stdout.strip() == "ok", run.stdout
