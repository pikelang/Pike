/*
|| This file is part of Pike. For copyright information see COPYRIGHT.
|| Pike is distributed under GPL, LGPL and MPL. See the file COPYING
|| for more information.
*/

#include "config.h"
#include "global.h"
#include "pike_threads.h"
#include "stralloc.h"
#include "siphash24.h"
#include "interpret.h"
#include "svalue.h"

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

static UINT64 hash_key; /* Constant. */

static size_t cache_hash(char *url, ptrdiff_t url_len,
                         char *host, ptrdiff_t host_len)
{
  UINT64 h = low_hashmem_siphash24( url, url_len, url_len, hash_key );
  h = low_hashmem_siphash24( host, host_len, host_len, h );
  return (size_t)(h % CACHE_HTABLE_SIZE);
}

/* The cache has a reference to each entry in it, and so does each thread
 * that is sending one. An entry that is removed from the cache is thus
 * kept until it has been sent. */

/* Needs the cache mutex. */
static void release_cache_entry(struct cache_entry *e)
{
  if(!--e->refs)
  {
    aap_enqueue_string_to_free( e->data );
    free( e );
  }
}

/* Update the statistics when a reply has been sent, and release the entry
 * it came from, if any, which was returned by aap_cache_lookup(). */
void aap_count_request(struct cache *c, struct cache_entry *e,
                       size_t sent, size_t received)
{
  mt_lock( &c->mutex );
  c->num_requests++;
  c->sent_data += sent;
  c->received_data += received;
  if(e) release_cache_entry( e );
  mt_unlock( &c->mutex );
}

/* Needs the cache mutex. */
static void unlink_entry(struct cache *c, struct cache_entry *e)
{
  if(e->more_recent)
    e->more_recent->less_recent = e->less_recent;
  else
    c->most_recent = e->less_recent;
  if(e->less_recent)
    e->less_recent->more_recent = e->more_recent;
  else
    c->least_recent = e->more_recent;
}

/* Needs the cache mutex. */
static void link_most_recent(struct cache *c, struct cache_entry *e)
{
  e->more_recent = NULL;
  e->less_recent = c->most_recent;
  if(c->most_recent)
    c->most_recent->more_recent = e;
  else
    c->least_recent = e;
  c->most_recent = e;
}

/* Remove an entry from the cache. Needs the cache mutex. */
static void remove_cache_entry(struct cache *c, struct cache_entry *e)
{
  struct cache_entry **p = &c->htable[ e->bucket ];
  while(*p != e) p = &(*p)->next;
  *p = e->next;
  unlink_entry(c, e);

  c->size -= e->data->len;
  c->entries--;
  release_cache_entry( e );
}

/* Remove all entries. Needs the cache mutex. */
void aap_empty_cache(struct cache *c)
{
  while(c->least_recent)
    remove_cache_entry(c, c->least_recent);
}

/* Needs the cache mutex. */
static struct cache_entry *find_cache_entry(struct cache *c, size_t h,
                                            char *s, ptrdiff_t len,
                                            char *ho, ptrdiff_t hlen)
{
  struct cache_entry *e;
  for(e = c->htable[h]; e; e = e->next)
    if(e->url_len == len && e->host_len == hlen
       && !memcmp(e->url,s,len)
       && !memcmp(e->host,ho,hlen))
      return e;
  return NULL;
}

/* Insert an entry, and replace any old one. The least recently used ones
 * are removed if the cache would get too large. Takes over the reference
 * to the data.
 *
 * May be called with the interpreter lock, since no one waits for that with
 * the cache mutex locked. */
void aap_cache_insert(struct cache *c, char *url, ptrdiff_t url_len,
                      char *host, ptrdiff_t host_len,
                      struct pike_string *data, time_t stale_at)
{
  struct cache_entry *old;
  struct cache_entry *e = xalloc(sizeof(struct cache_entry) +
                                 url_len + host_len);
  e->url = (char *)(e + 1);
  e->url_len = url_len;
  memcpy(e->url, url, url_len);
  e->host = e->url + url_len;
  e->host_len = host_len;
  memcpy(e->host, host, host_len);
  e->data = data;
  e->stale_at = stale_at;
  e->bucket = cache_hash(url, url_len, host, host_len);
  e->refs = 1;

  mt_lock(&c->mutex);

  /* NB: The old entry can't be reused, since it may be being sent. */
  if((old = find_cache_entry(c, e->bucket, url, url_len, host, host_len)))
    remove_cache_entry(c, old);

  while(c->least_recent && c->size + data->len > c->max_size)
    remove_cache_entry(c, c->least_recent);

  e->next = c->htable[e->bucket];
  c->htable[e->bucket] = e;
  link_most_recent(c, e);
  c->size += data->len;
  c->entries++;

  mt_unlock(&c->mutex);
}

/* The returned entry must be released with aap_count_request(). */
struct cache_entry *aap_cache_lookup(char *s, ptrdiff_t len,
                                     char *ho, ptrdiff_t hlen,
                                     struct cache *c)
{
  size_t h = cache_hash(s, len, ho, hlen);
  time_t now = aap_get_time();
  struct cache_entry *e;

  mt_lock(&c->mutex);
  e = find_cache_entry(c, h, s, len, ho, hlen);
  if(e && e->stale_at < now)
  {
    remove_cache_entry(c, e);
    c->stale++;
    e = NULL;
  }
  if(e)
  {
    c->hits++;
    if(c->most_recent != e)
    {
      unlink_entry(c, e);
      link_most_recent(c, e);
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
  /* So that a client can't choose urls that end up in the same bucket. */
  push_random_string(sizeof(hash_key));
  memcpy(&hash_key, Pike_sp[-1].u.string->str, sizeof(hash_key));
  pop_stack();
}
#endif
