/*
|| This file is part of Pike. For copyright information see COPYRIGHT.
|| Pike is distributed under GPL, LGPL and MPL. See the file COPYING
|| for more information.
*/

#include "config.h"
#include "global.h"

#include "machine.h"
#include "module_support.h"
#include "object.h"
#include "stralloc.h"
#include "pike_threads.h"
#include "fdlib.h"
#include "builtin_functions.h"

#ifdef _REENTRANT
#include <errno.h>
#ifdef HAVE_SYS_SOCKET_H
#include <sys/socket.h>
#endif
#ifdef HAVE_NETINET_IN_H
#include <netinet/in.h>
#endif
#ifdef HAVE_ARPA_INET_H
#include <arpa/inet.h>
#endif

#include "pike_netlib.h"
#include "accept_and_parse.h"
#include "log.h"
#include "requestobject.h"
#include "util.h"


#define sp Pike_sp

/* The entries are stored after each other in blocks, since a malloc() for
 * each of them would be slow, especially as they are freed by another
 * thread. */
#define LOG_BLOCK_SIZE  ((size_t)65536 - BLOCK_HEADER)
#define MAX_UNUSED_BLOCKS 16

#define ALIGN_ENTRY(X)  (((X) + 15) & ~(size_t)15)
#define BLOCK_HEADER    ALIGN_ENTRY(sizeof(struct log_block))
#define BLOCK_DATA(B)   (((char *)(B)) + BLOCK_HEADER)
#define ENTRY_RAW(E)    ((char *)((E) + 1))

static void free_blocks(struct log_block *b)
{
  while(b)
  {
    struct log_block *next = b->next;
    free(b);
    b = next;
  }
}

/* Remove all entries and return them. May be called with or without the
 * interpreter lock, since no one waits for that with log_lock locked. */
static struct log_block *take_entries(struct log *l, size_t *entries)
{
  struct log_block *b;
  mt_lock( &l->log_lock );
  b = l->first;
  *entries = l->entries;
  l->first = l->last = NULL;
  l->entries = 0;
  l->size = 0;
  mt_unlock( &l->log_lock );
  return b;
}

/* Keep a block to be reused, or free it. Needs log_lock. */
static void return_block(struct log *l, struct log_block *b)
{
  if(b->size == LOG_BLOCK_SIZE && l->num_unused < MAX_UNUSED_BLOCKS)
  {
    b->next = l->unused;
    l->unused = b;
    l->num_unused++;
  }
  else
    free(b);
}

/* Remove the oldest entries until there is room for a block of the given
 * size, or the log is empty. Needs log_lock. */
static void make_room(struct log *l, size_t size)
{
  while(l->first && l->size + size > l->max_size)
  {
    struct log_block *b = l->first;
    l->first = b->next;
    if(!l->first) l->last = NULL;
    l->size -= BLOCK_HEADER + b->size;
    l->entries -= b->entries;
    l->dropped += b->entries;
    return_block(l, b);
  }
}

/* Keep some of the blocks and free the rest. Needs no locks. */
static void return_blocks(struct log *l, struct log_block *b)
{
  mt_lock( &l->log_lock );
  while(b && l->num_unused < MAX_UNUSED_BLOCKS)
  {
    struct log_block *next = b->next;
    return_block(l, b);
    b = next;
  }
  mt_unlock( &l->log_lock );
  free_blocks(b);
}

/* Free everything in the log. Needs log_lock. */
void aap_empty_log(struct log *l)
{
  free_blocks(l->first);
  free_blocks(l->unused);
  l->first = l->last = l->unused = NULL;
  l->num_unused = 0;
  l->entries = 0;
  l->size = 0;
}

struct program *aap_log_object_program;
struct log *aap_first_log; /* Protected by the interpreter lock. */

static struct object *make_log_object(struct log_entry *le)
{
  struct object *o = clone_object( aap_log_object_program, 0 );
  struct log_object *lo = (struct log_object*)o->storage;
  char *raw = ENTRY_RAW(le);
  lo->time = le->t; /* FIXME: 32-bit truncation on 32-bit platforms. */
  lo->sent_bytes = le->sent_bytes;
  lo->reply = le->reply;
  lo->received_bytes = le->received_bytes;
  lo->raw = make_shared_binary_string(raw, le->raw_len);
  lo->url = make_shared_binary_string(raw + le->url_start, le->url_len);
  lo->method = make_shared_binary_string(raw, le->method_len);
  lo->protocol = le->protocol;
  if(lo->protocol) add_ref(lo->protocol); /* NULL if unknown. */
  {
#ifdef fd_inet_ntop
    char buffer[64];
    if (fd_inet_ntop(SOCKADDR_FAMILY(le->from),
                     SOCKADDR_IN_ADDR(le->from),
                     buffer, sizeof(buffer)))
      lo->from = make_shared_string(buffer);
    else
#endif
      lo->from = make_shared_string( inet_ntoa(*SOCKADDR_IN_ADDR(le->from)) );
  }
  return o;
}

void f_aap_log_as_array(INT32 args)
{
  struct log *l = LTHIS->log;
  struct log_block *blocks, *b;
  struct array *a;
  size_t entries, i = 0;
  pop_n_elems(args);

  if(!l) {
    /* Logging is not enabled. */
    f_aggregate(0);
    return;
  }

  blocks = take_entries(l, &entries);

  /* NB: There may be too many entries for the stack. */
  push_array(a = allocate_array(entries));
  a->type_field = BIT_INT|BIT_OBJECT; /* The gc may run below. */
  for(b = blocks; b; b = b->next)
  {
    size_t pos;
    for(pos = 0; pos < b->used; i++)
    {
      struct log_entry *le = (struct log_entry *)(BLOCK_DATA(b) + pos);
      SET_SVAL(ITEM(a)[i], T_OBJECT, 0, object, make_log_object(le));
      pos += le->size;
    }
  }
  if(entries) a->type_field = BIT_OBJECT;
  return_blocks(l, blocks);
}

static size_t log_entries(struct log *l)
{
  size_t entries;
  if(!l) return 0;
  mt_lock( &l->log_lock );
  entries = l->entries;
  mt_unlock( &l->log_lock );
  return entries;
}

void f_aap_log_exists(INT32 args)
{
  pop_n_elems(args);
  push_int(!!log_entries(LTHIS->log));
}

void f_aap_log_size(INT32 args)
{
  pop_n_elems(args);
  push_int64(log_entries(LTHIS->log));
}

static void format_date(char *buf, size_t len, time_t t)
{
  static const char *month[] = {
    "Jan", "Feb", "Mar", "Apr", "May", "Jun",
    "Jul", "Aug", "Sep", "Oct", "Nov", "Dec",
  };
  struct tm tm;
  memset(&tm, 0, sizeof(tm));
#ifdef HAVE_GMTIME_R
  gmtime_r( &t, &tm );
#else
  {
    /* This will break if two threads run gmtime() at once. */
    struct tm *tm_p = gmtime( &t );
    if (tm_p) tm = *tm_p;
  }
#endif
  snprintf(buf, len, "%02d/%s/%d:%02d:%02d:%02d +0000",
           tm.tm_mday, month[tm.tm_mon], tm.tm_year+1900,
           tm.tm_hour, tm.tm_min, tm.tm_sec);
}

static void format_address(char *buf, size_t len, PIKE_SOCKADDR *from)
{
  unsigned char *ip;
#ifdef fd_inet_ntop
  if(SOCKADDR_FAMILY(*from) != AF_INET) {
    if(!fd_inet_ntop(SOCKADDR_FAMILY(*from), SOCKADDR_IN_ADDR(*from),
                     buf, len))
      snprintf(buf, len, "-");
    return;
  }
#endif /* fd_inet_ntop */
  ip = (unsigned char *)&from->ipv4.sin_addr;
  snprintf(buf, len, "%d.%d.%d.%d", ip[0], ip[1], ip[2], ip[3]);
}

void f_aap_log_dropped(INT32 args)
{
  struct log *l = LTHIS->log;
  UINT64 dropped = 0;
  pop_n_elems(args);
  if(l)
  {
    mt_lock( &l->log_lock );
    dropped = l->dropped;
    mt_unlock( &l->log_lock );
  }
  push_int64(dropped);
}

void f_aap_log_as_commonlog_to_file(INT32 args)
{
  struct log *l = LTHIS->log;
  size_t entries = 0;
  int mfd;
  struct object *f;
  FILE *foo;

  get_all_args(NULL, args, "%o", &f);

  if(!l) {
    /* Logging is not enabled. */
    pop_n_elems(args);
    push_int(0);
    return;
  }

  apply(f, "query_fd", 0);
  mfd = fd_dup(sp[-1].u.integer);
  if(mfd < 1)Pike_error("Bad fileobject to ->log_as_commonlog_to_file\n");
  pop_stack();

  foo = fdopen( mfd, "w" );
  if(!foo) {
    fd_close(mfd);
    Pike_error("Bad fileobject to ->log_as_commonlog_to_file\n");
  }

  THREADS_ALLOW();
  {
    struct log_block *blocks = take_entries(l, &entries), *b;
    /* The date is the same for many entries. */
    char date[64] = "";
    time_t date_time = 0;

    for(b = blocks; b; b = b->next)
    {
      size_t pos;
      for(pos = 0; pos < b->used;)
      {
        struct log_entry *le = (struct log_entry *)(BLOCK_DATA(b) + pos);
        char *raw = ENTRY_RAW(le), *end;
        char from[64];

        /* date format:  03/Feb/1998:23:08:20 +0000  */
        if(!date[0] || le->t != date_time)
        {
          format_date(date, sizeof(date), le->t);
          date_time = le->t;
        }
        format_address(from, sizeof(from), &le->from);

        /* Only the request line: GET [URL] HTTP/1.0 */
        end = memchr(raw, '\r', le->raw_len);

        /* remotehost rfc931 authuser [date] "request" status bytes */
        fprintf(foo, "%s - - [%s] \"%.*s\" %d %"PRINTSIZET"u\n",
                from, date,
                (int)(end ? (size_t)(end - raw) : le->raw_len), raw,
                le->reply, le->sent_bytes);
        pos += le->size;
      }
    }
    return_blocks(l, blocks);
  }
  fclose(foo); /* Also closes mfd. */
  THREADS_DISALLOW();
  pop_n_elems(args);
  push_int64(entries);
}

void aap_log_append(size_t sent, struct args *arg, int reply)
{
  struct log *l = arg->log;
  struct log_block *b;
  struct log_entry *le;
  /* We do not include the body, only the headers et al.. */
  size_t raw_len = arg->res.body_start-4;
  size_t size = ALIGN_ENTRY(sizeof(struct log_entry) + raw_len);
  time_t t = aap_get_time();

  mt_lock( &l->log_lock );
  b = l->last;
  if(!b || b->size - b->used < size)
  {
    size_t block_size = MAXIMUM(size, LOG_BLOCK_SIZE);
    if(l->max_size) make_room(l, BLOCK_HEADER + block_size);
    if(size <= LOG_BLOCK_SIZE && l->unused)
    {
      b = l->unused;
      l->unused = b->next;
      l->num_unused--;
    }
    else
    {
      b = xalloc(BLOCK_HEADER + block_size);
      b->size = block_size;
    }
    b->next = NULL;
    b->used = 0;
    b->entries = 0;
    l->size += BLOCK_HEADER + block_size;
    if(l->last)
      l->last->next = b;
    else
      l->first = b;
    l->last = b;
  }
  le = (struct log_entry *)(BLOCK_DATA(b) + b->used);
  b->used += size;
  b->entries++;
  l->entries++;

  le->size = size;
  le->t = t;
  le->sent_bytes = sent;
  le->received_bytes = arg->res.body_start + arg->res.content_len;
  le->raw_len = raw_len;
  le->url_start = arg->res.url - arg->res.data;
  le->url_len = arg->res.url_len;
  le->method_len = arg->res.method_len;
  le->protocol = arg->res.protocol;
  le->from = arg->from;
  le->reply = reply;
  memcpy(ENTRY_RAW(le), arg->res.data, raw_len);
  mt_unlock( &l->log_lock );
}

#endif
