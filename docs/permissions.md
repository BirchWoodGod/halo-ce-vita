# Permissions

Chupathingy uses some code and art that other people made. This page lists
what we use, under what terms, and since when. The authors' written
permissions are kept on file and can be shown on request.

## Code

| Who | What | Terms | Permission since |
| --- | --- | --- | --- |
| chester (chestahh) | His code in GulchCE, including its Halo MCC map support (`port/linux/game/mcc_*`, `port/linux/src/mcc_*`). We use the MCC map loader, the dynamic lighting, the Windows texture stutter fix and the host cheat fix; the AMD flare/glow and shadow setup fixes are our own code, after problems he found | Relicensed by him to GPL-3.0, with credit | 2026-10-29 |
| chester (chestahh) | Dynamic Lighting, Dynamic Shadows and shared renderer optimisations (GulchCE, [original OpenCE port](https://github.com/chestahh/GulchCE/tree/035f47bb8fc682675456323dbb3095b506502ec6), eda84c9a..035f47bb). We use two of its pieces so far (lens flares on a BSP switch and the lights' reach, and a cluster's object lists); the dynamic shadows aren't in the game yet | AGPL-3.0-or-later or GPL-3.0-or-later at our choice; we use GPL-3.0-or-later; his lines only | 2026-11-26 |
| chester (chestahh) | His own commits in OpenCE. We use the layout of his profile cards on SELECT PROFILE (from OpenCE [66af4bbe82](https://github.com/OpenCommunityEdition/OpenCE/commit/66af4bbe823f3f2925561fabc6fe5614d1d438c8) and [655ed40c81](https://github.com/OpenCommunityEdition/OpenCE/commit/655ed40c8119e9b7069233a16fdd66aa254d6b25)), drawn by our own menu code | Relicensed by him to GPL-3.0, his lines only; others' code in OpenCE is not included | 2026-12-05 |
| chester (chestahh) and Guven (GuvenHuso) | Their own original commits and pull requests in OpenCE, any date (Headhunter is based on them). Others' code in OpenCE, and commits of theirs that carry others' work, are not included | Relicensed by them to GPL-3.0-or-later, their lines only | 2026-12-05 |
| The GulchCE contributors (PeterRichardsonGolf and others) | Their work in GulchCE: the Steam Workshop catalog and the MCC sharing rules | Relicensed by them to GPL-3.0, with credit; OpenCE's own code inside GulchCE is not included | 2026-11-11 |
| mOTA-lEV (SutlabSol) | His own code in OpenCE-Faber: medals, service records, Forge, Firefight. We use his fix for projectiles and damage that forget deleted objects ([1ba3294d](https://github.com/SutlabSol/OpenCE-Faber/commit/1ba3294d)) | GPL-3.0, with attribution and links to his originals | 2026-11-07 |
| thelinkin3000 | His Switch port work (warthog-switch) | GPL-3.0-or-later | 2026-10-21 |
| Mayo (Mayo1970) | His PS3 port work, hosted as warthog-ps3 in the ChupathingyCE organization | GPL-3.0-or-later, his own code | 2026-11-03 |
| Lord BirchWood (BirchWoodGod) | His fix taken as #809 (from his OpenCE pull request #366) | GPL-3.0, with credit | 2026-11-07 |
| Lord BirchWood (BirchWoodGod) | His Project Ark code, written for Project Ark under GPL-3.0-only: the mode and its units (`port/linux/game/halo2`, `port/linux/game/halo2_mode.c`; until 0.9.4 also the `--ark` test build, `port/linux/game/ark_mode.c`, `port/linux/game/ark`, `port/linux/src/ark_files.c`) and what comes after them. Where its Halo 2 knowledge comes from: [ark.md](ark.md) | Relicensed by him to GPL-3.0-or-later, with the console SDK permission ([license.md](license.md#console-sdk-permission)); his own code only | 2026-12-01 |
| The OpenH1 team (goatbutt and others) | Their own code in OpenH1, from any date. We use the distance-field text generator (`port/third_party/msdfgen`), the variable refresh cap, the camouflaged weapon fix, the HDR glows and nits, and the Xbox HRTF and reverb models (through GulchCE); our resampler, reverb send, obstruction and quiet-sound fades follow their Xbox measurements | Relicensed by them to GPL-3.0, with credit by handle; OpenCE's own code inside OpenH1 after 2026-10-19 is not included | 2026-11-10 |

## Art and maps

| Who | What | Terms | Permission since |
| --- | --- | --- | --- |
| Aerocatia, with Jessie | HUD assets from halopc-restored | With credit | 2026-10-14 |
| Joeveno | Favela Gulch, ported as a Halo map | With credit; his art keeps its own terms | 2026-10-30 |
| SlappyThePirate | grifball.map (Grifball Beta, 2011) and the assets from it | With credit; hosted on our site, not in git | 2026-10-16 |
| DKrumpp | HD controller buttons: the original Xbox (Duke), PlayStation and Switch buttons (`port/assets/buttons_hd`) | Used with permission, credit DKrumpp; not under our GPL | 2026-11-13 |
| chester (chestahh) | His Xbox 360 and Xbox Slim controller button redraws from OpenCE (`port/assets/buttons_360`) | Relicensed by him to GPL-3.0, with credit | 2026-12-22 |
| Marshall Kirk McKusick | The BSD Daemon, as the FreeBSD platform icon | With his notice: "BSD Daemon used with permission," linked to [his copyright page](http://www.mckusick.com/copyright.html) | 2026-11-11 |

## Used under their own licenses

These need no special permission; we follow their licenses and credit the
authors.

- **OpenCE, before its license change.** Code merged into OpenCE before
  2026-10-19 07:12 UTC, when it moved to the AGPL, was released under terms
  that let us use it. We take nothing added after that time. A pull request
  opened before then counts too, even if OpenCE merged it later: we take only
  its author's own commits as they stood before the change, never later
  review edits or the merge. For example, hkmodd's HDR comes from OpenCE pull
  request 280: opened 2026-10-11, last commit 2026-10-16, under CC0 1.0 at
  the time. OpenCE merged it on 2026-10-19 at 14:29 UTC, after the change,
  and we don't use that merge.
- **OpenH1, before its license change.** Commits authored before the same
  time, such as startupfoundry's camera shake, particle streams, change
  colors and first-frame shaders (2026-10-14 to 10-16). Later work by the
  OpenH1 team's own authors is covered by their permission above; OpenCE's
  later code carried in OpenH1 is not, and we don't take it. Two of
  startupfoundry's and pastudan's pieces came from OpenCE before its change:
  the resampler and limiter (pull request 221, merged 2026-10-09) and the
  scope zoom (pull request 392, its 2026-10-17 commit only).
- **The menu redraws** (`port/assets/menus/svg`), CC0 1.0: added by MrBruh
  on 2026-10-04, before the license change. Who drew them is not confirmed
  yet ([NOTICE](../port/assets/menus/NOTICE.md)).
- **The Dark Gems buttons** (`port/assets/buttons_dark`), CC0 1.0: the
  menus' A, B, X and Y redraws added by saulob on 2026-10-02 and adjusted by
  MrBruh on 2026-10-10, before the license change. OpenH1 shows the same
  files as its Dark Gems button style.
- **The main menu's Halo logo** (`port/assets/menus/svg/shell/main_menu/halo_logo.png`
  and the frames drawn from it): NinjaMilez's own redraw, given under
  GPL-3.0-or-later ([NOTICE](../port/assets/menus/NOTICE.md)).
- **mastercheese-dev/OpenCE.** Commits by that fork's own authors before
  2026-10-28 21:18 UTC, while the fork was CC0.
- **Chimera** (SnowyMouse and contributors) and **Demon** and **Invader**
  (Aerocatia), all GPL-3.0: fixes ported from them carry credit.
- **reclaimer** (Sigmmma), GPL-3.0: the Stubbs the Zombie map layouts
  Stubbs mode reads.
- **The Halo 2 decompilation**
  ([kirklandsig/halo2-decompiled](https://github.com/kirklandsig/halo2-decompiled),
  kirklandsig and its contributors): CC0 1.0 for what it published before
  2026-10-27, GPL-3.0-or-later after. Many of Project Ark's Halo 2 rules (AI,
  scripts, units, vehicles, damage, weapons, emblems, medals) were written
  from what it shows Halo 2 does. None of its code is in this repository.
- **Xenia** (Ben Vanik and contributors), BSD-3-Clause: Project Ark's Halo 3
  reads the Xbox 360's tiled textures with a restatement of Xenia's
  `GetTiledOffset2D` (`port/linux/game/halo2/h3_x360.c`, `tiled_offset`); its
  notice is there and the license's full text is
  [LICENSES/BSD-3-Clause-Xenia.txt](../LICENSES/BSD-3-Clause-Xenia.txt).
- **Assembly** (XboxChaos, GPL-3.0): the public Halo 3 plugin layouts
  (field offsets and sizes) are Project Ark's Halo 3 data-format map,
  checked against the player's own maps. `tools/h3_x360_tables.py` reads them
  into `port/linux/game/halo2/h3_x360_tags.inc` (offsets, sizes, kinds, the places of flag bits and enum numbers only);
  `tools/tag_diff.py` reads the Halo 2 and Halo 3 plugins at run time to
  compare the same map's Xbox (or 360) and MCC tags field by field;
  none of Assembly's code or text is in this tree.
- **Third-party libraries, fonts and art** in `port/third_party`,
  `port/assets` and `port/linux/ui/fonts`: their licenses sit beside them.

## Credit

Every change taken from someone else's work says so in its commit message,
by the author's handle, and keeps their authorship or a co-author line where
the change is substantially theirs. Release notes thank them too.

Questions about any of this: open an issue, or ask in the Chupathingy
Discord.
