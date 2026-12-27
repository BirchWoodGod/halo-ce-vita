#!/bin/sh
# Chupathingy on the Steam Deck: add this file in Steam (Desktop Mode, Games,
# "Add a Non-Steam Game to My Library", Browse, file type "All Files") and
# play it from Game Mode. The game and its libSDL3.so.0 sit beside it; its
# settings, maps and logs go in ~/.local/share/chupathingyce, as the
# AppImage's do. Arguments are passed on to the game.
HERE="$(dirname "$(readlink -f "$0")")"
# (a zip unpacked by a tool that drops the files' modes)
[ -x "$HERE/chupathingy" ] || chmod +x "$HERE/chupathingy" 2>/dev/null
cd "$HERE" || exit 1
exec "$HERE/chupathingy" "$@"
