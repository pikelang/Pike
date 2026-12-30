/*
|| This file is part of Pike. For copyright information see COPYRIGHT.
|| Pike is distributed under GPL, LGPL and MPL. See the file COPYING
|| for more information.
*/

/* Hohum. Here we go. This is try number four for a more optimized
 *  Roxen.
 */

#include "config.h"
/* #define AAP_DEBUG */

#ifdef AAP_DEBUG
#define DWERROR(...) fprintf(stderr, __VA_ARGS__)
#else
#define DWERROR(...)
#endif

#define PARSE_FAILED ("HTTP/1.0 500 Internal Server Error\r\nContent-Type: text/html\r\n\r\nRequest parsing failed.\r\n")

#define BODY_TOO_LARGE ("HTTP/1.0 413 Content Too Large\r\nContent-Type: text/html\r\n\r\nThe request body is too large.\r\n")

#define BAD_REQUEST ("HTTP/1.0 400 Bad Request\r\nContent-Type: text/html\r\n\r\nThe request is malformed.\r\n")

#define NOT_IMPLEMENTED ("HTTP/1.0 501 Not Implemented\r\nContent-Type: text/html\r\n\r\nTransfer codings are not supported in requests.\r\n")

/* The default maximum size of the log, in bytes. */
#define DEFAULT_MAX_LOG_SIZE (256*1024*1024)

#include "global.h"
/*! @module HTTPAccept
 *!
 *! High performance webserver optimized for somewhat static content.
 *!
 *! HTTPAccept is a less capable WWW-server than the
 *! @[Protocols.HTTP.Server] server, but for some applications it can be
 *! preferable. It is significantly more optimized, for most uses, and
 *! can handle a very high number of requests per second on even
 *! low end machines.
 *!
 *! @note
 *!   This module is only available if Pike has been compiled with
 *!   thread support.
 */

/*! @decl constant HAVE_BODY_TIMEOUTS = 1
 *!
 *! Defined if the timeout given to @[Loop] is also applied when reading
 *! request bodies.
 */

/*! @class Loop
 *!
 *! A server that accepts connections on a port, and calls a callback
 *! function with an object for each request.
 *!
 *! The server runs until its port is closed, or the @[Loop] object is
 *! destructed. Requests that have been received by then are still
 *! passed on to the callback function, and can be replied to.
 *!
 *! @note
 *!   The server is stopped by the backend, which can take about a second
 *!   after the port has been closed.
 *!
 *! @note
 *!   A reference to the @[Loop] object must be kept, or the server will
 *!   be stopped.
 */

#include "bignum.h"
#include "backend.h"
#include "machine.h"
#include "mapping.h"
#include "module_support.h"
#include "object.h"
#include "operators.h"
#include "pike_macros.h"
#include "fdlib.h"
#include "fd_control.h"
#include "interpret.h"
#include "program.h"
#include "stralloc.h"
#include "svalue.h"
#include "pike_threads.h"
#include "builtin_functions.h"
#include "pike_search.h"

#ifdef _REENTRANT
#include <errno.h>
#ifndef PTRDIFF_MAX
/* Older MSVC headers lack the C99 limit macros. */
#define PTRDIFF_MAX ((ptrdiff_t)(((size_t)-1) >> 1))
#endif
#ifdef HAVE_SYS_SOCKET_H
#include <sys/socket.h>
#endif
#ifdef HAVE_NETINET_IN_H
#include <netinet/in.h>
#endif
#ifdef HAVE_ARPA_INET_H
#include <arpa/inet.h>
#endif

#ifndef HAVE_AND_USE_POLL
#undef HAVE_POLL
#endif /* !HAVE_AND_USE_POLL */

#ifdef HAVE_POLL
#ifdef HAVE_POLL_H
#include <poll.h>
#else /* !HAVE_POLL_H */
#ifdef HAVE_SYS_POLL_H
#include <sys/poll.h>
#else  /* !HAVE_SYS_POLL_H */
/* No <poll.h> or <sys/poll.h> */
#undef HAVE_POLL
#endif /* HAVE_SYS_POLL_H */
#endif /* HAVE_POLL_H */

#ifndef POLLRDBAND
#define POLLRDBAND POLLPRI
#endif

#endif /* HAVE_POLL */

#include "pike_netlib.h"
#include "accept_and_parse.h"
#include "log.h"
#include "cache.h"
#include "requestobject.h"
#include "util.h"
#include "timeout.h"

#endif /* _REENTRANT */


#ifdef _REENTRANT

#define sp Pike_sp

static struct callback *my_callback;
struct program *c_request_program;
struct program *accept_loop_program;


/* Define external global string variables ... */
#define STRING(X,Y) extern struct pike_string *X
#include "static_strings.h"
#undef STRING
/* there.. */

#define MAXLEN (1024*1024*10)
static PIKE_MUTEX_T queue_mutex;
static struct args *request, *last;

static PIKE_MUTEX_T arg_lock;
static int next_free_arg, num_args;
static struct args *free_arg_list[100];

static PIKE_MUTEX_T loop_mutex;
static struct loop *first_loop;  /* Protected by the interpreter lock. */
static struct loop *dead_loops;  /* Protected by loop_mutex. */

static void add_loop_ref(struct loop *loop)
{
  mt_lock(&loop_mutex);
  loop->refs++;
  mt_unlock(&loop_mutex);
}

/* May be called by any thread, with or without the interpreter lock. */
static void release_loop(struct loop *loop)
{
  int dead;
  mt_lock(&loop_mutex);
  if((dead = !--loop->refs))
  {
    loop->next_dead = dead_loops;
    dead_loops = loop;
  }
  mt_unlock(&loop_mutex);
  if(dead) wake_up_backend();
}

/* Tell the accept threads to exit. */
static void stop_loop(struct loop *loop)
{
  mt_lock(&loop_mutex);
  if(!loop->stopped)
  {
    loop->stopped = 1;
    /* Wakes up the threads that are blocked in accept(). On systems
     * where it doesn't, they exit after the next connection instead. */
    if(loop->acceptors) fd_shutdown(loop->fd, fd_shutdown_both);
  }
  mt_unlock(&loop_mutex);
}

/* Free the loops that aren't used by anyone. Needs the interpreter lock. */
static void free_dead_loops(void)
{
  struct loop *loop;
  while(1)
  {
    struct loop **l;
    struct cache **c;

    mt_lock(&loop_mutex);
    if((loop = dead_loops)) dead_loops = loop->next_dead;
    mt_unlock(&loop_mutex);
    if(!loop) return;

    for(l = &first_loop; *l; l = &(*l)->next)
      if(*l == loop)
      {
        *l = loop->next;
        break;
      }

    for(c = &first_cache; *c; c = &(*c)->next)
      if(*c == loop->cache)
      {
        int i;
        *c = loop->cache->next;
        for(i=0; i<CACHE_HTABLE_SIZE; i++)
        {
          struct cache_entry *e = loop->cache->htable[i];
          while(e)
          {
            struct cache_entry *next = e->next;
            free_string(e->data);
            free(e->url);  /* host is in the same malloced area */
            free(e);
            e = next;
          }
        }
        mt_destroy(&loop->cache->mutex);
        free(loop->cache);
        break;
      }

    if(loop->log)
    {
      struct log **g;
      for(g = &aap_first_log; *g; g = &(*g)->next)
        if(*g == loop->log)
        {
          *g = loop->log->next;
          mt_lock(&loop->log->log_lock);
          aap_empty_log(loop->log);
          mt_unlock(&loop->log->log_lock);
          mt_destroy(&loop->log->log_lock);
          free(loop->log);
          break;
        }
    }

    /* These may run pike code, so the loop must be unlinked by now. */
    if(loop->port) free_object(loop->port);
    free_svalue(&loop->cb);
    free_svalue(&loop->arg);
    free_program(loop->program);
    free(loop);
  }
}

/* Returns the fd of a port object, or -1 if it is closed. */
static int get_port_fd(struct object *port)
{
  extern struct program *port_program;
  struct fd_callback_box *box;
  if(!port->prog || !(box = get_storage(port, port_program))) return -1;
  return box->fd; /* The box is first in struct port. */
}

static int port_is_closed(struct loop *loop)
{
  int fd = get_port_fd(loop->port);
  if(fd < 0 || fd != loop->port_fd) return 1;
#ifndef __NT__
  {
    /* The port may have been closed and bound again with the same fd.
     * loop->fd can't be closed here, since the loop isn't stopped,
     * unless the accept threads have given up. */
    PIKE_STAT_T a, b;
    int ret;
    mt_lock(&loop_mutex);
    ret = !loop->acceptors ||
      (!fd_fstat(fd, &a) && !fd_fstat(loop->fd, &b) &&
       (a.st_ino != b.st_ino || a.st_dev != b.st_dev));
    mt_unlock(&loop_mutex);
    return ret;
  }
#else
  return 0;
#endif
}

/* Stop the loops whose ports have been closed. Needs the interpreter
 * lock. Returns true if there are any loops left running. */
static int stop_closed_loops(void)
{
  struct loop *loop;
  int running;
 again:
  running = 0;
  for(loop = first_loop; loop; loop = loop->next)
  {
    if(!loop->port) continue;
    if(loop->stopped || port_is_closed(loop))
    {
      struct object *port = loop->port;
      stop_loop(loop);
      loop->port = NULL;
      free_object(port);
      /* That may have run pike code that changed the list. */
      goto again;
    }
    running = 1;
  }
  return running;
}

void free_args( struct args *arg )
{
  num_args--;

  free( arg->res.data );
  if( arg->fd )       fd_close( arg->fd );
  if( arg->loop )     release_loop( arg->loop );

  mt_lock( &arg_lock );
  if( next_free_arg < 100 )
    free_arg_list[ next_free_arg++ ] = arg;
  else
    free(arg);
  mt_unlock( &arg_lock );
}

struct args *new_args(void)
{
  struct args *res;
  mt_lock( &arg_lock );
  num_args++;
  if( next_free_arg )
    res = free_arg_list[--next_free_arg];
  else
    res = malloc( sizeof( struct args ) );
  mt_unlock( &arg_lock );
  return res;
}


/* This should probably be improved to include the reason for the
 * failure. Currently, all failed requests get the same (hardcoded)
 * error message.
 *
 * It is virtually impossible to call a pike function from here, so that
 * is not an option.
 */
static void failed(struct args *arg)
{
  WRITE(arg->fd, PARSE_FAILED, strlen(PARSE_FAILED));
  DWERROR("AAP: Failed\n");
  free_args( arg );
}

static int parse_content_length(struct args *arg)
{
  struct pstring value;
  ptrdiff_t i = 0, length = 0;

  arg->res.content_len = 0;
  if(!aap_get_header(arg, "content-length", H_STRING, &value)) return 1;

  while(i < value.len && (value.str[i] == ' ' || value.str[i] == '\t')) i++;
  if(i == value.len || value.str[i] < '0' || value.str[i] > '9') return 0;

  do {
    int digit = value.str[i++] - '0';
    if(length > (PTRDIFF_MAX - digit)/10) return 0;
    length = length*10 + digit;
  } while(i < value.len && value.str[i] >= '0' && value.str[i] <= '9');

  while(i < value.len && (value.str[i] == ' ' || value.str[i] == '\t')) i++;
  if(i != value.len || length > PTRDIFF_MAX - arg->res.body_start) return 0;

  arg->res.content_len = length;
  return 1;
}


#if defined(HAVE_TIMEOUTS) && defined(HAVE_POLL)
/* Wait until there is something to read, or the connection is closed.
 * Returns false at the deadline, which is in get_real_time() units. */
static int wait_for_data(int fd, cpu_time_t deadline)
{
  while(1)
  {
    struct pollfd pfd;
    cpu_time_t ms;
    int res;

    /* Round up, to not wake up just before the deadline. */
    ms = (deadline - get_real_time() + CPU_TIME_TICKS/1000 - 1) /
      (CPU_TIME_TICKS/1000);
    if(ms <= 0) return 0;

    pfd.fd = fd;
    pfd.events = POLLIN;
    pfd.revents = 0;
    res = poll(&pfd, 1, (int)MINIMUM(ms, INT_MAX));
    if(res > 0) return 1;
    /* Let the read report any real error. */
    if(res < 0 && errno != EINTR) return 1;
  }
}
#endif /* HAVE_TIMEOUTS && HAVE_POLL */


/* Parse a request. This function is somewhat obscure for performance
 * reasons.
 */
static int parse(struct args *arg)
{
  int s1=0, s2=0, i, status;
  struct cache_entry *ce ;

  if((status = aap_check_head(arg)))
  {
    const char *reply = status == 501 ? NOT_IMPLEMENTED : BAD_REQUEST;
    WRITE(arg->fd, (char *)reply, strlen(reply));
    free_args(arg);
    return 0;
  }

  /* get: URL, Protocol, method, headers*/
  for(i=0;i<arg->res.data_len;i++)
    if(arg->res.data[i] == ' ') {
      if(!s1)
	s1=i;
      else
	s2=i;
    } else if(arg->res.data[i]=='\r')
      break;

  if(!s1)
  {
    failed( arg );
    return 0;
  }

  /* GET http://www.roxen.com/foo.html HTTP/1.1\r
   * 0  ^s1                           ^s2      ^i
   */

  arg->res.protocol = 0; /* Unknown. */
  if(!s2)
    arg->res.protocol = s_http_09;
  else if(!memcmp("HTTP/1.", arg->res.data+s2+1, 7))
  {
    if(arg->res.data[s2+8]=='0')
      arg->res.protocol = s_http_10;
    else if(arg->res.data[s2+8]=='1')
      arg->res.protocol = s_http_11;
  }

  arg->res.method_len = s1;

  if(arg->res.protocol != s_http_09)
    arg->res.header_start = i+2;
  else
    arg->res.header_start = 0;


  /* find content */
  if(!parse_content_length(arg))
  {
    failed(arg);
    return 0;
  }
  if(arg->max_body_size && arg->res.content_len > arg->max_body_size)
  {
    WRITE(arg->fd, BODY_TOO_LARGE, strlen(BODY_TOO_LARGE));
    free_args(arg);
    return 0;
  }
  if((arg->res.data_len - arg->res.body_start) < arg->res.content_len)
  {
    ptrdiff_t nr;
    ptrdiff_t total_len = arg->res.body_start + arg->res.content_len;
    /* A large upload may take a long time. Apply the timeout to each
     * part of the body where poll() is available. TODO: Use a mmaped
     * file for large bodies, taking care with pipelined leftovers. */
    while(arg->res.data_len < total_len)
    {
      if(arg->res.data_len == arg->res.data_capacity)
      {
        ptrdiff_t new_capacity = arg->res.data_capacity;
        if(new_capacity > total_len/2) new_capacity = total_len;
        else new_capacity *= 2;
        arg->res.data = xrealloc(arg->res.data, new_capacity);
        arg->res.data_capacity = new_capacity;
      }
#if defined(HAVE_TIMEOUTS) && defined(HAVE_POLL)
      if(arg->timeout &&
         !wait_for_data(arg->fd, get_real_time() +
                        arg->timeout * (cpu_time_t)CPU_TIME_TICKS))
      {
        DWERROR("AAP: Timeout in the body.\n");
        free_args(arg);
        return 0;
      }
#endif /* HAVE_TIMEOUTS && HAVE_POLL */
      do {
        nr = fd_read(arg->fd, arg->res.data+arg->res.data_len,
                     MINIMUM(total_len-arg->res.data_len,
                             arg->res.data_capacity-arg->res.data_len));
      } while(nr < 0 && errno == EINTR);
      if(nr <= 0)
      {
	failed(arg);
	return 0;
      }
      arg->res.data_len += nr;
    }
  }
  /* ok.. now we should find the leftovers... This is any extra
   * data not belonging to this request that has already been read.
   * Since it is rather hard to unread things in a portable way, we simply
   * store them in the result structure for the next request.
   */

  arg->res.leftovers_len=
    (arg->res.data_len-arg->res.body_start-arg->res.content_len);
  if(arg->res.leftovers_len)
    arg->res.leftovers=
      (arg->res.data+arg->res.body_start+arg->res.content_len);

  arg->res.url = arg->res.data+s1+1;
  arg->res.url_len = (s2?s2:i)-s1-1;

  {
    struct pstring h;
    h.len=0;
    h.str="";
    if(aap_get_header(arg, "host", H_STRING, &h))
    {
      arg->res.host = h.str;
      arg->res.host_len = h.len;
    } else {
      arg->res.host = arg->res.data;
      arg->res.host_len = 0;
    }

    if(arg->cache->max_size && arg->res.data[0]== 'G') /* GET, presumably */
    {
      if(!aap_get_header(arg, "pragma", H_EXISTS, 0))
	if((ce = aap_cache_lookup(arg->res.url, arg->res.url_len,
			      arg->res.host, arg->res.host_len,
			      arg->cache,0, NULL, NULL)) && ce->data)
	{
	  ptrdiff_t len = WRITE(arg->fd, ce->data->str, ce->data->len);
          if(arg->log)
            aap_log_append(len, arg,
                           atoi(ce->data->str+MINIMUM(ce->data->len, 9)));
          aap_count_request(arg->cache, ce, len, REQUEST_SIZE(arg));
	  /* if keepalive... */
          if(!arg->loop->stopped &&
             ((arg->res.protocol==s_http_11)
              ||aap_get_header(arg, "connection", H_EXISTS, 0)))
	  {
	    return -1;
	  }
          DWERROR("Closing connection...\n");
          free_args( arg );
	  return 0;
	}
    }
  }
  return 1;
}

void aap_handle_connection(struct args *arg)
{
  char *buffer, *p, *tmp;
  ptrdiff_t pos, buffer_len;
#ifdef HAVE_TIMEOUTS
  int *timeout = NULL;
#endif
 start:
  pos=0;
  buffer_len=8192;

  if(arg->res.data)
  {
    p = buffer = arg->res.data;
    buffer_len = arg->res.data_capacity;
    arg->res.data=0;
  }
  else
    p = buffer = malloc(8192);

  arg->res.data_capacity = buffer_len;

  if(!buffer)
  {
    perror("AAP: Failed to allocate buffer (leftovers)");
    failed(arg);
    return;
  }

  if(arg->res.leftovers && arg->res.leftovers_len)
  {
    memmove(buffer, arg->res.leftovers, arg->res.leftovers_len);
    pos = arg->res.leftovers_len;
    arg->res.leftovers=0;
    if((tmp = my_memmem("\r\n\r\n", 4, buffer, pos)))
      goto ok;
    p += arg->res.leftovers_len;
  }

#ifdef HAVE_TIMEOUTS
  if( arg->timeout )
    timeout = aap_add_timeout_thr(th_self(), arg->timeout);
  while( !timeout  || !(*timeout) )
#else
  while(1)
#endif /* HAVE_TIMEOUTS */
  {
    ptrdiff_t data_read;
    if(pos >= MAXLEN) break;
    if(pos >= buffer_len)
    {
      buffer_len = MINIMUM(buffer_len*2, MAXLEN);
      buffer = xrealloc(buffer, buffer_len);
      arg->res.data_capacity = buffer_len;
      p = buffer+pos;
    }
    data_read = fd_read(arg->fd, p,
                        MINIMUM(buffer_len-pos, MAXLEN-pos));
    if(data_read <= 0)
    {
      DWERROR("AAP: Read error/eof.\n");
      arg->res.data = buffer;
      free_args( arg );
#ifdef HAVE_TIMEOUTS
      if( timeout )
      {
        aap_remove_timeout_thr( timeout );
        timeout=NULL;
      }
#endif
      return;
    }
    pos += data_read;
    if((tmp = my_memmem("\r\n\r\n", 4, MAXIMUM(p-3, buffer),
			data_read+(p-3>buffer?3:0))))
      goto ok;
    p += data_read;
  }

  arg->res.data = buffer;
  failed( arg );
#ifdef HAVE_TIMEOUTS
  if( timeout )
  {
    aap_remove_timeout_thr( timeout );
    timeout=NULL;
  }
#endif
  return;

 ok:
#ifdef HAVE_TIMEOUTS
  if (timeout)
  {
    aap_remove_timeout_thr( timeout );
    timeout=NULL;
  }
#endif /* HAVE_TIMEOUTS */
  arg->res.body_start = (tmp+4)-buffer;
  arg->res.data = buffer;
  arg->res.data_len = pos;
  switch(parse(arg))
  {
   case 1:
    mt_lock(&queue_mutex);
    if(!request)
    {
      request = last = arg;
      arg->next = 0;
    }
    else
    {
      last->next = arg;
      last = arg;
      arg->next = 0;
    }
    mt_unlock(&queue_mutex);
    wake_up_backend();
    return;

   case -1:
     goto start;

   case 0:
    ;
  }
}

/* Has a reference to the loop. */
static void low_accept_loop(struct loop *loop)
{
  while(1)
  {
    struct args *arg;
    PIKE_SOCKADDR from;
    ACCEPT_SIZE_T len = sizeof(from);
    int fd = fd_accept(loop->fd, (struct sockaddr *)&from, &len);

    if(loop->stopped)
    {
      if(fd != -1) fd_close(fd);
      break;
    }

    if(fd == -1)
    {
      if(errno == EBADF || errno == EINVAL
#ifdef ENOTSOCK
         || errno == ENOTSOCK
#endif
         )
        break; /* The socket can't be used any more. */
      /* Other errors, such as running out of file descriptors, are
       * likely to last a while, so wait a bit before trying again. */
      if(errno != EINTR
#ifdef ECONNABORTED
         && errno != ECONNABORTED
#endif
         )
        sysleep(0.1);
      continue;
    }

    arg = new_args();
    memset(arg, 0, sizeof(struct args));
    arg->fd = fd;
    arg->from = from;
    arg->cache = loop->cache;
    arg->log = loop->log;
    arg->timeout = loop->timeout;
    arg->max_body_size = loop->max_body_size;
    add_loop_ref(loop);
    arg->loop = loop;
    th_farm((void (*)(void *))aap_handle_connection, arg);
  }

  mt_lock(&loop_mutex);
  if(!--loop->acceptors) fd_close(loop->fd);
  mt_unlock(&loop_mutex);
  release_loop(loop);
}


static void finished_p(struct callback *UNUSED(foo), void *UNUSED(b),
                       void *backend)
{
  struct args *arg;

  aap_clean_cache();
  free_dead_loops();

  if(stop_closed_loops() && backend)
  {
    /* Closing a port doesn't wake up the backend, so check regularly. */
    struct timeval tv;
    ACCURATE_GETTIMEOFDAY(&tv);
    tv.tv_sec++;
    backend_lower_timeout(backend, &tv);
  }

  mt_lock(&queue_mutex);
  while((arg = request))
  {
    struct object *o;
    struct c_request_object *obj;

    request = arg->next;

    mt_unlock(&queue_mutex);

    o = clone_object( arg->loop->program, 0 ); /* see requestobject.c */
    obj = (struct c_request_object *)get_storage(o, c_request_program );
    memset(obj, 0, sizeof(struct c_request_object));
    obj->request = arg;
    obj->done_headers   = allocate_mapping( 20 );
    obj->misc_variables = allocate_mapping( 40 );

    f_low_aap_reqo__init( obj );

    /* NB: Keep references on the stack, since arg, and thus its
     *     reference to the loop, may be gone as soon as the callback has
     *     sent a reply. */
    push_svalue(&arg->loop->cb);
    push_object( o );
    push_svalue(&arg->loop->arg);

    f_call_function(3);
    pop_stack();

    mt_lock(&queue_mutex);
  }
  mt_unlock(&queue_mutex);
}

/* The default backend, and thus the callback, is gone before the module
 * at exit. */
static void callback_freed(struct callback *UNUSED(cb), void *UNUSED(arg),
                           void *UNUSED(ignored))
{
  my_callback = NULL;
}

/*! @decl void create( Stdio.Port port, RequestProgram program, @
 *!                    function(RequestProgram, mixed:void) request_handler, @
 *!                    mixed arg, int cache_size, @
 *!                    bool keep_log, int timeout, @
 *!                    int|void max_body_size, int|void max_log_size )
 *!
 *! Create a new @[Loop].
 *!
 *! This will start threads that listen for requests on the port and
 *! parse them. The requests are then passed on to the callback
 *! function, which is called from the backend.
 *!
 *! @param port
 *!   The port to accept connections on. It must already be bound. It
 *!   can't be used for anything else, not even after the server has
 *!   been stopped, except to be closed and bound again.
 *!
 *! @param program
 *!   The class to instantiate for each request. It has to be
 *!   @[RequestProgram], or inherit it.
 *!
 *! @param request_handler
 *!   Function that is called with the request object and @[arg] for
 *!   each request that isn't answered from the cache.
 *!
 *! @param arg
 *!   Passed on as the second argument to @[request_handler].
 *!
 *! @param cache_size
 *!   The maximum size of the cache, in bytes. Zero disables the cache.
 *!
 *! @param keep_log
 *!   Indicates if a log of all requests should be kept.
 *!
 *! @param timeout
 *!   If non-zero, the approximate number of seconds that a client has
 *!   to send the headers of a request before the connection is closed.
 *!   On systems with @tt{poll()@}, the connection is also closed if nothing
 *!   arrives for this long while the body is read. There is no limit to
 *!   the total time for the body.
 *!
 *! @param max_body_size
 *!   The maximum size of the body of a request, in bytes. Larger
 *!   requests get a @tt{413@} reply, and the connection is closed.
 *!   Zero or omitted disables this limit.
 *!
 *! @param max_log_size
 *!   The approximate maximum size of the log, in bytes of memory. The
 *!   oldest entries are removed when it's full, see @[log_dropped()].
 *!   Zero means no limit. The default is 256 MB.
 *!
 *! @note
 *!   @[timeout] is ignored on Windows.
 */
static void f_accept_with_http_parse(INT32 nargs)
{
  INT_TYPE ms, dolog;
  INT_TYPE to, max_body = 0, max_log = DEFAULT_MAX_LOG_SIZE;
  int fd, port_fd, i;
  struct object *port;
  struct svalue *fun, *cb, *program;
  struct program *request_program;
  struct loop *loop;
  struct args *args = LTHIS;
  get_all_args(NULL, nargs, "%o%*%*%*%i%i%i.%i%i", &port, &program,
               &fun, &cb, &ms, &dolog, &to, &max_body, &max_log);
  if(args->loop)
    Pike_error("Already started.\n");
  request_program = program_from_svalue( program );
  if(!request_program)
    Pike_error("Invalid request program\n");
  port_fd = get_port_fd(port);
  if(port_fd < 0)
    Pike_error("The port is not open.\n");
  /* Use a separate fd, since the one in the port object may be closed,
   * and then reused for something else, at any time. */
  fd = fd_dup(port_fd);
  if(fd < 0)
    Pike_error("Failed to duplicate the port.\n");
  set_close_on_exec(fd, 1);

  loop = xcalloc(1, sizeof(struct loop));
  if(dolog)
  {
    struct log *log = xcalloc(1, sizeof(struct log));
    mt_init(&log->log_lock);
    log->max_size = max_log > 0 ? max_log : 0;
    loop->log = log;
    log->next = aap_first_log;
    aap_first_log = log;
  }
  loop->cache = xcalloc(1, sizeof(struct cache));
  mt_init(&loop->cache->mutex);
  loop->cache->max_size = ms;
  loop->cache->next = first_cache;
  first_cache = loop->cache;

  loop->fd = fd;
  loop->port_fd = port_fd;
  add_ref(loop->port = port);
#ifdef HAVE_TIMEOUTS
  loop->timeout = to;
#endif
  loop->max_body_size = max_body > 0 ? max_body : 0;
  assign_svalue_no_free(&loop->cb, fun);
  assign_svalue_no_free(&loop->arg, cb);
  loop->program = request_program;
  add_ref(request_program);
  loop->acceptors = 8;
  loop->refs = 1 + loop->acceptors;
  loop->next = first_loop;
  first_loop = loop;

  args->loop = loop;
  args->cache = loop->cache;
  args->log = loop->log;

  if(!my_callback)
    my_callback = add_backend_callback( finished_p, 0, callback_freed );

  for( i = 0; i<8; i++ )
    th_farm((void (*)(void *))low_accept_loop, (void *)loop);

  /* Let the backend start to check if the port is closed. */
  wake_up_backend();
}

static void exit_accept_loop(struct object *UNUSED(o))
{
  struct loop *loop = LTHIS->loop;
  if(loop)
  {
    LTHIS->loop = NULL;
    stop_loop(loop);
    release_loop(loop);
    wake_up_backend(); /* To release the port. */
  }
}

/*! @decl array(LogEntry) log_as_array()
 *!
 *! Return the current log as an array of @[LogEntry] objects, and
 *! empty the log.
 *!
 *! Returns an empty array if logging isn't enabled.
 */

/*! @decl int log_as_commonlog_to_file(Stdio.Stream fd)
 *!
 *! Write the current log to the specified file in a somewhat common
 *! commonlog format, and empty the log.
 *!
 *! @returns
 *!   Returns the number of log entries written.
 */

/*! @decl bool logp()
 *!
 *! Returns true if there are entries in the log, i.e. always false if
 *! logging isn't enabled.
 */

/*! @decl int log_size()
 *!
 *! Returns the number of entries in the log.
 */

/*! @decl int log_dropped()
 *!
 *! Returns the number of entries that have been removed from the log
 *! since the start because it was full. The log should be emptied more
 *! often, or be allowed to be larger, if this increases.
 */

/*! @decl mapping(string:int) cache_status()
 *!
 *! Returns information about the cache.
 *!
 *! @returns
 *!   @mapping
 *!     @member int "hits"
 *!       The number of hits since start.
 *!     @member int "misses"
 *!       The number of misses since start.
 *!     @member int "stale"
 *!       The number of misses that were stale hits, and not used.
 *!     @member int "size"
 *!       The total current size, in bytes.
 *!     @member int "entries"
 *!       The number of entries in the cache.
 *!     @member int "max_size"
 *!       The maximum size of the cache, in bytes.
 *!     @member int "sent_bytes"
 *!       The number of bytes sent since the last call to
 *!       @[cache_status()].
 *!     @member int "received_bytes"
 *!       The number of bytes received since the last call to
 *!       @[cache_status()].
 *!     @member int "num_request"
 *!       The number of requests answered since the last call to
 *!       @[cache_status()].
 *!   @endmapping
 */
static void f_cache_status(INT32 args)
{
  struct cache *c = LTHIS->cache;
  UINT64 hits = 0, misses = 0, stale = 0, size = 0, entries = 0;
  UINT64 max_size = 0, sent = 0, requests = 0, received = 0;
  pop_n_elems(args);

  /* NB: There is no cache if create() hasn't been called. */
  if(c)
  {
    mt_lock(&c->mutex);
    hits = c->hits;
    misses = c->misses;
    stale = c->stale;
    size = c->size;
    entries = c->entries;
    max_size = c->max_size;
    /* Relative from last call */
    sent = c->sent_data;
    requests = c->num_requests;
    received = c->received_data;
    c->sent_data = c->num_requests = c->received_data = 0;
    mt_unlock(&c->mutex);
  }

  push_static_text("hits");
  push_int64(hits);
  push_static_text("misses");
  push_int64(misses);
  push_static_text("stale");
  push_int64(stale);
  push_static_text("size");
  push_int64(size);
  push_static_text("entries");
  push_int64(entries);
  push_static_text("max_size");
  push_int64(max_size);
  push_static_text("sent_bytes");
  push_int64(sent);
  push_static_text("num_request");
  push_int64(requests);
  push_static_text("received_bytes");
  push_int64(received);
  f_aggregate_mapping( 18 );
}
/*! @endclass
 */

/*! @class LogEntry
 *!
 *! An entry in the log of a @[Loop].
 *!
 *! @seealso
 *!   @[Loop.log_as_array()]
 */

/*! @decl int time
 *!   The time when the reply had been sent, as seconds since the epoch.
 */

/*! @decl int sent_bytes
 *!   The number of bytes sent, including the headers.
 */

/*! @decl int received_bytes
 *!   The size of the request, including the headers.
 */

/*! @decl int reply
 *!   The HTTP status code of the reply.
 */

/*! @decl string raw
 *!   The request line and headers of the request, but not the body.
 */

/*! @decl string url
 *!   The URL as received, see @[RequestProgram.rawurl].
 */

/*! @decl string method
 *!   The method (GET, PUT etc).
 */

/*! @decl string|zero protocol
 *!   The protocol, e.g. @expr{"HTTP/1.1"@}, or @expr{0@} (zero) if it
 *!   was not recognized.
 */

/*! @decl string from
 *!   The IP address of the client.
 */

/*! @endclass
 */

/*! @class RequestProgram
 *!
 *! A request. The class given to @[Loop] must be this class, or inherit
 *! it.
 *!
 *! @note
 *!   Most of the variables are extracted from the request when they are
 *!   first accessed, which is not possible once a reply has been sent.
 */

/*! @decl string prot
 *!   The protocol part of the request. As an example
 *!   @expr{"HTTP/1.1"@}. Not set if the protocol was not recognized.
 */

/*! @decl int time
 *!   The time when the request arrived to the server, as seconds since
 *!   the epoch.
 */

/*! @decl string rawurl
 *!   The raw URL received, the part after the method and before the
 *!   protocol.
 */

/*! @decl string not_query
 *!   The part of the URL before the first @tt{'?'@}, with
 *!   @tt{%@}-encoded characters decoded.
 */

/*! @decl string|zero query
 *!   The part of the URL after the first @tt{'?'@}, not decoded.
 *!   @expr{0@} (zero) if there is no @tt{'?'@} in the URL.
 */

/*! @decl string|zero rest_query
 *!   The decoded parts of @[query] that do not seem to be query
 *!   variables, i.e. that have no @tt{'='@}. All parts but the first
 *!   one in the query include the preceding @tt{'&'@}. @expr{0@} (zero)
 *!   if there is no @tt{'?'@} in the URL.
 */

/*! @decl mapping(string:string) variables
 *!   Parsed query variables. The values of a variable that occurs more
 *!   than once are joined with @expr{"\0"@}.
 */

/*! @decl array(string) client
 *!   The values of the user-agent headers. The array is empty if there
 *!   are none.
 */

/*! @decl array(string)|zero referer
 *!   The values of the referer headers, or @expr{0@} (zero) if there
 *!   are none.
 */

/*! @decl string|zero since
 *!   The value of the if-modified-since header, or @expr{0@} (zero) if
 *!   there is none.
 */

/*! @decl string data
 *!   Any payload that arrived with the request.
 */

/*! @decl mapping(string:array(string)) headers
 *!   All received headers. The header names are in lower case.
 */

/*! @decl multiset(string) pragma
 *!   The values of the pragma headers. Note that a header with several
 *!   comma separated directives is not split.
 */

/*! @decl Stdio.Fd my_fd
 *!   A duplicate of the file descriptor for this request.
 */

/*! @decl string remoteaddr
 *!   The IP address of the client.
 */

/*! @decl string method
 *!   The method (GET, PUT etc).
 */

/*! @decl string raw
 *!   The full request, including any payload. The header names are in
 *!   lower case if any of the headers have been accessed before this
 *!   variable.
 */

/*! @decl string scan_for_query(string url)
 *!   Set @[not_query] and @[query] from @[url] instead of from the URL of
 *!   the request. @[variables] and @[rest_query] will be based on the
 *!   new query.
 *! @returns
 *!   Returns @[url].
 */

/*! @decl void end(string|void ignored, int|void ignored2)
 *!   Does nothing.
 */

/*! @decl void send(string(8bit) data)
 *!   Send @[data] directly to the remote side. This can only be done
 *!   before @[reply()] or @[reply_with_cache()] is called.
 */

/*! @decl void reply( string(8bit) data )
 *! @decl void reply( string(8bit) headers, Stdio.File fd, int len )
 *! @decl void reply( zero ignore, Stdio.File fd, int len )
 *!   Send a reply to the remote side. The data sent must include the
 *!   HTTP status line and headers.
 *!
 *!   In the first case the @[data] will be sent.
 *!   In the second case the @[headers] will be sent, then @[len] bytes from @[fd].
 *!   In the last case @[len] bytes from @[fd] will be sent.
 *!
 *!   If @[len] is @expr{-1@} the rest of the file is sent.
 *!
 *! @note
 *!   Only one reply can be sent for each request.
 */

/*! @decl void reply_with_cache( string(8bit) data, int(1..) stay_time )
 *!   Send @[data] as the reply, and keep it as a cache entry to
 *!   requests to this URL for @[stay_time] seconds. Requests that are
 *!   answered from the cache are not passed on to the request handler.
 *!
 *! @note
 *!   The reply is sent but not cached if the size of @[data] is half
 *!   the size of the cache or more.
 */

/*! @endclass
 */

/*! @decl constant prog = RequestProgram
 *!   Alias for @[RequestProgram].
 */
#endif /* _REENTRANT */


PIKE_MODULE_INIT
{
#ifdef _REENTRANT
  ptrdiff_t offset;
#define STRING(X,Y) X=make_shared_string(Y)
#include "static_strings.h"
#undef STRING

  mt_init(&queue_mutex);
  mt_init(&arg_lock);
  mt_init(&loop_mutex);

  aap_init_cache();

#ifdef HAVE_TIMEOUTS
  aap_init_timeouts();
#endif

#if defined(HAVE_TIMEOUTS) && defined(HAVE_POLL)
  add_integer_constant("HAVE_BODY_TIMEOUTS", 1, 0);
#endif

  start_new_program();
  ADD_STORAGE(struct args);
  ADD_FUNCTION("create", f_accept_with_http_parse,
               tFunc(tObj tPrg(tObj) tFunction tMix tInt tInt tInt
                     tOr(tInt,tVoid) tOr(tInt,tVoid), tVoid), 0);
  ADD_FUNCTION("cache_status", f_cache_status,tFunc(tVoid,tMapping), 0);
  ADD_FUNCTION("log_as_array",f_aap_log_as_array,tFunc(tVoid,tArr(tObj)),0);
  ADD_FUNCTION("log_as_commonlog_to_file", f_aap_log_as_commonlog_to_file,
               tFunc(tObj,tInt), 0);

  ADD_FUNCTION("log_size", f_aap_log_size, tFunc(tVoid,tInt), 0);
  ADD_FUNCTION("log_dropped", f_aap_log_dropped, tFunc(tVoid,tInt), 0);
  ADD_FUNCTION("logp", f_aap_log_exists, tFunc(tVoid,tInt), 0);

  set_exit_callback( exit_accept_loop );
  add_program_constant("Loop", accept_loop_program = end_program(), 0);

  start_new_program();
#define OFFSET(X) (offset + OFFSETOF(log_object,X))
  offset=ADD_STORAGE(struct log_object);
  PIKE_MAP_VARIABLE_SIZED("time", OFFSET(time),
      PIKE_SIZEOF_MEMBER(log_object, time),
      tInt, T_INT, 0);
  PIKE_MAP_VARIABLE_SIZED("sent_bytes", OFFSET(sent_bytes),
      PIKE_SIZEOF_MEMBER(log_object, sent_bytes),
      tInt, T_INT, 0);
  PIKE_MAP_VARIABLE_SIZED("reply", OFFSET(reply),
      PIKE_SIZEOF_MEMBER(log_object, reply),
      tInt, T_INT, 0);
  PIKE_MAP_VARIABLE_SIZED("received_bytes", OFFSET(received_bytes),
      PIKE_SIZEOF_MEMBER(log_object, received_bytes),
      tInt, T_INT, 0);
  PIKE_MAP_VARIABLE_SIZED("raw", OFFSET(raw),
      PIKE_SIZEOF_MEMBER(log_object, raw),
      tStr, T_STRING, 0);
  PIKE_MAP_VARIABLE_SIZED("url", OFFSET(url),
      PIKE_SIZEOF_MEMBER(log_object, url),
      tStr, T_STRING, 0);
  PIKE_MAP_VARIABLE_SIZED("method", OFFSET(method),
      PIKE_SIZEOF_MEMBER(log_object, method),
      tStr, T_STRING, 0);
  PIKE_MAP_VARIABLE_SIZED("protocol", OFFSET(protocol),
      PIKE_SIZEOF_MEMBER(log_object, protocol),
      tStr, T_STRING, 0);
  PIKE_MAP_VARIABLE_SIZED("from", OFFSET(from),
      PIKE_SIZEOF_MEMBER(log_object, from),
      tStr, T_STRING, 0);
  add_program_constant("LogEntry", (aap_log_object_program=end_program()), 0);


  start_new_program();
  ADD_STORAGE(struct c_request_object);
  ADD_FUNCTION("`[]", f_aap_index_op, tFunc(tStr,tMix),0);
  ADD_FUNCTION("`->", f_aap_index_op, tFunc(tStr,tMix),0);

/* ADD_FUNCTION("`->=", f_index_equal_op, "function(string,mixed:mixed)",0); */
/* ADD_FUNCTION("`[]=", f_index_equal_op, "function(string,mixed:mixed)",0); */

  ADD_FUNCTION("scan_for_query", f_aap_scan_for_query,
               tFunc(tStr,tStr), OPT_TRY_OPTIMIZE);

  ADD_FUNCTION("end", f_aap_end,
               tFunc(tOr(tStr,tVoid) tOr(tInt,tVoid),tVoid), 0);
  ADD_FUNCTION("send", f_aap_output, tFunc(tStr,tVoid), 0);
  ADD_FUNCTION("reply", f_aap_reply,
               tFunc(tOr(tStr,tVoid) tOr(tObj,tVoid) tOr(tInt,tVoid),tVoid),0);
  ADD_FUNCTION("reply_with_cache", f_aap_reply_with_cache,
               tFunc(tStr tInt,tVoid), 0);
  set_exit_callback( aap_exit_request_object );
  add_program_constant("prog", (c_request_program = end_program()), 0);
  add_program_constant("RequestProgram", c_request_program, 0 );
#else
  HIDE_MODULE();
#endif /* _REENTRANT */
}

PIKE_MODULE_EXIT
{
#ifdef _REENTRANT
  struct log *log;
  struct loop *loop;
  int i;
  /* This is very dangerous, since the
   * accept threads are still going strong.
   */

  /* Tell the accept threads and the timeout thread to stop before
   * freeing loops and their logs. */
  for(loop = first_loop; loop; loop = loop->next)
    stop_loop(loop);
#ifdef HAVE_TIMEOUTS
  aap_exit_timeouts();
#endif
  free_dead_loops();
  for(i=0; first_loop && i<100; i++)
  {
    sysleep(0.01);
    free_dead_loops();
  }

  /* Lock all the global mutexes. This will freeze the accept threads
   * sooner or later. At least no more requests will be done to the
   * pike level.
   */
  mt_lock( &queue_mutex );
  /* Now, in theory, if all threads are stopped, we can free all the data.
   * BUT: There is no way to know _when_ all threads are stopped, they may
   * be in read() or something similar. Also, the locking of aap_timeout_mutex
   * above disables the timeout, so they might linger in read() indefinately.
   * Thus, we cannot free _all_ structures, only the ones that are always
   * protected by mutexes. Most notably, we must leave the main 'log' and
   * 'cache' structures alive. We can, on the other hand, free all data _in_
   * the cache and log structures.
   */

  /* NB: Not before free_dead_loops(), since that may free logs. */
  log = aap_first_log;
  while(log)
  {
    mt_lock( &log->log_lock ); /* This lock is _not_ unlocked again.. */
    {
      struct log *next = log->next;
      aap_empty_log(log);
      log->next = NULL;
      log = next;
    }
  }

  aap_clean_cache();
  while(first_cache)
  {
    int i;
    struct cache_entry *e, *t;
    struct cache *next;
    mt_lock(&first_cache->mutex);  /* This lock is _not_ unlocked again.. */
    next = first_cache->next;
    for(i=0; i<CACHE_HTABLE_SIZE; i++)
    {
      e = first_cache->htable[i];
      while(e)
      {
	t = e;
	e = e->next;
	t->next = 0;
        free_string(t->data);
	free(t->url);
	free(t);
      }
      first_cache->htable[i]=0;
    }
    first_cache->next = NULL;
    first_cache = next;
  }

  /* This will free all the string constants. It might be dangerous,
   * but should not be so. No thread should enter the pike level code
   * again, since all mutex locks are now locked.
   */
#define STRING(X,Y) free_string(X)
#include "static_strings.h"
#undef STRING

  if (my_callback) {
    remove_callback(my_callback);
    my_callback = NULL;
  }

  free_program(c_request_program);
  free_program(aap_log_object_program);
  free_program(accept_loop_program);
#endif /* _REENTRANT */
}
/*! @endmodule */
