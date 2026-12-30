# Troubleshooting and FAQ

If nothing here helps, [send your logs](#send-your-logs) and [report the bug](reporting-bugs.md).

## Where are my logs?

In the `logs` folder of your data folder. The log is `logs/debug.txt`. On the setup screen, **LOGS & HELP** has **OPEN LOGS FOLDER**. [Getting Started](getting-started.md) says where the data folder is.

## Send your logs

1. Open the Delta Guide (**F3**, the backslash key on a Mac, or a controller's **Guide** button).
2. Go to **SETTINGS**, then the **ABOUT** page.
3. Pick **SEND MY LOGS**, then **SEND**.
4. You get a short code. Pick **COPY** and paste it in your bug report.

If the game won't start, use the setup screen: hold **Shift** (or **Back** on a controller) while it starts, go to **LOGS & HELP** and pick **SEND MY LOGS**.

Your computer's account name and network addresses are taken out before the logs are sent. You can also upload the files yourself at [dump.chupathingy.org](https://dump.chupathingy.org).

Console players: each console's page says where its log is. See [Consoles](consoles.md).

## Crash reports

After a crash, the game asks whether to send crash reports. **CRASH REPORTS** on the setup screen's **NETWORK** tab changes your answer.

## Black screen or a crash at start

Try the other renderer:

1. Hold **Shift** (or **Back**) while the game starts. The setup screen opens.
2. Go to **SETTINGS**, then the **DISPLAY** tab.
3. Set **RENDERER** to **OPENGL (FALLBACK)**.
4. Go to **PLAY** and start the game.

On Windows, if the world is black but the HUD and menus show, set **RENDERER** to **D3D12 (DEFAULT)** the same way.

If the setup screen doesn't open either, open `config.toml` in a text editor. Under `[display]`, find the `renderer` line, remove the `#` in front of it, and make it `renderer = "gl"`.

## Known issues

The full list, by game, is in [Known issues](https://github.com/ChupathingyCE/chupathingyce/blob/main/docs/known-issues.md). The big ones in 0.9.3a:

- **Halo 2 and Halo 3 are betas.** Effects, physics, lighting and menus still have gaps, and so do their campaigns. Halo 3's menus are still rough.
- **Halo 2 and Halo 3 online:** if the host leaves, the game ends, unless it's a Halo 3 LAN game with HOST MIGRATION on. A game hosted on another version of Chupathingy can leave you at the sky without spawning, so play on the same version as the host.
- **Windows:** Windows may warn that the app isn't recognized, because the build isn't signed yet. Direct3D 12 can drop frames in big 16 player games.
- **Android:** light glows and lens flares can be missing, and some older Adreno 6xx phones crash at launch.
- **Steam Deck:** with Steam's menu open, controller presses can still reach the game.
- **Halo CE:** a few Custom Edition maps' own pause menus show an empty panel.
- **Stubbs is a beta, and Shadowrun and SPV3 are early.** Stubbs has no online play. Stay on SPV3 3.3.0: 3.4 isn't supported yet.
- **Consoles:** these are test builds. Halo 2, Halo 3, Stubbs, SPV3 and Shadowrun aren't on the consoles yet.

## FAQ

### Windows or macOS won't open it

- **Windows:** if it says Windows protected your PC, choose **More info**, then **Run anyway**.
- **Mac:** go to **System Settings > Privacy & Security**, scroll down and choose **Open Anyway**.

You only do this once.

### The game says my maps are wrong

`assets_halo/maps` needs the maps from your Xbox disc. Halo PC and Custom Edition maps go in their own folders. The setup screen opens on **MAPS** and says what's missing. See [Maps](maps.md).

### It runs slowly or stutters

- Set **PRESET** to **PERFORMANCE** in VIDEO SETUP, or set **LIGHTING** to **XBOX**.
- Lower the **RESOLUTION**, or set **FRAME RATE** to a number your PC can hold.
- The first time through a map, the game prepares its graphics. It's smoother the next time.

### No sound

1. Check that the volumes in **SETTINGS > AUDIO SETUP** aren't at zero.
2. Check **OUTPUT** in AUDIO SETUP. Pick your speakers or headphones, or the default device.
3. Restart the game.

If it's too quiet, set **LOUDNESS** to **LOUDER** on the setup screen's SOUND tab. The original Xbox mix was quiet.

### The controller doesn't work

Connect it and press a button. Most controllers work: Xbox, PlayStation, Switch Pro and others. If the **Guide** button opens Steam or the Xbox Game Bar, open the Delta Guide from the pause menu's **DELTA**. See [Controls](controls.md).

### A map is missing when I join

Most Custom Edition maps download when you join. Halo PC's own maps and HaloMD maps don't: copy them in yourself. Halo 2 and Halo 3 maps never download. See [Maps](maps.md).

### Friends can't join my game

Forward **UDP 2302** for friends who join from ONLINE GAMES or an invite, or **TCP and UDP 5150** for Direct IP. **PORT** in GAME SETUP's HOST RULES shows the port your game uses. See [Hosting and Servers](hosting-and-servers.md).

### The game list is empty

- Check that **INTERNET PLAY** is on in **SETTINGS > NETWORK SETUP**.
- Press **X** (**E**) in ONLINE GAMES to refresh.
- Try the **ALL** list (**LB** and **RB**).
- Halo 2 and Halo 3 games aren't in Halo 1's list. See [Online](online.md#halo-2-and-halo-3-games).

### No update is offered

The game only offers builds newer than yours, from your update channel. A test build stays until a newer release comes out. On a Mac, the game opens the download page instead.

### A setting does nothing

If you edited `config.toml`:

- Restart the game after you change it.
- Make sure there's no `#` in front of the line, and words have quotes: `menus = "xbox"`.
- On Windows, make sure the file isn't called `config.toml.txt`.

The log says which lines it skipped: look in `logs/debug.txt` for lines that start with `config.toml` or `settings:`.

All of it, in full: [Fixing problems](https://github.com/ChupathingyCE/chupathingyce/blob/main/docs/play/fixing-problems.md).
