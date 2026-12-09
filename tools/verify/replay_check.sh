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
#           h2-03a (03a, intro skipped by a test command, live Marines), h2-01b (retired: empty), all (h3 x2, h2 x3). TICKS=1800 (60 s) by default. BIN_H3/BIN_H2 override the binaries; ASAN=1 the sanitized ones.
#           DISP=:891 (Xvfb from xvfb.sh). PAR=1: scenarios one after another (default), PAR=2.. that many at once.
#           XENV="A=1 B=2": extra environment for every run. DEBUG=1: objects.csv (every object each tick) and rng.txt.
#           BIN_COMMIT=hash: the commit the binary was built from (else read from a README.txt next to the binary: a line
#           "NAME md5 commit ...", else the worktree's HEAD when it is the worktree's own build, marked so).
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
[ "$1" = all ] && set -- h3-guardian h3-sierra h2-lockout h2-01a-cage h2-03a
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
    h2-03a)      GAME=h2; MAP=03a_oldmombasa; ENVS=("HALO_TEST_COMMANDS=L60:@skip") ;;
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
  if [ -n "$BIN_COMMIT" ]; then c=$BIN_COMMIT; how="BIN_COMMIT"
  elif [ -f "$(dirname "$b")/README.txt" ]; then
    c=$(awk -v n="$(basename "$b")" -v m="$m" '$1==n { for (i=2; i<=NF; i++) if ($i != m && $i ~ /^[0-9a-f]+$/ && length($i) >= 7 && length($i) <= 40) { print $i; exit } }' "$(dirname "$b")/README.txt")
    how="README.txt next to the binary"
    grep -q "^$(basename "$b") .*$m" "$(dirname "$b")/README.txt" 2>/dev/null || how="$how (its md5 is not on that line)"
  fi
  if [ -z "$c" ]; then
    local w=$(cd "$(dirname "$b")/../.." 2>/dev/null && git rev-parse --show-toplevel 2>/dev/null)
    if [ -n "$w" ] && [ "$b" = "$(readlink -f $w/build/linux/chupathingy)" -o "$b" = "$(readlink -f $w/build/linux-asan/chupathingy)" ]; then
      c=$(git -C "$w" rev-parse HEAD); how="HEAD of $w now, binary built $(date -r "$b" '+%F %T')"
      [ -n "$(git -C "$w" status --porcelain --untracked-files=no)" ] && how="$how, worktree has uncommitted changes"
    else c=unknown; how="no BIN_COMMIT and no README line"; fi
  fi
  printf 'binary %s\nmd5 %s\ncommit %s (%s)\n' "$b" "$m" "$c" "$how"
}

# play NAME SCEN det-mode inputs-file : one run, trace in runs/NAME/trace.csv
play() {
  local name=$1 scen=$2 dmode=$3 inputs=$4 r=$V/runs/$1
  scenario_env $scen || return 1
  local ticks=${PLAY_TICKS:-${SCEN_TICKS:-$TICKS}}
  local SECS=$((ticks / 2 + 400)); [ -n "$SECS_SET" ] && SECS=$SECS_SET
  local bin=""; [ $GAME = h3 ] && bin=$BIN_H3; [ $GAME = h2 ] && bin=$BIN_H2
  mkdir -p $r; rm -f $r/trace.csv $r/hashes.txt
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
  echo "  $name: $(cat $r/exit.txt), $(grep -a 'determinism: ' $r/out.log | tail -1 | sed 's/.*determinism: //'), trace rows $rows" >> $SUM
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
    bin_info $GAME | sed 's/^/  checked with /' >> $SUM
    mkdir -p $base
    PLAY_TICKS=${TICKS_SET:-$bt} play rp-$scen-$STAMP/replay $scen replay $b/inputs.bin
    bin_info $GAME > $base/build.txt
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
  bin_info $GAME | sed 's/^/  /' >> $SUM
  play rp-$scen-$STAMP/record $scen record $base/inputs.bin
  play rp-$scen-$STAMP/replay-a $scen replay $base/inputs.bin
  play rp-$scen-$STAMP/replay-b $scen replay $base/inputs.bin
  local s=0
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
      { bin_info $GAME; echo "recorded $(date -Is), $(grep -vc '^#' $base/record/trace.csv) trace rows, scenario $scen"; } > $V/baselines/$scen/build.txt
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
