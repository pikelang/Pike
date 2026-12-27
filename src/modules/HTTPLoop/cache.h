/*
|| This file is part of Pike. For copyright information see COPYRIGHT.
|| Pike is distributed under GPL, LGPL and MPL. See the file COPYING
|| for more information.
*/

struct cache_entry *aap_cache_lookup(char *s, ptrdiff_t len,
                                     char *h, ptrdiff_t hlen,
                                     struct cache *c);

void aap_count_request(struct cache *c, struct cache_entry *e,
                       size_t sent, size_t received);

void aap_cache_insert(struct cache *c, char *url, ptrdiff_t url_len,
                      char *host, ptrdiff_t host_len,
                      struct pike_string *data, time_t stale_at);

void aap_empty_cache(struct cache *c);

void aap_clean_cache(void);

void aap_enqueue_string_to_free( struct pike_string *s );

extern struct cache *first_cache;

void aap_init_cache(void);
void aap_exit_cache(void);
