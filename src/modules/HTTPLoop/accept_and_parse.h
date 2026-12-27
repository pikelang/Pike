/*
|| This file is part of Pike. For copyright information see COPYRIGHT.
|| Pike is distributed under GPL, LGPL and MPL. See the file COPYING
|| for more information.
*/

/* #define AAP_DEBUG 1 */
#define CACHE_HTABLE_SIZE 40951

/* NB: The fds aren't real ones on Windows, so poll() can't be used there. */
#if defined(HAVE_POLL) && !defined(__NT__) && !defined(__WIN32__)
#define HAVE_TIMEOUTS
#endif

struct res
{
  struct pike_string *protocol;

  ptrdiff_t header_start;
  ptrdiff_t method_len;
  ptrdiff_t body_start;

  char *url;
  ptrdiff_t url_len;

  char *host;
  ptrdiff_t host_len;

  int keep_alive;           /* Requested by the client. */
  int pragma;               /* There is a pragma header. */

  char   *content;
  ptrdiff_t content_len;

  char *leftovers;
  ptrdiff_t leftovers_len;

  char *data;
  ptrdiff_t data_len;
  ptrdiff_t data_capacity;
};

/* The url and host are stored directly after the struct. */
struct cache_entry
{
  /* These are protected by the cache mutex. The rest is constant. */
  int refs;
  struct cache_entry *next; /* In the same hash bucket. */
  struct cache_entry *more_recent, *less_recent;  /* All, by last use. */

  struct pike_string *data;
  time_t stale_at;
  size_t bucket;
  char *url;
  ptrdiff_t url_len;
  char *host;
  ptrdiff_t host_len;
};

struct file_ret
{
  int fd;
  off_t size;
  time_t mtime;
};

struct pstring
{
  ptrdiff_t len;
  char *str;
};


#define FS_STATS

struct filesystem
{
  struct pstring base;
#ifdef FS_STATS /* These can be wrong, but should give an indication.. */
  unsigned int lookups;
  unsigned int hits;
  unsigned int notfile;
  unsigned int noperm;
#endif
};

struct cache
{
  PIKE_MUTEX_T mutex;
  struct cache *next;       /* Protected by the interpreter lock. */
  struct cache_entry *most_recent, *least_recent;
  struct cache_entry *htable[CACHE_HTABLE_SIZE];
  UINT64 size, entries, max_size;
  UINT64 hits, misses, stale;
  UINT64 num_requests, sent_data, received_data;
};

/* The state shared between a Loop object, its accept threads and its
 * requests, each of which has a reference to it.
 *
 * It's freed by the backend when the last reference is gone, since that
 * needs a thread that can run pike code. */
struct loop
{
  struct loop *next;        /* Protected by the interpreter lock. */

  /* These are protected by loop_mutex. */
  struct loop *next_dead;
  int refs;
  int acceptors;            /* Number of accept threads. */
  volatile int stopped;     /* May be read without the lock. */
  int fd;                   /* Closed by the last accept thread. */

  /* The rest is constant, or only used with the interpreter lock. */
  int port_fd;              /* The fd in the port object. */
  struct object *port;      /* NULL when stopped by the backend. */
  struct svalue cb;
  struct svalue arg;
  struct program *program;  /* Request program. */
  struct cache *cache;
  struct log *log;
  int timeout;
  ptrdiff_t max_body_size;  /* Zero if there is no limit. */
};

struct args
{
  int fd;
  struct args *next;
  struct res res;
  int timeout;
  ptrdiff_t max_body_size;

  struct loop *loop; /* Counted reference, may be NULL. */
  PIKE_SOCKADDR from;
  struct cache *cache;
  struct filesystem *filesystem;
  struct log *log;
};

/* Followed by the request line and the headers. */
struct log_entry
{
  size_t size;              /* To the next entry in the block. */
  time_t t;
  size_t sent_bytes;
  size_t received_bytes;
  size_t raw_len;
  size_t url_start;         /* The url and method are parts of raw. */
  size_t url_len;
  size_t method_len;
  struct pike_string *protocol;
  PIKE_SOCKADDR from;
  int reply;
};

/* Followed by the entries. */
struct log_block
{
  struct log_block *next;
  size_t used;              /* Not including this struct. */
  size_t size;              /* Ditto. */
  size_t entries;
};

struct log
{
  struct log *next;         /* Protected by the interpreter lock. */

  /* These are protected by log_lock. */
  struct log_block *first, *last;
  struct log_block *unused; /* Kept to be reused. */
  int num_unused;
  size_t entries;
  size_t size;              /* Of the blocks from first to last. */
  UINT64 dropped;           /* Entries removed since it was full. */
  PIKE_MUTEX_T log_lock;

  size_t max_size;          /* Constant. Zero if there is no limit. */
};


struct log_object
{
  INT_TYPE time;
  INT_TYPE reply;
  INT_TYPE sent_bytes;
  INT_TYPE received_bytes;
  struct pike_string *raw;
  struct pike_string *url;
  struct pike_string *method;
  struct pike_string *protocol;
  struct pike_string *from;
};


struct c_request_object
{
  struct args *request;
  struct mapping *done_headers;
  struct mapping *misc_variables;
  int headers_parsed;
};

/* Not including any pipelined requests after it. */
#define REQUEST_SIZE(A) ((A)->res.body_start + (A)->res.content_len)

#define WRITE(X,Y,Z) aap_swrite(X,Y,Z)
#undef THIS
#define THIS ((struct c_request_object *)Pike_fp->current_storage)
#define LTHIS ((struct args *)Pike_fp->current_storage)

void aap_handle_connection(struct args *arg);
void free_args( struct args *arg );
struct args *new_args( void );
