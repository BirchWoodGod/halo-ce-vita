# Map kinds

Each map the game loads is decided once, as it opens, to be of one or more
kinds (`port/common/content/game/map_kind.c`). Everything that plays one kind its own
way reads that one value. Before, each part decided for itself from the
cache's version, OpenSauce's header, the MCC loader's state, the downloaded
list or the mode, each at its own time.

A map is often of several kinds at once. An SPV3 level is a Custom Edition
map, an OpenSauce map and an SPV3 one.

## The kinds

| Kind | What makes a map one |
| --- | --- |
| Xbox | An Xbox cache: the game's own maps, a map pack's, Stubbs'. |
| Custom Edition | A Halo PC Custom Edition cache (version 609). |
| HaloMD | A Halo PC retail cache (version 7), as HaloMD's maps are. |
| MCC | A map the MCC loader loads (`assets_halo/mcc`). |
| OpenSauce | A Halo PC cache with OpenSauce's header at 0x70. Not on the consoles, which play these maps as Custom Edition maps. |
| Chimera Lua | A Halo PC cache with a Chimera Lua script of its own in its header (its address at 0x310, its size at 0x314). |
| Map pack | A map from a pack's folder (`assets_halo/<pack>`). |
| Downloaded | A map downloaded from a server. |
| SPV3 | Any map played in SPV3 mode. |
| Stubbs | Any map played in Stubbs mode. |
| Shadowrun | Any map played in Shadowrun mode. |

The log names each map's kinds as it loads: `map kind: b30: xbox`,
`map kind: spv3a10@ce: custom edition, opensauce, spv3`.

## Who reads which

| Kind | Read by |
| --- | --- |
| Custom Edition, HaloMD | The Custom Edition loader and tag cache, tag reads, bitmap formats, Halo PC script behavior, Twiddlings' address table for Lua scripts (`cache_file_tags_are_ce`). |
| HaloMD | The loader's messages. |
| OpenSauce | The OpenSauce module: its tag layout, post-processing, script functions and globals, actor transforms, BSP sets, HUD and widget extensions (`opensauce_map_active`). |
| MCC | Every MCC path: scripts, HUD, campaign, network (`mcc_cache_tags_loaded`). |
| Chimera Lua | Nothing: the Lua layer reads a map's own script from the map's header itself (`lua_scripting.c`). |
| Downloaded | Map scripts: a downloaded map's may call and set less. |
| SPV3, Stubbs, Shadowrun | Their modes (`spv3_mode_active`, `stubbs_mode_active`, `shadowrun_mode_active`), which are on for the whole run. |

`cache_file_tags_are_ce`, `opensauce_map_active` and `mcc_cache_tags_loaded`
stay as the names the code calls, and each one now reads the map's kind.

## The modes' hooks

The map code (`map_kind.c`, `map_families.c`, `map_packs.c`,
`ce_map_checks.c`, `ce_resources.c`, `tag_validate.c`) never asks a mode by
name. Each mode fills in a `struct map_kind_mode` (`map_kind.h`) with what it
changes, and registers it once at the start of `main` (`shell_xbox.c`),
before anything lists or opens a map. They're asked in the order they
registered: SPV3, OpenSauce, Stubbs, Shadowrun. A hook a mode leaves out changes
nothing.

| Mode | What it hooks |
| --- | --- |
| SPV3 (`spv3_mode.c`) | On while SPV3 mode is. Its maps first (`assets_halo/spv3`), its own resource maps, its menus (`ui.yelo`). |
| OpenSauce (`opensauce_map.c`) | Its header. A mod's maps and resource maps first, `assets_halo/os` after Custom Edition's places and in the campaign's lists, local-only maps, a mod's menus. The tag cache's size, a Custom Edition map's checks (its header's asks, the online rule, the survey), the mod data set and the resource misses. |
| Stubbs (`stubbs_mode.c`) | On while Stubbs mode is. Its tag layout, its animation data, and its campaign kept out of the packs' list. |
| Shadowrun (`shadowrun_mode.c`) | On while Shadowrun mode is. Whether its maps are there, and its levels kept out of the packs' campaign list. |

## How long a kind lasts

A map's kinds stand from its open until the next map opens. The OpenSauce
and MCC kinds are the exception: each ends when its module lets go of the
map as it unloads, as those checks always did.

## Who wins where two families meet

On Halo PC, Chimera and OpenSauce were made apart, and a map that needed both
could have them step on each other. Here both run on the same game, so each
place they meet has one rule. SPV3 is the case that matters most: its levels
are OpenSauce maps, and its HUD, legs and skulls are Chimera scripts.

**Script functions.** A name is looked up in this order, and the first
family that has it answers:

1. MCC's, on an MCC map only. `bit_test` returns a long there, and
   `player_effect_set_max_vibrate` is `player_effect_set_max_rumble`.
2. While a Chimera script's `execute_script` runs, the Lua layer's own two
   sets (`lua_scripting.c`'s `lua_scripting_hs_function_find`): first its
   stand-ins for OpenSauce's functions, on an OpenSauce map and only for a
   name the OpenSauce module doesn't have; then Halo PC's functions that
   only scripts call (`set_digital_forward_throttle` and the like).
3. Stubbs', in Stubbs mode only.
4. OpenSauce's, on an OpenSauce map only. `bit_test` returns a boolean
   there. A name both OpenSauce and Halo have, as `physics_get_gravity`, is
   OpenSauce's on its maps: it gives the gravity itself, not Halo's scale.
5. Halo's own.

MCC and OpenSauce are never on the same map, so their versions of `bit_test`,
`bit_toggle`, `abs_real`, `physics_set_gravity` and
`objects_distance_to_object` never meet.

A Chimera script's `execute_script` uses the same lookup as the map's own
scripts. On an OpenSauce map, OpenSauce's functions are the OpenSauce
module's, the same ones the map's scripts call. The Lua layer's own versions
of a few of them (`lua_opensauce.c`) only stand in for one the module doesn't
have. The module has every one of them now, so they are never used.

**Script globals.** Halo's own globals come first, then the map's, then
OpenSauce's on its maps. `f0` to `f5` are one set of values: what a map's script
sets, a Chimera script reads through Twiddlings at OpenSauce's addresses for
them, and the other way around.

**Post-processing.** There is one post-processing state per map, the
OpenSauce module's, and it's the one that's drawn. The map's scripts and a
Chimera script's `pp_*` calls both change it. Within a tick, the map's scripts
run first and a Chimera script's `tick` callback runs after them (its
`pretick` before them), so a script's change in `tick` is what that tick
draws. Turning off `display.opensauce_effects` hides it whatever
either one sets.

**HUD.** OpenSauce's HUD rules (its gelo flags: hiding health, shields and
the motion sensor while zoomed) apply to the HUD's meters, whatever tags a
Chimera script has changed them to. A Chimera script's `hud_message` and
`draw_text` text is the script's own: those flags never hide it, as
Chimera's text on Halo PC was never hidden by OpenSauce's.

**First-person legs.** A map whose scripts draw legs (SPV3's `fp_legs.lua`)
draws its own. The game has no first-person legs of its own yet, so there
are never two pairs. On `spv3b30_evolved`, SPV3's script
logs `invalid tag in spawn_object` once and draws no legs. That map has no
legs tag for its player (SPV3's other levels do), and Chimera gives the same
error there.

**Gravity.** `physics_set_gravity` scales the game's gravity on OpenSauce's
maps (put back when the map unloads), and MCC's on MCC maps.
