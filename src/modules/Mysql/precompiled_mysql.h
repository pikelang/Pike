/*
|| This file is part of Pike. For copyright information see COPYRIGHT.
|| Pike is distributed under GPL, LGPL and MPL. See the file COPYING
|| for more information.
*/

/*
 * SQL database connectivity for Pike
 *
 */

#ifndef PRECOMPILED_MYSQL_H
#define PRECOMPILED_MYSQL_H

/*
 * Includes
 */

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif /* HAVE_CONFIG_H */

#ifdef HAVE_WINSOCK_H
#include <winsock.h>
#endif

/* From the mysql-dist */
/* Workaround for versions prior to 3.20.0 not beeing protected against
 * multiple inclusion.
 */
#ifndef _mysql_h
#ifdef HAVE_MYSQL_H
#include <mysql.h>
#else
#ifdef HAVE_MYSQL_MYSQL_H
#include <mysql/mysql.h>
#else
#error Need mysql.h header-file
#endif /* HAVE_MYSQL_MYSQL_H */
#endif /* HAVE_MYSQL_H */
#ifndef _mysql_h
#define _mysql_h
#endif
#endif

/*
 * Macros
 */

#define PIKE_MYSQL_FLAG_STORE_RESULT	1
#define PIKE_MYSQL_FLAG_TYPED_RESULT	2

/*
 * Types
 */

/* A connection to the server.
 *
 * It is shared by the connection object and the streamed results from
 * it, since the client library needs the connection both to fetch the
 * rows of such a result and to free it.
 */
struct pike_mysql_conn {
  MYSQL *mysql;
#ifdef PIKE_THREADS
  PIKE_MUTEX_T lock;    /* Held when mysql is used without the
                         * interpreter lock. */
#endif
  int refs;             /* Protected by the interpreter lock. */
  int closed;           /* The connection object has been destructed.
                         * Protected by lock. */
};

/* A result.
 *
 * The result object has one reference, and every thread that is
 * fetching a row from the server has one.
 */
struct pike_mysql_res {
  MYSQL_RES *result;
  struct pike_mysql_conn *conn; /* NULL unless the result is streamed. */
  int refs;                     /* Protected by the interpreter lock. */

  /* The rest is only used for streamed results.
   * Protected by conn->lock. */
  int done;                     /* All rows have been fetched. */
  unsigned int err;             /* Error code if fetching failed. */
  char errmsg[512];
};

/* Like THREADS_ALLOW() and THREADS_DISALLOW(), but also hold the lock
 * of the connection. */
#ifdef PIKE_THREADS
#define CONN_ALLOW(CONN) do {                   \
    PIKE_MUTEX_T *lock__ = &(CONN)->lock;       \
    THREADS_ALLOW();                            \
    mt_lock(lock__);
#define CONN_DISALLOW()                         \
    mt_unlock(lock__);                          \
    THREADS_DISALLOW();                         \
  } while(0)
#else /* !PIKE_THREADS */
#define CONN_ALLOW(CONN)        do {
#define CONN_DISALLOW()         } while(0)
#endif /* PIKE_THREADS */

/*
 * Prototypes
 */

/* From mysql.c */

void release_mysql_conn(struct pike_mysql_conn *conn);

/* From result.c */

struct object *make_mysql_result(MYSQL_RES *result,
                                 struct pike_mysql_conn *conn, int flags);
void init_mysql_res_efuns(void);
void init_mysql_res_programs(void);
void exit_mysql_res(void);
void mysqlmod_parse_field(MYSQL_FIELD *field, int support_default);

#endif /* PRECOMPILED_MYSQL_H */
