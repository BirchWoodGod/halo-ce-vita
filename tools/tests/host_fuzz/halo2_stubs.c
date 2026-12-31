/* halo2_stubs.c: Halo 2 and Halo 3 modes (their Forge, films and MCC damage
rules too) and Ragdolls' props, as a build without them answers:
configure.py --halo2 builds the network units with calls into them. No mode
active, nothing to send, read or refuse. Taken by client_messages,
client_messages_44, distributed_messages, mcc_prepare and server_messages
(#4087). Weak, so that a target that links the real unit gets that one. */

typedef unsigned char boolean;
union real_point3d;
struct player_profile;
struct network_game_client;
struct network_game_server_client_machine;
struct damage_data;
struct damage_definition;
union real_vector3d;

#define STUB __attribute__((weak))

/* (halo2_mode.c) */
STUB boolean halo2_mode_active(void) { return 0; }
STUB boolean halo3_mode_active(void) { return 0; }
STUB boolean halo2_mode_join_message(char const *text) { (void)text; return 0; }
STUB void halo2_mode_join_profile(short local_player_index, struct player_profile *profile)
{
	(void)local_player_index;
	(void)profile;
}
STUB boolean halo2_mode_join_refused(char const *map_name, unsigned long version, struct network_game_client *client)
{
	(void)map_name;
	(void)version;
	(void)client;
	return 0;
}
STUB boolean halo2_mode_switch_to_title(int title, char const *link, unsigned long address)
{
	(void)title;
	(void)link;
	(void)address;
	return 0;
}
STUB int halo2_mode_title_playable(int title) { (void)title; return 0; }
STUB boolean halo2_mode_remote_machine_refused(unsigned long address) { (void)address; return 0; }
STUB boolean halo2_mode_pixels_range_contains(long offset, long size)
{
	(void)offset;
	(void)size;
	return 0;
}
/* (Halo's own size: no mode's larger cache) */
STUB unsigned long halo2_mode_tag_cache_size(unsigned long halo_size) { return halo_size; }

/* (h2_lobby_info.c, h2_emblem_net.c, h2_net_stamp.c, h3_host_migration.c:
lobby and join messages, none taken) */
STUB boolean h2_lobby_info_message(void const *message, long size)
{
	(void)message;
	(void)size;
	return 0;
}
STUB boolean h2_emblem_net_lobby_message(long machine_index, void const *message, long size)
{
	(void)machine_index;
	(void)message;
	(void)size;
	return 0;
}
STUB boolean h2_net_stamp_refused(boolean started) { (void)started; return 0; }
STUB boolean h3_host_migration_rejoin_message(struct network_game_server_client_machine *machine,
	void const *message, long size)
{
	(void)machine;
	(void)message;
	(void)size;
	return 0;
}

/* (each mode's distributed entries: no size, nothing handled or sent) */
#define ENTRIES(name) \
	STUB unsigned short name##_entry_size(void) { return 0; } \
	STUB void name##_handle(void const *entries, short count, long machine_index) \
	{ \
		(void)entries; \
		(void)count; \
		(void)machine_index; \
	}
ENTRIES(h2_dual_wield_network)
ENTRIES(h2_emblem_net)
ENTRIES(h2_medals_network)
ENTRIES(h2_net_stamp)
ENTRIES(h3_appearance_net)
ENTRIES(h3_equipment_net)
ENTRIES(h3_host_migration)
ENTRIES(forge_network)
#undef ENTRIES

STUB void h2_dual_wield_network_host_tick(void) {}
STUB void h2_emblem_net_client_tick(void) {}
STUB void h2_emblem_net_host_tick(void) {}
STUB void h2_emblem_net_send_all(long machine_index) { (void)machine_index; }
STUB void h2_medals_network_send(boolean refresh) { (void)refresh; }
STUB void h2_medals_network_send_all(long machine_index) { (void)machine_index; }
STUB void h2_net_stamp_send(long machine_index) { (void)machine_index; }
STUB void h3_appearance_net_client_tick(void) {}
STUB void h3_appearance_net_host_tick(void) {}
STUB void h3_appearance_net_send_all(long machine_index) { (void)machine_index; }
STUB void h3_equipment_net_host_tick(void) {}
STUB void h3_equipment_net_send_all(long machine_index) { (void)machine_index; }
STUB boolean h3_equipment_net_refuses_hit(long shooter_unit_index, boolean explosion, union real_point3d const *at,
	union real_point3d const *target)
{
	(void)shooter_unit_index;
	(void)explosion;
	(void)at;
	(void)target;
	return 0;
}
STUB void h3_host_migration_client_tick(void) {}
STUB boolean h3_host_migration_host_leaving(void) { return 0; }
STUB void h3_host_migration_host_tick(void) {}
STUB boolean h3_level_direct_loaded(void) { return 0; }
STUB boolean h3_level_odst(void) { return 0; }
STUB void h3_objphys_network_host_tick(void) {}
STUB unsigned short h3_campaign_coop_zone_mask(void) { return 0; }
STUB boolean h3_campaign_coop_client_structure_bsp(short index, unsigned short zone_mask)
{
	(void)index;
	(void)zone_mask;
	return 0;
}

/* (h3_film.c: no film recorded) */
STUB void h3_film_client_state_begin(void) {}
STUB void h3_film_client_state_end(void) {}
STUB boolean h3_film_machine_is_client(long machine_index) { (void)machine_index; return 0; }
STUB void h3_film_reconcile(long object_index, union real_point3d const *position, union real_vector3d const *forward,
	union real_vector3d const *up, union real_vector3d const *velocity, union real_vector3d const *angular_velocity,
	float blend_distance)
{
	(void)object_index;
	(void)position;
	(void)forward;
	(void)up;
	(void)velocity;
	(void)angular_velocity;
	(void)blend_distance;
}
STUB void h3_film_report_damage(struct damage_data const *damage, long object_index, short node_index,
	short region_index, short material_index, union real_vector3d const *normal)
{
	(void)damage;
	(void)object_index;
	(void)node_index;
	(void)region_index;
	(void)material_index;
	(void)normal;
}

/* (h2_tag_map.c: no tags by name to turn; the message as it is) */
STUB void *h2_tag_map_out(void *message, unsigned short size) { (void)size; return message; }
STUB void const *h2_tag_map_in(void const *message, unsigned short size) { (void)size; return message; }

/* (forge_network.inc: no network Forge game) */
STUB boolean forge_network_holds(long object_index) { (void)object_index; return 0; }
STUB void forge_network_host_tick(void) {}
STUB void forge_network_send_all(long machine_index) { (void)machine_index; }

/* (h2_net_kinds.c: no mode's kinds, none held back) */
STUB boolean h2_net_kind_known(int type) { (void)type; return 0; }
STUB boolean h2_net_kind_held_back(int type) { (void)type; return 0; }
STUB void h2_net_kind_sent(int type, int size)
{
	(void)type;
	(void)size;
}

/* (h2_board_net.c, h2_dual_wield.c, h2_damage.c, h2_glass.c) */
STUB void h2_board_net_handle_animation(long unit_index, short animation_index, unsigned char number)
{
	(void)unit_index;
	(void)animation_index;
	(void)number;
}
STUB boolean h2_board_net_seat_boarded(long unit_index, long vehicle_index, short seat_index)
{
	(void)unit_index;
	(void)vehicle_index;
	(void)seat_index;
	return 0;
}
STUB boolean h2_board_net_seat_now(long unit_index, long vehicle_index, short seat_index)
{
	(void)unit_index;
	(void)vehicle_index;
	(void)seat_index;
	return 0;
}
STUB void h2_board_net_seat_taken(long unit_index, long vehicle_index, short seat_index)
{
	(void)unit_index;
	(void)vehicle_index;
	(void)seat_index;
}
/* (no left-hand weapon: NONE) */
STUB long dual_wield_left_weapon(long unit_index) { (void)unit_index; return -1; }
STUB boolean h2_damage_rules(void) { return 0; }
STUB boolean h2_glass_on(void) { return 0; }
STUB boolean h2_glass_net_set_broken(short index) { (void)index; return 0; }
STUB void h2_glass_net_tick(void) {}

/* (damage.c: the game's, which the Halo 2 damage path calls; no objects
here to damage) */
STUB void area_of_effect_cause_damage(struct damage_data *damage, long unused_object_index)
{
	(void)damage;
	(void)unused_object_index;
}

/* (mcc_damage.c: no unit spared) */
STUB boolean mcc_damage_spares_player(struct damage_definition const *definition, long object_index)
{
	(void)definition;
	(void)object_index;
	return 0;
}

/* (ragdolls_props.c) */
STUB unsigned short ragdolls_props_network_entry_size(void) { return 0; }
STUB void ragdolls_props_network_handle_states(void const *entries, short count)
{
	(void)entries;
	(void)count;
}
STUB void ragdolls_props_network_host_tick(void) {}
