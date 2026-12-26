/*
|| This file is part of Pike. For copyright information see COPYRIGHT.
|| Pike is distributed under GPL, LGPL and MPL. See the file COPYING
|| for more information.
*/

#include "config.h"
#include "global.h"
#include "pike_threads.h"
#include "stralloc.h"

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
#include "cache.h"
#include "util.h"
#include "pike_embed.h"


struct cache *first_cache; /* Protected by the interpreter lock. */

/* Strings to be freed by the backend. Protected by tofree_mutex. */
static struct pike_string **free_queue;
static size_t numtofree, free_queue_size;
static PIKE_MUTEX_T tofree_mutex;

static PIKE_MUTEX_T cache_entry_lock;
int next_free_ce, num_cache_entries;
struct cache_entry *free_cache_entries[1024];

static void low_free_cache_entry( struct cache_entry *arg )
{
  num_cache_entries--;

  aap_enqueue_string_to_free( arg->data );
  free( arg->url ); /* host is in the same malloced area */

  mt_lock( &cache_entry_lock );
  if( next_free_ce < 1024 )
    free_cache_entries[next_free_ce++] = arg;
  else
    free(arg);
  mt_unlock( &cache_entry_lock );
/*   fprintf(stderr, " %d+%d args\n", num_cache_entries, next_free_ce ); */
}

struct cache_entry *new_cache_entry( )
{
  struct cache_entry *res;
  mt_lock( &cache_entry_lock );
  num_cache_entries++;
  if( next_free_ce )
    res = free_cache_entries[--next_free_ce];
  else
    res = malloc( sizeof( struct cache_entry ) );
  mt_unlock( &cache_entry_lock );
/*   fprintf(stderr, " %d+%d centries\n", num_cache_entries, next_free_ce ); */
  return res;
}

/* Needs the interpreter lock. */
static void free_from_queue(void)
{
  size_t i;
  mt_lock( &tofree_mutex );
  for( i=0; i<numtofree; i++ )
    free_string( free_queue[i] );
  numtofree=0;
  mt_unlock( &tofree_mutex );
}

/* May be called by any thread, with or without the interpreter lock.
 *
 * NB: This must not wait for the interpreter lock, since the backend
 *     has it when it waits for tofree_mutex. */
void aap_enqueue_string_to_free( struct pike_string *s )
{
  mt_lock( &tofree_mutex );
  if( numtofree == free_queue_size )
  {
    free_queue_size = free_queue_size ? free_queue_size*2 : 1024;
    free_queue = xrealloc( free_queue,
                           free_queue_size * sizeof(struct pike_string *) );
  }
  free_queue[ numtofree++ ] = s;
  mt_unlock( &tofree_mutex );
}

static size_t cache_hash(char *s, ptrdiff_t len)
{
  size_t res = len * 9471111;
  while(len--) { res=res<<1 ^ ((res&(~0x7ffffff))>>31); res ^= s[len]; }
  return (res % CACHE_HTABLE_SIZE)/2;
} /*                              ^^ OBS! */

/* The hash table has a reference to each entry in it, and so does each
 * thread that is sending one. An entry that is removed from the table
 * is thus kept until it has been sent. */

/* Needs the cache mutex. */
static void release_cache_entry(struct cache_entry *e)
{
  if(!--e->refs)
    low_free_cache_entry( e );
}

/* Remove an entry from the hash table. Needs the cache mutex. */
void aap_remove_cache_entry(struct cache *c, struct cache_entry *e,
                            struct cache_entry *prev, size_t b)
{
  if(!prev)
    c->htable[ b ] = e->next;
  else
    prev->next = e->next;
  e->next = NULL;

  c->size -= e->data->len;
  c->entries--;
  release_cache_entry( e );
}

/* Release an entry returned by aap_cache_lookup(). */
void aap_free_cache_entry(struct cache *c, struct cache_entry *e)
{
  mt_lock( &c->mutex );
  release_cache_entry( e );
  mt_unlock( &c->mutex );
}

/* Needs the cache mutex. */
static struct cache_entry *find_cache_entry(struct cache *c, size_t h,
                                            char *s, ptrdiff_t len,
                                            char *ho, ptrdiff_t hlen,
                                            struct cache_entry **prev)
{
  struct cache_entry *e;
  *prev = NULL;
  for(e = c->htable[h]; e; e = e->next)
  {
    if(e->url_len == len && e->host_len == hlen
       && !memcmp(e->url,s,len)
       && !memcmp(e->host,ho,hlen))
      return e;
    *prev = e;
  }
  return NULL;
}

/* Insert an entry, and replace any old one. Needs the cache mutex. */
void aap_cache_insert(struct cache_entry *ce, struct cache *c)
{
  struct cache_entry *old, *prev;
  char *t;
  size_t hv = cache_hash(ce->url, ce->url_len) +
    cache_hash(ce->host, ce->host_len);

  /* NB: The old entry can't be reused, since it may be being sent. */
  if((old = find_cache_entry(c, hv, ce->url, ce->url_len,
                             ce->host, ce->host_len, &prev)))
    aap_remove_cache_entry(c, old, prev, hv);

  t = xalloc( ce->url_len + ce->host_len );
  memcpy(t,ce->url,ce->url_len);   ce->url = t;   t+=ce->url_len;
  memcpy(t,ce->host,ce->host_len); ce->host = t;
  ce->next = c->htable[hv];
  ce->refs = 1;
  c->htable[hv] = ce;
  c->size += ce->data->len;
  c->entries++;
}

/* The returned entry must be released with aap_free_cache_entry(). */
struct cache_entry *aap_cache_lookup(char *s, ptrdiff_t len,
                                     char *ho, ptrdiff_t hlen,
                                     struct cache *c)
{
  size_t h = cache_hash(s, len) + cache_hash(ho,hlen);
  struct cache_entry *e, *prev;

  mt_lock(&c->mutex);
  e = find_cache_entry(c, h, s, len, ho, hlen, &prev);
  if(e && e->stale_at < aap_get_time())
  {
    aap_remove_cache_entry(c, e, prev, h);
    c->stale++;
    e = NULL;
  }
  if(e)
  {
    c->hits++;
    /* Move it to the top of the list. */
    if(prev)
    {
      prev->next = e->next;
      e->next = c->htable[h];
      c->htable[h] = e;
    }
    e->refs++;
  }
  else
    c->misses++;
  mt_unlock(&c->mutex);
  return e;
}

/* Needs the interpreter lock. */
void aap_clean_cache(void)
{
  free_from_queue();
}

/* Needs the interpreter lock. */
void aap_exit_cache(void)
{
  free_from_queue();
  /* NB: There may be threads left that add more strings. */
  mt_lock( &tofree_mutex );
  free( free_queue );
  free_queue = NULL;
  numtofree = free_queue_size = 0;
  mt_unlock( &tofree_mutex );
}

void aap_init_cache(void)
{
  mt_init(&tofree_mutex);
  mt_init(&cache_entry_lock);
}
#endif
