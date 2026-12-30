/*
|| This file is part of Pike. For copyright information see COPYRIGHT.
|| Pike is distributed under GPL, LGPL and MPL. See the file COPYING
|| for more information.
*/

#include <global.h>

#include "config.h"

#include <threads.h>
#include <fdlib.h>

#ifdef _REENTRANT
#include <stdlib.h>
#include <errno.h>
#ifdef HAVE_UNISTD_H
#include <unistd.h>
#endif
#include <sys/types.h>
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


int aap_get_time(void)
{
  static int t = 0;
  static int last_time;
  if(!(t++%10)) last_time = TIME(0);
  return last_time;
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

/* Compare a header name with a name in lower case. */
static int is_header(const unsigned char *s, ptrdiff_t len, const char *name)
{
  ptrdiff_t i;
  if(len != (ptrdiff_t)strlen(name))
    return 0;
  for(i = 0; i < len; i++)
  {
    unsigned char c = s[i];
    if(c >= 'A' && c <= 'Z')
      c += 'a' - 'A';
    if(c != (unsigned char)name[i])
      return 0;
  }
  return 1;
}

/* Check the request line and the header lines before anything else
 * reads them. Every line has to end with CR LF, the request line can't
 * have other control characters in it, and a header line has to start
 * with a name without white space, followed by a colon and a value
 * without control characters other than tab. There can only be one
 * Host header, since the cache and the request object would not
 * necessarily use the same one. Content-Length headers have to agree,
 * since the first one is used, and Transfer-Encoding is not supported,
 * so the end of the body would not be found. Content-Length has to be
 * digits only, and small enough for the int it is read into.
 *
 * Returns zero if the request can be handled, and otherwise the status
 * code to refuse it with. */
int aap_check_head(struct args *req)
{
  const unsigned char *s = (const unsigned char *)req->res.data;
  /* The head ends with the first CR LF CR LF, so there is a CR at
   * end - 2, and the loops below stop at it at the latest. */
  ptrdiff_t i = 0, end = req->res.body_start;
  const unsigned char *length = NULL;
  ptrdiff_t length_len = 0;
  int hosts = 0;

  for(; s[i] != '\r'; i++)
    if(s[i] < 32 || s[i] == 127)
      return 400;
  if(s[i+1] != '\n')
    return 400;
  i += 2;

  while(i < end - 2)
  {
    ptrdiff_t name = i;
    for(; s[i] != ':'; i++)
      if(s[i] <= 32 || s[i] == 127)
        return 400;
    if(i == name)
      return 400;
    if(is_header(s + name, i - name, "host") && ++hosts > 1)
      return 400;
    if(is_header(s + name, i - name, "transfer-encoding"))
      return 501;
    if(is_header(s + name, i - name, "content-length"))
    {
      ptrdiff_t value = i + 1, value_end;
      while(s[value] == ' ' || s[value] == '\t') value++;
      for(value_end = value; s[value_end] != '\r'; value_end++);
      while(value_end > value &&
            (s[value_end-1] == ' ' || s[value_end-1] == '\t')) value_end--;
      if(!length)
      {
        ptrdiff_t j;
        int n = 0;
        length = s + value;
        length_len = value_end - value;
        if(!length_len)
          return 400;
        for(j = value; j < value_end; j++)
        {
          if(s[j] < '0' || s[j] > '9')
            return 400;
          if(n > (INT_MAX - (s[j] - '0')) / 10)
            return 400;
          n = n * 10 + (s[j] - '0');
        }
      }
      else if(length_len != value_end - value ||
              memcmp(length, s + value, length_len))
        return 400;
    }
    for(i++; s[i] != '\r'; i++)
      if((s[i] < 32 && s[i] != '\t') || s[i] == 127)
        return 400;
    if(s[i+1] != '\n')
      return 400;
    i += 2;
  }
  return 0;
}
#endif
