<p align="center"><img src="docs/icon-160.png" width="120" alt=""></p>

<h1 align="center">Chupathingy</h1>

<p align="center"><b>Halo CE: Ported for Everyone.</b></p>

<p align="center">
<img src="docs/badges/windows.svg" alt="Windows">
<img src="docs/badges/macos.svg" alt="Mac">
<img src="docs/badges/linux.svg" alt="Linux">
<img src="docs/badges/steam-deck.svg" alt="SteamOS">
<img src="docs/badges/android.svg" alt="Android">
<img src="docs/badges/freebsd.svg" alt="FreeBSD">
</p>

<p align="center">
<sub>In testing</sub><br>
<img src="docs/badges/xbox.svg" alt="Xbox">
<img src="docs/badges/xbox-360.svg" alt="Xbox 360">
<img src="docs/badges/wii-u.svg" alt="Wii U">
<img src="docs/badges/switch.svg" alt="Switch">
</p>

<p align="center">
<sub>Community ports</sub><br>
<img src="docs/badges/playstation.svg" alt="PSP, Vita, PS3, PS4, PS5">
<img src="docs/badges/xbox-series.svg" alt="Xbox Series">
</p>

<p align="center">
<a href="https://github.com/ChupathingyCE/chupathingyce/releases/latest">Download</a> ·
<a href="https://chupathingy.org">chupathingy.org</a> ·
<a href="https://stats.chupathingy.org">Games online now</a> ·
<a href="https://discord.gg/chupathingy">Discord</a>
</p>

<p align="center">
<a href="LICENSE"><img src="https://img.shields.io/badge/license-GPL--3.0--or--later-blue" alt="License: GPL-3.0-or-later"></a>
<a href="https://github.com/ChupathingyCE/chupathingyce/releases/latest"><img src="https://img.shields.io/github/v/release/ChupathingyCE/chupathingyce?label=release" alt="Latest release"></a>
<a href="https://discord.gg/chupathingy"><img src="https://img.shields.io/discord/1555995995555365045?label=discord&color=5865F2" alt="Discord"></a>
</p>

<p align="center"><img src="docs/screenshots/hero.jpg" width="820" alt="Chupathingy in a multiplayer game"></p>

Chupathingy plays Halo: Combat Evolved on your PC, Mac, Steam Deck, phone and a growing list of consoles, all in the same online games. It plays like the Xbox game, and everything extra is a setting.

New on Windows, Mac and Linux: Halo 2 (Beta) and Halo 3 (Beta).

We want it to be the best place to play Halo content: the Xbox games, Halo PC and Custom Edition maps, MCC's Workshop, and the mods people have made over twenty years. You need your own copy of each game. Chupathingy never includes or downloads Microsoft's files.

## Get it

1. Download Chupathingy for [Windows, Mac, Linux, Android or FreeBSD](https://github.com/ChupathingyCE/chupathingyce/releases/latest). Consoles run it as homebrew: [Xbox](https://github.com/ChupathingyCE/warthog-xbox/releases), [Xbox 360](https://github.com/ChupathingyCE/warthog-360/releases), [Wii U](https://github.com/ChupathingyCE/warthog-wiiu/releases) and [Switch](https://github.com/ChupathingyCE/warthog-switch/releases) (test builds). Windows may warn that the app isn't recognized, because the build isn't signed yet. Choose More info, then Run anyway.
2. Start it. On the setup screen, pick **COPY FROM MY XBOX DISC IMAGE**.
3. Pick **Halo** in **PLAY**. For online games, pick **MULTIPLAYER**, then **ONLINE GAMES**.

Step by step for your device: [Getting started](docs/play/getting-started.md).

RecompLauncher can install and update Chupathingy too: every desktop download has a `recomplauncher.json` beside the game.

<p align="center">
<img src="docs/screenshots/online-games.jpg" width="49%" alt="Online Games">
<img src="docs/screenshots/split-screen.jpg" width="49%" alt="Split screen">
</p>

## Games it plays

What each one does: [What plays where](docs/features.md). What doesn't work yet: [Known issues](docs/known-issues.md).

<p align="center">
<img src="docs/screenshots/game-halo-xbox.jpg" width="49%" alt="The Silent Cartographer's beach, Marines fighting the Covenant">
<img src="docs/screenshots/game-custom-edition.jpg" width="49%" alt="Death Island, a Halo PC map, by the sea">
</p>

- **Halo: Combat Evolved, the Xbox game.** The campaign and every multiplayer map from your disc.
- **Halo PC and Custom Edition maps.** They sit beside the Xbox maps. Join a game on a map you don't have and the game can get it from the host.

<p align="center">
<img src="docs/screenshots/game-project-ark-halo-2.jpg" width="49%" alt="Halo 2 in Project Ark">
<img src="docs/screenshots/game-project-ark-halo-3.jpg" width="49%" alt="Halo 3 in Project Ark">
</p>

- **Halo 2 (Beta) and Halo 3 (Beta), with Project Ark.** [Lord BirchWood](https://github.com/BirchWoodGod)'s work to play them on the same engine. Multiplayer, split screen and online, each with its own game list. Their physics runs on Rukus, our own physics engine, built on Jolt. Bring your own copy (MCC on Steam, or the Xbox and Xbox 360 maps), then pick it in **PLAY**. Many of the Halo 2 rules were written from what [kirklandsig](https://github.com/kirklandsig)'s [halo2-decompiled](https://github.com/kirklandsig/halo2-decompiled) shows Halo 2 does. Screenshots by Lord BirchWood. [How](docs/halo2.md).

<p align="center">
<img src="docs/screenshots/game-mcc-workshop.jpg" width="49%" alt="Combat Revolved, a Workshop campaign from MCC, in game">
<img src="docs/screenshots/game-spv3.jpg" width="49%" alt="The Silent Cartographer's beach in SPV3, with its own HUD">
</p>

- **MCC Workshop maps.** Own Halo: The Master Chief Collection on Steam? Its Halo CE Workshop maps and campaigns play here. [How](docs/mcc.md).
- **SPV3.** The SPV3 team's campaign mod. Add your copy of SPV3 3.3.0 with **ADD SPV3** on the setup screen's **MAPS** page. [How](docs/spv3.md).

<p align="center">
<img src="docs/screenshots/game-ce-plus-xbox.jpg" width="49%" alt="Abyss, a Halo CE+ Xbox map">
<img src="docs/screenshots/game-stubbs.jpg" width="49%" alt="Stubbs the Zombie in a city park at night">
</p>

- **Halo CE+ Xbox.** VKMT's map pack, with its own menus. Put it in `assets_halo/cex` and pick it in **PLAY**.
- **Stubbs the Zombie (Beta).** Put your Stubbs Xbox maps in `assets_stubbs/maps` and pick it in **PLAY**. [How](docs/stubbs.md).

<p align="center">
<img src="docs/screenshots/game-shadowrun.jpg" width="49%" alt="The Shadowrun prototype, with its own HUD">
</p>

- **Shadowrun.** FASA's unreleased prototype, which ran on Halo's engine. It's early. Add your maps with **ADD SHADOWRUN MAPS** on the setup screen's **MAPS** page, then pick it in **PLAY**. Thanks to Halo Classic Hub for the RNA Yard R6 build. [How](docs/shadowrun.md).

## Help

- [Getting started](docs/play/getting-started.md)
- [Your maps](docs/play/your-maps.md)
- [Playing online](docs/play/playing-online.md): the game list, hosting, System Link, friends and parties
- [Settings](docs/play/settings.md) and [Controls](docs/play/controls.md)
- [Mods and custom maps](docs/play/mods-and-custom-maps.md): Custom Edition, MCC Workshop, Chimera scripts, SPV3
- [Halo 2 and Halo 3](docs/halo2.md), [Stubbs the Zombie](docs/stubbs.md), [SPV3](docs/spv3.md) and [Shadowrun](docs/shadowrun.md)
- [What plays where](docs/features.md) and [Known issues](docs/known-issues.md)
- [Fixing problems](docs/play/fixing-problems.md), and how to send your logs
- Ask on the [Discord](https://discord.gg/chupathingy)

Running a server? See the [server guide](server/README.md).

## More

- **Our issues:** most are plans, not bugs. The [board](https://github.com/orgs/ChupathingyCE/projects/1) is our roadmap: the [milestones](https://github.com/ChupathingyCE/chupathingyce/milestones) show what's next, and the "what's left" threads are the best place to start.
- **Build it:** `python3 configure.py && ninja` ([docs/building.md](docs/building.md)). All the technical docs are in [For developers](docs/developers.md). **Contribute:** read [CONTRIBUTING](CONTRIBUTING.md) and come say hi on [Discord](https://discord.gg/chupathingy).
- **Support:** [Ko-fi](https://ko-fi.com/milenko) or [Patreon](https://www.patreon.com/c/chupathingy) pays for the site and the servers.

## Generative AI

The port Chupathingy began as a fork of was made with heavy use of generative AI, and some of that code is still here. We're replacing it as we rebase onto the decompilation and check it against the original programs. We use AI tools like any other tool: a person decides what to build, reviews every change, tests it, and is responsible for it. Contributors follow the same rule ([CONTRIBUTING](CONTRIBUTING.md#using-ai-tools)).

## License

GPL-3.0-or-later (releases up to 0.7.5d stay CC0); the Steam modules are MIT. Details and the console SDK permission: [docs/license.md](docs/license.md). It gives no rights in Halo or anything else Microsoft owns.

## Credits

Chupathingy was started by [Milenko](https://github.com/MrMilenko).

**Contributors:** [BirchWoodGod](https://github.com/BirchWoodGod), [chestahh](https://github.com/chestahh), [xshxdex98](https://github.com/xshxdex98), [JizzyRivers](https://github.com/JizzyRivers), [thelinkin3000](https://github.com/thelinkin3000), [Renkoto](https://github.com/Renkoto), [JoshRob297](https://github.com/JoshRob297), [HiIAmMoot](https://github.com/HiIAmMoot), [Tyberious](https://github.com/Tyberious), ugoboom ([Zebouski](https://github.com/Zebouski)), [startupfoundry](https://github.com/startupfoundry), [pastudan](https://github.com/pastudan), goatbutt and the OpenH1 team, [hkmodd](https://github.com/hkmodd), mOTA-lEV ([OpenCE-Faber](https://github.com/SutlabSol/OpenCE-Faber)), PeterRichardsonGolf, [FulGerNet](https://github.com/FulGerNet), [oatkrs](https://github.com/oatkrs), [lantos1618](https://github.com/lantos1618), [pfista](https://github.com/pfista), [nsafran1217](https://github.com/nsafran1217), [zimm3rmann](https://github.com/zimm3rmann), [saulob](https://github.com/saulob), [bitmoda](https://github.com/bitmoda) and natsu-anon. Who did what is in the git history and [docs/permissions.md](docs/permissions.md).

**Special thanks:** [bnunu](https://github.com/bnunu) and MrBruh, Sabriel and ugoboom for the Halo PC map reports, Sabriel, roundzabout and Mega for Grifball playtesting, Guven and hispanorum, nickarcade for a security report, [kirklandsig](https://github.com/kirklandsig) for the Halo 2 decompilation, and the teams behind [Chimera](https://github.com/SnowyMouse/chimera) (SnowyMouse, Aerocatia, Cambidd; its Lua scripting by JerryBrick, its Lua HUD and menu functions by JerryBrick and Sledmine), [OpenSauce](https://github.com/HaloMods/OpenSauce) (Kornner Studios), [reclaimer](https://github.com/Sigmmma/reclaimer) (Sigmmma), SPV3, HaloNet, the HAC2 map repository and [MacGamingMods](https://macgamingmods.com).

**Testing:** FASTNOOB, FLTHY, Fujibayashi Kyou, Mega, OpenRift, roundzabout, Sabriel, Shadow Phoenix, snapchipper, TanFlo, ugoboom and Wonka.

**Console testing:** BoganEsky, claire, deeechrome, grizz_85, JanusDuo, LD50 II, LukeShortCloud, magoostus, re4thewin, The Real Napsta, TomiG117, UncookedMoa, X-ISO, xpb4me and Xiyl.

<details>
<summary><b>Notices</b></summary>

- Dynamic Lighting, Dynamic Shadows and shared renderer optimisations by
  [chestahh](https://github.com/chestahh), originally developed for
  [GulchCE](https://github.com/chestahh/GulchCE). [Original OpenCE port](https://github.com/chestahh/GulchCE/tree/035f47bb8fc682675456323dbb3095b506502ec6).
  Used under GPL-3.0-or-later; our changes are in the git history.
- The profile cards on SELECT PROFILE are based on work by
  [chestahh](https://github.com/chestahh) (OpenCE), relicensed GPL-3 by him.
- Based on work by goatbutt and the OpenH1 team, used under GPL-3.0 with their permission.
- mOTA-lEV's [OpenCE-Faber](https://github.com/SutlabSol/OpenCE-Faber) work is used under GPL-3.0 with his permission.
- High-res HUD art on the Xbox maps by Aerocatia and Jessie, from
  [Halo PC Restored](https://github.com/Aerocatia/halopc-restored), used with
  Aerocatia's permission (`port/assets/hud/NOTICE.md`).
- HD controller buttons by DKrumpp, used with permission
  (`port/assets/buttons_hd`); not under our license. Controller button icons
  by snapchipper (CC0). The Duke's Dark Gems buttons by saulob and MrBruh,
  from OpenCE before its license change (CC0), by way of OpenH1
  (`port/assets/buttons_dark`).
- Grifball: SlappyThePirate's "Grifball Beta" court, used with credit; the
  map isn't included.
- Fonts: Cyborg Interface Gothic by fizzy, Chupathingy Titles (Newtown by
  Roger White), Overpass, Noto Sans and Hack (SIL OFL, public domain, MIT);
  Kenney's Input Prompts (CC0).
- Platform logos from [Simple Icons](https://simpleicons.org) (CC0) and
  Wikimedia Commons; the names and logos are their owners' trademarks, used
  only to identify platforms. [BSD Daemon used with permission.](http://www.mckusick.com/copyright.html)
- Libraries (SDL3, FFmpeg, bgfx, Lua, Mbed TLS, Opus, Jolt Physics in
  Rukus, our physics module, and others): every download carries their
  notices and full license texts in `THIRD-PARTY-NOTICES.txt`.

</details>

## Where it came from

Chupathingy started as a fork of OpenCE, a port of the Halo: Combat Evolved decompilation, and has been its own project since October 9, 2026. Since then we've rebased a large part of the code onto the decompilation itself, [punpckhdq/halo](https://github.com/punpckhdq/halo), and filled in the rest with our own work on the original programs: the Halo and Stubbs the Zombie Xbox executables, and Halo Custom Edition's game and dedicated server. That work lives in our own decompilation, ChupathingyCE/alpha (private for now). No Microsoft files are in either repository.

OpenCE fixes from before its license change keep their authors in the history. The icon is MrBruh's helmet, with tusks.

---

<sub>Chupathingy is an unofficial fan project. It isn't affiliated with or endorsed by Microsoft, Xbox Game Studios, Bungie or Halo Studios. Halo is a trademark of Microsoft. No game files are included: you bring your own copy. The code is released under the GNU GPL, version 3 or later (see [License](#license)).</sub>
