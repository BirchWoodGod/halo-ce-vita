#!/bin/bash
# replay_check.sh MODE SCENARIO...   deterministic record/replay check of the Halo 2 / Halo 3 mode builds (local only)
#
# MODE:
#   determinism  record the scenario (bot input), replay it twice with the same build; the three traces must agree on
#                every tick (state_trace_diff.py, exact). Run this first on a new build.
#   baseline     as determinism, then keep the recording's inputs and trace in baselines/SCENARIO (local only: game data)
#   check        replay baselines/SCENARIO's inputs with the current build and diff its trace against the baseline's:
#                reports the first differing tick and field. Run after every change (a change that should not alter
#                gameplay must pass; one that should, shows where it starts).
# SCENARIO: h3-guardian (Guardian slayer, 3 bots), h3-sierra (Sierra 117), h2-lockout (Lockout slayer), h2-01a-cage (01a beside the unpowered cage),
#           h2-03a (03a, intro skipped, the play harness walks into e1's first fight), h2-03a-still (round 4's: the player
#           stands), h2-01b-blast (01b: the bulkhead blast with the player behind the trashcan, then wave 1), h2-01b
#           (retired: empty), all (h3 x2, h2 x4). What each can and cannot catch: docs/verify.md. TICKS=1800 (60 s) by default. BIN_H3/BIN_H2 override the binaries; ASAN=1 the sanitized ones.
#           DISP=:891 (Xvfb from xvfb.sh). PAR=1: scenarios one after another (default), PAR=2.. that many at once.
#           XENV="A=1 B=2": extra environment for every run. DEBUG=1: objects.csv (every object each tick) and rng.txt.
#           BIN_COMMIT_H2=hash / BIN_COMMIT_H3=hash: the commit each game's binary was built from (else read from a
#           README.txt next to the binary: the line "NAME md5 commit ..." that carries the binary's md5 - a line without
#           it gives "unknown" -, else the worktree's HEAD when it is the worktree's own build, marked so). BIN_COMMIT=
#           (old) is taken for both games only when every scenario of the run is one game's.
#           The binary is hashed before each run and again after it: a run whose binary changed meanwhile FAILS.
#           check replays as many ticks as the baseline holds (TICKS= overrides) and fails when the two traces' rows
#           differ in number.
# Exit 0 when every scenario passes. Summary: runs/replay-<MODE>-<time>.txt (with the binary: path, md5, commit)
# Configuration (environment, or VERIFY_DIR/verify.env, sourced): VERIFY_DIR (runs/, baselines/, the worktrees h3/ h2/
# or H3_SRC / H2_SRC), MAPS_CE (Halo CE Xbox maps), MAPS_H2 (Halo 2 Xbox maps), MAPS_H3 (Halo 3 360 maps), XVFB.
VERIFY_DIR=${VERIFY_DIR:-$(cd "$(dirname "$0")/../../.." && pwd)}
[ -f "$VERIFY_DIR/verify.env" ] && . "$VERIFY_DIR/verify.env"
V=$VERIFY_DIR
T=$(cd "$(dirname "$0")" && pwd)
DIFF="python3 $T/../state_trace_diff.py"
MODE=$1; shift
TICKS_SET=$TICKS
TICKS=${TICKS:-1800}
SECS_SET=$SECS
[ "$1" = all ] && set -- h3-guardian h3-sierra h2-lockout h2-01a-cage h2-03a h2-01b-blast
# (R4-C15) BIN_COMMIT for both games only when the run is one game's
if [ -n "$BIN_COMMIT" ]; then
  games=$(for s in "$@"; do echo ${s%%-*}; done | sort -u | wc -l)
  if [ "$games" = 1 ]; then case $1 in h2-*) BIN_COMMIT_H2=${BIN_COMMIT_H2:-$BIN_COMMIT};; h3-*) BIN_COMMIT_H3=${BIN_COMMIT_H3:-$BIN_COMMIT};; esac
  else echo "replay_check: BIN_COMMIT ignored for a run of both games: set BIN_COMMIT_H2 / BIN_COMMIT_H3" >&2; fi
fi
STAMP=$(date +%m%d-%H%M%S)
SUM=$V/runs/replay-$MODE-$STAMP.txt
: > $SUM

scenario_env() {   # sets GAME, MAP, ENVS (and SCEN_TICKS, a scenario's own length) for $1
  SCEN_TICKS=; SCEN_NOINPUT=
  case $1 in
    h3-guardian) GAME=h3; MAP=""; ENVS=(HALO_H3_MENU=0 HALO_NET_ADDRESS=127.0.0.1 HALO_NET_BROADCAST=127.0.0.1
                   HALO_NETWORK_TEST=host:guardian:slayer HALO_NETWORK_TEST_SPLITSCREEN=1 HALO_MPBOTS_COUNT=3
                   HALO_MPBOT_THREAD=0) ;;   # (bots' path searches in the tick: on their helper thread they land on any tick)
    h3-guardian-solo) GAME=h3; MAP=""; ENVS=(HALO_H3_MENU=0 HALO_NET_ADDRESS=127.0.0.1 HALO_NET_BROADCAST=127.0.0.1
                   HALO_NETWORK_TEST=host:guardian:slayer HALO_NETWORK_TEST_START=3 HALO_SOLO_GAME=true) ;;
    h3-sierra)   GAME=h3; MAP=010_jungle; ENVS=(HALO_H3_MENU=0) ;;
    h2-lockout)  GAME=h2; MAP=""; ENVS=(HALO_NET_ADDRESS=127.0.0.1 HALO_NET_BROADCAST=127.0.0.1
                   HALO_NETWORK_TEST=host:lockout:slayer HALO_NETWORK_TEST_START=3 HALO_SOLO_GAME=true) ;;
    h2-01b)      GAME=h2; MAP=01b_spacestation; ENVS=() ;;   # (retired 2026-12-09: the player falls out of the world at 564, no actor)
    # (round 4, 2026-12-09: 03a Outskirts, look:7; its intro cinematic skipped by a test command at the same tick in the
    # recording and every replay (the pad's skip is not recorded), then the scripted part, the Chief among live Marines)
    h2-03a-still) GAME=h2; MAP=03a_oldmombasa; ENVS=("HALO_TEST_COMMANDS=L60:@skip") ;;   # (round 4's h2-03a: the player stands)
    # (h2-r5, R4-C16: round 4's h2-03a held still - no shot, no damage, its actors' digest constant after row 63. Now the
    # play harness walks the Chief from L90 into e1's first fight (Grunts/Jackals from ~tick 860: shots, damage, AI) -
    # it reads no pad, so the recording holds no input (SCEN_NOINPUT) and every replay runs the same harness)
    h2-03a)      GAME=h2; MAP=03a_oldmombasa; ENVS=("HALO_TEST_COMMANDS=L60:@skip;L90:@h2run play 4000" HALO_H2_RUN=1)
                 SCEN_TICKS=2400; SCEN_NOINPUT=1 ;;
    # (h2-r5, R4-C7: an explosion beside cover. 01b: the harness walks the route of round 4's stand test to 76.80 -32.60
    # behind the loose trashcan; the bulkhead's damage_new blasts at flags 28/29 go off; the trashcan on the line keeps
    # him unhurt (retail: unhurt, xemu E3), the can is thrown; then the Grunts come through (the route test ends the game ~tick 1736). Under HALO_H2_AOE_SPREAD_OLD=1 or
    # HALO_H2_AOE_NO_OBJECTS=1 he is killed there: the trace differs from the blast's tick)
    # (its opening cinematic skipped by a test command at L60, as h2-03a's: the harness's own skip lands on any tick and a
    # replay then parts from the recording at its start - 2 of 7 runs did)
    h2-01b-blast) GAME=h2; MAP=01b_spacestation; ENVS=("HALO_TEST_COMMANDS=L60:@skip;L90:@h2run play 4000" HALO_H2_RUN=1
                   "HALO_H2_PLAY_ROUTE=68.6 -14.0 5.0; 73.1 -16.0 5.0; 77.7 -18.3 5.0; 80.4 -21.3 4.0; 79.0 -25.8 3.0; 77.1 -27.2 3.0; 77.6 -29.5 3.0; 77.6 -33.0 3.0; 76.80 -32.60 3.0"
                   "HALO_H2_PLAY_ROUTE_REACH_LAST=0.12 0.5" HALO_H2_PLAY_ROUTE_STAY=1100)
                 SCEN_TICKS=1700; SCEN_NOINPUT=1 ;;   # (the route test ends the game after its stay, ~tick 1736; the blast ~1178)
    # (h2-play2, P-C16: the player put half a unit beside 01a's zapper cage - a powered-off device's phantom - at tick 300;
    # with the phantom on whatever its power, HALO_H2_PHANTOM_POWER_OLD=1, it pulls him to its marker: the trace differs)
    h2-01a-cage) GAME=h2; MAP=01a_tutorial; ENVS=("HALO_TEST_COMMANDS=L300:@goto 32.6 -46.2 3.2 0"); SCEN_NOINPUT=1 ;;
    # (no test input: 01a's training tests read the pad itself, which a replay does not feed - the record and its replay
    # parted at tick 460 with look:7)
    *) echo "unknown scenario $1"; return 1 ;;
  esac
}

# bin_path GAME: the binary a run of that game uses (run.sh's default when BIN_H3/BIN_H2 is not set)
bin_path() {
  local b=""; [ $1 = h3 ] && b=$BIN_H3; [ $1 = h2 ] && b=$BIN_H2
  local S=${H3_SRC:-$V/h3}; [ $1 = h2 ] && S=${H2_SRC:-$V/h2}
  [ -z "$b" ] && { if [ -n "$ASAN" ]; then b=$S/build/linux-asan/chupathingy; else b=$S/build/linux/chupathingy; fi; }
  readlink -f "$b"
}
# bin_info GAME: "binary PATH", "md5 MD5", "commit HASH (how it is known)" - what build.txt and the summary record
bin_info() {
  local b=$(bin_path $1) m c how
  m=$(md5sum < "$b" 2>/dev/null | cut -d' ' -f1)
  local bc=$BIN_COMMIT_H2; [ $1 = h3 ] && bc=$BIN_COMMIT_H3
  if [ -n "$bc" ]; then c=$bc; how="BIN_COMMIT_$(echo $1 | tr a-z A-Z)"
  elif [ -f "$(dirname "$b")/README.txt" ] || [ -f "$(dirname "$(dirname "$b")")/README.txt" ]; then
    # (next to the binary, or one folder up: bin/README.txt for bin/bN/chupathingy)
    local readme="$(dirname "$b")/README.txt"; [ -f "$readme" ] || readme="$(dirname "$(dirname "$b")")/README.txt"
    # (R4-C15: only the line that carries this binary's md5 names its commit - the first other hex token of a line
    # without it was the stale md5, printed as the commit)
    c=$(awk -v m="$m" '{ has = 0; for (i = 1; i <= NF; i++) if ($i == m) has = 1 } has { for (i = 1; i <= NF; i++) if ($i != m && $i ~ /^[0-9a-f]+$/ && length($i) >= 7 && length($i) <= 40) { print $i; exit } }' "$readme")
    if [ -n "$c" ]; then how="$readme (the line with its md5)"
    else c=unknown; how="$readme has no line with its md5"; fi
  fi
  if [ -z "$c" ]; then
    local w=$(cd "$(dirname "$b")/../.." 2>/dev/null && git rev-parse --show-toplevel 2>/dev/null)
    if [ -n "$w" ] && [ "$b" = "$(readlink -f $w/build/linux/chupathingy)" -o "$b" = "$(readlink -f $w/build/linux-asan/chupathingy)" ]; then
      c=$(git -C "$w" rev-parse HEAD); how="HEAD of $w now, binary built $(date -r "$b" '+%F %T')"
      [ -n "$(git -C "$w" status --porcelain --untracked-files=no)" ] && how="$how, worktree has uncommitted changes"
    else c=unknown; how="no BIN_COMMIT and no README line"; fi
  fi
  printf 'binary %s\nmd5 %s\ncommit %s (%s)\nconfig %s\n' "$b" "$m" "$c" "$how" "$(bin_config "$b" $1)"
}
# bin_config PATH GAME (vehphys2, audit M6): the configure.py arguments the binary was built with - BIN_CONFIG_H3/H2, else
# a "config ARGS" line in the README.txt beside it (or one folder up) that also carries its md5, else the
# "configure_args = ..." of the build.ninja of the worktree it was built in; "unknown" if none. LTO changes the
# result: B.3's 03a baseline (--lto off) failed on every --lto thin build of the same source (review vehphys2 section 2)
bin_config() {
  local b=$1 c="" m r w
  c=$BIN_CONFIG_H2; [ "$2" = h3 ] && c=$BIN_CONFIG_H3
  [ -n "$c" ] && { echo "$c"; return; }
  m=$(md5sum < "$b" 2>/dev/null | cut -d' ' -f1)
  for r in "$(dirname "$b")/README.txt" "$(dirname "$(dirname "$b")")/README.txt"; do
    [ -f "$r" ] || continue
    c=$(grep -F "$m" "$r" | grep -o 'config .*' | head -1 | sed 's/^config //')
    [ -n "$c" ] && { echo "$c"; return; }
  done
  w=$(cd "$(dirname "$b")/../.." 2>/dev/null && git rev-parse --show-toplevel 2>/dev/null)
  if [ -n "$w" ] && [ -f "$w/build.ninja" ] && [ "$b" = "$(readlink -f $w/build/linux/chupathingy)" ]; then
    sed -n 's/^configure_args = //p' "$w/build.ninja" | head -1; return
  fi
  echo unknown
}

# play NAME SCEN det-mode inputs-file : one run, trace in runs/NAME/trace.csv
play() {
  local name=$1 scen=$2 dmode=$3 inputs=$4 r=$V/runs/$1
  scenario_env $scen || return 1
  local ticks=${PLAY_TICKS:-${SCEN_TICKS:-$TICKS}}
  local SECS=$((ticks / 2 + 400)); [ -n "$SECS_SET" ] && SECS=$SECS_SET
  local bin=""; [ $GAME = h3 ] && bin=$BIN_H3; [ $GAME = h2 ] && bin=$BIN_H2
  mkdir -p $r
  # (a fresh folder each run - runs/rp-SCENARIO-STAMP/...: nothing to delete; refuse a used one)
  [ -e $r/trace.csv ] && { echo "  $name: $r/trace.csv exists: not run" >> $SUM; return 1; }
  local md5_before=$(md5sum < "$(bin_path $GAME)" | cut -d' ' -f1)
  # (the recording's player: the scripted bot in multiplayer; in a campaign level "look" (turning only), since the bot's
  # A press skips the opening cinematic and a skip is read from the pad, not from the recorded actions: a replay would
  # not skip it)
  local input=(); [ $dmode = record ] && { case $scen in *-guardian*|*-lockout*) input=(HALO_TEST_INPUT=bot:7);; *) input=(HALO_TEST_INPUT=${CAMPAIGN_INPUT:-look:7});; esac; }
  # DEBUG=1: every object's row (objects.csv) and every global random() caller by tick (rng.txt, debug builds that log it)
  [ -n "$SCEN_NOINPUT" ] && input=()
  [ -n "$DEBUG" ] && input+=(HALO_STATE_TRACE_OBJECTS=$r/objects.csv HALO_RNG_LOG=$r/rng.txt)
  input+=($XENV)
  BIN=$bin GAME=$GAME $T/run.sh "$MAP" $SECS $name "${ENVS[@]}" "${input[@]}" \
    HALO_DETERMINISM=$dmode:$inputs HALO_DETERMINISM_HASHES=$r/hashes.txt HALO_DETERMINISM_TICKS=$ticks \
    HALO_DETERMINISM_SEED=1 HALO_STATE_TRACE=$r/trace.csv HALO_STATE_TRACE_LABEL=$scen > $r/exit.txt
  local rows=$(grep -vc '^#' $r/trace.csv 2>/dev/null)
  local md5_after=$(md5sum < "$(bin_path $GAME)" | cut -d' ' -f1)
  echo "  $name: $(cat $r/exit.txt), $(grep -a 'determinism: ' $r/out.log | tail -1 | sed 's/.*determinism: //'), trace rows $rows, binary md5 $md5_before" >> $SUM
  # (R4-C15: the binary hashed before the run and after it - a rebuild meanwhile is a FAIL, not a quiet new md5)
  if [ "$md5_before" != "$md5_after" ]; then echo "  $name: the binary changed during the run ($md5_before -> $md5_after): FAIL" >> $SUM; return 1; fi
}

one() {
  local scen=$1 base=$V/runs/rp-$scen-$STAMP
  echo "== $scen ($MODE, $TICKS ticks)" >> $SUM
  if [ $MODE = check ]; then
    local b=$V/baselines/$scen
    [ -f $b/inputs.bin ] || { echo "  no baseline in $b" >> $SUM; return 1; }
    scenario_env $scen || return 1
    # (as many ticks as the baseline: a 5400-tick baseline checked with 1800 compared a third of it and passed,
    # "only in A: 3600" - review 1209 section 4)
    # (the ticks the recording ran: one per change of the tick column, so a revert's repeated ticks count too)
    local bt=$(grep -v '^#' $b/trace.csv | tail -n +2 | cut -d, -f1 | awk 'NR == 1 || $1 != p { n++ } { p = $1 } END { print n + 0 }')
    echo "  baseline: $(grep -m1 '^commit\|^[0-9a-f]\{40\}' $b/build.txt | cut -c1-80), $bt ticks" >> $SUM
    mkdir -p $base
    bin_info $GAME > $base/build.txt
    sed 's/^/  checked with /' $base/build.txt >> $SUM
    # (vehphys2, audit M6: a check only against a baseline recorded with the same build configuration; a baseline
    # without a config line is checked, with a warning; REPLAY_ANY_CONFIG=1 checks anyway)
    local bconf=$(sed -n 's/^config //p' $b/build.txt | head -1) hconf=$(sed -n 's/^config //p' $base/build.txt | head -1)
    if [ -z "$bconf" ]; then echo "  warning: the baseline records no build configuration (this binary: $hconf)" >> $SUM
    elif [ "$bconf" != "$hconf" ] && [ -z "$REPLAY_ANY_CONFIG" ]; then
      echo "  REFUSED: baseline built '$bconf', this binary '$hconf' (REPLAY_ANY_CONFIG=1 to check anyway): FAIL" >> $SUM; return 1
    fi
    PLAY_TICKS=${TICKS_SET:-$bt} play rp-$scen-$STAMP/replay $scen replay $b/inputs.bin || { echo "  FAIL (run)" >> $SUM; return 1; }
    $DIFF $b/trace.csv $V/runs/rp-$scen-$STAMP/replay/trace.csv > $base/diff.txt 2>&1; local s=$?
    sed 's/^/  /' $base/diff.txt | head -4 >> $SUM
    if [ $s = 0 ] && ! grep -q 'only in A: 0, only in B: 0' $base/diff.txt; then
      echo "  rows differ in number ($(grep -o 'only in A: [0-9]*, only in B: [0-9]*' $base/diff.txt))" >> $SUM; s=1
    fi
    [ $s = 0 ] && echo "  PASS" >> $SUM || echo "  FAIL ($base/diff.txt)" >> $SUM
    return $s
  fi
  mkdir -p $base
  scenario_env $scen || return 1
  # (the binary hashed before the recording, R4-C15: what the baseline records is what ran)
  bin_info $GAME > $base/build.txt
  sed 's/^/  /' $base/build.txt >> $SUM
  local s=0
  play rp-$scen-$STAMP/record $scen record $base/inputs.bin || s=1
  play rp-$scen-$STAMP/replay-a $scen replay $base/inputs.bin || s=1
  play rp-$scen-$STAMP/replay-b $scen replay $base/inputs.bin || s=1
  $DIFF $base/record/trace.csv $base/replay-a/trace.csv > $base/diff-rec-a.txt 2>&1 || s=1
  $DIFF $base/replay-a/trace.csv $base/replay-b/trace.csv > $base/diff-a-b.txt 2>&1 || s=1
  for d in diff-rec-a diff-a-b; do echo "  $d: $(grep -m1 'FIRST DIFFERENCE\|no difference\|no rows' $base/$d.txt)" >> $SUM; done
  if [ $s = 0 ]; then
    echo "  PASS" >> $SUM
    if [ $MODE = baseline ]; then
      mkdir -p $V/baselines/$scen
      # (an earlier baseline is kept as baselines/SCENARIO.old-MMDD-HHMMSS, never overwritten in place)
      if [ -f $V/baselines/$scen/inputs.bin ]; then
        local old=$V/baselines/$scen.old-$STAMP; mkdir -p $old && cp -p $V/baselines/$scen/* $old/ && echo "  previous baseline copied to $old" >> $SUM
      fi
      cp $base/inputs.bin $base/record/trace.csv $base/record/hashes.txt $V/baselines/$scen/
      # (the binary that recorded it - path, md5, commit -, not the verify worktree's HEAD)
      { cat $base/build.txt; echo "recorded $(date -Is), $(grep -vc '^#' $base/record/trace.csv) trace rows, scenario $scen"; } > $V/baselines/$scen/build.txt
      echo "  kept as baselines/$scen" >> $SUM
    fi
  else
    echo "  FAIL (see $base/diff-*.txt)" >> $SUM
  fi
  return $s
}

status=0
PAR=${PAR:-1}; n=0
for scen in "$@"; do
  if [ $PAR -gt 1 ]; then one $scen & n=$((n+1)); [ $((n % PAR)) = 0 ] && wait
  else one $scen || status=1; fi
done
wait
grep -q FAIL $SUM && status=1
cat $SUM
exit $status
