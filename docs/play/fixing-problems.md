# Fixing problems

Find your problem below. If nothing here helps, [send your logs](#send-your-logs) and ask in #bug-reports on the [Discord](https://discord.gg/chupathingy).

- [Windows or macOS won't open it](#windows-or-macos-wont-open-it)
- [Black screen or a crash at start](#black-screen-or-a-crash-at-start)
- [The game says your maps are wrong](#the-game-says-your-maps-are-wrong)
- [It runs slowly or stutters](#it-runs-slowly-or-stutters)
- [No sound](#no-sound)
- [The controller doesn't work](#the-controller-doesnt-work)
- [A map is missing when you join](#a-map-is-missing-when-you-join)
- [Friends can't join your game](#friends-cant-join-your-game)
- [The game list is empty](#the-game-list-is-empty)
- [No update is offered](#no-update-is-offered)
- [A setting does nothing](#a-setting-does-nothing)
- [Send your logs](#send-your-logs)

## Windows or macOS won't open it

- **Windows:** if it says Windows protected your PC, choose **More info**, then **Run anyway**.
- **Mac:** go to **System Settings > Privacy & Security**, scroll down and choose **Open Anyway**.

You only do this once.

## Black screen or a crash at start

Try the other renderer:

1. Hold **Shift** (or **Back** on a controller) while the game starts. The setup screen opens.
2. Go to **SETTINGS**, then the **DISPLAY** tab.
3. Set **RENDERER** to **OPENGL (FALLBACK)**.
4. Go to **PLAY** and start the game.

On Windows, if the world is black but the HUD and menus show, set **RENDERER** to **D3D12 (DEFAULT)** the same way.

If the setup screen doesn't open either, open `config.toml` in a text editor ([where it is](your-maps.md#where-the-folder-is)). Under `[display]`, find the `renderer` line, remove the `#` in front of it, and make it `renderer = "gl"`.

If the game still crashes, [send your logs](#send-your-logs).

## The game says your maps are wrong

The `assets_halo/maps` folder needs the maps from your Xbox disc. Halo PC and Custom Edition maps go in their own folders beside it. The setup screen opens on **MAPS** and says what's missing. See [Your maps](your-maps.md).

## It runs slowly or stutters

- Set **PRESET** to **PERFORMANCE** in VIDEO SETUP.
- Or set **LIGHTING** to **XBOX**.
- Lower the **RESOLUTION**, or set **FRAME RATE** to a number your PC can hold.
- The first time through a map, the game prepares its graphics. It's smoother the next time.

## No sound

1. Check that the game's volumes aren't at zero: **SETTINGS > AUDIO SETUP**.
2. Check **OUTPUT** in AUDIO SETUP. Pick your speakers or headphones, or the default device.
3. Restart the game.

If the sound is too quiet, set **LOUDNESS** to **LOUDER** on the setup screen's SOUND tab. The original Xbox mix was quiet.

## The controller doesn't work

- Connect the controller and press a button. Most controllers work: Xbox, PlayStation, Switch Pro and others.
- If the **Guide** button opens Steam or the Xbox Game Bar, open the Delta Guide from the pause menu's **DELTA** instead.
- To change the buttons, go to **SETTINGS > CONTROLS SETUP** ([Controls](controls.md)).
- If the game doesn't see the controller at all, [send your logs](#send-your-logs) and tell us which controller it is.

## A map is missing when you join

Most Custom Edition maps download when you join. Halo PC's own maps and HaloMD maps don't: copy them in yourself. See [Mods and custom maps](mods-and-custom-maps.md#maps-that-download-themselves).

## Friends can't join your game

Forward **UDP 2302** on your router to your computer for friends who join from ONLINE GAMES or an invite, or **TCP and UDP 5150** for friends who join by DIRECT IP. **PORT** in GAME SETUP's HOST RULES shows the port your game uses; forward that one. See [Playing online](playing-online.md#if-friends-cant-join-your-game).

## The game list is empty

- Check that **INTERNET PLAY** is on in **SETTINGS > NETWORK SETUP**.
- Press **X** (**E**) in ONLINE GAMES to refresh.
- Try the **ALL** list (**LB** and **RB**).

## No update is offered

The game only offers builds newer than yours, from your update channel. A test build stays until a newer release comes out. On a Mac, the game opens the download page instead of updating. See [Updates](getting-started.md#updates).

## A setting does nothing

If you edited `config.toml`:

- Restart the game after you change it.
- Make sure there's no `#` in front of the line, and words have quotes: `menus = "xbox"`.
- On Windows, make sure the file isn't called `config.toml.txt`.

The log says which lines it skipped: look in `logs/debug.txt` for lines that start with `config.toml` or `settings:`.

## Send your logs

Your logs tell us what went wrong. Send them with every bug report.

From the game:

1. Open the Delta Guide (**F3**, the backslash key on a Mac, or a controller's **Guide** button).
2. Go to **SETTINGS**, then the **ABOUT** page.
3. Pick **SEND MY LOGS**, then **SEND**.
4. You get a short code. Pick **COPY** and paste it in #bug-reports on the [Discord](https://discord.gg/chupathingy), with what you were doing when it went wrong.

If the game won't start, use the setup screen: hold **Shift** (or **Back**) while it starts, go to **LOGS & HELP** and pick **SEND MY LOGS**.

![The setup screen's LOGS & HELP page](../screenshots/setup-logs.png)

Your computer's account name and network addresses are taken out before the logs are sent.

You can also upload the files yourself at [dump.chupathingy.org](https://dump.chupathingy.org). The log is `logs/debug.txt` in the [data folder](your-maps.md#where-the-folder-is). **OPEN LOGS FOLDER** on the LOGS & HELP page opens it.

Console players: each console's page says where its log is ([Original Xbox](https://github.com/ChupathingyCE/warthog-xbox#reporting-problems), [Xbox 360](https://github.com/ChupathingyCE/warthog-360#reporting-problems), [Wii U](https://github.com/ChupathingyCE/warthog-wiiu#reporting-problems)).
