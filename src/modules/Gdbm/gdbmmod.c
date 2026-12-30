/*
|| This file is part of Pike. For copyright information see COPYRIGHT.
|| Pike is distributed under GPL, LGPL and MPL. See the file COPYING
|| for more information.
*/

#include "module.h"
#include "gdbm_machine.h"
#include "pike_threads.h"

/* Todo: make sure only one thread accesses the same gdbmmod */

#include "interpret.h"
#include "module_support.h"
#include "gc.h"

#if defined(HAVE_GDBM_H) && defined(HAVE_LIBGDBM)

#include <gdbm.h>

#ifdef _REENTRANT
static PIKE_MUTEX_T gdbm_lock STATIC_MUTEX_INIT;
#endif

#define sp Pike_sp
static struct program *iterator;
static struct program *db_program;
/* Threads: dbf is only read or changed with gdbm_lock held. The
 * functions below read it once, after taking the lock, and a NULL
 * dbf means that the database has been closed. Since close() also
 * takes gdbm_lock, a database can't be closed while it is in use. */
struct gdbm_glue
{
  GDBM_FILE dbf;
  struct pike_string *iter;
  /* Only used by Iterator: the DB object being iterated over. An
   * Iterator has no dbf of its own, it uses the one of its DB. */
  struct object *db;
};

#define THIS ((struct gdbm_glue *)(Pike_fp->current_storage))

static void do_free(void)
{
  struct gdbm_glue *this = THIS;

  THREADS_ALLOW();
  mt_lock(& gdbm_lock);
  if (this->dbf) {
    gdbm_close(this->dbf);
    this->dbf = NULL;
  }
  mt_unlock(& gdbm_lock);
  THREADS_DISALLOW();

  if(this->iter)
  {
    free_string(this->iter);
    this->iter=0;
  }
}

/* The gdbm_glue that holds the dbf to use: the current DB, or for an
 * Iterator, the DB it iterates over. */
static struct gdbm_glue *db_glue(void)
{
  struct gdbm_glue *this = THIS;
  if (!this->db) return this;
  if (!this->db->prog) Pike_error("GDBM database not open.\n");
  return get_storage(this->db, db_program);
}

/* Compat with old gdbm. */
#ifndef GDBM_SYNC
#define GDBM_SYNC 0
#endif
#ifndef GDBM_NOLOCK
#define GDBM_NOLOCK 0
#endif

static int fixmods(struct pike_string *s, INT32 args)
{
  const char *mods = s->str;
  int mode = 0;
  int flags = GDBM_NOLOCK;
  if (s->size_shift || string_has_null(s))
    SIMPLE_ARG_TYPE_ERROR("create", 2, "string(8bit)");
  while(1)
  {
    switch(*(mods++))
    {
    case 0:
      switch(mode) {
      default:
      case 0x0:
        Pike_error("No mode given for Gdbm.DB().\n");
      case 0x1: /* r */
        return GDBM_READER | flags;
      case 0x3: /* rw */
        return GDBM_WRITER | flags;
      case 0x7: /* rwc */
        return GDBM_WRCREAT | flags;
      case 0xf: /* rwct */
        return GDBM_NEWDB | flags;
      }

      /* The modes are nested bit masks, so the strongest mode
       * given wins regardless of the order of the letters. */
    case 'r': case 'R': mode |= 0x1; break;
    case 'w': case 'W': mode |= 0x3; break;
    case 'c': case 'C': mode |= 0x7; break;
    case 't': case 'T': mode |= 0xf; break;

      /*
       * Flags from this point on.
       */
    case 'f': case 'F': flags |= GDBM_FAST; break;

      /*
       * NOTE: The following are new in Pike 7.7.
       */

    case 's': case 'S': flags |= GDBM_SYNC; break;
      /* NOTE: This flag is inverted! */
    case 'l': case 'L': flags &= ~GDBM_NOLOCK; break;

    default:
      Pike_error("Bad mode flag '%c' in Gdbm.DB().\n", mods[-1]);
    }
  }
}

/* Gdbm keys and values are byte strings. */
static void string_to_datum(datum *d, struct pike_string *s,
                            const char *func, int arg, INT32 args)
{
  if (s->size_shift)
    SIMPLE_ARG_TYPE_ERROR(func, arg, "string(8bit)");
  d->dptr = s->str;
  d->dsize = s->len;
}

/* No fatal error callback is passed to gdbm_open(). It would be
 * called from inside gdbm, without the interpreter lock and with
 * gdbm_lock held, so it can neither throw a Pike error nor return to
 * Pike in any other way. Since gdbm 1.13 a fatal error instead marks
 * the database as needing recovery, and the failing call and all
 * later calls on it return an error. Older versions of gdbm print the
 * error and exit, as they always did after calling the callback. */

/* Lookups return a NULL datum both when the key is missing and on
 * errors. Must be called with gdbm_lock held, right after the call. */
static int lookup_error(datum ret)
{
  int err;
  if (ret.dptr) return GDBM_NO_ERROR;
  err = gdbm_errno;
  if (err == GDBM_ITEM_NOT_FOUND) return GDBM_NO_ERROR;
  return err;
}

static void throw_gdbm_error(const char *what, int err)
{
  Pike_error("%s: %d: %s.\n", what, err, gdbm_strerror(err));
}

/*! @module Gdbm
 *!
 *! This module provides an interface to the GNU dbm database.
 *!
 *! The basic use of GDBM is to store key/data pairs in a data
 *! file. Each key must be unique and each key is paired with only one
 *! data item.
 *!
 *! The library provides primitives for storing key/data pairs,
 *! searching and retrieving the data by its key and deleting a key
 *! along with its data. It also supports sequential iteration over all
 *! key/data pairs in a database.
 *!
 *! The @[DB] class also overloads enough operators to make it behave
 *! a lot like a @tt{mapping(string(8bit):string(8bit))@}, you can index it,
 *! assign indices and loop over it using foreach.
 *!
 *! Keys and data are byte strings. Wide strings are rejected with an
 *! error.
 *!
 *! If gdbm runs into a fatal error, such as an I/O error or a
 *! corrupt database file, the failing call throws an error. Later
 *! calls on the same @[DB] object also fail, and the database has to
 *! be reopened. With versions of gdbm older than 1.13, gdbm instead
 *! prints the error and terminates the process.
 *!
 */

/*! @class DB
 */

/*! @decl protected void create(string(8bit) file, void|string(8bit) mode)
 *!
 *! Opens @[file] as a gdbm database. If this fails for some reason, an
 *! error is thrown.
 *!
 *! @param mode
 *!   Specifies how to open the database, using one or more of the
 *!   following letters. Upper case letters are also accepted.
 *!
 *! @string
 *!   @value "r"
 *!     Open the database for reading only.
 *!   @value "w"
 *!     Open the database for reading and writing.
 *!   @value "c"
 *!     Open the database for reading and writing, and create it if it
 *!     does not exist.
 *!   @value "t"
 *!     Open the database for reading and writing, and create it or
 *!     truncate it if it already exists.
 *!   @value "f"
 *!     Fast mode. Obsolete, since gdbm 1.8 writes are always cached
 *!     unless @expr{"s"@} is given.
 *!   @value "s"
 *!     Synchronous mode. Every change is written to disk before the
 *!     call returns.
 *!   @value "l"
 *!     Lock the database file. Without this flag gdbm does no file
 *!     locking, and it is up to the program to make sure that a
 *!     writer doesn't access the database at the same time as any
 *!     other reader or writer.
 *! @endstring
 *!
 *!   At least one of @expr{"r"@}, @expr{"w"@}, @expr{"c"@} and
 *!   @expr{"t"@} must be given. If more than one is given, the one
 *!   that grants the most access is used, regardless of order.
 *!
 *!   The default mode is @expr{"rwc"@}.
 *!
 *! Unless @expr{"s"@} is given, changes can be cached in memory and
 *! the database can be left in an unusable state if Pike is
 *! terminated abnormally. Use @[sync()] to write the cached changes
 *! to disk.
 *!
 *! @note
 *!  The gdbm manual states that it is important that the database is
 *!  closed properly. Unfortunately this will not be the case if Pike
 *!  calls exit() or returns from main(). You should therefore make sure
 *!  you call close or destruct your gdbm objects when exiting your
 *!  program.
 *!
 *!  @[atexit] might be useful.
 *!
 *!  This is very important if the database is used with the 'l' flag.
 */

static void gdbmmod_create(INT32 args)
{
  struct gdbm_glue *this=THIS;
  do_free();
  if(!args)
    Pike_error("Need at least one argument to Gdbm.DB, the filename\n");
  if(args)
  {
    GDBM_FILE tmp;
    struct pike_string *tmp2;
    int rwmode = GDBM_WRCREAT|GDBM_NOLOCK;
    int err = GDBM_NO_ERROR;

    if(TYPEOF(sp[-args]) != T_STRING || sp[-args].u.string->size_shift ||
       string_has_null(sp[-args].u.string))
      SIMPLE_ARG_TYPE_ERROR("create", 1, "string(8bit)");

    if(args>1 && !IS_UNDEFINED(sp+1-args))
    {
      if(TYPEOF(sp[1-args]) != T_STRING)
        SIMPLE_ARG_TYPE_ERROR("create", 2, "void|string(8bit)");

      rwmode=fixmods(sp[1-args].u.string, args);
    }

    if (this->dbf) {
      do_free();
    }

    tmp2=sp[-args].u.string;

    THREADS_ALLOW();
    mt_lock(& gdbm_lock);
    tmp=gdbm_open(tmp2->str, 512, rwmode, 00666, NULL);
    if (!tmp) err = gdbm_errno;
    mt_unlock(& gdbm_lock);
    THREADS_DISALLOW();

    if(!Pike_fp->current_object->prog)
    {
      if(tmp) gdbm_close(tmp);
      Pike_error("Object destructed in gdbm->create()\n");
    }
    this->dbf=tmp;

    if(!this->dbf)
      throw_gdbm_error("Failed to open GDBM database", err);
  }
}

#define DATUM_TO_STRING(dat) make_shared_binary_string(dat.dptr, dat.dsize)

/*! @decl string(8bit)|zero fetch(string(8bit) key)
 *! @decl string(8bit)|zero `[](string(8bit) key)
 *!
 *! Return the data associated with the key @[key] in the database.
 *! If there was no such key in the database, @expr{UNDEFINED@} is
 *! returned. An error is thrown if the database can't be read.
 */
static void gdbmmod_fetch(INT32 args)
{
  struct gdbm_glue *g = db_glue();
  GDBM_FILE dbf;
  datum key;
  datum ret = { NULL, 0 };
  int err = GDBM_NO_ERROR;

  if(!args)
    Pike_error("Too few arguments to gdbm->fetch()\n");

  if(TYPEOF(sp[-args]) != T_STRING)
    Pike_error("Bad argument 1 to gdbm->fetch()\n");

  string_to_datum(&key, sp[-args].u.string, "fetch", 1, args);

  THREADS_ALLOW();
  mt_lock(& gdbm_lock);
  if ((dbf = g->dbf)) {
    gdbm_errno = GDBM_NO_ERROR;
    ret=gdbm_fetch(dbf, key);
    err = lookup_error(ret);
  }
  mt_unlock(& gdbm_lock);
  THREADS_DISALLOW();

  if (!dbf)
    Pike_error("GDBM database not open.\n");
  if (err != GDBM_NO_ERROR)
    throw_gdbm_error("Failed to fetch from GDBM database", err);

  pop_n_elems(args);
  if(ret.dptr)
  {
    push_string(DATUM_TO_STRING(ret));
    free(ret.dptr);
  }else{
    push_undefined();
  }
}

/*! @decl int(0..1) delete(string(8bit) key)
 *!
 *! Remove a key from the database. Returns 1 if successful,
 *! otherwise 0, e.g. when the item is not present or the
 *! database is read only.
 */
static void gdbmmod_delete(INT32 args)
{
  struct gdbm_glue *g = db_glue();
  GDBM_FILE dbf;
  datum key;
  int ret = -1;
  if(!args)
    Pike_error("Too few arguments to gdbm->delete()\n");

  if(TYPEOF(sp[-args]) != T_STRING)
    Pike_error("Bad argument 1 to gdbm->delete()\n");

  string_to_datum(&key, sp[-args].u.string, "delete", 1, args);

  THREADS_ALLOW();
  mt_lock(& gdbm_lock);
  if ((dbf = g->dbf))
    ret=gdbm_delete(dbf, key);
  mt_unlock(& gdbm_lock);
  THREADS_DISALLOW();

  if (!dbf)
    Pike_error("GDBM database not open.\n");

  pop_n_elems(args);
  push_int( ret==0 );
}

/*! @decl string(8bit)|zero _m_delete( string(8bit) key )
 *!
 *! Provides overloading of the @[m_delete] function.
 *!
 *! Will return the value the key had before it was removed, if any.
 *! If the key isn't a string or isn't present, @expr{UNDEFINED@} is
 *! returned.
 *!
 *! If the key exists but deletion fails (usually due to a read only
 *! database) this function will throw an error.
 */
static void gdbmmod_m_delete(INT32 args)
{
  struct gdbm_glue *g = db_glue();
  GDBM_FILE dbf;
  datum key;
  datum ret = { NULL, 0 };
  int failed = 0, err = GDBM_NO_ERROR;

  if(args < 1 || TYPEOF(sp[-args]) != T_STRING)
  {
    pop_n_elems(args);
    push_undefined();
    return;
  }

  string_to_datum(&key, sp[-args].u.string, "_m_delete", 1, args);

  THREADS_ALLOW();
  mt_lock(& gdbm_lock);
  if ((dbf = g->dbf)) {
    gdbm_errno = GDBM_NO_ERROR;
    ret=gdbm_fetch(dbf, key);
    err = lookup_error(ret);
    if( ret.dptr && gdbm_delete(dbf, key) )
      failed = 1;
  }
  mt_unlock(& gdbm_lock);
  THREADS_DISALLOW();

  if (!dbf)
    Pike_error("GDBM database not open.\n");

  if (err != GDBM_NO_ERROR)
    throw_gdbm_error("Failed to fetch from GDBM database", err);

  if (failed) {
    free(ret.dptr);
    Pike_error("Failed to delete key from database.\n");
  }

  pop_n_elems(args);
  if(ret.dptr)
  {
    push_string(DATUM_TO_STRING(ret));
    free(ret.dptr);
  }else{
    push_undefined();
  }
}

/*! @decl string(8bit)|zero firstkey()
 *!
 *! Return the first key in the database, this can be any key in the
 *! database. If the database is empty, @expr{UNDEFINED@} is returned.
 *!
 *! Used together with @[nextkey] the database can be iterated.
 *!
 *! @note
 *! The database can also be used as the first argument to
 *! @[foreach], see @[Iterator].
 *!
 *! Adding or removing keys will change the iteration order,
 *! this can cause keys to be skipped while iterating.
 *!
 *!
 *! @example
 *! @code
 *!  // Write the contents of the database
 *!  for(string k=db->firstkey(); k; k=db->nextkey(k))
 *!    write(k+":"+db->fetch(k)+"\n");
 *! @endcode
 *!
 *! Or, using foreach
 *! @code
 *!  // Write the contents of the database
 *!  foreach( db; string key; string value )
 *!    write(key+":"+value+"\n");
 *! @endcode
 */

static void gdbmmod_firstkey(INT32 args)
{
  struct gdbm_glue *g = db_glue();
  GDBM_FILE dbf;
  datum ret = { NULL, 0 };
  int err = GDBM_NO_ERROR;
  pop_n_elems(args);

  THREADS_ALLOW();
  mt_lock(& gdbm_lock);
  if ((dbf = g->dbf)) {
    gdbm_errno = GDBM_NO_ERROR;
    ret=gdbm_firstkey(dbf);
    err = lookup_error(ret);
  }
  mt_unlock(& gdbm_lock);
  THREADS_DISALLOW();

  if (!dbf)
    Pike_error("GDBM database not open.\n");

  if (err != GDBM_NO_ERROR)
    throw_gdbm_error("Failed to get the first key from GDBM database", err);

  if(ret.dptr)
  {
    push_string(DATUM_TO_STRING(ret));
    free(ret.dptr);
  } else {
    push_undefined();
  }
}

/*! @decl string(8bit)|zero nextkey(string(8bit) key)
 *!
 *! This returns the key in the database that follows the key @[key].
 *! This is of course used to iterate over all keys in the database.
 *! When there are no more keys, @expr{UNDEFINED@} is returned.
 *!
 *! @note
 *! Changing (adding or removing keys) the database while iterating
 *! can cause keys to be skipped.
 *!
 *! The database can also be used as the first argument to
 *! @[foreach], see @[Iterator].
 *!
 *! @example
 *! @code
 *!  // Write the contents of the database
 *!  for(string k=db->firstkey(); k; k=db->nextkey(k))
 *!    write(k+":"+db->fetch(k)+"\n");
 *! @endcode
 *!
 *! Or, using foreach
 *! @code
 *!  // Write the contents of the database
 *!  foreach( db; string key; string value )
 *!    write(key+":"+value+"\n");
 *! @endcode
 *!
 */

static void gdbmmod_nextkey(INT32 args)
{
  struct gdbm_glue *g = db_glue();
  GDBM_FILE dbf;
  datum key;
  datum ret = { NULL, 0 };
  int err = GDBM_NO_ERROR;
  if(!args)
    Pike_error("Too few arguments to gdbm->nextkey()\n");

  if(TYPEOF(sp[-args]) != T_STRING)
    Pike_error("Bad argument 1 to gdbm->nextkey()\n");

  string_to_datum(&key, sp[-args].u.string, "nextkey", 1, args);

  THREADS_ALLOW();
  mt_lock(& gdbm_lock);
  if ((dbf = g->dbf)) {
    gdbm_errno = GDBM_NO_ERROR;
    ret=gdbm_nextkey(dbf, key);
    err = lookup_error(ret);
  }
  mt_unlock(& gdbm_lock);
  THREADS_DISALLOW();

  if (!dbf)
    Pike_error("GDBM database not open.\n");

  if (err != GDBM_NO_ERROR)
    throw_gdbm_error("Failed to get the next key from GDBM database", err);

  pop_n_elems(args);
  if(ret.dptr)
  {
    push_string(DATUM_TO_STRING(ret));
    free(ret.dptr);
  } else {
    push_undefined();
  }
}

/*! @decl string(8bit) `[]= (string(8bit) key, string(8bit) data)
 *!
 *! Associate the contents of @[data] with the key @[key]. If the key
 *! already exists in the database the data for that key will be replaced.
 *! If it does not exist it will be added. An error will be generated if
 *! the database was not open for writing, or if the write fails.
 *!
 *! @example
 *!   db[key] = data;
 *!
 *! @returns
 *!   Returns @[data] on success.
 *!
 *! @seealso
 *!   @[store()]
 */

/*! @decl int store(string(8bit) key, string(8bit) data, int(0..1)|void insert)
 *!
 *! Associate the contents of @[data] with the key @[key]. If the key
 *! already exists in the database the data for that key will be replaced,
 *! unless @[insert] is set.
 *! If it does not exist it will be added. An error will be generated if
 *! the database was not open for writing, or if the write fails.
 *!
 *! @param insert
 *!   If set, an error is thrown if @[key] already exists in the
 *!   database, and the existing data is kept.
 *!
 *! @example
 *!   db->store(key, data);
 *!
 *! @returns
 *!   Returns @expr{1@} on success.
 *!
 *! @note
 *!   Note that the returned value differs from that of @[`[]=()].
 *!
 *! @seealso
 *!   @[`[]=()]
 */

static void gdbmmod_store(INT32 args)
{
  struct gdbm_glue *g = db_glue();
  GDBM_FILE dbf;
  datum key,data;
  int method = GDBM_REPLACE;
  int ret = 0, err = 0;
  if(args<2)
    Pike_error("Too few arguments to gdbm->store()\n");

  if(TYPEOF(sp[-args]) != T_STRING)
    Pike_error("Bad argument 1 to gdbm->store()\n");

  if(TYPEOF(sp[1-args]) != T_STRING)
    Pike_error("Bad argument 2 to gdbm->store()\n");

  if (args > 2) {
    if (TYPEOF(sp[2-args]) != T_INT) {
      Pike_error("Bad argument 3 to gdbm->store()\n");
    }
    if (sp[2-args].u.integer) {
      method = GDBM_INSERT;
    }
  }

  string_to_datum(&key, sp[-args].u.string, "store", 1, args);
  string_to_datum(&data, sp[1-args].u.string, "store", 2, args);

  THREADS_ALLOW();
  mt_lock(& gdbm_lock);
  if ((dbf = g->dbf)) {
    ret=gdbm_store(dbf, key, data, method);
    if (ret == -1) err = gdbm_errno;
  }
  mt_unlock(& gdbm_lock);
  THREADS_DISALLOW();

  if (!dbf)
    Pike_error("GDBM database not open.\n");

  if(ret == -1) {
    throw_gdbm_error("Failed to store in GDBM database", err);
  } else if (ret == 1) {
    Pike_error("Duplicate key.\n");
  }
  ref_push_string(sp[1-args].u.string);
  stack_pop_n_elems_keep_top(args);
}

/* `[]= also gets the indexing context and access type, while store()
 * takes its third argument for the insert flag. */
static void gdbmmod_index_assign(INT32 args)
{
  if (args > 2) {
    pop_n_elems(args - 2);
    args = 2;
  }
  gdbmmod_store(args);
}

/* Compat */
static void gdbmmod_store_compat(INT32 args)
{
  gdbmmod_store(args);
  pop_stack();
  push_int(1);
}

/*! @decl int(-1..0) reorganize()
 *!
 *! Deletions and insertions into the database can cause fragmentation
 *! which will make the database bigger. This routine reorganizes the
 *! contents to get rid of fragmentation. Note however that this function
 *! can take a LOT of time to run if the database is big.
 *!
 *! @returns
 *!   Returns @expr{0@} on success and @expr{-1@} on failure, e.g.
 *!   when the database is open for reading only.
 */

static void gdbmmod_reorganize(INT32 args)
{
  struct gdbm_glue *g = db_glue();
  GDBM_FILE dbf;
  int ret = -1;
  pop_n_elems(args);

  THREADS_ALLOW();
  mt_lock(& gdbm_lock);
  if ((dbf = g->dbf))
    ret=gdbm_reorganize(dbf);
  mt_unlock(& gdbm_lock);
  THREADS_DISALLOW();

  if (!dbf)
    Pike_error("GDBM database not open.\n");
  push_int(ret);
}

/*! @decl void sync()
 *!
 *! Unless the database was opened with the @expr{"s"@} flag, writes
 *! to the database can be cached in memory for a long time. Calling
 *! sync will write all such caches to disk and not return until
 *! everything is stored on the disk.
 */

static void gdbmmod_sync(INT32 args)
{
  struct gdbm_glue *g = db_glue();
  GDBM_FILE dbf;
  pop_n_elems(args);

  THREADS_ALLOW();
  mt_lock(& gdbm_lock);
  if ((dbf = g->dbf))
    gdbm_sync(dbf);
  mt_unlock(& gdbm_lock);
  THREADS_DISALLOW();

  if (!dbf)
    Pike_error("GDBM database not open.\n");
}


static void gdbmmod_iter_first(INT32 args)
{
  struct gdbm_glue *this=THIS;
  pop_n_elems(args);
  if (this->iter) {
    free_string(this->iter);
  }
  this->iter = NULL;
}

static void gdbmmod_iter_next(INT32 UNUSED(args))
{
  struct gdbm_glue *this=THIS;

  if(!this->iter) {
    gdbmmod_firstkey(0);
  } else {
    push_string( this->iter );
    this->iter = NULL;
    gdbmmod_nextkey(1);
  }

  if( TYPEOF(Pike_sp[-1]) == PIKE_T_STRING ) {
    this->iter = Pike_sp[-1].u.string;
    add_ref(this->iter);
    return;
  }
  pop_stack();
  push_undefined();
}

static void gdbmmod_iter_index(INT32 UNUSED(args))
{
  struct gdbm_glue *this=THIS;
  if( this->iter )
    ref_push_string( this->iter );
  else
    push_undefined();
}

static void gdbmmod_iter_value(INT32 UNUSED(args))
{
  struct gdbm_glue *this=THIS;
  if( this->iter )
  {
    ref_push_string( this->iter );
    gdbmmod_fetch(1);
  }
  else
    push_undefined();
}

/*! @decl array(string(8bit)) _indices()
 *!
 *! Provides overloading of @[indices].
 *!
 *! @note
 *! Mainly useful when debugging, the returned list might not fit in
 *! memory for large databases.
 */
static void gdbmmod_indices(INT32 UNUSED(args))
{
  struct gdbm_glue *this=THIS;
  /* Each key that gdbmmod_iter_next() finds is added to the array. */
  gdbmmod_iter_first(0);
  BEGIN_AGGREGATE_ARRAY(100) {
  while (1) {
    gdbmmod_iter_next(0);
    if (!this->iter) {
      pop_stack();
      break;
    }
    DO_AGGREGATE_ARRAY(120);
  }
  } END_AGGREGATE_ARRAY;
}

/*! @decl array(string(8bit)) _values()
 *!
 *! Provides overloading of @[values].
 *!
 *! @note
 *! Mainly useful when debugging, the returned list might not fit in
 *! memory for large databases.
 */
static void gdbmmod_values(INT32 UNUSED(args))
{
  struct gdbm_glue *this=THIS;
  gdbmmod_iter_first(0);
  BEGIN_AGGREGATE_ARRAY(100) {
  while (1) {
    gdbmmod_iter_next(0);
    if (!this->iter) {
      pop_stack();
      break;
    }
    gdbmmod_fetch(1);
    DO_AGGREGATE_ARRAY(120);
  }
  } END_AGGREGATE_ARRAY;
}

static void gdbmmod_get_iterator(INT32 args)
{
  struct object *o;
  struct gdbm_glue *it;
  pop_n_elems(args);
  o = clone_object( iterator, 0 );
  it = (struct gdbm_glue *)o->storage;
  it->iter = NULL;
  add_ref(it->db = Pike_fp->current_object);
  push_object(o);
}


/*! @decl void close()
 *!
 *! Closes the database. The object is no longer usable after this function has been called.
 *!
 *! This is also done automatically when the object is destructed for
 *! any reason (running out of references or explicit destruct, as an
 *! example)
 */

static void gdbmmod_close(INT32 UNUSED(args))
{
  do_free();
}

static void exit_gdbm_glue(struct object *UNUSED(o))
{
  do_free();
}

static void exit_gdbm_iterator(struct object *UNUSED(o))
{
  if( THIS->iter )
    free_string( THIS->iter );
  THIS->iter = NULL;
  if( THIS->db )
    free_object( THIS->db );
  THIS->db = NULL;
}

static void gc_check_gdbm_iterator(struct object *UNUSED(o))
{
  if( THIS->db )
    debug_gc_check( THIS->db, " as the DB of a Gdbm.Iterator" );
}

static void gc_recurse_gdbm_iterator(struct object *UNUSED(o))
{
  if( THIS->db )
    gc_recurse_object( THIS->db );
}

/*! @endclass
 */

/*! @class Iterator
 *!
 *! Object keeping track of an iteration over a @[DB]. The index is
 *! the key and the value is the data stored for it.
 *!
 *! The iterator keeps a reference to its @[DB]. If the database is
 *! closed during the iteration, an error is thrown.
 *!
 *! @note
 *! Can not be usefully constructed manually, instead use the database
 *! as the first argument to @[foreach] or @[predef::get_iterator].
 *!
 */

/*! @decl void first()
 *!
 *! Restart the iteration from the first key.
 */

 /*! @endclass
 */

/*! @endmodule
 */

#endif /* defined(HAVE_GDBM_H) && defined(HAVE_LIBGDBM) */

PIKE_MODULE_EXIT {
}

PIKE_MODULE_INIT
{
#if defined(HAVE_GDBM_H) && defined(HAVE_LIBGDBM)
  struct program *db;
#if defined(GDBM_VERSION_MAJOR) && defined(GDBM_VERSION_MINOR) && \
    (GDBM_VERSION_MAJOR > 1 || \
     (GDBM_VERSION_MAJOR == 1 && GDBM_VERSION_MINOR >= 15))
  /* GDBM 1.15 introduced validation of on-disk bucket headers. */
  add_integer_constant("__HAVE_BUCKET_VALIDATION__", 1, 0);
#endif
  start_new_program();
  ADD_STORAGE(struct gdbm_glue);

  ADD_FUNCTION("create", gdbmmod_create,
               tFunc(tStr8 tOr(tVoid,tStr8), tVoid), ID_PROTECTED);

  /* function(:void) */
  ADD_FUNCTION("close",gdbmmod_close,tFunc(tNone,tVoid),0);
  /* function(string, string, int(0..1)|void: int) */
  ADD_FUNCTION("store", gdbmmod_store_compat,
               tFunc(tStr8 tStr8 tOr(tInt01, tVoid), tInt), 0);
  /* function(string, string, int(0..1)|void: string) */
  ADD_FUNCTION("`[]=", gdbmmod_index_assign,
               tFunc(tStr8 tSetvar(0, tStr8) tOr(tMix, tVoid) tOr(tInt, tVoid),
                     tVar(0)), 0);
  ADD_FUNCTION("fetch",gdbmmod_fetch,tFunc(tStr8,tOr(tStr8,tZero)),0);
  ADD_FUNCTION("`[]",gdbmmod_fetch,tFunc(tStr8,tOr(tStr8,tZero)),0);
  ADD_FUNCTION("delete",gdbmmod_delete,tFunc(tStr8,tInt01),0);
  ADD_FUNCTION("firstkey",gdbmmod_firstkey,tFunc(tNone,tOr(tStr8,tZero)),0);
  ADD_FUNCTION("nextkey",gdbmmod_nextkey,
               tFunc(tStr8,tOr(tStr8,tZero)),0);
  ADD_FUNCTION("reorganize",gdbmmod_reorganize,tFunc(tNone,tInt),0);
  /* function(:void) */
  ADD_FUNCTION("sync",gdbmmod_sync,tFunc(tNone,tVoid),0);

  /* iterator API.*/
  ADD_FUNCTION("_get_iterator", gdbmmod_get_iterator,tFunc(tNone,tObj),0);

  /* some mapping operator overloading */
  ADD_FUNCTION("_m_delete",gdbmmod_m_delete,tFunc(tMix,tOr(tStr8,tZero)),0);
  ADD_FUNCTION("_values",gdbmmod_values,tFunc(tNone,tArr(tStr8)),0);
  ADD_FUNCTION("_indices",gdbmmod_indices,tFunc(tNone,tArr(tStr8)),0);

  set_exit_callback(exit_gdbm_glue);
  db = end_program();
  add_program_constant( "DB", db, 0 );
  add_program_constant( "gdbm", db, 0 ); /* compat (...-7.8). */
  /* The module keeps db alive through the constants above. */
  db_program = db;
  free_program(db);

  start_new_program();
  ADD_STORAGE(struct gdbm_glue);
  ADD_FUNCTION("first", gdbmmod_iter_first, tFunc(tNone,tVoid), 0);
  ADD_FUNCTION("_iterator_next",  gdbmmod_iter_next,
               tFunc(tNone, tOr(tStr8,tZero)), ID_PROTECTED);
  ADD_FUNCTION("_iterator_index", gdbmmod_iter_index, tFunc(tNone,tStr8),
               ID_PROTECTED);
  ADD_FUNCTION("_iterator_value", gdbmmod_iter_value, tFunc(tNone,tStr8),
               ID_PROTECTED);
  set_exit_callback(exit_gdbm_iterator);
  set_gc_check_callback(gc_check_gdbm_iterator);
  set_gc_recurse_callback(gc_recurse_gdbm_iterator);
  iterator = end_program();
  add_program_constant( "Iterator", iterator, 0 );
  free_program(iterator);
#else
  HIDE_MODULE();
#endif
}
