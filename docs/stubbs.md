# Stubbs the Zombie

Wideload's Stubbs the Zombie (2005) was built on Halo's engine too.
Chupathingy plays its campaign as a game of its own, listed as **Stubbs the
Zombie (early)**. It's early: some things don't work yet, and we want your
bug reports.

![Stubbs the Zombie in Chupathingy](screenshots/game-stubbs.jpg)

## What you need

- Chupathingy for Windows, Mac or Linux. Stubbs isn't in the console builds
  yet.
- Your Halo Xbox maps, set up as usual
  ([Getting started](play/getting-started.md)).
- Your own copy of Stubbs the Zombie's Xbox maps.

We don't include any Stubbs files, and the game never downloads them.

## Set it up

1. Find your data folder, the one that holds `assets_halo`
   ([where that is](install.md#where-your-files-go)).
2. Make the folder `assets_stubbs/maps` in it.
3. Copy Stubbs's Xbox maps into it, `ui.map` too.
4. Start Chupathingy. It opens the setup screen and asks how you want to
   play. Pick **ASK EACH TIME**, then **Stubbs the Zombie (early)**.

To switch games later, hold **Shift** (or **Back** on a controller) while
Chupathingy starts and pick another one in **PLAY**. **START WITH** picks
the game it starts each time.

Builds before 0.9.3 used a `maps_stubbs` folder. The first start of 0.9.3
moves it to `assets_stubbs/maps`.

## What you can play

- **The campaign.** All twelve levels, in the game's own order, each
  leading to the next. Stubbs's profiles and saved games are kept apart
  from Halo's.
- **Brains and the horde.** Eat a human's brains with the action button.
  Your victims rise as zombies and follow you.
- **The hand.** Throw it with black and drive it. Drive it onto a human
  to possess him. Black again brings you back.
- **Flatulence** with A, the **gut grenade** with the left trigger (press it
  again to set it off), and his **head** with white: roll it, then press
  white again to blow it up. It grows back.
- **Combo blows.** Press melee again after a blow for a lunge, then a
  two-handed blow.
- **Knockouts.** His blows and the zombies' knock a human out for five
  seconds instead of killing him.
- **Limbs.** Tear an arm or the head off a knocked-out human, or one taken
  unawares. Stubbs keeps it as a weapon.
- **Two players** on one screen: TWO PLAYER on the main menu.

## What doesn't work yet

- Some of the levels' script functions do nothing yet, so a few scripted
  moments may not happen.
- No online play: a Stubbs game doesn't host or join, and a Halo game can't
  join a Stubbs game.
- Stubbs isn't on the consoles.

## Report a bug

Post in #bug-reports on the [Discord](https://discord.gg/chupathingy). Put
"Stubbs" in the title, say which level you were on and what you did just
before it went wrong, and send your logs
([Send your logs](play/fixing-problems.md#send-your-logs)).
