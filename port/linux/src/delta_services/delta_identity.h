/*
DELTA_IDENTITY.H

Service 2, identity: who plays, the same in every title. A player's one
Delta profile (its handle and Delta Tag, its devices: identity.c,
delta_profile.c) is their account in every title; no title signs up on its
own. This maps it to what a title's menus and a native core expect of a
console account:

- a stable 64-bit ID, from this copy's public player ID (its first 8
  bytes, read big-endian): the same in every title and every run, and the
  same ID the site's records use (they keep the whole 16 bytes);
- the Delta Tag as the gamertag, cut to the title's name length (15 for
  Halo 2 and Halo 3), in characters the menus' fonts have;
- guests: the other players on one machine (split screen). Guest n (1 to
  3) has the owner's ID with n in its top two bits (an owner's are 0), and
  their game profile's name, so a guest never needs a profile of their own.

A copy with no profile still has its ID (the player key's); its name is
the game profile's, as today.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef DELTA_IDENTITY_H
#define DELTA_IDENTITY_H

enum
{
	/* the most local players (the owner and three guests) */
	DELTA_IDENTITY_LOCAL_PLAYERS = 4,
	DELTA_IDENTITY_NAME_SIZE = 32,
	DELTA_IDENTITY_HANDLE_SIZE = 24,
	/* the public player ID's 32 hexadecimal digits */
	DELTA_IDENTITY_PLAYER_ID_SIZE = 33,
};

struct delta_identity_user
{
	/* the 64-bit ID (0: none; no player key on this copy) */
	unsigned long long id;
	/* the name the title shows: the Delta Tag, else the game profile's */
	char name[DELTA_IDENTITY_NAME_SIZE];
	/* the profile's handle ("" none) */
	char handle[DELTA_IDENTITY_HANDLE_SIZE];
	char player_id[DELTA_IDENTITY_PLAYER_ID_SIZE];
	/* 0 the owner, 1 to 3 a guest */
	int guest;
	/* the name is a Delta profile's (linked) */
	int delta;
};

/* the 64-bit ID of a public player ID (32 hexadecimal digits); 0 for text
that is not one */
unsigned long long delta_identity_id_of(const char *player_id);
/* a guest's ID (guest 1 to 3) on the owner's machine; the owner's for 0 */
unsigned long long delta_identity_guest_id(unsigned long long owner, int guest);
/* the guest number of an ID made by delta_identity_guest_id (0: the owner) */
int delta_identity_guest_of(unsigned long long id);
/* whether two IDs are the same player (a guest is not their owner) */
int delta_identity_same(unsigned long long a, unsigned long long b);
/* a name as a title's menus show it: printable ASCII (another character a
'?'), at most length characters; returns its length */
int delta_identity_menu_name(const char *name, int length, char *out, int size);

/* a local player (local 0 the owner, 1 to 3 guests) of a title, with the
game profile's name (local_name; NULL or "" none): DELTA_SERVICE_OK and
user filled; DELTA_SERVICE_OFFLINE with no player key (user still has the
local name); DELTA_SERVICE_BAD for another local index */
int delta_identity_user(int title, int local, const char *local_name, struct delta_identity_user *user);

#endif
