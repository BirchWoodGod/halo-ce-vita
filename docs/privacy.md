# What your game shares

When an online game ends, your game sends the scoreboard to stats.chupathingy.org. That's how your games end up on your service record.

When you host, your game also sends the match details (kills, medals, accuracy) for match pages and heatmaps.

Your game never sends stats.chupathingy.org anyone's address or a hardware ID. Other players can still find your internet address, though: see [Your internet address](#your-internet-address).

You can turn each of these off on the setup screen's NETWORK tab, on the PRIVACY page of Network Setup, or under `[network]` in `config.toml`:

| Setting | Turns off |
| --- | --- |
| `report_joined_games = false` | Reports of games you join |
| `report_events = false` | Delta Stats of games you host (Halo 2 and Halo 3 full results still go with the carnage report) |
| `report_hosted_games = false` | All reports of games you host, Halo 2 and Halo 3 full results included (they stay listed) |
| `list_hosted_games = false` | Listing your hosted games, and their reports |

The full list of what the site keeps is on [stats.chupathingy.org/delta#tracked](https://stats.chupathingy.org/delta#tracked).

## Your internet address

In an internet game, players' computers connect straight to each other, so they have to learn each other's addresses. Anyone who has a game's invite can find out the host's internet address. Games you host are public by default, and a public game's invite is listed for everyone, so anyone can find a public host's address. When you join a public game, anyone watching that game's invite can see your internet address too. Your address on your home network goes only to a host on the same network (behind the same internet address). Older builds send it to every host they join.

To keep your address private, set `host_public = false` under `[network]` in `config.toml`, send your invites only to people you trust, and join games hosted by people you trust.

## Games you join

Your service record is on [stats.chupathingy.org](https://stats.chupathingy.org), found by your name. Games you join count even when the host doesn't run Chupathingy: when an online game you joined ends, the game sends stats.chupathingy.org the scoreboard as your game saw it (your own line in full; everyone else's name, team, place, score, kills and deaths) with your player ID. A host you joined by its address is named only by a one-way hash of that address, never the address. Your copy also confirms your line in the host's report, which puts the game on your profile. To turn both off for games you join, set `report_joined_games = false` under `[network]` in `config.toml`.

On a console linked to a Delta profile, the game also claims your own line after each online game, hosted or joined: your name, team, score, kills and deaths, the game's name, map and length, signed by the console. That puts the game on your profile. `report_joined_games = false` turns this off as well.

If your Halo profile plays as a guest, your line is never claimed and your copy sends no report of games it joined. If your copy isn't linked to a Delta profile, the site doesn't take its claims. Games from before you link your copy wait in "Past games from this device" for your profile to claim.

## Your verified name in games

If your copy is signed in to a Delta profile, you play under your profile's name, and other Delta players in the game see you as verified (with a small Delta mark on the scoreboard, unless they turned the mark off), with your plate, the looks your profile unlocked and your badges. To check that, your game sends the host your device certificate, and the host passes it to every Delta player in the game. It holds your account's player ID, your device's ID and its public key, your platform and your name. It never holds your address or any secret. Your game also sends them your copy's player ID, so their games can show your profile's public card (your badges, emblem and clan tag). OpenCE players see only your game name. To stop it, sign out of Delta on this device, or play as a guest Halo profile.

SHARE MY PROFILE (Delta Profile > Privacy) is whether your profile page and service record on the site are public. It's the site's "Public service record" switch, on unless you turn it off. Off: other people don't see your record on the site, and other players' games get no public card for you (your badges, emblem and clan tag); your verified name, plate and unlocks still show in games.

## Showing that you're playing

If your copy is linked to a Delta profile, your profile shows which game you're playing. While you're in a Delta game, your game tells stats.chupathingy.org which game it is, about once a minute: your player key and the game's invite, nothing about other players. The site shows that game (its name, map and player count) only to the people you allow, and the invite itself only to people allowed to join you. It keeps this in memory for a few minutes and never stores your address. Nothing is sent from the menus, or for a game whose host doesn't run Delta.

To stop it, turn off SHOW WHEN I'M PLAYING in the Delta Guide's SETTINGS (F3), set `share_presence = false` under `[network]` in `config.toml`, or turn off "Show when I'm playing" on your profile's Privacy page on the site.

## The doorbell

If your copy is linked to a Delta profile, it listens for a "doorbell" so invites, friend requests and friends coming online show up right away instead of on the next check. It listens over the connection internet play already keeps to our own brokers (mqtt.chupathingy.org and doorbell.chupathingy.org), on a topic only your copy knows: a random-looking code the site works out from your player ID with a key only the site has, so nobody can tell whose it is or guess anyone else's.

When something changes for you, the site sends one byte to that topic: what kind of change it was (friends, invite, party or presence). Your game then asks stats.chupathingy.org for your friends as it always does. The ring carries no name, handle, game or message, and the brokers store nothing. Like any server, a broker sees the address your copy connects from while it's connected (as it does for internet play); it doesn't log or keep it. The code is your copy's MQTT user name there, and that connection isn't encrypted, as internet play's never was: someone on your network could see the code and that something changed, never what.

To turn it off, set `doorbell = false` under `[network]` in `config.toml`. Your friends list then updates on the usual schedule.

## Your device key

From 0.9.1, your game also makes a device key of its own. Its private half never leaves your computer. Once, when your game enrolls, it sends the site your player key one more time with the device's public key, platform and build. After that the site gives your game a short-lived certificate and tokens, and your game sends a token in place of your player key.

For each device the site keeps its device ID and public key, the copy it enrolled with (your player ID), your profile's ID, the platform and build, the day it was added and the day it was last used, and whether it was signed out or removed. It never keeps an address. When a profile is deleted, its devices are revoked at once. The site keeps only each device's ID and when it was revoked, so servers keep refusing it, and deletes those too after 15 days.

## Games you host

Set `report_events = false` under `[network]` in `config.toml`. It's on by default: the games you host send their Delta Stats (kills with positions, accuracy, medals, objectives) to stats.chupathingy.org for its match pages and heatmaps. Never anyone's address or hardware ID; OpenCE players are only their name, team and that game's score, kills and deaths. This stops Delta Stats only: a listed game's carnage report is still sent, and so are Halo 2 and Halo 3 games' full results, which travel with it. To keep your hosted games listed but send neither, set `report_hosted_games = false`; `list_hosted_games = false` stops the listing too. In the Chupathingy menus, the PRIVACY page of Network Setup has `report_hosted_games` (HOSTED GAME STATS), `report_events` (DELTA STATS) and `report_joined_games` (JOINED GAME STATS). The setup screen's Network tab has those and `list_hosted_games` as LIST MY GAMES.

## Voice chat

On computers and Android, voice chat is push to talk by default since
0.9.3. You hear other players, and nothing of yours is sent until you hold
the talk key (V, or the D-pad right). The microphone opens only the first
time you talk. Set VOICE CHAT to OFF (`voice_chat = "off"` under `[audio]`)
to neither talk nor hear anyone. The consoles don't have voice chat.

Your voice goes through the game's host to the players who can hear you.
Nobody records it, and it never goes to stats.chupathingy.org.

## Logs and crash reports

Your logs only leave your computer when you send them. **SEND MY LOGS** in
the Delta Guide's SETTINGS sends `debug.txt` and the last crash report to
dump.chupathingy.org, after asking. The setup screen's SEND MY LOGS also
sends your `config.toml` if you say yes. Your computer's account name and
network addresses are taken out first. Player names aren't.

After a crash, the game asks once whether to send crash reports. Your
answer is kept as `upload` under `[crash_reports]` in `config.toml`, and
CRASH REPORTS on the setup screen's NETWORK tab and on Network Setup's PRIVACY page changes it. A crash report
has the build, your system, where the game crashed and the last lines of the
log, with addresses taken out. On Windows it can also hold a small minidump:
the crashed threads' stacks and registers, not the game's other memory.
A minidump is a raw copy of that memory, so it can hold whatever the game had
there when it crashed, such as a player name or an address.

## Maps from hosts

If you turn on maps from hosts, your game connects straight to the game's
host to download a missing map. Like any connection, the host sees your
address while it sends the map. Nothing about it goes to us.
