"""tools/state_trace_diff.py, the comparison of two per-tick state traces
(port/linux/game/halo2/h2_state_trace.c writes them), on made-up traces:
identical runs agree, and a planted difference is found at its first tick
and field."""
import json
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
TOOL = ROOT / "tools" / "state_trace_diff.py"
HEADER = ("tick,player,x,y,z,vx,vy,vz,yaw,pitch,body,shield,dead,weapon,mag,reserve,frags,plasmas,"
          "objects,actors,rng,h_objects,h_actors,h_unit")


def trace(path, rows, game="halo3"):
    lines = ["# chupa-state-trace 1", "# source=chupathingy", "# tick_rate=30", f"# game={game}", "# map=test",
             HEADER]
    for tick, x, shield, h_objects in rows:
        lines.append(f"{tick},0,{x},2,3,0,0,0,0.5,0,1,{shield},0,assault rifle,32,64,2,0,100,4,0badf00d,"
                     f"{h_objects},00000000000000aa,00000000000000bb")
    path.write_text("\n".join(lines) + "\n")
    return path


def run(*arguments):
    return subprocess.run([sys.executable, str(TOOL), *map(str, arguments)], capture_output=True, text=True)


def rows(count, change_at=None, field=None):
    out = []
    for tick in range(count):
        x, shield, h_objects = 1.0 + tick * 0.25, 1, f"{tick:016x}"
        if change_at is not None and tick >= change_at:
            if field == "x":
                x += 0.5
            elif field == "shield":
                shield = 0.75
            elif field == "h_objects":
                h_objects = "ffffffffffffffff"
        out.append((tick, x, shield, h_objects))
    return out


def test_identical_runs_agree(tmp_path):
    a = trace(tmp_path / "a.csv", rows(90))
    b = trace(tmp_path / "b.csv", rows(90))
    result = run(a, b)
    assert result.returncode == 0, result.stdout + result.stderr


def test_a_planted_difference_is_found_at_its_tick_and_field(tmp_path):
    for field in ("x", "shield", "h_objects"):
        a = trace(tmp_path / f"a-{field}.csv", rows(90))
        b = trace(tmp_path / f"b-{field}.csv", rows(90, change_at=47, field=field))
        report = tmp_path / f"{field}.json"
        result = run(a, b, "--json", report)
        assert result.returncode == 1, result.stdout + result.stderr
        text = json.dumps(json.loads(report.read_text()))
        assert "47" in text and field in text, text


def test_a_bad_trace_is_refused(tmp_path):
    bad = tmp_path / "bad.csv"
    bad.write_text("# chupa-state-trace 1\nx,y\n1,2\n")
    good = trace(tmp_path / "good.csv", rows(3))
    assert run(bad, good).returncode == 2
