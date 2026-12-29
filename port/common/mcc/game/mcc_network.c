#ifndef HALO_MCC
#include "../../../linux/include/halo_port_features.h"
#endif
#if !defined(HALO_MCC) || HALO_MCC /* Halo MCC maps (halo_port_features.h, above): a console builds this to nothing */
#include "cseries.h"
#include "../../../linux/game/mcc_network.h"
#include "../../../linux/game/mcc_object_names_network.h"
#include "../../../linux/game/mcc_grenades.h"
#include "../../../linux/game/mcc_campaign.h"
#include "../../../linux/game/mcc_cache.h"
#include "game/game.h"
#include "game/players.h"
#include "objects/objects.h"
#include "units/units.h"
#include "../../../linux/game/network_distributed.h"
#include "../../../linux/game/mcc_network_messages.h"
#include <math.h>
#ifdef HALO_GAME_BROWSER
#include "../../../linux/src/delta_wire.h"
#include "../../../linux/src/delta_peer.h"
#endif

struct mcc_network_inventory {
    long unit;
    byte counts[2];
    byte reserved[2];
};
typedef char mcc_network_inventory_size[sizeof(struct mcc_network_inventory) == 8 ? 1 : -1];
struct mcc_network_history {
    long unit;
    byte counts[2];
    long changed[2];
    long sent;
};
static struct mcc_network_history mcc_network_sent[MAXIMUM_TRACKED_OBJECTS];
static struct mcc_network_history mcc_network_own[MAXIMUM_TRACKED_OBJECTS];
static long mcc_network_last_tick = NONE;
#ifdef HALO_GAME_BROWSER
/* (where a client's Delta Peer hands its host's grenade counts, below) */
static const struct delta_peer_grenades_client mcc_network_grenades_client;
#endif

void mcc_network_new_game(void)
{
    long slot;
#ifdef HALO_GAME_BROWSER
    delta_peer_game_set_grenades_client(&mcc_network_grenades_client);
#endif
    mcc_object_names_network_reset();
    csmemset(mcc_network_sent, 0, sizeof(mcc_network_sent));
    csmemset(mcc_network_own, 0, sizeof(mcc_network_own));
    mcc_network_last_tick = NONE;
    for (slot = 0; slot < MAXIMUM_TRACKED_OBJECTS; ++slot) {
        mcc_network_sent[slot].unit = mcc_network_own[slot].unit = NONE;
        mcc_network_sent[slot].sent = NONE;
        mcc_network_own[slot].changed[0] = mcc_network_own[slot].changed[1] = NONE;
    }
}

static void mcc_network_observe_clock(long now)
{
    /* Checkpoint restores rewind simulation time but not these private caches. */
    if (mcc_network_last_tick != NONE && now < mcc_network_last_tick)
        mcc_network_new_game();
    mcc_network_last_tick = now;
}

word mcc_network_inventory_entry_size(void) { return sizeof(struct mcc_network_inventory); }
word mcc_network_campaign_entry_size(void) { return MCC_CAMPAIGN_SNAPSHOT_BYTES; }

static void mcc_network_campaign_tick(long now)
{
    /* port: (mcc_network_messages.h) */
    if (!network_distributed_mcc_session()) return;
    struct {
        struct distributed_message_header header;
        byte state[MCC_CAMPAIGN_SNAPSHOT_BYTES];
    } message;
    if (!mcc_cache_tags_loaded() || game_connection()!=_game_connection_network_server || now%3) return;
    /* Complete replacement snapshots also repair lost packets and late joins.
     * OpenCE's normal host-only transport and stale-tick checks apply. */
    mcc_campaign_snapshot(message.state);
    distributed_send(&message,_distributed_message_mcc_campaign,1,sizeof(message),_distributed_to_clients);

}

void mcc_network_handle_campaign(void const *entries, short count)
{
    if (mcc_cache_tags_loaded() && game_connection()==_game_connection_network_client && count==1)
        mcc_campaign_restore(entries,MCC_CAMPAIGN_SNAPSHOT_BYTES);
}

/* the next unit whose third and fourth counts are due to the clients (changed,
 * or not said for a second), from the iterator on: FALSE when none is left */
static boolean mcc_network_next_due(struct object_iterator *iterator, long now, byte counts[2])
{
    while (object_iterator_next(iterator)) {
        long slot = DATUM_INDEX_TO_ABSOLUTE_INDEX(iterator->index);
        struct mcc_network_history *previous;
        if (slot < 0 || slot >= MAXIMUM_TRACKED_OBJECTS || !distributed_object_index_valid(iterator->index)) continue;
        counts[0] = (byte)mcc_grenades_get(iterator->index, 2);
        counts[1] = (byte)mcc_grenades_get(iterator->index, 3);
        previous = &mcc_network_sent[slot];
        if (previous->unit == iterator->index && previous->counts[0] == counts[0] && previous->counts[1] == counts[1] &&
            previous->sent != NONE && now - previous->sent < TICKS_PER_SECOND) continue;
        previous->unit = iterator->index; previous->counts[0] = counts[0]; previous->counts[1] = counts[1]; previous->sent = now;
        return TRUE;
    }
    return FALSE;
}

#ifdef HALO_GAME_BROWSER
/* port: an OpenSauce map's third and fourth counts (mcc_grenades.c), which no
 * game message carries outside an MCC session: over Delta Peer, to the clients
 * that agreed to grenade_counts (docs/delta/peer.md, Grenade counts). A machine
 * without it (OpenCE's, an older build) is sent nothing, and the game's own
 * messages are unchanged */
static void mcc_network_host_delta_grenades(long now)
{
    static struct delta_wire_grenade_counts message;
    struct object_iterator iterator;
    byte counts[2];
    if (!delta_peer_game_grenades_clients()) return;
    message.count = 0;
    object_iterator_new(&iterator, _object_mask_unit, 0);
    while (mcc_network_next_due(&iterator, now, counts)) {
        struct delta_wire_grenade_count *entry = &message.entries[message.count];
        entry->object = (delta_u32)iterator.index;
        entry->counts[0] = (unsigned char)MIN(counts[0], DELTA_WIRE_MAXIMUM_GRENADE_COUNT);
        entry->counts[1] = (unsigned char)MIN(counts[1], DELTA_WIRE_MAXIMUM_GRENADE_COUNT);
        if (++message.count == DELTA_WIRE_MAXIMUM_GRENADE_COUNTS) {
            delta_peer_game_send_grenade_counts(NONE, &message);
            message.count = 0;
        }
    }
    if (message.count) delta_peer_game_send_grenade_counts(NONE, &message);
}
#endif

void mcc_network_host_tick(void)
{
    struct {
        struct distributed_message_header header;
        struct mcc_network_inventory entries[64];
    } message;
    struct object_iterator iterator;
    short count = 0;
    long now = game_time_get();
    short limit = MIN(64, DATAGRAM_ENTRIES(struct mcc_network_inventory));
    byte counts[2];
    /* port: (mcc_network_messages.h) */
    if (!network_distributed_mcc_session()) {
#ifdef HALO_GAME_BROWSER
        /* (an OpenSauce map's four grenade types: Delta Peer's, above) */
        if (mcc_grenades_active() && !mcc_cache_tags_loaded() && mcc_grenades_type_count() > 2 &&
            game_connection() == _game_connection_network_server && !(now % 3)) {
            mcc_network_observe_clock(now);
            mcc_network_host_delta_grenades(now);
        }
#endif
        return;
    }
    mcc_network_campaign_tick(now);
    mcc_object_names_host_tick();
    if (!mcc_grenades_active() || mcc_grenades_type_count() <= 2 ||
        game_connection() != _game_connection_network_server || now % 3) return;
    mcc_network_observe_clock(now);
    object_iterator_new(&iterator, _object_mask_unit, 0);
    while (mcc_network_next_due(&iterator, now, counts)) {
        message.entries[count].unit = iterator.index;
        message.entries[count].counts[0] = counts[0]; message.entries[count].counts[1] = counts[1];
        message.entries[count].reserved[0] = message.entries[count].reserved[1] = 0;
        if (++count == limit) {
            distributed_send(&message, _distributed_message_mcc_grenades, count,
                (word)(sizeof(message.header) + count * sizeof(message.entries[0])), _distributed_to_clients);
            count = 0;
        }
    }
    if (count) distributed_send(&message, _distributed_message_mcc_grenades, count,
        (word)(sizeof(message.header) + count * sizeof(message.entries[0])), _distributed_to_clients);
}

static struct mcc_network_history *mcc_network_note_own(long unit_index, boolean compare)
{
    long slot = DATUM_INDEX_TO_ABSOLUTE_INDEX(unit_index);
    struct mcc_network_history *own;
    short type;
    if (slot < 0 || slot >= MAXIMUM_TRACKED_OBJECTS) return NULL;
    own = &mcc_network_own[slot];
    if (own->unit != unit_index) {
        own->unit = unit_index; compare = FALSE;
        own->changed[0] = own->changed[1] = NONE;
    }
    for (type = 0; type < 2; ++type) {
        byte count = (byte)mcc_grenades_get(unit_index, (short)(type + 2));
        if (compare && count < own->counts[type]) own->changed[type] = game_time_get();
        own->counts[type] = count;
    }
    return own;
}

void mcc_network_client_tick(void)
{
    short local;
    if (!mcc_grenades_active() || game_connection() != _game_connection_network_client) return;
    mcc_network_observe_clock(game_time_get());
    for (local = 0; local < MAXIMUM_LOCAL_PLAYERS; ++local) {
        long player_index = local_player_get_player_index(local);
        struct player_datum *player = player_index != NONE ? player_try_and_get(player_index) : NULL;
        long unit = distributed_living_unit(player);
        if (unit != NONE) mcc_network_note_own(unit, TRUE);
    }
}

/* a unit's third and fourth counts as the host has them: taken, but for the
 * local player's own unit right after it threw one (its own count, lower,
 * stands until the host's could have heard of the throw) */
static void mcc_network_take_counts(long unit_index, byte const counts[2])
{
    struct unit_datum *unit;
    struct mcc_network_history *own = NULL;
    short type;
    real round_trip;
    if (counts[0] > 127 || counts[1] > 127 ||
        !distributed_object_index_valid(unit_index) || !network_objects_client_has(unit_index)) return;
    unit = object_try_and_get_and_verify_type(unit_index, _object_mask_unit);
    if (!unit) return;
    if (unit->unit.player_index != NONE && distributed_player_is_local(unit->unit.player_index))
        own = mcc_network_note_own(unit_index, TRUE);
    round_trip = distributed_own_round_trip_ticks();
    if (!(round_trip > 0.0f)) round_trip = 6.0f;
    if (round_trip > 60.0f) round_trip = 60.0f;
    for (type = 0; type < 2; ++type) {
        short current = mcc_grenades_get(unit_index, (short)(type + 2));
        if (!own || counts[type] < current || own->changed[type] == NONE ||
            game_time_get() - own->changed[type] > (long)ceil(round_trip) + 5)
            mcc_grenades_set(unit_index, (short)(type + 2), counts[type]);
    }
    if (own) mcc_network_note_own(unit_index, FALSE);
}

void mcc_network_handle_inventories(void const *entries, short count)
{
    short entry;
    if (!mcc_grenades_active() || game_connection() != _game_connection_network_client || count < 0 || count > 255) return;
    mcc_network_observe_clock(game_time_get());
    for (entry = 0; entry < count; ++entry) {
        struct mcc_network_inventory inventory;
        csmemcpy(&inventory, (byte const *)entries + entry * sizeof(inventory), sizeof(inventory));
        if (inventory.reserved[0] || inventory.reserved[1]) continue;
        mcc_network_take_counts(inventory.unit, inventory.counts);
    }
}

#ifdef HALO_GAME_BROWSER
/* (a client) its host's GRENADE_COUNTS (Delta Peer): an OpenSauce map's third
 * and fourth counts, outside an MCC session (where the game's own message
 * carries them) */
static void mcc_network_delta_grenades(void *context, const struct delta_wire_grenade_counts *message)
{
    int entry;
    (void)context;
    if (!mcc_grenades_active() || mcc_cache_tags_loaded() || mcc_grenades_type_count() <= 2 ||
        game_connection() != _game_connection_network_client) return;
    mcc_network_observe_clock(game_time_get());
    for (entry = 0; entry < message->count; ++entry) {
        byte counts[2];
        counts[0] = message->entries[entry].counts[0];
        counts[1] = message->entries[entry].counts[1];
        mcc_network_take_counts((long)message->entries[entry].object, counts);
    }
}

static const struct delta_peer_grenades_client mcc_network_grenades_client = {NULL, mcc_network_delta_grenades};
#endif
#endif /* HALO_MCC */
