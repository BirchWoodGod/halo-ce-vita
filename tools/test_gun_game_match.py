#!/usr/bin/env python3
"""A Gun Game played on a loopback host (docs/modes.md, Gun Game).

One copy hosts the built-in Gun Game on a stock map through the automated
network test (debug.network_test "host:<map>:gun_game"), headless, with two
players of its own, the first driven by the scripted bot; every few seconds
the first player kills the last (debug.network_test_kill), so the first
climbs the weapon list. With --join the second player is a second copy's,
which joins the host on loopback and is checked too: it stays in the game,
has the list's length as its score to win, and sees the weapons the host
gave. Each second the copy logs every living player's
score, the weapon of their level and what they hold ("network test: gun
game: ..."). The match passes when:

- the game says it is a Gun Game and how many of the eight weapons the map
  has, and that is its score to win;
- every logged player holds one weapon, the weapon of their level (a second
  after any change of level, the time a new weapon takes to be in hand);
- the first player's score climbs a level a kill and passes through every
  weapon of the list, in the list's order;
- the game ends when the first player has made a kill with the last weapon.

    python3 tools/test_gun_game_match.py --binary build/macos/chupathingy --maps ~/halo-maps/maps
    python3 tools/test_gun_game_match.py --binary build/linux/chupathingy --maps ~/halo/maps --order weakest

Needs a build and the stock Xbox maps (NTSC). CI has no maps, so under
pytest the match is skipped unless HALO_DETERMINISM_BINARY and
HALO_DETERMINISM_MAPS name a build and a maps folder (as
tools/test_determinism.py, whose copies' isolation this uses: its own save
folder, home and loopback address, nothing listed and nothing fetched).
"""
import argparse
import os
import re
import signal
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import test_determinism as rig  # noqa: E402

ROOT = rig.ROOT
DEFAULT_MAP = "bloodgulch"
# seconds between the first player's kills of the last, and the match's most
KILL_EVERY = 4
TIME_LIMIT = 240
# the eight weapons strongest first, as their tags' names end
STRONGEST = ("rocket launcher", "shotgun", "sniper rifle", "plasma rifle", "assault rifle", "needler",
    "plasma pistol", "pistol")
LINE = re.compile(r"network test: gun game: tick (\d+) player (\d+) score (-?\d+) of (\d+) level's weapon \"([^\"]*)\" "
    r"holds (\d+): \"([^\"]*)\"")


def weapon_name(tag):
    """a weapon tag's own name: weapons\\plasma pistol\\plasma pistol"""
    return tag.replace("/", "\\").split("\\")[-1].replace("_", " ").lower()


def run_copies(binary, maps, folder, variant, game_map, extra, join=False, shots=None, done=b"| game over to ",
        gametype=None, name="match"):
    """Runs a host of the built-in (or game type file) variant with the
    automated network test until its log says done, and with join a second
    copy that joins it; returns the host's and the client's log text (the
    client's "" without one). Each copy is isolated as the determinism
    check's are. extra: more environment for the host; gametype: the text of
    a game type file to host in place of the built-in; shots: a folder for
    the host's own frames, drawn in a hidden window."""
    folder = os.path.abspath(folder)
    address = rig.loopback_address()
    env = rig.copy_environment(os.path.join(folder, "host"), maps, address)
    if gametype:
        # (a game type file of the save folder: the built-in with its options)
        os.makedirs(os.path.join(folder, "host", "saves", "gametypes"), exist_ok=True)
        with open(os.path.join(folder, "host", "saves", "gametypes", "match.toml"), "w") as file:
            file.write(gametype)
        variant = "file:match"
    env.update({
        "HALO_NETWORK_TEST": f"host:{game_map}:{variant}",
        # (a joining copy needs the lobby's time to find the game)
        "HALO_NETWORK_TEST_START": "25" if join else "4",
        "HALO_SOLO_GAME": "true",
        "HALO_NETWORK_TEST_LOCAL_PLAYERS": "1" if join else "2",
        "HALO_TEST_INPUT": f"bot:{rig.BOT_SEED}",
        "HALO_EXIT_AFTER": str(TIME_LIMIT - 30),
        "HALO_NO_AUDIO": "1",
    })
    env.update(extra)
    if shots:
        os.makedirs(shots, exist_ok=True)
        del env["SDL_VIDEO_DRIVER"]
        env.update({"HALO_HIDDEN_WINDOW": "true", "HALO_FULLSCREEN": "false", "HALO_SCREENSHOT_DIR": os.path.abspath(shots),
            "HALO_SCREENSHOT_EVERY": "240"})
    copies = [("host", env)]
    if join:
        client = rig.copy_environment(os.path.join(folder, "client"), maps, address)
        client.update({
            "HALO_NETWORK_TEST": "join",
            "HALO_NETWORK_TEST_ADDRESS": address,
            "HALO_NETWORK_TEST_NAME": "Keyes",
            "HALO_TEST_INPUT": f"bot:{rig.BOT_SEED + 12}",
            "HALO_EXIT_AFTER": str(TIME_LIMIT - 30),
            "HALO_NO_AUDIO": "1",
        })
        copies.append(("client", client))
    turn = rig.address_turn(address)
    processes = []
    outputs = []
    try:
        rig.log(f"{name}: hosting {variant} on {game_map}" + (", with a joining copy" if join else ""))
        for copy, copy_env in copies:
            log_path = os.path.join(folder, copy, "out.log")
            output = open(log_path, "wb")
            outputs.append(output)
            processes.append(subprocess.Popen([os.path.abspath(binary)], cwd=os.path.join(folder, copy, "data"),
                env=copy_env, stdout=output, stderr=subprocess.STDOUT, start_new_session=True))
            # (the host's server is up before the other copy looks for it)
            if copy == "host" and join:
                waited = 0
                while waited < 60 and processes[0].poll() is None:
                    with open(log_path, "rb") as so_far:
                        if b"network test: hosting" in so_far.read():
                            break
                    time.sleep(1)
                    waited += 1
        # (the copies are stopped once the host's game is over: nothing else ends them)
        waited = 0
        while processes[0].poll() is None and waited < TIME_LIMIT:
            time.sleep(2)
            waited += 2
            with open(os.path.join(folder, "host", "out.log"), "rb") as so_far:
                if done in so_far.read():
                    # (and a moment for the other copy to hear of it)
                    time.sleep(3 if join else 0)
                    break
    finally:
        for process in processes:
            if process.poll() is None:
                os.killpg(process.pid, signal.SIGKILL)
                process.wait()
        for output in outputs:
            output.close()
        if turn:
            turn.close()
    texts = []
    for copy in ("host", "client"):
        log_path = os.path.join(folder, copy, "out.log")
        if not os.path.exists(log_path):
            texts.append("")
            continue
        # (the copy's own output, and from its debug log, which repeats that,
        # only the game modes layer's lines)
        with open(log_path, "r", errors="replace") as file:
            text = file.read()
        debug = os.path.join(folder, copy, "saves", "logs", "debug.txt")
        if os.path.exists(debug):
            with open(debug, "r", errors="replace") as file:
                text += "\n" + "\n".join(line for line in file.read().splitlines() if "game modes:" in line)
        texts.append(text)
    return texts[0], texts[1]


def play(binary, maps, work, game_map=DEFAULT_MAP, order="strongest", shots=None, join=False):
    """Hosts the match and returns the host's and the joining copy's log text."""
    gametype = None
    if order != "strongest":
        gametype = f'base = "gun_game"\nname = "GG {order}"\n\n[gun_game]\nweapon_order = "{order}"\n'
    return run_copies(binary, maps, os.path.join(work, f"gun-game-{order}"), "gun_game", game_map,
        {"HALO_NETWORK_TEST_KILL": str(KILL_EVERY)}, join, shots, gametype=gametype, name=f"gun game ({order})")


def check(text, order="strongest"):
    """Returns the match's problems (none: it passed) and what it saw."""
    problems = []
    started = re.search(r"game modes: Gun Game, (\d+) weapons on this map, (.+)", text)
    if not started:
        return ["the game never said it was a Gun Game"], {}
    levels = int(started.group(1))
    if levels < 2:
        problems.append(f"the map has {levels} of the weapons: no list to climb")
    # (the first game: a host goes on to its next once one is over; the last
    # kill's score is the list's length, with the game over)
    over = text.find("| game over to ")
    played = text if over < 0 else text[:over]
    rows = [(int(t), int(p), int(s), int(of), weapon_name(w), int(n), weapon_name(h))
        for t, p, s, of, w, n, h in LINE.findall(played)]
    if not rows:
        return problems + ["no player's state was logged"], {"levels": levels}
    first = min(player for _, player, _, _, _, _, _ in rows)
    climbed = []
    changed = {}
    last_score = {}
    for tick, player, score, of, wanted, held_count, held in rows:
        if of != levels:
            problems.append(f"tick {tick}: the list's length is {of}, not {levels}")
        if last_score.get(player) != score:
            changed[player] = tick
            last_score[player] = score
        # (a new level's weapon takes a moment to be in hand)
        settled = tick - changed[player] >= 30
        if settled and (held_count != 1 or held != wanted):
            problems.append(f"tick {tick}: player {player} at score {score} holds {held_count} ({held}), not the "
                f"level's {wanted}")
        if player == first and settled and (not climbed or climbed[-1][0] != score):
            climbed.append((score, wanted))
    scores = [score for score, _ in climbed]
    if scores != sorted(scores):
        problems.append(f"the first player's score went down: {scores}")
    weapons = [weapon for _, weapon in climbed]
    expected = [name for name in (STRONGEST if order != "weakest" else STRONGEST[::-1])]
    if order in ("strongest", "weakest"):
        in_order = [name for name in expected if name in weapons]
        if weapons != in_order:
            problems.append(f"the weapons came as {weapons}, not in the list's order {in_order}")
    if len(set(weapons)) < min(levels, 3):
        problems.append(f"the first player held only {sorted(set(weapons))} of {levels} weapons")
    highest = max(score for _, player, score, _, _, _, _ in rows if player == first)
    if highest < levels - 1:
        problems.append(f"the first player reached score {highest}, short of the last weapon ({levels - 1})")
    to_win = set(int(score) for score in re.findall(r"\| playing to (\d+) \|", played))
    if to_win != {levels}:
        problems.append(f"the score to win is {sorted(to_win)}, not the list's length {levels}")
    if "| game over to " not in text:
        problems.append("the game did not end at the list's length")
    return problems, {"levels": levels, "climbed": climbed, "rows": len(rows)}


def check_client(text, levels):
    """A joining copy's problems: it stays in the game, has the list's
    length as its score to win, and sees every player hold their level's
    weapon as the host gave it."""
    problems = []
    if "network test: joining" not in text:
        return ["the joining copy never tried to join"]
    over = text.find("| game over to ")
    played = text if over < 0 else text[:over]
    rows = [(int(t), int(p), int(s), int(of), weapon_name(w), int(n), weapon_name(h))
        for t, p, s, of, w, n, h in LINE.findall(played)]
    if not rows:
        return ["the joining copy logged no player's state: it was not in the game"]
    changed = {}
    last_score = {}
    wrong = 0
    for tick, player, score, of, wanted, held_count, held in rows:
        if of != levels:
            problems.append(f"client tick {tick}: the list's length is {of}, not {levels}")
        if last_score.get(player) != score:
            changed[player] = tick
            last_score[player] = score
        # (the host's weapon reaches a client a moment after its score does)
        if tick - changed[player] >= 60 and (held_count != 1 or held != wanted):
            wrong += 1
            if wrong <= 3:
                problems.append(f"client tick {tick}: player {player} at score {score} holds {held_count} ({held}), "
                    f"not the level's {wanted}")
    to_win = set(int(score) for score in re.findall(r"\| playing to (\d+) \|", played))
    if to_win - {levels}:
        problems.append(f"the joining copy's score to win is {sorted(to_win)}, not the list's length {levels}")
    if len(set(player for _, player, _, _, _, _, _ in rows)) < 2:
        problems.append("the joining copy saw one player only")
    return problems


def run_match(binary, maps, work, game_map=DEFAULT_MAP, order="strongest", shots=None, join=False):
    text, client = play(binary, maps, work, game_map, order, shots, join)
    problems, seen = check(text, order)
    rig.log(f"gun game ({order}): {seen.get('levels', 0)} weapons, {seen.get('rows', 0)} states logged, "
        f"climbed {[weapon for _, weapon in seen.get('climbed', [])]}")
    if join:
        problems += check_client(client, seen.get("levels", 0))
    return problems


def test_gun_game_match(tmp_path):
    """A hosted Gun Game climbs the map's weapon list to its end (needs a
    build and maps: HALO_DETERMINISM_BINARY, HALO_DETERMINISM_MAPS)."""
    import pytest

    binary = os.environ.get("HALO_DETERMINISM_BINARY")
    maps = os.environ.get("HALO_DETERMINISM_MAPS")
    if not binary or not maps or not os.path.exists(binary):
        pytest.skip("no build or maps (HALO_DETERMINISM_BINARY, HALO_DETERMINISM_MAPS)")
    assert run_match(binary, maps, str(tmp_path)) == []


def test_check_reads_a_log():
    """The log's reading, with no game: a clean climb passes, a wrong weapon
    in hand and a game that never ends do not."""
    lines = ["game modes: Gun Game, 3 weapons on this map, strongest first"]
    held = ["weapons\\shotgun\\shotgun", "weapons\\assault rifle\\assault rifle", "weapons\\pistol\\pistol"]
    for second in range(12):
        score = min(second // 4, 2)
        lines.append(f"network test: gun game: tick {second * 30} player 0 score {score} of 3 level's weapon "
            f'"{held[score]}" holds 1: "{held[score]}"')
    lines.append("network test: tick 30 | items 0 | playing to 3 | sent 0")
    good = "\n".join(lines + ["network test: tick 360 | items 0 | game over to 3 | sent 0"])
    assert check(good)[0] == []
    assert any("did not end" in problem for problem in check("\n".join(lines))[0])
    wrong = good.replace(f'score 1 of 3 level\'s weapon "{held[1]}" holds 1: "{held[1]}"',
        f'score 1 of 3 level\'s weapon "{held[1]}" holds 1: "{held[0]}"')
    assert any("not the level's" in problem for problem in check(wrong)[0])
    assert check("nothing")[0] == ["the game never said it was a Gun Game"]


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--binary", default=os.path.join(ROOT, "build", "linux", "chupathingy"))
    parser.add_argument("--maps", required=True, help="a folder of the stock Xbox maps")
    parser.add_argument("--map", default=DEFAULT_MAP)
    parser.add_argument("--order", default="strongest", choices=("strongest", "weakest", "random"))
    parser.add_argument("--work", default=os.path.join(ROOT, "build", "gun-game-match"))
    parser.add_argument("--shots", metavar="DIR", help="save some of the game's own frames there (a hidden window)")
    parser.add_argument("--join", action="store_true", help="a second copy joins the host, and is checked too")
    args = parser.parse_args()
    problems = run_match(args.binary, args.maps, args.work, args.map, args.order, args.shots, args.join)
    for problem in problems:
        rig.log(f"FAILED: {problem}")
    if not problems:
        rig.log("gun game: the match passed")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
