"""Solo Xbox checkpoint recording and replay for bench.py."""
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import struct
import subprocess
import tempfile
import time
import zlib

import test_determinism as determinism


def checkpoint_info(path, campaign):
    if path.stat().st_size != 20 * 1024 * 1024:
        raise ValueError("expected the Xbox Halo 1 build's savegame.bin (20 MiB); a Halo 2 mode or other build's save won't do")
    data = bytearray(path.read_bytes())
    name = data[4:260].split(b"\0")[0].decode("ascii").lower()
    players, difficulty, map_crc = struct.unpack_from("<hhI", data, 0x124)
    checksum, = struct.unpack_from("<I", data, 0x148)
    data[0x148:0x14c] = bytes(4)
    if not checksum or checksum != (zlib.crc32(data) ^ 0xffffffff):
        raise ValueError("invalid checkpoint checksum")
    if name != f"levels\\{campaign}\\{campaign}" or players != 1 or difficulty not in range(4):
        raise ValueError("expected a solo checkpoint for the requested campaign map")
    return dict(map=campaign, difficulty=difficulty, map_crc=f"{map_crc:08x}")


def input_ticks(path):
    """Check the HDET stream before launching. A short final tick is an error."""
    with path.open("rb") as stream:
        version = stream.read(8)
        if version not in (b"HDET1\0\0\0", b"HDET2\0\0\0"):
            raise ValueError("unknown recording version")
        if stream.read(8) != struct.pack("<II", 32, 128):
            raise ValueError("incompatible player actions")
        stream.read(8 if version.startswith(b"HDET2") else 4)
        ticks = []
        while True:
            header = stream.read(12)
            if not header:
                break
            if len(header) != 12:
                raise ValueError("incomplete tick header")
            tick, queued, count = struct.unpack("<iii", header)
            if queued not in (0, 1) or count != queued or (ticks and tick != ticks[-1] + 1):
                raise ValueError(f"invalid solo tick {tick}")
            if count:
                action = stream.read(36)
                if len(action) != 36 or action[:4] != bytes(4):
                    raise ValueError(f"invalid player action at {tick}")
            ticks.append(tick)
    if not ticks:
        raise ValueError("empty recording")
    return ticks


def play(binary, folder, env, timeout, dismiss):
    with (folder / "out.log").open("wb") as out, subprocess.Popen(
            [str(Path(binary).resolve())], cwd=folder / "data", env=env,
            stdout=out, stderr=subprocess.STDOUT) as game:
        try:
            start = changed = time.monotonic()
            last = None
            while game.poll() is None:
                now = time.monotonic()
                if timeout and now - start > timeout:
                    raise RuntimeError(f"game timed out, see {folder}/out.log")
                if dismiss is not None:
                    path = folder / "frames.txt"
                    if path.exists():
                        with path.open("rb") as frames:
                            frames.seek(max(0, path.stat().st_size - 256))
                            rows = frames.read().split(b"\n")[1:-1]
                        if rows:
                            tick = int(rows[-1].split()[0])
                            if tick != last:
                                last, changed = tick, now
                            elif tick == dismiss and now - changed >= 1:
                                (folder / "buttons").write_text("pad1:a")
                                dismiss = None
                time.sleep(0.1)
        finally:
            if game.poll() is None:
                game.kill()
                game.wait()
    log = (folder / "out.log").read_text(errors="replace")
    if game.returncode or "determinism: campaign checkpoint loaded" not in log:
        raise RuntimeError(f"campaign failed, check checkpoint, maps and build in {folder}/out.log")
    return log


def run(args, binaries, settings, summarize):
    manual = bool(args.record)
    if args.json and Path(args.json).exists():
        raise ValueError("use a new output file for --json")
    if not args.checkpoint or manual == bool(args.inputs):
        raise ValueError("supply --checkpoint and exactly one of --record or --inputs")
    if not re.fullmatch("[a-z][0-9]{2}", args.campaign):
        raise ValueError("expected a campaign level such as b40")
    if not (Path(args.maps) / (args.campaign + ".map")).is_file():
        raise ValueError("campaign map missing")
    renderers = args.renderer or ["bgfx"]
    if manual and (len(binaries) != 1 or len(renderers) != 1 or args.runs != 1 or args.dismiss_at_tick is not None):
        raise ValueError("record one build and renderer without scripted input")
    if args.runs < 1 or args.cooldown < 0 or (args.ticks is not None and args.ticks < 1):
        raise ValueError("invalid runs, cooldown or tick limit")
    checkpoint = Path(args.checkpoint)
    info = checkpoint_info(checkpoint, args.campaign)
    expected = [] if manual else input_ticks(Path(args.inputs))
    ticks = args.ticks or len(expected)
    warmup = args.warmup or 0
    if not manual and (ticks > len(expected) or not 0 <= warmup < ticks):
        raise ValueError("check the replay length, --ticks and --warmup")
    if args.dismiss_at_tick is not None and not 0 < args.dismiss_at_tick < ticks:
        raise ValueError("dismissal must be inside the replay")
    if any(key.startswith(("HALO_DETERMINISM", "HALO_TEST_", "HALO_NET_")) or
           key in ("HALO_SAVE_ROOT", "HALO_CONFIG_PATH", "HALO_DATA_ROOT") for key in settings):
        raise ValueError("campaign controls and save paths are managed by bench.py")
    work = Path(args.work).resolve()
    work.mkdir(parents=True, exist_ok=True)
    if manual:
        bundle = Path(args.record).resolve()
        bundle.mkdir(parents=True, exist_ok=False)
        shutil.copyfile(checkpoint, bundle / "savegame.bin")
        checkpoint = bundle / "savegame.bin"
    jobs = [(b, r) for b in binaries for r in renderers]
    results = []
    for number in range(args.runs):
        for binary, renderer in (reversed(jobs) if number % 2 else jobs):
            folder = Path(tempfile.mkdtemp(dir=work)) / "run"
            env = determinism.copy_environment(str(folder), args.maps, "127.0.0.1")
            env.pop("SDL_VIDEO_DRIVER")
            if manual:
                env.pop("SDL_AUDIO_DRIVER")
            for key in ("DISPLAY", "WAYLAND_DISPLAY", "XDG_RUNTIME_DIR", "VK_ICD_FILENAMES"):
                if key in os.environ:
                    env[key] = os.environ[key]
            stage = folder / "saves/u/bench"
            stage.mkdir(parents=True)
            shutil.copyfile(checkpoint, stage / "savegame.bin")
            inputs = bundle / "inputs.bin" if manual else Path(args.inputs).resolve()
            target = bundle if manual else folder
            env.update(HALO_DISPLAY_MODE="windowed", HALO_WINDOW_SIZE=args.size,
                       HALO_RESOLUTION_SCALING="native", HALO_ANTI_ALIASING="msaa2x",
                       HALO_NO_VSYNC="1", HALO_MAX_FPS="-1", HALO_VRR="off")
            env.update(settings)
            env.update(HALO_METAL_ASKED="true", HALO_NET_MAP_SHARE_ASKED="true",
                       HALO_LAUNCHER_MODE="vanilla", HALO_SKIP_INTRO="1", HALO_MENUS="xbox",
                       HALO_RENDERER=renderer, HALO_CAMPAIGN_CHECKPOINT="1",
                       HALO_DETERMINISM=("record:" if manual else "replay:") + str(inputs),
                       HALO_DETERMINISM_HASHES=str(target / "hashes.txt"),
                       HALO_DETERMINISM_POSITIONS=str(target / "positions.txt"),
                       HALO_DETERMINISM_TICKS=str(ticks), HALO_DETERMINISM_SEED=str(args.seed),
                       HALO_FRAME_LOG=str(folder / "frames.txt"))
            if not manual:
                env.update(HALO_REPLAY_CAMERA="0" if args.no_replay_camera else "1", HALO_TEST_GAMEPADS="1")
                if args.dismiss_at_tick is not None:
                    env["HALO_TEST_INPUT_FILE"] = str(folder / "buttons")
            print(f"{binary} {renderer} round {number + 1} in {folder}", flush=True)
            time.sleep(args.cooldown)
            log = play(binary, folder, env, 0 if manual else 90 + ticks / 10, args.dismiss_at_tick)
            match = re.search(r"bgfx: ([\w ]+) on ", log)
            backend = match[1] if match else "gl"
            requested = {"d3d11": "Direct3D 11", "d3d12": "Direct3D 12",
                         "bgfx-gl": "OpenGL", "gl": "gl"}.get(renderer)
            if (renderer == "bgfx" and not match) or (requested and backend != requested):
                raise RuntimeError(f"renderer fallback in {folder}")
            camera = "determinism: replay camera enabled" in log
            if not manual and not camera and not args.no_replay_camera:
                raise RuntimeError("missing replay camera support, use a camera-enabled build")
            timeline = input_ticks(inputs) if manual else expected[:ticks]
            hashes = (target / "hashes.txt").read_text().splitlines()
            if [int(row.split()[0]) for row in hashes] != timeline:
                raise RuntimeError(f"incomplete replay or tick mismatch in {folder}")
            row = dict(info, binary=binary, renderer=renderer, backend=backend, round=number + 1, folder=str(folder),
                       first_tick=timeline[0], ticks=len(timeline), camera=camera,
                       inputs_sha256=hashlib.sha256(inputs.read_bytes()).hexdigest(),
                       checkpoint_sha256=hashlib.sha256(checkpoint.read_bytes()).hexdigest())
            if manual:
                (bundle / "metadata.json").write_text(json.dumps(row, indent=2) + "\n")
            else:
                frames = []
                for line in (folder / "frames.txt").read_text().splitlines():
                    if not line.startswith("#"):
                        tick, micros, cpu = map(int, line.split())
                        if warmup <= tick <= ticks and micros > 0:
                            frames.append((micros, cpu))
                if not frames:
                    raise RuntimeError(f"no measured frames in {folder}")
                row.update(summarize(frames), warmup=warmup,
                           slow_frames=sum(us > 1000000 / 30 for us, _ in frames))
            print(json.dumps(row), flush=True)
            results.append(row)
    if args.json:
        with Path(args.json).open("x") as output:
            json.dump(dict(results=results), output, indent=2)
    return 0
