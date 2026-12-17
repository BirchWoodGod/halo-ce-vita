/*
DRAW_HASH.H

The draw-stream hash's arithmetic (debug.draw_hash, #1553): a developer's
tool to show that a change to the renderer leaves what it draws alone,
without a screenshot pass on every platform. The renderer
(d3d8_draw_hash.inl, in d3d8_gl.c) hashes everything each draw and clear
is given - the targets, the programs, the constants the vertex program
reads, the states, the textures' pixels, the indices and the vertex bytes
each input reads - and folds each into a frame's three numbers, logged at
each present:

- stream: the draws in order; the same only if every draw is the same and
  comes in the same place;
- set: the draws in any order (a sum of each draw's hash); the same if the
  frame has the same draws, moved about;
- picture: the frame's pixels as drawn (a renderer that can read them back).

Only arithmetic here, no renderer or game state. From Lord BirchWood's
Vita port (its null renderer's draw hash), his code, with his permission.
*/

#ifndef __DRAW_HASH_H
#define __DRAW_HASH_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define DRAW_HASH_SEED 0xcbf29ce484222325ULL

/* the parts of a draw, each hashed on its own (debug.draw_hash_trace logs
them, to find what two runs disagree on) */
enum
{
	_draw_hash_part_kind,       /* draw or clear, primitive, count */
	_draw_hash_part_targets,    /* render target, depth buffer, viewport */
	_draw_hash_part_program,    /* vertex program and declaration */
	_draw_hash_part_constants,  /* the vertex constants the program reads */
	_draw_hash_part_states,     /* render and texture stage states */
	_draw_hash_part_textures,   /* each stage's texture, its pixels */
	_draw_hash_part_vertices,   /* indices, vertex bytes, constant inputs */
	NUMBER_OF_DRAW_HASH_PARTS
};

struct draw_hash_frame
{
	uint64_t stream;
	uint64_t set;
	unsigned long draws;
	unsigned long clears;
};

/* (a 64-bit finalizer: each input bit reaches every output bit) */
static inline uint64_t draw_hash_finish(uint64_t value)
{
	value ^= value >> 33;
	value *= 0xff51afd7ed558ccdULL;
	value ^= value >> 33;
	value *= 0xc4ceb9fe1a85ec53ULL;
	value ^= value >> 33;
	return value;
}

static inline uint64_t draw_hash_word(uint64_t hash, uint64_t word)
{
	hash ^= word;
	hash *= 0x100000001b3ULL;
	return hash ^ (hash >> 29);
}

/* bytes, eight at a time, then the rest one at a time; the length too, so
that a run of zeros is not the same as a shorter one */
static inline uint64_t draw_hash_bytes(uint64_t hash, const void *data, size_t size)
{
	const unsigned char *bytes = (const unsigned char *)data;
	size_t index = 0;

	hash = draw_hash_word(hash, (uint64_t)size);
	if (!bytes)
		return draw_hash_word(hash, 0x6e756c6cULL);
	for (; index + 8 <= size; index += 8)
	{
		uint64_t word;

		memcpy(&word, bytes + index, sizeof(word));
		hash = draw_hash_word(hash, word);
	}
	for (; index < size; index++)
		hash = draw_hash_word(hash, bytes[index]);
	return hash;
}

/* floats, each NaN as one value: the game uploads some vectors whose
unused lane is whatever was on its stack (the model lighting's rows), a NaN
that differs from run to run */
static inline uint64_t draw_hash_floats(uint64_t hash, const float *values, size_t count)
{
	size_t index;

	hash = draw_hash_word(hash, (uint64_t)count);
	for (index = 0; index < count; index++)
	{
		uint32_t word;

		memcpy(&word, &values[index], sizeof(word));
		if ((word & 0x7f800000u) == 0x7f800000u && (word & 0x007fffffu))
			word = 0x7fc00000u;
		hash = draw_hash_word(hash, word);
	}
	return hash;
}

static inline void draw_hash_frame_begin(struct draw_hash_frame *frame)
{
	frame->stream = DRAW_HASH_SEED;
	frame->set = 0;
	frame->draws = 0;
	frame->clears = 0;
}

/* a draw's hash from its parts' */
static inline uint64_t draw_hash_of_parts(const uint64_t parts[NUMBER_OF_DRAW_HASH_PARTS])
{
	uint64_t hash = DRAW_HASH_SEED;
	int part;

	for (part = 0; part < NUMBER_OF_DRAW_HASH_PARTS; part++)
		hash = draw_hash_word(hash, parts[part]);
	return draw_hash_finish(hash);
}

/* a draw (or a clear) into the frame: in order into the stream, in any
order into the set */
static inline void draw_hash_frame_add(struct draw_hash_frame *frame, uint64_t draw, int clear)
{
	frame->stream = draw_hash_finish(draw_hash_word(frame->stream, draw));
	frame->set += draw_hash_finish(draw ^ 0x5bd1e9955bd1e995ULL);
	if (clear)
		frame->clears++;
	else
		frame->draws++;
}

/* ---------- what an Xbox vertex program reads

Its instructions are four words each (nv2a_vsh.c decodes them the same
way): word 1 holds the input register (bits 9-12) and the constant (bits
13-20) the instruction's operands read, word 2 and 3 each operand's source
(1 a temporary, 2 an input, 3 a constant). Which operands an operation
reads follows from its MAC and ILU operations. A constant read relative to
a0 is taken to be the instruction's constant or any after it: the game's
programs index a block (a skinned model's node matrices) by a0 counted up
from its first row, never down. */

#define DRAW_HASH_CONSTANT_COUNT 192
#define DRAW_HASH_CONSTANT_WORDS ((DRAW_HASH_CONSTANT_COUNT + 31) / 32)

struct draw_hash_reads
{
	uint32_t constants[DRAW_HASH_CONSTANT_WORDS];
	uint32_t inputs; /* v0 to v15 */
};

static inline unsigned long draw_hash_field(const uint32_t *instruction, int word, int low_bit, int bit_count)
{
	return (instruction[word] >> low_bit) & ((1UL << bit_count) - 1);
}

static inline void draw_hash_program_reads(const uint32_t *instructions, unsigned long count,
	struct draw_hash_reads *reads)
{
	unsigned long index;

	memset(reads, 0, sizeof(*reads));
	for (index = 0; index < count; index++)
	{
		const uint32_t *instruction = instructions + index * 4;
		unsigned long mac = draw_hash_field(instruction, 1, 21, 4);
		unsigned long ilu = draw_hash_field(instruction, 1, 25, 3);
		unsigned long muxes[3];
		int used[3] = { 0, 0, 0 };
		int operand;

		muxes[0] = draw_hash_field(instruction, 2, 26, 2);
		muxes[1] = draw_hash_field(instruction, 2, 11, 2);
		muxes[2] = draw_hash_field(instruction, 3, 28, 2);
		switch (mac)
		{
		case 0: /* nop */
			break;
		case 1: /* mov */
		case 13: /* arl */
			used[0] = 1;
			break;
		case 3: /* add */
			used[0] = used[2] = 1;
			break;
		case 4: /* mad */
			used[0] = used[1] = used[2] = 1;
			break;
		default: /* mul, dp3, dph, dp4, dst, min, max, slt, sge */
			used[0] = used[1] = 1;
			break;
		}
		if (ilu)
			used[2] = 1;
		for (operand = 0; operand < 3; operand++)
		{
			if (!used[operand])
				continue;
			if (muxes[operand] == 2)
				reads->inputs |= 1u << draw_hash_field(instruction, 1, 9, 4);
			else if (muxes[operand] == 3)
			{
				unsigned long constant = draw_hash_field(instruction, 1, 13, 8);
				unsigned long last = draw_hash_field(instruction, 3, 1, 1) ? DRAW_HASH_CONSTANT_COUNT - 1 : constant;

				for (; constant <= last && constant < DRAW_HASH_CONSTANT_COUNT; constant++)
					reads->constants[constant / 32] |= 1u << (constant % 32);
			}
		}
		/* (the last instruction says so) */
		if (draw_hash_field(instruction, 3, 0, 1))
			break;
	}
}

/* ---------- the pixel shader's states, as they decide a pixel

The Xbox's register combiners keep their program in the first 57 render
states (D3DRS_PSALPHAINPUTS0 to D3DRS_PSINPUTTEXTURE): eight stages' inputs,
outputs and two constants, the final combiner's inputs and constants, the
stage count. A draw leaves the stages past its count, and a stage's constant
no input of the stage reads, as the last draw to use them set them; they
decide nothing, so they are hashed as zeros, as is a final combiner constant
its inputs do not read. Otherwise a change that only moves draws (one that
used more stages now coming after another) would change the hash of every
draw after it. */

#define DRAW_HASH_PS_ALPHA_INPUTS 0
#define DRAW_HASH_PS_FINAL_ABCD 8
#define DRAW_HASH_PS_FINAL_EFG 9
#define DRAW_HASH_PS_CONSTANT0 10
#define DRAW_HASH_PS_CONSTANT1 18
#define DRAW_HASH_PS_ALPHA_OUTPUTS 26
#define DRAW_HASH_PS_RGB_INPUTS 34
#define DRAW_HASH_PS_FINAL_CONSTANT0 43
#define DRAW_HASH_PS_FINAL_CONSTANT1 44
#define DRAW_HASH_PS_RGB_OUTPUTS 45
#define DRAW_HASH_PS_COMBINER_COUNT 53
#define DRAW_HASH_PS_STATES 57

/* whether any of the inputs (four to a word, the register in each byte's
low four bits; 1 is C0, 2 is C1) reads register */
static inline int draw_hash_reads_register(const uint32_t *words, int count, uint32_t ignore_low_byte_of_last,
	unsigned long reg)
{
	int index, input;

	for (index = 0; index < count; index++)
	{
		for (input = 0; input < 4; input++)
		{
			if (index == count - 1 && input == 0 && ignore_low_byte_of_last)
				continue;
			if (((words[index] >> (8 * input)) & 0xf) == reg)
				return 1;
		}
	}
	return 0;
}

static inline void draw_hash_canonical_combiners(const uint32_t state[DRAW_HASH_PS_STATES],
	uint32_t canonical[DRAW_HASH_PS_STATES])
{
	unsigned long count = state[DRAW_HASH_PS_COMBINER_COUNT] & 0xff;
	uint32_t final_inputs[2];
	unsigned long stage;

	memcpy(canonical, state, DRAW_HASH_PS_STATES * sizeof(uint32_t));
	for (stage = 0; stage < 8; stage++)
	{
		uint32_t inputs[2];

		inputs[0] = state[DRAW_HASH_PS_ALPHA_INPUTS + stage];
		inputs[1] = state[DRAW_HASH_PS_RGB_INPUTS + stage];
		if (stage >= count)
		{
			canonical[DRAW_HASH_PS_ALPHA_INPUTS + stage] = 0;
			canonical[DRAW_HASH_PS_RGB_INPUTS + stage] = 0;
			canonical[DRAW_HASH_PS_ALPHA_OUTPUTS + stage] = 0;
			canonical[DRAW_HASH_PS_RGB_OUTPUTS + stage] = 0;
		}
		if (stage >= count || !draw_hash_reads_register(inputs, 2, 0, 1))
			canonical[DRAW_HASH_PS_CONSTANT0 + stage] = 0;
		if (stage >= count || !draw_hash_reads_register(inputs, 2, 0, 2))
			canonical[DRAW_HASH_PS_CONSTANT1 + stage] = 0;
	}
	/* (EFG's low byte is its flags, not an input) */
	final_inputs[0] = state[DRAW_HASH_PS_FINAL_ABCD];
	final_inputs[1] = state[DRAW_HASH_PS_FINAL_EFG];
	if (!draw_hash_reads_register(final_inputs, 2, 1, 1))
		canonical[DRAW_HASH_PS_FINAL_CONSTANT0] = 0;
	if (!draw_hash_reads_register(final_inputs, 2, 1, 2))
		canonical[DRAW_HASH_PS_FINAL_CONSTANT1] = 0;
}

#endif
