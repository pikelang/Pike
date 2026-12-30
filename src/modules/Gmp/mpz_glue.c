/*
|| This file is part of Pike. For copyright information see COPYRIGHT.
|| Pike is distributed under GPL, LGPL and MPL. See the file COPYING
|| for more information.
*/

#include "module.h"
#include "gmp_machine.h"
#include "pike_float.h"

#if !defined(HAVE_GMP_H)
#error "Gmp is required to build Pike!"
#endif

#include "my_gmp.h"

#include "interpret.h"
#include "pike_macros.h"
#include "program.h"
#include "pike_types.h"
#include "pike_error.h"
#include "builtin_functions.h"
#include "module_support.h"
#include "bignum.h"
#include "operators.h"
#include "gc.h"
#include "constants.h"

#include <ctype.h>

#if GMP_NUMB_BITS != SIZEOF_MP_LIMB_T * CHAR_BIT
#error Cannot cope with GMP using nail bits.
#endif

#define sp Pike_sp

#undef THIS
#define DECLARE_THIS() struct pike_frame *_fp = Pike_fp
#define THIS ((MP_INT *)(_fp->current_storage))
#define THIS_PROGRAM (_fp->context->prog)
#define THIS_OBJECT (_fp->current_object)

struct program *mpzmod_program = NULL;
PMOD_EXPORT struct program *bignum_program = NULL;

static mpz_t mpz_int_type_min;

PMOD_EXPORT int mpz_from_svalue(MP_INT *dest, struct svalue *s)
{
  if (!s) return 0;
  if (TYPEOF(*s) == T_INT) {
#if SIZEOF_LONG >= SIZEOF_INT64
    mpz_set_si(dest, s->u.integer);
#else
    INT_TYPE i = s->u.integer;
    int neg = i < 0;
    UINT64 bits = (UINT64) (neg ? -i : i);

    mpz_import(dest, 1, 1, SIZEOF_INT64, 0, 0, &bits);
    if (neg) mpz_neg(dest, dest);
#endif	/* SIZEOF_LONG < SIZEOF_INT64 */
    return 1;
  }

  if ((TYPEOF(*s) != T_OBJECT) || !IS_MPZ_OBJ(s->u.object)) return 0;
  mpz_set(dest, OBTOMPZ(s->u.object));
  return 1;
}

PMOD_EXPORT void push_bignum(MP_INT *mpz)
{
  push_object(fast_clone_object(bignum_program));
  mpz_set(OBTOMPZ(Pike_sp[-1].u.object), mpz);
}

void mpzmod_reduce(struct object *o)
{
  MP_INT *mpz = OBTOMPZ (o);
#if SIZEOF_INT_TYPE == SIZEOF_LONG
  if( mpz_fits_slong_p( mpz ) )
  {
    push_int( mpz_get_si( mpz ) );
    free_object(o);
  }
  else
    push_object(o);
  return;
#else /*int type is not signed long. */
  int neg = mpz_sgn (mpz) < 0;
  INT_TYPE res = 0;

  /* Note: Similar code in int64_from_bignum. */

  /* Get the index of the highest limb that has bits within the range
   * of the INT_TYPE. */
  size_t pos = (INT_TYPE_BITS + GMP_NUMB_BITS - 1) / GMP_NUMB_BITS - 1;

  if (mpz_size (mpz) <= pos + 1) {
    /* NOTE: INT_TYPE is signed, while GMP_NUMB is unsigned.
     *       Thus INT_TYPE_BITS is usually 31 and GMP_NUMB_BITS 32.
     */
#if INT_TYPE_BITS == GMP_NUMB_BITS
    /* NOTE: Overflow is not possible. */
    res = mpz_getlimbn (mpz, 0) & GMP_NUMB_MASK;
#elif INT_TYPE_BITS < GMP_NUMB_BITS
    mp_limb_t val = mpz_getlimbn (mpz, 0) & GMP_NUMB_MASK;
    if (val >= (mp_limb_t) 1 << INT_TYPE_BITS) goto overflow;
    res = val;
#else
    for (;; pos--) {
      res |= mpz_getlimbn (mpz, pos) & GMP_NUMB_MASK;
      if (pos == 0) break;
      if (res >= (INT_TYPE) 1 << (INT_TYPE_BITS - GMP_NUMB_BITS)) goto overflow;
      res <<= GMP_NUMB_BITS;
    }
#endif
    if (neg) res = -res;
    free_object (o);
    push_int (res);
    return;
  }
overflow:
  if (neg && !mpz_cmp (mpz, mpz_int_type_min)) {
    /* No overflow afterall; it's MIN_INT_TYPE, the only valid integer
     * whose absolute value is INT_TYPE_BITS long. */
    free_object (o);
    push_int (MIN_INT_TYPE);
  }
  else
    push_object (o);
#endif /* sizeof int_type == sizeof long */
}

#define PUSH_REDUCED(o) do { struct object *reducetmp__=(o);	\
   if(THIS_PROGRAM == bignum_program)				\
     mpzmod_reduce(reducetmp__);					\
   else								\
     push_object(reducetmp__);					\
}while(0)

PMOD_EXPORT void reduce_stack_top_bignum (void)
{
  struct object *o;
#ifdef PIKE_DEBUG
  if (TYPEOF(sp[-1]) != T_OBJECT || sp[-1].u.object->prog != bignum_program)
    Pike_fatal ("Not a Gmp.bignum.\n");
#endif
  o = (--sp)->u.object;
  debug_malloc_touch (o);
  mpzmod_reduce (o);
}

PMOD_EXPORT void push_int64 (INT64 i)
{
  if(i == (INT_TYPE)i)
  {
    push_int((INT_TYPE)i);
  }
  else
  {
    MP_INT *mpz;

    push_object (fast_clone_object (bignum_program));
    mpz = OBTOMPZ (sp[-1].u.object);

#if SIZEOF_LONG >= SIZEOF_INT64
    mpz_set_si (mpz, i);
#else
    {
      int neg = i < 0;
      UINT64 bits = (UINT64) (neg ? -i : i);

      mpz_import (mpz, 1, 1, SIZEOF_INT64, 0, 0, &bits);
      if (neg) mpz_neg (mpz, mpz);
    }
#endif	/* SIZEOF_LONG < SIZEOF_INT64 */
  }
}

#if SIZEOF_INT64 != SIZEOF_LONG || SIZEOF_INT_TYPE != SIZEOF_LONG 
static mpz_t mpz_int64_min;
#endif

/**
 * Set i to the lowest 64bits of the value and return non-zero on success.
 *
 * Similar to int64_from_bignum(), but does not perform any clamping.
 */
PMOD_EXPORT int low_int64_from_bignum(INT64 *i, struct object *bignum)
{
  INT64 res = 0;
  MP_INT *mpz = OBTOMPZ(bignum);

  if (!IS_MPZ_OBJ(bignum)) return 0;
#if GMP_LIMB_BITS >= 64
  res = (INT64)mpz_getlimbn(mpz, 0);
#else
  {
    size_t pos, bits = 0;
    for (pos = 0, bits = 0; bits < 64; pos++, bits += GMP_LIMB_BITS) {
      res |= ((INT64)mpz_getlimbn(mpz, pos)) << bits;
    }
  }
#endif
  if (mpz_sgn(mpz) < 0) {
    res = -res;
  }
  *i = res;
  return 1;
}

/**
 * Convert a bignum to an INT64.
 *
 * Returns nonzero and sets i on success.
 *
 * Returns zero on failoure.
 *
 * Failure causes include:
 *
 *   o bignum not being a Gmp.mpz or Gmp.bignum object.
 *
 *   o The value being larger than 64 bits, in which case
 *     it is clamped to {MAX,MIN}_INT64
 */
PMOD_EXPORT int int64_from_bignum (INT64 *i, struct object *bignum)
{
  MP_INT *mpz = OBTOMPZ(bignum);
  int neg;
  size_t pos;

  if (!IS_MPZ_OBJ(bignum)) return 0;
#if SIZEOF_INT64 == SIZEOF_LONG
  if( !mpz_fits_slong_p( mpz ) )
    return 0;
  *i = mpz_get_si( mpz );
  return 1;
#else /*int64 is not signed long. */

  neg = mpz_sgn (mpz) < 0;

  /* Note: Similar code in mpzmod_reduce */

  /* Get the index of the highest limb that have bits within the range
   * of the INT64. */
  pos = (INT64_BITS + GMP_NUMB_BITS - 1) / GMP_NUMB_BITS - 1;

#ifdef PIKE_DEBUG
  if ((bignum->prog != bignum_program) &&
      (bignum->prog != mpzmod_program)) {
    Pike_fatal("cast(): Not a Gmp.bignum or Gmp.mpz.\n");
  }
#endif

  if (mpz_size (mpz) <= pos + 1) {
    INT64 res;
#if INT64_BITS == GMP_NUMB_BITS
    res = mpz_getlimbn (mpz, 0) & GMP_NUMB_MASK;
#elif INT64_BITS < GMP_NUMB_BITS
    mp_limb_t val = mpz_getlimbn (mpz, 0) & GMP_NUMB_MASK;
    if (val >= (mp_limb_t) 1 << INT64_BITS) goto overflow;
    res = (INT64) val;
#else
    res = 0;
    for (;; pos--) {
      res |= mpz_getlimbn (mpz, pos) & GMP_NUMB_MASK;
      if (pos == 0) break;
      if (res >= (INT64) 1 << (INT64_BITS - GMP_NUMB_BITS)) goto overflow;
      res <<= GMP_NUMB_BITS;
    }
#endif

    if (neg) res = -res;
    *i = res;
    return 1;
  }

overflow:
  if (neg && !mpz_cmp (mpz, mpz_int64_min)) {
    /* No overflow afterall; it's MIN_INT64, the only valid integer
     * whose absolute value is INT64_BITS long. */
    *i = MIN_INT64;
    return 1;
  }
  *i = neg ? MIN_INT64 : MAX_INT64;
#endif /*int64 is not signed long. */
  return 0;
}

PMOD_EXPORT void push_ulongest (UINT64 i)
{
  if (i <= MAX_INT_TYPE) {
    push_int((INT_TYPE)i);
  }
  else {
    MP_INT *mpz;

    push_object (fast_clone_object (bignum_program));
    mpz = OBTOMPZ (sp[-1].u.object);

#if SIZEOF_LONG >= SIZEOF_INT64
    mpz_set_ui (mpz, i);
#else
    mpz_import (mpz, 1, 1, SIZEOF_INT64, 0, 0, &i);
#endif	/* SIZEOF_LONG < SIZEOF_INT64 */
  }
}

PMOD_EXPORT void ulongest_to_svalue_no_free(struct svalue *sv, UINT64 i)
{
  if (i <= MAX_INT_TYPE) {
    SET_SVAL(*sv, PIKE_T_INT, NUMBER_NUMBER, integer, (INT_TYPE)i);
  }
  else {
    MP_INT *mpz;

    SET_SVAL(*sv, PIKE_T_OBJECT, 0, object, fast_clone_object(bignum_program));
    mpz = OBTOMPZ(sv->u.object);
#if SIZEOF_LONG >= SIZEOF_INT64
    mpz_set_ui (mpz, i);
#else
    mpz_import (mpz, 1, 1, SIZEOF_INT64, 0, 0, &i);
#endif	/* SIZEOF_LONG < SIZEOF_INT64 */
  }
}

/*! @module Gmp
 *! GMP is a free library for arbitrary precision arithmetic,
 *! operating on signed integers, rational numbers, and floating point
 *! numbers. There is no practical limit to the precision except the
 *! ones implied by the available memory in the machine GMP runs on.
 *! @url{https://gmplib.org/@}
 */

/*! @class bignum
 *! This program is used by the internal auto-bignum conversion. It
 *! can be used to explicitly type integers that are too big to be
 *! INT_TYPE. Best is however to not use this program unless you
 *! really know what you are doing.
 *!
 *! Due to the auto-bignum conversion, all integers can be treated as
 *! @[Gmp.mpz] objects insofar as that they can be indexed with the
 *! functions in the @[Gmp.mpz] class. For instance, to calculate the
 *! greatest common divisor between @expr{51@} and @expr{85@}, you can
 *! do @expr{51->gcd(85)@}. In other words, all the functions in
 *! @[Gmp.mpz] are also available here.
 *!
 *! The binary operators differ from the ones in @[Gmp.mpz] in that the
 *! result is an ordinary integer instead of a @[Gmp.mpz] object, unless the
 *! other operand is one, and in that strings can be added. Also, if the
 *! other operand is any object that implements the corresponding reverse
 *! operator, e.g. @[lfun::``-()], that function is called.
 *! @endclass
 */

/*! @class mpz
 *! Gmp.mpz implements very large integers. In fact,
 *! the only limitation on these integers is the available memory.
 *! The mpz object implements all the normal integer operations.
 *!
 *! Note that the auto-bignum feature also makes these operations
 *! available "in" normal integers. For instance, to calculate the
 *! greatest common divisor between @expr{51@} and @expr{85@}, you can
 *! do @expr{51->gcd(85)@}.
 *!
 *! Arithmetic and comparisons with a @expr{float@}, @[Gmp.mpq] or
 *! @[Gmp.mpf] work like for ordinary integers. I.e. fractions are kept, and
 *! the result of arithmetic is of the same type as the other operand.
 *!
 *! Unless otherwise noted, all other functions and operators accept
 *! integers, floats and @[Gmp.mpz], @[Gmp.mpq] and @[Gmp.mpf] objects as
 *! numeric arguments. They are converted to integers in the same way as in
 *! @[create()], i.e. any fraction is discarded before the calculation.
 *! An error is thrown for arguments of any other type, and for NaN and
 *! infinite values.
 *!
 *! @seealso
 *!   @[bignum], @[smpz], @[mpq], @[mpf]
 */

void get_mpz_from_digits(MP_INT *tmp,
			 struct pike_string *digits,
			 int base)
{
  if (digits->size_shift)
    Pike_error("Invalid digits, cannot convert to Gmp.mpz.\n");

  if(!base || ((base >= 2) && (base <= 62)))
  {
    int offset = 0;
    int neg = 0;

    if(digits->len > 1)
    {
      if(STR0(digits)[0] == '+')
	offset += 1;
      else if(STR0(digits)[0] == '-')
      {
	offset += 1;
	neg = 1;
      }

#ifndef HAVE_GMP5
      /* mpz_set_str() will parse leading "0x" and "0X" as hex and
       * leading "0" as octal. "0b" and "0B" for binary are supported
       * from GMP 5.0.
       */
      if(!base && digits->len > 2)
      {
	if((STR0(digits)[offset] == '0') &&
	   ((STR0(digits)[offset+1] == 'b') ||
	    (STR0(digits)[offset+1] == 'B')))
	{
	  offset += 2;
	  base = 2;
	}
      }
#endif
    }

    if (offset)
    {
      /* mpz_set_str() skips white space and accepts a minus sign, but we
       * may already have found the sign. */
      ptrdiff_t i = offset;
      while (i < digits->len && isspace(((unsigned char *)digits->str)[i]))
        i++;
      if (i < digits->len && digits->str[i] == '-')
        Pike_error("Invalid digits, cannot convert to Gmp.mpz.\n");
    }

    /* mpz_set_str() stops at a NUL. */
    if (memchr(digits->str + offset, 0, digits->len - offset))
      Pike_error("Invalid digits, cannot convert to Gmp.mpz.\n");

    if (!base)
    {
      /* mpz_set_str() takes a "0x" or "0b" prefix without digits as
       * zero. */
      p_wchar0 *str = STR0(digits);
      ptrdiff_t i = offset;
      while (i < digits->len && isspace(str[i]))
        i++;
      if ((i + 1 < digits->len) && (str[i] == '0') &&
          ((str[i+1] == 'x') || (str[i+1] == 'X') ||
           (str[i+1] == 'b') || (str[i+1] == 'B')))
      {
        i += 2;
        while (i < digits->len && isspace(str[i]))
          i++;
        if (i == digits->len)
          Pike_error("Invalid digits, cannot convert to Gmp.mpz.\n");
      }
    }

    if (mpz_set_str(tmp, digits->str + offset, base))
      Pike_error("Invalid digits, cannot convert to Gmp.mpz.\n");

    if(neg)
      mpz_neg(tmp, tmp);
  }
  else if(base == 256)
  {
    mpz_import (tmp, digits->len, 1, 1, 0, 0, digits->str);
  }
  else if(base == -256)
  {
    mpz_import (tmp, digits->len, -1, 1, 0, 0, digits->str);
  }
  else
  {
    Pike_error("Invalid base.\n");
  }
}

/* Returns 0 if the value can't be converted. This is always the case for
 * NaN and infinity. Other unsupported values cause an error if
 * throw_error is set.
 */
int get_new_mpz(MP_INT *tmp, struct svalue *s,
		int throw_error, const char *arg_func, int arg, int args)
{
  switch(TYPEOF(*s))
  {
  case T_INT:
#ifndef BIG_PIKE_INT
    mpz_set_si(tmp, (signed long int) s->u.integer);
#else
    {
      INT_TYPE i = s->u.integer;
      int neg = i < 0;

      if (neg) i = -i;
      mpz_import (tmp, 1, 1, SIZEOF_INT_TYPE, 0, 0, &i);
      if (neg) mpz_neg (tmp, tmp);
    }
#endif
    break;

  case T_FLOAT:
    {
      double val = (double)s->u.float_number;
      if (PIKE_ISNAN(val) || PIKE_ISINF(val)) return 0;
      mpz_set_d(tmp, val);
    }
    break;

  case T_OBJECT:
    if(IS_MPZ_OBJ (s->u.object)) {
      mpz_set(tmp, OBTOMPZ(s->u.object));
      break;
    }

    if(s->u.object->prog == mpf_program)
    {
#ifdef USE_MPFR
      if (!mpfr_number_p(OBTOMPF(s->u.object))) return 0;
#endif
      mpz_set_f(tmp, OBTOMPF(s->u.object));
      break;
    }

    if(s->u.object->prog == mpq_program)
    {
      mpz_set_q(tmp, OBTOMPQ(s->u.object));
      break;
    }

    if (s->u.object->prog) {
      if (throw_error)
	SIMPLE_ARG_TYPE_ERROR (arg_func, arg, "int|float|Gmp.mpz|Gmp.mpf|Gmp.mpq");
      else
	return 0;
    } else {
      /* Destructed object. Use as zero. */
      mpz_set_si(tmp, 0);
    }
    break;
#if 0
  case T_STRING:
    mpz_set_str(tmp, s->u.string->str, 0);
    break;

  case T_ARRAY:   /* Experimental */
    if ( (s->u.array->size != 2)
	 || (TYPEOF(ITEM(s->u.array)[0]) != T_STRING)
	 || (TYPEOF(ITEM(s->u.array)[1]) != T_INT))
      Pike_error("Cannot convert array to Gmp.mpz.\n");
    get_mpz_from_digits(tmp, ITEM(s->u.array)[0].u.string,
			ITEM(s->u.array)[1]);
    break;
#endif

  default:
    if (throw_error)
      SIMPLE_ARG_TYPE_ERROR (arg_func, arg, "int|float|Gmp.mpz|Gmp.mpf|Gmp.mpq");
    else
      return 0;
  }

  return 1;
}

PMOD_EXPORT struct object *create_double_bignum( INT_TYPE low, INT_TYPE high )
{
  struct object *res = fast_clone_object( bignum_program );
  MP_INT *mpz = (MP_INT*)res->storage;
  unsigned INT_TYPE data[2];
  if( UNLIKELY(high < 0) )
  {
    /* Negate the whole double-width value, including the borrow from
     * the low word. Unsigned arithmetic also handles INT_TYPE_MIN. */
    data[0] = -(unsigned INT_TYPE)low;
    data[1] = -(unsigned INT_TYPE)high - (low != 0);
    mpz_import( mpz, 2, -1, sizeof(INT_TYPE), 0, 0, data );
    mpz_neg( mpz,mpz );
  }
  else
  {
    data[0] = low;
    data[1] = high;
    mpz_import( mpz, 2, -1, sizeof(INT_TYPE), 0, 0, data );
  }
  return res;
}

/* Converts an svalue, located on the stack, to an mpz object.
 *
 * Never returns NULL if throw_error is set.
 */
MP_INT *debug_get_mpz(struct svalue *s,
		      int throw_error, const char *arg_func, int arg, int args)
{
  struct object *o = fast_clone_object (mpzmod_program);
  ONERROR uwp;
  SET_ONERROR (uwp, do_free_object, o);
  if (get_new_mpz (OBTOMPZ (o), s, throw_error, arg_func, arg, args)) {
    UNSET_ONERROR (uwp);
    free_svalue(s);
    SET_SVAL(*s, T_OBJECT, 0, object, o);
    return OBTOMPZ (o);
  }
  else {
    UNSET_ONERROR (uwp);
    free_object (o);
    if (throw_error)
      SIMPLE_ARG_ERROR (arg_func, arg, "Cannot convert NaN or infinity "
                        "to an integer.");
    return NULL;
  }
}

/*! @decl protected void create()
 *! @decl protected void create(string|int|float|object value)
 *! @decl protected void create(string value, @
 *!                             int(2..62)|int(256..256)|int(-256..-256) base)
 *!
 *!   Create and initialize a @[Gmp.mpz] object.
 *!
 *! @param value
 *!   Initial value. If no value is specified, the object will be initialized
 *!   to zero.
 *!
 *!   A @expr{float@} or @[Gmp.mpq] value is truncated toward zero. So is a
 *!   @[Gmp.mpf] value, except that it is rounded toward negative infinity
 *!   if Pike was compiled with MPFR support. NaN and infinite values give
 *!   zero.
 *!
 *! @param base
 *!   Base the value is specified in. The base can be either a value in
 *!   the range @tt{[2..36]@} (inclusive), in which case the digits are
 *!   taken from the ASCII range
 *!   @tt{0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ@} (case-insensitive), in
 *!   the range @tt{[37..62]@} (inclusive), in which case the upper case
 *!   letters have the values 10 to 35 and the lower case letters the
 *!   values 36 to 61, or either of the values @expr{256@} or
 *!   @expr{-256@}, in which case @[value] is taken to be the unsigned
 *!   binary representation in network byte order or reversed byte order
 *!   respectively.
 *!
 *!   Values in base @tt{[2..62]@} can be prefixed with @expr{"+"@} or
 *!   @expr{"-"@}, and white space in them is ignored.
 *!
 *!   If no base is given, it is selected by the prefix of the value
 *!   (after any sign):
 *!   @string
 *!     @value "0b"
 *!     @value "0B"
 *!       Binary.
 *!     @value "0x"
 *!     @value "0X"
 *!       Hexadecimal.
 *!     @value "0"
 *!       Octal.
 *!   @endstring
 *!   Values without any of these prefixes are decimal.
 *!
 *! @throws
 *!   An error is thrown if @[value] is a string that is empty, wide,
 *!   has a base prefix but no digits, or contains characters that aren't
 *!   digits in the selected base (NUL included), if
 *!   @[value] is an object that isn't a number, or if @[base] is invalid.
 *!
 *! @note
 *!   Leading zeroes in @[value] are not significant when a base is
 *!   explicitly given. In particular leading NUL characters are not
 *!   preserved in the base 256 modes.
 *!
 *! @note
 *!   If @[value] is marked as secure (see @[String.secure()]) the memory
 *!   used by the object is cleared when the object is destructed.
 *!
 *! @note
 *!   Before GMP 5.0 the bases 37 to 62 were not supported.
 *!
 *! @seealso
 *!   @[digits()]
 */
static void mpzmod_create(INT32 args)
{
  DECLARE_THIS();
  switch(args)
  {
  case 1:
    if(TYPEOF(sp[-args]) == T_STRING) {
      if (sp[-args].u.string->flags & STRING_CLEAR_ON_EXIT) {
	THIS_OBJECT->flags |= OBJECT_CLEAR_ON_EXIT;
      }
      get_mpz_from_digits(THIS, sp[-args].u.string, 0);
    } else {
      if ((TYPEOF(sp[-args]) == T_OBJECT) &&
	  (sp[-args].u.object->flags & OBJECT_CLEAR_ON_EXIT)) {
	THIS_OBJECT->flags |= OBJECT_CLEAR_ON_EXIT;
      }
      get_new_mpz(THIS, sp-args, 1, "Gmp.mpz", 1, args);
    }
    break;

  case 2: /* Args are string of digits and integer base */
    if(TYPEOF(sp[-args]) != T_STRING)
      SIMPLE_ARG_TYPE_ERROR ("create", 1, "string");

    if (TYPEOF(sp[1-args]) != T_INT)
      SIMPLE_ARG_TYPE_ERROR ("create", 2, "int");
    /* Don't let a large base be truncated to a valid one. */
    if ((sp[1-args].u.integer < -256) || (sp[1-args].u.integer > 256))
      Pike_error("Invalid base.\n");

    if (sp[-args].u.string->flags & STRING_CLEAR_ON_EXIT) {
      THIS_OBJECT->flags |= OBJECT_CLEAR_ON_EXIT;
    }

    get_mpz_from_digits(THIS, sp[-args].u.string, sp[1-args].u.integer);
    break;

  case 0:
    break;	/* Needed by AIX cc */
  }
  pop_n_elems(args);
}

/*! @decl protected int __hash()
 *!
 *!   Calculate a hash of the value.
 *!
 *! @note
 *!   Prior to Pike 7.8.359 this function returned the low
 *!   32-bits as an unsigned integer. This could in some
 *!   common cases lead to very unbalanced mappings.
 *!
 *! @seealso
 *!   @[hash_value()]
 */
static void mpzmod___hash(INT32 args)
{
  DECLARE_THIS();
  MP_INT *mpz = THIS;
  size_t len = mpz_size(mpz) * sizeof(mp_limb_t);
  size_t h = hashmem(mpz->_mp_d, len, len);

  pop_n_elems(args);
  if (mpz_sgn(mpz) < 0)
    push_int((INT_TYPE)~h);
  else
    push_int((INT_TYPE)h);
  return;
}

struct pike_string *low_get_mpz_digits(MP_INT *mpz, int base)
{
  struct pike_string *s = 0;   /* Make gcc happy. */
  ptrdiff_t len;

  if (
#ifdef HAVE_GMP5
      (base >= 2) && (base <= 62)
      /* -2..-36 is also available for upper case conversions, but
          it's just confusing together with the -256 notation, so
          let's leave that out of the Pike API. */
#else
      (base >= 2) && (base <= 36)
#endif
      )
  {
    len = mpz_sizeinbase(mpz, base) + 2;
    s = begin_shared_string(len);
    mpz_get_str(s->str, base, mpz);
    /* Find NULL character */
    len-=4;
    if (len < 0) len = 0;
    while(s->str[len]) len++;
    s=end_and_resize_shared_string(s, len);
  }
  else if ((base == 256) || (base == -256))
  {
    if (mpz_sgn(mpz) < 0)
      Pike_error("Only non-negative numbers can be converted to base 256.\n");

    len = (mpz_sizeinbase(mpz, 2) + 7) / 8;
    s = begin_shared_string(len);

    if (!mpz_size (mpz))
    {
      /* Zero is a special case. There are no limbs at all, but
       * the size is still 1 bit, and one digit should be produced. */
#ifdef PIKE_DEBUG
      if (len != 1)
	Pike_fatal("mpz->low_get_mpz_digits: strange mpz state!\n");
#endif
      s->str[0] = 0;
    } else if (base < 0) {
      mpz_export(s->str, NULL, -1, 1, 0, 0, mpz);
    } else {
      mpz_export(s->str, NULL, 1, 1, 0, 0, mpz);
    }
    s = end_shared_string(s);
  }
  else
  {
    Pike_error("Invalid base.\n");
    UNREACHABLE();
  }

  return s;
}

/*! @decl string(7bit) encode_json()
 *!
 *! Returns the value as a decimal string, which is also its JSON
 *! representation. Any arguments are ignored.
 *!
 *! @seealso
 *!   @[Standards.JSON.encode()]
 */
static void mpzmod_encode_json(INT32 args)
{
  DECLARE_THIS();
  pop_n_elems(args);
  push_string(low_get_mpz_digits(THIS, 10));
}

/*! @decl string(8bit) digits(void|int(2..62)|int(256..256)| @
 *!                            int(-256..-256) base)
 *!
 *! Convert this mpz object to a string. If a @[base] is given the
 *! number will be represented in that base. Valid bases are 2-62 and
 *! @expr{256@} and @expr{-256@}. The default base is 10.
 *!
 *! Lower case letters are used for the digits above 9 in the bases 11 to
 *! 36. The bases 37 to 62 use the upper case letters for the values 10 to
 *! 35, and the lower case letters for the values 36 to 61. The bases
 *! @expr{256@} and @expr{-256@} give the binary representation in network
 *! byte order and reversed byte order respectively.
 *!
 *! @throws
 *!   An error is thrown if @[base] is invalid, or if the value is
 *!   negative and @[base] is @expr{256@} or @expr{-256@}.
 *!
 *! @note
 *!   The bases 37 to 62 are not available when compiled with GMP
 *!   earlier than version 5.
 *!
 *! @seealso
 *!   @[create()], @[size()], @[cast()]
 */
static void mpzmod_digits(INT32 args)
{
  DECLARE_THIS();
  INT32 base;
  struct pike_string *s;

  if (!args)
  {
    base = 10;
  }
  else
  {
    if (TYPEOF(sp[-args]) != T_INT)
      SIMPLE_ARG_TYPE_ERROR ("digits", 1, "int");
    if ((sp[-args].u.integer < -256) || (sp[-args].u.integer > 256))
      Pike_error("Invalid base.\n");
    base = sp[-args].u.integer;
  }

  s = low_get_mpz_digits(THIS, base);
  pop_n_elems(args);

  push_string(s);
}

/*! @decl protected string|zero _sprintf(int c, mapping(string:mixed) flags)
 *!
 *! Used by @[sprintf()] to format the value.
 *!
 *! @param c
 *!   The conversion character:
 *!   @int
 *!     @value 'd'
 *!     @value 'u'
 *!       Signed decimal integer.
 *!     @value 'x'
 *!     @value 'X'
 *!       Hexadecimal integer with lower or upper case letters.
 *!     @value 'o'
 *!       Octal integer.
 *!     @value 'b'
 *!       Binary integer.
 *!     @value 'c'
 *!       Without a width, the character with this value. Otherwise a string
 *!       with the binary representation, in two's complement, padded or cut
 *!       to the width. It is in network byte order, or in reversed byte
 *!       order with the @expr{"-"@} flag.
 *!     @value 'O'
 *!       The decimal value, on the form @expr{Gmp.mpz(4711)@} if this is
 *!       a @[Gmp.mpz] object.
 *!     @value 't'
 *!       The string @expr{"object"@}, or @expr{"int"@} for @[bignum].
 *!   @endint
 *!   If a precision is given for @expr{'x'@}, @expr{'X'@}, @expr{'o'@} or
 *!   @expr{'b'@}, only that number of the least significant digits is
 *!   used, and negative numbers are given in two's complement.
 *!
 *! @returns
 *!   Returns the formatted string, or @[UNDEFINED] for any other
 *!   conversion character.
 *!
 *! @throws
 *!   An error is thrown if the fields @expr{"precision"@},
 *!   @expr{"width"@} or @expr{"flag_left"@} in @[flags] have values that
 *!   aren't integers.
 */
static void mpzmod__sprintf(INT32 args)
{
  DECLARE_THIS();
  INT_TYPE precision, width, width_undecided, base = 0, mask_shift = 0;
  struct pike_string *s = 0;
  INT_TYPE flag_left, method;

  debug_malloc_touch(THIS_OBJECT);

  if(args < 2)
    SIMPLE_WRONG_NUM_ARGS_ERROR("_sprintf", 2);
  if(TYPEOF(sp[-args]) != T_INT)
    SIMPLE_ARG_TYPE_ERROR ("_sprintf", 1, "int");
  if(TYPEOF(sp[1-args]) != T_MAPPING)
    SIMPLE_ARG_TYPE_ERROR ("_sprintf", 2, "mapping");

  push_svalue(&sp[1-args]);
  push_static_text("precision");
  f_index(2);
  if(TYPEOF(sp[-1]) != T_INT)
    SIMPLE_ARG_ERROR ("_sprintf", 2,
		      "The field \"precision\" doesn't hold an integer.");
  precision = (--sp)->u.integer;

  push_svalue(&sp[1-args]);
  push_static_text("width");
  f_index(2);
  if(TYPEOF(sp[-1]) != T_INT)
    SIMPLE_ARG_ERROR ("_sprintf", 2,
		      "The field \"width\" doesn't hold an integer.");
  width_undecided = (SUBTYPEOF(sp[-1]) != NUMBER_NUMBER);
  width = (--sp)->u.integer;

  push_svalue(&sp[1-args]);
  push_static_text("flag_left");
  f_index(2);
  if(TYPEOF(sp[-1]) != T_INT)
    SIMPLE_ARG_ERROR ("_sprintf", 2,
		      "The field \"flag_left\" doesn't hold an integer.");
  flag_left=sp[-1].u.integer;
  pop_stack();

  debug_malloc_touch(THIS_OBJECT);

  switch(method = sp[-args].u.integer)
  {
  case 't':
    pop_n_elems(args);
    if(THIS_PROGRAM == bignum_program)
      push_static_text("int");
    else
      push_static_text("object");
    return;

  case 'O':
    if (THIS_PROGRAM == mpzmod_program) {
      push_static_text ("Gmp.mpz(");
      push_string (low_get_mpz_digits (THIS, 10));
      push_static_text (")");
      f_add (3);
      s = (--sp)->u.string;
      break;
    }
    /* Fall through */

  case 'u': /* Note: 'u' is not really supported. */
  case 'd':
    s = low_get_mpz_digits(THIS, 10);
    break;

  case 'x':
  case 'X':
    base += 8;
    mask_shift += 1;
    /* Fall-through. */
  case 'o':
    base += 6;
    mask_shift += 2;
    /* Fall-through. */
  case 'b':
    base += 2;
    mask_shift += 1;

    if(precision > 0)
    {
      mpz_t mask;

      mpz_init_set_ui(mask, 1);
      mpz_mul_2exp(mask, mask, precision * mask_shift);
      mpz_sub_ui(mask, mask, 1);
      mpz_and(mask, mask, THIS);
      s = low_get_mpz_digits(mask, base);
      mpz_clear(mask);
    }
    else
      s = low_get_mpz_digits(THIS, base);
    break;

  case 'c':
    {
      INT_TYPE neg = mpz_sgn (THIS) < 0;
      unsigned char *dst;
      mp_size_t pos;
      size_t length = mpz_size (THIS);
      mpz_t tmp;
      MP_INT *n;
      INT_TYPE i;

      if(width_undecided)
      {
        p_wchar2 ch = mpz_get_ui(THIS);
        if(neg)
          ch = (~ch)+1;
        s = make_shared_binary_string2(&ch, 1);
        break;
      }

      if (neg)
      {
        mpz_init_set(tmp, THIS);
        mpz_add_ui(tmp, tmp, 1);
        length = mpz_size (tmp);
        n = tmp;
      }
      else
        n = THIS;

      if(width < 1)
        width = 1;

      s = begin_shared_string(width);

      if (!flag_left)
        dst = (unsigned char *)STR0(s) + width;
      else
        dst = (unsigned char *)STR0(s);

      pos = 0;
      while(width > 0)
      {
        mp_limb_t x = (length-->0? mpz_getlimbn(n, pos++) : 0);

        if (!flag_left)
          for(i = 0; i < (INT_TYPE)sizeof(mp_limb_t); i++)
          {
            *(--dst) = (unsigned char)((neg ? ~x : x) & 0xff);
	    x >>= 8;
	    if(!--width)
              break;
          }
        else
          for(i = 0; i < (INT_TYPE)sizeof(mp_limb_t); i++)
          {
            *(dst++) = (unsigned char)((neg ? ~x : x) & 0xff);
	    x >>= 8;
	    if(!--width)
              break;
          }
      }

      if(neg)
        mpz_clear(tmp);

      s = end_shared_string(s);
    }
    break;
  }

  debug_malloc_touch(THIS_OBJECT);

  pop_n_elems(args);

  if(s) {
    push_string(s);
    if (method == 'X')
      f_upper_case(1);
  }
  else
    push_undefined();
}

/*! @decl protected int(0..1) _is_type(string type)
 *!
 *! Returns @expr{1@} if @[type] is @expr{"int"@}, and @expr{0@}
 *! otherwise. This makes @[intp()] return true for the object.
 */
static void mpzmod__is_type(INT32 UNUSED(args))
{
    int is_int;
    is_int = Pike_sp[-1].u.string == literal_int_string ? 1 : 0;
    pop_stack();
    push_int( is_int );
}

/*! @decl int(1..) size(void|int(2..62)|int(256..256)|int(-256..-256) base)
 *!
 *! Return how many digits are needed to represent this mpz in the
 *! specified @[base]. The default base is 2, i.e. the number of bits is
 *! returned. The number of bytes is returned for the bases @expr{256@}
 *! and @expr{-256@}.
 *!
 *! The sign is not counted. The size of zero is 1.
 *!
 *! @throws
 *!   An error is thrown if @[base] is invalid.
 *!
 *! @seealso
 *!   @[digits()]
 */
static void mpzmod_size(INT32 args)
{
  DECLARE_THIS();
  int base;
  if (!args)
  {
    /* Default is number of bits */
    base = 2;
  }
  else
  {
    if (TYPEOF(sp[-args]) != T_INT)
      SIMPLE_ARG_TYPE_ERROR ("size", 1, "int");
    if ((sp[-args].u.integer != 256) && (sp[-args].u.integer != -256) &&
        ((sp[-args].u.integer < 2) || (sp[-args].u.integer > 62)))
      SIMPLE_ARG_ERROR ("size", 1, "Invalid base.");
    base = sp[-args].u.integer;
  }
  pop_n_elems(args);

  if (base == 256 || base == -256)
    push_int((mpz_sizeinbase(THIS, 2) + 7) / 8);
  else
  {
    size_t size = mpz_sizeinbase(THIS, base);

    if ((base & (base - 1)) && (size > 1))
    {
      /* mpz_sizeinbase() is only exact for bases that are a power of
       * two. For other bases the result may be one too large. */
      mpz_t limit;
      mpz_init(limit);
#if SIZEOF_CHAR_P > SIZEOF_LONG
      /* The exponent may be too large for an unsigned long (Win64). */
      if (size - 1 > ULONG_MAX)
      {
        size_t exponent = size - 1;
        mpz_t power;
        mpz_set_ui(limit, 1);
        mpz_init_set_ui(power, base);
        do {
          if (exponent & 1) mpz_mul(limit, limit, power);
          exponent >>= 1;
          if (exponent) mpz_mul(power, power, power);
        } while (exponent);
        mpz_clear(power);
      }
      else
#endif
        mpz_ui_pow_ui(limit, base, (unsigned long)(size - 1));
      if (mpz_cmpabs(THIS, limit) < 0)
        size--;
      mpz_clear(limit);
    }
    push_int(size);
  }
}

/*! @decl protected string|int|float cast(string type)
 *!
 *! Cast this mpz object to another type. Allowed types are
 *! @expr{"string"@}, @expr{"int"@} and @expr{"float"@}. Casting to string
 *! gives the decimal representation. Casting to float gives the value
 *! truncated toward zero to the precision of the float.
 *!
 *! @returns
 *!   Returns @[UNDEFINED] for any other type, in which case the cast
 *!   throws an error.
 *!
 *! @seealso
 *!   @[digits()]
 */
static void mpzmod_cast(INT32 args)
{
  DECLARE_THIS();
  struct pike_string *s = sp[-args].u.string;
  if( args ) pop_stack(); /* s have at least one more reference. */

  if( s == literal_int_string )
  {
    add_ref(THIS_OBJECT);
    mpzmod_reduce(THIS_OBJECT);
    if( TYPEOF(Pike_sp[-1]) == T_OBJECT &&
        Pike_sp[-1].u.object->prog != bignum_program )
      {
        push_object(clone_object(bignum_program, 1));
      }
    return;
  }
  else if( s == literal_string_string )
    push_string(low_get_mpz_digits(THIS, 10));
  else if( s == literal_float_string )
    push_float((FLOAT_TYPE)mpz_get_d(THIS));
  else
    push_undefined();
}

double double_from_sval(struct svalue *s)
{
  switch(TYPEOF(*s))
  {
    case T_INT: return (double)s->u.integer;
    case T_FLOAT: return (double)s->u.float_number;
    case T_OBJECT:
      if(IS_MPZ_OBJ (s->u.object))
	return mpz_get_d(OBTOMPZ(s->u.object));
      /* Fallthrough */
    default:
      Pike_error("Bad argument, expected a number of some sort.\n");
  }
  UNREACHABLE();
}

/* Whether the reverse operator should be used in the object. Bignums use it
 * in all objects, including Gmp.mpz objects to get a Gmp.mpz object as the
 * result. Gmp.mpz objects only use it in Gmp.mpq and Gmp.mpf objects. */
#define USE_ROP(O)                                                      \
  ((THIS_PROGRAM == bignum_program) ?                                   \
   ((O)->prog != bignum_program) :                                      \
   (((O)->prog == mpq_program) || ((O)->prog == mpf_program)))

/* Let other objects handle binary operators if they implement the reverse
 * operator lfun, like native integers do. See also BINFUN2, which has its
 * own implementation.
 *
 * f_op is the function for the operator. It is only needed for operators
 * where the lfun may get more than one argument.
 *
 * Returns 1 if the operator has been handled, in which case the arguments
 * have been replaced with the result.
 */
static int mpz_call_rop(INT32 args, int lfun, void (*f_op)(INT32))
{
  DECLARE_THIS();
  INT32 e;

  for (e = 0; e<args; e++)
  {
    struct object *o;
    struct inherit *inh;
    int fun;

    if (TYPEOF(sp[e-args]) != T_OBJECT) continue;
    o = sp[e-args].u.object;
    if (!o->prog || !USE_ROP(o)) continue;
    inh = o->prog->inherits + SUBTYPEOF(sp[e-args]);
    if ((fun = FIND_LFUN(inh->prog, lfun)) == -1) continue;
    fun += inh->identifier_level;

    /* Insert this object before the arguments. */
    memmove(sp+1-args, sp-args, args * sizeof(struct svalue));
    sp++;
    args++;
    SET_SVAL(sp[-args], T_OBJECT, 0, object, THIS_OBJECT);
    add_ref(THIS_OBJECT);
    if (args == 2)
      low_rop(o, fun, 1, args);
    else
      /* Handles the arguments one at a time. */
      f_op(args);
    return 1;
  }
  return 0;
}

#define BINFUN2(name, errmsg_op, fun, OP, f_op, LFUN)			\
static void name(INT32 args)						\
{									\
  DECLARE_THIS();                                                       \
  INT32 e;								\
  struct object *res;							\
  {                                                                     \
    double ret;								\
    INT32 i;                                                            \
    for(e=0; e<args; e++)						\
    {									\
      switch(TYPEOF(sp[e-args]))					\
      {									\
      case T_OBJECT:							\
	{								\
	  struct object *o = sp[e-args].u.object;			\
	  struct program *p = NULL;					\
	  int fun = -1;							\
          if (o->prog && USE_ROP(o) &&                                  \
              (p = o->prog->inherits[SUBTYPEOF(sp[e-args])].prog) &&    \
	      ((fun = FIND_LFUN(p, PIKE_CONCAT(LFUN_R, LFUN))) !=	\
	       -1)) {							\
	    /* Found non-bignum program with double back operator. */	\
	    memmove(Pike_sp+1-args, Pike_sp-args,			\
		    args * sizeof(struct svalue));			\
	    Pike_sp++;							\
	    args++;							\
	    e++;							\
	    SET_SVAL(Pike_sp[-args], T_OBJECT, 0 /* FIXME? */, object,	\
		     THIS_OBJECT);                                      \
	    add_ref(THIS_OBJECT);                                       \
	    args = low_rop(o, fun, e, args);				\
	    if (args > 1) {						\
	      f_op(args);						\
	    }								\
	    return;							\
	  }								\
	}								\
	break;								\
       case T_FLOAT:                                                    \
        /* NB: Only integers so far. */                                 \
        ret=mpz_get_d(THIS);                                            \
        for(i=0; i<=e; i++)                                             \
          ret = ret OP double_from_sval(sp+i-args);                     \
        sp[e-args].u.float_number = (FLOAT_TYPE)ret;                    \
        /* Continue with the remaining arguments, if any. */            \
        if (e+1 < args) f_op(args-e);                                   \
        stack_pop_n_elems_keep_top(e);                                  \
        return;                                                         \
 STRINGCONV(                                                            \
       case T_STRING:                                                   \
        if (THIS_PROGRAM != bignum_program) break;                      \
        memmove(sp-args+1, sp-args, sizeof(struct svalue)*args);        \
        sp++; args++;                                                   \
        SET_SVAL_TYPE(sp[-args], PIKE_T_FREE);				\
        SET_SVAL(sp[-args], T_STRING, 0, string,			\
		 low_get_mpz_digits(THIS, 10));				\
        f_add(args);                                                    \
	return; )							\
      }									\
    }									\
  }									\
  for(e=0; e<args; e++)							\
    if(TYPEOF(sp[e-args]) != T_INT || !FITS_ULONG (sp[e-args].u.integer)) \
      get_mpz(sp+e-args, 1, "`" errmsg_op, e + 1, args);	\
  res = fast_clone_object(THIS_PROGRAM);				\
  mpz_set(OBTOMPZ(res), THIS);						\
  for(e=0;e<args;e++)							\
    if(TYPEOF(sp[e-args]) != T_INT)					\
      fun(OBTOMPZ(res), OBTOMPZ(res), OBTOMPZ(sp[e-args].u.object));	\
    else								\
      PIKE_CONCAT(fun,_ui)(OBTOMPZ(res), OBTOMPZ(res),			\
                           sp[e-args].u.integer);			\
									\
  pop_n_elems(args);                                                    \
  PUSH_REDUCED(res);                                                    \
}									\
                                                                        \
STRINGCONV(                                                             \
static void PIKE_CONCAT(name,_rhs)(INT32 args)				\
{									\
  DECLARE_THIS();                                                       \
  INT32 e;								\
  struct object *res;							\
  {                                                                     \
    double ret;								\
    INT32 i;                                                            \
    for(e=0; e<args; e++)						\
    {									\
      switch(TYPEOF(sp[e-args]))					\
      {									\
       case T_FLOAT:                                                    \
        ret=mpz_get_d(THIS);                                            \
        for(i=0; i<args; i++)                                           \
          ret = ret OP double_from_sval(sp+i-args);                     \
                                                                        \
        pop_n_elems(args);                                              \
        push_float( (FLOAT_TYPE)ret );                                  \
        return;                                                         \
       case T_STRING:                                                   \
        if (THIS_PROGRAM != bignum_program) break;                      \
        push_string(low_get_mpz_digits(THIS, 10));                      \
        f_add(args+1);                                                  \
	return; 							\
      }									\
    }									\
  }									\
  for(e=0; e<args; e++)							\
    if(TYPEOF(sp[e-args]) != T_INT || !FITS_ULONG (sp[e-args].u.integer)) \
      get_mpz(sp+e-args, 1, "``" errmsg_op, e + 1, args);	\
  res = fast_clone_object(THIS_PROGRAM);				\
  mpz_set(OBTOMPZ(res), THIS);						\
  for(e=0;e<args;e++)							\
    if(TYPEOF(sp[e-args]) != T_INT)					\
      fun(OBTOMPZ(res), OBTOMPZ(res), OBTOMPZ(sp[e-args].u.object));	\
    else								\
      PIKE_CONCAT(fun,_ui)(OBTOMPZ(res), OBTOMPZ(res),			\
                           sp[e-args].u.integer);			\
									\
  pop_n_elems(args);							\
  PUSH_REDUCED(res);							\
}									\
)

#define STRINGCONV(X) X

/* NB: There is no `+=(), since it must modify the object, and the result
 *     may be of another type. */

/*! @decl protected Gmp.mpz|Gmp.mpq|Gmp.mpf|float|string @
 *!   `+(int|float|Gmp.mpz|Gmp.mpq|Gmp.mpf|string ... x)
 *! @decl protected Gmp.mpz|float|string ``+(int|float|Gmp.mpz|Gmp.mpq| @
 *!                                              Gmp.mpf|string ... x)
 *!
 *! Addition.
 *!
 *! Adding a @expr{float@} gives a @expr{float@}. If this object is a
 *! @[bignum], i.e. an ordinary integer, adding a string concatenates the
 *! decimal representation and the string. A @[Gmp.mpz] object doesn't
 *! accept strings.
 */
BINFUN2(mpzmod_add, "+", mpz_add, +, f_add, ADD)

#undef STRINGCONV
#define STRINGCONV(X)

/*! @decl protected Gmp.mpz|Gmp.mpq|Gmp.mpf|float @
 *!   `*(int|float|Gmp.mpz|Gmp.mpq|Gmp.mpf ... x)
 *! @decl protected Gmp.mpz|float ``*(int|float|Gmp.mpz|Gmp.mpq|Gmp.mpf ... x)
 *!
 *! Multiplication.
 *!
 *! Multiplying with a @expr{float@} gives a @expr{float@}.
 */
BINFUN2(mpzmod_mul, "*", mpz_mul, *, f_multiply, MULTIPLY)

/*! @decl Gmp.mpz gcd(int|float|Gmp.mpz|Gmp.mpq|Gmp.mpf ... args)
 *!
 *! Return the greatest common divisor between this mpz object and
 *! all the arguments. The result is never negative if there are any
 *! arguments. Without arguments the value of this object is returned.
 *!
 *! @seealso
 *!   @[gcdext()], @[gcdext2()]
 */
static void mpzmod_gcd(INT32 args)
{
  DECLARE_THIS();
  INT32 e;
  struct object *res;
  for(e=0; e<args; e++)
    if(TYPEOF(sp[e-args]) != T_INT || sp[e-args].u.integer<=0)
      get_mpz(sp+e-args, 1, "gcd", e + 1, args);
  res = fast_clone_object(THIS_PROGRAM);
  mpz_set(OBTOMPZ(res), THIS);
  for(e=0;e<args;e++)
    if(TYPEOF(sp[e-args]) != T_INT)
      mpz_gcd(OBTOMPZ(res), OBTOMPZ(res), OBTOMPZ(sp[e-args].u.object));
    else
      mpz_gcd_ui(OBTOMPZ(res), OBTOMPZ(res),sp[e-args].u.integer);

  pop_n_elems(args);
  PUSH_REDUCED(res);
}

/*! @decl protected Gmp.mpz|Gmp.mpq|Gmp.mpf|float @
 *!   `-(int|float|Gmp.mpz|Gmp.mpq|Gmp.mpf ... x)
 *!
 *! Subtraction. All the arguments are subtracted from this value. Without
 *! arguments the negated value is returned.
 *!
 *! Subtracting a @expr{float@}, @[Gmp.mpq] or @[Gmp.mpf] gives a result of
 *! that type.
 */
static void mpzmod_sub(INT32 args)
{
  DECLARE_THIS();
  INT32 e;
  struct object *res;

  if (mpz_call_rop(args, LFUN_RSUBTRACT, f_minus)) return;

  for (e = 0; e<args; e++)
    if (TYPEOF(sp[e-args]) == T_FLOAT)
    {
      double ret = mpz_get_d(THIS);
      for (e = 0; e<args; e++)
        ret -= double_from_sval(sp+e-args);
      pop_n_elems(args);
      push_float((FLOAT_TYPE)ret);
      return;
    }

  if (args)
    for (e = 0; e<args; e++)
      get_mpz(sp + e - args, 1, "`-", e + 1, args);

  res = fast_clone_object(THIS_PROGRAM);
  mpz_set(OBTOMPZ(res), THIS);

  if(args)
  {
    for(e=0;e<args;e++)
      mpz_sub(OBTOMPZ(res), OBTOMPZ(res), OBTOMPZ(sp[e-args].u.object));
  }else{
    mpz_neg(OBTOMPZ(res), OBTOMPZ(res));
  }
  pop_n_elems(args);
  debug_malloc_touch(res);
  PUSH_REDUCED(res);
}

/*! @decl protected Gmp.mpz|float ``-(int|float|Gmp.mpz|Gmp.mpq|Gmp.mpf x)
 *!
 *! Reverse subtraction, i.e. subtracts this value from @[x].
 */
static void mpzmod_rsub(INT32 args)
{
  DECLARE_THIS();
  struct object *res = NULL;

  if(args!=1)
    SIMPLE_WRONG_NUM_ARGS_ERROR ("``-", 1);

  if (TYPEOF(sp[-1]) == T_FLOAT)
  {
    sp[-1].u.float_number -= (FLOAT_TYPE)mpz_get_d(THIS);
    return;
  }

  res = fast_clone_object(THIS_PROGRAM);

  mpz_sub(OBTOMPZ(res), get_mpz(sp-1, 1, "``-", 1, 1), THIS);
  pop_n_elems(args);
  PUSH_REDUCED(res);
}

/*! @decl protected Gmp.mpz|Gmp.mpq|Gmp.mpf|float @
 *!   `/(int|float|Gmp.mpz|Gmp.mpq|Gmp.mpf x)
 *!
 *! Division.
 *!
 *! The result is an integer, rounded toward negative infinity, if @[x] is
 *! an integer. If @[x] is a @expr{float@}, @[Gmp.mpq] or @[Gmp.mpf] the
 *! result has the same type as @[x].
 *!
 *! @throws
 *!   An error is thrown if @[x] is zero, unless it is a @expr{float@}.
 *!
 *! @seealso
 *!   @[`%()]
 */
static void mpzmod_div(INT32 args)
{
  DECLARE_THIS();
  struct object *res;

  if(args!=1)
    SIMPLE_WRONG_NUM_ARGS_ERROR ("`/", 1);

  if (mpz_call_rop(args, LFUN_RDIVIDE, NULL)) return;

  /* NB: This may throw an error, so do it before res is created. */
  if (TYPEOF(sp[-1]) != T_FLOAT && TYPEOF(sp[-1]) != T_INT &&
      !mpz_sgn(get_mpz(sp-1, 1, "`/", 1, 1)))
    SIMPLE_DIVISION_BY_ZERO_ERROR ("`/");

  res = fast_clone_object(THIS_PROGRAM);
  mpz_set(OBTOMPZ(res), THIS);

  switch(TYPEOF(sp[-1]))
  {
  case T_FLOAT:
    {
      double me = mpz_get_d( OBTOMPZ(res) );
      push_float( me / sp[-1].u.float_number );
      free_object(res);
      return;
    }
  case T_INT:
    {
      INT_TYPE i = sp[-1].u.integer;
      int negate = 0;

      if(!i)
      {
        free_object(res);
        SIMPLE_DIVISION_BY_ZERO_ERROR ("`/");
      }

      if (i < 0) {
        i = -i;
        negate = 1;
      }
#ifdef BIG_PIKE_INT
      if ( (unsigned long int)i != (unsigned INT_TYPE)i)
      {
        MP_INT *tmp=get_mpz(sp-1,1,"`/",1,1);
        mpz_fdiv_q(OBTOMPZ(res), OBTOMPZ(res), tmp);
        break;
      }
#endif
      if (negate) {
        /* floor(a/-b) == -ceil(a/b) */
        mpz_cdiv_q_ui(OBTOMPZ(res), OBTOMPZ(res), (unsigned long int)i);
        mpz_neg(OBTOMPZ(res), OBTOMPZ(res));
      } else {
        mpz_fdiv_q_ui(OBTOMPZ(res), OBTOMPZ(res), (unsigned long int)i);
      }
    }
    break;

  default:
    /* Converted above. */
    mpz_fdiv_q(OBTOMPZ(res), OBTOMPZ(res), OBTOMPZ(sp[-1].u.object));
  }

  PUSH_REDUCED(res);
}

/*! @decl protected Gmp.mpz|float ``/(int|float|Gmp.mpz|Gmp.mpq|Gmp.mpf x)
 *!
 *! Reverse division, i.e. divides @[x] with this value.
 *!
 *! The result is a @expr{float@} if @[x] is a @expr{float@}. Otherwise
 *! it is an integer, rounded toward negative infinity.
 *!
 *! @throws
 *!   An error is thrown if this value is zero.
 */
static void mpzmod_rdiv(INT32 args)
{
  DECLARE_THIS();
  MP_INT *a;
  struct object *res = NULL;

  if(args!=1)
    SIMPLE_WRONG_NUM_ARGS_ERROR ("``/", 1);

  if(!mpz_sgn(THIS))
    SIMPLE_DIVISION_BY_ZERO_ERROR ("``/");

  if( TYPEOF(sp[-1]) == PIKE_T_FLOAT )
  {
    sp[-1].u.float_number /= mpz_get_d( THIS  );
    return;
  }
  /* mpq and mpf handled by div in said classes. */

  a=get_mpz(sp-1, 1, "``/", 1, 1);

  res=fast_clone_object(THIS_PROGRAM);
  mpz_fdiv_q(OBTOMPZ(res), a, THIS);
  pop_stack();
  PUSH_REDUCED(res);
}

/* Same as o_mod() for floats. */
static FLOAT_TYPE float_mod(FLOAT_TYPE a, FLOAT_TYPE b)
{
  FLOAT_TYPE quotient = (FLOAT_TYPE)(a / b);
  return (FLOAT_TYPE)(a - b * floor(quotient));
}

/*! @decl protected Gmp.mpz|Gmp.mpq|float @
 *!   `%(int|float|Gmp.mpz|Gmp.mpq|Gmp.mpf x)
 *!
 *! Modulo. The result has the same sign as @[x], or is zero.
 *!
 *! If @[x] is a @expr{float@} the result is a @expr{float@}. If it is a
 *! @[Gmp.mpq] object, the result is the same as from @[Gmp.mpq.``%()].
 *!
 *! @note
 *!   @[Gmp.mpf] doesn't support modulo, so if @[x] is a @[Gmp.mpf] object
 *!   it is converted to an integer.
 *!
 *! @throws
 *!   An error is thrown if @[x] is zero, or if it is a @[Gmp.mpf] object
 *!   that is zero after the conversion to an integer.
 *!
 *! @seealso
 *!   @[`/()]
 */
static void mpzmod_mod(INT32 args)
{
  DECLARE_THIS();
  struct object *res;

  if(args!=1)
    SIMPLE_WRONG_NUM_ARGS_ERROR ("`%", 1);

  if (mpz_call_rop(args, LFUN_RMOD, NULL)) return;

  if (TYPEOF(sp[-1]) == T_FLOAT)
  {
    if (sp[-1].u.float_number == 0.0)
      SIMPLE_DIVISION_BY_ZERO_ERROR ("`%");
    sp[-1].u.float_number = float_mod((FLOAT_TYPE)mpz_get_d(THIS),
                                      sp[-1].u.float_number);
    return;
  }

  if (!mpz_sgn(get_mpz(sp-1, 1, "`%", 1, 1)))
      SIMPLE_DIVISION_BY_ZERO_ERROR ("`%");

  res = fast_clone_object(THIS_PROGRAM);
  mpz_set(OBTOMPZ(res), THIS);
  mpz_fdiv_r(OBTOMPZ(res), OBTOMPZ(res), OBTOMPZ(sp[-1].u.object));

  pop_stack();
  PUSH_REDUCED(res);
}

/*! @decl protected Gmp.mpz|float ``%(int|float|Gmp.mpz|Gmp.mpq|Gmp.mpf x)
 *!
 *! Reverse modulo, i.e. @[x] modulo this value. The result has the same
 *! sign as this value, or is zero.
 *!
 *! @throws
 *!   An error is thrown if this value is zero.
 */
static void mpzmod_rmod(INT32 args)
{
  DECLARE_THIS();
  MP_INT *a;
  struct object *res = NULL;

  if(args!=1)
    SIMPLE_WRONG_NUM_ARGS_ERROR ("``%", 1);

  if(!mpz_sgn(THIS))
    SIMPLE_DIVISION_BY_ZERO_ERROR ("``%");

  if (TYPEOF(sp[-1]) == T_FLOAT)
  {
    sp[-1].u.float_number = float_mod(sp[-1].u.float_number,
                                      (FLOAT_TYPE)mpz_get_d(THIS));
    return;
  }

  a=get_mpz(sp-1, 1, "``%", 1, 1);

  res=fast_clone_object(THIS_PROGRAM);
  mpz_fdiv_r(OBTOMPZ(res), a, THIS);
  pop_stack();
  PUSH_REDUCED(res);
}

/*! @decl array(Gmp.mpz) gcdext(int|float|Gmp.mpz|Gmp.mpq|Gmp.mpf x)
 *!
 *! Compute the greatest common divisor between this mpz object and
 *! @[x]. An array @expr{({g,s,t})@} is returned where @expr{g@} is
 *! the greatest common divisor, and @expr{s@} and @expr{t@} are the
 *! coefficients that satisfy
 *!
 *! @code
 *!                this * s + @[x] * t = g
 *! @endcode
 *!
 *! @seealso
 *!   @[gcdext2], @[gcd]
 */
static void mpzmod_gcdext(INT32 args)
{
  DECLARE_THIS();
  struct object *g, *s, *t;
  MP_INT *a;

  if (args != 1)
    SIMPLE_WRONG_NUM_ARGS_ERROR ("gcdext", 1);

  a = get_mpz(sp-1, 1, "gcdext", 1, 1);

  g = fast_clone_object(THIS_PROGRAM);
  s = fast_clone_object(THIS_PROGRAM);
  t = fast_clone_object(THIS_PROGRAM);

  mpz_gcdext(OBTOMPZ(g), OBTOMPZ(s), OBTOMPZ(t), THIS, a);
  pop_n_elems(args);
  PUSH_REDUCED(g); PUSH_REDUCED(s); PUSH_REDUCED(t);
  f_aggregate(3);
}

/*! @decl array(Gmp.mpz) gcdext2(int|float|Gmp.mpz|Gmp.mpq|Gmp.mpf x)
 *!
 *! Compute the greatest common divisor between this mpz object and
 *! @[x]. An array @expr{({g,s})@} is returned where @expr{g@} is the
 *! greatest common divisor, and @expr{s@} is a coefficient that
 *! satisfies
 *!
 *! @code
 *!                this * s + @[x] * t = g
 *! @endcode
 *!
 *! where @expr{t@} is some integer value.
 *!
 *! @seealso
 *!   @[gcdext], @[gcd]
 */
static void mpzmod_gcdext2(INT32 args)
{
  DECLARE_THIS();
  struct object *g, *s;
  MP_INT *a;

  if (args != 1)
    SIMPLE_WRONG_NUM_ARGS_ERROR ("gcdext2", 1);

  a = get_mpz(sp-args, 1, "gcdext2", 1, 1);

  g = fast_clone_object(THIS_PROGRAM);
  s = fast_clone_object(THIS_PROGRAM);

  mpz_gcdext(OBTOMPZ(g), OBTOMPZ(s), NULL, THIS, a);
  pop_n_elems(args);
  PUSH_REDUCED(g); PUSH_REDUCED(s);
  f_aggregate(2);
}

/*! @decl Gmp.mpz invert(int|float|Gmp.mpz|Gmp.mpq|Gmp.mpf x)
 *!
 *! Return the inverse of this mpz value modulo @[x]. The returned value is
 *! in the range from @expr{0@} up to, but not including, the absolute
 *! value of @[x].
 *!
 *! @throws
 *!   An error is thrown if @[x] is zero or if no inverse exists, i.e. if
 *!   this value and @[x] have a common factor.
 *!
 *! @seealso
 *!   @[powm()], @[gcdext()]
 */
static void mpzmod_invert(INT32 args)
{
  DECLARE_THIS();
  MP_INT *modulo;
  struct object *res;

  if (args != 1)
    SIMPLE_WRONG_NUM_ARGS_ERROR ("invert", 1);
  modulo = get_mpz(sp-1, 1, "invert", 1, 1);

  if (!mpz_sgn(modulo))
    SIMPLE_DIVISION_BY_ZERO_ERROR ("invert");
  res = fast_clone_object(THIS_PROGRAM);
  if (mpz_invert(OBTOMPZ(res), THIS, modulo) == 0)
  {
    free_object(res);
    Pike_error("Not invertible.\n");
  }
  pop_n_elems(args);
  PUSH_REDUCED(res);
}

/*! @decl Gmp.mpz fac()
 *!
 *! Return the factorial of this mpz object.
 *!
 *! @throws
 *!   An error is thrown if the value is negative or doesn't fit in an
 *!   unsigned C @tt{long@}.
 *!
 *! @note
 *!   Factorials grow very quickly, so there may be too little memory for
 *!   the result long before that limit is reached. Pike is then
 *!   terminated, as GMP can't recover from memory shortage.
 */
static void mpzmod_fac(INT32 args)
{
  DECLARE_THIS();
  struct object *res;
  if (mpz_sgn (THIS) < 0)
    Pike_error ("Cannot calculate factorial for negative integer.\n");
  if (!mpz_fits_ulong_p (THIS))
    Pike_error ("Integer too large for factorial calculation.\n");
  res = fast_clone_object (THIS_PROGRAM);
  mpz_fac_ui (OBTOMPZ(res), mpz_get_ui (THIS));
  pop_n_elems (args);
  PUSH_REDUCED (res);
}

/*! @decl Gmp.mpz bin(int|float|Gmp.mpz|Gmp.mpq|Gmp.mpf k)
 *!
 *! Return the binomial coefficient @expr{n@} over @[k], where
 *! @expr{n@} is the value of this mpz object. Negative values of
 *! @expr{n@} are supported using the identity
 *!
 *! @code
 *!     (-n)->bin(k) == (-1)->pow(k) * (n+k-1)->bin(k)
 *! @endcode
 *!
 *! (See Knuth volume 1, section 1.2.6 part G.)
 *!
 *! @throws
 *!   An error is thrown if @[k] is negative or doesn't fit in an unsigned
 *!   C @tt{long@}.
 */
static void mpzmod_bin(INT32 args)
{
  DECLARE_THIS();
  MP_INT *k;
  struct object *res;

  if (args != 1)
    SIMPLE_WRONG_NUM_ARGS_ERROR ("bin", 1);
  k = get_mpz (sp-1, 1, "bin", 1, 1);
  if (mpz_sgn (k) < 0)
    Pike_error ("Cannot calculate binomial with negative k value.\n");
  if (!mpz_fits_ulong_p (k))
    SIMPLE_ARG_ERROR ("bin", 1, "Argument too large.\n");

  res = fast_clone_object(THIS_PROGRAM);
  mpz_bin_ui (OBTOMPZ (res), THIS, mpz_get_ui (k));

  pop_n_elems(args);
  PUSH_REDUCED(res);
}

#define BINFUN(name, errmsg_name, fun, f_op, LFUN)      \
static void name(INT32 args)				\
{							\
  DECLARE_THIS();                                       \
  INT32 e;						\
  struct object *res;					\
  if (mpz_call_rop(args, LFUN, f_op)) return;        \
  for(e=0; e<args; e++)					\
    get_mpz(sp+e-args, 1, errmsg_name, e + 1, args);	\
  res = fast_clone_object(THIS_PROGRAM);		\
  mpz_set(OBTOMPZ(res), THIS);				\
  for(e=0;e<args;e++)					\
    fun(OBTOMPZ(res), OBTOMPZ(res),			\
	OBTOMPZ(sp[e-args].u.object));			\
  pop_n_elems(args);					\
  PUSH_REDUCED(res);					\
}

/*! @decl protected Gmp.mpz `&(int|float|Gmp.mpz|Gmp.mpq|Gmp.mpf ... x)
 *! @decl protected Gmp.mpz ``&(int|float|Gmp.mpz|Gmp.mpq|Gmp.mpf ... x)
 *!
 *! Bitwise and. Negative numbers are treated as being in two's
 *! complement, with an infinite number of leading ones.
 */
BINFUN(mpzmod_and, "`&", mpz_and, f_and, LFUN_RAND)

/*! @decl protected Gmp.mpz `|(int|float|Gmp.mpz|Gmp.mpq|Gmp.mpf ... x)
 *! @decl protected Gmp.mpz ``|(int|float|Gmp.mpz|Gmp.mpq|Gmp.mpf ... x)
 *!
 *! Bitwise or. Negative numbers are treated as being in two's
 *! complement, with an infinite number of leading ones.
 */
BINFUN(mpzmod_or, "`|", mpz_ior, f_or, LFUN_ROR)

/*! @decl protected Gmp.mpz `^(int|float|Gmp.mpz|Gmp.mpq|Gmp.mpf ... x)
 *! @decl protected Gmp.mpz ``^(int|float|Gmp.mpz|Gmp.mpq|Gmp.mpf ... x)
 *!
 *! Bitwise exclusive or. Negative numbers are treated as being in two's
 *! complement, with an infinite number of leading ones.
 */
BINFUN(mpzmod_xor, "`^", mpz_xor, f_xor, LFUN_RXOR)

/*! @decl protected Gmp.mpz `~()
 *!
 *! Bitwise complement, i.e. @expr{-1 - this@}.
 */
static void mpzmod_compl(INT32 args)
{
  DECLARE_THIS();
  struct object *o;
  if (args)
    SIMPLE_WRONG_NUM_ARGS_ERROR ("`~", 0);
  o=fast_clone_object(THIS_PROGRAM);
  mpz_com(OBTOMPZ(o), THIS);
  PUSH_REDUCED(o);
}

/* Compare floats without converting them to integers, and let other objects
 * handle the comparison if they can, like native integers do.
 *
 * lfun is the reverse comparison, i.e. LFUN_GT for `<.
 *
 * Returns 1 if the comparison has been handled, in which case the
 * arguments have been replaced with the result.
 */
static int mpz_call_rcmp(INT32 args, int lfun)
{
  DECLARE_THIS();
  struct svalue *arg = sp-args;

  if (TYPEOF(*arg) == T_FLOAT)
  {
    double val = (double)arg->u.float_number;
    int res = 0;

    /* NB: mpz_cmp_d() supports infinity, but not NaN. */
    if (!PIKE_ISNAN(val))
    {
      int cmp = mpz_cmp_d(THIS, val);
      res = (lfun == LFUN_GT) ? cmp < 0 : (lfun == LFUN_LT) ? cmp > 0 : !cmp;
    }
    pop_n_elems(args);
    push_int(res);
    return 1;
  }

  if (TYPEOF(*arg) == T_OBJECT)
  {
    struct object *o = arg->u.object;
    struct inherit *inh;
    int fun;

    if (!o->prog || IS_MPZ_OBJ(o) || !USE_ROP(o)) return 0;
    inh = o->prog->inherits + SUBTYPEOF(*arg);
    if ((fun = FIND_LFUN(inh->prog, lfun)) == -1) return 0;

    ref_push_object(THIS_OBJECT);
    apply_low(o, fun + inh->identifier_level, 1);

    /* NB: Keep UNDEFINED, which means that the values can't be compared. */
    if (!UNSAFE_IS_ZERO(sp-1))
    {
      pop_stack();
      push_int(1);
    }
    stack_pop_n_elems_keep_top(args);
    return 1;
  }

  return 0;
}

#define CMPEQU(name,errmsg_name,cmp,default,LFUN)         \
static void name(INT32 args)                              \
{                                                         \
  DECLARE_THIS();                                         \
  INT32 i;                                                \
  MP_INT *arg;                                            \
  if(!args) SIMPLE_WRONG_NUM_ARGS_ERROR (errmsg_name, 1); \
  if (mpz_call_rcmp(args, LFUN)) return;               \
  if (!(arg = get_mpz(sp-args, 0, NULL, 0, 0)))		  \
    default;                                              \
  else                                                    \
    i=mpz_cmp(THIS, arg) cmp 0;                           \
  pop_n_elems(args);                                      \
  push_int(i);                                            \
}

#define RET_UNDEFINED do{push_undefined();return;}while(0)

/*! @decl protected int(0..1) `>(mixed with)
 *!
 *! Returns @expr{1@} if this value is greater than @[with], and @expr{0@}
 *! otherwise.
 *!
 *! @note
 *!   Returns @[UNDEFINED] if @[with] isn't a number, in which case the
 *!   comparison throws an error.
 */
CMPEQU(mpzmod_gt, "`>", >, RET_UNDEFINED, LFUN_LT)

/*! @decl protected int(0..1) `<(mixed with)
 *!
 *! Returns @expr{1@} if this value is less than @[with], and @expr{0@}
 *! otherwise.
 *!
 *! @note
 *!   Returns @[UNDEFINED] if @[with] isn't a number, in which case the
 *!   comparison throws an error.
 */
CMPEQU(mpzmod_lt, "`<", <, RET_UNDEFINED, LFUN_GT)

/*! @decl protected int(0..1) `==(mixed with)
 *!
 *! Returns @expr{1@} if this value is equal to @[with], and @expr{0@}
 *! otherwise. Values that aren't numbers are never equal to it.
 */
CMPEQU(mpzmod_eq, "`==", ==, RET_UNDEFINED, LFUN_EQ)

/*! @decl int(0..2) probably_prime_p(void|int(1..) count)
 *!
 *! Return 2 if this mpz object is a prime, 1 if it probably is a
 *! prime, and 0 if it definitely is not a prime. Testing values below
 *! 1000000 will only return 2 or 0. The sign of the value is ignored.
 *!
 *! @param count
 *!   Sets how thorough the test is. The default value is 25 and
 *!   reasonable values are between 15 and 50.
 *!
 *!   Before GMP 6.2 @[count] is the number of Miller-Rabin tests (see
 *!   Knuth volume 2, section 4.5.4, algorithm P) that are made. The
 *!   chance for a false positive is less than
 *!   @expr{pow(0.25,count)@}. Later versions make a Baillie-PSW test,
 *!   followed by @expr{count-24@} Miller-Rabin tests.
 *!
 *! @throws
 *!   An error is thrown if @[count] is less than 1.
 *!
 *! @seealso
 *!   @[next_prime()], @[small_factor()]
 */
static void mpzmod_probably_prime_p(INT32 args)
{
  DECLARE_THIS();
  INT_TYPE count;
  if (args)
  {
    if (TYPEOF(sp[-args]) != T_INT)
      SIMPLE_ARG_TYPE_ERROR ("probably_prime_p", 1, "int(1..)");
    count = sp[-args].u.integer;
    if (count <= 0)
      SIMPLE_ARG_TYPE_ERROR ("probably_prime_p", 1, "int(1..)");
  } else
    count = 25;
  pop_n_elems(args);
  push_int(mpz_probab_prime_p(THIS, count));
}

/* Define NUMBER_OF_PRIMES and primes[] */
#include "prime_table.h"

/* Returns a small factor of n, or 0 if none is found.*/
static unsigned long mpz_small_factor(mpz_t n, int limit)
{
  int i;
  unsigned long stop;

  if (limit > NUMBER_OF_PRIMES)
    limit = NUMBER_OF_PRIMES;

  stop = mpz_get_ui(n);

  if (mpz_cmp_ui(n, stop) != 0)
    stop = ULONG_MAX;
  stop = (long)sqrt(stop)+1;

  for (i = 0; (i < limit) && primes[i] < stop; i++)
    if (mpz_fdiv_ui(n, primes[i]) == 0)
      return primes[i];

  return 0;
}

/*! @decl int(0..) small_factor(void|int(1..) limit)
 *!
 *! Look for a small prime factor of this value by trial division.
 *!
 *! @param limit
 *!   The number of primes to try, starting from 2. At most the first
 *!   1024 primes, i.e. up to 8161, are tried. That is also the default.
 *!
 *! @returns
 *!   Returns the smallest prime factor found, or @expr{0@} if there is
 *!   none. Primes larger than the square root of the value aren't tried,
 *!   so @expr{0@} is returned for positive primes. @expr{0@} is also
 *!   returned for the values 0 and 1.
 *!
 *! @throws
 *!   An error is thrown if @[limit] is less than 1.
 *!
 *! @seealso
 *!   @[probably_prime_p()]
 */
static void mpzmod_small_factor(INT32 args)
{
  DECLARE_THIS();
  INT_TYPE limit;

  if (args)
    {
      if (TYPEOF(sp[-args]) != T_INT)
	SIMPLE_ARG_TYPE_ERROR ("small_factor", 1, "int(1..)");
      limit = sp[-args].u.integer;
      if (limit < 1)
	SIMPLE_ARG_TYPE_ERROR ("small_factor", 1, "int(1..)");
    }
  else
    limit = INT_MAX;
  pop_n_elems(args);
  push_int(mpz_small_factor(THIS, limit));
}

/*! @decl Gmp.mpz next_prime()
 *!
 *! Returns the smallest prime that is larger than this value. In
 *! particular 2 is returned for all values below 2, including negative
 *! ones.
 *!
 *! @note
 *!   A probabilistic primality test is used, so there is an extremely
 *!   small chance that the returned value is a composite number.
 *!
 *! @seealso
 *!   @[probably_prime_p()]
 */
static void mpzmod_next_prime(INT32 args)
{
  DECLARE_THIS();
  struct object *o;

  pop_n_elems(args);

  o = fast_clone_object(THIS_PROGRAM);
  mpz_nextprime(OBTOMPZ(o), THIS);

  PUSH_REDUCED(o);
}

/*! @decl int(-1..1) sgn()
 *!
 *! Return the sign of the integer, i.e. @expr{1@} for positive
 *! numbers, @expr{0@} for zero and @expr{-1@} for negative numbers.
 */
static void mpzmod_sgn(INT32 args)
{
  DECLARE_THIS();
  pop_n_elems(args);
  push_int(mpz_sgn(THIS));
}

/*! @decl Gmp.mpz sqrt()
 *! @decl Gmp.mpz _sqrt()
 *!
 *! Return the truncated integer part of the square root of this
 *! mpz object. @[_sqrt()] is the function called by @[predef::sqrt()].
 *!
 *! @throws
 *!   An error is thrown if the value is negative.
 *!
 *! @seealso
 *!   @[sqrtrem()]
 */
static void mpzmod_sqrt(INT32 args)
{
  DECLARE_THIS();
  struct object *o = 0;   /* Make gcc happy. */
  pop_n_elems(args);
  if(mpz_sgn(THIS)<0)
    Pike_error("Gmp.mpz->sqrt() on negative number.\n");

  o=fast_clone_object(THIS_PROGRAM);
  mpz_sqrt(OBTOMPZ(o), THIS);
  PUSH_REDUCED(o);
}

/*! @decl array(Gmp.mpz) sqrtrem()
 *!
 *! Compute the square root and the remainder.
 *!
 *! @returns
 *!   @array
 *!     @elem Gmp.mpz 0
 *!       The truncated integer part of the square root, i.e. the same
 *!       value as from @[sqrt()].
 *!     @elem Gmp.mpz 1
 *!       The remainder, i.e. the difference between this value and the
 *!       square of the first element. It is zero if this value is a
 *!       perfect square.
 *!   @endarray
 *!
 *! @throws
 *!   An error is thrown if the value is negative.
 *!
 *! @seealso
 *!   @[sqrt()]
 */
static void mpzmod_sqrtrem(INT32 args)
{
  DECLARE_THIS();
  struct object *root = 0, *rem = 0;   /* Make gcc happy. */

  pop_n_elems(args);
  if(mpz_sgn(THIS)<0)
    Pike_error("Gmp.mpz->sqrtrem() on negative number.\n");

  root = fast_clone_object(THIS_PROGRAM);
  rem = fast_clone_object(THIS_PROGRAM);
  mpz_sqrtrem(OBTOMPZ(root), OBTOMPZ(rem), THIS);
  PUSH_REDUCED(root); PUSH_REDUCED(rem);
  f_aggregate(2);
}

/* GMP raises SIGFPE when an mpz would need more limbs than this. */
#define MAX_MPZ_LIMBS ((unsigned long)INT_MAX < ULONG_MAX / GMP_NUMB_BITS ? \
                       (unsigned long)INT_MAX : ULONG_MAX / GMP_NUMB_BITS)

/* Returns 1 if x shifted count bits to the left is too large for GMP. */
static int lsh_too_large(MP_INT *x, unsigned long count)
{
  unsigned long size = mpz_size(x);
  if (!size)
    return 0;
  return size + 1 >= MAX_MPZ_LIMBS ||
    count / GMP_NUMB_BITS > MAX_MPZ_LIMBS - size - 1;
}

/*! @decl protected Gmp.mpz `<<(int|float|Gmp.mpz|Gmp.mpq|Gmp.mpf x)
 *!
 *! Shift this value @[x] bits to the left.
 *!
 *! @throws
 *!   An error is thrown if @[x] is negative, or if this value isn't zero
 *!   and the result would be too large for GMP (on 64-bit systems about
 *!   @expr{2**37@} bits).
 */
static void mpzmod_lsh(INT32 args)
{
  DECLARE_THIS();
  struct object *res = NULL;
  MP_INT *mi;

  if (args != 1)
    SIMPLE_WRONG_NUM_ARGS_ERROR ("`<<", 1);

  if (mpz_call_rop(args, LFUN_RLSH, NULL)) return;

  if(TYPEOF(sp[-1]) == T_INT) {
    if(sp[-1].u.integer < 0)
      SIMPLE_ARG_ERROR ("`<<", 1, "Got negative shift count.");
#ifdef BIG_PIKE_INT
    if (!FITS_ULONG (sp[-1].u.integer) && mpz_sgn (THIS))
      SIMPLE_ARG_ERROR ("`<<", 1, "Shift count too large.");
#endif
    if (lsh_too_large(THIS, sp[-1].u.integer))
      SIMPLE_ARG_ERROR ("`<<", 1, "Shift count too large.");
    res = fast_clone_object(THIS_PROGRAM);
    mpz_mul_2exp(OBTOMPZ(res), THIS, sp[-1].u.integer);
  } else {
    mi = get_mpz(sp-1, 1, "`<<", 1, 1);
    if(mpz_sgn(mi)<0)
      SIMPLE_ARG_ERROR ("`<<", 1, "Got negative shift count.");
    if(!mpz_fits_ulong_p(mi))
    {
       if(mpz_sgn(THIS))
	 SIMPLE_ARG_ERROR ("`<<", 1, "Shift count too large.");
       else {
    /* Special case: shifting 0 left any number of bits still yields 0 */
	  res = fast_clone_object(THIS_PROGRAM);
	  mpz_set_si(OBTOMPZ(res), 0);
       }
    } else {
       if (lsh_too_large(THIS, mpz_get_ui (mi)))
         SIMPLE_ARG_ERROR ("`<<", 1, "Shift count too large.");
       res = fast_clone_object(THIS_PROGRAM);
       mpz_mul_2exp(OBTOMPZ(res), THIS, mpz_get_ui (mi));
    }
  }

  pop_n_elems(args);
  PUSH_REDUCED(res);
}

/*! @decl protected Gmp.mpz `>>(int|float|Gmp.mpz|Gmp.mpq|Gmp.mpf x)
 *!
 *! Shift this value @[x] bits to the right. The result is rounded toward
 *! negative infinity, so negative numbers never become larger than
 *! @expr{-1@}.
 *!
 *! @throws
 *!   An error is thrown if @[x] is negative.
 */
static void mpzmod_rsh(INT32 args)
{
  DECLARE_THIS();
  struct object *res = NULL;

  if (args != 1)
    SIMPLE_WRONG_NUM_ARGS_ERROR ("`>>", 1);

  if (mpz_call_rop(args, LFUN_RRSH, NULL)) return;

  if(TYPEOF(sp[-1]) == T_INT)
  {
     if (sp[-1].u.integer < 0)
       SIMPLE_ARG_ERROR ("`>>", 1, "Got negative shift count.");
#ifdef BIG_PIKE_INT
     if (!FITS_ULONG (sp[-1].u.integer))
     {
	res = fast_clone_object(THIS_PROGRAM);
	mpz_set_si(OBTOMPZ(res), mpz_sgn(THIS)<0? -1:0);
     }
     else
#endif
     {
	res = fast_clone_object(THIS_PROGRAM);
	mpz_fdiv_q_2exp(OBTOMPZ(res), THIS, sp[-1].u.integer);
     }
  }
  else
  {
     MP_INT *mi = get_mpz(sp-1, 1, "`>>", 1, 1);
     if(!mpz_fits_ulong_p (mi)) {
       if(mpz_sgn(mi)<0)
	 SIMPLE_ARG_ERROR ("`>>", 1, "Got negative shift count.");
       res = fast_clone_object(THIS_PROGRAM);
       mpz_set_si(OBTOMPZ(res), mpz_sgn(THIS)<0? -1:0);
     }
     else {
	res = fast_clone_object(THIS_PROGRAM);
	mpz_fdiv_q_2exp(OBTOMPZ(res), THIS, mpz_get_ui (mi));
     }
  }

  pop_n_elems(args);
  PUSH_REDUCED(res);
}

/*! @decl protected Gmp.mpz ``<<(int|float|Gmp.mpz|Gmp.mpq|Gmp.mpf x)
 *!
 *! Shift @[x] to the left by the number of bits given by this value.
 *!
 *! @throws
 *!   An error is thrown if this value is negative, or if @[x] isn't zero
 *!   and the result would be too large for GMP (on 64-bit systems about
 *!   @expr{2**37@} bits).
 */
static void mpzmod_rlsh(INT32 args)
{
  DECLARE_THIS();
  struct object *res = NULL;
  MP_INT *mi;

  if (args != 1)
    SIMPLE_WRONG_NUM_ARGS_ERROR ("``<<", 1);
  if(mpz_sgn(THIS) < 0)
    Pike_error ("Gmp.mpz->``<<(): Got negative shift count.\n");

  mi = get_mpz(sp-1, 1, "``<<", 1, 1);

  if(!mpz_fits_ulong_p(THIS) || lsh_too_large(mi, mpz_get_ui(THIS))) {
    if(mpz_sgn(mi))
      Pike_error ("Gmp.mpz->``<<(): Shift count too large.\n");
    else {
      /* Special case: shifting 0 left any number of bits still yields 0 */
      res = fast_clone_object(THIS_PROGRAM);
      mpz_set_si(OBTOMPZ(res), 0);
    }
  } else {
    res = fast_clone_object(THIS_PROGRAM);
    mpz_mul_2exp(OBTOMPZ(res), mi, mpz_get_ui (THIS));
  }

  pop_n_elems(args);
  PUSH_REDUCED(res);
}

/*! @decl protected Gmp.mpz ``>>(int|float|Gmp.mpz|Gmp.mpq|Gmp.mpf x)
 *!
 *! Shift @[x] to the right by the number of bits given by this value. The
 *! result is rounded toward negative infinity.
 *!
 *! @throws
 *!   An error is thrown if this value is negative.
 */
static void mpzmod_rrsh(INT32 args)
{
  DECLARE_THIS();
  struct object *res = NULL;
  MP_INT *mi;

  if (args != 1)
    SIMPLE_WRONG_NUM_ARGS_ERROR ("``>>", 1);
  mi = get_mpz(sp-1, 1, "``>>", 1, 1);

  if (!mpz_fits_ulong_p (THIS)) {
    if(mpz_sgn(THIS) < 0)
      Pike_error ("Gmp.mpz->``>>(): Got negative shift count.\n");
    res = fast_clone_object(THIS_PROGRAM);
    mpz_set_si(OBTOMPZ(res), mpz_sgn(mi)<0? -1:0);
  }
  else {
    res = fast_clone_object(THIS_PROGRAM);
    mpz_fdiv_q_2exp(OBTOMPZ(res), mi, mpz_get_ui (THIS));
  }

  pop_n_elems(args);
  PUSH_REDUCED(res);
}

/*! @decl Gmp.mpz powm(int|float|Gmp.mpz|Gmp.mpq|Gmp.mpf exp, @
 *!                    int|float|Gmp.mpz|Gmp.mpq|Gmp.mpf mod)
 *!
 *! Return this value raised to @[exp] modulo the absolute value of @[mod].
 *! The modulus can be even or composite. For a negative exponent, raise
 *! the modular inverse to the absolute value of @[exp]. The base and
 *! the modulus must then be coprime.
 *!
 *! @throws
 *!   An error is thrown if @[mod] is zero or if a negative exponent is
 *!   given and no modular inverse exists.
 *!
 *! @seealso
 *!   @[pow]
 */
static void mpzmod_powm(INT32 args)
{
  DECLARE_THIS();
  struct object *res = NULL;
  MP_INT *n, *e;

  if(args != 2)
    SIMPLE_WRONG_NUM_ARGS_ERROR ("powm", 2);

  e = get_mpz(sp - 2, 1, "powm", 1, 2);
  n = get_mpz(sp - 1, 1, "powm", 2, 2);

  if (!mpz_sgn(n))
    SIMPLE_DIVISION_BY_ZERO_ERROR ("powm");
  res = fast_clone_object(THIS_PROGRAM);
  if (mpz_sgn(e) < 0) {
    mpz_t exponent;

    if (!mpz_invert(OBTOMPZ(res), THIS, n)) {
      free_object(res);
      Pike_error("Not invertible.\n");
    }
    mpz_init(exponent);
    mpz_abs(exponent, e);
    mpz_powm(OBTOMPZ(res), OBTOMPZ(res), exponent, n);
    mpz_clear(exponent);
  } else {
    mpz_powm(OBTOMPZ(res), THIS, e, n);
  }
  pop_n_elems(args);
  PUSH_REDUCED(res);
}

/*! @decl int|Gmp.mpz|Gmp.mpq|float ``**(int|float|Gmp.mpz|Gmp.mpq|Gmp.mpf x)
 *!
 *! Return @[x] raised to the value of this object. The case when zero is
 *! raised to zero yields one. A @expr{float@} base gives a @expr{float@}
 *! result. @[Gmp.mpq] bases are first truncated toward zero. @[Gmp.mpf]
 *! bases are first converted to integers, rounding toward negative infinity
 *! with MPFR support, or toward zero without it.
 *! Integer bases give a @[Gmp.mpz] result, or a @[Gmp.mpq] result for
 *! negative exponents. The special cases with exponent zero or ordinary
 *! integer bases @expr{-1@}, @expr{0@} and @expr{1@} can return an ordinary
 *! @expr{int@}.
 *!
 *! @throws
 *!   An error is thrown if an integer zero is raised to a negative value,
 *!   or if the result would be larger than about 1 GB.
 *!
 *! @note
 *!   The @expr{**@} operator uses the @expr{`**()@} function in @[x], if
 *!   it is a @[Gmp.mpq] or @[Gmp.mpf] object, rather than this function.
 *!
 *! @seealso
 *!   @[pow()]
 */
static void mpzmod_rpow(INT32 args)
{
  DECLARE_THIS();

  if (args != 1) {
    SIMPLE_WRONG_NUM_ARGS_ERROR("``**", 1);
  }

  if( TYPEOF(sp[-1]) == PIKE_T_FLOAT )
  {
    sp[-1].u.float_number = pow(sp[-1].u.float_number,
                                mpz_get_d(THIS));
    return;
  }

  if( mpz_sgn(THIS) == 0 )
  {
    push_int(1);
    return;
  }

  /* FIXME: Add a special case for us being == 1.
   *        in which case we can just return.
   */

  if (TYPEOF(sp[-1]) == PIKE_T_INT) {
    INT_TYPE val = sp[-1].u.integer;
    if (!val || val == 1) {
      if (!val && mpz_sgn(THIS) < 0)
        Pike_error("Division by zero.\n");
      /* Identity. */
      return;
    } else if (val == -1) {
      if (!(mpz_getlimbn(THIS, 0) & 1)) {
	/* Even. */
	sp[-1].u.integer = 1;
      }
      return;
    }
  }

  /* Convert the argument to a bignum. */
  get_mpz(sp-1, 1, "``**", 1, args);
  assert(TYPEOF(sp[-1]) == PIKE_T_OBJECT);

  ref_push_object(Pike_fp->current_object);
  apply_lfun(sp[-2].u.object, LFUN_POW, 1);
}

/*! @decl Gmp.mpz|Gmp.mpq|float pow(int|float|Gmp.mpz|Gmp.mpq|Gmp.mpf x)
 *! @decl Gmp.mpz|Gmp.mpq|Gmp.mpf|float @
 *!   `**(int|float|Gmp.mpz|Gmp.mpq|Gmp.mpf x)
 *!
 *! Return this mpz object raised to @[x]. The case when zero is
 *! raised to zero yields one. If @[x] is a negative integer and this
 *! object isn't @expr{-1@} or @expr{1@}, a @[Gmp.mpq] object is
 *! returned.
 *! If @[x] is a @expr{float@}, @[Gmp.mpq] or @[Gmp.mpf], a @expr{float@}
 *! is returned.
 *!
 *! The @expr{**@} operator gives the same result as @[Gmp.mpq.``**()] if @[x] is a
 *! @[Gmp.mpq] object. With MPFR support the result is a @[Gmp.mpf] object
 *! if @[x] is one.
 *!
 *! @throws
 *!   An error is thrown if zero is raised to a negative integer, or if
 *!   the result would be larger than about 1 GB.
 *!
 *! @seealso
 *!   @[powm()]
 */
static void mpzmod_pow(INT32 args)
{
  DECLARE_THIS();
  struct object *res = NULL;
  MP_INT *mi;
  unsigned long exponent = 0;
  size_t size;
  double ep;

  if (args != 1)
    SIMPLE_WRONG_NUM_ARGS_ERROR ("pow", 1);

  if (TYPEOF(sp[-1]) == T_INT) {
    exponent = sp[-1].u.integer;
    if (sp[-1].u.integer < 0) {
    negative_exponent:
      if (!mpz_sgn(THIS)) {
	Pike_error("Division by zero.\n");
      }
      if(mpz_cmp_si(THIS, -1)<0 || mpz_cmp_si(THIS, 1)>0) {
	/* Not -1 or +1. */
	o_negate();	/* NB: Use o_negate() to handle MIN_INT_TYPE. */
	mpzmod_pow(1);
	push_int(1);
	stack_swap();
	push_object(clone_object(mpq_program, 2));
	return;
      }
      /* We are either -1 or +1 here. Flipping the sign of the
       * exponent is ok. And we only care about the exponent
       * being even or odd.
       */
      exponent &= 1;
    }
#ifdef BIG_PIKE_INT
    else if (exponent != sp[-1].u.integer) {
      if(mpz_cmp_si(THIS, -1)<0 || mpz_cmp_si(THIS, 1)>0) {
        /* Not -1, 0, or +1. */
        SIMPLE_ARG_ERROR ("pow", 1, "Exponent too large.");
      }
      /* We are either -1, 0, or +1 here.  We only care about
       * the exponent being even or odd.
       */
      exponent &= 1;
      /* Prevent wrong result for 0^even */
      exponent |= 2;
    }
#endif
  } else if( TYPEOF(sp[-1]) == PIKE_T_FLOAT )
  {
      sp[-1].u.float_number = pow(mpz_get_d(THIS),sp[-1].u.float_number);
      return;
  }
  if( TYPEOF(sp[-1]) == PIKE_T_OBJECT )
  {
      double tmp;
      if( sp[-1].u.object->prog == mpq_program )
      {
          // could use rpow in mpq.. But it does not handle mpz objects.
          tmp = mpq_get_d( (MP_RAT*)sp[-1].u.object->storage );
          push_float( pow(mpz_get_d(THIS),tmp) );
          return;
      }
      else if( sp[-1].u.object->prog == mpf_program )
      {
          tmp = mpf_get_d( (MP_FLT*)sp[-1].u.object->storage );
          push_float( pow(mpz_get_d(THIS),tmp) );
          return;
      }
      else
      {
          mi = get_mpz(sp-1, 1, "pow", 1, 1);
          if (mpz_sgn(mi) < 0) {
            exponent = mpz_get_ui(mi);
            goto negative_exponent;
          }
	  if (mpz_fits_ulong_p(mi) ||
	      ((mpz_cmp_si(THIS, -1) >= 0) && (mpz_cmp_si(THIS, 1) <= 0))) {
	      /* The exponent fits in an unsigned long, or
	       * the base is -1, 0, or 1 in which case the higher bits
	       * of the exponent are not relevant.
	       */
	      exponent=mpz_get_ui(mi);
	  } else {
	      SIMPLE_ARG_ERROR ("pow", 1, "Exponent too large.");
	  }
      }
  }

  /* Cut off at 1GB. */
  size = mpz_size(THIS);
  if (INT_TYPE_MUL_OVERFLOW(exponent, size) ||
      size * exponent > (INT_TYPE)(0x40000000/sizeof(mp_limb_t))) {
    if ((mpz_cmp_si(THIS, -1) < 0) || (mpz_cmp_si(THIS, 1) > 0)) {
      /* Could be a problem. Let's look closer... */
      long e;
      double mantissa = mpz_get_d_2exp(&e, THIS);
      if (mantissa < 0) mantissa = -mantissa;
      ep = (e + log2(mantissa)) * exponent;	/* ~= log2(result) */
      ep /= 8.0;	/* bits ==> bytes */
      if (ep > ((double)0x40000000)) {	/* 1GB */
	SIMPLE_ARG_ERROR ("pow", 1, "Exponent too large.");
      }
    }
  }

  res = fast_clone_object(THIS_PROGRAM);
  mpz_pow_ui(OBTOMPZ(res), THIS, exponent);
  pop_n_elems(args);
  PUSH_REDUCED(res);
}

/* `**(). Differs from pow() in that it lets other objects handle it. */
static void mpzmod_pow_op(INT32 args)
{
  if (args != 1)
    SIMPLE_WRONG_NUM_ARGS_ERROR ("`**", 1);

#ifndef USE_MPFR
  /* Gmp.mpf objects aren't supported as exponents without MPFR. Let
   * mpzmod_pow() convert them to floats. */
  if ((TYPEOF(sp[-1]) != T_OBJECT) ||
      (sp[-1].u.object->prog != mpf_program))
#endif
  if (mpz_call_rop(args, LFUN_RPOW, NULL)) return;

  mpzmod_pow(args);
}

/*! @decl protected int(0..1) `!()
 *!
 *! Returns @expr{1@} if the value is zero, and @expr{0@} otherwise.
 */
static void mpzmod_not(INT32 args)
{
  DECLARE_THIS();
  pop_n_elems(args);
  push_int(!mpz_sgn(THIS));
}

/*! @decl int(-1..) popcount()
 *! For values >= 0, returns the population count (the number of set bits).
 *! For negative values (which have an infinite number of leading ones in a
 *! binary representation), -1 is returned.
 *!
 *! @seealso
 *!   @[hamdist()]
 */
static void mpzmod_popcount(INT32 args)
{
  DECLARE_THIS();
  pop_n_elems(args);
  push_int(mpz_popcount(THIS));
#ifdef BIG_PIKE_INT
/* need conversion from MAXUINT32 to -1 (otherwise it's done already) */
  if (Pike_sp[-1].u.integer==0xffffffffLL)
     Pike_sp[-1].u.integer=-1;
#endif
}

/*! @decl int(-1..) hamdist(int|float|Gmp.mpz|Gmp.mpq|Gmp.mpf x)
 *! Calculates the hamming distance between this number and @[x], i.e. the
 *! number of bits that differ. If one of the numbers is negative and the
 *! other isn't, the number of differing bits is infinite and -1 is
 *! returned.
 *!
 *! @seealso
 *!   @[popcount()]
 */
static void mpzmod_hamdist(INT32 args)
{
  DECLARE_THIS();
  MP_INT *x;
  if (args != 1)
    SIMPLE_WRONG_NUM_ARGS_ERROR ("hamdist", 1);
  x = get_mpz(sp-1, 1, "hamdist", 1, 1);
  push_int((long int)mpz_hamdist(THIS, x));
  stack_swap();
  pop_stack();
}

/*! @decl Gmp.mpz|zero _random(function(int:string(8bit)) random_string, @
 *!                       function(mixed:mixed) random)
 *!
 *! Returns a random value in the range @expr{[0, this)@}. If this
 *! object is less than or equal to zero, @expr{0@} (zero) is
 *! returned instead. This function is called by @[predef::random()].
 *!
 *! @param random_string
 *!   Function that returns a random string of the requested length.
 *!
 *! @param random
 *!   Not used.
 *!
 *! @throws
 *!   An error is thrown if @[random_string] isn't a function, if it
 *!   returns anything else than an 8-bit string of the requested length,
 *!   or if it repeatedly fails to give a value in the range.
 */
static void mpzmod_random(INT32 args)
{
  struct object *res;
  MP_INT *mpz_res;
  size_t bits, bytes;
  mp_limb_t mask;
  int i, fast=0;
  DECLARE_THIS();

  /* NB: Nominally we could survive with just one argument too, but... */
  if (args != 2)
    SIMPLE_WRONG_NUM_ARGS_ERROR("_random", 2);
  if(mpz_sgn(THIS) <= 0)
  {
    push_int(0);
    return;
  }

  /* On stack: random_string, random */
  pop_stack();
  if(TYPEOF(sp[-1]) != T_FUNCTION)
    Pike_error("_random called with non-function argument.\n");

  res = fast_clone_object(THIS_PROGRAM);
  push_object(res);
  stack_swap();

  /* On stack: res, random_string */

  mpz_res = OBTOMPZ(res);
  bits = mpz_sizeinbase(THIS, 2);
  bytes = ((bits-1)>>3)+1;
  mask = (((mp_limb_t)1)<<(bits & ((sizeof(mp_limb_t)<<3) - 1)))-1;

  if (mpz_popcount(THIS) == 1) {
    /* The number of bits is a power of 2.
     * Ie the most significant bit of the masked result
     * should always be zero, so we can shrink the mask.
     */
    if (!mask) {
      mask = ~0;
    }
    mask >>= 1;
    bits--;

    /* There's also no need to compare the limit, as
     * all bitpatterns are valid after masking.
     */
    fast=1;

    if (!(bits & 0x07)) {
      /* One less byte of random data needed. */
      bytes--;
      fast = 2;	/* No need for masking either. */
    }
  }

  if (!(bits & 0x07)) {
    /* Whole number of bytes. No need for masking. */
    mask = 0;
  }

  i = 0;
  do {
    // FIXME: We replace the entire string if we are too large. We
    // could be smarter here, but it's easy to introduce bias by
    // mistake.

    push_int(bytes);
    apply_svalue(&sp[-2], 1);
    if (TYPEOF(sp[-1]) != T_STRING)
      Pike_error("random_string(%"PRINTSIZET"u) returned non string.\n", bytes);
    if ((size_t)sp[-1].u.string->len != bytes ||
        sp[-1].u.string->size_shift != 0)
      Pike_error("Wrong size random string generated.\n");

    mpz_import(mpz_res, bytes, 1, 1, 0, 0, sp[-1].u.string->str);
    pop_stack();

    if (fast == 2) {
      /* We've decreased the number of bytes above.
       * Ie we have the special case of an even number of random bytes.
       */
      goto done;
    }

    if (mask && (mpz_res->_mp_size == THIS->_mp_size)) {
      /* Apply the mask. */
      /*
       * CAVEAT: We're messing with Gmp internals here...
       */
      /* NB: res is always positive, so the subtraction is safe. */
      mpz_res->_mp_d[mpz_res->_mp_size - 1] &= mask;
      /* Get rid of leading zero limbs. Otherwise gmp will get
       * sad and zap innocent memory.
       */
      while (mpz_res->_mp_size && !mpz_res->_mp_d[mpz_res->_mp_size - 1]) {
	mpz_res->_mp_size--;
      }
    }

    if( fast || mpz_cmp(THIS, mpz_res) > 0 )
      goto done;
    /* NB: With a rectangular distribution we have a probability
     *     of success of at least 50% in the test above, so the
     *     failure rate is less than 1 in 2^1000.
     */
  } while (++i < 1000);
  Pike_error("Unable to generate random data.\n");

 done:
  /* Pop the random_string() function. */
  pop_stack();

  /* res is now at the top of the stack. Reduce it. */
  Pike_sp--;
  dmalloc_touch_svalue(Pike_sp);
  PUSH_REDUCED(res);
}

/*! @decl string(7bit) _encode()
 *!
 *! Returns the value as a string in base 36. Used by @[encode_value()].
 *!
 *! @seealso
 *!   @[_decode()]
 */
static void mpzmod__encode(INT32 args)
{
  pop_n_elems(args);
  /* 256 would be better, but then negative numbers
   * won't work... /Hubbe
   */
  push_int(36);
  mpzmod_digits(1);
}

/*! @decl void _decode(string(8bit) data)
 *!
 *! Sets the value from a string returned by @[_encode()]. Used by
 *! @[decode_value()].
 *!
 *! @throws
 *!   An error is thrown if @[data] isn't a valid number in base 36.
 */
static void mpzmod__decode(INT32 args)
{
  /* 256 would be better, but then negative numbers
   * won't work... /Hubbe
   */
  push_int(36);
  mpzmod_create(args+1);
}

/*! @decl int _size_object()
 *!
 *! Returns the number of bytes of memory used for the number. Used by
 *! @[Debug.size_object()].
 */

/*! @endclass
 */

/*! @decl Gmp.mpz fac(int(0..) x)
 *! Returns the factorial of @[x] (@[x]!).
 *!
 *! @throws
 *!   An error is thrown if @[x] is negative or isn't a native integer.
 *!
 *! @seealso
 *!   @[mpz.fac()]
 */
static void gmp_fac(INT32 args)
{
  DECLARE_THIS();
  struct object *res = NULL;
  if (args != 1)
    Pike_error("Gmp.fac: Wrong number of arguments.\n");
  if (TYPEOF(sp[-1]) != T_INT)
    SIMPLE_ARG_TYPE_ERROR ("fac", 1, "int");
  if (sp[-1].u.integer < 0)
    SIMPLE_ARG_ERROR ("fac", 1, "Got negative factorial.");
  res = fast_clone_object(mpzmod_program);
  mpz_fac_ui(OBTOMPZ(res), sp[-1].u.integer);
  pop_n_elems(args);
  PUSH_REDUCED(res);
}

static void mpzmod__size_object(INT32 UNUSED(args))
{
  DECLARE_THIS();
  push_int(ALIMBS(THIS) * sizeof(mp_limb_t) + sizeof(mpz_t));
}

static void init_mpz_glue(struct object * UNUSED(o))
{
  DECLARE_THIS();
  mpz_init(THIS);
}

static void exit_mpz_glue(struct object *UNUSED(o))
{
  DECLARE_THIS();
  if( THIS_OBJECT->flags & OBJECT_CLEAR_ON_EXIT )
    memset(LIMBS(THIS), 0, ALIMBS(THIS) * sizeof(mp_limb_t));
  mpz_clear(THIS);
}

static void gc_recurse_mpz (struct object *o)
{
  DECLARE_THIS();
  if (mc_count_bytes (o))
    mc_counted_bytes += ALIMBS(THIS) * sizeof(mp_limb_t) + sizeof(mpz_t);
}

PMOD_EXPORT void *pike_mp_alloc (size_t alloc_size)
{
  void *ret = malloc (alloc_size);
  if (!ret)
    /* According to gmp docs, we're neither allowed to return zero nor
     * longjmp here. */
    Pike_fatal ("Failed to allocate %"PRINTSIZET"db in gmp library.\n",
		alloc_size);
  return ret;
}

PMOD_EXPORT void *pike_mp_realloc (void *ptr, size_t old_size, size_t new_size)
{
  void *ret = realloc (ptr, new_size);
  if (!ret)
    /* According to gmp docs, we're neither allowed to return zero nor
     * longjmp here. */
    Pike_fatal ("Failed to reallocate %"PRINTSIZET"db block "
		"to %"PRINTSIZET"db in gmp library.\n", old_size, new_size);
  return ret;
}

PMOD_EXPORT void pike_mp_free (void *ptr, size_t UNUSED(size))
{
  free (ptr);
}

#define MPZ_DEFS()							\
  ADD_STORAGE(MP_INT);							\
  									\
  /* function(void|string|int|float|object:void)" */			\
  /* "|function(string,int:void) */					\
  ADD_FUNCTION("create", mpzmod_create,					\
	       tOr(tFunc(tOr5(tVoid,tStr,tInt,tFlt,			\
			      tObj),tVoid),				\
		   tFunc(tStr tInt,tVoid)), ID_PROTECTED);		\
									\
  ADD_FUNCTION("`+",mpzmod_add,tMpz_arith_type, ID_PROTECTED);		\
  ADD_FUNCTION("``+",mpzmod_add_rhs,tMpz_arith_type, ID_PROTECTED);	\
  ADD_FUNCTION("`-",mpzmod_sub,tMpz_arith_type, ID_PROTECTED);		\
  ADD_FUNCTION("``-",mpzmod_rsub,tMpz_arith_type, ID_PROTECTED);	\
  ADD_FUNCTION("`*",mpzmod_mul,tMpz_arith_type, ID_PROTECTED);		\
  ADD_FUNCTION("``*",mpzmod_mul,tMpz_arith_type, ID_PROTECTED);		\
  ADD_FUNCTION("`/",mpzmod_div,tMpz_arith_type, ID_PROTECTED);		\
  ADD_FUNCTION("``/",mpzmod_rdiv,tMpz_arith_type, ID_PROTECTED);	\
  ADD_FUNCTION("`%",mpzmod_mod,tMpz_arith_type, ID_PROTECTED);		\
  ADD_FUNCTION("``%",mpzmod_rmod,tMpz_arith_type, ID_PROTECTED);	\
  ADD_FUNCTION("`&",mpzmod_and,tMpz_binop_type, ID_PROTECTED);		\
  ADD_FUNCTION("``&",mpzmod_and,tMpz_binop_type, ID_PROTECTED);		\
  ADD_FUNCTION("`|",mpzmod_or,tMpz_binop_type, ID_PROTECTED);		\
  ADD_FUNCTION("``|",mpzmod_or,tMpz_binop_type, ID_PROTECTED);		\
  ADD_FUNCTION("`^",mpzmod_xor,tMpz_binop_type, ID_PROTECTED);		\
  ADD_FUNCTION("``^",mpzmod_xor,tMpz_binop_type, ID_PROTECTED);		\
  ADD_FUNCTION("`~",mpzmod_compl,tFunc(tNone,tObj), ID_PROTECTED);	\
									\
  ADD_FUNCTION("`<<",mpzmod_lsh,tMpz_shift_type, ID_PROTECTED);		\
  ADD_FUNCTION("`>>",mpzmod_rsh,tMpz_shift_type, ID_PROTECTED);		\
  ADD_FUNCTION("``<<",mpzmod_rlsh,tMpz_shift_type, ID_PROTECTED);	\
  ADD_FUNCTION("``>>",mpzmod_rrsh,tMpz_shift_type, ID_PROTECTED);	\
									\
  ADD_FUNCTION("`>", mpzmod_gt,tMpz_cmpop_type, ID_PROTECTED);		\
  ADD_FUNCTION("`<", mpzmod_lt,tMpz_cmpop_type, ID_PROTECTED);		\
									\
  ADD_FUNCTION("`==",mpzmod_eq,tMpz_cmpop_type, ID_PROTECTED);		\
									\
  ADD_FUNCTION("`!",mpzmod_not,tFunc(tNone,tInt01), ID_PROTECTED);	\
									\
  ADD_FUNCTION("__hash",mpzmod___hash,tFunc(tNone,tInt), ID_PROTECTED);	\
  ADD_FUNCTION("cast",mpzmod_cast,tFunc(tStr,tMix), ID_PROTECTED);	\
									\
  ADD_FUNCTION("_is_type", mpzmod__is_type, tFunc(tStr,tInt01),         \
               ID_PROTECTED);                                           \
  									\
  ADD_FUNCTION("digits", mpzmod_digits,tFunc(tOr(tVoid,tInt),tStr8), 0);\
  ADD_FUNCTION("encode_json", mpzmod_encode_json,			\
	       tFunc(tOr(tVoid,tInt) tOr(tVoid,tInt),tStr7), 0);	\
  ADD_FUNCTION("_sprintf", mpzmod__sprintf, tFunc(tInt tMapping,tStr),  \
               ID_PROTECTED);                                           \
  ADD_FUNCTION("_size_object",mpzmod__size_object, tFunc(tVoid,tInt),0);\
  ADD_FUNCTION("size", mpzmod_size,tFunc(tOr(tVoid,tInt),tInt1Plus), 0);\
									\
  ADD_FUNCTION("probably_prime_p",mpzmod_probably_prime_p,		\
               tFunc(tOr(tVoid,tIntPos),tInt02),0);                     \
  ADD_FUNCTION("small_factor", mpzmod_small_factor,			\
	       tFunc(tOr(tInt,tVoid),tInt), 0);				\
  ADD_FUNCTION("next_prime", mpzmod_next_prime,				\
	       tFunc(tNone, tMpz_ret), 0);				\
  									\
  ADD_FUNCTION("gcd",mpzmod_gcd, tMpz_binop_type, 0);			\
  ADD_FUNCTION("gcdext",mpzmod_gcdext,tFunc(tMpz_arg,tArr(tMpz_ret)),0);\
  ADD_FUNCTION("gcdext2",mpzmod_gcdext2,tFunc(tMpz_arg,tArr(tMpz_ret)),0);\
  ADD_FUNCTION("invert", mpzmod_invert,tFunc(tMpz_arg,tMpz_ret),0);	\
									\
  ADD_FUNCTION("fac", mpzmod_fac, tFunc(tNone,tMpz_ret), 0);		\
  ADD_FUNCTION("bin", mpzmod_bin, tFunc(tMpz_arg,tMpz_ret), 0);         \
  ADD_FUNCTION("sgn", mpzmod_sgn, tFunc(tNone,tInt), 0);		\
  ADD_FUNCTION("sqrt", mpzmod_sqrt,tFunc(tNone,tMpz_ret),0);		\
  ADD_FUNCTION("_sqrt", mpzmod_sqrt,tFunc(tNone,tMpz_ret),0);		\
  ADD_FUNCTION("sqrtrem",mpzmod_sqrtrem,tFunc(tNone,tArr(tMpz_ret)),0); \
  ADD_FUNCTION("powm",mpzmod_powm,tFunc(tMpz_arg tMpz_arg,tMpz_ret),0);	\
  ADD_FUNCTION("pow", mpzmod_pow,tMpz_pow_type, 0);                  \
  ADD_FUNCTION("`**", mpzmod_pow_op,tMpz_pow_type, 0);               \
  ADD_FUNCTION("``**", mpzmod_rpow,tMpz_rpow_type, 0);               \
									\
  ADD_FUNCTION("popcount", mpzmod_popcount,tFunc(tVoid,tInt), 0);	\
  ADD_FUNCTION("hamdist", mpzmod_hamdist,tFunc(tMpz_arg,tInt), 0);	\
									\
  ADD_FUNCTION("_random",mpzmod_random,tFunc(tFunction tFunction,tOr(tMpz_ret,tZero)),0); \
  									\
  ADD_FUNCTION("_encode",mpzmod__encode,tFunc(tNone,tStr8),0);		\
  									\
  ADD_FUNCTION("_decode",mpzmod__decode,tFunc(tStr8,tVoid),0);		\
  									\
  set_init_callback(init_mpz_glue);					\
  set_exit_callback(exit_mpz_glue);					\
  set_gc_recurse_callback (gc_recurse_mpz);


PIKE_MODULE_INIT
{
  /* Make sure that gmp uses the same malloc functions as we do since
   * we got code that frees blocks allocated inside gmp (e.g.
   * mpf.get_string). This also ensures that gmp uses dlmalloc if we
   * do on Windows. In case gmp already uses the same malloc, this is
   * essentially just a NOP. */
  mp_set_memory_functions (pike_mp_alloc, pike_mp_realloc, pike_mp_free);

  start_new_program();

  MPZ_DEFS();

#if 0
  /* These are not implemented yet */
  /* function(:int) */
  ADD_FUNCTION("squarep", mpzmod_squarep,tFunc(tNone,tInt), 0);
  ADD_FUNCTION("divmod", mpzmod_divmod, tFunc(tMpz_arg,tArr(tMpz_ret)), 0);
  ADD_FUNCTION("divm", mpzmod_divm, tFunc(tMpz_arg tMpz_arg,tMpz_ret), 0);
#endif

  mpzmod_program=end_program();
  mpzmod_program->id = PROG_GMP_MPZ_ID;
  add_program_constant("mpz", mpzmod_program, 0);

  ADD_FUNCTION("fac", gmp_fac,tFunc(tInt,tObj), 0);

  /* This program autoconverts to integers, Gmp.mpz does not!!
   * magic? no, just an if statement :)              /Hubbe
   */
  start_new_program();

#undef tMpz_ret
#define tMpz_ret tInt

  /* I first tried to just do an inherit here, but it becomes too hard
   * to tell the programs apart when I do that..          /Hubbe
   */
  MPZ_DEFS();

  add_program_constant("bignum", bignum_program=end_program(), 0);
  bignum_program->id = PROG_GMP_BIGNUM_ID;
  bignum_program->flags |=
    PROGRAM_NO_WEAK_FREE |
    PROGRAM_NO_EXPLICIT_DESTRUCT |
    PROGRAM_CONSTANT ;

  mpz_init (mpz_int_type_min);
  mpz_setbit (mpz_int_type_min, INT_TYPE_BITS);
  mpz_neg (mpz_int_type_min, mpz_int_type_min);

#if SIZEOF_INT64 != SIZEOF_LONG || SIZEOF_INT_TYPE != SIZEOF_LONG 
  mpz_init (mpz_int64_min);
  mpz_setbit (mpz_int64_min, INT64_BITS);
  mpz_neg (mpz_int64_min, mpz_int64_min);
#endif
  pike_init_mpq_module();
  pike_init_mpf_module();
  pike_init_smpz_module();

  /*! @decl constant string version
   *! The version of the current GMP library, e.g. @expr{"6.1.0"@}.
   *!
   *! @note
   *!   On Windows this constant is missing if the version can't be
   *!   looked up in the GMP library.
   */
#ifdef __NT__
  /* NB: <gmp.h> lacks sufficient export declarations to export
   *     and import variables like gmp_version to gmp.lib.
   *     We thus need to look up the symbol by hand.
   */
  {
    HINSTANCE gmp_dll = LoadLibraryA("gmp");
    if (gmp_dll) {
      const char **gmp_version_var =
        (void *)GetProcAddress(gmp_dll, DEFINETOSTR(gmp_version));
      if (gmp_version_var) {
	const char *gmp_version = *gmp_version_var;
	add_string_constant("version", gmp_version, 0);
      }
      FreeLibrary(gmp_dll);
    }
  }
#else
  add_string_constant("version", gmp_version, 0);
#endif
}

PIKE_MODULE_EXIT
{
  pike_exit_smpz_module();
  pike_exit_mpf_module();
  pike_exit_mpq_module();

  free_program(mpzmod_program);
  free_program(bignum_program);
  bignum_program = NULL;

  mpz_clear (mpz_int_type_min);
#if SIZEOF_INT64 != SIZEOF_LONG || SIZEOF_INT_TYPE != SIZEOF_LONG 
  mpz_clear (mpz_int64_min);
#endif
}

/*! @endmodule
 */
