/*
OPENCE_WIRE.C

The OpenCE compatibility wire's rules (opence_wire.h): numbers in, numbers
out, no game state, so tools/test_opence_wire.py builds this file alone.
*/

#include "../../port/linux/include/halo_port_limits.h"

#include "opence_wire.h"

/* (the join bits in the rules table are halo_port_limits.h's names) */
typedef char opence_wire_join_bit_assert[
	HALO_PORT_JOIN_ENEMY_ENTRY == 0x8000 && (HALO_PORT_JOIN_FEATURES & ~HALO_PORT_JOIN_MASK) == 0 ? 1 : -1];

struct opence_wire_rule_row
{
	unsigned join_bit;
	unsigned round_bit;
	unsigned variant_bit;
	unsigned first_version;
};

static const struct opence_wire_rule_row opence_wire_rule_rows[NUMBER_OF_OPENCE_WIRE_RULES] =
{
#define OPENCE_WIRE_RULE_ROW(name, join_bit, round_bit, variant_bit, first_version) \
	{ join_bit, round_bit, variant_bit, first_version },
	OPENCE_WIRE_RULES(OPENCE_WIRE_RULE_ROW)
#undef OPENCE_WIRE_RULE_ROW
};

unsigned opence_wire_features_played(void)
{
	return HALO_PORT_JOIN_FEATURES;
}

unsigned opence_wire_join_word(unsigned host_version, int flags_known, unsigned flags, unsigned maximum)
{
	unsigned features = opence_wire_features_played();

	if (!flags_known || !(flags & HALO_PORT_ADVERTISED_CAPABILITIES_FLAG) || !features ||
		maximum < OPENCE_WIRE_FEATURES_VERSION)
	{
		return host_version & 0xFFFF;
	}
	return OPENCE_WIRE_FEATURES_VERSION | features;
}

unsigned opence_wire_join_word_read(unsigned word, int reads_features, unsigned *features)
{
	unsigned found = 0;

	word &= 0xFFFF;
	if (reads_features && (word & ~HALO_PORT_JOIN_MASK) == OPENCE_WIRE_FEATURES_VERSION)
	{
		/* (a feature this build doesn't play, UTF-8 chat today, is masked
		off: the host reads it as not offered) */
		found = word & HALO_PORT_JOIN_MASK & opence_wire_features_played();
		word = OPENCE_WIRE_FEATURES_VERSION;
	}
	if (features)
		*features = found;
	return word;
}

int opence_wire_join_word_taken(unsigned word, unsigned announce, int reads_features)
{
	unsigned version = opence_wire_join_word_read(word, reads_features, 0);

	if (version == announce)
		return 1;
	return reads_features && version == OPENCE_WIRE_FEATURES_VERSION &&
		announce >= OPENCE_WIRE_FEATURES_OLDEST_HOST && announce <= OPENCE_WIRE_FEATURES_VERSION;
}

unsigned opence_wire_advertised_flags(int reads_features)
{
	return reads_features ? HALO_PORT_ADVERTISED_CAPABILITIES_FLAG : 0;
}

unsigned opence_wire_rule_join_bit(int rule)
{
	return rule >= 0 && rule < NUMBER_OF_OPENCE_WIRE_RULES ? opence_wire_rule_rows[rule].join_bit : 0;
}

unsigned opence_wire_rule_round_mask(int rule)
{
	return rule >= 0 && rule < NUMBER_OF_OPENCE_WIRE_RULES ? 1u << opence_wire_rule_rows[rule].round_bit : 0;
}

unsigned opence_wire_rule_first_version(int rule)
{
	return rule >= 0 && rule < NUMBER_OF_OPENCE_WIRE_RULES ? opence_wire_rule_rows[rule].first_version : 0;
}

unsigned opence_wire_round_needs(unsigned cooperative_flags)
{
	unsigned needs = 0;
	int rule;

	for (rule = 0; rule < NUMBER_OF_OPENCE_WIRE_RULES; rule++)
	{
		if (cooperative_flags & opence_wire_rule_round_mask(rule))
			needs |= opence_wire_rule_join_bit(rule);
	}
	return needs;
}

int opence_wire_admission_refused(unsigned needs, unsigned features, int local)
{
	return !local && (needs & ~features) != 0;
}

int opence_wire_enemy_seat_allowed(int enemy_vehicle_entry, int target_is_vehicle)
{
	return enemy_vehicle_entry && target_is_vehicle;
}
