/* -*- mode: C; c-basic-offset: 2; -*- */
/*
|| This file is part of Pike. For copyright information see COPYRIGHT.
|| Pike is distributed under GPL, LGPL and MPL. See the file COPYING
|| for more information.
*/

/* Included by arm64.c. Keep ordinary integer local updates in registers
 * until the whole region succeeds. Guard failures and overflow replay
 * the original opcodes from unchanged locals and stack. */

static unsigned long arm64_integer_regions, arm64_integer_ops;
static unsigned long arm64_integer_subtracts;
static size_t arm64_integer_fast_words, arm64_integer_replay_words;
static int arm64_integer_stats;

static void arm64_report_integer_regions(void)
{
  fprintf(stderr, "SSA ARM64 integers: regions=%lu ops=%lu subtracts=%lu "
          "fast_bytes=%"PRINTSIZET"u replay_bytes=%"PRINTSIZET"u\n",
          arm64_integer_regions, arm64_integer_ops, arm64_integer_subtracts,
          arm64_integer_fast_words * sizeof(PIKE_OPCODE_T),
          arm64_integer_replay_words * sizeof(PIKE_OPCODE_T));
}

int arm64_integer_regions_enabled(void)
{
  static int enabled = -1;
  if (enabled < 0) {
    enabled = getenv("PIKE_SSA_ARM64_INTEGER_REGIONS") != NULL;
    arm64_integer_stats = enabled && getenv("PIKE_SSA_STATS") != NULL;
    if (arm64_integer_stats) atexit(arm64_report_integer_regions);
  }
  return enabled;
}

static void arm64_integer_arithmetic(const struct pikecode_ssa_integer_value *v,
                                     enum arm64_register left,
                                     enum arm64_register right)
{
  if (v->kind == PIKE_SSA_INTEGER_SUBTRACT) {
#if SIZEOF_INT_TYPE == 4
    if (v->right) subs32_reg_reg(left, left, right);
    else arm64_subs32_reg_int(left, left, v->imm);
#else
    if (v->right) subs64_reg_reg(left, left, right);
    else arm64_subs64_reg_int(left, left, (INT64)v->imm);
#endif
    if (arm64_integer_stats) arm64_integer_subtracts++;
  } else {
#if SIZEOF_INT_TYPE == 4
    if (v->right) adds32_reg_reg(left, left, right);
    else arm64_adds32_reg_int(left, left, v->imm);
#else
    if (v->right) adds64_reg_reg(left, left, right);
    else arm64_adds64_reg_int(left, left, (INT64)v->imm);
#endif
  }
}

int arm64_integer_run(const struct p_instr_s *code, ptrdiff_t available,
                      int store_lines)
{
  struct pikecode_ssa_integer_plan plan;
  enum arm64_register bank[PIKE_SSA_INTEGER_LOCALS], tag;
  struct label replay, done;
  unsigned int i;
  ptrdiff_t length;
  size_t start, slow_start;

  for (length = 1; length < available && length < 3 * PIKE_SSA_INTEGER_LIMIT;
       length++) {
    if (code[length].line != code[0].line || code[length].file != code[0].file)
      break;
  }
  if (!pikecode_ssa_plan_integer(&plan, code, length,
        (4095 - OFFSETOF(svalue, u.integer)) / sizeof(struct svalue), 1, NULL))
    return 0;

  label_init(&replay);
  label_init(&done);
  start = PIKE_PC;
  /* The two paths share a source location. Publish it before branching
   * so the helper's PC cache also remains valid after the fast path. */
  pikecode_ssa_integer_source(code, store_lines);
  arm64_maybe_update_pc();
  arm64_load_locals_reg();
  tag = ra_alloc_any();
  for (i = 0; i < plan.locals; i++) {
    INT32 offset = plan.local[i] * sizeof(struct svalue);
    load32_reg_imm(tag, ARM_REG_PIKE_LOCALS, offset + OFFSETOF(svalue, tu));
    ARM_ASSERT(TYPE_SUBTYPE(PIKE_T_INT, NUMBER_NUMBER) == 0);
    cbnz32_imm(tag, label_dist(&replay));
    bank[i] = ra_alloc_any();
    load_svalue_int(bank[i], ARM_REG_PIKE_LOCALS, offset);
  }
  ra_free(tag);

  for (i = 1; i <= plan.values; i++) {
    const struct pikecode_ssa_integer_value *v = &plan.value[i];
    if (v->kind == PIKE_SSA_INTEGER_LOAD) continue;
    arm64_integer_arithmetic(v, bank[v->bank],
                             v->right ? bank[plan.value[v->right].bank] :
                                        ARM_REG_ZERO);
    b_imm_cond(label_dist(&replay), ARM_COND_VS);
  }
  for (i = 0; i < plan.locals; i++) {
    if (plan.dirty & (1U << i))
      store_svalue_int(bank[i], ARM_REG_PIKE_LOCALS,
                       plan.local[i] * sizeof(struct svalue));
    ra_free(bank[i]);
  }
  b_imm(label_dist(&done));

  label_generate(&replay);
  slow_start = PIKE_PC;
  arm64_flush_codegen_state();
  for (i = 0; i < plan.consumed; i++) {
    const struct p_instr_s *op = &code[i];
    int flags = instrs[op->opcode - F_OFFSET].flags;
    if (flags & I_HASARG)
      arm64_mov_int(ra_alloc(ARM_REG_ARG1), (INT64)op->arg);
    if (flags & I_HASARG2)
      arm64_mov_int(ra_alloc(ARM_REG_ARG2), (INT64)op->arg2);
    arm64_call_c_opcode(op->opcode);
    if (flags & I_HASARG2) ra_free(ARM_REG_ARG2);
    if (flags & I_HASARG) ra_free(ARM_REG_ARG1);
  }
  label_generate(&done);
  arm64_flush_codegen_state();

  if (arm64_integer_stats) {
    arm64_integer_regions++;
    arm64_integer_ops += plan.count;
    arm64_integer_fast_words += slow_start - start;
    arm64_integer_replay_words += PIKE_PC - slow_start;
  }
  return plan.consumed;
}
