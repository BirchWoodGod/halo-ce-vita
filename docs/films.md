# Films

Films of your last games: with `films.record` on (the default; `films.record = false` or `HALO_FILMS_RECORD=0` turns it off), a game this machine runs alone (split screen, or a game hosted with bots and no other machine in it) is written to `<save root>/films/` as it plays. The newest `films.keep` (25) are kept; a film being written is `<name>.film.part`. Films are a Delta extra: Halo 1 had no theater.

A film is the game's start and every tick's player actions, the shape the original engine's own film playback took (its film playback connection and the network game it began from). It plays only on the build that made it. The recorder only reads the game, so a game plays the same with it on or off.

## The file

The rules are `port/linux/game/film_rules.h` (header only, tested by `tools/test_film_rules.py`); the recorder is `port/linux/game/films.c`.

Numbers in the preamble and the chunk headers are little-endian. A film starts with a 16-byte preamble:

| Bytes | What |
|---|---|
| 0-7 | `HFILM1` and two zero bytes |
| 8-11 | `0x01020304` in the writer's own byte order (a reader of another byte order refuses the film) |
| 12-15 | the version, 1 |

Then chunks, each a 4-byte tag, a 4-byte size and that many bytes. A reader skips a tag it doesn't know, and a chunk cut short ends the film there: what came before it still plays.

| Tag | What |
|---|---|
| `BILD` | the build identity (a string ending in a zero byte), then `sizeof(player_action)` (32), the size of the network game kept in `GAME`, and the player limit |
| `INFO` | 32 bytes: the title (1 Halo 1, 2 Halo 2), the kind (1 a game this machine ran alone, 2 the host's game), the start time (64 bits, Unix), the game's seed, the host rules (bit 0: `network.air_turn_aim`), the game time at the start, the set of files (0 none, 1 Xbox, 2 MCC) |
| `GAME` | the network game it began from, up to its local data: map, game variant, PC options, players, seed |
| `MODE` | the game modes layer's 16 bytes of options |
| `TBLK` | a block of ticks in a row: its first tick, how many, then each tick |
| `END ` | 16 bytes: how many ticks, why it ended (1 the game ended, 2 left, 3 too long, 4 another machine joined), the last state hash (64 bits) |

A tick is a flags byte (bit 0: the queue had an update; bit 1: the players changed; bit 2: a state hash follows), then when the players changed a count (0 for 128) and each player's absolute index, then the 64-bit state hash (the determinism check's hash of the players, objects and scores after the tick, once a second), then each present player's action: a byte of the groups that changed since that player's last action (bit 0 the control flags, bytes 0-3; bit 1 the facing, 4-11; bit 2 the throttle, 12-19; bit 3 the trigger, 20-23; bit 4 the weapon, grenade and zoom, 24-31) and those groups' bytes. A player standing still is one byte a tick.

## Checking

`tools/test_films.py` (needs a build and the Xbox maps, as `tools/test_determinism.py`) records a game with films on and off and checks the hashes match and the film is whole.
