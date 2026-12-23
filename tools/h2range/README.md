# Halo 2 test range

A lab for checking AI, weapons, damage, hit registration and vehicles the same way in this engine and in the real
Halo 2 engine (the H2EK's `halo2_tag_test`), so every comparison is apples to apples.

TEST BUILDS ONLY. The range is compiled out of release and Vita builds (`HALO_RELEASE`, `HALO_VITA`):
`port/linux/game/halo2/h2_range.c` and its hooks (`source/items/projectiles.c`, `source/objects/damage.c`,
`source/game/player_control.c`, `source/hs/hs_runtime.c`, `port/linux/game/halo2/h2_ai.c`, `source/main/main.c`) are
all behind that guard. Nothing is written to a map and nothing is converted: a layout is a plain text file of
names and polar positions (no Bungie data) that is applied at run time on top of a loaded MCC map, spawning
the level's own actors, weapons and vehicles by tag name. The real-engine side (a runner that drives the H2EK's
tag test with the same layouts and scripts) is not part of this repository; `compare.py` reads its results.

## Files

| path | what |
|---|---|
| `layouts/*.txt` | layouts (below). `hit_test` = sniper Jackals at 10 / 20 / 40 wu + Elites; `ai_fight` = Marines vs Elites |
| `tests/first_uses.txt` | the test script of the first uses: sniper Jackal hit registration, BR on an Elite's shield, Ghost crashes |
| `tests/jackal_shield.txt`, `tests/ai_fight.txt` | BR / carbine at the Jackals with the arm shield; Marines vs Elites |
| `compare.py` | `compare.py OURS.jsonl REAL.jsonl [-o table.md]`: one row per test and measure, ratio ours / real |

## Layout format

    # comment
    origin player                      # the lane origin is where the player stands when the layout is loaded (default)
    origin X Y Z YAW                   # or an absolute place of the map, YAW in degrees (a map-specific line: ours only)
    actor NAME CHARACTER WEAPON DIST BEARING [team=covenant|human|player|flood|sentinel] [group=G] [face=player|away|DEG] [rank=regular|major]
    weapon NAME WEAPON-TAG DIST BEARING
    vehicle NAME VEHICLE-TAG DIST BEARING [face=DEG]
    unit NAME BIPED-TAG DIST BEARING [team=covenant|human|...] [face=DEG]   (ours only) a bare biped, no AI: a multiplayer
                                       map's own player biped (`spartan_mp`) as a target that stands still; team= makes it an
                                       enemy of the player, so that his aim assist takes it as it takes an enemy player

DIST is wu from the origin, BEARING degrees left of the origin's facing; an actor faces the origin unless `face=`.
`rank=` pins the character's rank (the squad's "major upgrade": regular = none, the default; major = all). Unpinned, Halo 2
places the major character by chance (an `elite` comes up as `elite_major`, 105/45 instead of 70/30; a `jackal` as
`jackal_major`, 60 instead of 40), which made the real range's fractions read as 2/3 of the damage now and then.
Both engines pin it (ours: the carrier squad's major upgrade; the real side: the overlay sets the squad's upgrade field).
CHARACTER is a campaign character's tag name (`jackal`, `jackal_sniper`, `grunt_heavy`, `elite_zealot`, `marine_odst`,
`hunter`, `bugger` ...) and WEAPON a weapon tag name (`*` = the character's own); both must be a (character, weapon)
the loaded map's own squads use (`@range_variants` lists them). Weapons and vehicles match on a tag-name part
(`ghost`, `battle_rifle`), a Halo 2 (`h2\`) tag first.

Characters a map does not carry are reported (`range: MISSING name: no actor variant ...`), never faked. A map carries
the characters its squads use: `05a_deltaapproach` has Grunts (all ranks), Jackals (incl. `jackal_sniper` + `jackal_major`),
Elites (all ranks), Marines (+ ODST, female), Bugger and vehicles Ghost / Warthog / Scorpion / Wraith / Banshee /
Phantom / Pelican; `03a_oldmombasa` adds the Hunter; Brutes, Flood and the rest are in the later campaign maps
(run `@range_variants` and `@range_tags vehi` on each map to see). Multiplayer maps carry
no campaign characters.

## Test script (one grammar, both engines)

    log on|off                          per-round/per-pull lines (ours: range-rounds.tsv and the game log)
    load LAYOUT                         spawn a layout (ours: ends the level's scripts, erases its AI, makes the player deathless
                                        with infinite ammo, moves it to the origin); the real-engine runner reads the same file
    wait TICKS                          30 ticks = 1 s
    fire WEAPON TARGET PULLS [ttk] [aim=center|head|feet] [off=DEG]     tap the trigger PULLS times at a layout actor
                                        (off=: the aim DEG degrees left of it from the player's camera, - right: shots that should miss)
    ai GROUP-A vs GROUP-B [SECONDS] [ai=off]                  two groups fight (ai=off: braindead)
    crash VEHICLE SPEED fwd|down        a vehicle dropped from 5 wu (down) or driven at the nearest wall (fwd) at SPEED wu/s
    stand X Y Z YAW / sight / scan R S / variants / tags GROUP [FILTER]   (ours only) place the player, how far a level shot goes,
                                        find level open ground, list the level's actors, list tags
    watch NAME|@SQUAD SECONDS [see=S] [flee=S] [unflee=S] [kill=S] [other=SQ kill2=S] [every=T]   one layout actor (alone) or a level squad (its own orders and
                                        zones) over time: a row every T ticks to range-track.tsv - place, horizontal speed, (ours) animation,
                                        frame, action, combat status, fire state, emotions; the player made known at S, ai_debug_flee_always
                                        on/off, killed. Both engines log the voices: ours each vocalization chosen and its Halo 2 line ("-":
                                        none), the real runner the tag test's ai_dialogue_log_dump counts per phase
    fight SECONDS SQUAD...              level squads placed together, left to fight (voices + living counts every 5 s), erased
    hs LINE                             a console line
    exit

Special behaviours (behav10, `tests/behav_*.txt`): `watch` takes `shoot2=S` too (the other squad SHOT dead at second S - sniper
rounds by no one, `damage_object`; the real engine's Grunts ignore an `ai_kill` of their leaders). Ours writes to range-track.tsv
in `watch` and `fight` an `anim` row for every animation an actor starts that is not plain locomotion (base and action channel:
dives, evades, surprises, throws, gestures, melee, flee/panic/stunned modes) and a `stat` row for each behaviour decision
(`RANGE_STAT` in source/ai: grenade decisions and throws, dives, evades, surprises, leader-dead retreats, cower begins and
"cower" lines, gestures), and in `fight` each squad's median distance to its nearest enemy every 5 s (`distance`). The
real-engine runner writes `grenades`/`thrown` rows (each squad's grenades, `unit_get_total_grenade_count`) and the same
`distance` rows.

`fire`: per pull the damage the target took is sampled (shield and body, as a share of the maximum), because the real
engine has no per-round log in AI mode. `rate` (default) tops the target up when its shield/body runs low; `ttk` does not
and ends when it dies. Ours also counts rounds (`projectile_new` by the player), where each struck (target / other object /
bsp), and for each hit the collision region and material.

Direct commands (HALO_TEST_COMMANDS): `@range_load L`, `@range_fire W T N [ttk] [aim=..] [interval=..]`, `@range_ai A vs B [S] [ai=off]`,
`@range_crash V S fwd|down`, `@range_log on|off`, `@range_run SCRIPT`, `@range_variants [F]`, `@range_tags G [F]`, `@range_scan [R [STEP]]`,
`@range_sight [YAW]`, `@range_summary`. (A non-empty command list is needed for the harness's `@weapon` to run: `L99999999:@pos`.)

Aim and hit registration (`tests/aim_mp.txt`, layout `aim_coagulation`, on Coagulation in a local Slayer game with one
peaceful bot): each `fire` logs whether the level stands between the camera and the aim point, and its result counts
`assisted` (rounds the player's aim assist had the target for), `hidden` (rounds fired with no part of the target -
head, middle, feet - in the camera's sight) and `hidden_hits` (those that struck it anyway: a hit through a wall).

## Our engine

    python3 configure.py --halo2 && ninja macos        # or the Linux build; a test build (not --release)
    HALO_H2_RANGE_SCRIPT=tools/h2range/tests/first_uses.txt HALO_H2_RANGE_LAYOUTS=tools/h2range/layouts \
        HALO_H2_RANGE_OUT=out-first HALO_TEST_COMMANDS="L99999999:@pos" <the game>

Run it with its own data root and home folder, on a Halo 2 campaign level (`05a_deltaapproach` for most layouts).
Headless: `SDL_VIDEODRIVER=offscreen SDL_AUDIODRIVER=dummy`. The range skips a level's opening cinematic and starts 5 s in.
Results go to `HALO_H2_RANGE_OUT`: `range-results.jsonl` (one JSON object per test) and `range-rounds.tsv` (shots: tick,
projectile, what it struck, region, material, node, distance; damage: tick, effect, shield/body before -> after, region,
material; pulls).

## The real engine

The real-engine runner builds an overlay of the same layout around a beach flag on Zanzibar (heading 80 deg): one squad
per actor at its polar place, a flag `g_NAME` per actor, the characters and weapons the layout names. The AI runs without
a game engine, the player is deathless with a bottomless clip, and shots at the real Elite and Jackal are measured from
`unit_get_shield` / `unit_get_health` after each tap. Its results use the same JSON lines, so `compare.py` takes both.

## First results (Nov 9 2026)

* A stationary sniper Jackal (no shield) is hit and hurt by every BR / carbine tap in our engine at 10 / 20 / 30 wu; the real engine's taps hurt it 50-80% of the time.
* In ours a BR round that hits a Jackal with the arm shield (`jackal`, `jackal_major`) registers and deals 0 to shield and body (36/36 rounds, 60 -> 60); the real engine kills
  the plain Jackal in 3 BR taps. (`tests/jackal_shield.txt`)
* BR on an Elite's shield: 6.0 a round on torso/limbs in both engines; the real engine takes 4.0 for hits in the head band, ours 6.0 everywhere.
* Ghost crash: ours takes 0.53-0.65 of the real body damage at 20 wu/s (none at 10 wu/s dropped); different surfaces, a lead only.

## Caveats (read before quoting a number)

* The arenas differ: ours is a level's open ground (`05a_deltaapproach`), the real one Zanzibar's beach. Hit registration and
  per-hit damage do not depend on it; anything that does (crash into a wall, fights) does.
* Our `unit_get_shield`-style numbers are exact per round; the real ones are per tap, divided by the rounds a tap fires
  (BR 3, carbine 1) where a per-round figure is quoted.
* The real engine's bullets meet an AI actor ~0.85 wu above the height `objects_distance_to_position` reports for it, so the real-engine runner sweeps the aim height (one tap per
  height, lowest that registers = body) at every test; `aim_landed` in its results says whether the sweep found it, and a test where it did not is not a hit rate.
* The real beach takes no actor 31-44 wu out and has a rock right of its line: real layouts use bearings >= 0 and distances <= 30 (45 works at +20..+60).
* Ours: BR rounds expire between 40 and 45 wu.
