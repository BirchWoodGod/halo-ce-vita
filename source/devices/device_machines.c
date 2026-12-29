/*
DEVICE_MACHINES.C

symbols in this file:
00084100 0010:
	_machines_initialize (0000)
00084110 0010:
	_machines_dispose (0000)
00084120 0010:
	_machines_initialize_for_new_map (0000)
00084130 0010:
	_machines_dispose_from_old_map (0000)
00084140 0080:
	_machine_place (0000)
000841C0 0080:
	_machine_new (0000)
00084240 0010:
	_machine_delete (0000)
00084250 0030:
	_machine_bumped (0000)
00084280 0050:
	_machine_try_to_open_with_damage (0000)
000842D0 0400:
	_machine_update (0000)
*/

/* ---------- headers */

#include "cseries.h"

#include "device_machines.h"
#include "game/game.h"
#include "game/game_allegiance.h"
#include "memory/data.h"
#include "units/bipeds.h"
#include "units/unit_definitions.h"

/* ---------- constants */

enum
{
	_machine_type_door = 0,
	_machine_type_platform = 2,
};

enum
{
	_device_position_changed_bit = 2,
};

enum
{
	_object_function2_active_bit = 2,
	_object_runtime_unit_cannot_open_doors_automatically_bit = 14,
};

/* ---------- macros */

/* ---------- structures */

struct device_group_datum
{
	short identifier;
	word pad;
	real actual_value;
};

/* ---------- prototypes */

/* ---------- globals */

/* ---------- public code */

void machines_initialize(
	void)
{
	return;
}

void machines_dispose(
	void)
{
	return;
}

void machines_initialize_for_new_map(
	void)
{
	return;
}

void machines_dispose_from_old_map(
	void)
{
	return;
}

void machine_place(
	long machine_index,
	struct scenario_machine_datum *scenario_machine)
{
	struct machine_datum *machine = machine_get(machine_index);

	device_add_scenario_information(machine_index, &scenario_machine->device);
	if (TEST_FLAG(scenario_machine->flags, _machine_does_not_operate_automatically_bit))
	{
		machine->machine.flags |= FLAG(_machine_does_not_operate_automatically_bit);
	}
	if (TEST_FLAG(scenario_machine->flags, _machine_one_sided_bit))
	{
		machine->machine.flags |= FLAG(_machine_one_sided_bit);
	}
	if (TEST_FLAG(scenario_machine->flags, _machine_never_appears_locked_bit))
	{
		machine->machine.flags |= FLAG(_machine_never_appears_locked_bit);
	}
	if (TEST_FLAG(scenario_machine->flags, _machine_opened_by_melee_attack_bit))
	{
		machine->machine.flags |= FLAG(_machine_opened_by_melee_attack_bit);
	} HALO2(if (HALO2_MODE()) { void device_h2_placement_scale(long device_index, void const *scenario_device); if (TEST_FLAG(scenario_machine->flags, _machine_does_not_close_automatically_bit)) machine->machine.flags |= FLAG(_machine_does_not_close_automatically_bit); if (TEST_FLAG(scenario_machine->flags, _machine_one_sided_for_player_bit)) machine->machine.flags |= FLAG(_machine_one_sided_for_player_bit); device_h2_placement_scale(machine_index, scenario_machine); })

	return;
}

boolean machine_new(
	long machine_index)
{
	struct machine_datum *machine = machine_get(machine_index);
	struct machine_definition *definition = machine_definition_get(machine->definition_index);

	machine->object.flags |= FLAG(13);
	if (TEST_FLAG(definition->machine.flags, _machine_is_elevator_bit))
	{
		machine->object.flags |= FLAG(14);
	}
	else
	{
		machine->object.flags &= ~FLAG(14);
	}

	if (TEST_FLAG(definition->machine.flags, _machine_is_elevator_bit))
	{
		machine->object.flags |= FLAG(15);
	}
	else
	{
		machine->object.flags &= ~FLAG(15);
	}

	return TRUE;
}

void machine_delete(
	long machine_index)
{
	return;
}

void machine_bumped(
	long machine_index,
	long biped_index)
{
	struct machine_datum *machine = machine_get(machine_index);

	machine_definition_get(machine->definition_index);

	return;
}

void machine_try_to_open_with_damage(
	long machine_index)
{
	struct machine_datum *machine = machine_get(machine_index);

	machine_definition_get(machine->definition_index);
	if (TEST_FLAG(machine->machine.flags, _machine_opened_by_melee_attack_bit))
	{
		device_set_actual_position(machine_index, 1.0f);
	}

	return;
} HALO2(unsigned long h2_vehicle_physics_definition_flags(long definition_index); static boolean machine_door_h2_opener( long machine_index, long unit_index) { struct machine_datum *machine = machine_get(machine_index); struct unit_datum *unit = unit_get(unit_index); struct unit_definition *unit_definition = unit_definition_get(unit->definition_index); if (unit->object.type == _object_type_vehicle && !TEST_FLAG(h2_vehicle_physics_definition_flags(unit->definition_index), 20)) { return FALSE; } if (TEST_FLAG(*((byte *)unit + 0xb6), _object_function2_active_bit) || TEST_FLAG(*(unsigned long *)((byte *)unit_definition + 0x17c), _object_runtime_unit_cannot_open_doors_automatically_bit)) { return FALSE; } if ((TEST_FLAG(machine->machine.flags, _machine_one_sided_bit) || (TEST_FLAG(machine->machine.flags, _machine_one_sided_for_player_bit) && unit->unit.player_index != NONE)) && machine->device.position == 0.0f) { struct object_marker marker; real_point3d at; real_vector3d forward, to_unit; if (object_get_marker_by_name(machine_index, "one_way", &marker, 1) > 0) { at = marker.matrix.position; forward = marker.matrix.forward; } else { at = machine->object.bounding_sphere_center; forward = machine->object.forward; } vector_from_points3d(&at, &unit->object.bounding_sphere_center, &to_unit); if (dot_product3d(&forward, &to_unit) > 0.0f) return FALSE; } return TRUE; })

boolean machine_update(
	long machine_index)
{
	boolean activate;
	struct machine_definition *definition;
	long *object_index;
	short object_count;
	real_vector3d elevator_offset;
	long object_indices[16];
	struct machine_datum *machine = machine_get(machine_index);

	definition = machine_definition_get(machine->definition_index);
	if (definition->machine.type == _machine_type_platform)
	{
		machine->device.position +=
			(1.0f - machine->device.power) * definition->device.runtime_maximum_depowered_position_velocity +
			machine->device.power * definition->device.runtime_maximum_powered_position_velocity;
		if (machine->device.position >= 1.0f)
		{
			machine->device.position -= 1.0f;
		}
		machine->device.position_velocity = 0.0f;
		machine->device.flags |= FLAG(_device_position_changed_bit);
		if (machine->device.position_group_index != NONE HALO2(&& !(h2_rules_level() && machine->device.power == 1.0f && definition->device.runtime_maximum_powered_position_velocity > 0.0f && !getenv("HALO_H2_GEAR_POSITION_OLD"))))
		{
			struct device_group_datum *group = (struct device_group_datum *)datum_get(
				device_groups_data,
				machine->device.position_group_index);

			group->actual_value = machine->device.position;
		}
	}

	if (!TEST_FLAG(machine->machine.flags, _machine_does_not_operate_automatically_bit) &&
		definition->machine.type == _machine_type_door &&
		((game_time_get() + machine_index) & 3) == 0 HALO2(&& !__extension__ ({ boolean h3_level_direct_loaded(void); boolean h3_ai_instance_machine_no_door(long definition_index); /* port: on a handheld a Halo 3 level's instanced geometry placed as machines is no door: each one's search for bipeds about it every fourth tick was most of the objects' update on a level with a hundred of them */ h3_level_direct_loaded() && h3_ai_instance_machine_no_door(machine->definition_index); })))
	{
		real automatic_activation_radius;

		activate = FALSE;
		automatic_activation_radius = definition->device.automatic_activation_radius < _real_epsilon
			? machine->object.bounding_sphere_radius
			: definition->device.automatic_activation_radius; HALO2(if (h2_rules_level_fast()) { real_point3d center = machine->object.bounding_sphere_center; if (definition->machine.h2_bounding_radius > 0.0f) { real_vector3d const *offset = &definition->machine.h2_bounding_offset; real_vector3d left; real scale = machine->object.scale > 0.0f ? machine->object.scale : 1.0f; cross_product3d(&machine->object.up, &machine->object.forward, &left); center.x = machine->object.position.x + scale * (machine->object.forward.i * offset->i + left.i * offset->j + machine->object.up.i * offset->k); center.y = machine->object.position.y + scale * (machine->object.forward.j * offset->i + left.j * offset->j + machine->object.up.j * offset->k); center.z = machine->object.position.z + scale * (machine->object.forward.k * offset->i + left.k * offset->j + machine->object.up.k * offset->k); if (definition->device.automatic_activation_radius < _real_epsilon) automatic_activation_radius = scale * definition->machine.h2_bounding_radius; } object_count = objects_in_sphere( _object_mask_biped, _object_mask_biped | _object_mask_vehicle, &machine->object.location, &center, automatic_activation_radius, object_indices, NUMBEROF(object_indices)); for (object_index = object_indices; object_index < object_indices + object_count; object_index++) { if (machine_door_h2_opener(machine_index, *object_index)) activate = TRUE; } object_count = 0; } else)
		object_count = objects_in_sphere(
			_object_mask_biped,
			_object_mask_biped,
			&machine->object.location,
			&machine->object.bounding_sphere_center,
			automatic_activation_radius,
			object_indices,
			NUMBEROF(object_indices));
		if (object_count > 0)
		{
			long remaining_object_count;

			object_index = object_indices;
			remaining_object_count = (unsigned short)object_count;
			do
			{
				struct unit_datum *unit = unit_get(*object_index);
				struct unit_definition *unit_definition = unit_definition_get(unit->definition_index);
				boolean can_open = TRUE;

#ifdef HALO_BIG_ENDIAN
				/* port: the byte at 0xb6 is damage_flags' low byte on the Xbox only; its bit 2 is the dead bit */
				if (TEST_FLAG(unit->object.damage_flags, _object_dead_bit) ||
#else
				if (TEST_FLAG(*((byte *)unit + 0xb6), _object_function2_active_bit) ||
#endif
					TEST_FLAG(*(unsigned long *)((byte *)unit_definition + 0x17c), _object_runtime_unit_cannot_open_doors_automatically_bit))
				{
					can_open = FALSE;
				}

				if (!(TEST_FLAG(machine->machine.flags, _machine_one_sided_bit) &&
					machine->device.position == 0.0f &&
					!game_team_is_enemy(_game_team_player, unit->object.owner_team_index) &&
					dot_product3d(
						vector_from_points3d(
							&machine->object.bounding_sphere_center,
							&unit->object.bounding_sphere_center,
							&elevator_offset),
						&machine->object.forward) > 0.0f))
				{
					if (can_open)
					{
						activate = TRUE;
					}
				}

				object_index++;
			}
			while (--remaining_object_count);
		}

		if (activate)
		{
			if (machine->device.position_group_index != NONE)
			{
				device_group_set_desired_value(machine->device.position_group_index, 1.0f);
			}
			machine->machine.door_open_ticks = -3;
		}
	}

	if (definition->machine.type == _machine_type_door)
	{
		if (machine->device.position == 1.0f)
		{
			machine->machine.door_open_ticks++;
			if (machine->machine.door_open_ticks > definition->machine.runtime_door_open_ticks &&
				machine->device.position_group_index != NONE HALO2(&& !TEST_FLAG(machine->machine.flags, _machine_does_not_close_automatically_bit)))
			{
				device_group_set_desired_value(machine->device.position_group_index, 0.0f);
			}
		}
		else
		{
			machine->machine.door_open_ticks = 0;
		}
	}

	/* a local game (the campaign, single player, a film) carries riders as
	the game always did: by the node's movement since the last tick, from the
	node matrices as they are before this tick's (network games: objects.c's
	object_update, machine_elevator_sample) */
	if (!machine_elevator_networked() && TEST_FLAG(definition->machine.flags, _machine_is_elevator_bit) &&
		definition->machine.elevator_node_index != NONE)
	{
		real_point3d previous = machine->machine.elevator_position;

		machine_elevator_carry_riders(machine_index, &previous);
	}

	if (TEST_FLAG(machine->device.flags, _device_position_changed_bit))
	{
		object_translate(machine_index, &machine->object.position, NULL);
		machine->device.flags &= ~FLAG(_device_position_changed_bit);
	}

	return TRUE;
}

/* ---------- elevators' riders */

/* port: whether the machine is an elevator whose node can be sampled, and
where that node is now (the world position the last tick's matrices put
it at). The riders are carried by the node's own movement of the tick
(machine_elevator_carry_riders): their carry began a tick behind the
elevator, and went the wrong way on the tick the elevator reversed. */
/* port: whether this game is a network game, host or client (the tick's own
carry of riders is the network's; local games keep the game's) */
boolean machine_elevator_networked(
	void)
{
	short connection = game_connection();

	return connection == _game_connection_network_client || connection == _game_connection_network_server;
}

boolean machine_elevator_sample(
	long machine_index,
	real_point3d *sample)
{
	struct machine_datum *machine = machine_get(machine_index);
	struct machine_definition *definition = machine_definition_get(machine->definition_index);

	if (!machine_elevator_networked() || !TEST_FLAG(definition->machine.flags, _machine_is_elevator_bit) ||
		definition->machine.elevator_node_index < 0 ||
		definition->machine.elevator_node_index >= machine->object.node_matrices.size / (short)sizeof(real_matrix4x3))
	{
		return FALSE;
	}
	*sample = object_get_node_matrix(machine_index, (unsigned short)definition->machine.elevator_node_index)->position;
	return TRUE;
}

/* port: after the elevator's node matrices are made for the tick, the
bipeds riding it moved by the node's movement since the sample, and the
node's position kept */
void machine_elevator_carry_riders(
	long machine_index,
	real_point3d const *sample)
{
	struct machine_datum *machine = machine_get(machine_index);
	struct machine_definition *definition = machine_definition_get(machine->definition_index);
	real_point3d const *node_position;
	real_vector3d elevator_offset;
	long elevator_object_indices[2048];
	short object_count;

	node_position = &object_get_node_matrix(
		machine_index,
		(unsigned short)definition->machine.elevator_node_index)->position;
	elevator_offset.i = node_position->x - sample->x;
	elevator_offset.j = node_position->y - sample->y;
	elevator_offset.k = node_position->z - sample->z;
	if (elevator_offset.i != 0.0f || elevator_offset.j != 0.0f || elevator_offset.k != 0.0f)
	{
		object_count = objects_in_sphere(
			_object_mask_biped,
			_object_mask_biped,
			&machine->object.location,
			&machine->object.bounding_sphere_center,
			machine->object.bounding_sphere_radius,
			elevator_object_indices,
			NUMBEROF(elevator_object_indices));
		if (object_count > 0)
		{
			long *elevator_object_index = elevator_object_indices;
			long remaining_object_count = (unsigned short)object_count;

			do
			{
				long biped_index = *elevator_object_index;
				struct biped_datum *biped = biped_get(biped_index);

				if (biped->biped.elevator_object_index == machine_index HALO2(&& !__extension__ ({ boolean h2_machine_rider_carries(long biped_index, long machine_index); h2_machine_rider_carries(biped_index, machine_index); })))
				{
					real_point3d new_position;

					add_vectors3d(&elevator_offset, (real_vector3d const *)&biped->object.position, (real_vector3d *)&new_position);
					object_translate(biped_index, &new_position, NULL);
				}

				elevator_object_index++;
			}
			while (--remaining_object_count);
		}
	}
	machine->machine.elevator_position = *node_position;
}

/* ---------- private code */

#ifdef HALO_HALO2
/* (port) Halo 2 mode: Project Ark's (device_machines.c) - a
Halo 2 level's gear: its position is what its scripts set (its position
group's value), device_get_position reads it; its turn is its own
(device.position, the model's pose). This engine wrote the turn into the
group each tick, so 08b's boss script, waiting for e13_rotors out of four
position windows before Tartarus's jump, waited on the blades' turn.
HALO_H2_GEAR_POSITION_OLD=1: the turn, as before */
boolean machine_port_gear_position(
	long device_index,
	real *position)
{
	struct machine_datum *machine;
	struct machine_definition *definition;

	if (device_index == NONE || !h2_rules_level() || getenv("HALO_H2_GEAR_POSITION_OLD") ||
		!(machine = (struct machine_datum *)object_try_and_get_and_verify_type(device_index, _object_mask_machine)))
	{
		return FALSE;
	}
	definition = machine_definition_get(machine->definition_index);
	if (definition->machine.type != _machine_type_platform ||
		!(definition->device.runtime_maximum_powered_position_velocity > 0.0f) ||
		machine->device.position_group_index == NONE || machine->device.power != 1.0f)
	{
		return FALSE;
	}
	*position = ((struct device_group_datum *)datum_get(device_groups_data, machine->device.position_group_index))->actual_value;
	return TRUE;
}
#endif
