# Playing online

Players on every device play in the same games: Windows, Mac, Linux, Android and the consoles.

These steps use the Chupathingy menus, the default. The Xbox menus have the same screens in the Xbox's own places.

## Join a game

1. From the main menu, pick **MULTIPLAYER**, then **SERVER BROWSER**. **ONLINE GAMES** opens.
2. Pick a game and press **A** (**Enter** on the keyboard).

![Online Games](../screenshots/online-games.jpg)

- **LB** and **RB** (**Q** and **C**) switch the list: **ALL**, **CHUPATHINGY + PUBLIC**, **CHUPATHINGY** and **LEGACY**.
- **X** (**E**) refreshes the list.
- A game with a lock has a password. The game asks for it when you join.
- If you don't have the game's map, the game offers to download it when it can. See [Mods and custom maps](mods-and-custom-maps.md#maps-that-download-themselves).

You can also see every game on [stats.chupathingy.org](https://stats.chupathingy.org) and press **Join** there.

## Find a game (matchmaking)

1. From the main menu, pick **MULTIPLAYER**, then **FIND GAME**.
2. Pick a playlist. The game searches for players and joins the match it finds.
3. Pick **CANCEL** to stop searching. **B** goes back, and the search goes on.

In a party, the leader searches for everyone. FIND GAME is on the Delta Guide's **PARTY** page too. When matchmaking can't be used, the line beside FIND GAME says why.

## Host a game

1. In **ONLINE GAMES**, press **Y** (**Tab**) for **CREATE GAME**. Or pick **MULTIPLAYER > CREATE GAME > INTERNET**.
2. Pick a map and a game type.
3. **Server Setup** comes next. Set it up the way you like, then start the game.

Your game shows in the list for everyone. Friends can also join you from the Delta Guide.

Games you host play like the Xbox by default: no names over heads, and no watching other players while you wait to respawn. You can turn these on for your games in `config.toml` ([settings.md](../settings.md)).

### If friends can't join your game

Most homes need nothing. If friends still can't get in, forward a port on your router to your computer. Which one depends on how they join:

- From ONLINE GAMES, an invite or the Delta Guide: **UDP 2302**. Server Setup shows the port your game uses, and whether your router opened it by itself. If it shows another port (2303 when a Halo PC server on the same computer has 2302), forward that one.
- By DIRECT IP: **TCP and UDP 5150**.

To run a game all day without playing, use the [dedicated server](../../server/README.md).

## Play on your own network (LAN)

System Link works with no internet and no account.

- To join: **MULTIPLAYER > JOIN GAME > LAN**, then pick a game.
- To host: **MULTIPLAYER > CREATE GAME > LAN**.

Everyone on the same Wi-Fi or network sees the game.

## Join by address (Direct IP)

Use this for a game the list can't see, such as a friend's server.

1. Pick **MULTIPLAYER > JOIN GAME > LAN**.
2. Pick **DIRECT IP**, the last row (or press **X**).
3. Enter the host's address under **SERVER ADDRESS**. Add `:port` if the host doesn't use port 5150.
4. Pick **JOIN GAME**.

**RECENT** lists the last 5 addresses you joined.

Over the internet, the host opens **TCP and UDP 5150** on their router. A game with a password can't be joined by address: join it from its invite or from ONLINE GAMES. The Xbox menus don't have DIRECT IP.

## Play the campaign together (online co-op)

1. Pick **MULTIPLAYER > CREATE GAME > INTERNET**.
2. Switch the top row of the map list from **MULTIPLAYER** to **SINGLEPLAYER**.
3. Pick a level and a difficulty, then continue to Server Setup and start.

Friends join it like any other game. In the Xbox menus, it's **MULTIPLAYER > ONLINE CO-OP**.

**CO-OP CAMPAIGN** in the Multiplayer menu is split screen co-op on one screen, not an online game.

In online co-op:

- When you die, you watch a living teammate. Press **A** to switch to the next one.
- Pressing skip in a cutscene votes to skip it. It skips once more than half the players have voted.

As the host, you can change a few co-op rules on the setup screen's **SETTINGS > ALL** tab: **HIT ALLIES** (your shots hurt Marines), **PLAYER COLLISIONS** and **ENEMY SQUADS** (bigger enemy squads).

## The Delta Guide

Delta is Chupathingy's network: your profile, friends, parties and stats. The Delta Guide is where you use it in the game.

Open it with:

- **F3** on the keyboard (the backslash key `\` on a Mac),
- the **Guide** button on a controller,
- or **DELTA** in the pause menu.

**LB** and **RB** (**Q** and **E**) switch its pages:

| Page | What's there |
| --- | --- |
| FRIENDS | Who's online. Pick a friend to join their game or invite them to yours. |
| PARTY | Play together as a group of up to 8. When the leader joins a game, the party follows. |
| CLAN | Your clan, if you're in one. |
| PLAYERS HERE | The players in your game. Mute someone, add them as a friend, or report them on servers that take reports. |
| RECENT | Players from your last games. Add them as a friend or block them. |
| WORKSHOP | Halo maps from MCC's Steam Workshop ([more](mods-and-custom-maps.md#mcc-workshop)). |
| SERVICE RECORD | Your stats and medals. |
| SETTINGS | Most of the game's settings ([more](settings.md)). |

## Your Delta profile

A profile keeps your name verified, counts your games on your service record and lets you add friends. You can play without one.

To sign in:

1. Open the Delta Guide and pick **SIGN IN**. The game shows a code and a QR code.
2. On your phone or computer, go to [stats.chupathingy.org/connect](https://stats.chupathingy.org/connect) and enter the code, or scan the QR code.
3. Confirm in the game.

You can also press **Start** (**F2**) in ONLINE GAMES to link or see your profile.

## Parties

1. Open the Delta Guide and go to **PARTY**.
2. Pick **START A PARTY**, then **INVITE FRIENDS**.
3. Or pick **COPY PARTY LINK** and paste the link in Discord or any chat. Friends open it to join.

Got a code from a friend? Pick **JOIN WITH A CODE**.

The party leader has a few more buttons on PARTY:

- **WHO CAN JOIN**: who can join the party.
- **NEW PARTY CODE**: makes a new code. The old one stops working.
- **MAKE LEADER** and **KICK**: pick a member first.
- **BRING PARTY TO MY GAME**: turn it off if you want to join games alone.

## Blocking someone

On **FRIENDS** or **RECENT**, pick the player, then **BLOCK**. It ends the friendship and stops their requests and invites. Pick **UNBLOCK** to undo it.

## Notifications and streaming

In the Delta Guide's **SETTINGS > GUIDE** page:

- **NOTIFICATIONS IN GAME** shows Guide messages while you play.
- **FRIEND ONLINE ALERTS** tells you when a friend comes online.

Both are off until you turn them on.

**STREAMER MODE** is in **SETTINGS > NETWORK SETUP > CHAT**. With it on, other players show as their team in chat, blocked words are always hidden, and names are left out of friend and clan messages.

## Voice chat

Voice chat is off until you turn it on.

1. Open the Delta Guide and go to **SETTINGS**, then **SOUND**.
2. Set **VOICE CHAT** to **PUSH TO TALK** or **OPEN MIC**.

With push to talk, hold **V** or the D-pad right to talk. **B** or the D-pad left switches who hears you: your party, your team, players near you, or everyone if the host allows it. Voice is never recorded.

Voice chat works on Windows, Mac, Linux and Android.

## Playing with other Halo players

Custom Edition players on Halo PC can join Chupathingy servers. Chupathingy also plays with OpenCE players when the network versions match: their games are in the **LEGACY** list.

What your game shares online, and how to turn it off, is in [privacy.md](../privacy.md).

More detail for hosts and tinkerers: [online.md](../online.md).
