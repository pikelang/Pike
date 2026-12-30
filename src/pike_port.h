/*
|| This file is part of Pike. For copyright information see COPYRIGHT.
|| Pike is distributed under GPL, LGPL and MPL. See the file COPYING
|| for more information.
*/

#ifndef PORT_H
#define PORT_H

#include "global.h"
#include "pike_memory.h"

#ifdef __MINGW32__
/******************************************************/
/* First we must ensure that all defines are in mingw */
/******************************************************/
#ifndef PROCESSOR_PPC_601
#define PROCESSOR_PPC_601       601
#endif

#ifndef PROCESSOR_PPC_604
#define PROCESSOR_PPC_603       603
#endif

#ifndef PROCESSOR_PPC_604
#define PROCESSOR_PPC_604       604
#endif

#ifndef PROCESSOR_PPC_620
#define PROCESSOR_PPC_620       620
#endif

#ifndef PROCESSOR_OPTIL
#define PROCESSOR_OPTIL         0x494f  /* MSIL */
#endif

#ifndef PROCESSOR_ARCHITECTURE_MSIL
#define PROCESSOR_ARCHITECTURE_MSIL 8
#endif

#ifndef PROCESSOR_ARCHITECTURE_AMD64
#define PROCESSOR_ARCHITECTURE_AMD64            9
#endif

#ifndef PROCESSOR_ARCHITECTURE_IA32_ON_WIN64
#define PROCESSOR_ARCHITECTURE_IA32_ON_WIN64    10
#endif

#ifndef PROCESSOR_HITACHI_SH3
#define PROCESSOR_HITACHI_SH3   10003   /* Windows CE */
#endif

#ifndef PROCESSOR_HITACHI_SH3E
#define PROCESSOR_HITACHI_SH3E  10004   /* Windows CE */
#endif

#ifndef PROCESSOR_HITACHI_SH4
#define PROCESSOR_HITACHI_SH4   10005   /* Windows CE */
#endif

#ifndef PROCESSOR_SHx_SH3
#define PROCESSOR_SHx_SH3       103     /* Windows CE */
#endif

#ifndef PROCESSOR_SHx_SH4
#define PROCESSOR_SHx_SH4       104     /* Windows CE */
#endif

#ifndef PROCESSOR_STRONGARM
#define PROCESSOR_STRONGARM     2577    /* Windows CE - 0xA11 */
#endif

#ifndef PROCESSOR_ARM720
#define PROCESSOR_ARM720        1824    /* Windows CE - 0x720 */
#endif

#ifndef PROCESSOR_ARM820
#define PROCESSOR_ARM820        2080    /* Windows CE - 0x820 */
#endif

#ifndef PROCESSOR_ARM920
#define PROCESSOR_ARM920        2336    /* Windows CE - 0x920 */
#endif

#ifndef PROCESSOR_ARM_7TDMI
#define PROCESSOR_ARM_7TDMI     70001   /* Windows CE */
#endif

#ifndef LOGON32_LOGON_NETWORK
#define LOGON32_LOGON_NETWORK 3
#endif

/* FP_CLASS compleation */

#if defined(__aarch64__) && defined(PIKE_USE_MACHINE_CODE)
/* The Windows implementation of longjmp in ucrtbase.dll always does stack
   unwinding on 64-bit ARM, which does not work with generated code.
   Use the MinGW implementation of setjmp/longjmp instead */
#define __USE_MINGW_SETJMP_NON_SEH
#include <setjmp.h>
#undef setjmp
#undef longjmp
extern int __mingw_setjmp(jmp_buf);
extern void __attribute__((noreturn)) __mingw_longjmp(jmp_buf, int);
#define setjmp(env) __mingw_setjmp(env)
#define longjmp(env, val) __mingw_longjmp(env, val)
#endif

#endif /* __MINGW32__ */

#ifndef HAVE_GETTIMEOFDAY
PMOD_EXPORT void GETTIMEOFDAY(struct timeval *t);
#else
#  ifdef GETTIMEOFDAY_TAKES_TWO_ARGS
#    define GETTIMEOFDAY(X) gettimeofday((X),NULL)
#  else
#    define GETTIMEOFDAY gettimeofday
#  endif
#endif

#ifdef HAVE_ARC4RANDOM
/* Make OpenBSDs linker shut up about rand() possibly being deterministic. */
#define rand()	arc4random()
#endif

#if !defined(HAVE_SNPRINTF) && defined(HAVE__SNPRINTF)
/* In WIN32 snprintf is known as _snprintf... */
#define snprintf _snprintf
#endif

#ifndef HAVE_STRLCPY
static inline size_t PIKE_UNUSED_ATTRIBUTE strlcpy(char *dst,
                                                   const char *src,
                                                   size_t dstsz)
{
  size_t ret = 0;
  if (!dstsz) return 0;
  while (--dstsz) {
    if (!(*(dst++) = *(src++))) return ret;
    ret++;
  }
  *dst = 0;
  return ret;
}
#endif

#ifndef HAVE_STRLCAT
static inline size_t PIKE_UNUSED_ATTRIBUTE strlcat(char *dst,
                                                   const char *src,
                                                   size_t dstsz)
{
  size_t ret = 0;
  while(dstsz && *dst) {
    dst++;
    dstsz--;
    ret++;
  }
  return ret + strlcpy(dst, src, dstsz);
}
#endif

#ifndef HAVE_RINT
#define rintf(X) floorf ((X) + 0.5)
#define rint(X) floor( (X) + 0.5 )
#define rintl(X) floorl ((X) + 0.5)
#endif

#ifndef HAVE_STRCASECMP
PMOD_EXPORT int STRCASECMP(const char *a,const char *b);
#else
#  define STRCASECMP(A,B) strcasecmp(A,B)
#endif

#ifndef HAVE_STRNCASECMP
PMOD_EXPORT int STRNCASECMP(const char *a, const char *b, size_t n);
#else
#  define STRNCASECMP(A,B,N) strncasecmp(A,B,N)
#endif

/* NB: snprintf is in C99 and SUSv2 and POSIX.1-2001.
 *     All relevant platforms have snprintf (or _snprintf).
 */
#define SNPRINTF snprintf

#define HAVE_STRCHR 1
#define STRCHR strchr
#ifdef STRCHR_DECL_MISSING
char *strchr(const char *s,int c);
#endif

#ifndef HAVE_STRDUP
#undef strdup
#ifdef HAVE__STRDUP
#define strdup(X) _strdup(X)
#else
char *strdup(const char *str);
#endif
#endif

#ifndef HAVE_LOG2
#undef log2
double log2(double val);
#endif

#ifdef EXTRACT_UCHAR_BY_CAST
#  define EXTRACT_UCHAR(p) (*(const unsigned char *)(p))
#else
#  define EXTRACT_UCHAR(p) (0xff & (int)*(p))
#endif

#ifdef EXTRACT_CHAR_BY_CAST
#  define EXTRACT_CHAR(p) (*(const signed char *)(p))
#else
static inline int EXTRACT_CHAR(const char *p) { return *p > 0x7f ? *p - 0x100 : *p; }
#endif

/* Implementation in pike_memory.h */
#define EXTRACT_UWORD(p) (get_unaligned16(p))
#define EXTRACT_WORD(p) ((INT16)get_unaligned16(p))
#define EXTRACT_INT(p) ((INT32)get_unaligned32(p))

PMOD_EXPORT void sysleep(double left);

PMOD_EXPORT /*@null@*/ void *pike_realloc(void *ptr, size_t sz);

#ifdef OWN_GETHRTIME
void own_gethrtime_init(void);
void own_gethrtime_update(struct timeval *ptr);
long long gethrtime(void);

#define hrtime_t long long
#endif

#ifdef __clang__
#define PIKE_CLANG_FEATURE(x)   __has_feature(x)
#define PIKE_CLANG_BUILTIN(x)   __has_builtin(x)
#else
#define PIKE_CLANG_FEATURE(x)	(0)
#define PIKE_CLANG_BUILTIN(x)   (0)
#endif

#ifdef USE_CRYPT_C
char *pike_des_crypt(const char *, const char *);
#ifndef USE_PIKE_DES_CRYPT_ONLY
char *crypt(const char *, const char *);
#endif
#endif /* USE_CRYPT_C */

#endif
