#!/bin/bash
# sanitize.sh TAG GAME [RUN...]   the regression games on the AddressSanitizer + UndefinedBehaviorSanitizer builds
# (build/linux-asan/chupathingy, tools/sanitized_build.py --build linux), each in its own private network namespace;
# reports in runs/san-TAG-RUN/{asan,ubsan}.PID. PAR (default 3) runs at once on DISPS (default ":891 :892 :893").
# GAME h3 RUNs: g1 v1 w1 f2 c010 b1 b2 m-custom m-armor m-camp m-forge      GAME h2 RUNs: smoke-<map> sl menu
# no RUN = all of the game's. Then: python3 asan_report.py runs/san-TAG-* > the deduplicated list.
# Configuration (environment, or VERIFY_DIR/verify.env, sourced): VERIFY_DIR (runs/, baselines/, the worktrees h3/ h2/
# or H3_SRC / H2_SRC), MAPS_CE (Halo CE Xbox maps), MAPS_H2 (Halo 2 Xbox maps), MAPS_H3 (Halo 3 360 maps), XVFB.
VERIFY_DIR=${VERIFY_DIR:-$(cd "$(dirname "$0")/../../.." && pwd)}
[ -f "$VERIFY_DIR/verify.env" ] && . "$VERIFY_DIR/verify.env"
V=$VERIFY_DIR
T=$(cd "$(dirname "$0")" && pwd)
TAG=$1; GAME=$2; shift 2
PAR=${PAR:-3}; DISPS=(${DISPS:-:891 :892 :893})
H2_MAPS="00a_introduction 01a_tutorial 01b_spacestation 03a_oldmombasa 03b_newmombasa 04a_gasgiant 04b_floodlab 05a_deltaapproach 05b_deltatowers 06a_sentinelwalls 06b_floodzone 07a_highcharity 07b_forerunnership 08a_deltacliffs 08b_deltacontrol"
if [ $# = 0 ]; then
  if [ $GAME = h3 ]; then set -- g1 v1 w1 f2 c010 b1 b2 m-custom m-armor m-camp m-forge
  else set -- $(for m in $H2_MAPS; do echo smoke-$m; done) sl menu; fi
fi
export ASAN=1 GAME
# (Halo 2's front end and a system link game run out of the 32-bit address space under ASan with a 64 MB quarantine
# and 12-frame allocation stacks: smaller for Halo 2)
Q0=64; M0=12; [ $GAME = h2 ] && { Q0=8; M0=4; }
SL=${SL_SECS:-300}
san_env() {   # $1 = run dir
  echo "ASAN_OPTIONS=detect_leaks=0:halt_on_error=0:log_path=$1/asan:allocator_may_return_null=1:detect_stack_use_after_return=0:quarantine_size_mb=${QMB:-$Q0}:malloc_context_size=${MCS:-$M0}"
  echo "UBSAN_OPTIONS=print_stacktrace=1:report_error_type=1:log_path=$1/ubsan:suppressions=$T/ubsan.supp"
}
one() {   # RUN DISP
  local r=$1 d=$2 N=san-$TAG-$1 R=$V/runs/san-$TAG-$1
  mkdir -p $R; local SE=($(san_env $R))
  local H3NET=(HALO_H3_MENU=0 HALO_NET_ADDRESS=127.0.0.1 HALO_NET_BROADCAST=127.0.0.1)
  local MENU=(HALO_TEST_H3_MENU_STEP_MS=1500 HALO_H3_MENU_LOG=1 HALO_H3_EXPOSURE_INSTANT=1)
  case $r in
    g1)   DISP=$d $T/run.sh "" 300 $N "${SE[@]}" "${H3NET[@]}" HALO_NETWORK_TEST=host:guardian:slayer HALO_TEST_INPUT=bot:2 ;;
    v1)   DISP=$d $T/run.sh "" 300 $N "${SE[@]}" "${H3NET[@]}" HALO_NETWORK_TEST=host:riverworld:slayer HALO_TEST_INPUT=bot:3 ;;
    b1)   DISP=$d $T/run.sh "" 320 $N "${SE[@]}" "${H3NET[@]}" HALO_NETWORK_TEST=host:construct:slayer HALO_NETWORK_TEST_SPLITSCREEN=1 HALO_MPBOTS_COUNT=5 ;;
    b2)   DISP=$d $T/run.sh "" 320 $N "${SE[@]}" "${H3NET[@]}" HALO_NETWORK_TEST=host:cyberdyne:slayer HALO_NETWORK_TEST_SPLITSCREEN=1 HALO_MPBOTS_COUNT=5 ;;
    c010) DISP=$d $T/run.sh 010_jungle 320 $N "${SE[@]}" HALO_H3_RUN=fast ;;
    w1)   local F=$R/follow.txt; : > $F; : > $R/out.log
          ( for i in $(seq 1 1500); do grep -q "h3 water: placed" $R/out.log 2>/dev/null && break; sleep 0.5; done; sleep 2.5
            echo "wait pad1:hold:lt wait wait wait wait wait wait" >> $F ) &
          NO_INIT=1 DISP=$d $T/run.sh "" 240 $N "${SE[@]}" "${H3NET[@]}" HALO_NETWORK_TEST=host:riverworld:slayer HALO_TEST_GAMEPADS=1 \
            HALO_TEST_INPUT=follow:$F HALO_H3_WATER_LOG=1 HALO_H3_WATER_PLACE=400:72:-45:0.0:90 HALO_H3_WATER_PITCH=-12 HALO_H3_WATER_SHOTS=grenade:20:16:5 \
            HALO_SCREENSHOT_DIR=$R/fshots ;;
    f2)   : > $R/saves/private/halo3_profile.txt 2>/dev/null || { mkdir -p $R/saves/private; : > $R/saves/private/halo3_profile.txt; }
          local C="L300:forge camera 0 -4 6 90 -20;L330:forge spawn Fusion Coil;L360:forge drop;L460:forge spawn Mongoose;L490:forge drop"
          C="$C;L520:forge objects;L540:forge budget;L560:forge save Construct AllTest;L580:forge layouts;L700:forge play construct construct_alltest slayer"
          NO_INIT=1 DISP=$d $T/run.sh "" 360 $N "${SE[@]}" HALO_TEST_H3_MENU=w,d,d,a,a "${MENU[@]}" HALO_TEST_COMMANDS="$C" HALO_TEST_COMMANDS_FRONT_END=1 ;;
    m-custom) NO_INIT=1 DISP=$d $T/run.sh "" 150 $N "${SE[@]}" HALO_TEST_H3_MENU=w,d,a "${MENU[@]}" ;;
    m-armor) mkdir -p $R/saves/private; echo "armor:5:3:3:3:0:0:0:0;colors:22:17:0:2:22:2;emblem:38:0:0;appearance:1;" | tr ":;" " \n" > $R/saves/private/halo3_profile.txt
             NO_INIT=1 DISP=$d $T/run.sh "" 170 $N "${SE[@]}" HALO_TEST_H3_MENU=w,s,d,a,d,a "${MENU[@]}" ;;
    m-camp)  NO_INIT=1 DISP=$d $T/run.sh "" 150 $N "${SE[@]}" HALO_TEST_H3_MENU=w,a "${MENU[@]}" ;;
    m-forge) NO_INIT=1 DISP=$d $T/run.sh "" 160 $N "${SE[@]}" HALO_TEST_H3_MENU=w,d,d,a "${MENU[@]}" ;;
    smoke-*) DISP=$d $T/run.sh ${r#smoke-} 200 $N "${SE[@]}" HALO_TEST_INPUT=bot:7 ;;
    menu)    DISP=$d $T/run.sh "" 200 $N "${SE[@]}" HALO_H2_MENU_PATH=splitscreen,!,! HALO_TEST_H2_MENU=start:1 HALO_TEST_INPUT=bot:2 ;;
    sl)   # two machines on one private network: host through the front end, joiner lists and joins (menu round 2's syslink.sh)
          unshare -rn sh -c 'ip link set lo up; exec sleep 100000' & local H=$!; sleep 1
          local C2=(HALO_RESOLUTION=1280x960 HALO_TEST_FRONT_END=1)
          NSPID=$H DISP=$d $T/run.sh "" $SL $N-host "${SE[@]}" "${C2[@]}" HALO_NET_ADDRESS=127.0.0.2 HALO_NET_BROADCAST=127.0.0.3 \
            'HALO_H2_MENU_PATH=systemlink,create_new_game,slayer,!' HALO_TEST_H2_MENU=start:2 > /dev/null &
          local A=$!; sleep 40
          mkdir -p $V/runs/$N-join; local SJ=($(san_env $V/runs/$N-join))
          NSPID=$H DISP=$d $T/run.sh "" $((SL - 40)) $N-join "${SJ[@]}" "${C2[@]}" HALO_NET_ADDRESS=127.0.0.3 HALO_NET_BROADCAST=127.0.0.2 \
            "HALO_H2_MENU_PATH=systemlink,wait,wait,wait,wait,wait,wait,wait,wait,wait,wait,game" > /dev/null
          wait $A; kill $H 2>/dev/null ;;
    *) echo "unknown run $r" ;;
  esac > /dev/null 2>&1
  echo "$r: $(ls $V/runs/$N*/asan.* 2>/dev/null | wc -l) asan, $(ls $V/runs/$N*/ubsan.* 2>/dev/null | wc -l) ubsan logs"
}
n=0
for r in "$@"; do
  one $r ${DISPS[$((n % ${#DISPS[@]}))]} &
  n=$((n+1)); [ $((n % PAR)) = 0 ] && wait
done
wait
