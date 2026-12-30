# For developers

The technical docs: how the game is built, how its parts work, and the formats other tools read. Looking for how to play? See [Help](play/README.md).

## Building and contributing

- [building.md](building.md): build the game on every platform.
- [CONTRIBUTING](../CONTRIBUTING.md): how to send a change.
- [ci.md](ci.md): the build and test workflows.
- [modules.md](modules.md): the source manifest every build reads, and how to move a file.
- [crash-symbols.md](crash-symbols.md): read a crash report with the release's symbols.
- [license.md](license.md) and [permissions.md](permissions.md): the license, the console SDK permission, and who gave permission for what.
- Platform notes: [Linux](../port/linux/README.md), [Windows](../port/windows/README.md), [macOS](../port/macos/README.md), [Android](../port/android/README.md), [FreeBSD](../port/unix/README.md), [iOS and tvOS](../port/ios/README.md).

## Reference for players who like detail

- [settings.md](settings.md): every setting in `config.toml`.
- [install.md](install.md): every download, where every file goes, package managers and update channels.
- [online.md](online.md): joining, hosting, Direct IP and hosting rules in full.
- [builds.md](builds.md): what each platform's build has.
- [maps.md](maps.md): every map folder and how the game reads it.
- [privacy.md](privacy.md): what the game sends, and how to turn it off.

## Mods and content

- [mods.md](mods.md): the mods folder and sound tags.
- [mod-assets.md](mod-assets.md): a mod's own medal icons, their keys and the SVG converter.
- [chimera-lua.md](chimera-lua.md): Chimera Lua scripts.
- [spv3.md](spv3.md): SPV3.
- [mcc.md](mcc.md) and [mcc_maps.md](mcc_maps.md): MCC Workshop and MCC maps.
- [halo2.md](halo2.md): Halo 2 and Halo 3 (Beta), Project Ark's modes.
- [ark.md](ark.md): Project Ark, the Halo 2 and Halo 3 compat layers, and the retired `--ark` test build.
- [features.md](features.md) and [known-issues.md](known-issues.md): what each game does, and the bugs we know about.
- [forge.md](forge.md): Forge and its layout files.
- [modes.md](modes.md), [bomb.md](bomb.md): game modes.
- [map-kinds.md](map-kinds.md), [stock-map-pairs.md](stock-map-pairs.md), [playlist-maps.md](playlist-maps.md): how maps are told apart, and playlist map sets.
- MCC behavior notes: [mcc_seats.md](mcc_seats.md), [mcc_damage_impulses.md](mcc_damage_impulses.md), [mcc_pickup_icons.md](mcc_pickup_icons.md), [mcc_race_movement_fades.md](mcc_race_movement_fades.md).

## Network and Delta

- [delta.md](delta.md) and [delta/](delta/README.md): Delta, its services and the number registry.
- [delta-implementation.md](delta-implementation.md), [delta-compatibility.md](delta-compatibility.md): how the game implements it.
- [opence-compat.md](opence-compat.md): the OpenCE compatibility wire.
- [server-badges.md](server-badges.md), [console-https.md](console-https.md).

## Servers

- [The server guide](../server/README.md), with [hosting](../server/docs/hosting.md), [settings](../server/docs/settings.md), [playlists](../server/docs/playlists.md), [moderation](../server/docs/moderation.md), [admin commands](../server/docs/admin.md) and [Docker](../server/docs/docker.md).
- [dedicated-server.md](dedicated-server.md): the game as a server on a desktop.

## Rendering and testing

- [renderer/DESIGN.md](renderer/DESIGN.md), [renderer-gate.md](renderer-gate.md), [picture-checks.md](picture-checks.md).
- [reading/](reading): notes on how Xbox audio and MCC level previews work.
- [release-notes/](release-notes): every release's notes.
