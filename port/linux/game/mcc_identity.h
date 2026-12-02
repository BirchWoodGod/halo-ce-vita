/* MCC session identity is independent of a client's installation folder. */
#ifndef MCC_IDENTITY_H
#define MCC_IDENTITY_H
#ifndef HALO_MCC
#include "halo_port_features.h" /* HALO_MCC */
#endif
struct network_game;
struct mcc_runtime;
struct mcc_cache_source;
int mcc_identity_prepare_host(char const *name);
/* port: whether the host's settings for the map may go out (an MCC map's
once its identity is prepared, #1129), and the identity let go with its
server */
int mcc_identity_host_ready(char const *map);
void mcc_identity_host_clear(void);
/* port: (network_server_message_handler.c) the host's MCC bytes of a 43-layout
settings record, over a fragment of it */
void mcc_identity_host_overlay(char const *map, long record_size, long name_offset, long offset, long length,
    unsigned char *data);
/* port: (network_distributed.c) the host's identity as OpenCE's admission
hold carries it (196 bytes: the 128-byte map name field with its Workshop
tail, the content and metadata digests, the checksum left zero): 0 while
this host has no MCC identity */
int mcc_identity_host_admission(unsigned char identity[196]);
/* port: (network_client_message_handler.c) a settings record received whole */
void mcc_identity_wire_record(unsigned char const *record, long size, int recognized);
int mcc_identity_accept(struct network_game const *game);
void mcc_identity_disconnect(void);
char const *mcc_identity_local_name(char const *name);
int mcc_identity_check(char const *name);
int mcc_identity_loaded(char const *name, struct mcc_runtime *runtime);
/* chester (GulchCE): name's package against the host's digest, with each of
this machine's base resource sets in turn: 1 and the sets chosen, 0 for no
match, -1 if it can't be read (reason says why) */
int mcc_content_match(char const *name, unsigned char const digest[32], char paths[2][128],
    char *reason, unsigned long reason_size);
/* the joined game's chosen base resource sets for name's map: 0 for the
loader's own choice */
int mcc_identity_resources(char const *name, char paths[2][128]);
int mcc_resources_fingerprint(struct mcc_runtime *runtime, unsigned char digest[32]);
#if defined(HALO_MCC) && !HALO_MCC
/* no MCC maps in this build (HALO_MCC, halo_port_features.h): the hooks
the shared code calls do nothing, their arguments unevaluated */
#define mcc_identity_accept(a0) ((void)sizeof(a0), (int)1)
#define mcc_identity_disconnect() ((void)0)
#define mcc_identity_prepare_host(a0) ((void)sizeof(a0), (int)0)
#define mcc_identity_host_ready(a0) ((void)sizeof(a0), (int)1)
#define mcc_identity_host_clear() ((void)0)
#define mcc_identity_host_overlay(a0, a1, a2, a3, a4, a5) \
	((void)sizeof(a0), (void)sizeof(a1), (void)sizeof(a2), (void)sizeof(a3), (void)sizeof(a4), (void)sizeof(a5))
#define mcc_identity_wire_record(a0, a1, a2) ((void)sizeof(a0), (void)sizeof(a1), (void)sizeof(a2))
#define mcc_identity_host_admission(a0) ((void)sizeof(a0), (int)0)
#endif

#endif
