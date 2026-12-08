/*
|| This file is part of Pike. For copyright information see COPYRIGHT.
|| Pike is distributed under GPL, LGPL and MPL. See the file COPYING
|| for more information.
*/

/*
 * Machine code generator for sparc.
 *
 * Henrik Grubbström 20010720
 *
 * The SPARC backends track their existing deferred stores in the shared
 * machine-state SSA model described in README-SSA.txt.
 *
 * On SPARC and SPARC64, PIKE_SSA_SPARC_JOINS=1 enables experimental
 * register preservation at forward joins. It is disabled by default. The
 * backend tracks the lazily loaded interpreter pointer and cached frame and
 * stack pointers, retaining only registers valid on every incoming path.
 * Stack-pointer agreement includes its logical value and depth; normalizing
 * the deferred byte bias does not change that value. Mark-stack pointers are
 * not retained at joins. Existing deferred stores, call invalidations, delay
 * slots, and word-based code offsets retain their original behavior.
 * PIKE_SSA_STATS=1 reports loads, definitions, stores, joins, first uses that
 * avoid a reload, calls, and emitted code bytes. Compare the same binary with
 * the joins variable unset and set.
 *
 * PIKE_SSA_INTEGER_PROFILE=1 emits per-region execution counters using
 * O3/O5 after consuming branch flags, preserving O4 for rollback. SPARC32
 * uses V7 ADDcc/ADDX for 64-bit counters; SPARC64 uses LDX/ADD/STX and full
 * pointer materialization. Counter sites contain no calls. Unset the flag
 * for performance measurements.
 *
 * PIKE_SSA_SPARC_VECTOR=1 enables SPARC64 far opcode calls through instrs.
 * Vector-enabled bodies initialize the biased address-field base in I3
 * before their first real opcode, after entry labels have been bound.
 * Internal calls skip only SAVE and run this setup; catch re-entry still
 * finds SAVE immediately before its label. The C interface is unchanged.
 * Reachable direct CALLs and non-opcode helpers keep their existing forms.
 * A vectored far call uses LDX/JMPL/delay, with the original delay action
 * and actual JMPL PC retained. The table is static process-owned data.
 *
 * PIKE_SPARC_INLINE_LOOP=1 enables experimental SPARC64 countdown
 * lowering in release builds. The C opcode handles boxed counters
 * and backedges that need to run the evaluator callbacks.
 * PIKE_SPARC_HOIST_COUNTDOWN_POLL=1 also initializes the poll counter
 * address once in source-compiled functions with multiple countdowns
 * and a single entry.
 *
 * Negation uses SUBcc from G0; partial sums use O3 and leave argument banks
 * intact until every ADDcc overflow check succeeds.
 *
 * With SSA enabled, the shared integer value pass described in
 * README-SSA.txt defaults on for 32-bit Pike integers on either ABI and
 * 64-bit integers on SPARC64. Value banks use O0..O2; O3 holds speculative
 * results and O4 saves a balanced unit's input for rollback. The stack-aware
 * lowering shares the banks between live local/stack versions and uses O4
 * to address the Pike stack when publishing side exits. Pointer loads follow
 * the ABI, independently of integer width. Word values use word loads/stores
 * and ICC overflow branches; doublewords use XCC branches. Word
 * arithmetic needs only V7 instructions. SPARC32 with 64-bit Pike integers
 * still uses ordinary emission. Branches use explicit delay-slot NOPs and
 * word displacements; tags use big-endian accesses. Local offsets must fit the
 * load/store immediate field; larger offsets use ordinary emission.
 */

#include "global.h"
#include "svalue.h"
#include "bignum.h"
#include "operators.h"
#include "object.h"
#include "builtin_functions.h"

#include <inttypes.h>

/*
 * Register definitions
 */

#define SPARC_REG_G0	0
#define SPARC_REG_G1	1
#define SPARC_REG_G2	2
#define SPARC_REG_G3	3
#define SPARC_REG_G4	4
#define SPARC_REG_G5	5
#define SPARC_REG_G6	6
#define SPARC_REG_G7	7
#define SPARC_REG_O0	8
#define SPARC_REG_O1	9
#define SPARC_REG_O2	10
#define SPARC_REG_O3	11
#define SPARC_REG_O4	12
#define SPARC_REG_O5	13
#define SPARC_REG_O6	14	/* SP */
#define SPARC_REG_O7	15
#define SPARC_REG_L0	16
#define SPARC_REG_L1	17
#define SPARC_REG_L2	18
#define SPARC_REG_L3	19
#define SPARC_REG_L4	20
#define SPARC_REG_L5	21
#define SPARC_REG_L6	22
#define SPARC_REG_L7	23
#define SPARC_REG_I0	24
#define SPARC_REG_I1	25
#define SPARC_REG_I2	26
#define SPARC_REG_I3	27
#define SPARC_REG_I4	28
#define SPARC_REG_I5	29
#define SPARC_REG_I6	30	/* FP */
#define SPARC_REG_I7	31	/* PC */

/*
 * ALU operations.
 */

#define SPARC_OP3_AND		0x01
#define SPARC_OP3_ANDcc		0x11
#define SPARC_OP3_ANDN		0x05
#define SPARC_OP3_ANDNcc	0x15
#define SPARC_OP3_OR		0x02
#define SPARC_OP3_ORcc		0x12
#define SPARC_OP3_ORN		0x06
#define SPARC_OP3_ORNcc		0x16
#define SPARC_OP3_XOR		0x03
#define SPARC_OP3_XORcc		0x13
#define SPARC_OP3_XNOR		0x07
#define SPARC_OP3_XNORcc	0x17
#define SPARC_OP3_ADD		0x00
#define SPARC_OP3_ADDcc		0x10
#define SPARC_OP3_ADDC		0x08
#define SPARC_OP3_ADDCcc	0x18
#define SPARC_OP3_MULX		0x09
#define SPARC_OP3_SUB		0x04
#define SPARC_OP3_SUBcc		0x14
#define SPARC_OP3_SUBC		0x0c
#define SPARC_OP3_SUBCcc	0x1c
#define SPARC_OP3_SLL		0x25
#define SPARC_OP3_SRL		0x26
#define SPARC_OP3_SRA		0x27
#define SPARC_OP3_RD		0x28
#define SPARC_OP3_JMPL		0x38
#define SPARC_OP3_RETURN	0x39
#define SPARC_OP3_SAVE		0x3c
#define SPARC_OP3_RESTORE	0x3d

#define SPARC_RD_REG_CCR	0x02
#define SPARC_RD_REG_PC		0x05

#define SPARC_ALU_OP(OP3, D, S1, S2, I)	\
    add_to_program(0x80000000|((D)<<25)|((OP3)<<19)|((S1)<<14)|((I)<<13)| \
		   ((S2)&0x1fff))

#define SPARC_OP3_LDUW		0x00
#define SPARC_OP3_LDUH		0x02
#define SPARC_OP3_LDUB		0x01
#define SPARC_OP3_LDSW		0x08
#define SPARC_OP3_LDSH		0x0a
#define SPARC_OP3_LDSB		0x08
#define SPARC_OP3_LDX		0x0b
#define SPARC_OP3_STW		0x04
#define SPARC_OP3_STH		0x06
#define SPARC_OP3_STX		0x0e

#define SPARC_MEM_OP(OP3, D, S1, S2, I) \
    add_to_program(0xc0000000|((D)<<25)|((OP3)<<19)|((S1)<<14)|((I)<<13)| \
		   ((S2)&0x1fff))

#define SPARC_ANDcc(D,S1,S2,I)	SPARC_ALU_OP(SPARC_OP3_ANDcc, D, S1, S2, I)
#define SPARC_OR(D,S1,S2,I)	SPARC_ALU_OP(SPARC_OP3_OR, D, S1, S2, I)
#define SPARC_XOR(D,S1,S2,I)	SPARC_ALU_OP(SPARC_OP3_XOR, D, S1, S2, I)

#define SPARC_SRA(D,S1,S2,I)	SPARC_ALU_OP(SPARC_OP3_SRA, D, S1, S2, I)
#define SPARC_SLL(D,S1,S2,I)	SPARC_ALU_OP(SPARC_OP3_SLL, D, S1, S2, I)

#define SPARC_ADD(D,S1,S2,I)	SPARC_ALU_OP(SPARC_OP3_ADD, D, S1, S2, I)
#define SPARC_SUBcc(D,S1,S2,I)	SPARC_ALU_OP(SPARC_OP3_SUBcc, D, S1, S2, I)

#define SPARC_RD(D, RDREG)	SPARC_ALU_OP(SPARC_OP3_RD, D, RDREG, 0, 0)

#define SPARC_RETURN(S1, S2, I)	SPARC_ALU_OP(SPARC_OP3_RETURN, 0, S1, S2, I)

#define SPARC_JMPL(D,S1,S2,I)	SPARC_ALU_OP(SPARC_OP3_JMPL, D, S1, S2, I)
#define SPARC_RET()		SPARC_JMPL(SPARC_REG_G0, SPARC_REG_I7, 8, 1)
#define SPARC_RESTORE(D,S1,S2,I) SPARC_ALU_OP(SPARC_OP3_RESTORE, D, S1, S2, I)

#define SPARC_LDX(D,S1,S2,I)	SPARC_MEM_OP(SPARC_OP3_LDX, D, S1, S2, I)
#define SPARC_LDUW(D,S1,S2,I)	SPARC_MEM_OP(SPARC_OP3_LDUW, D, S1, S2, I)
#define SPARC_LDUH(D,S1,S2,I)	SPARC_MEM_OP(SPARC_OP3_LDUH, D, S1, S2, I)

#define SPARC_STX(D,S1,S2,I)	SPARC_MEM_OP(SPARC_OP3_STX, D, S1, S2, I)
#define SPARC_STW(D,S1,S2,I)	SPARC_MEM_OP(SPARC_OP3_STW, D, S1, S2, I)
#define SPARC_STH(D,S1,S2,I)	SPARC_MEM_OP(SPARC_OP3_STH, D, S1, S2, I)

#define SPARC_SETHI(D, VAL) \
    add_to_program(0x01000000|((D)<<25)|(((VAL)>>10)&0x3fffff))
#define SPARC_NOOP() SPARC_SETHI(SPARC_REG_G0, 0)

#define SPARC_BA(DISP22, A) \
    add_to_program(0x10800000|((A)<<29)|(((DISP22)>>2)&0x1fffff))

#define SPARC_BE(DISP22, A) \
    add_to_program(0x02800000|((A)<<29)|(((DISP22)>>2)&0x1fffff))

#define SPARC_BNE(DISP22, A) \
    add_to_program(0x12800000|((A)<<29)|(((DISP22)>>2)&0x1fffff))

#define SPARC_CALL(DISP30) \
    add_to_program(0x40000000 | (((DISP30) >> 2) & 0x3fffffff))


#define SET_REG(REG, X) do {						\
    INT64 val_ = X;							\
    INT32 reg_ = REG;							\
    /*fprintf(stderr, "SET_REG(0x%02x, %p)\n", reg_, (void *)val_);*/	\
    if ((-4096 <= val_) && (val_ <= 4095)) {				\
      /* or %g0, val_, reg */						\
      SPARC_OR(reg_, SPARC_REG_G0, val_, 1);				\
    } else if (val_ < 0) {						\
      if ((-0x80000000LL <= val_)) {					\
	/* sethi %hi(~val_) */						\
	SPARC_SETHI(reg_, ~val_);					\
	/* xor reg, %lo(val_)|0x1c00, reg */				\
	SPARC_XOR(reg_, reg_, (val_ & 0x3ff)|0x1c00, 1);		\
      } else {								\
	/* FIXME: SPARC64 */						\
        Pike_fatal("Value out of range: 0x%" PRINTINT64 "x\n", val_);   \
      }									\
    } else {								\
      if (val_ <= 0x7fffffffLL) {					\
	/* sethi %hi(val_), reg */					\
	SPARC_SETHI(reg_, val_);					\
	if (val_ & 0x3ff) {						\
	  /* or reg, %lo(val_), reg */					\
	  SPARC_OR(reg_, reg_, val_ & 0x3ff, 1);			\
	}								\
      } else if (!(val_>>34)) {						\
	/* The top 30 bits are zero. */					\
	SPARC_SETHI(reg_, val_>>2);					\
	SPARC_SLL(reg_, reg_, 2, 1);					\
	if (val_ & 0xfff) {						\
	  SPARC_OR(reg_, reg_, val_ & 0xfff, 1);			\
	}								\
      } else if (val_ <= 0xfffffffffffLL) {				\
	/* The top 20 bits are zero. */					\
	/* sethi %hi(val_>>12), reg */					\
	SPARC_SETHI(reg_, val_>>12);					\
	if (val_ & 0x3ff000) {						\
	  /* or reg, %lo(val_>>12), reg */				\
	  SPARC_OR(reg_, reg_, (val_ & 0x3ff000)>>12, 1);		\
	}								\
	SPARC_SLL(reg_, reg_, 12, 1);					\
	if (val_ & 0xfff) {						\
	  /* or reg, %lo(val_), reg */					\
	  SPARC_OR(reg_, reg_, val_ & 0xfff, 1);			\
	}								\
      } else {								\
	/* FIXME: SPARC64 */						\
        Pike_fatal("Value out of range: 0x%" PRINTINT64 "x\n", val_);   \
      }									\
    }									\
  } while(0)

#ifdef PIKE_BYTECODE_SPARC64
/* The entry frame-save remains one word. Vector-only setup follows it,
 * so both external and internal entries initialize I3. The table has static
 * process lifetime, like the existing interpreter-pointer anchor. Portable
 * program decoding recompiles addresses against the current process. */
#define SPARC_INSTRS_BIAS ((F_MAX_OPCODE - F_OFFSET) / 2)
static int sparc_instrs_enabled = -1;
static unsigned long sparc_instrs_calls;
static int sparc_instrs_entry_pending;

static int sparc_instrs_vector_enabled(void)
{
  if (sparc_instrs_enabled < 0)
    sparc_instrs_enabled = getenv("PIKE_SSA_SPARC_VECTOR") != NULL;
  return sparc_instrs_enabled;
}

/* Delay setup until the first real opcode: F_ENTRY/F_LABEL adjacency is
 * used by catch re-entry to find SAVE via ENTRY_PROLOGUE_SIZE. */
static void sparc_instrs_entry(void)
{
  if (!sparc_instrs_entry_pending) return;
  sparc_instrs_entry_pending = 0;
  SET_REG(SPARC_REG_I3,
          (ptrdiff_t)&instrs[SPARC_INSTRS_BIAS].address);
}

static int sparc_instrs_offset(const void *address, int *offset)
{
  static struct {
    const void *address;
    ptrdiff_t offset;
  } cache[16];
  static unsigned int next;
  ptrdiff_t displacement = 4096;
  unsigned int i;
  if (!sparc_instrs_vector_enabled() || !address) return 0;
  for (i = 0; i < NELEM(cache); i++) {
    if (cache[i].address == address) {
      displacement = cache[i].offset;
      goto found;
    }
  }
  for (i = 0; i < F_MAX_OPCODE - F_OFFSET; i++) {
    if (instrs[i].address == address) {
      displacement = ((ptrdiff_t)i - SPARC_INSTRS_BIAS) *
        (ptrdiff_t)sizeof(struct instr);
      break;
    }
  }
  cache[next].address = address;
  cache[next].offset = displacement;
  next = (next + 1) % NELEM(cache);
 found:
  if (displacement < -4096 || displacement > 4095) return 0;
  *offset = displacement;
  sparc_instrs_calls++;
  return 1;
}
#endif

      /* FIXME: SPARC64 */
#define ADD_CALL(X, DELAY_OK) do {					\
    PIKE_OPCODE_T *ptr_ = (PIKE_OPCODE_T *)(X);				\
    ptrdiff_t delta_;							\
    struct program *p_ = Pike_compiler->new_program;			\
    INT32 off_ = p_->num_program;					\
    /* noop		*/						\
    INT32 delay_ = 0x01000000;						\
    IF_SPARC64(int vector_offset_;) \
									\
    if (DELAY_OK) {							\
      /* Move the previous opcode to the delay-slot. */			\
      delay_ = p_->program[--off_];					\
    } else {								\
      add_to_program(0); /* Placeholder... */				\
    }									\
    p_->num_program--;							\
    /*fprintf(stderr, "call %p (pc:%p)\n", ptr_, p_->program);*/	\
    /* call X	*/							\
    delta_ = ptr_ - (p_->program + off_);				\
    if ((-0x20000000L <= delta_) && (delta_ <= 0x1fffffff)) {		\
      SPARC_CALL((delta_<<2));						\
      add_to_relocations(off_);						\
    } IF_SPARC64(else if (sparc_instrs_offset(ptr_, &vector_offset_)) { \
      SPARC_LDX(SPARC_REG_O7, SPARC_REG_I3, vector_offset_, 1); \
      off_++; /* O7 holds the JMPL address, after the pointer load. */ \
      SPARC_JMPL(SPARC_REG_O7, SPARC_REG_O7, 0, 1); \
    }) else { \
      size_t ptr_val_ = (size_t)ptr_;					\
      IF_SPARC64(if (ptr_val_ <= 0xffffffffLL)) {			\
	/* NOTE: Top 32 bits are zero! */				\
	/* sethi %hi(ptr_val_), %o7 */					\
	SPARC_SETHI(SPARC_REG_O7, ptr_val_);				\
	/* call %o7 + %lo(ptr_val_) */					\
	SPARC_JMPL(SPARC_REG_O7, SPARC_REG_O7, ptr_val_ & 0x3ff, 1);	\
      } IF_SPARC64(else if (ptr_val_ <= 0x3ffffffffLL) {		\
	/* NOTE: Top 30 bits are zero! */				\
	/* sethi %hi(ptr_val_>>2), %o7 */				\
	SPARC_SETHI(SPARC_REG_O7, ptr_val_>>2);				\
	/* sll %o7, 2, %o7 */						\
	SPARC_SLL(SPARC_REG_O7, SPARC_REG_O7, 2, 1);			\
	/* call %o7 + %lo(ptr_val_) */					\
	SPARC_JMPL(SPARC_REG_O7, SPARC_REG_O7, ptr_val_ & 0xfff, 1);	\
      } else if (ptr_val_ <= 0xfffffffffffLL) {				\
	/* The top 20 bits are zero. */					\
	/* sethi %hi(ptr_val_>>12), %o7 */				\
	SPARC_SETHI(SPARC_REG_O7, ptr_val_>>12);			\
	if (ptr_val_ & 0x3ff000) {					\
	  /* or %o7, %lo(ptr_val_>>12), %o7 */				\
	  SPARC_OR(SPARC_REG_O7, SPARC_REG_O7,				\
		   (ptr_val_ & 0x3ff000)>>12, 1);			\
	}								\
	SPARC_SLL(SPARC_REG_O7, SPARC_REG_O7, 12, 1);			\
	/* call %o7 + %lo(ptr_val_) */					\
	SPARC_JMPL(SPARC_REG_O7, SPARC_REG_O7, ptr_val_ & 0xfff, 1);	\
      } else {								\
	Pike_fatal("Address out of range: %p\n", (void *)ptr_);		\
      })								\
    }									\
    add_to_program(delay_);						\
    sparc_last_pc = off_;	/* Value in %o7. */			\
    sparc_codegen_state |= SPARC_CODEGEN_PC_IS_SET;			\
  } while(0)

/*
 * Register conventions:
 *
 * I0	Scratch
 * I3	Biased instrs address-field base in vectored SPARC64 functions
 * I4	Countdown poll counter address in eligible SPARC64 functions
 *
 * I6	Frame pointer
 * I7	Return address
 *
 * L0	Pike_interpreter_pointer
 * L1	Pike_fp
 * L7	&d_flag
 *
 * O6	Stack Pointer
 * O7	Program Counter
 *
 */

#define SPARC_REG_PIKE_IP	SPARC_REG_L0
#define SPARC_REG_PIKE_FP	SPARC_REG_L1
#define SPARC_REG_PIKE_SP	SPARC_REG_L2
#define SPARC_REG_PIKE_MARK_SP	SPARC_REG_L3
#define SPARC_REG_PIKE_OBJ	SPARC_REG_L4
#define SPARC_REG_PIKE_DEBUG	SPARC_REG_L7
#define SPARC_REG_SP		SPARC_REG_O6
#define SPARC_REG_PC		SPARC_REG_O7

/*
 * Code generator state.
 */
unsigned INT32 sparc_codegen_state = 0;
static int sparc_pike_sp_bias = 0;
ptrdiff_t sparc_last_pc = 0;

#ifdef PIKE_ENABLE_SSA
static struct pikecode_ssa_state sparc_ssa;
static unsigned int sparc_sp_value, sparc_sp_next_value;
static INT32 sparc_sp_depth;
static unsigned int sparc_join_unused;
static int sparc_ssa_initialized, sparc_ssa_stats, sparc_ssa_no_joins;
static ptrdiff_t sparc_function_start;
static int sparc_ssa_integer_regions, sparc_ssa_no_integer_stack;
static int sparc_ssa_no_integer_stack_exits;
static int sparc_ssa_no_integer_subtract;
static int sparc_ssa_no_integer_bitwise;
static int sparc_ssa_integer_sizes;
#ifdef PIKE_BYTECODE_SPARC64
static int sparc_ssa_compact_replay;
#endif
static struct {
  unsigned long loads[PIKE_SSA_SLOT_COUNT];
  unsigned long defs[PIKE_SSA_SLOT_COUNT];
  unsigned long stores[PIKE_SSA_SLOT_COUNT];
  unsigned long joins[PIKE_SSA_SLOT_COUNT];
  unsigned long avoided[PIKE_SSA_SLOT_COUNT];
  unsigned long calls, code_bytes;
  unsigned long integer_regions, integer_ops, integer_values;
  unsigned long integer_stack_regions;
  unsigned long integer_stack_exits, integer_subtract_ops, integer_bitwise_ops;
  unsigned long integer_loads_avoided, integer_stores_avoided;
} sparc_stats;

static void sparc_ssa_use(unsigned int bit, enum pikecode_ssa_slot slot)
{
  if ((sparc_join_unused & sparc_codegen_state & bit) != 0) {
    sparc_join_unused &= ~bit;
    if (sparc_ssa_stats) sparc_stats.avoided[slot]++;
  }
}

static void sparc_ssa_load(enum pikecode_ssa_slot slot)
{
  pikecode_ssa_read(&sparc_ssa, slot);
  if (sparc_ssa_stats) sparc_stats.loads[slot]++;
}

static void sparc_ssa_define(enum pikecode_ssa_slot slot, int delta)
{
  pikecode_ssa_define(&sparc_ssa, slot);
  if (slot == PIKE_SSA_SP) sparc_sp_depth += delta;
  if (sparc_ssa_stats) sparc_stats.defs[slot]++;
}

static void sparc_ssa_store(enum pikecode_ssa_slot slot)
{
  struct pikecode_ssa_op op;
  if (!pikecode_ssa_take_store(&sparc_ssa, slot, &op))
    Pike_fatal("SPARC SSA store without a definition.\n");
  if (sparc_ssa_stats) sparc_stats.stores[slot]++;
}

#define SPARC_SSA_USE(SLOT, BIT) sparc_ssa_use(BIT, PIKE_SSA_##SLOT)
#define SPARC_SSA_LOAD(SLOT) sparc_ssa_load(PIKE_SSA_##SLOT)
#define SPARC_SSA_DEFINE(SLOT, DELTA) \
  sparc_ssa_define(PIKE_SSA_##SLOT, DELTA)
#define SPARC_SSA_STORE(SLOT) sparc_ssa_store(PIKE_SSA_##SLOT)
#else
#define SPARC_SSA_USE(SLOT, BIT) do {} while (0)
#define SPARC_SSA_LOAD(SLOT) do {} while (0)
#define SPARC_SSA_DEFINE(SLOT, DELTA) do {} while (0)
#define SPARC_SSA_STORE(SLOT) do {} while (0)
#endif

#ifdef PIKE_BYTECODE_SPARC64
#define PIKE_LDPTR	SPARC_LDX
#define PIKE_STPTR	SPARC_STX
#else /* !PIKE_BYTECODE_SPARC64 */
#define PIKE_LDPTR	SPARC_LDUW
#define PIKE_STPTR	SPARC_STW
#endif /* PIKE_BYTECODE_SPARC64 */

#define LOAD_PIKE_INTERPRETER() do {				\
    SPARC_SSA_USE(IP, SPARC_CODEGEN_IP_IS_SET); \
    if (!(sparc_codegen_state & SPARC_CODEGEN_IP_IS_SET)) {	\
      SET_REG(SPARC_REG_PIKE_IP,				\
	      ((ptrdiff_t)(&Pike_interpreter_pointer)));	\
      PIKE_LDPTR(SPARC_REG_PIKE_IP, SPARC_REG_PIKE_IP, 0, 1);	\
      SPARC_SSA_LOAD(IP); \
      sparc_codegen_state |= SPARC_CODEGEN_IP_IS_SET;		\
    }								\
  } while(0)

#define LOAD_PIKE_FP() do {						\
    SPARC_SSA_USE(FP, SPARC_CODEGEN_FP_IS_SET); \
    if (!(sparc_codegen_state & SPARC_CODEGEN_FP_IS_SET)) {		\
      LOAD_PIKE_INTERPRETER();						\
      /* lduw [ %ip, %offset(Pike_interpreter, frame_pointer) ], %l1 */	\
      PIKE_LDPTR(SPARC_REG_PIKE_FP, SPARC_REG_PIKE_IP,			\
		 OFFSETOF(Pike_interpreter_struct, frame_pointer), 1);	\
      SPARC_SSA_LOAD(FP); \
      sparc_codegen_state |= SPARC_CODEGEN_FP_IS_SET;			\
    }									\
  } while(0)

#define LOAD_PIKE_SP()	do {						\
    SPARC_SSA_USE(SP, SPARC_CODEGEN_SP_IS_SET); \
    if (!(sparc_codegen_state & SPARC_CODEGEN_SP_IS_SET)) {		\
      LOAD_PIKE_INTERPRETER();						\
      /* lduw [ %ip, %offset(Pike_interpreter, stack_pointer) ], %l2 */	\
      PIKE_LDPTR(SPARC_REG_PIKE_SP, SPARC_REG_PIKE_IP,			\
		 OFFSETOF(Pike_interpreter_struct, stack_pointer), 1);	\
      SPARC_SSA_LOAD(SP); \
      sparc_codegen_state |= SPARC_CODEGEN_SP_IS_SET;			\
      sparc_pike_sp_bias = 0;						\
    } else if (sparc_pike_sp_bias > 0xf00) {				\
      /* Make sure there's always space for at least 256 bytes. */	\
      SPARC_ADD(SPARC_REG_PIKE_SP, SPARC_REG_PIKE_SP,			\
		sparc_pike_sp_bias, 1);					\
      sparc_pike_sp_bias = 0;						\
      sparc_codegen_state |= SPARC_CODEGEN_SP_NEEDS_STORE;		\
    }									\
  } while(0)

#define LOAD_PIKE_MARK_SP()	do {						\
    SPARC_SSA_USE(MARK_SP, SPARC_CODEGEN_MARK_SP_IS_SET); \
    if (!(sparc_codegen_state & SPARC_CODEGEN_MARK_SP_IS_SET)) {	\
      LOAD_PIKE_INTERPRETER();						\
      /* lduw [ %ip, %offset(Pike_interpreter, mark_stack_pointer) ], %l2 */	\
      PIKE_LDPTR(SPARC_REG_PIKE_MARK_SP, SPARC_REG_PIKE_IP,		\
		 OFFSETOF(Pike_interpreter_struct, mark_stack_pointer), 1);	\
      SPARC_SSA_LOAD(MARK_SP); \
      sparc_codegen_state |= SPARC_CODEGEN_MARK_SP_IS_SET;		\
    }									\
  } while(0)

#define SPARC_FLUSH_UNSTORED()	do {					\
    if (sparc_pike_sp_bias) {						\
      SPARC_ADD(SPARC_REG_PIKE_SP, SPARC_REG_PIKE_SP,			\
		sparc_pike_sp_bias, 1);					\
      sparc_pike_sp_bias = 0;						\
      sparc_codegen_state |= SPARC_CODEGEN_SP_NEEDS_STORE;		\
    }									\
    if (sparc_codegen_state & SPARC_CODEGEN_MARK_SP_NEEDS_STORE) {	\
      /* stw %pike_mark_sp, [ %ip, %offset(Pike_interpreter, mark_stack_pointer) ] */	\
      PIKE_STPTR(SPARC_REG_PIKE_MARK_SP, SPARC_REG_PIKE_IP,		\
		 OFFSETOF(Pike_interpreter_struct, mark_stack_pointer), 1);	\
      SPARC_SSA_STORE(MARK_SP); \
      sparc_codegen_state &= ~SPARC_CODEGEN_MARK_SP_NEEDS_STORE;	\
    }									\
    if (sparc_codegen_state & SPARC_CODEGEN_SP_NEEDS_STORE) {		\
      /* stw %pike_sp, [ %ip, %offset(Pike_interpreter, stack_pointer) ] */	\
      PIKE_STPTR(SPARC_REG_PIKE_SP, SPARC_REG_PIKE_IP,			\
		 OFFSETOF(Pike_interpreter_struct, stack_pointer), 1);	\
      SPARC_SSA_STORE(SP); \
      sparc_codegen_state &= ~SPARC_CODEGEN_SP_NEEDS_STORE;		\
    }									\
  } while(0)

#define SPARC_UNLOAD_CACHED()					\
  (sparc_codegen_state &= ~(SPARC_CODEGEN_FP_IS_SET|		\
			    SPARC_CODEGEN_SP_IS_SET|		\
			    SPARC_CODEGEN_MARK_SP_IS_SET))

void sparc_flush_codegen_state(void)
{
  SPARC_FLUSH_UNSTORED();
#ifdef PIKE_ENABLE_SSA
  pikecode_ssa_barrier(&sparc_ssa, PIKE_SSA_MERGE);
  pikecode_ssa_reset(&sparc_ssa);
  /* L0 is loaded lazily, rather than supplied by the entry ABI. */
  pikecode_ssa_clobber(&sparc_ssa, PIKE_SSA_IP);
  sparc_join_unused = 0;
  sparc_sp_value = ++sparc_sp_next_value;
  sparc_sp_depth = 0;
#endif
  sparc_codegen_state = 0;
}

#ifdef PIKE_ENABLE_SSA
static void sparc_ssa_report(void)
{
  fprintf(stderr,
          "SSA SPARC%u: loads ip=%lu fp=%lu sp=%lu mark=%lu; "
          "defs sp=%lu mark=%lu; stores sp=%lu mark=%lu; "
          "joins ip=%lu fp=%lu sp=%lu; avoided ip=%lu fp=%lu sp=%lu; "
          "calls=%lu bytes=%lu; joins enabled=%d\n",
          (unsigned)(8 * sizeof(void *)),
          sparc_stats.loads[PIKE_SSA_IP], sparc_stats.loads[PIKE_SSA_FP],
          sparc_stats.loads[PIKE_SSA_SP], sparc_stats.loads[PIKE_SSA_MARK_SP],
          sparc_stats.defs[PIKE_SSA_SP], sparc_stats.defs[PIKE_SSA_MARK_SP],
          sparc_stats.stores[PIKE_SSA_SP], sparc_stats.stores[PIKE_SSA_MARK_SP],
          sparc_stats.joins[PIKE_SSA_IP], sparc_stats.joins[PIKE_SSA_FP],
          sparc_stats.joins[PIKE_SSA_SP], sparc_stats.avoided[PIKE_SSA_IP],
          sparc_stats.avoided[PIKE_SSA_FP], sparc_stats.avoided[PIKE_SSA_SP],
          sparc_stats.calls, sparc_stats.code_bytes, !sparc_ssa_no_joins);
#ifdef PIKE_BYTECODE_SPARC64
  fprintf(stderr, "SSA SPARC64 vector: calls=%lu enabled=%d\n",
          sparc_instrs_calls, sparc_instrs_enabled > 0);
#endif
  fprintf(stderr, "SSA SPARC integers: regions=%lu ops=%lu values=%lu "
          "loads avoided=%lu stores avoided=%lu stack regions=%lu "
          "stack exits=%lu subtract ops=%lu bitwise ops=%lu; enabled=%d\n",
          sparc_stats.integer_regions, sparc_stats.integer_ops,
          sparc_stats.integer_values, sparc_stats.integer_loads_avoided,
          sparc_stats.integer_stores_avoided, sparc_stats.integer_stack_regions,
          sparc_stats.integer_stack_exits, sparc_stats.integer_subtract_ops,
          sparc_stats.integer_bitwise_ops, sparc_integer_regions_enabled());
}

static void sparc_integer_pair_start_function(void);

void sparc_start_function(int UNUSED(store_lines))
{
  if (!sparc_ssa_initialized) {
    sparc_ssa_initialized = 1;
    pikecode_ssa_integer_profile_init();
    sparc_ssa_stats = getenv("PIKE_SSA_STATS") != NULL;
    sparc_ssa_integer_sizes = getenv("PIKE_SSA_SPARC_INTEGER_SIZES") != NULL;
#ifdef PIKE_BYTECODE_SPARC64
    sparc_ssa_compact_replay = getenv("PIKE_SSA_SPARC_COMPACT_REPLAY") != NULL;
#endif
    sparc_ssa_no_joins = getenv("PIKE_SSA_SPARC_JOINS") == NULL;
    sparc_ssa_integer_regions = getenv("PIKE_SSA_NO_INTEGER_REGIONS") == NULL;
    sparc_ssa_no_integer_stack = getenv("PIKE_SSA_NO_INTEGER_STACK") != NULL;
    sparc_ssa_no_integer_stack_exits =
      getenv("PIKE_SSA_NO_INTEGER_STACK_EXITS") != NULL;
    sparc_ssa_no_integer_subtract =
      getenv("PIKE_SSA_NO_INTEGER_SUBTRACT") != NULL;
    sparc_ssa_no_integer_bitwise =
      getenv("PIKE_SSA_NO_INTEGER_BITWISE") != NULL;
    if (sparc_ssa_stats) atexit(sparc_ssa_report);
  }
  sparc_integer_pair_start_function();
  sparc_function_start = Pike_compiler->new_program->num_program;
}

void sparc_end_function(int UNUSED(store_lines))
{
  SPARC_FLUSH_UNSTORED();
  pikecode_ssa_barrier(&sparc_ssa, PIKE_SSA_FUNCTION);
  if (sparc_ssa_stats)
    sparc_stats.code_bytes +=
      (Pike_compiler->new_program->num_program - sparc_function_start) *
      sizeof(PIKE_OPCODE_T);
}

unsigned int sparc_codegen_sp_value(void) { return sparc_sp_value; }
INT32 sparc_codegen_sp_depth(void) { return sparc_sp_depth; }

int sparc_codegen_state_valid(void)
{
  return sparc_codegen_state & (SPARC_CODEGEN_IP_IS_SET |
                               SPARC_CODEGEN_FP_IS_SET |
                               SPARC_CODEGEN_SP_IS_SET);
}

void sparc_flush_codegen_state_keep(int keep)
{
  unsigned int value = sparc_sp_value;
  INT32 depth = sparc_sp_depth;
  int slot;
  static const unsigned int bits[PIKE_SSA_SLOT_COUNT] = {
    SPARC_CODEGEN_IP_IS_SET, SPARC_CODEGEN_SP_IS_SET,
    SPARC_CODEGEN_FP_IS_SET, 0, 0
  };
  /* Normalize the fallthrough bias before publishing the target address.
   * Branch predecessors have already normalized it before their C helper. */
  sparc_flush_codegen_state();
  if (sparc_ssa_no_joins) return;
  sparc_codegen_state |= keep;
  sparc_join_unused = keep;
  if (keep & SPARC_CODEGEN_SP_IS_SET) {
    sparc_sp_value = value;
    sparc_sp_depth = depth;
  }
  for (slot = 0; slot < PIKE_SSA_SLOT_COUNT; slot++) {
    if (!(keep & bits[slot])) continue;
    pikecode_ssa_merge_reg(&sparc_ssa, slot);
    if (sparc_ssa_stats) sparc_stats.joins[slot]++;
  }
}
#endif

#define ADJUST_PIKE_PC(NEW_PC)	do {			\
    sparc_last_pc = NEW_PC;				\
    sparc_codegen_state |= SPARC_CODEGEN_PC_IS_SET;	\
  } while(0)

#if 0
static void sparc_trace_fun(PIKE_OPCODE_T *pc)
{
  struct program *prog = NULL;
  if (Pike_fp->current_object && (prog = Pike_fp->current_object->prog)) {
    struct pike_string *fname;
    INT32 lineno;
    if (fname = low_get_line(pc + 4, prog, &lineno)) {
      fprintf(stderr, "TRACE: %p: %s:%d\n",
	      pc, fname->str, lineno);
      free_string(fname);
      return;
    }
  }
  fprintf(stderr, "TRACE: %p: %p, %p\n",
	  pc, Pike_fp->current_object, prog);
}
#endif /* 0 */

/*
 * Allocate a stack frame.
 *
 * Note that the prologue size must be constant.
 */
void sparc_ins_entry(void)
{
#ifdef PIKE_BYTECODE_SPARC64
  /* save	%sp, -224, %sp */
  add_to_program(0x81e02000|(SPARC_REG_SP<<25)|
		 (SPARC_REG_SP<<14)|((-176)&0x1fff));
#else /* !PIKE_BYTECODE_SPARC64 */
  /* save	%sp, -112, %sp */
  add_to_program(0x81e02000|(SPARC_REG_SP<<25)|
		 (SPARC_REG_SP<<14)|((-112)&0x1fff));
#endif /* PIKE_BYTECODE_SPARC64 */
#if 0
  SPARC_OR(SPARC_REG_O0, SPARC_REG_G0, SPARC_REG_O7, 0);
  ADD_CALL(sparc_trace_fun, 1);
#endif /* 0 */
  FLUSH_CODE_GENERATOR_STATE();
#ifdef PIKE_BYTECODE_SPARC64
  sparc_instrs_entry_pending = sparc_instrs_vector_enabled();
#endif
}

/* Update Pike_fp->pc */
void sparc_update_pc(void)
{
  LOAD_PIKE_FP();
#ifdef PIKE_BYTECODE_SPARC64
  /* The ASR registers are implementation specific in Sparc V7 and V8. */
  /* rd %pc, %o7 */
  SPARC_RD(SPARC_REG_O7, SPARC_RD_REG_PC);
#else /* !0 */
  /* call .+8 */
  SPARC_CALL(8);
  /* The new %o7 is available in the delay slot. */
#endif /* 0 */
  /* stw %o7, [ %pike_fp + pc ] */
  PIKE_STPTR(SPARC_REG_O7, SPARC_REG_PIKE_FP, OFFSETOF(pike_frame, pc), 1);
}

/*
 * Opcode implementations.
 */

#define MAKE_TYPE_WORD(TYPE, SUB_TYPE)	(((TYPE) << 16)|(SUB_TYPE))

static void sparc_incr_mark_sp(int delta)
{
  LOAD_PIKE_MARK_SP();
  /* add %pike_mark_sp, %pike_mark_sp, 4 * delta */
  SPARC_ADD(SPARC_REG_PIKE_MARK_SP, SPARC_REG_PIKE_MARK_SP,
	    sizeof(void *)*delta, 1);
  SPARC_SSA_DEFINE(MARK_SP, delta);
  sparc_codegen_state |= SPARC_CODEGEN_MARK_SP_NEEDS_STORE;
}

static void sparc_mark(ptrdiff_t off)
{
  LOAD_PIKE_SP();
  LOAD_PIKE_MARK_SP();
  off *= sizeof(struct svalue);
  off += sparc_pike_sp_bias;
  if (off) {
    if ((-4096 <= off) && (off < 4096)) {
      /* add %i0, %pike_sp, off */
      SPARC_ADD(SPARC_REG_I0, SPARC_REG_PIKE_SP, off, 1);
    } else {
      SET_REG(SPARC_REG_I0, off);
      /* add %i0, %pike_sp, %i0 */
      SPARC_ADD(SPARC_REG_I0, SPARC_REG_PIKE_SP, SPARC_REG_I0, 0);
    }
    /* stw %i0, [ %pike_mark_sp, %g0 ] */
    PIKE_STPTR(SPARC_REG_I0, SPARC_REG_PIKE_MARK_SP, SPARC_REG_G0, 0);
  } else {
    /* stw %pike_sp, [ %pike_mark_sp, %g0 ] */
    PIKE_STPTR(SPARC_REG_PIKE_SP, SPARC_REG_PIKE_MARK_SP, SPARC_REG_G0, 0);
  }
  sparc_incr_mark_sp(1);
}

static void sparc_push_int(INT_TYPE x, int sub_type)
{
  INT32 type_word = MAKE_TYPE_WORD(PIKE_T_INT, sub_type);
  int reg = SPARC_REG_G0;

  LOAD_PIKE_SP();

#ifdef PIKE_DEBUG
  if (sizeof(struct svalue) > 8) {
    size_t e;
    for (e = 4; e < sizeof(struct svalue); e += 4) {
      /* Pad until we reach the anything field. */
      if (e == OFFSETOF(svalue, u.integer)) continue;
      /* stw %g0, [ %pike_sp, e ] */
      SPARC_STW(SPARC_REG_G0, SPARC_REG_PIKE_SP, sparc_pike_sp_bias + e, 1);
    }
  }
#endif /* PIKE_DEBUG */
  if (x) {
    SET_REG(SPARC_REG_I1, x);
    reg = SPARC_REG_I1;
  }
  if (sizeof(INT_TYPE) == 4) {
    SPARC_STW(reg, SPARC_REG_PIKE_SP,
	      sparc_pike_sp_bias + OFFSETOF(svalue, u.integer), 1);
  } else {
    SPARC_STX(reg, SPARC_REG_PIKE_SP,
	      sparc_pike_sp_bias + OFFSETOF(svalue, u.integer), 1);
  }
  if (!type_word) {
    reg = SPARC_REG_G0;
  } else if (x != type_word) {
    SET_REG(SPARC_REG_I1, type_word);
    reg = SPARC_REG_I1;
  }
  /* stw %reg, [ %pike_sp ] */
  SPARC_STW(reg, SPARC_REG_PIKE_SP, sparc_pike_sp_bias, 1);
  sparc_pike_sp_bias += sizeof(struct svalue);
  SPARC_SSA_DEFINE(SP, 1);
  sparc_codegen_state |= SPARC_CODEGEN_SP_NEEDS_STORE;
}

static void sparc_push_lfun(unsigned int no)
{
  LOAD_PIKE_FP();
  LOAD_PIKE_SP();
  /* lduw [ %pike_fp, %offset(pike_frame, current_object) ], %pike_obj */
  PIKE_LDPTR(SPARC_REG_PIKE_OBJ, SPARC_REG_PIKE_FP,
	     OFFSETOF(pike_frame, current_object), 1);
  /* stw %pike_obj, [ %pike_sp, %offset(svalue, u.object) ] */
  PIKE_STPTR(SPARC_REG_PIKE_OBJ, SPARC_REG_PIKE_SP,
	     sparc_pike_sp_bias + OFFSETOF(svalue, u.object), 1);
  /* lduw [ %pike_obj, %offset(object, refs) ], %i0 */
  SPARC_LDUW(SPARC_REG_I0, SPARC_REG_PIKE_OBJ,
	     OFFSETOF(object, refs), 1);
  /* add %i0, 1, %i0 */
  SPARC_ADD(SPARC_REG_I0, SPARC_REG_I0, 1, 1);
  /* lduw [ %pike_fp, %offset(pike_frame, context) ], %i1 */
  PIKE_LDPTR(SPARC_REG_I1, SPARC_REG_PIKE_FP,
	     OFFSETOF(pike_frame, context), 1);
  /* stw %i0, [ %pike_obj, %offset(object, refs) ] */
  SPARC_STW(SPARC_REG_I0, SPARC_REG_PIKE_OBJ,
	    OFFSETOF(object, refs), 1);
  /* lduh [ %i1, %offset(inherit, identifier_level ], %i1 */
  SPARC_LDUH(SPARC_REG_I1, SPARC_REG_I1,
	     OFFSETOF(inherit, identifier_level), 1);
  SET_REG(SPARC_REG_I2, (no & 0xffff) | (PIKE_T_FUNCTION << 16));
  /* add %i1, %i2, %i1 */
  SPARC_ADD(SPARC_REG_I1, SPARC_REG_I1, SPARC_REG_I2, 0);
  /* stw %i1, [ %pike_sp, %g0 ] */
  SPARC_STW(SPARC_REG_I1, SPARC_REG_PIKE_SP, sparc_pike_sp_bias, 1);
  sparc_pike_sp_bias += sizeof(struct svalue);
  SPARC_SSA_DEFINE(SP, 1);
  sparc_codegen_state |= SPARC_CODEGEN_SP_NEEDS_STORE;
}

void sparc_local_lvalue(unsigned int no)
{
  LOAD_PIKE_SP();
  LOAD_PIKE_FP();
  SET_REG(SPARC_REG_I0, T_SVALUE_PTR);
  /* sth %i0, [ %pike_sp, %g0 ] */
  SPARC_STH(SPARC_REG_I0, SPARC_REG_PIKE_SP, sparc_pike_sp_bias, 1);
  SET_REG(SPARC_REG_I0, T_VOID);
  no *= sizeof(struct svalue);
  if (no < 4096) {
    /* lduw [ %pike_fp, %offset(pike_frame, locals) ], %i2 */
    PIKE_LDPTR(SPARC_REG_I2, SPARC_REG_PIKE_FP,
	       OFFSETOF(pike_frame, locals), 1);
    /* add %i2, no * sizeof(struct svalue), %i2 */
    SPARC_ADD(SPARC_REG_I2, SPARC_REG_I2, no, 1);
  } else {
    SET_REG(SPARC_REG_I1, no);
    /* lduw [ %pike_fp, %offset(pike_frame, locals) ], %i2 */
    PIKE_LDPTR(SPARC_REG_I2, SPARC_REG_PIKE_FP,
	       OFFSETOF(pike_frame, locals), 1);
    /* add %i2, %i1, %i2 */
    SPARC_ADD(SPARC_REG_I2, SPARC_REG_I2, SPARC_REG_I1, 0);
  }
  /* stw %i2, [ %pike_sp, %offset(svalue, u.lval) ] */
  PIKE_STPTR(SPARC_REG_I2, SPARC_REG_PIKE_SP,
	     sparc_pike_sp_bias + OFFSETOF(svalue, u.lval), 1);
  sparc_pike_sp_bias += sizeof(struct svalue) * 2;
  SPARC_SSA_DEFINE(SP, 2);
  /* sth %i0, [ %pike_sp , -sizeof(struct svalue) ] */
  SPARC_STH(SPARC_REG_I0, SPARC_REG_PIKE_SP,
	    sparc_pike_sp_bias - sizeof(struct svalue), 1);
  sparc_codegen_state |= SPARC_CODEGEN_SP_NEEDS_STORE;
}

/*
 *
 */

#ifdef PIKE_DEBUG
void sparc_debug_check_registers(int state,
				 struct Pike_interpreter_struct *cached_ip,
				 struct pike_frame *cached_fp,
				 struct svalue *cached_sp,
				 struct svalue **cached_mark_sp)
{
  if (((state & SPARC_CODEGEN_IP_IS_SET) &&
       (cached_ip != Pike_interpreter_pointer)) ||
      ((state & SPARC_CODEGEN_FP_IS_SET) &&
       (cached_fp != Pike_interpreter.frame_pointer)) ||
      ((state & SPARC_CODEGEN_SP_IS_SET) &&
       (cached_sp != Pike_interpreter.stack_pointer)) ||
      ((state & SPARC_CODEGEN_MARK_SP_IS_SET) &&
       (cached_mark_sp != Pike_interpreter.mark_stack_pointer))) {
#ifdef PIKE_BYTECODE_SPARC64
    Pike_fatal("Bad machine code cache key (0x%04x):\n"
               "Cached: ip:0x%016"PRIx64", fp:0x%016"PRIx64", "
               "sp:0x%016"PRIx64", m_sp:0x%016"PRIx64"\n"
               "  Real: ip:0x%016"PRIx64", fp:0x%016"PRIx64", "
               "sp:0x%016"PRIx64", m_sp:0x%016"PRIx64"\n",
               state,
               (INT64)cached_ip, (INT64)cached_fp,
               (INT64)cached_sp, (INT64)cached_mark_sp,
               (INT64)Pike_interpreter_pointer,
               (INT64)Pike_interpreter.frame_pointer,
               (INT64)Pike_interpreter.stack_pointer,
               (INT64)Pike_interpreter.mark_stack_pointer);
#else
    Pike_fatal("Bad machine code cache key (0x%04x):\n"
               "Cached: ip:0x%08"PRIx32", fp:0x%08"PRIx32", "
               "sp:0x%08"PRIx32", m_sp:0x%08"PRIx32"\n"
               "  Real: ip:0x%08"PRIx32", fp:0x%08"PRIx32", "
               "sp:0x%08"PRIx32", m_sp:0x%08"PRIx32"\n",
	       state,
	       (INT32)cached_ip, (INT32)cached_fp,
	       (INT32)cached_sp, (INT32)cached_mark_sp,
	       (INT32)Pike_interpreter_pointer,
	       (INT32)Pike_interpreter.frame_pointer,
	       (INT32)Pike_interpreter.stack_pointer,
	       (INT32)Pike_interpreter.mark_stack_pointer);
#endif
  }
}

static void ins_sparc_debug()
{
  int state = sparc_codegen_state;
  if (state & SPARC_CODEGEN_SP_NEEDS_STORE) {
    state &= ~SPARC_CODEGEN_SP_IS_SET;
  }
  if (state & SPARC_CODEGEN_MARK_SP_NEEDS_STORE) {
    state &= ~SPARC_CODEGEN_MARK_SP_IS_SET;
  }
  if (state &
      (SPARC_CODEGEN_FP_IS_SET|SPARC_CODEGEN_SP_IS_SET|
       SPARC_CODEGEN_IP_IS_SET|SPARC_CODEGEN_MARK_SP_IS_SET)) {
    SET_REG(SPARC_REG_PIKE_DEBUG, ((ptrdiff_t)(&d_flag)));
    SPARC_LDUW(SPARC_REG_PIKE_DEBUG, SPARC_REG_PIKE_DEBUG, SPARC_REG_G0, 0);
    SPARC_SUBcc(SPARC_REG_G0, SPARC_REG_PIKE_DEBUG, SPARC_REG_G0, 0);
    SET_REG(SPARC_REG_O0, state);
#ifdef PIKE_BYTECODE_SPARC64
    SPARC_BE(8*4, 0);
    SPARC_OR(SPARC_REG_O1, SPARC_REG_PIKE_IP, SPARC_REG_G0, 0);
    SPARC_SETHI(SPARC_REG_O7, ((ptrdiff_t)sparc_debug_check_registers)>>2);
    SPARC_OR(SPARC_REG_O2, SPARC_REG_PIKE_FP, SPARC_REG_G0, 0);
    SPARC_SLL(SPARC_REG_O7, SPARC_REG_O7, 2, 1);
    SPARC_ADD(SPARC_REG_O3, SPARC_REG_PIKE_SP, sparc_pike_sp_bias, 1);
    SPARC_JMPL(SPARC_REG_O7, SPARC_REG_O7,
	       ((ptrdiff_t)sparc_debug_check_registers) & 0xfff, 1);
    SPARC_OR(SPARC_REG_O4, SPARC_REG_PIKE_MARK_SP, SPARC_REG_G0, 0);
#else /* !PIKE_BYTECODE_SPARC64 */
    /* NOTE: Assumes ADD_CALL below is a single instruction. */
    SPARC_BE(6*4, 0);
    SPARC_OR(SPARC_REG_O1, SPARC_REG_PIKE_IP, SPARC_REG_G0, 0);
    SPARC_OR(SPARC_REG_O2, SPARC_REG_PIKE_FP, SPARC_REG_G0, 0);
    SPARC_ADD(SPARC_REG_O3, SPARC_REG_PIKE_SP, sparc_pike_sp_bias, 1);
    SPARC_OR(SPARC_REG_O4, SPARC_REG_PIKE_MARK_SP, SPARC_REG_G0, 0);
    ADD_CALL(sparc_debug_check_registers, 1);
#endif /* PIKE_BYTECODE_SPARC64 */
  }
}
#else /* !PIKE_DEBUG */
#define ins_sparc_debug()
#endif /* PIKE_DEBUG */

static void low_ins_call(void *addr, int delay_ok, int i_flags)
{
  LOAD_PIKE_INTERPRETER();
  SPARC_FLUSH_UNSTORED();

  {
    static int last_prog_id=-1;
    static size_t last_num_linenumbers=(size_t)~0;
    if(last_prog_id != Pike_compiler->new_program->id ||
       last_num_linenumbers != Pike_compiler->new_program->num_linenumbers)
    {
      last_prog_id=Pike_compiler->new_program->id;
      last_num_linenumbers = Pike_compiler->new_program->num_linenumbers;

      LOAD_PIKE_FP();

      /* Note: We fill the delay slot with the following opcode.
       *       This works since the new %o7 is available immediately.
       *       (Sparc Architecture Manual V9 p149.)
       */

      /* stw %o7, [ %pike_fp, %offsetof(pike_frame, pc) ] */
      PIKE_STPTR(SPARC_REG_O7, SPARC_REG_PIKE_FP, OFFSETOF(pike_frame, pc), 1);

      delay_ok = 1;
    }
  }

#ifdef PIKE_ENABLE_SSA
  pikecode_ssa_barrier(&sparc_ssa, PIKE_SSA_CALL);
  if (sparc_ssa_stats) sparc_stats.calls++;
#endif
  ADD_CALL(addr, delay_ok);

#if 1
  /* Invalidate cached values if needed. */
  if (i_flags & (I_UPDATE_SP|I_UPDATE_M_SP|I_UPDATE_FP)) {
    if (i_flags & I_UPDATE_SP) {
      sparc_codegen_state &= ~SPARC_CODEGEN_SP_IS_SET;
#ifdef PIKE_ENABLE_SSA
      pikecode_ssa_clobber(&sparc_ssa, PIKE_SSA_SP);
      sparc_join_unused &= ~SPARC_CODEGEN_SP_IS_SET;
      sparc_sp_value = ++sparc_sp_next_value;
      sparc_sp_depth = 0;
#endif
    }
    if (i_flags & I_UPDATE_M_SP) {
      sparc_codegen_state &= ~SPARC_CODEGEN_MARK_SP_IS_SET;
#ifdef PIKE_ENABLE_SSA
      pikecode_ssa_clobber(&sparc_ssa, PIKE_SSA_MARK_SP);
      sparc_join_unused &= ~SPARC_CODEGEN_MARK_SP_IS_SET;
#endif
    }
    if (i_flags & I_UPDATE_FP) {
      sparc_codegen_state &= ~SPARC_CODEGEN_FP_IS_SET;
#ifdef PIKE_ENABLE_SSA
      pikecode_ssa_clobber(&sparc_ssa, PIKE_SSA_FP);
      sparc_join_unused &= ~SPARC_CODEGEN_FP_IS_SET;
#endif
    }
  }
#else /* !1 */
  /* This is probably only needed for some instructions, but... */
  SPARC_UNLOAD_CACHED();
#endif /* 1 */
}

static void low_ins_f_byte(unsigned int b, int delay_ok)
{
  void *addr;

  b-=F_OFFSET;
#ifdef PIKE_DEBUG
  if(b > MAX_SUPPORTED_INSTR)
    Pike_error("Instruction too big %d\n",b);
#endif

  addr = instrs[b].address;

#ifdef PIKE_DEBUG
  if (d_flag < 3)
#endif
  /* This is not very pretty */
  switch(b)
  {
  case F_MARK2 - F_OFFSET:
    sparc_mark(0);
    /* FALLTHRU */
  case F_SYNCH_MARK - F_OFFSET:
  case F_MARK - F_OFFSET:
    sparc_mark(0);
    return;

  case F_POP_MARK - F_OFFSET:
    sparc_incr_mark_sp(-1);
    return;
  case F_UNDEFINED - F_OFFSET:
    sparc_push_int(0, 1);
    return;

  case F_MARK_AND_CONST0 - F_OFFSET:
    sparc_mark(0);
    /* FALLTHRU */
  case F_CONST0 - F_OFFSET:
    sparc_push_int(0, 0);
    return;

  case F_MARK_AND_CONST1 - F_OFFSET:
    sparc_mark(0);
    /* FALLTHRU */
  case F_CONST1 - F_OFFSET:
    sparc_push_int(1, 0);
    return;

  case F_CONST_1 - F_OFFSET:
    sparc_push_int(-1, 0);
    return;
  case F_BIGNUM - F_OFFSET:
    sparc_push_int(0x7fffffff, 0);
    return;

  case F_EXIT_CATCH - F_OFFSET:
    sparc_push_int(0, 1);
    addr = instrs[b = F_ESCAPE_CATCH-F_OFFSET].address;
    break;

  case F_MAKE_ITERATOR - F_OFFSET:
    {
      SET_REG(SPARC_REG_O0, 1);
      delay_ok = 1;
      addr = (void *)f_get_iterator;
    }
    break;

  case F_ADD - F_OFFSET:
    SET_REG(SPARC_REG_O0, 2);
    delay_ok = 1;
    addr = (void *)f_add;
    break;
    /* F_ZERO_TYPE? */
  }

  low_ins_call(addr, delay_ok, instrs[b].flags);
}

void ins_f_byte(unsigned int opcode)
{
  IF_SPARC64(sparc_instrs_entry();)
  ins_sparc_debug();
  low_ins_f_byte(opcode, 0);
}

#if defined(PIKE_BYTECODE_SPARC64) && !defined(PIKE_DEBUG)
#include "las.h"
#include "peep.h"

static enum {
  COUNTDOWN_POLL_INLINE,
  COUNTDOWN_POLL_PENDING,
  COUNTDOWN_POLL_HOISTED
} sparc_countdown_poll_address;

static int sparc_inline_loop_enabled(void)
{
  static int enabled = -1;
  if (enabled < 0) enabled = getenv("PIKE_SPARC_INLINE_LOOP") != NULL;
  return enabled;
}

void sparc_prepare_function_code(const p_instr *code, ptrdiff_t length,
                                 int from_docode)
{
  ptrdiff_t i = 0;
  int loops = 0;

  sparc_countdown_poll_address = COUNTDOWN_POLL_INLINE;
  if (!from_docode || !getenv("PIKE_SPARC_HOIST_COUNTDOWN_POLL") ||
      !sparc_inline_loop_enabled())
    return;

  /* Internal calls skip SAVE and reach F_START_FUNCTION. Catch and
   * generator re-entry can start at other points in the function. */
  while (i < length && (code[i].opcode == F_LABEL || code[i].opcode == F_NOP))
    i++;
  if (i + 1 >= length || code[i].opcode != F_ENTRY ||
      code[i + 1].opcode != F_START_FUNCTION)
    return;

  for (i += 2; i < length; i++) {
    switch (code[i].opcode) {
    case F_ENTRY:
    case F_START_FUNCTION:
    case F_CATCH:
    case F_CATCH_AT:
    case F_GENERATOR:
    case F_RESTORE_STACK_FROM_LOCAL:
    case F_SAVE_STACK_TO_LOCAL:
      return;
    case F_LOOP:
      loops++;
      break;
    }
  }
  if (loops >= 2) sparc_countdown_poll_address = COUNTDOWN_POLL_PENDING;
}

void sparc_ins_start_function(void)
{
  if (sparc_countdown_poll_address == COUNTDOWN_POLL_PENDING) {
    SET_REG(SPARC_REG_I4, (ptrdiff_t)&fast_check_threads_counter);
    sparc_countdown_poll_address = COUNTDOWN_POLL_HOISTED;
  }
}

INT32 sparc_ins_f_jump_to(unsigned int opcode, INT32 target)
{
  const INT32 counter = -(INT32)sizeof(struct svalue);
  const INT32 type = counter + (INT32)OFFSETOF(svalue, tu);
  const INT32 value = counter + (INT32)OFFSETOF(svalue, u.integer);
  INT32 boxed, exhausted, poll, skip, displacement;
  int poll_address = SPARC_REG_O2;

  if (opcode != F_LOOP || target < 0 || sizeof(INT_TYPE) != 8) return -1;
  if (MAKE_TYPE_WORD(PIKE_T_INT, NUMBER_NUMBER) != 0) return -1;
  /* The backedge uses a signed 22-bit word displacement. Allow room for
   * the instructions emitted before the branch. */
  if (PIKE_PC - (size_t)target >= (1U << 21) - 64) return -1;
  if (!sparc_inline_loop_enabled()) return -1;

  sparc_instrs_entry();
  LOAD_PIKE_INTERPRETER();
  SPARC_FLUSH_UNSTORED();
  LOAD_PIKE_SP();
  /* Both the slow call and following opcodes can use this source PC. */
  sparc_update_pc();

  SPARC_LDUW(SPARC_REG_O0, SPARC_REG_PIKE_SP, type, 1);
  boxed = PIKE_PC;
  add_to_program(0x0ac00000 | (SPARC_REG_O0 << 14)); /* brnz,pn */
  SPARC_LDX(SPARC_REG_O1, SPARC_REG_PIKE_SP, value, 1);
  exhausted = PIKE_PC;
  add_to_program(0x04c00000 | (SPARC_REG_O1 << 14)); /* brlez,pn */
  SPARC_NOOP();

  /* Leave the stack and counter intact when the C opcode must poll. */
  if (sparc_countdown_poll_address == COUNTDOWN_POLL_HOISTED) {
    poll_address = SPARC_REG_I4;
  } else {
    SET_REG(SPARC_REG_O2, (ptrdiff_t)&fast_check_threads_counter);
  }
  SPARC_LDUW(SPARC_REG_O3, poll_address, 0, 1);
  SPARC_ADD(SPARC_REG_O3, SPARC_REG_O3, 1, 1);
  SPARC_SUBcc(SPARC_REG_G0, SPARC_REG_O3, 256, 1);
  poll = PIKE_PC;
  add_to_program(0x16400000); /* bge,pn %icc */
  SPARC_ADD(SPARC_REG_O1, SPARC_REG_O1, -1, 1);
  SPARC_STW(SPARC_REG_O3, poll_address, 0, 1);

  /* SPARC_BA's forward-only mask omits the displacement sign bit. */
  add_to_program(0x10800000 | (((unsigned INT32)target - PIKE_PC) & 0x3fffff));
  SPARC_STX(SPARC_REG_O1, SPARC_REG_PIKE_SP, value, 1);

  upd_pointer(exhausted, read_pointer(exhausted) | (PIKE_PC - exhausted));
  SPARC_ADD(SPARC_REG_PIKE_SP, SPARC_REG_PIKE_SP, counter, 1);
  skip = PIKE_PC;
  SPARC_BA(0, 0);
  SPARC_STX(SPARC_REG_PIKE_SP, SPARC_REG_PIKE_IP,
            OFFSETOF(Pike_interpreter_struct, stack_pointer), 1);

  upd_pointer(boxed, read_pointer(boxed) | (PIKE_PC - boxed));
  upd_pointer(poll, read_pointer(poll) | (PIKE_PC - poll));
  low_ins_f_byte(F_LOOP, 0);
  displacement = PIKE_PC;
  ins_pointer(-1);
  upd_pointer(skip, read_pointer(skip) | (PIKE_PC - skip));
  sparc_flush_codegen_state();
  return displacement;
}
#endif

void ins_f_byte_with_arg(unsigned int a, INT32 b)
{
  IF_SPARC64(sparc_instrs_entry();)
  ins_sparc_debug();

  switch(a) {
  case F_NUMBER:
    sparc_push_int(b, 0);
    return;
  case F_NEG_NUMBER:
    /* Widen before negating; narrow Pike integers need bignum promotion. */
    if (sizeof(INT_TYPE) == 4 && INT32_NEG_OVERFLOW(b)) break;
    sparc_push_int(-(INT_TYPE)b, 0);
    return;
  case F_LFUN:
    sparc_push_lfun(b);
    return;
  case F_MARK_X:
    sparc_mark(-(ptrdiff_t)b);
    return;
  case F_LOCAL_LVALUE:
    sparc_local_lvalue(b);
    return;
  case F_POS_INT_INDEX:
    sparc_push_int(b, 0);
    low_ins_f_byte(F_INDEX, 1);
    return;
  case F_NEG_INT_INDEX:
    sparc_push_int(-(ptrdiff_t)b, 0);
    low_ins_f_byte(F_INDEX, 1);
    return;
  }
  SET_REG(SPARC_REG_O0, b);
  low_ins_f_byte(a, 1);
  return;
}

void ins_f_byte_with_2_args(unsigned int a,
			    INT32 c,
			    INT32 b)
{
  IF_SPARC64(sparc_instrs_entry();)
  ins_sparc_debug();

  SET_REG(SPARC_REG_O0, c);
  SET_REG(SPARC_REG_O1, b);
  low_ins_f_byte(a, 1);
  return;
}

#define addstr(s, l) buffer_memcpy(buf, (s), (l))
#define adddata2(s,l) addstr((char *)(s),(l) * sizeof((s)[0]));

int sparc_force_fp(void)
{
  return 0;
}

void sparc_encode_program(struct program *p, struct byte_buffer *buf)
{
  size_t prev = 0, rel;
  /* De-relocate the program... */
  for (rel = 0; rel < p->num_relocations; rel++) {
    size_t off = p->relocations[rel];
    INT32 opcode;
#ifdef PIKE_DEBUG
    if (off < prev) {
      Pike_fatal("Relocations in bad order!\n");
    }
#endif /* PIKE_DEBUG */
    adddata2(p->program + prev, off - prev);

#ifdef PIKE_DEBUG
    if ((p->program[off] & 0xc0000000) != 0x40000000) {
      Pike_fatal("Bad relocation!\n");
    }
#endif /* PIKE_DEBUG */
    /* Relocate to being relative to NULL */
    opcode = 0x40000000 |
      ((p->program[off] + (((INT32)(ptrdiff_t)(p->program)>>2))) & 0x3fffffff);
    adddata2(&opcode, 1);
    prev = off+1;
  }
  adddata2(p->program + prev, p->num_program - prev);
}

void sparc_decode_program(struct program *p)
{
  /* Relocate the program... */
  PIKE_OPCODE_T *prog = p->program;
  INT32 delta = ((INT32)(ptrdiff_t)p->program)>>2;
  size_t rel = p->num_relocations;
  while (rel--) {
#ifdef PIKE_DEBUG
    if ((prog[p->relocations[rel]] & 0xc0000000) != 0x40000000) {
      Pike_error("Bad relocation: %d, off:%d, opcode: 0x%08x\n",
		 rel, p->relocations[rel],
		 prog[p->relocations[rel]]);
    }
#endif /* PIKE_DEBUG */
    prog[p->relocations[rel]] = 0x40000000 |
      (((prog[p->relocations[rel]] & 0x3fffffff) - delta) &
       0x3fffffff);
  }
}

/*
 * Inline machine-code...
 */
const unsigned INT32 sparc_flush_instruction_cache[] = {
  /*
   * On entry:
   *	%o0 : void *ptr
   *	%o1 : size_t nbytes
   *
   *	cmp	%o1, #1
   * .l0:
   *	flush	%o0+%o1
   *	bge,a	.l0
   *	subcc	%o1, 8, %o1
   *	retl
   *	or	%g0,%g0,%o0
   */
  /* 1000 0000 1010 0000 0010 0000 0000 0000 */
  0x80a02000|(SPARC_REG_O1<<14)|1,
  /* 1000 0001 1101 1000 0000 0000 0000 0000 */
  0x81d80000|(SPARC_REG_O0<<14)|(SPARC_REG_O1),
  /* 0011 0110 1000 0000 0000 0000 0000 0000 */
  0x36800000|((-1)&0x3fffff),
  /* 1000 0000 1010 0000 0010 0000 0000 0000 */
  0x80a02000|(SPARC_REG_O1<<25)|(SPARC_REG_O1<<14)|8,
  /* 1000 0001 1100 0000 0010 0000 0000 0000 */
  0x81c02000|(SPARC_REG_O7<<14)|8,
  /* 1000 0000 0001 0000 0000 0000 0000 0000 */
  0x80100000|(SPARC_REG_O0<<25),
};

static void sparc_disass_rd_reg(char *buf, int reg_no)
{
  switch(reg_no & 0x1f) {
  case SPARC_RD_REG_CCR:	sprintf(buf, "%%ccr"); break;
  case SPARC_RD_REG_PC:		sprintf(buf, "%%pc"); break;
  default:	sprintf(buf, "%%sr(%d)", reg_no & 0x1f); break;
  }
}

static void sparc_disass_reg(char *buf, int reg_no)
{
  sprintf(buf, "%%%c%1x", "goli"[(reg_no>>3)&3], reg_no & 7);
}

void sparc_disassemble_code(void *addr, size_t bytes)
{
  struct string_builder buf;
  unsigned INT32 *code = addr;
  size_t len = (bytes+3)>>2;

  init_string_builder(&buf, 0);

  while(len--) {
    unsigned INT32 opcode = *code;
    char buffers[3][256];
    const char *params[4] = { NULL, NULL, NULL, NULL };
    char mnemonic_buf[16];
    const char *mnemonic = NULL;

    switch(opcode & 0xc0000000) {
    case 0x00000000:
      {
	/* Sethi etc. */
	int op2 = (opcode >> 22) & 0x7;
	switch(op2) {
	case 4:
	  mnemonic = "sethi";
	  params[0] = buffers[0];
	  sprintf(buffers[0], "%%hi(0x%08x)", opcode << 10);
	  break;
	}
	params[1] = buffers[1];
	sparc_disass_reg(buffers[1], opcode>>25);
      }
      break;
    case 0x40000000:
      /* Call */
      mnemonic = "call";
      params[0] = buffers[0];
      sprintf(buffers[0], "0x%p", ((char *)code) + (opcode << 2));
      break;
    case 0x80000000:
      {
	/* ALU operation. */
	int op3 = (opcode >> 19) & 0x3f;
	if (!(op3 & 0x20)) {
	  switch(op3 & 0xf) {
	  case SPARC_OP3_ADD:	mnemonic = "add"; break;	/* 0 */
	  case SPARC_OP3_AND:	mnemonic = "and"; break;	/* 1 */
	  case SPARC_OP3_OR:	mnemonic = "or"; break;		/* 2 */
	  case SPARC_OP3_XOR:	mnemonic = "xor"; break;	/* 3 */
	  case SPARC_OP3_SUB:	mnemonic = "sub"; break;	/* 4 */
	  case SPARC_OP3_ANDN:	mnemonic = "andn"; break;	/* 5 */
	  case SPARC_OP3_ORN:	mnemonic = "orn"; break;	/* 6 */
	  case SPARC_OP3_XNOR:	mnemonic = "xnor"; break;	/* 7 */
	  case SPARC_OP3_ADDC:	mnemonic = "addc"; break;	/* 8 */
          case SPARC_OP3_MULX:  mnemonic = "mulx"; break;       /* 9 */

	  case SPARC_OP3_SUBC:	mnemonic = "subc"; break;	/* c */
	  default:
	    sprintf(mnemonic_buf, "op3(0x%02x)", op3 & 0xf);
	    mnemonic = mnemonic_buf;
	    break;
	  }
	  if (op3 & 0x10) {
	    if (mnemonic == mnemonic_buf) {
	      sprintf(mnemonic_buf + strlen(mnemonic_buf), "cc");
	    } else {
	      sprintf(mnemonic_buf, "%scc ", mnemonic);
	      mnemonic = mnemonic_buf;
	    }
	  }
	} else {
	  switch(op3) {
	  case SPARC_OP3_SLL:	mnemonic = "sll"; break;
	  case SPARC_OP3_SRL:	mnemonic = "srl"; break;
	  case SPARC_OP3_SRA:	mnemonic = "sra"; break;
	  case SPARC_OP3_RD:	mnemonic = "rd"; break;
	  case SPARC_OP3_JMPL:  mnemonic = "jmpl"; break;
	  case SPARC_OP3_RETURN:mnemonic = "return"; break;
	  case SPARC_OP3_SAVE:	mnemonic = "save"; break;
	  case SPARC_OP3_RESTORE:mnemonic = "restore"; break;
	  default:
	    sprintf(mnemonic_buf, "op3(0x%02x)", op3);
	    mnemonic = mnemonic_buf;
	    break;
	  }
	}
	if (op3 == SPARC_OP3_RD) {
	  params[0] = buffers[0];
	  sparc_disass_rd_reg(buffers[0], opcode>>14);
	} else {
	  params[0] = buffers[0];
	  sparc_disass_reg(buffers[0], opcode>>14);
	  params[1] = buffers[1];
	  if (opcode & 0x00002000) {
	    sprintf(buffers[1], "0x%04x", opcode & 0x1fff);
	  } else {
	    sparc_disass_reg(buffers[1], opcode);
	  }
	}
	params[2] = buffers[2];
	sparc_disass_reg(buffers[2], opcode >> 25);
      }
      break;
    case 0xc0000000:
      {
	/* Memory operations. */
	int op3 = (opcode >> 19) & 0x3f;
	switch(op3) {
	case 0x00:	mnemonic="lduw"; break;
	case 0x01:	mnemonic="ldub"; break;
	case 0x02:	mnemonic="lduh"; break;
	case 0x03:	mnemonic="ldd"; break;
	case 0x04:	mnemonic="stw"; break;
	case 0x05:	mnemonic="stb"; break;
	case 0x06:	mnemonic="sth"; break;
	case 0x07:	mnemonic="std"; break;
	case 0x08:	mnemonic="ldsw"; break;
	case 0x09:	mnemonic="ldsb"; break;
	case 0x0a:	mnemonic="ldsh"; break;
	case 0x0b:	mnemonic="ldx"; break;
	case 0x0e:	mnemonic="stx"; break;
	default:
	  sprintf(mnemonic_buf, "op3(0x%02x)", op3);
	  mnemonic = mnemonic_buf;
	  break;
	}

	params[0] = buffers[0];
	buffers[0][0] = '[';
	buffers[0][1] = ' ';
	sparc_disass_reg(buffers[0] + 2, opcode >> 14);
	if (opcode & 0x00002000) {
	  int val = opcode & 0x1fff;
	  if (val) {
	    sprintf(buffers[0] + strlen(buffers[0]), " + 0x%04x", val);
	  }
	} else {
	  int reg = opcode & 0x1f;
	  if (reg) {
	    sprintf(buffers[0] + strlen(buffers[0]), " + ");
	    sparc_disass_reg(buffers[0] + strlen(buffers[0]), opcode);
	  }
	}
	sprintf(buffers[0] + strlen(buffers[0]), " ]");
	params[1] = buffers[1];
	sparc_disass_reg(buffers[1], opcode >> 25);

	if (op3 & 0x04) {
	  /* Store */
	  const char *tmp = params[0];
	  params[0] = params[1];
	  params[1] = tmp;
	} else {
	  /* Load */
	}
      }
      break;
    }
    if (!params[1]) {
      params[1] = params[2];
      params[2] = NULL;
    }
    if (!params[0]) {
      params[0] = params[1];
      params[1] = NULL;
    }
    string_builder_append_disassembly(&buf, (size_t)code, code, code+1,
				      mnemonic, params, NULL);
    code++;
  }

  /* NUL-terminate. */
  string_builder_putchar(&buf, 0);
  fprintf(stderr, "%s", buf.s->str);
  free_string_builder(&buf);
}

#ifdef PIKE_ENABLE_SSA
#include "sparc_integer.c"
#endif
