/*
HS_RUNTIME.C

symbols in this file:
000B9850 0030:
	_hs_syntax_nth (0000)
000B9880 0050:
	_hs_inspect_boolean (0000)
000B98D0 0050:
	_hs_inspect_real (0000)
000B9920 0050:
	_hs_inspect_short_integer (0000)
000B9970 0050:
	_hs_inspect_long_integer (0000)
000B99C0 0050:
	_hs_inspect_string (0000)
000B9A10 0090:
	_hs_inspect_enum (0000)
000B9AA0 0100:
	_hs_runtime_initialize (0000)
000B9BA0 0080:
	_hs_runtime_dispose_from_old_map (0000)
000B9C20 0010:
	_hs_runtime_dispose (0000)
000B9C30 00b0:
	_expression_get_function_name (0000)
000B9CE0 00f0:
	_hs_thread_new (0000)
000B9DD0 0050:
	_hs_thread_delete (0000)
000B9E20 0080:
	_hs_thread_format (0000)
000B9EA0 0080:
	_hs_stack_push (0000)
000B9F20 0020:
	_hs_stack_pop (0000)
000B9F40 0150:
	_hs_stack_allocate (0000)
000BA090 00b0:
	_hs_wake (0000)
000BA140 0060:
	_hs_find_thread_by_script (0000)
000BA1A0 0080:
	_hs_find_thread_by_name (0000)
000BA220 0020:
	_hs_long_to_boolean (0000)
000BA240 0020:
	_hs_short_to_boolean (0000)
000BA260 0020:
	_hs_string_to_boolean (0000)
000BA280 0010:
	_hs_data_to_void (0000)
000BA290 0020:
	_hs_short_to_real (0000)
000BA2B0 0010:
	_hs_long_to_real (0000)
000BA2C0 0020:
	_hs_enum_to_real (0000)
000BA2E0 0020:
	_hs_real_to_short (0000)
000BA300 0010:
	_hs_real_to_long (0000)
000BA310 0010:
	_hs_long_to_short (0000)
000BA320 0040:
	_hs_object_name_to_object_list (0000)
000BA360 0030:
	_hs_object_to_object_list (0000)
000BA390 0080:
	_hs_object_type_can_cast (0000)
000BA410 0100:
	_hs_can_cast (0000)
000BA510 00c0:
	_hs_cast (0000)
000BA5D0 0580:
	_hs_global_reconcile_read (0000)
000BAB50 0190:
	_hs_global_reconcile_write (0000)
000BACE0 0040:
	_script_error (0000)
000BAD20 0020:
	_hs_runtime_get_executing_thread_name (0000)
000BAD40 0020:
	_hs_wake_by_name (0000)
000BAD60 0180:
	_render_debug_scripting (0000)
000BAEE0 0440:
	_render_debug_trigger_volumes (0000)
000BB320 0120:
	_hs_return (0000)
000BB440 0040:
	_hs_global_evaluate (0000)
000BB480 00f0:
	_hs_evaluate_wake (0000)
000BB570 0170:
	_hs_evaluate (0000)
000BB6E0 0060:
	_hs_script_evaluate (0000)
000BB740 01c0:
	_hs_arguments_evaluate (0000)
000BB900 0030:
	_hs_macro_function_evaluate (0000)
000BB930 00d0:
	_hs_evaluate_begin (0000)
000BBA00 0210:
	_hs_evaluate_begin_random (0000)
000BBC10 0190:
	_hs_evaluate_if (0000)
000BBDA0 0140:
	_hs_evaluate_set (0000)
000BBEE0 0130:
	_hs_evaluate_logical (0000)
000BC010 0180:
	_hs_evaluate_arithmetic (0000)
000BC190 00e0:
	_hs_evaluate_equality (0000)
000BC270 0210:
	_hs_evaluate_inequality (0000)
000BC480 01c0:
	_hs_evaluate_sleep (0000)
000BC640 0200:
	_hs_evaluate_sleep_until (0000)
000BC840 0100:
	_hs_evaluate_inspect (0000)
000BC940 0120:
	_hs_evaluate_object_cast_up (0000)
000BCA60 0180:
	_hs_evaluate_debug_string (0000)
000BCBE0 02f0:
	_hs_thread_main (0000)
000BCED0 02d0:
	_hs_runtime_initialize_for_new_map (0000)
000BD1A0 00b0:
	_hs_runtime_update (0000)
000BD250 00c0:
	_hs_runtime_evaluate (0000)
0026E880 0017:
	??_C@_0BH@JDOAAMFH@type?$DN?$DN_hs_type_boolean?$AA@ (0000)
0026E898 0030:
	??_C@_0DA@OFBKMPEO@c?3?2halo?2source?2hs?2hs_library_int@ (0000)
0026E8C8 0003:
	??_C@_02NJPGOMH@?$CFf?$AA@ (0000)
0026E8CC 0014:
	??_C@_0BE@OILODGFF@type?$DN?$DN_hs_type_real?$AA@ (0000)
0026E8E0 001d:
	??_C@_0BN@EMEJADII@type?$DN?$DN_hs_type_short_integer?$AA@ (0000)
0026E900 0004:
	??_C@_03JALODAI@?$CFld?$AA@ (0000)
0026E904 001c:
	??_C@_0BM@KMJMLGIL@type?$DN?$DN_hs_type_long_integer?$AA@ (0000)
0026E920 0016:
	??_C@_0BG@BOOAAIJG@type?$DN?$DN_hs_type_string?$AA@ (0000)
0026E938 0033:
	??_C@_0DD@LFJLKEGO@enum_value?$DO?$DN0?5?$CG?$CG?5enum_value?$DMenum@ (0000)
0026E96C 0016:
	??_C@_0BG@BHHILIEN@HS_TYPE_IS_ENUM?$CItype?$CJ?$AA@ (0000)
0026E984 0025:
	??_C@_0CF@LGMLOJMN@couldn?8t?5allocate?5scripting?5glob@ (0000)
0026E9AC 000c:
	??_C@_0M@IAKOKLGB@index?$CB?$DNNONE?$AA@ (0000)
0026E9B8 0024:
	??_C@_0CE@JAGJENNE@raise?5MAXIMUM_NUMBER_OF_HS_GLOBA@ (0000)
0026E9DC 001f:
	??_C@_0BP@HNAHKNME@c?3?2halo?2SOURCE?2hs?2hs_runtime?4c?$AA@ (0000)
0026E9FC 000b:
	??_C@_0L@KLMNBLNA@hs?5globals?$AA@ (0000)
0026EA08 000a:
	??_C@_09NFPDIMGO@hs?5thread?$AA@ (0000)
0026EA14 0010:
	??_C@_0BA@DMAAAIAF@?$CIend?5of?5script?$CJ?$AA@ (0000)
0026EA24 0033:
	??_C@_0DD@EECLOJLE@type?$CB?$DN_hs_thread_type_script?5?$HM?$HM?5@ (0000)
0026EA58 002a:
	??_C@_0CK@PILPJPBD@type?$DO?$DN0?5?$CG?$CG?5type?$DMNUMBER_OF_HS_THR@ (0000)
0026EA84 003a:
	??_C@_0DK@IFFNCFDC@hs_thread_get?$CIthread_index?$CJ?9?$DOtyp@ (0000)
0026EAC0 0014:
	??_C@_0BE@FDONEJOD@?$FLglobal?5initialize?$FN?$AA@ (0000)
0026EAD4 0012:
	??_C@_0BC@DIMBPFCM@?$FLconsole?5command?$FN?$AA@ (0000)
0026EAE8 003a:
	??_C@_0DK@FJONKAAK@a?5problem?5occurred?5while?5executi@ (0000)
0026EB24 0010:
	??_C@_0BA@OPEHPPEI@stack?5overflow?4?$AA@ (0000)
0026EB34 003f:
	??_C@_0DP@HONBOJOM@?$CIbyte?5?$CK?$CJ?5?$CInew_frame?$CL1?$CJ?$DMthread?9?$DOs@ (0000)
0026EB78 0046:
	??_C@_0EG@GLGLNCNE@frame?9?$DOdata?$CLframe?9?$DOsize?$CLsize?$DM?$DNth@ (0000)
0026EBC0 002f:
	??_C@_0CP@LGELPKKM@attempt?5to?5allocate?5zero?5space?5f@ (0000)
0026EBF0 0011:
	??_C@_0BB@IJDFEIOE@corrupted?5stack?4?$AA@ (0000)
0026EC04 0015:
	??_C@_0BF@NOEAJPHF@valid_thread?$CIthread?$CJ?$AA@ (0000)
0026EC1C 003a:
	??_C@_0DK@CIPMAIGO@desired_type?$DO?$DN0?5?$CG?$CG?5desired_type?$DM@ (0000)
0026EC58 0038:
	??_C@_0DI@FBLLEJHE@actual_type?$DO?$DN0?5?$CG?$CG?5actual_type?$DMNU@ (0000)
0026EC90 001c:
	??_C@_0BM@LDIPEIGF@hs_type_valid?$CIdesired_type?$CJ?$AA@ (0000)
0026ECAC 003b:
	??_C@_0DL@KFHDEBEB@actual_type?$DN?$DN_hs_passthrough?5?$HM?$HM?5@ (0000)
0026ECE8 000e:
	??_C@_0O@OAGBFBKC@bad?5typecast?4?$AA@ (0000)
0026ECF8 0027:
	??_C@_0CH@CMGFPKPO@hs_can_cast?$CIactual_type?0?5desired@ (0000)
0026ED20 002b:
	??_C@_0CL@BFAIEDCL@script?5?$CFs?5needs?5to?5be?5recompiled@ (0000)
0026ED4C 0011:
	??_C@_0BB@OIKAMJPF@no?5reason?5given?4?$AA@ (0000)
0026ED60 000a:
	??_C@_09DJENBFJK@?$FLunknown?$FN?$AA@ (0000)
0026ED6C 0003:
	??_C@_02BGAGALCL@?$HMt?$AA@ (0000)
0026ED70 0028:
	??_C@_0CI@KMEEEBHP@?$HMn?$HMn?$HMnscript?5name?$HMtsleep?5time?$HMtf@ (0000)
0026ED98 0028:
	??_C@_0CI@PIIEBFIK@script_name_node?9?$DOtype?$DN?$DN_hs_type@ (0000)
0026EDC0 0042:
	??_C@_0EC@EIHIFDEJ@TEST_FLAG?$CIscript_name_node?9?$DOflag@ (0000)
0026EE04 0018:
	??_C@_0BI@DEHGHNBF@?$CKexpression_index?$DN?$DNNONE?$AA@ (0000)
0026EE1C 001e:
	??_C@_0BO@IEBGLNDF@unexpected?5actual?5parameters?4?$AA@ (0000)
0026EE40 004b:
	??_C@_0EL@EPENHJGN@hs_syntax_get?$CI?$CKexpression_index?$CJ@ (0000)
0026EE8C 0017:
	??_C@_0BH@JHPKLPNE@corrupted?5syntax?5tree?4?$AA@ (0000)
0026EEA4 0018:
	??_C@_0BI@JEAIILKP@?$CKexpression_index?$CB?$DNNONE?$AA@ (0000)
0026EEBC 0023:
	??_C@_0CD@LMIAMJPE@function_index?$DN?$DN_hs_function_beg@ (0000)
0026EEE0 001a:
	??_C@_0BK@ICIEGLDA@?$CKargument_count?$DMLONG_BITS?$AA@ (0000)
0026EEFC 002a:
	??_C@_0CK@HFFDNMBO@function_index?$DN?$DN_hs_function_beg@ (0000)
0026EF28 0052:
	??_C@_0FC@PECKPIAM@parameter_types?$FL0?$FN?$DN?$DN_hs_type_sho@ (0000)
0026EF7C 0028:
	??_C@_0CI@EGAEHKHM@attempt?5to?5convert?5object?5?$CFs?5to?5@ (0000)
0026EFA4 0013:
	??_C@_0BD@HGOCLPEG@function?9?$DOevaluate?$AA@ (0000)
0026EFB8 0023:
	??_C@_0CD@JFOOFKBP@found?5a?5static?5script?5at?5topleve@ (0000)
0026EFE0 004f:
	??_C@_0EP@ECAJPAK@script?9?$DOscript_type?$CB?$DN_hs_script_@ (0000)
0026F030 001b:
	??_C@_0BL@LKLEHFKI@ran?5out?5of?5script?5threads?4?$AA@ (0000)
0026F04C 002c:
	??_C@_0CM@EIHAGODH@a?5global?5initialization?5attempte@ (0000)
0026F078 0020:
	??_C@_0CA@COEBOOJE@internal_thread?9?$DOsleep_until?$DN?$DN0?$AA@ (0000)
0026F098 0036:
	??_C@_0DG@NJPPFAFA@there?5are?5not?5enough?5threads?5to?5@ (0000)
002E2370 264c:
	_hs_type_inspectors (0000)
	_typecasting_procedures (00c8)
004535AC 0008:
	_hs_runtime_globals (0000)
*/

/* ---------- headers */

#include "cseries/cseries.h"
#include "ai/ai_debug_scripting.h"
#include "ai/ai_script.h"
#include "hs/hs.h"
#include "hs/hs_library_internal.h"
#include "hs/hs_library_internal_runtime.h"
#include "hs/object_lists.h"
#include "hs/hs_scenario_definitions.h"
#include "math/real_math.h"
#include "memory/data.h"
#include "objects/objects.h"
#include "objects/object_types.h"
#include "physics/collisions.h"
#include "render/render.h"
#include "render/render_debug.h"
#include "scenario/scenario.h"
#include "scenario/scenario_definitions.h"
#include "saved games/game_state.h"
#include "text/draw_string.h"
#include "cseries/errors.h"
#include "interface/terminal.h"
#include "main/console.h"
#include "game/game.h"
#include "game/game_engine.h"
#ifdef HALO_64BIT
#include "cseries/cseries_windows.h"
#endif
#include "mcc_scripts.h"
#include "lua_scripting.h" /* port: Lua's execute_script functions */

/* port: bipeds.c's; cheats.c's (hs_evaluate_set) */
extern boolean rider_ejection;
void cheats_map_set_rider_ejection(boolean value);
void cheats_map_set_player_autoaim(boolean value);
void cheats_map_set_player_magnetism(boolean value);
extern boolean player_autoaim_flag;
extern boolean player_magnetism_flag;

/* ---------- constants */

enum
{
	_hs_thread_type_script = 0,
	_hs_thread_type_global_initialize,
	_hs_thread_type_console_command,
	NUMBER_OF_HS_THREAD_TYPES,
};

enum
{
	_hs_syntax_node_primitive_bit = 0,
	_hs_syntax_node_script_bit,
	_hs_syntax_node_global_bit,
};

enum
{
	MAXIMUM_HS_DEBUG_STRING_ARGUMENTS = 32
};

enum
{
#ifdef HALO_64BIT
	/* doubled: stack frames hold two native pointers; and doubled again
	for Halo PC's maps, whose scripts run deeper than the Xbox's (Halo
	Kart's), which Halo PC's engine let them */
	HS_THREAD_STACK_SIZE = 0x800
#else
	HS_THREAD_STACK_SIZE = 0x200
#endif
};

/* port: the size of the text an inspector writes (hs_evaluate_inspect) */
enum
{
	HS_INSPECT_BUFFER_SIZE = 1024
};

enum
{
	_hs_thread_in_function_call_bit = 0,
	_hs_thread_sleeping_bit,
	/* port: the thread's stack overflowed (hs_stack_overflow); hs_thread_main
	ends it */
	_hs_thread_stack_overflow_bit,
	_hs_global_external_bit = 15,
};

/* ---------- macros */

#define hs_thread_get(thread_index) \
	((struct hs_thread_datum *)datum_get(hs_thread_data, (thread_index)))

#define hs_syntax_get(expression_index) \
	((struct hs_syntax_node *)datum_get(hs_syntax_data, (expression_index)))

/* port: MCC selects its own checked stack end; native limits are unchanged. */
/* a thread is valid when it lies inside the thread data array and its stack pointer and
   the fill mark of its topmost frame lie inside its own inline stack buffer */
#define valid_thread(thread) \
	((byte *)(thread)>=(byte *)xbox_pointer(hs_thread_data->data) && \
	(byte *)(thread)<(byte *)xbox_pointer(hs_thread_data->data)+hs_thread_data->count*hs_thread_data->size && \
	(byte *)(thread)->stack>=(thread)->stack_data && \
	(byte *)(thread)->stack<mcc_hs_stack_end(thread) && \
	(thread)->stack->data+(thread)->stack->size<=mcc_hs_stack_end(thread))

#define HS_GLOBAL_DESIGNATOR_IS_EXTERNAL(designator) \
	TEST_FLAG((designator), _hs_global_external_bit)

#define HS_GLOBAL_DESIGNATOR_TO_INDEX(designator) \
	((designator)&0x7fff)

/* every runtime failure is reported through the executing script's name */
#define match_hs_assert(file, line, thread_index, expr, reason) \
	match_vassert(file, line, expr, csprintf(temporary, \
		"a problem occurred while executing the script %s: %s (%s)", \
		hs_thread_format(thread_index), reason, #expr))

/* the four ordered comparisons of hs_evaluate_inequality, expanded once per operand
   representation; each expansion reports its own case's location */
#define HS_EVALUATE_INEQUALITY(first, second, line) \
	value0 = (first); \
	value1 = (second); \
	switch (function_index) \
	{ \
	case _hs_function_gt: \
		comparison = value0>value1; \
		break; \
	case _hs_function_lt: \
		comparison = value0<value1; \
		break; \
	case _hs_function_gte: \
		comparison = value0>=value1; \
		break; \
	case _hs_function_lte: \
		comparison = value0<=value1; \
		break; \
	default: \
		comparison = FALSE; \
		match_vassert("c:\\halo\\source\\hs\\hs_library_internal_runtime.h", line, FALSE, NULL); \
		break; \
	}

typedef long (*hs_typecasting_procedure)(long value);

typedef void (*hs_debug_string_procedure)(
	long name_count,
	char const **names);

typedef void (*hs_inspection_procedure)(
	short type,
	long value,
	char *buffer);

/* port: a PowerPC (and 32-bit ARM, whose VFP loads fault the same) takes
an exception on a misaligned float. There a script's stack keeps its frames
and allocations on 4 bytes (hs_stack_push, hs_stack_allocate), and its reals
are read and written through copies; elsewhere they are read in place, as
the Xbox read them. devkitPPC defines __PPC__ (not __powerpc__), so all the
names are checked. */
#if defined(__powerpc__) || defined(__ppc__) || defined(__PPC__) || defined(_ARCH_PPC) || defined(_M_PPC) || \
	defined(__arm__)
#define HS_ALIGNED_STACK 1
static __inline real hs_real_get(
	void const *address)
{
	real value;

	memcpy(&value, address, sizeof(value));

	return value;
}

static __inline void hs_real_set(
	void *address,
	real value)
{
	memcpy(address, &value, sizeof(value));

	return;
}
#else
#define hs_real_get(address) (*(real const *)(address))
#define hs_real_set(address, value) (*(real *)(address) = (value))
#endif

/* ---------- structures */

struct hs_runtime_globals
{
	boolean initialized;
	short executing_thread_index;
};

struct hs_stack_frame
{
	struct hs_stack_frame *previous;
	long expression_index;
	void *result;
	short size;
	byte data[2];
};

struct hs_global_datum
{
	short identifier;
	short unused;
	long value;
};

#ifdef HALO_CONSOLE_SCRIPT_WAIT_LOG
/* (2 minutes of game ticks) */
#define HS_SCRIPT_WAIT_LOG_TICKS (2*60*30)
#endif

struct hs_thread_datum
{
	short identifier;
	byte type;
	byte flags;
	long script_index;
	long sleep_until;
	long previous_sleep_until;
	struct hs_stack_frame *stack;
	long result;
	/* sized by the limit the stack checks allow: with 0x200 here, a 64-bit
	   script deeper than 0x200 bytes wrote over the next thread's datum */
	byte stack_data[HS_THREAD_STACK_SIZE];
};
#ifndef HALO_64BIT

typedef char hs_thread_datum_size_assert[
	sizeof(struct hs_thread_datum) == 0x218 ? 1 : -1];
#endif

/* ---------- prototypes */

static void hs_inspect_boolean(
	short type,
	long value,
	char *buffer);
static void hs_inspect_real(
	short type,
	long value,
	char *buffer);
static void hs_inspect_short_integer(
	short type,
	long value,
	char *buffer);
static void hs_inspect_long_integer(
	short type,
	long value,
	char *buffer);
static void hs_inspect_string(
	short type,
	long value,
	char *buffer);
static void hs_inspect_enum(
	short type,
	long value,
	char *buffer);
static long hs_long_to_boolean(
	long n);
static long hs_short_to_boolean(
	long s);
static long hs_string_to_boolean(
	long n);
static long hs_data_to_void(
	long n);
static long hs_short_to_real(
	long s);
static long hs_long_to_real(
	long l);
static long hs_enum_to_real(
	long e);
static long hs_real_to_short(
	long r);
static long hs_real_to_long(
	long r);
static long hs_short_to_long(
	long s);
static long hs_long_to_short(
	long l);
static long hs_object_name_to_object_list(
	long object_name_index);
static long hs_object_to_object_list(
	long object_index);
static boolean hs_object_type_can_cast(
	short actual_type,
	short desired_type);
static char const *hs_thread_format(
	long thread_index);
static void hs_stack_pop(
	long thread_index);
static void hs_wake(
	long thread_index);
static long hs_find_thread_by_script(
	short script_index);
static long hs_find_thread_by_name(
	char const *name);
static long hs_syntax_nth(
	long expression_index,
	short n);
static void hs_thread_delete(
	long thread_index);
static long hs_thread_new(
	short type,
	long script_index);
static boolean hs_stack_push(
	long thread_index);
static void hs_stack_overflow(
	long thread_index);
static void hs_syntax_error(
	long thread_index);
static void *hs_stack_allocate(
	long thread_index,
	long size);
static void hs_evaluate(
	long thread_index,
	long expression_index,
	long *destination);
static long hs_global_evaluate(
	short global_designator);
static long *hs_arguments_evaluate(
	long thread_index,
	short formal_parameter_count,
	short const *formal_parameters,
	boolean initialize);
static boolean script_error(
	long thread_index,
	char const *reason,
	char const *expression);
/* port: a type's default value (hs_scenario_functions_check) */
static long hs_type_default_value(
	short type);
static void hs_script_evaluate(
	short script_index,
	long thread_index,
	boolean initialize);
static void hs_thread_main(
	long thread_index);
static void hs_global_reconcile_read(
	word global_designator);
static void hs_global_reconcile_write(
	word global_designator);

/* ---------- globals */

struct data_array *hs_global_data;
struct data_array *hs_thread_data;
extern struct data_array *hs_syntax_data;
extern short const hs_external_global_count;
extern long const hs_function_table_count;
/* port: Halo's functions and Stubbs mode's (hs.c) */
long hs_function_count(void);
extern short const hs_type_sizes[NUMBER_OF_HS_TYPES];
boolean debug_scripting;
unsigned long hs_debug_data[BIT_VECTOR_SIZE_IN_LONGS(MAXIMUM_TRIGGER_VOLUMES_PER_SCENARIO)];
typedef char verify_hs_debug_data_size[sizeof(hs_debug_data) == 0x20 ? 1 : -1];
static hs_inspection_procedure hs_type_inspectors[NUMBER_OF_HS_TYPES] =
{
	NULL,
	NULL,
	NULL,
	NULL,
	NULL,
	hs_inspect_boolean,
	hs_inspect_real,
	hs_inspect_short_integer,
	hs_inspect_long_integer,
	hs_inspect_string,
	NULL,
	NULL,
	NULL,
	NULL,
	NULL,
	NULL,
	NULL,
	NULL,
	NULL,
	NULL,
	NULL,
	NULL,
	NULL,
	NULL,
	NULL,
	NULL,
	NULL,
	NULL,
	NULL,
	NULL,
	NULL,
	NULL,
	hs_inspect_enum,
	hs_inspect_enum,
	hs_inspect_enum,
	hs_inspect_enum,
	hs_inspect_enum,
	NULL,
	NULL,
	NULL,
	NULL,
	NULL,
	NULL,
	NULL,
	NULL,
	NULL,
	NULL,
	NULL,
	NULL,
};
hs_typecasting_procedure typecasting_procedures[NUMBER_OF_HS_TYPES][NUMBER_OF_HS_TYPES] =
{
	{ NULL }, /* unparsed */
	{ NULL }, /* special_form */
	{ NULL }, /* function_name */
	{ NULL }, /* passthrough */
	{ /* void */
		NULL, NULL, NULL, NULL,
		NULL,
		hs_data_to_void, hs_data_to_void, hs_data_to_void, hs_data_to_void,
		hs_data_to_void, hs_data_to_void, hs_data_to_void, hs_data_to_void,
		hs_data_to_void, hs_data_to_void, hs_data_to_void, hs_data_to_void,
		hs_data_to_void, hs_data_to_void, hs_data_to_void, hs_data_to_void,
		hs_data_to_void, hs_data_to_void, hs_data_to_void, hs_data_to_void,
		hs_data_to_void, hs_data_to_void, hs_data_to_void, hs_data_to_void,
		hs_data_to_void, hs_data_to_void, hs_data_to_void, hs_data_to_void,
		hs_data_to_void, hs_data_to_void, hs_data_to_void, hs_data_to_void,
		hs_data_to_void, hs_data_to_void, hs_data_to_void, hs_data_to_void,
		hs_data_to_void, hs_data_to_void, hs_data_to_void, hs_data_to_void,
		hs_data_to_void, hs_data_to_void, hs_data_to_void, hs_data_to_void,
	},
	{ /* boolean */
		NULL, NULL, NULL, NULL,
		NULL, NULL,
		hs_long_to_boolean,
		hs_short_to_boolean,
		hs_long_to_boolean,
		hs_string_to_boolean,
	},
	{ /* real */
		NULL, NULL, NULL, NULL,
		NULL, NULL, NULL,
		hs_short_to_real,
		hs_long_to_real,
		NULL, NULL, NULL, NULL,
		NULL, NULL, NULL, NULL,
		NULL, NULL, NULL, NULL,
		NULL, NULL, NULL, NULL,
		NULL, NULL, NULL, NULL,
		NULL,
		hs_enum_to_real, hs_enum_to_real, hs_enum_to_real, hs_enum_to_real,
	},
	{ /* short_integer */
		NULL, NULL, NULL, NULL,
		NULL, NULL,
		hs_real_to_short,
		NULL,
		hs_long_to_short,
	},
	{ /* long_integer */
		NULL, NULL, NULL, NULL,
		NULL, NULL,
		hs_real_to_long,
		/* port: a short where a long is wanted, sign-extended. Retail had
		none, so its compiler refused one and a map's script holding one was
		refused at load; scripts made with later tools pass them */
		hs_short_to_long,
		hs_long_to_short,
	},
	{ NULL }, /* string */
	{ NULL }, /* script */
	{ NULL }, /* trigger_volume */
	{ NULL }, /* cutscene_flag */
	{ NULL }, /* cutscene_camera_point */
	{ NULL }, /* cutscene_title */
	{ NULL }, /* cutscene_recording */
	{ NULL }, /* device_group */
	{ NULL }, /* ai */
	{ NULL }, /* ai_command_list */
	{ NULL }, /* starting_profile */
	{ NULL }, /* conversation */
	{ NULL }, /* navpoint */
	{ NULL }, /* hud_message */
	{ /* object_list */
		NULL, NULL, NULL, NULL,
		NULL, NULL, NULL, NULL,
		NULL, NULL, NULL, NULL,
		NULL, NULL, NULL, NULL,
		object_list_from_ai_reference,
		NULL, NULL, NULL, NULL,
		NULL, NULL, NULL, NULL,
		NULL, NULL, NULL, NULL,
		NULL, NULL, NULL, NULL,
		NULL,
		hs_object_to_object_list, hs_object_to_object_list, hs_object_to_object_list, hs_object_to_object_list,
		hs_object_to_object_list,
		hs_object_name_to_object_list, hs_object_name_to_object_list, hs_object_name_to_object_list, hs_object_name_to_object_list,
		hs_object_name_to_object_list, hs_object_name_to_object_list,
	},
};
static struct hs_runtime_globals hs_runtime_globals;

/* per-type fallbacks used when an external global has no backing address */
extern boolean const _hs_type_boolean_default;
extern real const _hs_type_real_default;
extern short const _hs_type_short_integer_default;
extern long const _hs_type_long_integer_default;
extern char const *_hs_type_string_default;
extern short const _hs_type_script_default;
extern short const _hs_type_trigger_volume_default;
extern short const _hs_type_cutscene_flag_default;
extern short const _hs_type_cutscene_camera_point_default;
extern short const _hs_type_cutscene_title_default;
extern short const _hs_type_cutscene_recording_default;
extern short const _hs_type_device_group_default;
extern long const _hs_type_ai_default;
extern short const _hs_type_ai_command_list_default;
extern short const _hs_type_starting_profile_default;
extern short const _hs_type_conversation_default;
extern short const _hs_type_navpoint_default;
extern short const _hs_type_hud_message_default;
extern long const _hs_type_object_list_default;
extern long const _hs_type_sound_default;
extern long const _hs_type_effect_default;
extern long const _hs_type_damage_default;
extern long const _hs_type_looping_sound_default;
extern long const _hs_type_animation_graph_default;
extern long const _hs_type_actor_variant_default;
extern long const _hs_type_damage_effect_default;
extern long const _hs_type_object_definition_default;
extern short const _hs_type_enum_game_difficulty_default;
extern short const _hs_type_enum_team_default;
extern short const _hs_type_enum_ai_default_state_default;
extern short const _hs_type_enum_actor_type_default;
extern short const _hs_type_enum_hud_corner_default;
extern long const _hs_type_object_default;
extern long const _hs_type_unit_default;
extern long const _hs_type_vehicle_default;
extern long const _hs_type_weapon_default;
extern long const _hs_type_device_default;
extern long const _hs_type_scenery_default;
extern short const _hs_type_object_name_default;
boolean debug_trigger_volumes;

/* ---------- public code */

#include "mcc_cache.h"
#if !defined(HALO_MCC) || !HALO_MCC
/* port: no MCC maps in this build (HALO_MCC): the native threads and
evaluation, as before */
#define mcc_hs_stack_end(thread) ((thread)->stack_data+HS_THREAD_STACK_SIZE)
#define mcc_hs_threads_activate() ((void)0)
#define mcc_hs_release_thread(thread_index) ((void)0)
#define mcc_hs_if_tail(function, thread_index, initialize) FALSE
#define mcc_hs_script_evaluate(script_index, thread_index, initialize) FALSE
#define mcc_hs_parameter_evaluate(thread_index, node, destination) FALSE
#define mcc_hs_parameter_set(thread_index, variable, initialize) FALSE
#define mcc_hs_speed_reconcile(designator, write) ((void)0)
#else
#include "mcc_script_threads.inl" /* port: MCC-only bounded thread storage. */
#include "mcc_script_runtime.inl"
#endif
#include "hs_library_external.h" /* port: (hs_object_create, below) */
/* port: (in every build: hs_cast asks Stubbs mode for a name placed on
demand, and a console's header gives the empty one) */
#include "stubbs_mode.h" /* port: port/common/modes/stubbs/game/stubbs_mode.c */
#include "stubbs_functions.h" /* port: port/common/modes/stubbs/game/stubbs_functions.c */
#include "opensauce_scripts.h" /* port: port/linux/game/opensauce_scripts.c */

void hs_runtime_initialize(
	void)
{
	short global_index;
	long index;

#ifdef HALO_64BIT
	/* the thread holds a native stack frame pointer */
	hs_thread_data = game_state_data_new("hs thread", 0x100, MAX(0x218, sizeof(struct hs_thread_datum)));
#else
	hs_thread_data = game_state_data_new("hs thread", 0x100, 0x218);
#endif
	hs_global_data = game_state_data_new("hs globals", 0x400, 8);
	if (hs_thread_data && hs_global_data)
	{
		match_vassert("c:\\halo\\SOURCE\\hs\\hs_runtime.c", 0xa9,
			hs_external_global_count*2<0x400,
			"raise MAXIMUM_NUMBER_OF_HS_GLOBALS.");
		data_make_valid(hs_global_data);
		for (global_index = 0;
			global_index<hs_external_global_count;
			global_index++)
		{
			index = datum_new_at_index(hs_global_data,
				DATUM_INDEX_NEW(global_index, 0xaced));
			match_assert("c:\\halo\\SOURCE\\hs\\hs_runtime.c", 0xb1, index!=NONE);
		}
	}
	else
	{
		error(_error_immediate, "couldn't allocate scripting globals.");
	}

	return;
}

void hs_runtime_initialize_for_new_map(
	void)
{
	long internal_thread_index;

	/* port: select the MCC-owned array only after its cache was accepted. */
	mcc_hs_threads_activate();
	data_make_valid(hs_thread_data);
	hs_runtime_globals.initialized = TRUE;
	hs_runtime_globals.executing_thread_index = NONE;
	internal_thread_index = hs_thread_new(_hs_thread_type_global_initialize, NONE);

	if (global_scenario_index!=NONE)
	{
		struct scenario *scenario = global_scenario_get();
		struct hs_thread_datum *internal_thread = hs_thread_get(internal_thread_index);
		struct hs_global_datum *global_datum;
		long global_datum_index;
		short global_index;
		short script_index;

		for (global_index = 0;
			global_index<scenario->hs_globals.count;
			global_index++)
		{
			struct hs_global *global = TAG_BLOCK_GET_ELEMENT(
				&global_scenario_get()->hs_globals,
				global_index,
				struct hs_global);

			if (HS_GLOBAL_DESIGNATOR_IS_EXTERNAL((word)global_index))
				global_datum_index = HS_GLOBAL_DESIGNATOR_TO_INDEX(global_index);
			else
				global_datum_index = HS_GLOBAL_DESIGNATOR_TO_INDEX(global_index)+
					hs_external_global_count;
			datum_new_at_index(hs_global_data,
				DATUM_INDEX_NEW(global_datum_index, 0xaced));

			if (HS_GLOBAL_DESIGNATOR_IS_EXTERNAL((word)global_index))
				global_datum_index = HS_GLOBAL_DESIGNATOR_TO_INDEX(global_index);
			else
				global_datum_index = HS_GLOBAL_DESIGNATOR_TO_INDEX(global_index)+
					hs_external_global_count;
			global_datum = datum_get(hs_global_data, global_datum_index);
			internal_thread->script_index = NONE;
			internal_thread->stack->size = 0;
			/* port: an initializer that calls a function a map's scripts
			may not isn't evaluated: the global starts at its type's
			default (hs_scenario_functions_check) */
			if (hs_scenario_global_initializer_disabled(global_index))
			{
				global_datum->value = hs_type_default_value(global->type);
			}
			else
			{
				hs_evaluate(
					internal_thread_index,
					global->initialization_expression_index,
					&global_datum->value);
			}

			if (TEST_FLAG(internal_thread->flags, _hs_thread_in_function_call_bit))
			{
				hs_thread_main(internal_thread_index);
				if (global->type==_hs_type_object_list)
					object_list_add_reference(hs_global_evaluate(global_index));
				match_hs_assert("c:\\halo\\SOURCE\\hs\\hs_runtime.c", 0xe7, internal_thread_index,
					internal_thread->sleep_until==0,
					"a global initialization attempted to sleep.");
			}
			hs_global_reconcile_write(global_index);
		}

		hs_thread_delete(internal_thread_index); HALO2_HS_ENDED_RESET();

		/* port: OpenSauce's and Halo PC's globals an OpenSauce map's scripts
		use, after the scenario's, at their starting values (none on any
		other map: port/linux/game/opensauce_scripts.c) */
		for (global_index = 0; global_index<opensauce_script_global_count(); global_index++)
		{
			global_datum_index = hs_external_global_count+scenario->hs_globals.count+global_index;
			datum_new_at_index(hs_global_data, DATUM_INDEX_NEW(global_datum_index, 0xaced));
			global_datum = datum_get(hs_global_data, global_datum_index);
			global_datum->value = opensauce_script_global_initial(global_index);
		}

		for (script_index = 0;
			script_index<scenario->hs_scripts.count;
			script_index++)
		{
			struct hs_script *script = TAG_BLOCK_GET_ELEMENT(
				&scenario->hs_scripts,
				script_index,
				struct hs_script);

			/* port: none for a script that calls a function a map's
			scripts may not (hs_scenario_functions_check) */
			if (script->script_type!=_hs_script_static &&
				script->script_type!=_hs_script_stub &&
				!hs_scenario_script_disabled(script_index) HALO2_HS_DORMANT_LATER(script))
			{
				if (hs_thread_new(_hs_thread_type_script, script_index)==NONE)
					error(_error_immediate, "ran out of script threads.");
			}
		}
	}

	csmemset(hs_debug_data, 0,
		BIT_VECTOR_SIZE_IN_BYTES(MAXIMUM_TRIGGER_VOLUMES_PER_SCENARIO));

	return;
}

void hs_runtime_dispose(
	void)
{
	data_make_invalid(hs_global_data);

	return;
}

void hs_runtime_dispose_from_old_map(
	void)
{
	short global_index; HALO2({ void h2_scripts_dispose_from_old_map(void); h2_scripts_dispose_from_old_map(); })

	data_make_invalid(hs_thread_data);
	for (global_index = hs_external_global_count;
		global_index<hs_global_data->count;
		global_index++)
	{
		if (datum_try_and_get(hs_global_data, global_index))
			datum_delete(hs_global_data, global_index);
	}
	hs_runtime_globals.initialized = FALSE;

	return;
}

static char const *expression_get_function_name(
	long thread_index,
	long expression_index)
{
	long next_expression_index;
	struct hs_syntax_node *syntax_node = hs_syntax_get(expression_index);
	struct hs_thread_datum *thread = hs_thread_get(thread_index);

	while (TRUE)
	{
		if (TEST_FLAG(syntax_node->flags, _hs_syntax_node_script_bit))
			break;

		if (syntax_node->index != 0 ||
			expression_index != thread->stack->expression_index)
		{
			/* port: an index past the table (a damaged map's) names none */
			{
				struct hs_function_definition *mcc_function = mcc_script_function(syntax_node->index);
				if (mcc_function)
					return mcc_function->name;
				mcc_function = lua_scripting_hs_function(syntax_node->index);
				if (mcc_function)
					return mcc_function->name;
			}
			if ((word)syntax_node->index>=hs_function_count())
				return "(corrupt function)";

			return hs_function_get((word)syntax_node->index)->name;
		}

		next_expression_index = *(long *)thread->stack->data;
		if (next_expression_index == NONE)
			return "(end of script)";

		expression_index = next_expression_index;
		syntax_node = hs_syntax_get(expression_index);
		thread = hs_thread_get(thread_index);
	}

	/* port: as for a function's */
	if (syntax_node->index<0 ||
		syntax_node->index>=global_scenario_get()->hs_scripts.count)
	{
		return "(corrupt script)";
	}

	return TAG_BLOCK_GET_ELEMENT(
		&global_scenario_get()->hs_scripts,
		syntax_node->index,
		struct hs_script)->name;
}

boolean hs_runtime_waiting_on_call(
	void)
{
	struct hs_stack_frame *frame;
	struct hs_syntax_node *caller;

	if (hs_runtime_globals.executing_thread_index == NONE)
		return FALSE;
	frame = hs_thread_get(hs_runtime_globals.executing_thread_index)->stack;
	if (!frame || !frame->previous)
		return FALSE;
	caller = hs_syntax_get(frame->previous->expression_index);

	return !TEST_FLAG(caller->flags, _hs_syntax_node_script_bit) && caller->function_index == _hs_function_sleep_until;
}

long hs_runtime_executing_expression(
	void)
{
	struct hs_stack_frame *frame;

	if (hs_runtime_globals.executing_thread_index == NONE)
		return NONE;
	frame = hs_thread_get(hs_runtime_globals.executing_thread_index)->stack;

	return frame ? frame->expression_index : NONE;
}

boolean hs_runtime_thread_is_console(
	long thread_index)
{
	return thread_index != NONE && hs_thread_get(thread_index)->type==_hs_thread_type_console_command;
}

/* port: a map's own script global by its name (the case kept), for a Lua
script's get_global and set_global (port/linux/game/lua_chimera_api.c, as
Chimera's read_global): its type, _hs_unparsed for none, and where its
value is kept */
short hs_runtime_scenario_global(
	char const *name,
	long **value)
{
	struct scenario *scenario;
	short global_index;

	*value = NULL;
	if (!hs_runtime_globals.initialized || global_scenario_index==NONE || !hs_global_data || !name)
		return _hs_unparsed;
	scenario = global_scenario_get();
	for (global_index = 0; global_index<scenario->hs_globals.count; global_index++)
	{
		struct hs_global const *global = TAG_BLOCK_GET_ELEMENT(&scenario->hs_globals, global_index, struct hs_global);
		struct hs_global_datum *datum;

		if (strcmp(name, global->name))
			continue;
		/* (as hs_global_evaluate finds it) */
		datum = (struct hs_global_datum *)datum_get(hs_global_data, global_index+hs_external_global_count);
		*value = &datum->value;
		return global->type;
	}
	return _hs_unparsed;
}

char const *hs_runtime_get_executing_thread_name(
	void)
{
	char const *name;

	name = NULL;
	if (hs_runtime_globals.executing_thread_index != NONE)
		name = hs_thread_format(hs_runtime_globals.executing_thread_index);
	if (!name)
		name = "[unknown]";

	return name;
}

boolean hs_wake_by_name(
	char const *name)
{
	long thread_index;
	boolean result;

	thread_index = hs_find_thread_by_name(name);
	result = FALSE;
	if (thread_index != NONE)
	{
		hs_wake(thread_index);
		result = TRUE;
	}

	return result;
}

void render_debug_scripting(
	void)
{
	char string[0x2800];
	short tab_stops[2];

	if (debug_scripting)
	{
		long thread_index;

		tab_stops[0] = 200;
		tab_stops[1] = 300;
		sprintf(string, "|n|n|nscript name|tsleep time|tfunction");

		for (thread_index = data_next_index(hs_thread_data, NONE);
			hs_runtime_globals.initialized && thread_index != NONE;
			thread_index = data_next_index(hs_thread_data, thread_index))
		{
			struct hs_thread_datum *thread = hs_thread_get(thread_index);

			if (thread->sleep_until >= 0)
			{
				sprintf(
					string + csstrlen(string),
					"|n%s|t",
					hs_thread_format(thread_index));
				sprintf(
					string + csstrlen(string),
					"%d",
					thread->sleep_until
						? thread->sleep_until - game_time_get()
						: 0);
				csstrcat(string, "|t");

				if (thread->stack != (struct hs_stack_frame *)thread->stack_data &&
					thread->sleep_until != -2)
				{
					csstrcat(
						string,
						expression_get_function_name(
							thread_index,
							thread->stack->expression_index));
				}
			}
		}

		string[0x400] = 0;
		draw_string_set_tab_stops(tab_stops, NUMBEROF(tab_stops));
		render_debug_string(TRUE, string);
		draw_string_set_tab_stops(tab_stops, 0);
	}

	return;
}

void render_debug_trigger_volumes(
	void)
{
	if (debug_trigger_volumes)
	{
		real_matrix4x3 matrix = { 0 };
		short volume_index;
		struct scenario *scenario = global_scenario_get();

		for (volume_index = 0;
			volume_index < scenario->trigger_volumes.count;
			volume_index++)
		{
			struct scenario_trigger_volume *volume = TAG_BLOCK_GET_ELEMENT(
				&scenario->trigger_volumes,
				volume_index,
				struct scenario_trigger_volume);
			real_vector3d local_extent;
			real_vector3d world_extent;
			short edge_index;
			real_point3d corner[4];

			switch (volume->type)
			{
			case _scenario_trigger_volume_type_axis_aligned:
				matrix = *global_identity4x3;
				set_real_point3d(
					&matrix.position,
					volume->bounds.x0,
					volume->bounds.y0,
					volume->bounds.z0);
				set_real_vector3d(
					&local_extent,
					volume->bounds.x1 - volume->bounds.x0,
					volume->bounds.y1 - volume->bounds.y0,
					volume->bounds.z1 - volume->bounds.z0);
				world_extent = local_extent;
				break;

			case _scenario_trigger_volume_type_oriented:
				local_extent = volume->extents;
				world_extent = volume->extents;
				matrix4x3_from_point_and_vectors(
					&matrix,
					&volume->position,
					&volume->forward,
					&volume->up);
				matrix4x3_transform_vector(&matrix, &local_extent, &world_extent);
				break;

			default:
				match_assert(
					"c:\\halo\\SOURCE\\hs\\hs_runtime.c",
					0x213,
					!"unreachable");
				break;
			}

			for (edge_index = 0; edge_index < 6; edge_index++)
			{
				real_vector3d sides[2] = { 0 };
				short side = edge_index % 2;
				short axis = edge_index / 2;

				if (side)
				{
					point_from_line3d(&matrix.position, &world_extent, 1.0f, &corner[0]);
					sides[0].n[(axis + 1) % 3] = -local_extent.n[(axis + 1) % 3];
					sides[1].n[(axis + 2) % 3] = -local_extent.n[(axis + 2) % 3];
					matrix4x3_transform_vector(&matrix, &sides[0], &sides[0]);
					matrix4x3_transform_vector(&matrix, &sides[1], &sides[1]);
					point_from_line3d(&corner[0], &sides[0], 1.0f, &corner[1]);
					point_from_line3d(&corner[1], &sides[1], 1.0f, &corner[2]);
					point_from_line3d(&corner[2], &sides[0], -1.0f, &corner[3]);
				}
				else
				{
					corner[0] = matrix.position;
					sides[0].n[(axis + 1) % 3] = local_extent.n[(axis + 1) % 3];
					sides[1].n[(axis + 2) % 3] = local_extent.n[(axis + 2) % 3];
					matrix4x3_transform_vector(&matrix, &sides[0], &sides[0]);
					matrix4x3_transform_vector(&matrix, &sides[1], &sides[1]);
					point_from_line3d(&corner[0], &sides[0], 1.0f, &corner[1]);
					point_from_line3d(&corner[1], &sides[1], 1.0f, &corner[2]);
					point_from_line3d(&corner[2], &sides[0], -1.0f, &corner[3]);
				}

				if (BIT_VECTOR_TEST_FLAG(hs_debug_data, volume_index))
				{
					render_debug_polygon_edges(corner, 4, global_real_argb_blue);
				}
				else
				{
					real_argb_color color = *global_real_argb_blue;

					color.alpha = 0.15f;
					render_debug_polygon_edges(corner, 4, global_real_argb_red);
					render_debug_polygon(corner, 4, &color);
				}
			}

			{
				real_point3d center;
				real_vector3d ray;
				struct collision_result result;

				point_from_line3d(&matrix.position, &world_extent, 0.5f, &center);
				vector_from_points3d(&render.camera.position, &center, &ray);
				scale_vector3d(&ray, 0.95f, &ray);
				if (!collision_test_vector(
					_collision_test_for_line_of_sight_flags,
					&render.camera.position,
					&ray,
					NONE,
					&result))
				{
					if (BIT_VECTOR_TEST_FLAG(hs_debug_data, volume_index))
					{
						render_debug_string_at_point(TRUE, &center, volume->name, global_real_argb_yellow);
					}
					else
					{
						render_debug_string_at_point(TRUE, &center, volume->name, global_real_argb_white);
					}
				}
			}
		}
	}

	return;
}

/* port: moves every sleeping script thread's wake time on by `ticks`, after
a network co-op host reverts but keeps its clock (network_coop.c) */
void hs_runtime_port_shift_sleep_times(
	long ticks)
{
	struct data_iterator iterator;
	struct hs_thread_datum *thread;

	data_iterator_new(&iterator, hs_thread_data);
	while ((thread = data_iterator_next(&iterator)) != NULL)
	{
		if (thread->sleep_until > 0)
			thread->sleep_until += ticks;
		if (thread->previous_sleep_until > 0)
			thread->previous_sleep_until += ticks;
	}
}

/* port: a saved game's script stacks hold addresses in the game state as it
lay when it was saved: each thread's top frame, and each frame's previous
frame and result. A game state loaded at another address (the Xbox 360's
memory window can lie elsewhere in a later boot) moves them by as much, or
the next step of every script fails valid_thread. An address outside the
saved game state is left as it is (game_state.c, game_state_image_accept) */
static void *hs_runtime_rebase_pointer(
	void *pointer,
	byte const *old_base,
	byte const *new_base,
	long size)
{
	__UINTPTR_TYPE__ address = POINTER_BITS(pointer);
	__UINTPTR_TYPE__ old_first = POINTER_BITS(old_base);

	if (!pointer || address < old_first || address - old_first >= (__UINTPTR_TYPE__)size)
		return pointer;

	return (void *)(new_base + (address - old_first));
}

void hs_runtime_port_rebase_stacks(
	void const *old_base,
	void const *new_base,
	long size)
{
	struct data_iterator iterator;
	struct hs_thread_datum *thread;
	long moved = 0;

	if (!hs_thread_data || old_base == new_base)
		return;
	data_iterator_new(&iterator, hs_thread_data);
	while ((thread = data_iterator_next(&iterator)) != NULL)
	{
		struct hs_stack_frame *frame;
		long frames = 0;

		thread->stack = hs_runtime_rebase_pointer(thread->stack, old_base, new_base, size);
		/* (a frame lies in the thread's own stack, below the one after it;
		one that doesn't ends the walk, and valid_thread says so) */
		for (frame = thread->stack;
			frame && (byte *)frame >= thread->stack_data && (byte *)(frame + 1) <= mcc_hs_stack_end(thread) &&
				frames < HS_THREAD_STACK_SIZE / (long)sizeof(*frame);
			frame = frame->previous, frames++)
		{
			frame->previous = hs_runtime_rebase_pointer(frame->previous, old_base, new_base, size);
			frame->result = hs_runtime_rebase_pointer(frame->result, old_base, new_base, size);
		}
		moved++;
	}
	error(_error_silent, "scripts: %ld threads' stacks moved with the game state (%ld KB)",
		moved, (long)(((byte const *)new_base - (byte const *)old_base) / 1024));
}

#ifndef HALO_CONSOLE_NO_FORGE
/* port/linux/game/forge.h's */
boolean forge_mission_off(void);
#endif

void hs_runtime_update(
	void)
{
	if (hs_runtime_globals.initialized)
	{
		long time = game_time_get();
		boolean console_command_running = FALSE;
		long thread_index;

		HALO2_HS_UPDATE_ORDER(time, &console_command_running) for (thread_index = data_next_index(hs_thread_data, NONE);
			hs_runtime_globals.initialized && thread_index!=NONE;
			thread_index = data_next_index(hs_thread_data, thread_index))
		{
			struct hs_thread_datum *thread = hs_thread_get(thread_index);

			if (thread->type==_hs_thread_type_console_command)
				console_command_running = TRUE;
#ifdef HALO_GAME_BROWSER
			/* port: a court's scripts, off in a Bomb game, which plays the
			court's game itself (game_engine_bomb.c, bomb_courts) */
			if (thread->type==_hs_thread_type_script && game_engine_bomb_scripts_off())
				continue;
#endif
#ifndef HALO_CONSOLE_NO_FORGE
			/* port: a campaign mission's scripts, off in a Forge game on it
			(port/common/modes/forge/game/forge_ai.inc), which places its own AI */
			if (thread->type==_hs_thread_type_script && forge_mission_off())
				continue;
#endif
			if (thread->sleep_until>=0 && thread->sleep_until<=time)
				hs_thread_main(thread_index);
		}

		object_list_gc(); HALO2_HOOK_HS_UPDATE();
		if (!console_command_running && game_time_get()%16==0)
			hs_node_gc();
	}

	return;
}

long hs_runtime_evaluate(
	long expression_index)
{
	long result = NONE;

	if (hs_runtime_globals.initialized && expression_index!=NONE)
	{
		long thread_index = datum_new(hs_thread_data);

		if (thread_index!=NONE)
		{
			struct hs_thread_datum *thread = hs_thread_get(thread_index);

			thread->stack = (struct hs_stack_frame *)thread->stack_data;
			thread->stack->previous = NULL;
			thread->stack->size = 0;
			thread->stack->expression_index = NONE;
			thread->type = _hs_thread_type_console_command;
			thread->script_index = NONE;
			thread->flags = 0;
			thread->sleep_until = 0;

			thread = hs_thread_get(thread_index);
			hs_evaluate(thread_index, expression_index, &thread->result);
			if (TEST_FLAG(thread->flags, _hs_thread_in_function_call_bit))
			{
				hs_thread_main(thread_index);

				return NONE;
			}

			/* port: an expression that is done at once (a constant, a
			global, or a call a map's scripts may not make, which
			hs_scenario_functions_check skips) leaves no frame to run: its
			thread is let go here. It was kept, and hs_runtime_update then
			ran a console command with nothing on its stack (a halt in
			hs_thread_main, as from SPV3's menu scripts) */
			result = thread->result;
			hs_thread_delete(thread_index);

			return result;
		}

		error(_error_silent, "there are not enough threads to execute that command.");
	}

	return result;
}

void hs_evaluate_wake(
	short function_index,
	long thread_index,
	boolean initialize)
{
	long wake_thread_index;
	struct hs_thread_datum *thread;
	struct hs_syntax_node *script_name_node;
	long script_name_node_index;

	thread = datum_get(hs_thread_data, thread_index);
	script_name_node_index = ((struct hs_syntax_node *)datum_get(
		hs_syntax_data,
		((struct hs_syntax_node *)datum_get(
			hs_syntax_data,
			thread->stack->expression_index))->data))->next_node_index;
	script_name_node = datum_get(hs_syntax_data, script_name_node_index);

	match_assert("c:\\halo\\source\\hs\\hs_library_internal_runtime.h", 0x22c,
		function_index==_hs_function_wake);
	match_assert("c:\\halo\\source\\hs\\hs_library_internal_runtime.h", 0x22d,
		TEST_FLAG(script_name_node->flags, _hs_syntax_node_primitive_bit));
	match_assert("c:\\halo\\source\\hs\\hs_library_internal_runtime.h", 0x22e,
		script_name_node->type==_hs_type_script);

	wake_thread_index = hs_find_thread_by_script((short)script_name_node->data); HALO2_HS_WAKE_MAKE(wake_thread_index, script_name_node->data)
	if (wake_thread_index != NONE)
		hs_wake(wake_thread_index);
	hs_return(thread_index, 0);

	return;
}

/* ---------- private code */

static long hs_syntax_nth(
	long expression_index,
	short n)
{
	short index;

	for (index = 0; index<n; index++)
		expression_index = hs_syntax_get(expression_index)->next_node_index;

	return expression_index;
}

static long hs_thread_new(
	short type,
	long script_index)
{
	long thread_index = datum_new(hs_thread_data);
	struct hs_thread_datum *thread;

	match_assert("c:\\halo\\SOURCE\\hs\\hs_runtime.c", 0x26f,
		type>=0 && type<NUMBER_OF_HS_THREAD_TYPES);
	match_assert("c:\\halo\\SOURCE\\hs\\hs_runtime.c", 0x270,
		type!=_hs_thread_type_script || script_index!=NONE);

	if (thread_index!=NONE)
	{
		thread = hs_thread_get(thread_index);
		thread->stack = (struct hs_stack_frame *)thread->stack_data;
		thread->stack->previous = NULL;
		thread->stack->size = 0;
		thread->stack->expression_index = NONE;
		thread->type = (byte)type;
		thread->script_index = script_index;
		thread->flags = 0;
		if (script_index!=NONE &&
			TAG_BLOCK_GET_ELEMENT(
				&global_scenario_get()->hs_scripts,
				script_index,
				struct hs_script)->script_type==_hs_script_dormant)
		{
			thread->sleep_until = NONE-1;
		}
		else
		{
			thread->sleep_until = 0;
		}
	}

	return thread_index;
}

static void hs_thread_delete(
	long thread_index)
{
	mcc_hs_release_thread(thread_index);
	match_assert("c:\\halo\\SOURCE\\hs\\hs_runtime.c", 0x290,
		hs_thread_get(thread_index)->type!=_hs_thread_type_script);

	datum_delete(hs_thread_data, thread_index);

	return;
}

static boolean hs_stack_push(
	long thread_index)
{
	struct hs_thread_datum *thread = hs_thread_get(thread_index);
	struct hs_stack_frame *new_frame = (struct hs_stack_frame *)
		((byte *)thread->stack+thread->stack->size+sizeof(struct hs_stack_frame));

#ifdef HS_ALIGNED_STACK
	/* port: the frame on 4 bytes (HS_ALIGNED_STACK) */
	new_frame = (struct hs_stack_frame *)(((size_t)new_frame+3) & ~(size_t)3);
#endif

	/* port: MCC uses its own bound; Xbox/CE keep the inline stack limit. */
	match_hs_assert("c:\\halo\\SOURCE\\hs\\hs_runtime.c", 0x35e, thread_index,
		(byte *) (new_frame+1)<mcc_hs_stack_end(thread),
		"stack overflow.");

	/* port: a frame past the thread's stack isn't pushed (it would be
	written over the next thread's datum): the thread is ended instead */
	if ((byte *)(new_frame+1)>=mcc_hs_stack_end(thread) ||
		TEST_FLAG(thread->flags, _hs_thread_stack_overflow_bit))
	{
		hs_stack_overflow(thread_index);

		return FALSE;
	}

	new_frame->previous = thread->stack;
	thread->stack = new_frame;
	new_frame->size = 0;

	return TRUE;
}

/* port: a script whose stack overflows is ended rather than let write past
its thread's stack: the push or allocation is refused (its caller returns),
and hs_thread_main lets the thread's frames go once the evaluation in hand
returns */
static void hs_stack_overflow(
	long thread_index)
{
	struct hs_thread_datum *thread = hs_thread_get(thread_index);

	if (!TEST_FLAG(thread->flags, _hs_thread_stack_overflow_bit))
	{
		error(_error_silent, "a problem occurred while executing the script %s: stack overflow. (it was stopped)",
			hs_thread_format(thread_index));
		SET_FLAG(thread->flags, _hs_thread_stack_overflow_bit, TRUE);
	}

	return;
}

/* port: a script that reaches a syntax node a damaged map has wrong
(hs_evaluate, hs_thread_main) is ended as one whose stack overflows is */
static void hs_syntax_error(
	long thread_index)
{
	struct hs_thread_datum *thread = hs_thread_get(thread_index);

	if (!TEST_FLAG(thread->flags, _hs_thread_stack_overflow_bit))
	{
		error(_error_silent, "a problem occurred while executing the script %s: corrupt syntax tree. (it was stopped)",
			hs_thread_format(thread_index));
		SET_FLAG(thread->flags, _hs_thread_stack_overflow_bit, TRUE);
	}

	return;
}

static char const *hs_thread_format(
	long thread_index)
{
	struct hs_thread_datum *thread;
	char const *name;

	name = NULL;
	thread = datum_get(hs_thread_data, thread_index);
	switch (thread->type)
	{
	case _hs_thread_type_script:
		name = TAG_BLOCK_GET_ELEMENT(
			&global_scenario_get()->hs_scripts,
			((struct hs_thread_datum *)datum_get(
				hs_thread_data,
				thread_index))->script_index,
			struct hs_script)->name;
		break;
	case _hs_thread_type_global_initialize:
		name = "[global initialize]";
		break;
	case _hs_thread_type_console_command:
		name = "[console command]";
		break;
	default:
		display_assert(NULL, "c:\\halo\\SOURCE\\hs\\hs_runtime.c", 0x2a9, TRUE);
		system_exit(-1);
		break;
	}

	return name;
}

static void hs_stack_pop(
	long thread_index)
{
	struct hs_thread_datum *thread;

	thread = datum_get(hs_thread_data, thread_index);
	thread->stack = thread->stack->previous;

	return;
}

#ifdef HALO_CONSOLE_CHECKPOINT_TRACE
static boolean hs_trace_script(
	struct hs_script const *script);
#endif

static void hs_wake(
	long thread_index)
{
	struct hs_thread_datum *thread;

	thread = datum_get(hs_thread_data, thread_index);
#ifdef HALO_CONSOLE_CHECKPOINT_TRACE
	if (thread->type==_hs_thread_type_script && thread->script_index>=0 &&
		thread->script_index<global_scenario_get()->hs_scripts.count)
	{
		struct hs_script *woken = TAG_BLOCK_GET_ELEMENT(&global_scenario_get()->hs_scripts,
			thread->script_index, struct hs_script);

		if (hs_trace_script(woken))
			error(_error_silent, "script %.32s: woken at tick %ld (it slept until %ld)", woken->name,
				(long)game_time_get(), thread->sleep_until);
	}
#endif
	if (thread->sleep_until != NONE)
	{
		thread->sleep_until = 0;
		if (TEST_FLAG(thread->flags, 1))
		{
			thread->sleep_until = thread->previous_sleep_until;
			SET_FLAG(thread->flags, 1, FALSE);
		}
		else
		{
			if (thread->stack->expression_index != NONE)
			{
				if (((struct hs_syntax_node *)datum_get(hs_syntax_data, thread->stack->expression_index))->index == 0x14)
				{
					hs_stack_pop(thread_index);
					return;
				}
			}

			if (thread->stack->previous &&
				thread->stack->previous->expression_index != NONE)
			{
				if (((struct hs_syntax_node *)datum_get(
					hs_syntax_data,
					thread->stack->previous->expression_index))->index == 0x14)
				{
					hs_stack_pop(thread_index);
					hs_stack_pop(thread_index);
					SET_FLAG(thread->flags, 0, FALSE);
				}
			}
		}
	}

	return;
}

static long hs_find_thread_by_name(
	char const *name)
{
	long thread_index;

	thread_index = data_next_index(hs_thread_data, NONE);
	while (thread_index != NONE)
	{
		struct hs_thread_datum *thread;

		thread = datum_get(hs_thread_data, thread_index);
		if (thread->script_index != NONE)
		{
			struct hs_script const *script;

			script = TAG_BLOCK_GET_ELEMENT(
				&global_scenario_get()->hs_scripts,
				thread->script_index,
				struct hs_script);
			if (_stricmp(script->name, name) == 0)
				return thread_index;
		}
		thread_index = data_next_index(hs_thread_data, thread_index);
	}

	return NONE;
}

/* port: whether a map's script has started (H1A's script_started, hs.c): its
thread there and, a dormant script's, woken (a dormant one's sleeps until
NONE-1 until it is: hs_runtime_initialize_for_new_map); a finished one has
started too */
boolean hs_script_started(
	short script_index)
{
	long thread_index = script_index != NONE ? hs_find_thread_by_script(script_index) : NONE;

	return thread_index != NONE && hs_thread_get(thread_index)->sleep_until != NONE-1;
}

static long hs_find_thread_by_script(
	short script_index)
{
	long thread_index;

	thread_index = data_next_index(hs_thread_data, NONE);
	while (thread_index != NONE)
	{
		struct hs_thread_datum *thread;

		thread = datum_get(hs_thread_data, thread_index);
		if (thread->script_index == script_index)
			return thread_index;
		thread_index = data_next_index(hs_thread_data, thread_index);
	}

	return NONE;
}

static void hs_inspect_boolean(
	short type,
	long value,
	char *buffer)
{
	match_assert("c:\\halo\\source\\hs\\hs_library_internal_runtime.h", 0x241,
		type==_hs_type_boolean);

	sprintf(buffer, "%s", (boolean)value ? "true" : "false");

	return;
}

static void hs_inspect_real(
	short type,
	long value,
	char *buffer)
{
	match_assert("c:\\halo\\source\\hs\\hs_library_internal_runtime.h", 0x24c,
		type==_hs_type_real);

	sprintf(buffer, "%f", *(real *)&value);

	return;
}

static void hs_inspect_short_integer(
	short type,
	long value,
	char *buffer)
{
	match_assert("c:\\halo\\source\\hs\\hs_library_internal_runtime.h", 0x257,
		type==_hs_type_short_integer);

	sprintf(buffer, "%d", (short)value);

	return;
}

static void hs_inspect_long_integer(
	short type,
	long value,
	char *buffer)
{
	match_assert("c:\\halo\\source\\hs\\hs_library_internal_runtime.h", 0x262,
		type==_hs_type_long_integer);

	sprintf(buffer, "%ld", value);

	return;
}

static void hs_inspect_string(
	short type,
	long value,
	char *buffer)
{
	match_assert("c:\\halo\\source\\hs\\hs_library_internal_runtime.h", 0x26d,
		type==_hs_type_string);

	/* port: no longer than hs_evaluate_inspect's buffer (a script's
	string can be any length) */
	snprintf(buffer, HS_INSPECT_BUFFER_SIZE, "%s", (char const *)xbox_pointer(value));

	return;
}

static void hs_inspect_enum(
	short type,
	long value,
	char *buffer)
{
	struct hs_enum_definition const *enum_definition;

	enum_definition = &hs_enum_table[type-_hs_type_enum_game_difficulty];
	match_assert("c:\\halo\\source\\hs\\hs_library_internal_runtime.h", 0x27b,
		HS_TYPE_IS_ENUM(type));
	match_vassert("c:\\halo\\source\\hs\\hs_library_internal_runtime.h", 0x27c,
		(short)value>=0 && (short)value<enum_definition->count,
		"enum_value>=0 && enum_value<enum_definition->count");

	/* port: a value that isn't one of the enum's isn't looked up */
	if ((short)value<0 || (short)value>=enum_definition->count)
	{
		sprintf(buffer, "<invalid %s %d>", hs_type_names[type], (short)value);

		return;
	}

	sprintf(buffer, "%s", enum_definition->values[(short)value]);

	return;
}

static long hs_long_to_boolean(
	long n)
{
	long result;

	result = 0;
	*HS_SLOT(boolean, &result) = n==0;

	return result;
}

static long hs_short_to_boolean(
	long s)
{
	long result;

	result = 0;
	*HS_SLOT(boolean, &result) = (short)s==0;

	return result;
}

static long hs_string_to_boolean(
	long n)
{
	return hs_long_to_boolean(csstrlen((char const *)xbox_pointer(n)));
}

static long hs_data_to_void(
	long n)
{
	return 0;
}

static long hs_short_to_real(
	long s)
{
	long result;

	*(real *)&result = (real)(short)s;

	return result;
}

static long hs_long_to_real(
	long l)
{
	long result;

	*(real *)&result = (real)l;

	return result;
}

static long hs_enum_to_real(
	long e)
{
	long result;

	*(real *)&result = (real)((short)e+1);

	return result;
}

static long hs_real_to_short(
	long r)
{
	long result;

	result = 0;
	*HS_SLOT(short, &result) = (short)*(real *)&r;

	return result;
}

static long hs_real_to_long(
	long r)
{
	return (long)*(real *)&r;
}

static long hs_short_to_long(
	long s)
{
	return (long)*HS_SLOT(short, &s);
}

static long hs_long_to_short(
	long l)
{
	long result;

	result = 0;
	*HS_SLOT(short, &result) = (short)l;

	return result;
}

static long hs_object_name_to_object_list(
	long object_name_index)
{
	long object_index;
	long object_list_index = NONE;

	object_index = object_index_from_name_index((short)object_name_index);
	if (object_index != NONE)
	{
		object_list_index = object_list_new();
		object_list_add(object_list_index, object_index);
	}

	return object_list_index;
}

static long hs_object_to_object_list(
	long object_index)
{
	long object_list_index = NONE;

	if (object_index != NONE)
	{
		object_list_index = object_list_new();
		object_list_add(object_list_index, object_index);
	}

	return object_list_index;
}

static boolean hs_object_type_can_cast(
	short actual_type,
	short desired_type)
{
	word actual_type_mask;
	word desired_type_mask;

	actual_type_mask = hs_object_type_masks[actual_type];
	desired_type_mask = hs_object_type_masks[desired_type];

	match_assert("c:\\halo\\SOURCE\\hs\\hs_runtime.c", 0x599,
		actual_type>=0 && actual_type<NUMBER_OF_HS_OBJECT_TYPES);
	match_assert("c:\\halo\\SOURCE\\hs\\hs_runtime.c", 0x59a,
		desired_type>=0 && desired_type<NUMBER_OF_HS_OBJECT_TYPES);

	return (actual_type_mask & desired_type_mask)==actual_type_mask;
}

boolean hs_can_cast(
	short actual_type,
	short desired_type)
{
	short object_type;

	{
		/* port: MCC-only AI casts and signed integer widening. */
		if (mcc_script_can_cast(actual_type, desired_type))
			return TRUE;
	}

	match_assert("c:\\halo\\SOURCE\\hs\\hs_runtime.c", 0x5a4,
		actual_type==_hs_passthrough || hs_type_valid(actual_type));
	match_assert("c:\\halo\\SOURCE\\hs\\hs_runtime.c", 0x5a5,
		hs_type_valid(desired_type));

	if (actual_type==_hs_passthrough || actual_type==desired_type)
	{
		return TRUE;
	}

	if (HS_TYPE_IS_OBJECT(desired_type))
	{
		object_type = desired_type - _hs_type_object;
		if (HS_TYPE_IS_OBJECT(actual_type))
		{
			return hs_object_type_can_cast(
				actual_type-_hs_type_object,
				object_type);
		}
		else if (!HS_TYPE_IS_OBJECT_NAME(actual_type))
		{
			return FALSE;
		}

		goto cast_object_type;
	}
	else if (HS_TYPE_IS_OBJECT_NAME(desired_type))
	{
		if (!HS_TYPE_IS_OBJECT_NAME(actual_type))
		{
			return FALSE;
		}

		object_type = desired_type - _hs_type_object_name;

cast_object_type:
		return hs_object_type_can_cast(
			actual_type-_hs_type_object_name,
			object_type);
	}
	else
	{
		return typecasting_procedures[desired_type][actual_type] != NULL;
	}
}

long hs_cast(
	long thread_index,
	short actual_type,
	short desired_type,
	long value)
{
	{
		/* port: MCC-only AI casts and signed integer widening. */
		if (mcc_script_can_cast(actual_type, desired_type))
			return mcc_script_cast(actual_type, desired_type, value);
	}

	match_hs_assert("c:\\halo\\SOURCE\\hs\\hs_runtime.c", 0x5d8, thread_index,
		hs_can_cast(actual_type, desired_type), "bad typecast.");

	if (actual_type!=desired_type &&
		actual_type!=_hs_passthrough &&
		!HS_TYPE_IS_OBJECT_NAME(desired_type))
	{
		if (!HS_TYPE_IS_OBJECT(desired_type))
			return typecasting_procedures[desired_type][actual_type](value);
		else if (HS_TYPE_IS_OBJECT_NAME(actual_type))
		{
			long object_index = object_index_from_name_index((short)value);

#if defined(HALO_MAP_LIST) && !defined(HALO_XBOX_CONSOLE)
			/* port: a Stubbs script names a unit its map places only on
			demand (a10's spare zombies for the whistle lesson, placed
			"not automatically" and handed straight to ai_attach): such a
			unit is created as its name is first used (Stubbs mode only:
			port/common/modes/stubbs/game/stubbs_functions.c) */
			if (object_index == NONE && desired_type == _hs_type_unit && stubbs_mode_active() &&
				stubbs_functions_name_placed_on_demand((short)value))
			{
				hs_object_create((short)value);
				object_index = object_index_from_name_index((short)value);
			}
#endif
			return object_index;
		}
	}

	return value;
}

void hs_return(
	long thread_index,
	long value)
{
	struct hs_thread_datum *thread = hs_thread_get(thread_index);
	struct hs_syntax_node *expression = hs_syntax_get(thread->stack->expression_index);
	short return_type;

	match_hs_assert("c:\\halo\\SOURCE\\hs\\hs_runtime.c", 0x325, thread_index,
		valid_thread(thread), "corrupted stack.");

	if (!TEST_FLAG(expression->flags, _hs_syntax_node_script_bit))
	{
		return_type = hs_function_get(expression->index)->return_type;
	}
	else
	{
		return_type = TAG_BLOCK_GET_ELEMENT(
			&global_scenario_get()->hs_scripts,
			expression->index,
			struct hs_script)->return_type;
	}

	*(long *)thread->stack->previous->result = hs_cast(
		thread_index,
		return_type,
		expression->type,
		value);

	thread = hs_thread_get(thread_index);
	thread->stack = thread->stack->previous;

	return;
}

#ifdef HALO_64BIT
#define MAXIMUM_HS_FUNCTION_PARAMETERS 32

#ifdef HALO_HALO2
/* (hs_function_parameter_types_forget: the copies let go at the next use) */
static int hs_function_parameter_types_forget_count;
#endif

short const *hs_function_parameter_types(
	struct hs_function_definition const *function)
{
	static struct
	{
		struct hs_function_definition const *function;
		short types[MAXIMUM_HS_FUNCTION_PARAMETERS];
	} copies[512];
	static int copy_count = 0;
	int copy_index;
	short parameter_index;

#ifdef HALO_HALO2
	if (hs_function_parameter_types_forget_count)
	{
		hs_function_parameter_types_forget_count = 0;
		copy_count = 0;
	}
#endif

	for (copy_index = 0; copy_index < copy_count; copy_index++)
	{
		if (copies[copy_index].function == function)
		{
			return copies[copy_index].types;
		}
	}
	match_assert("c:\\halo\\SOURCE\\hs\\hs_runtime.c", __LINE__,
		copy_count < NUMBEROF(copies) && function->parameter_count <= MAXIMUM_HS_FUNCTION_PARAMETERS);
	for (parameter_index = 0; parameter_index < function->parameter_count; parameter_index++)
	{
		copies[copy_count].types[parameter_index] = HS_FUNCTION_PARAMETER_TYPE(function, parameter_index);
	}
	copies[copy_count].function = function;

	return copies[copy_count++].types;
}

#ifdef HALO_HALO2
/* port: the copies let go - for Halo 2 mode's functions (h2_scripts.c),
whose definitions are made again for each level in the same places, so that
a place's copy was the last level's function's types: "script mission_start
needs to be recompiled" and its arguments not read, Old Mombasa's after
Cairo a crash */
void hs_function_parameter_types_forget(
	void)
{
	hs_function_parameter_types_forget_count = 1;
}
#endif

#endif
long *hs_macro_function_evaluate(
	short function_index,
	long thread_index,
	boolean initialize)
{
	struct hs_function_definition *function = hs_function_get(function_index);

	return hs_arguments_evaluate(
		thread_index,
		function->parameter_count,
#ifdef HALO_64BIT
		hs_function_parameter_types(function),
#else
		function->parameter_types,
#endif
		initialize);
}

void hs_evaluate_begin(
	short function_index,
	long thread_index,
	boolean initialize)
{
	struct hs_thread_datum *thread = hs_thread_get(thread_index);
	long *expression_index = hs_stack_allocate(thread_index, sizeof(long));
	long *result = hs_stack_allocate(thread_index, sizeof(long));

	match_assert("c:\\halo\\source\\hs\\hs_library_internal_runtime.h", 0x15,
		function_index==_hs_function_begin);

	/* port: none on a stack overflow (hs_stack_overflow) */
	if (!expression_index || !result)
		return;

	if (initialize)
	{
		*expression_index = hs_syntax_get(hs_syntax_get(
			thread->stack->expression_index)->data)->next_node_index;
		*result = 0;
	}

	if (*expression_index!=NONE)
	{
		hs_evaluate(thread_index, *expression_index, result);
		*expression_index = hs_syntax_get(*expression_index)->next_node_index;
	}
	else
	{
		hs_return(thread_index, *result);
	}

	return;
}


void hs_evaluate_equality(
	short function_index,
	long thread_index,
	boolean initialize)
{
	short parameter_types[2];
	long *arguments;
	long result_long;
	short type;

	match_assert("c:\\halo\\source\\hs\\hs_library_internal_runtime.h", 0x131,
		function_index==_hs_function_equal || function_index==_hs_function_not_equal);

	type = hs_syntax_get(hs_syntax_get(hs_syntax_get(
		hs_thread_get(thread_index)->stack->expression_index)->data)->next_node_index)->type;
	parameter_types[0] = parameter_types[1] = type;

	arguments = hs_arguments_evaluate(thread_index, 2, parameter_types, initialize);
	if (arguments)
	{
		/* port: a value narrower than its slot is in the slot's last bytes on
		a big-endian machine (HS_SLOT), where its first are the high ones a
		constant leaves as they were (an enum's 0xffff) */
#ifdef HALO_BIG_ENDIAN
		long skip = 4 - hs_type_sizes[type];
		boolean equal = csmemcmp((byte *)arguments + skip, (byte *)(arguments+1) + skip, hs_type_sizes[type])==0;
#else
		boolean equal = csmemcmp(arguments, arguments+1, hs_type_sizes[type])==0;
#endif

		if (function_index==_hs_function_not_equal)
			equal = !equal;

		result_long = 0;
		*HS_SLOT(boolean, &result_long) = equal;
		hs_return(thread_index, result_long);
	}

	return;
}

void hs_evaluate_inequality(
	short function_index,
	long thread_index,
	boolean initialize)
{
	static short parameter_types[2];
	long *arguments;

	match_assert("c:\\halo\\source\\hs\\hs_library_internal_runtime.h", 0x15d,
		function_index>=_hs_function_gt && function_index<=_hs_function_lte);

	parameter_types[0] = parameter_types[1] = hs_syntax_get(hs_syntax_get(hs_syntax_get(
		hs_thread_get(thread_index)->stack->expression_index)->data)->next_node_index)->type;

	arguments = hs_arguments_evaluate(thread_index, 2, parameter_types, initialize);
	if (arguments)
	{
		long result_long;
		boolean comparison;
		real value0;
		real value1;

		switch (parameter_types[0])
		{
		case _hs_type_real:
			HS_EVALUATE_INEQUALITY(((real *)arguments)[0], ((real *)arguments)[1], 0x16b);
			break;
		case _hs_type_long_integer:
			HS_EVALUATE_INEQUALITY((real)arguments[0], (real)arguments[1], 0x16e);
			break;
		default:
			match_assert("c:\\halo\\source\\hs\\hs_library_internal_runtime.h", 0x171,
				parameter_types[0]==_hs_type_short_integer || HS_TYPE_IS_ENUM(parameter_types[0]));

			HS_EVALUATE_INEQUALITY((real)(short)arguments[0], (real)(short)arguments[1], 0x172);
			break;
		}

		result_long = 0;
		*HS_SLOT(boolean, &result_long) = comparison;
		hs_return(thread_index, result_long);
	}

	return;
}

void hs_evaluate_logical(
	short function_index,
	long thread_index,
	boolean initialize)
{
	struct hs_thread_datum *thread = hs_thread_get(thread_index);
	long *expression_index = hs_stack_allocate(thread_index, sizeof(long));
	boolean *value = hs_stack_allocate(thread_index, sizeof(long));
	boolean *result = hs_stack_allocate(thread_index, sizeof(boolean));
	boolean and = function_index==_hs_function_and;
	long result_long;

	match_assert("c:\\halo\\source\\hs\\hs_library_internal_runtime.h", 0xcf,
		function_index==_hs_function_and || function_index==_hs_function_or);

	/* port: none on a stack overflow (hs_stack_overflow) */
	if (!expression_index || !value || !result)
		return;

	if (initialize)
	{
		*expression_index = hs_syntax_get(hs_syntax_get(
			thread->stack->expression_index)->data)->next_node_index;
		*result = and;
	}
	else
	{
		/* port: hs_evaluate wrote a whole slot; a big-endian one keeps its boolean last (HS_SLOT) */
		boolean argument = *HS_SLOT(boolean, value);

		if (and)
			*result = *result && argument;
		else
			*result = *result || argument;
	}

	if (*expression_index!=NONE && *result==and)
	{
		hs_evaluate(thread_index, *expression_index, (long *)value);
		*expression_index = hs_syntax_get(*expression_index)->next_node_index;
	}
	else
	{
		result_long = 0;
		*HS_SLOT(boolean, &result_long) = *result;

		hs_return(thread_index, result_long);
	}

	return;
}

void hs_evaluate_if(
	short function_index,
	long thread_index,
	boolean initialize)
{
	struct hs_thread_datum *thread = hs_thread_get(thread_index);
	long *condition = hs_stack_allocate(thread_index, sizeof(long));
	long *expression_index = hs_stack_allocate(thread_index, sizeof(long));
	long *result = hs_stack_allocate(thread_index, sizeof(long));

	match_assert("c:\\halo\\source\\hs\\hs_library_internal_runtime.h", 0x77,
		function_index==_hs_function_if);

	/* port: none on a stack overflow (hs_stack_overflow) */
	if (!condition || !expression_index || !result)
		return;

	if (initialize)
	{
		*condition = 0;
		*expression_index = NONE;
		hs_evaluate(thread_index, hs_syntax_get(hs_syntax_get(
			thread->stack->expression_index)->data)->next_node_index,
			condition);
	}
	else if (*expression_index==NONE)
	{
		if ((boolean)*condition)
		{
			*expression_index = hs_syntax_get(hs_syntax_get(hs_syntax_get(
				thread->stack->expression_index)->data)->next_node_index)->next_node_index;
		}
		else
		{
			*expression_index = hs_syntax_get(hs_syntax_get(hs_syntax_get(hs_syntax_get(
				thread->stack->expression_index)->data)->next_node_index)->
				next_node_index)->next_node_index;
			if (*expression_index==NONE)
			{
				hs_return(thread_index, 0);

				return;
			}
		}

		HALO2_HS_IF_TAIL(thread, expression_index) hs_evaluate(thread_index, *expression_index, result);
	}
	else
	{
		hs_return(thread_index, *result);
	}

	return;
}

void hs_evaluate_set(
	short function_index,
	long thread_index,
	boolean initialize)
{
	struct hs_thread_datum *thread = hs_thread_get(thread_index);
	long variable_expression_index = hs_syntax_get(hs_syntax_get(
		thread->stack->expression_index)->data)->next_node_index;
	/* port: (none to get when there's no variable) */
	struct hs_syntax_node *variable = variable_expression_index!=NONE ?
		hs_syntax_get(variable_expression_index) :
		NULL;
	short type;
	long global_index;
	if (mcc_hs_parameter_set(thread_index, variable, initialize))
		return;

	/* port: a variable that isn't a global's name ends the thread: its
	index would pick the global (the external one too) written through. Only
	a damaged map's are (the compiler and hs_scenario_functions_check let
	none run) */
	if (!variable ||
		!TEST_FLAG(variable->flags, _hs_syntax_node_primitive_bit) ||
		!TEST_FLAG(variable->flags, _hs_syntax_node_global_bit) ||
		hs_global_get_type((short)variable->data)==_hs_unparsed)
	{
		hs_syntax_error(thread_index);

		return;
	}

	/* port: none on a stack overflow (hs_stack_overflow) */
	if (!hs_stack_allocate(thread_index, sizeof(long)))
		return;
	type = hs_global_get_type((short)variable->data);

	if (initialize)
	{
		if (type==_hs_type_object_list)
			object_list_remove_reference(hs_global_evaluate((short)variable->data));

		if (HS_GLOBAL_DESIGNATOR_IS_EXTERNAL(variable->data))
			global_index = HS_GLOBAL_DESIGNATOR_TO_INDEX((short)variable->data);
		else
			global_index = HS_GLOBAL_DESIGNATOR_TO_INDEX((short)variable->data)+
				hs_external_global_count;

		hs_evaluate(thread_index,
			hs_syntax_get(variable_expression_index)->next_node_index,
			&((struct hs_global_datum *)datum_get(hs_global_data,
				global_index))->value);
	}
	else
	{
		hs_global_reconcile_write((short)variable->data);
		if (type==_hs_type_object_list)
			object_list_add_reference(hs_global_evaluate((short)variable->data));
		/* port: rider_ejection as the map's own scripts set it, which a
		client in another's game keeps (cheats_network_client_enforce); the
		console's sets are the player's, not the map's */
		if (thread->type!=_hs_thread_type_console_command &&
			HS_GLOBAL_DESIGNATOR_IS_EXTERNAL(variable->data))
		{
			void *address = hs_global_external_get(HS_GLOBAL_DESIGNATOR_TO_INDEX((short)variable->data))->address;

			/* (and player_autoaim and player_magnetism, likewise) */
			if (address==&rider_ejection)
				cheats_map_set_rider_ejection(rider_ejection);
			else if (address==&player_autoaim_flag)
				cheats_map_set_player_autoaim(player_autoaim_flag);
			else if (address==&player_magnetism_flag)
				cheats_map_set_player_magnetism(player_magnetism_flag);
		}

		hs_return(thread_index, hs_global_evaluate((short)variable->data));
	}

	return;
}

void hs_evaluate_inspect(
	short function_index,
	long thread_index,
	boolean initialize)
{
	char string[HS_INSPECT_BUFFER_SIZE];
	struct hs_thread_datum *thread = hs_thread_get(thread_index);
	long *value = hs_stack_allocate(thread_index, sizeof(long));

	match_assert("c:\\halo\\source\\hs\\hs_library_internal_runtime.h", 0x2bc,
		function_index==_hs_function_inspect);

	/* port: none on a stack overflow (hs_stack_overflow) */
	if (!value)
		return;

	if (initialize)
	{
		hs_evaluate(thread_index, hs_syntax_get(hs_syntax_get(
			thread->stack->expression_index)->data)->next_node_index,
			value);
	}
	else
	{
		struct hs_syntax_node *expression = hs_syntax_get(hs_syntax_get(hs_syntax_get(
			thread->stack->expression_index)->data)->next_node_index);

		/* port: (the type was checked as the value was evaluated: checked
		again before it picks an inspector) */
		if (hs_type_valid(expression->type) && hs_type_inspectors[expression->type])
		{
			hs_type_inspectors[expression->type](expression->type, *value, string);
			/* (port: a scenario script's inspect is the game's chatter, as
			print is, hs_print) */
			if (terminal_shows(terminal_command_running ? _terminal_message_serious : _terminal_message_chatter))
				console_printf(FALSE, "%s", string);
		}

		hs_return(thread_index, 0);
	}

	return;
}

void hs_evaluate_arithmetic(
	short function_index,
	long thread_index,
	boolean initialize)
{
	struct hs_thread_datum *thread = hs_thread_get(thread_index);
	short *argument_index = hs_stack_allocate(thread_index, sizeof(short));
	long *expression_index = hs_stack_allocate(thread_index, sizeof(long));
	real *value = hs_stack_allocate(thread_index, sizeof(real));
	real *result = hs_stack_allocate(thread_index, sizeof(real));
	long result_long;

	/* port: none on a stack overflow (hs_stack_overflow) */
	if (!argument_index || !expression_index || !value || !result)
		return;

	if (initialize)
	{
		*argument_index = 0;
		*expression_index = hs_syntax_get(hs_syntax_get(
			thread->stack->expression_index)->data)->next_node_index;
	}
	else
	{
		real argument = hs_real_get(value);

		if (*argument_index==0)
		{
			hs_real_set(result, argument);
		}
		else
		{
			/* (the result read where each case reads it, so the Xbox's
			and the desktop's code is as before) */
			switch (function_index)
			{
			case _hs_function_plus:
				hs_real_set(result, hs_real_get(result)+argument);
				break;
			case _hs_function_minus:
				hs_real_set(result, hs_real_get(result)-argument);
				break;
			case _hs_function_times:
				hs_real_set(result, hs_real_get(result)*argument);
				break;
			case _hs_function_divide:
				hs_real_set(result, hs_real_get(result)/argument);
				break;
			case _hs_function_min:
				hs_real_set(result, MIN(hs_real_get(result), argument));
				break;
			case _hs_function_max:
				hs_real_set(result, MAX(hs_real_get(result), argument));
				break;
			default:
				display_assert(NULL, "c:\\halo\\source\\hs\\hs_library_internal_runtime.h", 0x111, TRUE);
				system_exit(-1);
				break;
			}
		}

		*argument_index += 1;
	}

	if (*expression_index!=NONE)
	{
		hs_evaluate(thread_index, *expression_index, (long *)value);
		*expression_index = hs_syntax_get(*expression_index)->next_node_index;
	}
	else
	{
		*(real *)&result_long = hs_real_get(result);

		hs_return(thread_index, result_long);
	}

	return;
}

void hs_evaluate_object_cast_up(
	short function_index,
	long thread_index,
	boolean initialize)
{
	struct hs_thread_datum *thread = hs_thread_get(thread_index);
	long *object_index = hs_stack_allocate(thread_index, sizeof(long));

	match_assert("c:\\halo\\source\\hs\\hs_library_internal_runtime.h", 0x2dc,
		function_index>=_hs_function_object_to_unit &&
		function_index<=_hs_function_object_to_unit);

	/* port: none on a stack overflow (hs_stack_overflow) */
	if (!object_index)
		return;

	if (initialize)
	{
		hs_evaluate(thread_index, hs_syntax_get(hs_syntax_get(
			thread->stack->expression_index)->data)->next_node_index, object_index);
	}
	else if (*object_index!=NONE)
	{
		/* port: an object a script kept after it was deleted casts to
		none, as a none object does, rather than halting the game
		(#1829); a live object is cast as before */
		struct object_datum *object = object_try_and_get(*object_index);
		short object_type = function_index-_hs_function_inspect;

		if (!object)
		{
			hs_return(thread_index, NONE);
		}
		else if (TEST_FLAG((short)hs_object_type_masks[object_type], object->object.type))
		{
			hs_return(thread_index, *object_index);
		}
		else
		{
			error(_error_silent, "attempt to convert object %s to type %s",
				tag_get_name(object->definition_index),
				hs_type_names[object_type+_hs_type_object]);
			hs_return(thread_index, NONE);
		}
	}
	else
	{
		hs_return(thread_index, NONE);
	}

	return;
}

void hs_evaluate_begin_random(
	short function_index,
	long thread_index,
	boolean initialize)
{
	struct hs_thread_datum *thread = hs_thread_get(thread_index);
	short *argument_count = hs_stack_allocate(thread_index, sizeof(short));
	long *evaluated = hs_stack_allocate(thread_index, sizeof(long));
	long *result = hs_stack_allocate(thread_index, sizeof(long));
	short random;
	short index;

	match_assert("c:\\halo\\source\\hs\\hs_library_internal_runtime.h", 0x45,
		function_index==_hs_function_begin_random);

	/* port: none on a stack overflow (hs_stack_overflow) */
	if (!argument_count || !evaluated || !result)
		return;

	if (initialize)
	{
		long expression_index = hs_syntax_get(hs_syntax_get(
			thread->stack->expression_index)->data)->next_node_index;

		*argument_count = 0;
		while (expression_index!=NONE)
		{
			expression_index = hs_syntax_get(expression_index)->next_node_index;
			*argument_count += 1;
		}

		/* port: one long holds LONG_BITS choices, so a list of that
		many fits the mask this function already allocates */
		match_assert("c:\\halo\\source\\hs\\hs_library_internal_runtime.h", 0x50,
			*argument_count<=LONG_BITS);

		csmemset(evaluated, 0, BIT_VECTOR_SIZE_IN_BYTES(*argument_count));
	}

	random = random_range(0, *argument_count);
	for (index = 0; index<*argument_count; index++)
	{
		short choice = (short)((random+index)%*argument_count);

		if (!BIT_VECTOR_TEST_FLAG(evaluated, choice))
		{
			hs_evaluate(thread_index, hs_syntax_nth(hs_syntax_get(hs_syntax_get(
				thread->stack->expression_index)->data)->next_node_index, choice), result);
			BIT_VECTOR_SET_FLAG(evaluated, choice, TRUE);

			break;
		}
	}

	if (index==*argument_count)
		hs_return(thread_index, *result);

	return;
}

void hs_evaluate_debug_string(
	short function_index,
	long thread_index,
	boolean initialize)
{
	struct hs_thread_datum *thread = hs_thread_get(thread_index);
	long *expression_index = hs_stack_allocate(thread_index, sizeof(long));
	long *argument_count = hs_stack_allocate(thread_index, sizeof(long));
	char const **arguments = hs_stack_allocate(thread_index,
		MAXIMUM_HS_DEBUG_STRING_ARGUMENTS*sizeof(char const *));

	match_assert("c:\\halo\\source\\hs\\hs_library_internal_runtime.h", 0x304,
		(function_index>=_hs_function_debug_string__first) &&
		(function_index<=_hs_function_debug_string__last));

	/* port: none on a stack overflow (hs_stack_overflow) */
	if (!expression_index || !argument_count || !arguments)
		return;

	if (initialize)
	{
		*expression_index = hs_syntax_get(hs_syntax_get(
			thread->stack->expression_index)->data)->next_node_index;
		*argument_count = 0;
		csmemset((void *)arguments, 0,
			MAXIMUM_HS_DEBUG_STRING_ARGUMENTS*sizeof(char const *));
	}

	if (*expression_index!=NONE && *argument_count<MAXIMUM_HS_DEBUG_STRING_ARGUMENTS)
	{
		long argument;

		hs_evaluate(thread_index, *expression_index, &argument);
		*expression_index = hs_syntax_get(*expression_index)->next_node_index;
#ifdef HALO_ADDRESS_TRANSLATED
		arguments[*argument_count] = xbox_pointer(argument);
#else
		arguments[*argument_count] = (char const *)argument;
#endif
		*argument_count += 1;
	}
	else
	{
		hs_debug_string_procedure procedure;

		switch (function_index)
		{
		case _hs_function_debug_string__ai_debug_communication_suppress:
			procedure = ai_debug_communication_suppress;
			break;
		case _hs_function_debug_string__ai_debug_communication_ignore:
			procedure = ai_debug_communication_ignore;
			break;
		case _hs_function_debug_string__ai_debug_communication_focus:
			procedure = ai_debug_communication_focus;
			break;
		default:
			display_assert(NULL, "c:\\halo\\source\\hs\\hs_library_internal_runtime.h", 0x330, TRUE);
			system_exit(-1);
			procedure = NULL;
			break;
		}

		if (procedure)
			procedure(*argument_count, arguments);

		hs_return(thread_index, NONE);
	}

	return;
}

void hs_evaluate_sleep_until(
	short function_index,
	long thread_index,
	boolean initialize)
{
	struct hs_thread_datum *thread = hs_thread_get(thread_index);
	long *condition = hs_stack_allocate(thread_index, sizeof(long));
	long *ticks = hs_stack_allocate(thread_index, sizeof(long));
	long *timeout = hs_stack_allocate(thread_index, sizeof(long));
	long *start_time = hs_stack_allocate(thread_index, sizeof(long));
	short *argument_index = hs_stack_allocate(thread_index, sizeof(short));
	long expression_index = hs_syntax_get(hs_syntax_get(hs_syntax_get(
		thread->stack->expression_index)->data)->next_node_index)->next_node_index;

	match_assert("c:\\halo\\source\\hs\\hs_library_internal_runtime.h", 0x1e5,
		function_index==_hs_function_sleep_until);

	/* port: none on a stack overflow (hs_stack_overflow) */
	if (!condition || !ticks || !timeout || !start_time || !argument_index)
		return;

	if (initialize)
	{
		*HS_SLOT(boolean, condition) = FALSE;
		*start_time = game_time_get();
		*argument_index = 0;
		*HS_SLOT(short, ticks) = 30;
		*timeout = NONE;

		if (expression_index!=NONE)
		{
			hs_evaluate(thread_index, expression_index, ticks);

			return;
		}
	}

	if (*argument_index==0)
	{
		*argument_index = 1;
		if (expression_index!=NONE)
		{
			long timeout_expression_index =
				hs_syntax_get(expression_index)->next_node_index;

			if (timeout_expression_index!=NONE)
			{
				hs_evaluate(thread_index, timeout_expression_index, timeout);

				return;
			}
		}
	}

	if (*argument_index==1)
	{
		if ((boolean)*condition ||
			(*timeout!=NONE && game_time_get()>=*timeout+*start_time))
		{
			hs_return(thread_index, 0);
		}
		else
		{
			hs_evaluate(thread_index, hs_syntax_get(hs_syntax_get(
				thread->stack->expression_index)->data)->next_node_index,
				condition);

			thread->sleep_until = game_time_get()+MAX(1, (short)*ticks);
			if (*timeout!=NONE)
			{
				thread->sleep_until = MIN(*timeout+*start_time, thread->sleep_until);
			}
#ifdef HALO_CONSOLE_SCRIPT_WAIT_LOG
			/* port: a wait of 2 minutes or more, said at the first check
			past it (halo_console_features.h) */
			{
				long waited = game_time_get() - *start_time;

				if (waited >= HS_SCRIPT_WAIT_LOG_TICKS && waited - MAX(1, (short)*ticks) < HS_SCRIPT_WAIT_LOG_TICKS)
					error(_error_silent, "script %s: waiting %ld s in one sleep_until (tick %ld)",
						hs_thread_format(thread_index), waited / 30, (long)game_time_get());
			}
#endif
		}
	}

	return;
}

void hs_evaluate_sleep(
	short function_index,
	long thread_index,
	boolean initialize)
{
	struct hs_thread_datum *thread = hs_thread_get(thread_index);
	long *ticks = hs_stack_allocate(thread_index, sizeof(long));
	long *script_index = hs_stack_allocate(thread_index, sizeof(long));
	short *argument_index = hs_stack_allocate(thread_index, sizeof(short));
	long sleep_thread_index = thread_index;

	match_assert("c:\\halo\\source\\hs\\hs_library_internal_runtime.h", 0x189,
		function_index==_hs_function_sleep);

	/* port: none on a stack overflow (hs_stack_overflow) */
	if (!ticks || !script_index || !argument_index)
		return;

	if (initialize)
	{
		hs_evaluate(thread_index, hs_syntax_get(hs_syntax_get(
			thread->stack->expression_index)->data)->next_node_index, ticks);
		*argument_index = 0;
	}
	else
	{
		if (*argument_index==0)
		{
			long expression_index = hs_syntax_get(hs_syntax_get(hs_syntax_get(
				thread->stack->expression_index)->data)->next_node_index)->next_node_index;

			*argument_index += 1;
			if (expression_index!=NONE)
			{
				hs_evaluate(thread_index, expression_index, script_index);

				return;
			}

			*script_index = NONE;
		}

		if (*argument_index!=0)
		{
			short sleep_ticks = (short)*ticks;

			if (sleep_ticks!=0)
			{
				if ((short)*script_index!=NONE)
					sleep_thread_index = hs_find_thread_by_script((short)*script_index);

				if (sleep_thread_index!=NONE)
				{
					struct hs_thread_datum *sleep_thread = hs_thread_get(sleep_thread_index);
					long sleep_until;

					if (sleep_ticks<0)
						sleep_until = HALO2_HS_SLEEP_NEGATIVE(NONE-1);
					else
						sleep_until = game_time_get()+sleep_ticks;

					if (sleep_thread->sleep_until!=NONE)
					{
						if (sleep_thread_index!=thread_index &&
							!TEST_FLAG(sleep_thread->flags, _hs_thread_sleeping_bit))
						{
							SET_FLAG(sleep_thread->flags, _hs_thread_sleeping_bit, TRUE);
							sleep_thread->previous_sleep_until = sleep_thread->sleep_until;
						}

						hs_thread_get(sleep_thread_index)->sleep_until = sleep_until;
					}
				}
			}

			hs_return(thread_index, 0);
		}
	}

	return;
}

#ifdef HALO_CONSOLE_CHECKPOINT_TRACE
/* port: a test build's trace of one script into the log
(--console-checkpoint-trace, warthog-xbox #84): each time its thread runs,
the functions and scripts it calls, and when it sleeps until. A run that
calls the same as the one before (a sleep_until testing its condition) is
counted, not said again, so the lines show where the script moves on */
#ifndef HALO_CONSOLE_SCRIPT_TRACE
#define HALO_CONSOLE_SCRIPT_TRACE "mission_shoot"
#endif

static char hs_trace_run[480];
static char hs_trace_last[480];
static long hs_trace_repeats;
static long hs_trace_lines;

static boolean hs_trace_script(
	struct hs_script const *script)
{
	return script && !strncmp(script->name, HALO_CONSOLE_SCRIPT_TRACE, sizeof(script->name));
}

static void hs_trace_call(
	char const *name)
{
	size_t used = strlen(hs_trace_run);
	size_t length;

	if (!name)
		name = "?";
	length = strlen(name);
	/* (what doesn't fit is left out) */
	if (used + length + 2 < sizeof(hs_trace_run))
	{
		if (used)
			hs_trace_run[used++] = ' ';
		memcpy(hs_trace_run + used, name, length + 1);
	}
}

static void hs_trace_end(
	struct hs_script const *script,
	long sleep_until)
{
	if (!strcmp(hs_trace_run, hs_trace_last))
	{
		hs_trace_repeats++;
	}
	else if (hs_trace_lines < 200)
	{
		hs_trace_lines++;
		if (hs_trace_repeats)
			error(_error_silent, "script %.32s: (the run before ran %ld more times)", script->name, hs_trace_repeats);
		error(_error_silent, "script %.32s, tick %ld: %s; sleeps until %ld", script->name, (long)game_time_get(),
			hs_trace_run[0] ? hs_trace_run : "(nothing called)", sleep_until);
		strcpy(hs_trace_last, hs_trace_run);
		hs_trace_repeats = 0;
	}
	hs_trace_run[0] = 0;
}
#endif

static void hs_thread_main(
	long thread_index)
{
	struct hs_thread_datum *thread = hs_thread_get(thread_index);
	struct hs_script *script = NULL;
	long *root_result;
#ifdef HALO_CONSOLE_CHECKPOINT_TRACE
	boolean traced;
#endif

	hs_runtime_globals.executing_thread_index = (short)thread_index;
	if (thread->type==_hs_thread_type_script)
	{
		/* port: a corrupted thread's script index halted the whole game from
	   the assert inside tag_block_get_element (observed on a10 with the
	   sound cache under pressure); drop the bad thread and keep running */
		if (thread->script_index<0 ||
			thread->script_index>=global_scenario_get()->hs_scripts.count)
		{
			error(_error_silent, "hs thread #%08lX has a bad script index #%08lX; dropping it",
				(unsigned long)thread_index, (unsigned long)thread->script_index);
			thread->type = _hs_thread_type_console_command;
			thread->script_index = NONE;
			thread->sleep_until = 0;
			thread->stack = (struct hs_stack_frame *)thread->stack_data;
			thread->stack->previous = NULL;
			thread->stack->size = 0;
			thread->stack->expression_index = NONE;
			hs_thread_delete(thread_index);
			hs_runtime_globals.executing_thread_index = NONE;
			return;
		}
		script = TAG_BLOCK_GET_ELEMENT(
			&global_scenario_get()->hs_scripts,
			thread->script_index,
			struct hs_script);
		match_hs_assert("c:\\halo\\SOURCE\\hs\\hs_runtime.c", 0x2ba, thread_index,
			script->script_type!=_hs_script_static &&
			script->script_type!=_hs_script_stub,
			"found a static script at toplevel.");
		/* port: a script that doesn't run (hs_scenario_functions_check)
		gets no thread; one a saved game brings back sleeps for good */
		if (hs_scenario_script_disabled((short)thread->script_index))
		{
			thread->sleep_until = NONE;
			hs_runtime_globals.executing_thread_index = NONE;

			return;
		}
	}

#ifdef HALO_CONSOLE_CHECKPOINT_TRACE
	traced = hs_trace_script(script);
	if (traced)
		hs_trace_run[0] = 0;
#endif
	match_hs_assert("c:\\halo\\SOURCE\\hs\\hs_runtime.c", 0x2bd, thread_index,
		valid_thread(thread), "corrupted stack.");

	thread->sleep_until = 0;
	/* port: a thread with nothing on its stack that is no script's has
	nothing to run: it is let go, and logged, where the assert below stopped
	the game (hs_runtime_evaluate no longer leaves one) */
	if (thread->stack==(struct hs_stack_frame *)thread->stack_data && !script)
	{
		error(_error_silent, "hs thread %s #%08lX has nothing to run; dropping it",
			hs_thread_format(thread_index), (unsigned long)thread_index);
		if (thread->type==_hs_thread_type_console_command)
			hs_thread_delete(thread_index);
		else
			thread->sleep_until = NONE;
		hs_runtime_globals.executing_thread_index = NONE;

		return;
	}
	if (thread->stack==(struct hs_stack_frame *)thread->stack_data)
	{
		match_assert("c:\\halo\\SOURCE\\hs\\hs_runtime.c", 0x2c3, script);

		thread->stack->size = 0; HALO2_HS_SCRIPT_START(script);
		/* port: (the base frame, just emptied, has room) */
		root_result = hs_stack_allocate(thread_index, sizeof(long));
		if (root_result)
			hs_evaluate(thread_index, script->root_expression_index, root_result);
	}

	while (thread->stack!=(struct hs_stack_frame *)thread->stack_data &&
		thread->sleep_until>=0 &&
		(!game_in_progress() || thread->sleep_until<=game_time_get()) &&
		hs_runtime_globals.initialized)
	{
		struct hs_syntax_node *expression = hs_syntax_get(thread->stack->expression_index);
		boolean initialize = TEST_FLAG(thread->flags, _hs_thread_in_function_call_bit);
		long index_count;

		thread->stack->size = 0;
		SET_FLAG(thread->flags, _hs_thread_in_function_call_bit, FALSE);

		/* port: a function or script that isn't there isn't called, and the
		thread is ended. hs_evaluate pushes only nodes whose index was
		checked, but this index picks a function pointer */
		index_count = TEST_FLAG(expression->flags, _hs_syntax_node_script_bit) ?
			global_scenario_get()->hs_scripts.count :
			hs_function_count();
		{
			if (!TEST_FLAG(expression->flags, _hs_syntax_node_script_bit) &&
				(mcc_script_function(expression->index) || lua_scripting_hs_function(expression->index) || HALO2_HS_FUNCTION_VALID(expression->index)))
			{
				index_count = expression->index + 1;
			}
		}
		if (expression->index<0 || expression->index>=index_count)
		{
			hs_syntax_error(thread_index);
		}
		else if (!TEST_FLAG(expression->flags, _hs_syntax_node_script_bit))
		{
			struct hs_function_definition *function = hs_function_get(expression->index);

			match_assert("c:\\halo\\SOURCE\\hs\\hs_runtime.c", 0x2d8, function->evaluate);

#ifdef HALO_CONSOLE_CHECKPOINT_TRACE
			if (traced && initialize)
				hs_trace_call(function->name);
#endif
			/* port: MCC may release a completed conditional frame before
			entering its selected branch; legacy evaluation is unchanged. */
			if (!mcc_hs_if_tail(expression->index, thread_index, initialize))
				function->evaluate(
					expression->index,
					thread_index,
					initialize);
		}
		else
		{
#ifdef HALO_CONSOLE_CHECKPOINT_TRACE
			if (traced && initialize)
				hs_trace_call(TAG_BLOCK_GET_ELEMENT(&global_scenario_get()->hs_scripts, expression->index,
					struct hs_script)->name);
#endif
			hs_script_evaluate(expression->index, thread_index, initialize);
		}

		/* port: a stack overflow (hs_stack_overflow) ends the thread: its
		frames are let go, and a script's thread doesn't run again */
		if (TEST_FLAG(thread->flags, _hs_thread_stack_overflow_bit))
		{
			mcc_hs_release_thread(thread_index);
			thread->stack = (struct hs_stack_frame *)thread->stack_data;
			thread->flags = 0;
			thread->sleep_until = thread->type==_hs_thread_type_script ? NONE : 0;
		}
	}

	if (thread->stack==(struct hs_stack_frame *)thread->stack_data)
	{
		if (thread->type==_hs_thread_type_script)
		{
			if (script->script_type==_hs_script_startup ||
				script->script_type==_hs_script_dormant)
			{
				thread->sleep_until = NONE; HALO2_HS_SCRIPT_END(thread_index, script);
			}
		}
		else if (thread->type==_hs_thread_type_console_command)
		{
			hs_thread_delete(thread_index);
		}
	}

#ifdef HALO_CONSOLE_CHECKPOINT_TRACE
	if (traced)
		hs_trace_end(script, thread->sleep_until);
#endif
	hs_runtime_globals.executing_thread_index = NONE;

	return;
}

static void hs_script_evaluate(
	short script_index,
	long thread_index,
	boolean initialize)
{
	if (mcc_hs_script_evaluate(script_index, thread_index, initialize))
		return;
	struct hs_script *script = TAG_BLOCK_GET_ELEMENT(
		&global_scenario_get()->hs_scripts,
		script_index,
		struct hs_script);
	struct hs_thread_datum *thread = hs_thread_get(thread_index);
	long *result = hs_stack_allocate(thread_index, sizeof(long));

	/* port: none on a stack overflow (hs_stack_overflow) */
	if (!result)
		return;

	/* port: a static script that calls a function a map's scripts may not
	isn't evaluated: it returns its type's default
	(hs_scenario_functions_check) */
	if (hs_scenario_script_disabled(script_index))
		hs_return(thread_index, hs_type_default_value(script->return_type));
	else if (initialize)
		hs_evaluate(thread_index, script->root_expression_index, result);
	else
		hs_return(thread_index, *result);

	return;
}

static long hs_type_default_value(
	short type)
{
	union
	{
		real real_value;
		long long_value;
	} real_default;

	switch (type)
	{
	case _hs_type_void:
		return 0;
	case _hs_type_boolean:
		return _hs_type_boolean_default;
	case _hs_type_real:
		real_default.real_value = _hs_type_real_default;
		return real_default.long_value;
	case _hs_type_short_integer:
		return _hs_type_short_integer_default;
	case _hs_type_long_integer:
		return _hs_type_long_integer_default;
	case _hs_type_string:
#ifdef HALO_64BIT
	{
		/* (a string value is an Xbox address: an empty string there) */
		static char *empty_string;

		if (!empty_string)
			empty_string = malloc(1);
		if (!empty_string)
			return 0;
		empty_string[0] = 0;
		return (long)xbox_address(empty_string);
	}
#else
		return (long)_hs_type_string_default;
#endif
	default:
		/* (the rest's defaults, hs.c's _hs_type_*_default, are all NONE) */
		return NONE;
	}
}

static void *hs_stack_allocate(
	long thread_index,
	long size)
{
	struct hs_thread_datum *thread = hs_thread_get(thread_index);
	struct hs_stack_frame *frame = thread->stack;
	void *result;

	match_hs_assert("c:\\halo\\SOURCE\\hs\\hs_runtime.c", 0x37d, thread_index,
		valid_thread(thread), "corrupted stack.");
	match_hs_assert("c:\\halo\\SOURCE\\hs\\hs_runtime.c", 0x37e, thread_index,
		size, "attempt to allocate zero space from the stack.");
	/* port: MCC uses its own bound; Xbox/CE keep the inline stack limit. */
	match_hs_assert("c:\\halo\\SOURCE\\hs\\hs_runtime.c", 0x37f, thread_index,
		frame->data+frame->size+size<=mcc_hs_stack_end(thread),
		"stack overflow.");

	/* port: none past the thread's stack (hs_stack_overflow); the caller
	returns on NULL */
	if (size<0 ||
		size>mcc_hs_stack_end(thread)-(frame->data+frame->size) ||
		TEST_FLAG(thread->flags, _hs_thread_stack_overflow_bit))
	{
		hs_stack_overflow(thread_index);

		return NULL;
	}

#ifdef HS_ALIGNED_STACK
	/* port: allocations start on 4 bytes (HS_ALIGNED_STACK: a script's
	arithmetic put its reals after a short); the Xbox's layout is kept
	elsewhere */
	{
		long padding = (long)(-(long)(size_t)(frame->data+frame->size) & 3);

		if (padding &&
			size+padding>mcc_hs_stack_end(thread)-(frame->data+frame->size))
		{
			hs_stack_overflow(thread_index);

			return NULL;
		}
		frame->size += (short)padding;
	}
#endif

	result = frame->data+frame->size;
	frame->size += (short)size;

	return result;
}

static void hs_evaluate(
	long thread_index,
	long expression_index,
	long *destination)
{
	struct hs_thread_datum *thread = hs_thread_get(thread_index);
	struct hs_syntax_node *expression = hs_syntax_get(expression_index);

	match_hs_assert("c:\\halo\\SOURCE\\hs\\hs_runtime.c", 0x2ff, thread_index,
		valid_thread(thread), "corrupted stack.");
	match_assert("c:\\halo\\SOURCE\\hs\\hs_runtime.c", 0x300, destination);

	/* port: only a node with a value's type is evaluated. Those are the
	ones hs_compile_postprocess checked: their function or script index, and
	the type a constant or global casts from. A node that isn't there, or a
	function's name (left unchecked, and never in a value's place in the
	shipped maps), comes only from a damaged map: the thread is ended */
	if (!expression || !hs_type_valid(expression->type))
	{
		hs_syntax_error(thread_index);

		return;
	}
	if (mcc_hs_parameter_evaluate(thread_index, expression, destination))
		return;

	if (TEST_FLAG(hs_syntax_get(expression_index)->flags, _hs_syntax_node_primitive_bit))
	{
		if (TEST_FLAG(expression->flags, _hs_syntax_node_global_bit))
		{
			*destination = hs_cast(
				thread_index,
				hs_global_get_type((short)expression->data),
				expression->type,
				hs_global_evaluate((short)expression->data));
		}
		else
		{
			*destination = hs_cast(
				thread_index,
				expression->index,
				expression->type,
				expression->data);
		}
	}
	else if (hs_scenario_node_skipped(expression_index))
	{
		/* port: a call or set a map's scripts may not make returns its
		type's default, and the script goes on (hs_scenario_functions_check) */
		*destination = hs_type_default_value(expression->type);
	}
	else
	{
		thread->stack->result = destination;
		/* port: not pushed on a stack overflow (hs_stack_overflow) */
		if (hs_stack_push(thread_index))
		{
			SET_FLAG(thread->flags, _hs_thread_in_function_call_bit, TRUE);
			thread->stack->expression_index = expression_index; HALO2_HS_CALL(expression_index);
		}
	}

	return;
}

static void hs_global_reconcile_read(
	word global_designator)
{
	struct hs_global_datum *global;
	struct hs_external_global_definition *external;

	/* port: MCC's scenario-local speed global reflects its authoritative clock. */
	mcc_hs_speed_reconcile(global_designator, FALSE);

	if (HS_GLOBAL_DESIGNATOR_IS_EXTERNAL(global_designator))
	{
		long global_index;

		/* the general external/internal index test, repeated inside the external arm, is original (the debug build keeps it) */
		if (HS_GLOBAL_DESIGNATOR_IS_EXTERNAL(global_designator))
			global_index = HS_GLOBAL_DESIGNATOR_TO_INDEX(global_designator);
		else
			global_index = HS_GLOBAL_DESIGNATOR_TO_INDEX(global_designator)+
				hs_external_global_count;
		global = datum_get(hs_global_data, global_index);
		external = hs_global_external_get(
			HS_GLOBAL_DESIGNATOR_TO_INDEX(global_designator));

		switch (hs_global_get_type(global_designator))
		{
		case _hs_type_boolean:
			*HS_SLOT(boolean, &global->value) = external->address
				? *(boolean *)external->address
				: _hs_type_boolean_default;
			break;
		case _hs_type_real:
			*(real *)&global->value = external->address
				? hs_real_get(external->address)
				: _hs_type_real_default;
			break;
		case _hs_type_short_integer:
			*HS_SLOT(short, &global->value) = external->address
				? *(short *)external->address
				: _hs_type_short_integer_default;
			break;
		case _hs_type_long_integer:
			global->value = external->address
				? *(long *)external->address
				: _hs_type_long_integer_default;
			break;
		case _hs_type_string:
			*(char const **)&global->value = external->address
				? *(char const * *)external->address
				: _hs_type_string_default;
			break;
		case _hs_type_script:
			*HS_SLOT(short, &global->value) = external->address
				? *(short *)external->address
				: _hs_type_script_default;
			break;
		case _hs_type_trigger_volume:
			*HS_SLOT(short, &global->value) = external->address
				? *(short *)external->address
				: _hs_type_trigger_volume_default;
			break;
		case _hs_type_cutscene_flag:
			*HS_SLOT(short, &global->value) = external->address
				? *(short *)external->address
				: _hs_type_cutscene_flag_default;
			break;
		case _hs_type_cutscene_camera_point:
			*HS_SLOT(short, &global->value) = external->address
				? *(short *)external->address
				: _hs_type_cutscene_camera_point_default;
			break;
		case _hs_type_cutscene_title:
			*HS_SLOT(short, &global->value) = external->address
				? *(short *)external->address
				: _hs_type_cutscene_title_default;
			break;
		case _hs_type_cutscene_recording:
			*HS_SLOT(short, &global->value) = external->address
				? *(short *)external->address
				: _hs_type_cutscene_recording_default;
			break;
		case _hs_type_device_group:
			*HS_SLOT(short, &global->value) = external->address
				? *(short *)external->address
				: _hs_type_device_group_default;
			break;
		case _hs_type_ai:
			global->value = external->address
				? *(long *)external->address
				: _hs_type_ai_default;
			break;
		case _hs_type_ai_command_list:
			*HS_SLOT(short, &global->value) = external->address
				? *(short *)external->address
				: _hs_type_ai_command_list_default;
			break;
		case _hs_type_starting_profile:
			*HS_SLOT(short, &global->value) = external->address
				? *(short *)external->address
				: _hs_type_starting_profile_default;
			break;
		case _hs_type_conversation:
			*HS_SLOT(short, &global->value) = external->address
				? *(short *)external->address
				: _hs_type_conversation_default;
			break;
		case _hs_type_navpoint:
			*HS_SLOT(short, &global->value) = external->address
				? *(short *)external->address
				: _hs_type_navpoint_default;
			break;
		case _hs_type_hud_message:
			*HS_SLOT(short, &global->value) = external->address
				? *(short *)external->address
				: _hs_type_hud_message_default;
			break;
		case _hs_type_object_list:
			global->value = external->address
				? *(long *)external->address
				: _hs_type_object_list_default;
			break;
		case _hs_type_sound:
			global->value = external->address
				? *(long *)external->address
				: _hs_type_sound_default;
			break;
		case _hs_type_effect:
			global->value = external->address
				? *(long *)external->address
				: _hs_type_effect_default;
			break;
		case _hs_type_damage:
			global->value = external->address
				? *(long *)external->address
				: _hs_type_damage_default;
			break;
		case _hs_type_looping_sound:
			global->value = external->address
				? *(long *)external->address
				: _hs_type_looping_sound_default;
			break;
		case _hs_type_animation_graph:
			global->value = external->address
				? *(long *)external->address
				: _hs_type_animation_graph_default;
			break;
		case _hs_type_actor_variant:
			global->value = external->address
				? *(long *)external->address
				: _hs_type_actor_variant_default;
			break;
		case _hs_type_damage_effect:
			global->value = external->address
				? *(long *)external->address
				: _hs_type_damage_effect_default;
			break;
		case _hs_type_object_definition:
			global->value = external->address
				? *(long *)external->address
				: _hs_type_object_definition_default;
			break;
		case _hs_type_enum_game_difficulty:
			*HS_SLOT(short, &global->value) = external->address
				? *(short *)external->address
				: _hs_type_enum_game_difficulty_default;
			break;
		case _hs_type_enum_team:
			*HS_SLOT(short, &global->value) = external->address
				? *(short *)external->address
				: _hs_type_enum_team_default;
			break;
		case _hs_type_enum_ai_default_state:
			*HS_SLOT(short, &global->value) = external->address
				? *(short *)external->address
				: _hs_type_enum_ai_default_state_default;
			break;
		case _hs_type_enum_actor_type:
			*HS_SLOT(short, &global->value) = external->address
				? *(short *)external->address
				: _hs_type_enum_actor_type_default;
			break;
		case _hs_type_enum_hud_corner:
			*HS_SLOT(short, &global->value) = external->address
				? *(short *)external->address
				: _hs_type_enum_hud_corner_default;
			break;
		case _hs_type_object:
			global->value = external->address
				? *(long *)external->address
				: _hs_type_object_default;
			break;
		case _hs_type_unit:
			global->value = external->address
				? *(long *)external->address
				: _hs_type_unit_default;
			break;
		case _hs_type_vehicle:
			global->value = external->address
				? *(long *)external->address
				: _hs_type_vehicle_default;
			break;
		case _hs_type_weapon:
			global->value = external->address
				? *(long *)external->address
				: _hs_type_weapon_default;
			break;
		case _hs_type_device:
			global->value = external->address
				? *(long *)external->address
				: _hs_type_device_default;
			break;
		case _hs_type_scenery:
			global->value = external->address
				? *(long *)external->address
				: _hs_type_scenery_default;
			break;
		case _hs_type_object_name:
			*HS_SLOT(short, &global->value) = external->address
				? *(short *)external->address
				: _hs_type_object_name_default;
			break;
		default:
			display_assert(NULL, "c:\\halo\\SOURCE\\hs\\hs_runtime.c", 0x638, TRUE);
			system_exit(-1);
			break;
		}
	}

	return;
}

static void hs_global_reconcile_write(
	word global_designator)
{
	struct hs_global_datum *global;
	struct hs_external_global_definition *external;
	real value;

	/* port: MCC speed writes cannot change a client's local clock. */
	mcc_hs_speed_reconcile(global_designator, TRUE);

	if (HS_GLOBAL_DESIGNATOR_IS_EXTERNAL(global_designator))
	{
		long global_index;

		/* the general external/internal index test, repeated inside the external arm, is original (the debug build keeps it) */
		if (HS_GLOBAL_DESIGNATOR_IS_EXTERNAL(global_designator))
			global_index = HS_GLOBAL_DESIGNATOR_TO_INDEX(global_designator);
		else
			global_index = HS_GLOBAL_DESIGNATOR_TO_INDEX(global_designator)+
				hs_external_global_count;
		global = datum_get(hs_global_data, global_index);
		external = hs_global_external_get(
			HS_GLOBAL_DESIGNATOR_TO_INDEX(global_designator));

		switch (hs_global_get_type(global_designator))
		{
		case _hs_type_boolean:
			if (external->address)
				*(boolean *)external->address = (boolean)global->value;
			break;
		case _hs_type_real:
			value = *(real *)&global->value;
			if (external->address)
				hs_real_set(external->address, value);
			break;
		case _hs_type_short_integer:
			if (external->address)
				*(short *)external->address = (short)global->value;
			break;
		case _hs_type_long_integer:
			if (external->address)
				*(long *)external->address = global->value;
			break;
		case _hs_type_string:
			if (external->address)
				*(char const **)external->address = (char const *)xbox_pointer(global->value);
			break;
		case _hs_type_script:
			if (external->address)
				*(short *)external->address = (short)global->value;
			break;
		case _hs_type_trigger_volume:
			if (external->address)
				*(short *)external->address = (short)global->value;
			break;
		case _hs_type_cutscene_flag:
			if (external->address)
				*(short *)external->address = (short)global->value;
			break;
		case _hs_type_cutscene_camera_point:
			if (external->address)
				*(short *)external->address = (short)global->value;
			break;
		case _hs_type_cutscene_title:
			if (external->address)
				*(short *)external->address = (short)global->value;
			break;
		case _hs_type_cutscene_recording:
			if (external->address)
				*(short *)external->address = (short)global->value;
			break;
		case _hs_type_device_group:
			if (external->address)
				*(short *)external->address = (short)global->value;
			break;
		case _hs_type_ai:
			if (external->address)
				*(long *)external->address = global->value;
			break;
		case _hs_type_ai_command_list:
			if (external->address)
				*(short *)external->address = (short)global->value;
			break;
		case _hs_type_starting_profile:
			if (external->address)
				*(short *)external->address = (short)global->value;
			break;
		case _hs_type_conversation:
			if (external->address)
				*(short *)external->address = (short)global->value;
			break;
		case _hs_type_navpoint:
			if (external->address)
				*(short *)external->address = (short)global->value;
			break;
		case _hs_type_hud_message:
			if (external->address)
				*(short *)external->address = (short)global->value;
			break;
		case _hs_type_object_list:
			if (external->address)
				*(long *)external->address = global->value;
			break;
		case _hs_type_sound:
			if (external->address)
				*(long *)external->address = global->value;
			break;
		case _hs_type_effect:
			if (external->address)
				*(long *)external->address = global->value;
			break;
		case _hs_type_damage:
			if (external->address)
				*(long *)external->address = global->value;
			break;
		case _hs_type_looping_sound:
			if (external->address)
				*(long *)external->address = global->value;
			break;
		case _hs_type_animation_graph:
			if (external->address)
				*(long *)external->address = global->value;
			break;
		case _hs_type_actor_variant:
			if (external->address)
				*(long *)external->address = global->value;
			break;
		case _hs_type_damage_effect:
			if (external->address)
				*(long *)external->address = global->value;
			break;
		case _hs_type_object_definition:
			if (external->address)
				*(long *)external->address = global->value;
			break;
		case _hs_type_enum_game_difficulty:
			if (external->address)
				*(short *)external->address = (short)global->value;
			break;
		case _hs_type_enum_team:
			if (external->address)
				*(short *)external->address = (short)global->value;
			break;
		case _hs_type_enum_ai_default_state:
			if (external->address)
				*(short *)external->address = (short)global->value;
			break;
		case _hs_type_enum_actor_type:
			if (external->address)
				*(short *)external->address = (short)global->value;
			break;
		case _hs_type_enum_hud_corner:
			if (external->address)
				*(short *)external->address = (short)global->value;
			break;
		case _hs_type_object:
			if (external->address)
				*(long *)external->address = global->value;
			break;
		case _hs_type_unit:
			if (external->address)
				*(long *)external->address = global->value;
			break;
		case _hs_type_vehicle:
			if (external->address)
				*(long *)external->address = global->value;
			break;
		case _hs_type_weapon:
			if (external->address)
				*(long *)external->address = global->value;
			break;
		case _hs_type_device:
			if (external->address)
				*(long *)external->address = global->value;
			break;
		case _hs_type_scenery:
			if (external->address)
				*(long *)external->address = global->value;
			break;
		case _hs_type_object_name:
			if (external->address)
				*(short *)external->address = (short)global->value;
			break;
		default:
			display_assert(NULL, "c:\\halo\\SOURCE\\hs\\hs_runtime.c", 0x671, TRUE);
			system_exit(-1);
			break;
		}
	}

	return;
}

static long hs_global_evaluate(
	short global_designator)
{
	long global_index;

	hs_global_reconcile_read(global_designator);
	if (HS_GLOBAL_DESIGNATOR_IS_EXTERNAL((word)global_designator))
	{
		global_index = HS_GLOBAL_DESIGNATOR_TO_INDEX(global_designator);
	}
	else
	{
		global_index = HS_GLOBAL_DESIGNATOR_TO_INDEX(global_designator)+
			hs_external_global_count;
	}

	return ((struct hs_global_datum *)datum_get(hs_global_data, global_index))->
		value;
}

static long *hs_arguments_evaluate(
	long thread_index,
	short formal_parameter_count,
	short const *formal_parameters,
	boolean initialize)
{
	struct hs_thread_datum *thread = hs_thread_get(thread_index);
	long *values = hs_stack_allocate(thread_index, formal_parameter_count*sizeof(long));
	short *argument_index = hs_stack_allocate(thread_index, sizeof(short));
	long *expression_index = hs_stack_allocate(thread_index, sizeof(long));

	/* port: none on a stack overflow (hs_stack_overflow): as for arguments
	still being evaluated, the caller returns on NULL */
	if (!values || !argument_index || !expression_index)
		return NULL;

	if (initialize)
	{
		*argument_index = 0;
		*expression_index = hs_syntax_get(hs_syntax_get(
			thread->stack->expression_index)->data)->next_node_index;
	}

	if (*argument_index<formal_parameter_count)
	{
		match_hs_assert("c:\\halo\\SOURCE\\hs\\hs_runtime.c", 0x3c4, thread_index,
			*expression_index!=NONE, "corrupted syntax tree.");

		if (hs_syntax_get(*expression_index)->type!=formal_parameters[*argument_index])
		{
			script_error(thread_index, "unexpected actual parameters.",
				"hs_syntax_get(*expression_index)->type==formal_parameters[*argument_index]");

			return values;
		}

		hs_evaluate(thread_index, *expression_index, &values[*argument_index]);
		*expression_index = hs_syntax_get(*expression_index)->next_node_index;
		*argument_index += 1;

		return NULL;
	}

	match_hs_assert("c:\\halo\\SOURCE\\hs\\hs_runtime.c", 0x3d1, thread_index,
		*expression_index==NONE, "corrupted syntax tree.");

	return values;
}

static boolean script_error(
	long thread_index,
	char const *reason,
	char const *expression)
{
	struct hs_thread_datum *thread = hs_thread_get(thread_index);

	error(_error_silent, "script %s needs to be recompiled. (%s: %s)",
		hs_thread_format(thread_index),
		reason ? reason : "no reason given.",
		expression);

	return FALSE;
}

#ifdef HALO_HALO2
/* ---------- Halo 2 mode's scripts (port/linux/game/halo2/h2_scripts.c, h2_ai.c)

Project Ark's runtime entry points for a Halo 2 level's own functions and
command scripts (Ark's hs_runtime.c), last in the file so that a build
without the mode compiles it line for line as before */

#define HS_THREAD_SLEEP_COMMAND_SCRIPT (-3) /* (Halo 2's k_hs_thread_sleep_command_script) */

long *hs_runtime_arguments_evaluate_all(
	long thread_index,
	short maximum,
	short *count,
	boolean initialize)
{
	struct hs_thread_datum *thread = hs_thread_get(thread_index);
	long *values = hs_stack_allocate(thread_index, (MAX(maximum, 1))*sizeof(long));
	long *scratch = hs_stack_allocate(thread_index, sizeof(long));
	short *argument_index = hs_stack_allocate(thread_index, sizeof(short));
	long *expression_index = hs_stack_allocate(thread_index, sizeof(long));

	*count = 0;
	if (!values || !scratch || !argument_index || !expression_index)
		return NULL;

	if (initialize)
	{
		*argument_index = 0;
		*expression_index = hs_syntax_get(hs_syntax_get(
			thread->stack->expression_index)->data)->next_node_index;
	}

	if (*expression_index!=NONE)
	{
		long *destination = *argument_index<maximum ? &values[*argument_index] : scratch;

		hs_evaluate(thread_index, *expression_index, destination);
		*expression_index = hs_syntax_get(*expression_index)->next_node_index;
		*argument_index += 1;

		return NULL;
	}

	*count = *argument_index;

	return values;
}

void hs_runtime_frame_rewind(
	long thread_index)
{
	hs_thread_get(thread_index)->stack->size = 0;
}

short hs_runtime_call_type(
	long thread_index)
{
	return hs_syntax_get(hs_thread_get(thread_index)->stack->expression_index)->type;
}

long hs_runtime_type_default(
	short type)
{
	return hs_type_default_value(type);
}

long hs_runtime_command_script_new(
	short script_index)
{
	struct hs_script *script;
	long thread_index;
	struct hs_thread_datum *thread;

	if (!hs_runtime_globals.initialized || script_index<0 ||
		script_index>=global_scenario_get()->hs_scripts.count)
	{
		return NONE;
	}
	script = TAG_BLOCK_GET_ELEMENT(&global_scenario_get()->hs_scripts, script_index, struct hs_script);
	thread_index = datum_new(hs_thread_data);
	if (thread_index==NONE)
		return NONE;
	thread = hs_thread_get(thread_index);
	thread->stack = (struct hs_stack_frame *)thread->stack_data;
	thread->stack->previous = NULL;
	thread->stack->size = 0;
	thread->stack->expression_index = NONE;
	thread->type = _hs_thread_type_console_command;
	thread->script_index = NONE;
	thread->flags = 0;
	thread->sleep_until = 0;
	hs_evaluate(thread_index, script->root_expression_index, &thread->result);
	/* (a script of a constant: done already) */
	if (thread->stack==(struct hs_stack_frame *)thread->stack_data)
	{
		hs_thread_delete(thread_index);
		return NONE;
	}

	return thread_index;
}

long hs_runtime_executing_thread_index(
	void)
{
	return hs_runtime_globals.executing_thread_index;
}

boolean hs_runtime_thread_alive(
	long thread_index)
{
	return thread_index!=NONE && datum_try_and_get(hs_thread_data, thread_index)!=NULL;
}

void hs_runtime_thread_end(
	long thread_index)
{
	struct hs_thread_datum *thread;

	if (!hs_runtime_thread_alive(thread_index) ||
		(long)hs_runtime_globals.executing_thread_index==DATUM_INDEX_TO_ABSOLUTE_INDEX(thread_index))
	{
		return;
	}
	thread = hs_thread_get(thread_index);
	if (thread->type!=_hs_thread_type_console_command)
		return;
	thread->stack = (struct hs_stack_frame *)thread->stack_data;
	hs_thread_delete(thread_index);

	return;
}

void *hs_runtime_stack_allocate(
	long thread_index,
	long size)
{
	return hs_stack_allocate(thread_index, size);
}

short hs_runtime_thread_run_if_due(
	long thread_index)
{
	struct hs_thread_datum *thread;
	short result = 2;

	if (!hs_runtime_globals.initialized || !hs_runtime_thread_alive(thread_index))
		return 0;
	thread = hs_thread_get(thread_index);
	if (thread->sleep_until==HS_THREAD_SLEEP_COMMAND_SCRIPT)
		thread->sleep_until = 0;
	if (thread->sleep_until>=0 && thread->sleep_until<=game_time_get())
	{
		hs_thread_main(thread_index);
		if (!hs_runtime_thread_alive(thread_index))
			result = 0;
		else
		{
			thread = hs_thread_get(thread_index);
			result = thread->sleep_until==HS_THREAD_SLEEP_COMMAND_SCRIPT ? 1 : 2;
		}
	}

	return result;
}

void hs_runtime_thread_sleep_command_script(
	long thread_index)
{
	hs_thread_get(thread_index)->sleep_until = HS_THREAD_SLEEP_COMMAND_SCRIPT;

	return;
}

boolean hs_runtime_thread_waits_on_command_script(
	long thread_index)
{
	return hs_runtime_thread_alive(thread_index) &&
		hs_thread_get(thread_index)->sleep_until==HS_THREAD_SLEEP_COMMAND_SCRIPT;
}

boolean hs_runtime_thread_due(
	long thread_index)
{
	struct hs_thread_datum *thread;

	if (!hs_runtime_thread_alive(thread_index))
		return FALSE;
	thread = hs_thread_get(thread_index);

	return thread->sleep_until>=0 && thread->sleep_until<=game_time_get();
}

void hs_runtime_thread_sleep(
	long thread_index,
	long ticks)
{
	hs_thread_get(thread_index)->sleep_until = game_time_get()+ticks;

	return;
}

void hs_runtime_end_script(
	char const *name)
{
	long thread_index, next;

	for (thread_index = data_next_index(hs_thread_data, NONE);
		hs_runtime_globals.initialized && thread_index != NONE;
		thread_index = next)
	{
		struct hs_thread_datum *thread = hs_thread_get(thread_index);

		next = data_next_index(hs_thread_data, thread_index);
		if (thread->script_index >= 0 && thread->script_index < global_scenario_get()->hs_scripts.count &&
			!strcmp(TAG_BLOCK_GET_ELEMENT(&global_scenario_get()->hs_scripts, thread->script_index, struct hs_script)->name, name))
		{
			hs_runtime_thread_end(thread_index);
		}
	}
}

long hs_runtime_end_all_threads(
	void)
{
	long thread_index, next, count = 0;

	for (thread_index = data_next_index(hs_thread_data, NONE);
		hs_runtime_globals.initialized && thread_index != NONE;
		thread_index = next)
	{
		struct hs_thread_datum *thread = hs_thread_get(thread_index);

		next = data_next_index(hs_thread_data, thread_index);
		if (thread->type == _hs_thread_type_console_command)
		{
			/* (a console command's: let go, as hs_runtime_thread_end does) */
			hs_runtime_thread_end(thread_index);
			count++;
			continue;
		}
		/* (a script's thread - startup, dormant, continuous: never deleted
		by the engine, which hs_runtime_thread_end honours - made dormant,
		as sleep_forever does (sleep NONE-1: the scheduler never runs it,
		and nothing is left to wake it): counted when it could still run) */
		if (thread->sleep_until >= 0 || TEST_FLAG(thread->flags, _hs_thread_sleeping_bit))
			count++;
		SET_FLAG(thread->flags, _hs_thread_sleeping_bit, FALSE);
		thread->sleep_until = NONE-1;
	}
	return count;
}

long hs_runtime_sleep_all_script_threads(
	void)
{
	long thread_index, count = 0;

	for (thread_index = data_next_index(hs_thread_data, NONE);
		hs_runtime_globals.initialized && thread_index != NONE;
		thread_index = data_next_index(hs_thread_data, thread_index))
	{
		struct hs_thread_datum *thread = hs_thread_get(thread_index);

		if (thread->type != _hs_thread_type_script ||
			(long)hs_runtime_globals.executing_thread_index == DATUM_INDEX_TO_ABSOLUTE_INDEX(thread_index))
		{
			continue;
		}
		if (TEST_FLAG(thread->flags, _hs_thread_sleeping_bit))
			SET_FLAG(thread->flags, _hs_thread_sleeping_bit, FALSE);
		thread->sleep_until = NONE - 1;
		count++;
	}
	return count;
}

boolean halo2_hs_threads_on_demand(void);
boolean halo2_hs_script_ended(short script_index, short mode);

void hs_runtime_sleep_forever(
	long thread_index,
	short script_index)
{
	long sleep_thread_index = script_index!=NONE ? hs_find_thread_by_script(script_index) : thread_index;

	/* Halo 2's sleep_forever: the thread's sleep set to dormant whatever it
	was, its sleeping flag let go (a later wake runs it on from where it is) */
	if (sleep_thread_index!=NONE)
	{
		struct hs_thread_datum *sleep_thread = hs_thread_get(sleep_thread_index);

		if (sleep_thread_index!=thread_index && TEST_FLAG(sleep_thread->flags, _hs_thread_sleeping_bit))
			SET_FLAG(sleep_thread->flags, _hs_thread_sleeping_bit, FALSE);
		sleep_thread->sleep_until = NONE-1;
	}
	/* (an ended startup or dormant script, its thread let go: dormant
	again, a wake makes it a new thread - Project Ark's) */
	else if (script_index!=NONE && halo2_hs_threads_on_demand() && script_index>=0 &&
		script_index<global_scenario_get()->hs_scripts.count)
	{
		halo2_hs_script_ended(script_index, -1);
	}

	return;
}
#endif

#ifdef HALO_HALO2
void platform_log(const char *format, ...);
/* (a Halo 2 level's walk: its threads in Halo 2's order - hs_runtime_update) */
static long hs_h2_thread_key(
	long thread_index)
{
	struct hs_thread_datum *thread = hs_thread_get(thread_index);

	return thread->type==_hs_thread_type_script && thread->script_index>=0 ?
		thread->script_index : 0x10000+DATUM_INDEX_TO_ABSOLUTE_INDEX(thread_index);
}

/* (the log: threads run, runs out of slot order - what the slot walk ran in
another order - and walks during which a thread was made) */

extern boolean h2_ai_command_scripts_in_actor(void);
extern boolean h2_ai_thread_is_command_script(long thread_index);
extern boolean h2_ai_thread_command_script_describe(long thread_index, short *script, long *actor_index);

static long hs_h2_order_runs, hs_h2_order_swaps, hs_h2_order_made_ran, hs_h2_order_cs_runs;
boolean halo2_hs_threads_on_demand(void);
boolean h2_ai_command_scripts_in_actor(void);
boolean h2_ai_thread_is_command_script(long thread_index);
boolean h2_ai_thread_command_script_describe(long thread_index, short *script, long *actor_index);
boolean hs_runtime_thread_alive(long thread_index);

/* (HALO_H2_THREAD_TRACE=<ticks>, Halo 2 levels: each thread run of the
first ticks logged in run order - "hs trace <tick> S <script>" for a
scenario script's thread, "C <script> <actor>" for a command script's, "E"
for another - for A/B of the run order, HALO_H2_CS_IN_ACTOR off/on) */
void platform_log(const char *format, ...);
boolean hs_runtime_thread_alive(long thread_index);

static void hs_h2_thread_trace(
	long thread_index)
{
	static long trace_ticks = -1;
	struct hs_thread_datum *thread;
	short script;
	long actor_index;

	if (trace_ticks<0)
		trace_ticks = getenv("HALO_H2_THREAD_TRACE") ? atol(getenv("HALO_H2_THREAD_TRACE")) : 0;
	if (game_time_get()>=trace_ticks || !hs_runtime_thread_alive(thread_index))
		return;
	thread = hs_thread_get(thread_index);
	if (thread->type==_hs_thread_type_script && thread->script_index>=0 &&
		thread->script_index<global_scenario_get()->hs_scripts.count)
	{
		platform_log("hs trace %ld S %s", (long)game_time_get(),
			TAG_BLOCK_GET_ELEMENT(&global_scenario_get()->hs_scripts, thread->script_index, struct hs_script)->name);
	}
	else if (h2_ai_thread_command_script_describe(thread_index, &script, &actor_index))
	{
		platform_log("hs trace %ld C %s %lx", (long)game_time_get(), script>=0 && script<global_scenario_get()->hs_scripts.count ?
			TAG_BLOCK_GET_ELEMENT(&global_scenario_get()->hs_scripts, script, struct hs_script)->name : "?", actor_index);
	}
	else
		platform_log("hs trace %ld E", (long)game_time_get());

	return;
}

static void hs_runtime_update_h2_order(
	long time,
	boolean *console_command_running)
{
	long order[0x100], keys[0x100];
	long count = 0, position, last_key = -1, last_slot = -1, first_identifier = hs_thread_data->next_identifier;
	short identifier = NONE, actual = NONE;

	while (hs_runtime_globals.initialized)
	{
		long thread_index;
		struct hs_thread_datum *thread;

		/* (the threads sorted by key again when one was made or deleted;
		the walk goes on after the last one run) */
		if (hs_thread_data->next_identifier!=identifier || hs_thread_data->actual_count!=actual)
		{
			long index, i;

			identifier = hs_thread_data->next_identifier;
			actual = hs_thread_data->actual_count;
			count = 0;
			for (index = data_next_index(hs_thread_data, NONE); index!=NONE && count<0x100;
				index = data_next_index(hs_thread_data, index))
			{
				long key = hs_h2_thread_key(index);

				for (i = count; i>0 && keys[i-1]>key; i--)
				{
					keys[i] = keys[i-1];
					order[i] = order[i-1];
				}
				keys[i] = key;
				order[i] = index;
				count++;
			}
		}
		for (position = 0; position<count && keys[position]<=last_key; position++)
			;
		if (position>=count)
			break;
		thread_index = order[position];
		last_key = keys[position];
		if (!datum_try_and_get(hs_thread_data, thread_index))
			continue;
		thread = hs_thread_get(thread_index);
		if (thread->type==_hs_thread_type_console_command)
			*console_command_running = TRUE;
		/* (HALO_H2_CS_IN_ACTOR: a command script's thread is run by its
		actor's update, as in Halo 2: the scheduler skips the static-script
		threads and the actor's update runs them) */
		if (h2_ai_command_scripts_in_actor() && h2_ai_thread_is_command_script(thread_index))
			continue;
		if (thread->sleep_until>=0 && thread->sleep_until<=time)
		{
			long slot = DATUM_INDEX_TO_ABSOLUTE_INDEX(thread_index);

			hs_h2_order_runs++;
			hs_h2_order_cs_runs += h2_ai_thread_is_command_script(thread_index);
			hs_h2_thread_trace(thread_index);
			hs_h2_order_swaps += slot<last_slot;
			last_slot = slot;
			hs_thread_main(thread_index);
		}
	}
	if (identifier!=first_identifier)
		hs_h2_order_made_ran++;

	return;
}

boolean halo2_hs_update_order(
	long time,
	boolean *console_command_running)
{
	if (!halo2_hs_threads_on_demand())
		return FALSE;
	hs_runtime_update_h2_order(time, console_command_running);
	return TRUE;
}

/* (port) Halo 2 mode: the campaign harness's questions of the scripts (Project Ark's hs_runtime.c) */
static char const *hs_runtime_node_function_name(long expression_index);
static void hs_runtime_dump_expression(FILE *file, long expression_index, int depth);
/* (port, test: the campaign harness on a Halo CE level - tools/h2run.sh's
expected timelines, tools/h2run/expected.py) an expression written out as
the Halo 2 dump has it (h2_scripts.c): " ( function argument ...)", each
constant as the script's source wrote it (the scenario's string constants) */
static void hs_runtime_dump_expression(
	FILE *file,
	long expression_index,
	int depth)
{
	struct scenario *scenario = global_scenario_get();
	char const *strings = (char const *)xbox_pointer(scenario->hs_string_constants.address);
	long string_bytes = scenario->hs_string_constants.size;
	struct hs_syntax_node *node;
	char const *name;
	long child;

	if (expression_index == NONE || depth > 64)
		return;
	node = hs_syntax_get(expression_index);
	if (TEST_FLAG(node->flags, _hs_syntax_node_primitive_bit))
	{
		if (TEST_FLAG(node->flags, _hs_syntax_node_global_bit) && node->short_value >= 0 &&
			node->short_value < scenario->hs_globals.count)
			name = TAG_BLOCK_GET_ELEMENT(&scenario->hs_globals, node->short_value, struct hs_global)->name;
		/* (numbers and booleans by value: their source text is not kept) */
		else if (node->type == _hs_type_real)
		{
			fprintf(file, " %g", (double)node->real_value);
			return;
		}
		else if (node->type == _hs_type_short_integer)
		{
			fprintf(file, " %d", (int)node->short_value);
			return;
		}
		else if (node->type == _hs_type_long_integer)
		{
			fprintf(file, " %ld", (long)node->data);
			return;
		}
		else if (node->type == _hs_type_boolean)
		{
			fprintf(file, " %s", node->boolean_value ? "true" : "false");
			return;
		}
		else if (strings && node->string_offset >= 0 && node->string_offset < string_bytes &&
			memchr(strings + node->string_offset, 0, string_bytes - node->string_offset) && strings[node->string_offset])
			name = strings + node->string_offset;
		else
			name = NULL;
		if (name)
			fprintf(file, " %.120s", name);
		else
			fprintf(file, " %ld", (long)node->data);
		return;
	}
	if (TEST_FLAG(node->flags, _hs_syntax_node_script_bit))
	{
		fprintf(file, " ( %s)", node->index >= 0 && node->index < scenario->hs_scripts.count ?
			TAG_BLOCK_GET_ELEMENT(&scenario->hs_scripts, node->index, struct hs_script)->name : "?");
		return;
	}
	child = node->data;
	if (child == NONE)
		return;
	fprintf(file, " (");
	/* (a call: its function's name, then its arguments) */
	name = hs_runtime_node_function_name(expression_index);
	if (name)
	{
		fprintf(file, " %s", name);
		child = hs_syntax_get(child)->next_node_index;
	}
	for (; child != NONE; child = hs_syntax_get(child)->next_node_index)
		hs_runtime_dump_expression(file, child, depth + 1);
	fprintf(file, ")");
}

/* (port, debug: main.c's "@autoplay") the trigger volumes that sleeping
script threads' sleep_until conditions test the players against (not under a
"not"): where a scripted playthrough goes next. Each found is written with
its thread's script name (or "" for a command script); returns how many */
static char const *hs_runtime_node_function_name(
	long expression_index)
{
	struct hs_syntax_node *node = hs_syntax_get(expression_index);

	if (TEST_FLAG(node->flags, _hs_syntax_node_primitive_bit) || TEST_FLAG(node->flags, _hs_syntax_node_script_bit))
		return NULL;
	if ((word)node->index < hs_function_table_count || h2_scripts_function_index_valid(node->index))
		return hs_function_get((word)node->index)->name;
	return NULL;
}

static void hs_runtime_collect_volumes(
	long expression_index,
	boolean negated,
	short *volumes,
	long *count,
	long maximum,
	int depth)
{
	struct hs_syntax_node *node;
	char const *name;
	long child;

	if (expression_index == NONE || depth > 24 || *count >= maximum)
		return;
	node = hs_syntax_get(expression_index);
	name = hs_runtime_node_function_name(expression_index);
	if (!name)
		return;
	child = hs_syntax_get(node->data)->next_node_index;
	if (!strncmp(name, "volume_test_object", 18) && child != NONE)
	{
		struct hs_syntax_node *volume = hs_syntax_get(child);
		long who = volume->next_node_index;
		char const *who_name = who != NONE ? hs_runtime_node_function_name(who) : NULL;

		if (!negated && TEST_FLAG(volume->flags, _hs_syntax_node_primitive_bit) && volume->type == _hs_type_trigger_volume &&
			who_name && (!strcmp(who_name, "players") || !strncmp(who_name, "player", 6) || !strcmp(who_name, "unit")))
		{
			volumes[(*count)++] = volume->short_value;
		}
		return;
	}
	/* (a structure BSP waited for: -2 - its index; a vehicle the players
	are waited for in: -1) */
	if (!negated && !strcmp(name, "=") && child != NONE && hs_syntax_get(child)->next_node_index != NONE)
	{
		long other = hs_syntax_get(child)->next_node_index;
		char const *a = hs_runtime_node_function_name(child), *b = hs_runtime_node_function_name(other);
		struct hs_syntax_node *constant = a && !strcmp(a, "structure_bsp_index") ? hs_syntax_get(other) :
			b && !strcmp(b, "structure_bsp_index") ? hs_syntax_get(child) : NULL;

		if (constant && TEST_FLAG(constant->flags, _hs_syntax_node_primitive_bit) && constant->short_value >= 0 &&
			constant->short_value < 32)
		{
			volumes[(*count)++] = (short)(-2 - constant->short_value);
			return;
		}
	}
	if (!negated && (!strncmp(name, "vehicle_test_seat", 17) || !strcmp(name, "unit_in_vehicle") || !strcmp(name, "player_in_vehicle")))
	{
		/* (a vehicle named first - Halo CE's (vehicle_test_seat_list
		banshee_1 "B-driver" (players)), c40's end -: -100 - its name's
		index; else -1, any vehicle) */
		struct hs_syntax_node *vehicle = child != NONE ? hs_syntax_get(child) : NULL;

		if (!strncmp(name, "vehicle_test_seat", 17) && vehicle && TEST_FLAG(vehicle->flags, _hs_syntax_node_primitive_bit) &&
			!TEST_FLAG(vehicle->flags, _hs_syntax_node_global_bit) && HS_TYPE_IS_OBJECT_NAME(vehicle->type) &&
			vehicle->short_value >= 0 && vehicle->short_value < 30000)
			volumes[(*count)++] = (short)(-100 - vehicle->short_value);
		else
			volumes[(*count)++] = -1;
		return;
	}
	if (!strcmp(name, "not"))
		negated = !negated;
	/* (a wait written as a choice - 01a's elevator: (sleep_until (if (volume_
	test_objects_all tv (players)) (begin true) (if (> timer 0) ...))) -: the
	first if's condition, the sleep_until's own only) */
	if (depth == 0 && !strcmp(name, "if") && child != NONE)
	{
		hs_runtime_collect_volumes(child, negated, volumes, count, maximum, depth + 1);
		return;
	}
	/* (a polling loop's body - (begin (if ...) false), orders by where the
	players are - is no wait for them to be anywhere) */
	if (!strcmp(name, "if") || !strcmp(name, "cond") || !strcmp(name, "begin") || !strcmp(name, "begin_random") ||
		!strcmp(name, "set") || !strcmp(name, "sleep_until") || !strcmp(name, "sleep"))
	{
		return;
	}
	for (; child != NONE; child = hs_syntax_get(child)->next_node_index)
		hs_runtime_collect_volumes(child, negated, volumes, count, maximum, depth + 1);
}

/* (@autoplay, the campaign harness's look-at input) what a sleeping
script waits for the player to see: (objects_can_see_object (player0)
(ai_actors <ai>) ...) - kind 0, an ai reference - or an object by name -
kind 1, its name index */
static void hs_runtime_collect_looks(
	long expression_index,
	long *targets,
	char *kinds,
	long *count,
	long maximum,
	int depth,
	boolean inside)
{
	struct hs_syntax_node *node;
	char const *name;
	long child;

	if (expression_index == NONE || depth > 24 || *count >= maximum)
		return;
	node = hs_syntax_get(expression_index);
	if (TEST_FLAG(node->flags, _hs_syntax_node_primitive_bit))
	{
		if (inside && !TEST_FLAG(node->flags, _hs_syntax_node_global_bit) && HS_TYPE_IS_OBJECT_NAME(node->type) &&
			node->short_value >= 0)
		{
			targets[*count] = node->short_value;
			kinds[(*count)++] = 1;
		}
		/* (a cutscene flag - objects_can_see_flag: kind 2, its index) */
		else if (inside && !TEST_FLAG(node->flags, _hs_syntax_node_global_bit) && node->type == _hs_type_cutscene_flag &&
			node->short_value >= 0 && node->short_value < global_scenario_get()->cutscene_flags.count)
		{
			targets[*count] = node->short_value;
			kinds[(*count)++] = 2;
		}
		return;
	}
	if (TEST_FLAG(node->flags, _hs_syntax_node_script_bit))
		return;
	name = hs_runtime_node_function_name(expression_index);
	child = node->data != NONE ? hs_syntax_get(node->data)->next_node_index : NONE;
	if (!name)
		return;
	if (inside && !strcmp(name, "ai_actors") && child != NONE)
	{
		struct hs_syntax_node *ai = hs_syntax_get(child);

		if (TEST_FLAG(ai->flags, _hs_syntax_node_primitive_bit) && !TEST_FLAG(ai->flags, _hs_syntax_node_global_bit))
		{
			targets[*count] = ai->data;
			kinds[(*count)++] = 0;
		}
		return;
	}
	/* (its first argument - the players - is not what is looked at) */
	if (!strcmp(name, "objects_can_see_object") || !strcmp(name, "objects_can_see_flag"))
	{
		if (child != NONE)
			child = hs_syntax_get(child)->next_node_index;
		inside = TRUE;
	}
	for (; child != NONE; child = hs_syntax_get(child)->next_node_index)
		hs_runtime_collect_looks(child, targets, kinds, count, maximum, depth + 1, inside);
}

/* (@autoplay) the ai values a sleeping script waits to be few: (<=
(ai_living_count squad) n), (<= (ai_strength squad) x) - an encounter to be
cleared */
static void hs_runtime_collect_ai(
	long expression_index,
	long *ai,
	long *count,
	long maximum,
	int depth)
{
	char const *name;
	long child;

	if (expression_index == NONE || depth > 24 || *count >= maximum)
		return;
	name = hs_runtime_node_function_name(expression_index);
	if (!name || !strcmp(name, "not") || !strcmp(name, "if") || !strcmp(name, "cond") || !strcmp(name, "begin") ||
		!strcmp(name, "set") || !strcmp(name, "sleep"))
	{
		return;
	}
	child = hs_syntax_get(hs_syntax_get(expression_index)->data)->next_node_index;
	/* (Halo CE: the constant first - (> 2 (ai_living_count x)), (= 0
	(ai_living_count x)) -: turned round; = also a wait to be few) */
	if (child != NONE && hs_syntax_get(child)->next_node_index != NONE &&
		TEST_FLAG(hs_syntax_get(child)->flags, _hs_syntax_node_primitive_bit) &&
		(!strcmp(name, ">") || !strcmp(name, ">=") || !strcmp(name, "=")))
	{
		child = hs_syntax_get(child)->next_node_index;
		name = "<=";
	}
	else if (child != NONE && !strcmp(name, "="))
		name = "<=";
	if ((!strcmp(name, "<=") || !strcmp(name, "<")) && child != NONE)
	{
		char const *what = hs_runtime_node_function_name(child);

		if (what && (!strcmp(what, "ai_living_count") || !strcmp(what, "ai_strength") || !strcmp(what, "ai_living_fraction")))
		{
			long argument = hs_syntax_get(hs_syntax_get(child)->data)->next_node_index;
			struct hs_syntax_node *squad = argument != NONE ? hs_syntax_get(argument) : NULL;

			if (squad && TEST_FLAG(squad->flags, _hs_syntax_node_primitive_bit) &&
				!TEST_FLAG(squad->flags, _hs_syntax_node_global_bit))
			{
				ai[(*count)++] = squad->data;
			}
			return;
		}
	}
	for (; child != NONE; child = hs_syntax_get(child)->next_node_index)
		hs_runtime_collect_ai(child, ai, count, maximum, depth + 1);
}

/* (@autoplay) an object value a sleeping script waits for: (<= (object_get_health
cable) 0), (= (device_get_position gondola) 1), (> (device_group_get g) 0): the
object's name index (a device group's index), 0 health, 1 a device's position or
2 a device group's value, and a value that meets the wait */
static void hs_runtime_collect_object_values(
	long expression_index,
	short *names,
	char *kinds,
	real *values,
	long *count,
	long maximum,
	int depth)
{
	char const *name;
	long child, other;

	if (expression_index == NONE || depth > 24 || *count >= maximum)
		return;
	name = hs_runtime_node_function_name(expression_index);
	/* (a loop's condition, its begin's last value: 05a's bridge waits
	(begin (set bridge_state (device_get_position da_bridge)) (sleep 15)
	(< (device_get_position da_bridge) bridge_state)) - the bridge lowered) */
	if (name && !strcmp(name, "begin"))
	{
		long last = NONE;

		for (child = hs_syntax_get(hs_syntax_get(expression_index)->data)->next_node_index; child != NONE;
			child = hs_syntax_get(child)->next_node_index)
		{
			last = child;
		}
		if (last != NONE && hs_runtime_node_function_name(last) &&
			(!strcmp(hs_runtime_node_function_name(last), "<") || !strcmp(hs_runtime_node_function_name(last), ">")))
		{
			hs_runtime_collect_object_values(last, names, kinds, values, count, maximum, depth + 1);
		}
		/* (a begin of ifs - 01a's training waits (begin (if (< (objects_
		distance_to_flag (players) zapper_flag) 2.5) true) (if ...)) -: the
		first if's condition) */
		else if (last != NONE)
		{
			for (child = hs_syntax_get(hs_syntax_get(expression_index)->data)->next_node_index; child != NONE;
				child = hs_syntax_get(child)->next_node_index)
			{
				char const *child_name = hs_runtime_node_function_name(child);

				if (child_name && !strcmp(child_name, "if"))
				{
					long condition = hs_syntax_get(hs_syntax_get(child)->data)->next_node_index;

					if (condition != NONE)
						hs_runtime_collect_object_values(condition, names, kinds, values, count, maximum, depth + 1);
					break;
				}
			}
		}
		return;
	}
	if (!name || !strcmp(name, "not") || !strcmp(name, "if") || !strcmp(name, "cond") ||
		!strcmp(name, "set") || !strcmp(name, "sleep"))
	{
		return;
	}
	child = hs_syntax_get(hs_syntax_get(expression_index)->data)->next_node_index;
	other = child != NONE ? hs_syntax_get(child)->next_node_index : NONE;
	/* (the constant first - Halo CE's (< 0 (device_group_get g)), a30's
	cave -: the comparison turned round) */
	if (other != NONE && TEST_FLAG(hs_syntax_get(child)->flags, _hs_syntax_node_primitive_bit) &&
		!TEST_FLAG(hs_syntax_get(other)->flags, _hs_syntax_node_primitive_bit) &&
		(!strcmp(name, "<=") || !strcmp(name, "<") || !strcmp(name, "=") || !strcmp(name, ">") || !strcmp(name, ">=")))
	{
		long swap = child;

		child = other;
		other = swap;
		name = !strcmp(name, "<") ? ">" : !strcmp(name, "<=") ? ">=" : !strcmp(name, ">") ? "<" : !strcmp(name, ">=") ? "<=" : "=";
	}
	if (other != NONE && (!strcmp(name, "<=") || !strcmp(name, "<") || !strcmp(name, "=") || !strcmp(name, ">") ||
		!strcmp(name, ">=")))
	{
		char const *what = hs_runtime_node_function_name(child);
		struct hs_syntax_node *constant = hs_syntax_get(other);

		/* (the players near an object: (< (objects_distance_to_object
		(players) holo) 7), 07a's end) */
		if (what && !strcmp(what, "objects_distance_to_object") && name[0] == '<' &&
			TEST_FLAG(constant->flags, _hs_syntax_node_primitive_bit) && constant->type == _hs_type_real)
		{
			long list = hs_syntax_get(hs_syntax_get(child)->data)->next_node_index;
			long argument = list != NONE ? hs_syntax_get(list)->next_node_index : NONE;
			char const *list_name = list != NONE ? hs_runtime_node_function_name(list) : NULL;
			struct hs_syntax_node *object = argument != NONE ? hs_syntax_get(argument) : NULL;

			if (list_name && (!strcmp(list_name, "players") || !strncmp(list_name, "player", 6)) && object &&
				TEST_FLAG(object->flags, _hs_syntax_node_primitive_bit) && !TEST_FLAG(object->flags, _hs_syntax_node_global_bit) &&
				object->short_value >= 0 && object->short_value < global_scenario_get()->object_names.count)
			{
				names[*count] = object->short_value;
				kinds[*count] = 3;
				values[*count] = constant->real_value;
				(*count)++;
			}
			return;
		}
		/* (the players near a cutscene flag: (< (objects_distance_to_flag
		(players) zapper_flag) 2.5), 01a's training; kind 4, the flag's index) */
		if (what && !strcmp(what, "objects_distance_to_flag") && name[0] == '<' &&
			TEST_FLAG(constant->flags, _hs_syntax_node_primitive_bit) && constant->type == _hs_type_real)
		{
			long list = hs_syntax_get(hs_syntax_get(child)->data)->next_node_index;
			long argument = list != NONE ? hs_syntax_get(list)->next_node_index : NONE;
			char const *list_name = list != NONE ? hs_runtime_node_function_name(list) : NULL;
			struct hs_syntax_node *flag = argument != NONE ? hs_syntax_get(argument) : NULL;

			if (list_name && (!strcmp(list_name, "players") || !strncmp(list_name, "player", 6)) && flag &&
				TEST_FLAG(flag->flags, _hs_syntax_node_primitive_bit) && !TEST_FLAG(flag->flags, _hs_syntax_node_global_bit) &&
				flag->short_value >= 0 && flag->short_value < global_scenario_get()->cutscene_flags.count)
			{
				names[*count] = flag->short_value;
				kinds[*count] = 4;
				values[*count] = constant->real_value;
				(*count)++;
			}
			return;
		}
		/* (a device's position against a global - the bridge's last
		position -: below it, all the way down; above, all the way up) */
		boolean against_global = what && !strcmp(what, "device_get_position") && (name[0] == '<' || name[0] == '>') &&
			TEST_FLAG(constant->flags, _hs_syntax_node_primitive_bit) && TEST_FLAG(constant->flags, _hs_syntax_node_global_bit);

		if (what && (!strcmp(what, "object_get_health") || !strcmp(what, "device_get_position") ||
			!strcmp(what, "device_group_get")) &&
			(against_global || (TEST_FLAG(constant->flags, _hs_syntax_node_primitive_bit) &&
			!TEST_FLAG(constant->flags, _hs_syntax_node_global_bit) && constant->type == _hs_type_real)))
		{
			long argument = hs_syntax_get(hs_syntax_get(child)->data)->next_node_index;
			struct hs_syntax_node *object = argument != NONE ? hs_syntax_get(argument) : NULL;
			real value = against_global ? (name[0] == '<' ? 0.02f : 0.98f) : constant->real_value;

			if (object && TEST_FLAG(object->flags, _hs_syntax_node_primitive_bit) &&
				!TEST_FLAG(object->flags, _hs_syntax_node_global_bit) && object->short_value >= 0 &&
				(!strcmp(what, "device_group_get") || object->short_value < global_scenario_get()->object_names.count))
			{
				if (name[0] == '<')
					value = name[1] == '=' ? value : value - 0.02f;
				else if (name[0] == '>')
					value = name[1] == '=' ? value : value + 0.02f;
				names[*count] = object->short_value;
				kinds[*count] = (char)(!strcmp(what, "device_group_get") ? 2 : !strcmp(what, "device_get_position"));
				values[*count] = PIN(value, 0.f, 1.f);
				(*count)++;
			}
			return;
		}
	}
	for (; child != NONE; child = hs_syntax_get(child)->next_node_index)
		hs_runtime_collect_object_values(child, names, kinds, values, count, maximum, depth + 1);
}

/* (debug) an expression written out, Lisp-like, into text (names of
functions and scripts, trigger volumes', objects' and globals' names where
known, numbers) */
static void hs_runtime_expression_text(
	long expression_index,
	char *text,
	long size,
	int depth)
{
	struct hs_syntax_node *node;
	long used = (long)strlen(text);
	char const *name;

	if (expression_index == NONE || used >= size - 8 || depth > (size > 1000 ? 40 : 12))
		return;
	node = hs_syntax_get(expression_index);
	if (TEST_FLAG(node->flags, _hs_syntax_node_primitive_bit))
	{
		if (TEST_FLAG(node->flags, _hs_syntax_node_global_bit))
		{
			short g = node->short_value;

			if (g >= 0 && g < global_scenario_get()->hs_globals.count)
				snprintf(text + used, size - used, "%s ", TAG_BLOCK_GET_ELEMENT(&global_scenario_get()->hs_globals, g,
					struct hs_global)->name);
			else
				snprintf(text + used, size - used, "g%d ", (int)g);
		}
		else if (node->type == _hs_type_trigger_volume && node->short_value >= 0 &&
			node->short_value < global_scenario_get()->trigger_volumes.count)
			snprintf(text + used, size - used, "%s ", TAG_BLOCK_GET_ELEMENT(&global_scenario_get()->trigger_volumes,
				node->short_value, struct scenario_trigger_volume)->name);
		else if (node->type == _hs_type_real)
			snprintf(text + used, size - used, "%.2f ", (double)node->real_value);
		else if (node->type == _hs_type_boolean)
			snprintf(text + used, size - used, "%s ", node->boolean_value ? "true" : "false");
		else
			snprintf(text + used, size - used, "%ld ", (long)node->data);
		return;
	}
	if (TEST_FLAG(node->flags, _hs_syntax_node_script_bit))
	{
		name = node->index >= 0 && node->index < global_scenario_get()->hs_scripts.count ?
			TAG_BLOCK_GET_ELEMENT(&global_scenario_get()->hs_scripts, node->index, struct hs_script)->name : "?";
		snprintf(text + used, size - used, "(%s) ", name);
		return;
	}
	name = hs_runtime_node_function_name(expression_index);
	snprintf(text + used, size - used, "(%s ", name ? name : "?");
	{
		long child;

		for (child = hs_syntax_get(node->data)->next_node_index; child != NONE; child = hs_syntax_get(child)->next_node_index)
			hs_runtime_expression_text(child, text, size, depth + 1);
	}
	used = (long)strlen(text);
	if (used < size - 2)
		snprintf(text + used, size - used, ") ");
}

/* (port) Halo 2 mode: a Halo 2 level's script threads as Project Ark's
runtime keeps them (its hs_runtime.c): Halo 2 makes every startup, dormant
and continuous script's thread at map start and runs the scenario's scripts
in script order; its 320 threads are more than the 256 here, so a Halo 2
level's dormant scripts' threads are made as they are first woken and let
go when they end, an ended one remembered in globals past the scenario's
(HS_H2_ENDED_*), and the threads walked in Halo 2's order */
boolean h2_scripts_level(void);
enum
{
	HS_H2_ENDED_FIRST_GLOBAL = 0x3E0,
	HS_H2_ENDED_GLOBALS = 0x20
};


boolean halo2_hs_threads_on_demand(
	void)
{
	return h2_scripts_level() && global_scenario_get()->hs_globals.count + hs_external_global_count < HS_H2_ENDED_FIRST_GLOBAL;
}
#define hs_h2_threads_on_demand halo2_hs_threads_on_demand

/* (mode 1: remembered as ended; -1: forgotten - a later wake makes the
thread again; 0: asked) */
boolean halo2_hs_script_ended(
	short script_index,
	short mode)
{
	struct hs_global_datum *datum;
	long global_index = HS_H2_ENDED_FIRST_GLOBAL + script_index / 32;

	if (script_index < 0 || script_index >= 32 * HS_H2_ENDED_GLOBALS ||
		!(datum = datum_try_and_get(hs_global_data, DATUM_INDEX_NEW(global_index, 0xaced))))
	{
		return FALSE;
	}
	if (mode > 0)
		datum->value |= (long)(1UL << (script_index % 32));
	else if (mode < 0)
		datum->value &= ~(long)(1UL << (script_index % 32));
	return (datum->value >> (script_index % 32)) & 1;
}
#define hs_h2_script_ended halo2_hs_script_ended

/* (the scripts' start: no script ended yet) */
void halo2_hs_ended_reset(
	void)
{
	long k;

	if (!hs_h2_threads_on_demand())
		return;
	for (k = 0; k < HS_H2_ENDED_GLOBALS; k++)
	{
		long datum_index = datum_new_at_index(hs_global_data, DATUM_INDEX_NEW(HS_H2_ENDED_FIRST_GLOBAL + k, 0xaced));

		if (datum_index != NONE)
			((struct hs_global_datum *)datum_get(hs_global_data, datum_index))->value = 0;
	}
}

boolean halo2_hs_dormant_later(
	short script_type)
{
	return script_type==_hs_script_dormant && hs_h2_threads_on_demand();
}

/* (wake) a dormant script's thread made as it is first woken, not again
once it has ended; a startup script's too once a sleep_forever of it made it
dormant again */
long halo2_hs_wake_make(
	short script)
{
	struct scenario *scenario = global_scenario_get();
	long thread_index = NONE;

	if (hs_h2_threads_on_demand() && script >= 0 && script < scenario->hs_scripts.count &&
		(TAG_BLOCK_GET_ELEMENT(&scenario->hs_scripts, script, struct hs_script)->script_type == _hs_script_dormant ||
		TAG_BLOCK_GET_ELEMENT(&scenario->hs_scripts, script, struct hs_script)->script_type == _hs_script_startup) &&
		!hs_h2_script_ended(script, 0))
	{
		thread_index = hs_thread_new(_hs_thread_type_script, script);
		if (thread_index == NONE)
			error(_error_silent, "ran out of script threads waking %s",
				TAG_BLOCK_GET_ELEMENT(&scenario->hs_scripts, script, struct hs_script)->name);
	}
	return thread_index;
}

void hs_runtime_dump_scripts_file(
	char const *path)
{
	struct scenario *scenario = global_scenario_get();
#if !defined(HALO_RELEASE)
	FILE *h2_run_host_fopen(char const *path, char const *mode);
	FILE *file = h2_run_host_fopen(path, "w");
#else
	/* (port: a release build has no test harness, h2_run.c) */
	FILE *file = fopen(path, "w");
#endif
	long index;

	for (index = 0; file && index < scenario->hs_scripts.count; index++)
	{
		struct hs_script *script = TAG_BLOCK_GET_ELEMENT(&scenario->hs_scripts, index, struct hs_script);

		fprintf(file, "%s\t%d\t", script->name, (int)script->script_type);
		hs_runtime_dump_expression(file, script->root_expression_index, 0);
		fprintf(file, "\n");
	}
	platform_log("h2run script dump: %ld scripts to %s%s", (long)scenario->hs_scripts.count, path, file ? "" : " (not opened)");
	if (file)
		fclose(file);
}

int hs_runtime_script_ended_by_name(
	char const *name)
{
	struct scenario *scenario = global_scenario_get();
	short script_index;
	long thread_index;

	for (script_index = 0; script_index < scenario->hs_scripts.count; script_index++)
	{
		if (!strcmp(TAG_BLOCK_GET_ELEMENT(&scenario->hs_scripts, script_index, struct hs_script)->name, name))
			break;
	}
	if (script_index >= scenario->hs_scripts.count)
		return -1;
	if (hs_h2_threads_on_demand())
		return hs_h2_script_ended(script_index, FALSE) ? 1 : 0;
	for (thread_index = data_next_index(hs_thread_data, NONE); thread_index != NONE;
		thread_index = data_next_index(hs_thread_data, thread_index))
	{
		struct hs_thread_datum *thread = hs_thread_get(thread_index);

		if (thread->type == _hs_thread_type_script && thread->script_index == script_index)
			return thread->sleep_until == NONE ? 1 : 0;
	}
	return 0;
}

long hs_runtime_waited_volumes(
	short *volumes,
	char const **scripts,
	long maximum)
{
	long thread_index;
	long count = 0;

	for (thread_index = data_next_index(hs_thread_data, NONE);
		hs_runtime_globals.initialized && thread_index != NONE && count < maximum;
		thread_index = data_next_index(hs_thread_data, thread_index))
	{
		struct hs_thread_datum *thread = hs_thread_get(thread_index);
		struct hs_stack_frame *frame;
		int depth = 0;

		if (thread->sleep_until <= 0)
			continue;
		for (frame = thread->stack;
			frame && frame != (struct hs_stack_frame *)thread->stack_data && depth < 16;
			frame = frame->previous, depth++)
		{
			char const *name;

			if (frame->expression_index == NONE)
				continue;
			name = hs_runtime_node_function_name(frame->expression_index);
			if (name && !strcmp(name, "sleep_until"))
			{
				long before = count, k;
				long condition = hs_syntax_get(hs_syntax_get(frame->expression_index)->data)->next_node_index;

				hs_runtime_collect_volumes(condition, FALSE, volumes, &count, maximum, 0);
				for (k = before; k < count; k++)
					scripts[k] = thread->type == _hs_thread_type_script ? hs_thread_format(thread_index) : "";
				break;
			}
		}
	}
	return count;
}

long hs_runtime_waited_looks(
	long *targets,
	char *kinds,
	long maximum)
{
	long thread_index;
	long count = 0;

	for (thread_index = data_next_index(hs_thread_data, NONE);
		hs_runtime_globals.initialized && thread_index != NONE && count < maximum;
		thread_index = data_next_index(hs_thread_data, thread_index))
	{
		struct hs_thread_datum *thread = hs_thread_get(thread_index);
		struct hs_stack_frame *frame;
		int depth = 0;

		if (thread->sleep_until <= 0)
			continue;
		for (frame = thread->stack;
			frame && frame != (struct hs_stack_frame *)thread->stack_data && depth < 16;
			frame = frame->previous, depth++)
		{
			char const *name;

			if (frame->expression_index == NONE)
				continue;
			name = hs_runtime_node_function_name(frame->expression_index);
			if (name && !strcmp(name, "sleep_until"))
			{
				long condition = hs_syntax_get(hs_syntax_get(frame->expression_index)->data)->next_node_index;

				hs_runtime_collect_looks(condition, targets, kinds, &count, maximum, 0, FALSE);
				break;
			}
		}
	}
	return count;
}

long hs_runtime_waited_ai(
	long *ai,
	char const **scripts,
	long maximum)
{
	long thread_index;
	long count = 0;

	for (thread_index = data_next_index(hs_thread_data, NONE);
		hs_runtime_globals.initialized && thread_index != NONE && count < maximum;
		thread_index = data_next_index(hs_thread_data, thread_index))
	{
		struct hs_thread_datum *thread = hs_thread_get(thread_index);
		struct hs_stack_frame *frame;
		int depth = 0;

		if (thread->sleep_until <= 0)
			continue;
		for (frame = thread->stack;
			frame && frame != (struct hs_stack_frame *)thread->stack_data && depth < 16;
			frame = frame->previous, depth++)
		{
			char const *name;

			if (frame->expression_index == NONE)
				continue;
			name = hs_runtime_node_function_name(frame->expression_index);
			if (name && !strcmp(name, "sleep_until"))
			{
				long before = count, k;
				long condition = hs_syntax_get(hs_syntax_get(frame->expression_index)->data)->next_node_index;

				hs_runtime_collect_ai(condition, ai, &count, maximum, 0);
				for (k = before; k < count; k++)
					scripts[k] = thread->type == _hs_thread_type_script ? hs_thread_format(thread_index) : "";
				break;
			}
		}
	}
	return count;
}

long hs_runtime_waited_object_values(
	short *names,
	char *kinds,
	real *values,
	char const **scripts,
	long maximum)
{
	long thread_index;
	long count = 0;

	for (thread_index = data_next_index(hs_thread_data, NONE);
		hs_runtime_globals.initialized && thread_index != NONE && count < maximum;
		thread_index = data_next_index(hs_thread_data, thread_index))
	{
		struct hs_thread_datum *thread = hs_thread_get(thread_index);
		struct hs_stack_frame *frame;
		int depth = 0;

		if (thread->sleep_until <= 0)
			continue;
		for (frame = thread->stack;
			frame && frame != (struct hs_stack_frame *)thread->stack_data && depth < 16;
			frame = frame->previous, depth++)
		{
			char const *name;

			if (frame->expression_index == NONE)
				continue;
			name = hs_runtime_node_function_name(frame->expression_index);
			if (name && !strcmp(name, "sleep_until"))
			{
				long before = count, k;
				long condition = hs_syntax_get(hs_syntax_get(frame->expression_index)->data)->next_node_index;

				hs_runtime_collect_object_values(condition, names, kinds, values, &count, maximum, 0);
				for (k = before; k < count; k++)
					scripts[k] = thread->type == _hs_thread_type_script ? hs_thread_format(thread_index) : "";
				break;
			}
		}
	}
	return count;
}

long hs_runtime_waits_for_text(
	char const *needle)
{
	long thread_index, count = 0;

	for (thread_index = data_next_index(hs_thread_data, NONE);
		hs_runtime_globals.initialized && thread_index != NONE;
		thread_index = data_next_index(hs_thread_data, thread_index))
	{
		struct hs_thread_datum *thread = hs_thread_get(thread_index);
		struct hs_stack_frame *frame;
		int depth;

		if (thread->sleep_until <= 0)
			continue;
		for (frame = thread->stack, depth = 0;
			frame && frame != (struct hs_stack_frame *)thread->stack_data && depth < 16;
			frame = frame->previous, depth++)
		{
			char const *name = frame->expression_index != NONE ? hs_runtime_node_function_name(frame->expression_index) : NULL;

			if (name && !strcmp(name, "sleep_until"))
			{
				char text[600];

				text[0] = 0;
				hs_runtime_expression_text(hs_syntax_get(hs_syntax_get(frame->expression_index)->data)->next_node_index, text,
					sizeof(text), 0);
				if (strstr(text, needle))
					count++;
				break;
			}
		}
	}
	return count;
}

void hs_runtime_log_threads(
	void)
{
	long thread_index;
	void platform_log(const char *format, ...);

	for (thread_index = data_next_index(hs_thread_data, NONE);
		hs_runtime_globals.initialized && thread_index != NONE;
		thread_index = data_next_index(hs_thread_data, thread_index))
	{
		struct hs_thread_datum *thread = hs_thread_get(thread_index);
		struct hs_stack_frame *frame;
		char calls[512];
		int used = 0;
		int depth = 0;

		calls[0] = 0;
		if (thread->sleep_until == -1)
			continue;
		for (frame = thread->stack;
			frame && frame != (struct hs_stack_frame *)thread->stack_data && depth < 12 && used < (int)sizeof(calls) - 64;
			frame = frame->previous, depth++)
		{
			struct hs_syntax_node *node;
			char const *name = "?";

			if (frame->expression_index == NONE)
				continue;
			node = hs_syntax_get(frame->expression_index);
			if (TEST_FLAG(node->flags, _hs_syntax_node_script_bit))
			{
				if (node->index >= 0 && node->index < global_scenario_get()->hs_scripts.count)
					name = TAG_BLOCK_GET_ELEMENT(&global_scenario_get()->hs_scripts, node->index, struct hs_script)->name;
			}
			else if (TEST_FLAG(node->flags, _hs_syntax_node_primitive_bit))
				name = "(value)";
			else if ((word)node->index < hs_function_table_count || h2_scripts_function_index_valid(node->index))
				name = hs_function_get((word)node->index)->name;
			used += snprintf(calls + used, sizeof(calls) - used, "%s%s", depth ? " < " : "", name);
		}
		platform_log("hs thread %s: sleep %ld (now %ld) stack: %s", hs_thread_format(thread_index),
			(long)thread->sleep_until, (long)game_time_get(), calls);
		/* (what its sleep_until waits for) */
		for (frame = thread->stack, depth = 0;
			frame && frame != (struct hs_stack_frame *)thread->stack_data && depth < 16;
			frame = frame->previous, depth++)
		{
			char const *name = frame->expression_index != NONE ? hs_runtime_node_function_name(frame->expression_index) : NULL;

			if (name && !strcmp(name, "sleep_until"))
			{
				char text[600];

				text[0] = 0;
				hs_runtime_expression_text(hs_syntax_get(hs_syntax_get(frame->expression_index)->data)->next_node_index, text,
					sizeof(text), 0);
				platform_log("hs thread %s:   waits for %s", hs_thread_format(thread_index), text);
				break;
			}
		}
	}
}

/* (the play harness: h2_play.c) the stand-in functions an
expression calls (h2_scripts.c's functions with no Halo 2 behaviour here),
by name into text */
boolean h2_scripts_function_is_stand_in(short function_index);

static void hs_runtime_stand_ins(
	long expression_index,
	char *text,
	long size,
	int depth)
{
	struct hs_syntax_node *node;
	long child;

	if (expression_index == NONE || depth > 24)
		return;
	node = hs_syntax_get(expression_index);
	if (TEST_FLAG(node->flags, _hs_syntax_node_primitive_bit) || TEST_FLAG(node->flags, _hs_syntax_node_script_bit))
		return;
	if (h2_scripts_function_is_stand_in(node->index))
	{
		char const *name = hs_function_get((word)node->index)->name;
		long used = (long)strlen(text);

		if (!strstr(text, name) && used + (long)strlen(name) + 2 < size)
			snprintf(text + used, size - used, "%s%s", used ? " " : "", name);
	}
	if (node->data == NONE)
		return;
	for (child = hs_syntax_get(node->data)->next_node_index; child != NONE; child = hs_syntax_get(child)->next_node_index)
		hs_runtime_stand_ins(child, text, size, depth + 1);
}

/* (the play harness's device census) every call in the scenario's scripts of a
device_ or object_ function whose first argument is an object's name: the
function's name and the name's index, given to the callback; how many */
long hs_runtime_play_device_calls(
	void (*callback)(char const *function, short name_index, void *data),
	void *data)
{
	long index, count = 0;

	for (index = data_next_index(hs_syntax_data, NONE); hs_runtime_globals.initialized && index != NONE;
		index = data_next_index(hs_syntax_data, index))
	{
		struct hs_syntax_node *node = hs_syntax_get(index), *argument;
		char const *name;
		long child;

		if (TEST_FLAG(node->flags, _hs_syntax_node_primitive_bit) || TEST_FLAG(node->flags, _hs_syntax_node_script_bit) ||
			node->data == NONE || !(name = hs_runtime_node_function_name(index)) || strncmp(name, "device_", 7))
			continue;
		child = hs_syntax_get(node->data)->next_node_index;
		if (child == NONE)
			continue;
		argument = hs_syntax_get(child);
		if (!TEST_FLAG(argument->flags, _hs_syntax_node_primitive_bit) || TEST_FLAG(argument->flags, _hs_syntax_node_global_bit) ||
			!(HS_TYPE_IS_OBJECT_NAME(argument->type) || HS_TYPE_IS_OBJECT(argument->type)) || argument->short_value < 0)
			continue;
		callback(name, argument->short_value, data);
		count++;
	}
	return count;
}

/* (the play harness) every script thread sleeping in a sleep_until: its script's
name ("" a command script's), the condition's text and the stand-in
functions it calls, given to the callback; how many */
long hs_runtime_play_waits(
	void (*callback)(char const *script, char const *condition, char const *stand_ins, void *data),
	void *data)
{
	long thread_index, count = 0;

	for (thread_index = data_next_index(hs_thread_data, NONE);
		hs_runtime_globals.initialized && thread_index != NONE;
		thread_index = data_next_index(hs_thread_data, thread_index))
	{
		struct hs_thread_datum *thread = hs_thread_get(thread_index);
		struct hs_stack_frame *frame;
		int depth = 0;

		if (thread->sleep_until <= 0)
			continue;
		for (frame = thread->stack;
			frame && frame != (struct hs_stack_frame *)thread->stack_data && depth < 16;
			frame = frame->previous, depth++)
		{
			char const *name = frame->expression_index != NONE ? hs_runtime_node_function_name(frame->expression_index) : NULL;

			if (name && !strcmp(name, "sleep_until"))
			{
				char text[3000], stand_ins[200];
				long condition = hs_syntax_get(hs_syntax_get(frame->expression_index)->data)->next_node_index;

				text[0] = stand_ins[0] = 0;
				hs_runtime_expression_text(condition, text, sizeof(text), 0);
				hs_runtime_stand_ins(condition, stand_ins, sizeof(stand_ins), 0);
				callback(thread->type == _hs_thread_type_script ? hs_thread_format(thread_index) : "", text, stand_ins, data);
				count++;
				break;
			}
		}
	}
	return count;
}


/* (HALO_H2_RUN, the campaign harness) a watched call logged - Project Ark's */
boolean h2_run_enabled(void);
boolean h2_run_level(void);
char const *h2_run_watched_kind(char const *function_name);
void h2_run_log(char const *kind, char const *format, ...);
static void hs_runtime_h2_run_call(
	long expression_index)
{
	struct scenario *scenario = global_scenario_get();
	struct hs_syntax_node *node = hs_syntax_get(expression_index);
	char const *name = hs_runtime_node_function_name(expression_index);
	char const *kind = h2_run_watched_kind(name);
	char const *strings = (char const *)xbox_pointer(scenario->hs_string_constants.address);
	long string_bytes = scenario->hs_string_constants.size;
	char text[300];
	long used = 0, child;
	char const *thread = hs_runtime_get_executing_thread_name();

	if (!kind)
		return;
	text[0] = 0;
	for (child = hs_syntax_get(node->data)->next_node_index; child != NONE && used < (long)sizeof(text) - 64;
		child = hs_syntax_get(child)->next_node_index)
	{
		struct hs_syntax_node *argument = hs_syntax_get(child);

		if (TEST_FLAG(argument->flags, _hs_syntax_node_primitive_bit))
		{
			if (TEST_FLAG(argument->flags, _hs_syntax_node_global_bit) && argument->short_value >= 0 &&
				argument->short_value < scenario->hs_globals.count)
				used += snprintf(text + used, sizeof(text) - used, " %s", TAG_BLOCK_GET_ELEMENT(&scenario->hs_globals,
					argument->short_value, struct hs_global)->name);
			else if (argument->type == _hs_type_real || argument->constant_type == _hs_type_real)
				used += snprintf(text + used, sizeof(text) - used, " %.2f", (double)argument->real_value);
			else if (argument->type == _hs_type_short_integer || argument->constant_type == _hs_type_short_integer)
				used += snprintf(text + used, sizeof(text) - used, " %d", (int)argument->short_value);
			else if (argument->type == _hs_type_long_integer || argument->constant_type == _hs_type_long_integer)
				used += snprintf(text + used, sizeof(text) - used, " %ld", (long)argument->data);
			else if (argument->type == _hs_type_boolean || argument->constant_type == _hs_type_boolean)
				used += snprintf(text + used, sizeof(text) - used, " %s", argument->boolean_value ? "true" : "false");
			else if (strings && argument->string_offset >= 0 && argument->string_offset < string_bytes &&
				memchr(strings + argument->string_offset, 0, string_bytes - argument->string_offset) &&
				strings[argument->string_offset])
				used += snprintf(text + used, sizeof(text) - used, " %.80s", strings + argument->string_offset);
			else if (argument->type == _hs_type_real)
				used += snprintf(text + used, sizeof(text) - used, " %.2f", (double)argument->real_value);
			else
				used += snprintf(text + used, sizeof(text) - used, " %ld", (long)argument->data);
		}
		else if (TEST_FLAG(argument->flags, _hs_syntax_node_script_bit))
			used += snprintf(text + used, sizeof(text) - used, " (%s)", argument->index >= 0 &&
				argument->index < scenario->hs_scripts.count ?
				TAG_BLOCK_GET_ELEMENT(&scenario->hs_scripts, argument->index, struct hs_script)->name : "?");
		else
		{
			char const *inner = hs_runtime_node_function_name(child);

			used += snprintf(text + used, sizeof(text) - used, " (%s)", inner ? inner : "?");
		}
		if (used >= (long)sizeof(text))
			used = (long)sizeof(text) - 1;
	}
	h2_run_log(kind, "%s%s [%s]", name, text, thread ? thread : "?");
}

void halo2_hs_call(
	long expression_index)
{
	if (h2_run_enabled() && h2_run_level())
		hs_runtime_h2_run_call(expression_index);
}

void halo2_hs_script_start(
	struct hs_script const *script)
{
	if (h2_run_enabled() && h2_run_level() && (script->script_type==_hs_script_startup ||
		script->script_type==_hs_script_dormant))
	{
		h2_run_log("script", "start %s", script->name);
	}
}

/* (a startup or dormant script ended: logged; a Halo 2 level's thread let
go, the script remembered as ended - hs_thread_delete keeps script threads) */
void halo2_hs_script_end(
	long thread_index,
	struct hs_script const *script)
{
	if (h2_run_enabled() && h2_run_level())
		h2_run_log("script", "end %s", script->name);
	if (halo2_hs_threads_on_demand())
	{
		halo2_hs_script_ended((short)hs_thread_get(thread_index)->script_index, 1);
		datum_delete(hs_thread_data, thread_index);
	}
}
#endif
