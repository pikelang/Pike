/*
|| This file is part of Pike. For copyright information see COPYRIGHT.
|| Pike is distributed under GPL, LGPL and MPL. See the file COPYING
|| for more information.
*/

#include "global.h"

#include "config.h"

#include "pike_threads.h"
#include "fdlib.h"

#ifdef _REENTRANT
#include <errno.h>
#include <stdint.h>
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
#include "util.h"

#define STRING(X,Y) extern struct pike_string *X
#include "static_strings.h"
#undef STRING


time_t aap_get_time(void)
{
  return time(0);
}

ptrdiff_t aap_swrite(int to, char *buf, size_t towrite)
{
  ptrdiff_t res=0;
  ptrdiff_t sent = 0;
  while(towrite)
  {
    while((res = fd_write(to, buf, towrite)) < 0)
    {
      switch(errno)
      {
       case EAGAIN:
       case EINTR:
	 continue;

       default:
	if(errno != EPIPE)
	  perror("accept_and_parse->request->shuffle: While writing");
	res = 0;
	return sent;
      }
    }
    towrite -= res;
    buf += res;
    sent += res;
  }
  return sent;
}

/* Check for a token in a comma separated list. The token has to be in
 * lower case. */
static int has_token(struct pstring *list, const char *token)
{
  ptrdiff_t i = 0, tl = strlen(token);
  while(i < list->len)
  {
    ptrdiff_t start, end, j;
    while(i < list->len && (list->str[i] == ' ' || list->str[i] == '\t' ||
                            list->str[i] == ',')) i++;
    start = i;
    while(i < list->len && list->str[i] != ',') i++;
    end = i;
    while(end > start && (list->str[end-1] == ' ' ||
                          list->str[end-1] == '\t')) end--;
    if(end - start != tl) continue;
    for(j = 0; j < tl; j++)
    {
      char c = list->str[start+j];
      if(c >= 'A' && c <= 'Z') c += 'a' - 'A';
      if(c != token[j]) break;
    }
    if(j == tl) return 1;
  }
  return 0;
}

/* If the line starts with the header, return the start of its value. The
 * name has to be in lower case, and include the colon. */
static char *header_value(char *line, char *end, const char *name,
                          ptrdiff_t len)
{
  ptrdiff_t i;
  if(end - line < len || line[len-1] != ':') return NULL;
  for(i = 0; i < len-1; i++)
  {
    char c = line[i];
    if(c >= 'A' && c <= 'Z') c += 'a' - 'A';
    if(c != name[i]) return NULL;
  }
  line += len;
  while(line < end && (*line == ' ' || *line == '\t')) line++;
  return line;
}
#define HEADER_VALUE(NAME) header_value(line, end, NAME, sizeof(NAME)-1)

/* Find the headers that are needed to handle the request, in one pass. The
 * first one is used if there are several with the same name.
 *
 * Sets content_len, host_len, keep_alive and pragma in req->res. The host
 * is returned as an offset, since the buffer may be moved before it's
 * used. Returns false if the request is invalid. */
int aap_scan_headers(struct args *req, ptrdiff_t *host_start)
{
  char *line = req->res.data + req->res.header_start;
  char *stop = req->res.data + req->res.body_start;
  struct pstring connection = { 0, NULL };
  int got_length = 0, got_host = 0;

  req->res.content_len = 0;
  req->res.host_len = 0;
  req->res.pragma = 0;
  *host_start = 0;

  while(line < stop)
  {
    char *value, *next, *end = memchr(line, '\n', stop - line);
    if(!end) end = stop;
    next = end + 1;
    if(end > line && end[-1] == '\r') end--;

    switch(*line)
    {
     case 'c': case 'C':
       if(!got_length && (value = HEADER_VALUE("content-length:")))
       {
         ptrdiff_t len = 0;
         got_length = 1;
         if(value == end || *value < '0' || *value > '9') return 0;
         for(; value < end && *value >= '0' && *value <= '9'; value++)
         {
           int digit = *value - '0';
           if(len > (PTRDIFF_MAX - digit)/10) return 0;
           len = len*10 + digit;
         }
         while(value < end && (*value == ' ' || *value == '\t')) value++;
         if(value != end || len > PTRDIFF_MAX - req->res.body_start) return 0;
         req->res.content_len = len;
       }
       else if(!connection.str && (value = HEADER_VALUE("connection:")))
       {
         connection.str = value;
         connection.len = end - value;
       }
       break;

     case 'h': case 'H':
       if(!got_host && (value = HEADER_VALUE("host:")))
       {
         got_host = 1;
         *host_start = value - req->res.data;
         req->res.host_len = end - value;
       }
       break;

     case 'p': case 'P':
       if(HEADER_VALUE("pragma:")) req->res.pragma = 1;
       break;
    }
    line = next;
  }

  if(req->res.protocol == s_http_11)
    req->res.keep_alive = !has_token(&connection, "close");
  else
    req->res.keep_alive = has_token(&connection, "keep-alive");
  return 1;
}

/* Should the connection be kept open after the reply to the request? */
int aap_keep_alive(struct args *req)
{
  return req->res.keep_alive && !(req->loop && req->loop->stopped);
}
#endif
