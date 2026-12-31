"""Films of your last games (port/linux/game/films.c), in the game.

A game is recorded with the determinism check's scripted bot and
films.record on, then its inputs replayed twice, with films off and on:
every tick's hashes must be the same in all three (the recorder only reads
the game; two live games are never the same, so it is their replays that
are compared), and the film the recording left must be whole: its
preamble, its build, its start, its ticks in blocks that add up to the END
chunk's count. Then the film is played back through the
check's replay (debug.determinism = "replay:<film>"): every tick must hash
as the recording's, and the film's own hashes must match the game's (no
"film drift").

Needs a Linux (or macOS) build and the stock Xbox maps, as
tools/test_determinism.py (whose copies it runs). Under pytest it is
skipped unless HALO_DETERMINISM_BINARY and HALO_DETERMINISM_MAPS name them.

    python3 tools/test_films.py --binary build/linux64/chupathingy --maps ~/halo-maps/maps
"""
import argparse
import glob
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import test_determinism as determinism  # noqa: E402

CHUNKS_BEFORE_TICKS = (b"BILD", b"INFO", b"GAME", b"MODE")


def read_film(path):
    """The film's chunks as [(tag, bytes)], checking its preamble."""
    data = open(path, "rb").read()
    if data[:8] != b"HFILM1\0\0":
        raise RuntimeError(f"{path}: not a film")
    if struct.unpack_from("<I", data, 12)[0] != 1:
        raise RuntimeError(f"{path}: version {struct.unpack_from('<I', data, 12)[0]}")
    chunks, offset = [], 16
    while offset < len(data):
        tag, size = struct.unpack_from("<4sI", data, offset)
        if offset + 8 + size > len(data):
            raise RuntimeError(f"{path}: a chunk cut short at {offset}")
        chunks.append((tag, data[offset + 8:offset + 8 + size]))
        offset += 8 + size
    return chunks


def check_film(path, seed):
    """Problems with a recorded film (empty when it is whole)."""
    problems = []
    chunks = read_film(path)
    tags = [tag for tag, _ in chunks]
    if tuple(tags[:4]) != CHUNKS_BEFORE_TICKS:
        problems.append(f"film: its first chunks are {tags[:4]}")
    if tags[-1] != b"END ":
        problems.append("film: no END chunk")
    info = dict(chunks)[b"INFO"]
    title, kind = struct.unpack_from("<II", info, 0)
    if (title, kind) != (1, 1):
        problems.append(f"film: title {title}, kind {kind}")
    if struct.unpack_from("<I", info, 16)[0] != seed:
        problems.append(f"film: seed {struct.unpack_from('<I', info, 16)[0]}, not {seed}")
    blocks = [struct.unpack_from("<II", data, 0) for tag, data in chunks if tag == b"TBLK"]
    ticks = sum(count for _, count in blocks)
    for (first, count), (next_first, _) in zip(blocks, blocks[1:]):
        if first + count != next_first:
            problems.append(f"film: blocks not in a row ({first}+{count}, then {next_first})")
    end_ticks = struct.unpack_from("<I", dict(chunks)[b"END "], 0)[0]
    if ticks != end_ticks:
        problems.append(f"film: {ticks} ticks in its blocks, {end_ticks} in END")
    return problems, ticks


def run(binary, maps, work, game_map=determinism.DEFAULT_MAP, ticks=determinism.DEFAULT_TICKS,
        seed=determinism.DEFAULT_SEED):
    os.makedirs(work, exist_ok=True)
    inputs = os.path.join(os.path.abspath(work), "inputs.bin")
    on = determinism.play(binary, maps, work, "films-on", "record", inputs, game_map, ticks, seed,
        extra_env={"HALO_FILMS_RECORD": "true"})
    off = determinism.play(binary, maps, work, "films-off", "replay", inputs, game_map, ticks, seed,
        extra_env={"HALO_FILMS_RECORD": "false"})
    again = determinism.play(binary, maps, work, "films-on-again", "replay", inputs, game_map, ticks, seed,
        extra_env={"HALO_FILMS_RECORD": "true"})
    problems = determinism.compare("films on", determinism.read_hashes(on), "replayed, films off",
        determinism.read_hashes(off))
    problems += determinism.compare("replayed, films off", determinism.read_hashes(off), "replayed, films on",
        determinism.read_hashes(again))
    films = glob.glob(os.path.join(work, "films-on", "saves", "films", "*.film"))
    if len(films) != 1:
        return problems + [f"films on: {len(films)} films written"], None
    film_problems, film_ticks = check_film(films[0], seed)
    problems += film_problems
    if film_ticks < ticks:
        problems.append(f"film: {film_ticks} of {ticks} ticks")
    if glob.glob(os.path.join(work, "films-off", "saves", "films", "*")):
        problems.append("films off: a film was written")
    determinism.log(f"film {os.path.basename(films[0])}: {os.path.getsize(films[0])} bytes, {film_ticks} ticks")
    played = determinism.play(binary, maps, work, "film-played", "replay", os.path.abspath(films[0]), game_map,
        ticks, seed, extra_env={"HALO_FILMS_RECORD": "false"})
    problems += determinism.compare("films on", determinism.read_hashes(on), "the film played",
        determinism.read_hashes(played))
    return problems, films[0]


def test_films(tmp_path):
    binary = os.environ.get("HALO_DETERMINISM_BINARY")
    maps = os.environ.get("HALO_DETERMINISM_MAPS")
    if not binary or not maps:
        import pytest

        pytest.skip("needs HALO_DETERMINISM_BINARY and HALO_DETERMINISM_MAPS")
    problems, _ = run(binary, maps, str(tmp_path))
    assert not problems, problems


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--binary", default=os.path.join(determinism.ROOT, "build", "linux64", "chupathingy"))
    parser.add_argument("--maps", required=True)
    parser.add_argument("--map", default=determinism.DEFAULT_MAP)
    parser.add_argument("--ticks", type=int, default=determinism.DEFAULT_TICKS)
    parser.add_argument("--work", default=os.path.join(determinism.ROOT, "build", "films"))
    args = parser.parse_args()
    try:
        problems, _ = run(args.binary, args.maps, args.work, args.map, args.ticks)
    except RuntimeError as error:
        determinism.log(str(error))
        return 1
    for problem in problems:
        determinism.log(problem)
    if problems:
        determinism.log(f"FAILED (runs in {args.work})")
        return 1
    determinism.log("passed: the same game with films on and off, the film whole, and played back the same")
    return 0


if __name__ == "__main__":
    sys.exit(main())
