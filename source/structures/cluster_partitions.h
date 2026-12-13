/*
CLUSTER_PARTITIONS.H

header included in hcex build.
*/

#ifndef __CLUSTER_PARTITIONS_H
#define __CLUSTER_PARTITIONS_H
#pragma once

/* ---------- headers */

#include "math/real_math.h"
#include "memory/data.h"

/* ---------- constants */

/* ---------- macros */

/* ---------- structures */

struct cluster_partition
{
	long *cluster_first_data_references;
	struct data_array *data_reference_data;
	struct data_array *cluster_reference_data;
	/* port: where a datum's references are in the clusters' lists
	(cluster_partitions.c's cluster_partition_port_remove), by absolute
	index: the reference before each in its cluster's list, and each
	cluster reference's reference in its cluster's list. Not in the game
	state. */
	long *port_previous_references;
	long *port_cluster_data_references;
	/* port: counts each change to the clusters' lists (and each forgetting
	of them), for what is kept of them while they don't change
	(object_lights.c's lights_port_cluster) */
	unsigned long port_modification_count;
#ifdef HALO_PORT_CLUSTER_OBJECT_LISTS
	/* port: the same for each cluster's list of data, by cluster index
	(object_bounds_cache.c's lists of a cluster's objects). Not in the game
	state. From GulchCE by chestahh (granted 2026-11-26) */
	unsigned long *port_cluster_modification_counts;
#endif
};

/* ---------- prototypes/CLUSTER_PARTITIONS.C */

void cluster_partition_new(
	struct cluster_partition *partition,
	char const *name);
void cluster_partition_make_valid(
	struct cluster_partition *partition);
void cluster_partition_make_invalid(
	struct cluster_partition *partition);
void cluster_partition_delete(
	struct cluster_partition *partition);
void cluster_partition_copy(
	struct cluster_partition *result,
	struct cluster_partition const *source);
/* port: every partition forgets where its references are (the game state
holding them is about to be loaded: game_state.c's before-load procs) */
void cluster_partitions_port_forget(
	void);
#ifdef HALO_PORT_CLUSTER_OBJECT_LISTS
/* port: the changes to the cluster's list of data so far
(port_cluster_modification_counts); 0 for a cluster index out of range */
unsigned long cluster_partition_port_cluster_changes(
	struct cluster_partition const *partition,
	short cluster_index);
#endif
void cluster_partition_reconnect(
	struct cluster_partition *partition,
	long datum_index,
	long *first_cluster_reference,
	real_point3d const *position,
	float radius,
	struct location const *location);
void cluster_partition_disconnect(
	struct cluster_partition *partition,
	long datum_index,
	long *first_cluster_reference);
long cluster_partition_get_first_datum(
	struct cluster_partition const *partition,
	long *reference_index,
	short cluster_index);
long cluster_partition_get_next_datum(
	struct cluster_partition const *partition,
	long *reference_index);
#ifdef HALO_CONSOLE_COLLISION_CACHES
/* port: the cluster's datums, in the order cluster_partition_get_first_datum
and _get_next_datum walk them, put in indices; NONE (walk them so) for a
list longer than maximum. The last lists asked for are kept until their
partition's lists change (cluster_partitions.c; halo_console_features.h) */
long cluster_partition_get_cluster_datums(
	struct cluster_partition const *partition,
	short cluster_index,
	long *indices,
	long maximum);
/* port: whether the calling thread may use the collision caches (the kept
lists here, collisions.c's tables of a cluster's objects): a port that runs
the game's tick on a thread of its own, while another thread could make
collision tests too, points it at a function that says whether the calling
thread is the tick's; the others read the lists as before. NULL (the
default): every thread is the tick's, as on every build today */
extern boolean (*collision_caches_tick_thread)(void);
/* port: HALO_COLLISION_CACHES_VERIFY=1: each list (cache 0) or table (1)
found kept is read again and compared, a difference logged (debug.txt), and
how many were asked for and found, every 65536 asked for */
boolean collision_caches_verify(void);
void collision_caches_verify_count(short cache, boolean found, boolean same);
#endif
long cluster_partition_get_first_cluster(
	struct cluster_partition const *partition,
	long *reference_index,
	long first_cluster_reference);
long cluster_partition_get_next_cluster(
	struct cluster_partition const *partition,
	long *reference_index);


/* ---------- globals */

/* ---------- public code */

#endif // __CLUSTER_PARTITIONS_H
