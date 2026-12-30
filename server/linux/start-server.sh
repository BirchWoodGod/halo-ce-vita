#!/bin/sh
# Chupathingy Dedicated Server. Set your playlist and your server's name
# below, save, and run this file: ./start-server.sh
# README.md has the rest.

# the data folder: this file's (maps/, playlists/, admin/, logs/)
cd "$(dirname "$0")" || exit 1

# ---------- your settings

# the playlist, in the playlists folder. With none (put a # before the
# line), the server waits for its setup in the control panel
export HALO_DEDICATED=playlists/free_for_all.txt
# the server's name (15 characters at most)
export HALO_DEDICATED_NAME="My Server"

# players a game takes, and how many it waits for
#export HALO_DEDICATED_MAXIMUM_PLAYERS=16
#export HALO_DEDICATED_MINIMUM_PLAYERS=1
# false: not listed in the in-game Server Browser
#export HALO_DEDICATED_PUBLIC=true
# the control panel: on this machine only by default
# (http://127.0.0.1:8080); another port, an address, or off
#export HALO_DEDICATED_CONTROL=off
# a fixed UDP port for internet play, for a firewall rule
#export HALO_NET_TUNNEL_PORT=2302

# ---------- the end of the settings

exec ./chupathingyce-server "$@"
