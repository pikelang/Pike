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

int aap_get_header(struct args *req, char *header, int operation, void *res)
{
  ptrdiff_t os=0;
  ptrdiff_t i, hl=strlen(header), l=req->res.body_start-req->res.header_start;
  char *in = req->res.data + req->res.header_start;
  for(i=0; i<l; i++)
  {
    switch(in[i])
    {
     case ':':
       /* in[os..i-1] == the header */
       if(i-os == hl)
       {
	 /* Inlined strncasecmp(header, in + os, hl). */
	 ptrdiff_t j;
	 for(j=0;j<hl; j++)
	   if((in[os+j]&95) != (header[j]&95))
	     break; /* no match */
	 if(j == hl)
	 {
	   struct pstring *r = res;
	   switch(operation)
	   {
	    case H_EXISTS:
	      return 1;
	    case H_INT:
	      *((int *)res) = atoi(in+i+1);
	      return 1;
	    case H_STRING:
	      os = i+1;
	      for(j=os;j<l;j++) if(in[j] == '\r') break;
	      /* okie.. */
	      while(in[os]==' ') os++;
	      r->len = j-os;
	      r->str = in+os;
	      return 1;
	   }
	 }
       }
       break;

     case '\r':
     case '\n':
       os = i+1;
    }
  }
  return 0;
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

/* Should the connection be kept open after the reply to the request? */
int aap_keep_alive(struct args *req)
{
  struct pstring h = { 0, NULL };
  if(req->loop && req->loop->stopped) return 0;
  aap_get_header(req, "connection", H_STRING, &h);
  if(req->res.protocol == s_http_11)
    return !has_token(&h, "close");
  return has_token(&h, "keep-alive");
}
#endif
