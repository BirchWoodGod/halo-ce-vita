/* The Steam Workshop item an MCC package came from: its id and title, as the
 * host tells them to a joiner, and the joiner texts built from them. */
#ifndef MCC_WORKSHOP_H
#define MCC_WORKSHOP_H

#include <stddef.h> /* wchar_t */

#define MCC_WORKSHOP_ID_SIZE 24
#define MCC_WORKSHOP_TITLE_SIZE 40
#define MCC_WORKSHOP_SIDECAR "workshop_id.txt"

/* Where the item travels: the bytes of the 128-byte map name after the name's
 * own terminator (names stop at 63 characters). MCC protocol 64 introduces
 * this advisory record; content fingerprints alone still decide admission. */
#define MCC_WORKSHOP_WIRE_OFFSET 64
#define MCC_WORKSHOP_WIRE_SIZE 64
#define MCC_WORKSHOP_WIRE_VERSION 1

struct mcc_workshop_item {
    char id[MCC_WORKSHOP_ID_SIZE];        /* decimal digits; "" when the package is not a Workshop item */
    char title[MCC_WORKSHOP_TITLE_SIZE];  /* printable ASCII; "" when unknown */
};

enum mcc_workshop_refusal {
    MCC_WORKSHOP_NOT_WORKSHOP,   /* the host's map has no item id */
    MCC_WORKSHOP_MISSING,        /* no local package positively identifies the item */
    MCC_WORKSHOP_DIFFERS         /* an identified package lacks the matching level/content */
};

/* A sidecar's text: line 1 the item id (1 to 20 digits), optional line 2 its
 * title. 1 when it holds a valid id. */
int mcc_workshop_parse_sidecar(char const *text, struct mcc_workshop_item *item);
/* A package's ModInfo.json (length bytes): a Halo 1 package's Workshop item id,
 * ModIdentifier > HostedModIds > SteamWorkshopId, a number or a string kept as
 * its digits (1 to 20, not 0), and its title, Title > Neutral. 1 when it holds
 * a valid id. */
int mcc_workshop_parse_modinfo(char const *text, int length, struct mcc_workshop_item *item);
/* port: the same for a package of any of games (WORKSHOP_GAME_* bits,
 * workshop_games.h): Halo 2's and Halo 3's items as Halo 1's */
int mcc_workshop_parse_modinfo_games(char const *text, int length, int games, struct mcc_workshop_item *item);
/* The package folder of a canonical name, mcc_maps\<folder>\<level>: 1 and the
 * folder, or 0 for a loose map. */
int mcc_workshop_package_folder(char const *name, char folder[64]);
/* The item a local package belongs to: its folder named by the item id (as
 * Steam names it), MCC_WORKSHOP_SIDECAR in the folder, or the id its
 * ModInfo.json names. 1 when known. */
int mcc_workshop_local_item(char const *name, struct mcc_workshop_item *item);
/* A level's name made readable: "pat_beavercreek" to "Pat Beavercreek". */
void mcc_workshop_title_from_level(char const *name, char title[MCC_WORKSHOP_TITLE_SIZE]);
/* Put the item into the unused bytes of a map name record (size 128), or
 * clear them when the item has no id. */
void mcc_workshop_wire_pack(char name[128], struct mcc_workshop_item const *item);
/* The item a map name record carries; 1 when it carries a valid one. */
int mcc_workshop_wire_unpack(char const name[128], struct mcc_workshop_item *item);
/* port: (listings: a host's announcement, the probe) the item of a game's map
 * name record: its Workshop tail, else, for an MCC level in a folder named by
 * an item id, that item; 1 when there is one with an id */
int mcc_workshop_listing(char const name[128], struct mcc_workshop_item *item);
/* port: (a host's announcement) an MCC level's name for players without it:
 * catalog_name, this machine's name for the level (NULL for none), when it
 * is more than the level's file made readable ("Blood Gulch" for
 * mcc_maps\<item>\20), else item_title; printable ASCII, 1 when there is one */
int mcc_workshop_map_title(char const *level, wchar_t const *catalog_name, char const *item_title, char *title,
    unsigned size);
/* port: (a joiner, refused) the item of the host's map name record: its
 * Workshop tail, else, for an MCC level in a folder the host named by an item
 * id (as Steam names it: OpenCE's hosts send no tail,
 * tools/tests/opence_mcc), that item, its title Steam's when this machine
 * knows the item, else ""; never this machine's own sidecar for a folder of
 * the same name. 1 when there is one. Advisory only: the content fingerprint
 * still decides the join */
int mcc_workshop_host_item(char const name[128], struct mcc_workshop_item *item);
/* The joiner's text; title is the host's, or the level's readable name. */
void mcc_workshop_refusal_text(enum mcc_workshop_refusal kind, struct mcc_workshop_item const *item,
    char const *level, char *text, unsigned size);

#if defined(HALO_MCC) && !HALO_MCC
/* no MCC maps in this build (HALO_MCC, halo_port_features.h): a listing
has no Workshop item (a console's game list: its host's announcement) */
#define mcc_workshop_listing(a0, a1) ((void)sizeof(a0), (void)sizeof(a1), 0)
#define mcc_workshop_map_title(a0, a1, a2, a3, a4) \
    ((void)sizeof(a0), (void)sizeof(a1), (void)sizeof(a2), (void)sizeof(a3), (void)sizeof(a4), 0)
#endif
#endif
