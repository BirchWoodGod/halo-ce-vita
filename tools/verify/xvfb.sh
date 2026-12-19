#!/bin/bash
# usage: xvfb.sh start|stop N...   Xvfb :N at 1280x720 (verify uses :891-:899), HOME/XDG in work/verify/env, pid in work/verify/xvfbN.pid
# Configuration (environment, or VERIFY_DIR/verify.env, sourced): VERIFY_DIR (runs/, baselines/, the worktrees h3/ h2/
# or H3_SRC / H2_SRC), MAPS_CE (Halo CE Xbox maps), MAPS_H2 (Halo 2 Xbox maps), MAPS_H3 (Halo 3 360 maps), XVFB.
VERIFY_DIR=${VERIFY_DIR:-$(cd "$(dirname "$0")/../../.." && pwd)}
[ -f "$VERIFY_DIR/verify.env" ] && . "$VERIFY_DIR/verify.env"
V=$VERIFY_DIR
T=$(cd "$(dirname "$0")" && pwd)
X=${XVFB:-Xvfb}
op=$1; shift
mkdir -p $V/env/.cache/mesa $V/env/.config $V/env/.local/share
for n in "$@"; do
  if [ "$op" = start ]; then
    [ -s $V/xvfb$n.pid ] && kill -0 $(cat $V/xvfb$n.pid) 2>/dev/null && continue
    env HOME=$V/env XDG_CACHE_HOME=$V/env/.cache XDG_CONFIG_HOME=$V/env/.config XDG_DATA_HOME=$V/env/.local/share MESA_SHADER_CACHE_DIR=$V/env/.cache/mesa \
      setsid $X :$n -screen 0 1280x720x24 -nolisten tcp > $V/xvfb$n.log 2>&1 < /dev/null &
    echo $! > $V/xvfb$n.pid
  else
    # (kills the recorded pid only while it is still an Xvfb on :N; the pid file is emptied, not deleted)
    p=$(cat $V/xvfb$n.pid 2>/dev/null)
    case "$p" in ''|*[!0-9]*) continue;; esac
    tr '\0' ' ' < /proc/$p/cmdline 2>/dev/null | grep -q "Xvfb :$n " && kill $p
    : > $V/xvfb$n.pid
  fi
done
