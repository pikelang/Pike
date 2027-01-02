/*
|| This file is part of Pike. For copyright information see COPYRIGHT.
|| Pike is distributed under GPL, LGPL and MPL. See the file COPYING
|| for more information.
*/

/*
 * Pike interface to ODBC compliant databases.
 *
 */

#ifndef PIKE_PRECOMPILED_ODBC_H
#define PIKE_PRECOMPILED_ODBC_H

/*
 * Includes
 */

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif /* HAVE_CONFIG_H */

#ifdef HAVE_ODBC
#ifdef HAVE_ISQL_H
#include <isql.h>
#else /* !HAVE_ISQL_H */
#ifdef HAVE_QEODBC_H
#include <qeodbc.h>
#else
#ifdef HAVE_WINDOWS_H
#include <windows.h>
#else /* !HAVE_WINDOWS_H */
#ifndef HAVE_SQL_H
#undef HAVE_ODBC
#endif /* !HAVE_SQL_H */
#endif /* HAVE_WINDOWS_H */
#endif /* HAVE_QEODBC_H */
#endif /* HAVE_ISQL_H */
#endif /* HAVE_ODBC */

#ifdef HAVE_ODBC

#ifndef HAVE_ISQL_H
#ifdef HAVE_SQL_H
#include <sql.h>
#endif /* HAVE_SQL_H */
#endif /* !HAVE_ISQL_H */

#ifdef HAVE_ISQLEXT_H
#include <isqlext.h>
#else /* !HAVE_ISQLEXT_H */
#ifdef HAVE_SQLEXT_H
#include <sqlext.h>
#endif /* HAVE_SQLEXT_H */
#endif /* HAVE_ISQLEXT_H */

#if SIZEOF_SQLWCHAR == 2
#define PRINTSQLWCHAR   "w"
#elif SIZEOF_SQLWCHAR == 4
#define PRINTSQLWCHAR   "ll"
#endif

/*
 * Globals
 */

extern struct program *Odbc_odbc_program;
extern struct program *Odbc_Result_program;
extern struct program *Odbc_TypedResult_program;

extern int Odbc_Result_program_fun_num;
extern int Odbc_TypedResult_program_fun_num;

/*
 * Typedefs
 */

#ifndef HAVE_SQLSMALLINT
typedef SWORD   SQLSMALLINT;
#endif /* HAVE_SQLSMALLINT */

#ifndef HAVE_SQLUSMALLINT
typedef UWORD   SQLUSMALLINT;
#endif /* HAVE_SQLUSMALLINT */

#ifndef HAVE_SQLINTEGER
typedef SDWORD  SQLINTEGER;
#endif /* !HAVE_SQLINTEGER */

#ifndef HAVE_SQLUINTEGER
typedef UDWORD  SQLUINTEGER;
#endif /* !HAVE_SQLUINTEGER */

#ifndef HAVE_SQLLEN
typedef SQLINTEGER      SQLLEN;
#endif /* !HAVE_SQLLEN */

#ifndef HAVE_SQLULEN
typedef SQLUINTEGER     SQLULEN;
#endif /* !HAVE_SQLLEN */

#ifndef HAVE_SQLHENV
typedef HENV    SQLHENV;
#endif /* !HAVE_SQLENV */

#ifndef HAVE_SQLHDBC
typedef HDBC    SQLHDBC;
#endif /* !HAVE_SQLHDBC */

#ifndef HAVE_SQLHSTMT
typedef HSTMT   SQLHSTMT;
#endif /* !HAVE_SQLSTMT */

/*
 * Structures
 */

struct field_info {
  SWORD type;           /* C type to get the field as a string with. */
  SWORD typed_type;     /* C type in typed mode, or one of the below. */
  SQLULEN size;         /* Size of the string in bytes, or 0. */
};

/* Get the field as a string, and then convert it. These don't collide
 * with the C types. */
#define TYPED_STRING            0
#define TYPED_NUMERIC           10000
#define TYPED_USER_DEFINED      10001

/* The statement handle of a result. */
struct pike_odbc_stmt {
  SQLHSTMT hstmt;       /* SQL_NULL_HSTMT if it has been freed. */
  struct pike_odbc_stmt *next;
};

/* The state of a connection, shared with its results.
 *
 * References are held by the connection, its results and native calls.
 * Everything except the mutex with its owner and depth is changed with
 * the interpreter lock held. The handles are only freed with the mutex
 * held too. */
struct pike_odbc_conn {
  PIKE_MUTEX_T mutex;
  void *owner;
  int depth;
  unsigned int refs;
  SQLHDBC hdbc;         /* SQL_NULL_HDBC after destruct(). */
  struct pike_odbc_stmt *statements;
  SQLLEN affected_rows;
  unsigned int flags;
  struct pike_string *last_error;
};

/*
 * Defines
 */

#define PIKE_ODBC       THIS_ODBC_ODBC
#define PIKE_ODBC_RES   THIS_ODBC_RESULT

/* Flags */
#define PIKE_ODBC_CONNECTED             1
#define PIKE_ODBC_OLD_TDS_KLUDGE        2
/* String shift used for wide data. */
#define PIKE_ODBC_WDATA_SHIFT_SHIFT     2
#define PIKE_ODBC_WDATA_SHIFT_MASK      12
/* String shift used for wide labels. */
#define PIKE_ODBC_WLABEL_SHIFT_SHIFT    4
#define PIKE_ODBC_WLABEL_SHIFT_MASK     48
/* String shift used for wide queries. */
#define PIKE_ODBC_WQUERY_SHIFT_SHIFT    6
#define PIKE_ODBC_WQUERY_SHIFT_MASK     192
/* The DBMS treats backslashes in string literals as escapes. */
#define PIKE_ODBC_BACKSLASH_ESCAPES     256

#define SQL_OK(CODE) \
  (((CODE) == SQL_SUCCESS) || ((CODE) == SQL_SUCCESS_WITH_INFO))

/* For calls that don't use any connection. */
#define ODBC_ALLOW() THREADS_ALLOW()
#define ODBC_DISALLOW() THREADS_DISALLOW()

/* The same for calls on the connection or its statements. They are
 * serialized with the mutex of the connection. */
#ifdef PIKE_THREADS
#define ODBC_SELF() ((void *)Pike_interpreter.thread_state)
#else
#define ODBC_SELF() ((void *)1)
#endif
#define ODBC_ALLOW_ON(CONN) do {                                      \
    struct pike_odbc_conn *odbc_conn_ = (CONN);                       \
    void *odbc_self_ = ODBC_SELF();                                   \
    odbc_conn_->refs++;                                               \
    THREADS_ALLOW();                                                  \
    low_odbc_lock(odbc_conn_, odbc_self_)
#define ODBC_DISALLOW_ON()                                            \
    low_odbc_unlock(odbc_conn_);                                      \
    THREADS_DISALLOW();                                               \
    pike_odbc_free_conn(odbc_conn_);                                  \
  } while (0)

/*
 * Prototypes
 */
struct pike_odbc_conn *pike_odbc_get_conn(void *odbc_storage);
void pike_odbc_free_conn(void *conn);
void low_odbc_lock(struct pike_odbc_conn *conn, void *self);
void low_odbc_unlock(struct pike_odbc_conn *conn);
void pike_odbc_lock(struct pike_odbc_conn *conn);
void pike_odbc_unlock(void *conn);
void odbc_free_stmt(struct pike_odbc_conn *conn, struct pike_odbc_stmt *stmt);
void push_sqlwchar(SQLWCHAR *str, size_t len);
void odbc_error(const char *fun, const char *msg,
                struct pike_odbc_conn *conn, SQLHSTMT hstmt,
                RETCODE code, void (*clean)(void *), void *clean_arg);

void init_odbc_res_programs(void);
void exit_odbc_res(void);

#endif /* HAVE_ODBC */

#endif /* PIKE_PRECOMPILED_ODBC_H */
