# Replacing the game's own art

A mod can replace some of Chupathingy's own art, not just a map's tags. Today
that's the medal icons: the ones on your HUD and in the Delta Guide's
SERVICE RECORD. Fonts, HUD buttons and menu art may follow.

It only changes what you see. The site, your stats and other players still
see the game's own medals.

## The folder

Put an `assets` folder in your mod, beside (or instead of) its `tags`
folder. Inside it, `medals` holds one PNG per medal, named after the medal's
key from the list below:

```
mods/
  my_medals/
    mod.toml
    assets/
      medals/
        double_kill.png
        triple_kill.png
        killing_spree.png
```

`mods` is the folder beside `assets_halo` in your data folder (on Android,
`/sdcard/Android/data/dev.horrible.chupathingyce/files/mods`). A `mod.toml`
is needed, and can be one line: `name = "My medals"`. A `.zip` or `.pk3` mod
with the same `assets/medals/` inside works too.

- **Any size works.** The game scales each picture to fit its medal, keeps
  its shape and its transparency. 256 by 256 is plenty.
- **Only the ones you have.** A medal without a file keeps the game's own.
- **Load order.** If two mods have the same medal, the one loaded later
  wins, the same as for tags ([mods.md](mods.md#the-load-order)).
- **A file that doesn't work** (not a PNG, cut short, over 16 MB or 4096
  pixels a side) is skipped, the game's own medal is shown, and
  `logs/debug.txt` says why. A file whose name isn't a medal's is listed there too.
- **To see changes,** restart the game, start another local game, or run
  `mods_reload` at the console.
- **To turn it off,** turn off MODS FOLDER (`game.mods`), or turn the mod off
  in `mods/load_order.toml`.

## From SVG

The game reads PNG. If your medals are SVGs, `tools/medal_pack.py` makes
the mod from them. It needs `rsvg-convert` (librsvg: `brew install librsvg`
on macOS, `sudo apt install librsvg2-bin` on Debian and Ubuntu):

```
python3 tools/medal_pack.py my_svgs/ "<data folder>/mods/my_medals"
```

Name each file after its medal. The names are matched loosely, so
`Double Kill.svg`, `double-kill.svg` and `double_kill.svg` all work. PNGs in
the same folder are copied as they are. It tells you which files it
couldn't match, with the closest names, and writes a `mod.toml` if the mod
has none. `python3 tools/medal_pack.py --keys` prints the list below.

## The medals' keys

<!-- medal keys: tools/medal_pack.py --docs -->

| Key | Medal | Earned for |
| --- | --- | --- |
| `victory` | Victory | Won the game |
| `perfection` | Perfection | Won without dying once |
| `flawless` | Flawless | Finished the game without dying |
| `most_kills` | Most Kills | More kills than anyone in the game |
| `wingman` | Wingman | More assists than anyone in the game |
| `multikill` | Multi Kill | Kills close together, counted by the game |
| `flag_capture` | Flag Capture | Brought the enemy flag home |
| `flag_return` | Flag Return | Returned your team's flag |
| `bomb_goal` | Goal | Scored with the bomb |
| `bomb_carrier_kill` | Carrier Kill | Killed the bomb carrier |
| `ball_hunter` | Ball Hunter | Killed the ball carrier |
| `ball_hog` | Ball Hog | Held the ball longest |
| `hill_king` | Hill King | Held the hill longest |
| `lap_leader` | Lap Leader | Most laps in the race |
| `betrayal` | Betrayal | Killed a teammate |
| `suicide` | Suicide | Killed yourself |
| `double_kill` | Double Kill | Two kills in quick succession |
| `triple_kill` | Triple Kill | Three kills in quick succession |
| `killtacular` | Killtacular | Four kills in quick succession |
| `killtrocity` | Killtrocity | Five kills in quick succession |
| `killing_spree` | Killing Spree | Five kills without dying |
| `killing_frenzy` | Killing Frenzy | Ten kills without dying |
| `running_riot` | Running Riot | Fifteen kills without dying |
| `rampage` | Rampage | Twenty kills without dying |
| `beat_down` | Beat Down | A melee kill |
| `assassin` | Assassin | Killed an enemy from behind |
| `sniper_kill` | Sniper Kill | A kill with the sniper rifle |
| `grenade_stick` | Stuck | Stuck an enemy with a plasma grenade |
| `splatter` | Splatter | Ran over an enemy |
| `killjoy` | Killjoy | Ended an enemy's spree of five or more |
| `from_the_grave` | From the Grave | A kill after dying, from a grenade or rocket already on its way |
| `killimanjaro` | Killimanjaro | Six kills in quick succession |
| `killtastrophe` | Killtastrophe | Seven kills in quick succession |
| `killpocalypse` | Killpocalypse | Eight kills in quick succession |
| `killionaire` | Killionaire | Nine or more kills in quick succession |
| `untouchable` | Untouchable | Twenty-five kills without dying |
| `invincible` | Invincible | Thirty kills without dying |
| `inconceivable` | Inconceivable | Thirty-five kills without dying |
| `unfriggenbelievable` | Unfriggenbelievable | Forty kills without dying |
| `sniper_spree` | Sniper Spree | Five sniper rifle kills without dying |
| `sharpshooter` | Sharpshooter | Ten sniper rifle kills without dying |
| `shotgun_spree` | Shotgun Spree | Five shotgun kills without dying |
| `open_season` | Open Season | Ten shotgun kills without dying |
| `splatter_spree` | Splatter Spree | Five splatters without dying |
| `vehicular_manslaughter` | Vehicular Manslaughter | Ten splatters without dying |
| `stick_spree` | Stick Spree | Five plasma grenades stuck without dying |
| `first_strike` | First Strike | The first kill of the game |
| `revenge` | Revenge | Killed the player who killed you last |

<!-- end of medal keys -->
