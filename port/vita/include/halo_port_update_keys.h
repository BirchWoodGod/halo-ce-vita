/*
HALO_PORT_UPDATE_KEYS.H

The public keys the Vita app's updater takes a release's list of files from
(update/vita_update_core.c, by the game's port/linux/src/update_signature.c,
which reads this file in a port's build: update_key.h): Ed25519, 32 bytes each.

The release key is the maintainer's. Its private half is made and kept by
them and is in no repository; docs/vita-updater.md says how it is made and how
its public half is put here (tools/vita_update_sign.py public). While it is
all zero the app has no key, and an app with no key never updates itself.

The test key below is in a build only when it is made for the updater's tests
(configure.py --vita-update-test, which port/vita/build.py refuses for the
release's title ID). Its private half is nobody's secret: nothing signed with
it is taken by any other build.
*/

#ifndef HALO_PORT_UPDATE_KEYS_H
#define HALO_PORT_UPDATE_KEYS_H

static const unsigned char update_public_keys[][32] =
{
#ifdef VITA_UPDATE_TEST
	/* THE TEST KEY: test builds only */
	{
		0xe5, 0xd0, 0xd7, 0xb5, 0xce, 0x28, 0x23, 0xab, 0xbd, 0xb7, 0xef, 0x59, 0x4a, 0xe6, 0xa4, 0x25,
		0x24, 0xcf, 0x8e, 0xec, 0xe3, 0xd0, 0xa4, 0xf8, 0x95, 0x8f, 0x0d, 0x52, 0x9f, 0x77, 0x2b, 0x77,
	},
#else
	/* the release key (not made yet: all zero, so this build has none) */
	{
		0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
		0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	},
#endif
};

#endif
