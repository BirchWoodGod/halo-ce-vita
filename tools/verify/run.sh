#!/bin/bash
# usage: GAME=h3|h2 run.sh MAP SECONDS RUNNAME [extra env...]   (local tests only; the game data read in place, never copied)
# One game run of the verify builds, always in its own private network namespace (unshare -rn: loopback only, plus a
# dummy eth0 for Halo 2's system link), HOME/XDG/Mesa/DXVK caches in runs/NAME/home, HALO_DUMP_URL to a dead port.
# BIN= the binary (default: the worktree's build/linux/chupathingy; ASAN=1: build/linux-asan/chupathingy).
# VIDEO=x11 (default, DISP=:891) or dummy. WRAP= a command put before the binary. MAP "" = no init.txt.
# Configuration (environment, or VERIFY_DIR/verify.env, sourced): VERIFY_DIR (runs/, baselines/, the worktrees h3/ h2/
# or H3_SRC / H2_SRC), MAPS_CE (Halo CE Xbox maps), MAPS_H2 (Halo 2 Xbox maps), MAPS_H3 (Halo 3 360 maps), XVFB.
# Settings: each run its own config.toml, runs/NAME/saves/config.toml (HALO_CONFIG_PATH), which the game makes with the
# build's defaults; CONFIG=<file> copies a test's own settings there first. (Without it every run of a binary read and
# wrote the one config.toml beside that binary: a setting one run changed - the lobby's bot skill, a menu's difficulty -
# changed the games of every later run of it, and a replay of the same input went another way. HALO_CONFIG_PATH is read
# by every build but a release build.)
VERIFY_DIR=${VERIFY_DIR:-$(cd "$(dirname "$0")/../../.." && pwd)}
[ -f "$VERIFY_DIR/verify.env" ] && . "$VERIFY_DIR/verify.env"
V=$VERIFY_DIR
T=$(cd "$(dirname "$0")" && pwd)
GAME=${GAME:-h3}
MAP=$1; SECS=$2; RUN=$V/runs/$3; shift 3
if [ -z "$BIN" ]; then
  if [ -n "$ASAN" ]; then S=${H3_SRC:-$V/h3}; [ $GAME = h2 ] && S=${H2_SRC:-$V/h2}; BIN=$S/build/linux-asan/chupathingy; else S=${H3_SRC:-$V/h3}; [ $GAME = h2 ] && S=${H2_SRC:-$V/h2}; BIN=$S/build/linux/chupathingy; fi
fi
mkdir -p "$RUN/home/.cache/mesa" "$RUN/home/.config" "$RUN/home/.local/share" "$RUN/data" "$RUN/saves/private"
[ -n "$CONFIG" ] && [ ! -e "$RUN/saves/config.toml" ] && cp "$CONFIG" "$RUN/saves/config.toml"
[ -e "$RUN/data/maps" ] || ln -s ${MAPS_CE:?MAPS_CE} "$RUN/data/maps"
if [ $GAME = h3 ]; then
  [ -e "$RUN/data/maps_halo3" ] || ln -s ${MAPS_H3:?MAPS_H3} "$RUN/data/maps_halo3"; MODE=halo3
  EXTRA=(HALO_H3_START_MISSION="$MAP" HALO_WINDOW_SIZE=${WSIZE:-1280x720})
else
  [ -e "$RUN/data/maps_halo2" ] || ln -s ${MAPS_H2:?MAPS_H2} "$RUN/data/maps_halo2"; MODE=halo2
  EXTRA=(HALO_RESOLUTION=1280x720)
fi
[ -n "$MAP" ] && [ -z "$NO_INIT" ] && echo "map_name $MAP" > "$RUN/data/init.txt"
cd "$RUN"
# NSPID=<pid>: join that process's private namespace instead (two machines on one private network: system link)
if [ -n "$NSPID" ]; then PRE=(nsenter -U -n -t "$NSPID" --preserve-credentials)
else PRE=(unshare -rn /bin/bash -c '/usr/bin/ip link set lo up; /usr/bin/ip link add eth0 type dummy 2>/dev/null; /usr/bin/ip addr add 10.9.0.1/24 dev eth0 2>/dev/null; /usr/bin/ip link set eth0 up 2>/dev/null; exec "$@"' _); fi
"${PRE[@]}" \
  env -i PATH=/usr/bin:/bin HOME="$RUN/home" XDG_CACHE_HOME="$RUN/home/.cache" XDG_CONFIG_HOME="$RUN/home/.config" \
  XDG_DATA_HOME="$RUN/home/.local/share" MESA_SHADER_CACHE_DIR="$RUN/home/.cache/mesa" DXVK_STATE_CACHE_PATH="$RUN/home/.cache" \
  HALO_DATA_ROOT="$RUN/data" HALO_SAVE_ROOT="$RUN/saves" HALO_CONFIG_PATH="$RUN/saves/config.toml" \
  HALO_UPDATE_AUTO=false HALO_DISCORD_APPLICATION= HALO_CRASH_REPORTS=no HALO_NET_ONLINE=false \
  HALO_NET_LIST_GAMES=false HALO_NET_REPORT_GAMES=false HALO_NET_BROWSER= HALO_NET_JOIN_FROM_CLIPBOARD=false \
  HALO_NET_ALLOW_UPNP=false HALO_NET_MAPS_URL= HALO_DEDICATED_PUBLIC=false HALO_DUMP_URL=http://127.0.0.1:9/upload \
  "${EXTRA[@]}" ASAN_OPTIONS="${ASAN_OPTIONS:-}" UBSAN_OPTIONS="${UBSAN_OPTIONS:-}" \
  SDL_VIDEO_DRIVER=${VIDEO:-x11} DISPLAY=${DISP:-:891} SDL_AUDIO_DRIVER=dummy "$@" \
  timeout -s INT -k 20 "$SECS" $WRAP "$BIN" --mode $MODE > "$RUN/out.log" 2>&1
echo "exit $?"
