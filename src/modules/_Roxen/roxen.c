/*
|| This file is part of Pike. For copyright information see COPYRIGHT.
|| Pike is distributed under GPL, LGPL and MPL. See the file COPYING
|| for more information.
*/

#include "global.h"
#include "config.h"

#include "machine.h"

#include <sys/stat.h>
#include <fcntl.h>
#include <ctype.h>
#include <time.h>

#include "fdlib.h"
#include "stralloc.h"
#include "pike_macros.h"
#include "object.h"
#include "constants.h"
#include "interpret.h"
#include "svalue.h"
#include "mapping.h"
#include "array.h"
#include "builtin_functions.h"
#include "module_support.h"
#include "backend.h"
#include "pike_threads.h"
#include "operators.h"
#include "bitvector.h"


/*! @module _Roxen
 *!
 *! Fast versions of some functions that are needed by web servers.
 *!
 *! They were written for the Roxen web server, but don't depend on it. Most
 *! of them are also available in @[Protocols.HTTP] and
 *! @[Protocols.HTTP.Server].
 */

/*! @class HeaderParser
 *!
 *! Parser for the header of an HTTP request or response, or anything else
 *! that has a line followed by headers and an empty line.
 *!
 *! Lines can end with either @expr{"\r\n"@} or @expr{"\n"@}.
 *!
 *! @example
 *!   object parser = _Roxen.HeaderParser();
 *!   parser->feed("GET / HTTP/1.1\r\nHost: pike.ly");  // 0
 *!   parser->feed("sator.liu.se\r\n\r\nbody");
 *!   // ({ "body", "GET / HTTP/1.1", ([ "host": "pike.lysator.liu.se" ]) })
 */

#define FLAG_THROW_ERROR 1
#define FLAG_KEEP_CASE   2
#define FLAG_NO_FOLD     4

/* Maximum size of the first line and the headers. */
#define MAX_HEADER_SIZE (512 * 1024)

#define THP ((struct header_buf *)Pike_fp->current_storage)
struct  header_buf
{
  unsigned char *headers;       /* Buffer containing the data so far. */
  ptrdiff_t size, len;          /* Size of the buffer, and amount used. */
  int slash_n, tslash_n, spc;   /* Number of consecutive nl, nl, spaces.
                                 * Spaces aren't always counted after two. */
  int mode;
};

static void f_hp_init( struct object *UNUSED(o) )
{
  memset(THP, 0, sizeof(struct header_buf));
}

static void f_hp_exit( struct object *UNUSED(o) )
{
  if( THP->headers )
    free( THP->headers );
  THP->headers = NULL;
  THP->size = THP->len = 0;
}

#define IS_BLANK(C)     ((C) == ' ' || (C) == '\t')
#define IS_NEWLINE(C)   ((C) == '\r' || (C) == '\n')

/* Add data to the buffer, and terminate it with a NUL. */
static void hp_append(struct header_buf *hp, const char *data, ptrdiff_t len)
{
  if( len >= hp->size - hp->len )
  {
    ptrdiff_t size = hp->len + len + 8192;
    unsigned char *buf = realloc(hp->headers, size);
    if( !buf )
      Pike_error("Running out of memory in header parser\n");
    hp->headers = buf;
    hp->size = size;
  }
  memcpy(hp->headers + hp->len, data, len);
  hp->len += len;
  hp->headers[hp->len] = 0;
}

static void DECLSPEC(noreturn) hp_malformed(void)
  ATTRIBUTE((noreturn));
static void DECLSPEC(noreturn) hp_malformed(void)
{
  Pike_error("Malformed HTTP header.\n");
}

/* Is in[0..len-1] a token, i.e. a valid header name (RFC 9110 5.6.2)? */
static int is_token(const unsigned char *in, ptrdiff_t len)
{
  ptrdiff_t i;
  for( i = 0; i < len; i++ )
  {
    int c = in[i];
    if( !((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
          (c >= '0' && c <= '9') || (c && strchr("!#$%&'*+-.^_`|~", c))) )
      return 0;
  }
  return len > 0;
}

/* Return the position of the first newline in in[pos..len-1], or len. */
static ptrdiff_t hp_find_newline(const unsigned char *in, ptrdiff_t pos,
                                 ptrdiff_t len)
{
  const unsigned char *nl = memchr(in + pos, '\n', len - pos);
  const unsigned char *cr;
  if( nl ) len = nl - in;
  cr = memchr(in + pos, '\r', len - pos);
  return cr ? cr - in : len;
}

/* Return the position after the newline at in[i]. *crlf is set to whether
 * it was CR LF. A CR without LF is also a newline, unless strict. */
static ptrdiff_t hp_skip_newline(const unsigned char *in, ptrdiff_t i,
                                 int strict, int *crlf)
{
  *crlf = (in[i] == '\r') && (in[i+1] == '\n');
  if( *crlf ) return i + 2;
  if( strict && in[i] == '\r' ) hp_malformed();
  return i + 1;
}

/* Remove blanks around the string on the top of the stack. */
static void hp_trim(void)
{
  struct pike_string *s = Pike_sp[-1].u.string;
  ptrdiff_t start = 0, end = s->len;
  while( start < end && IS_BLANK(STR0(s)[start]) ) start++;
  while( end > start && IS_BLANK(STR0(s)[end-1]) ) end--;
  if( end - start != s->len )
  {
    push_string(make_shared_binary_string((char *)STR0(s) + start,
                                          end - start));
    stack_pop_keep_top();
  }
}

static void f_hp_feed( INT32 args )
/*! @decl array(string(8bit)|mapping(string(8bit):string(8bit)|@
 *!                                 array(string(8bit))))|zero @
 *!         feed(string(8bit) data, void|int(0..1) keep_case)
 *!
 *! Feed data to the parser. This is done until it returns a result.
 *!
 *! The parser can't be used for anything more after that. Use a new object
 *! for the next request or response. Its start may be in the trailing data.
 *!
 *! @param data
 *!   The next part of the data. It can be divided in any way.
 *!
 *! @param keep_case
 *!   By default the names of the headers are converted to lowercase. If this
 *!   is @expr{1@}, they are kept as they are.
 *!
 *!   This overrides the @expr{keep_case@} argument to @[create()], also when
 *!   it is @expr{0@}. Only the value in the call that returns the result is
 *!   used, and it applies to all headers.
 *!
 *! @returns
 *!   Returns @expr{0@} (zero) if more data is needed, and otherwise an
 *!   array with the following content:
 *!   @array
 *!     @elem string(8bit) 0
 *!       Trailing data, i.e. what comes after the empty line. This is the
 *!       beginning of the body, if there is one. The rest of the body isn't
 *!       handled by this class.
 *!     @elem string(8bit) 1
 *!       The first line, without the newline. Empty lines before it are
 *!       skipped.
 *!     @elem mapping(string(8bit):string(8bit)|array(string(8bit))) 2
 *!       The headers. Spaces and tabs around the values are removed. If there
 *!       are several headers with the same name, the value is an array with
 *!       their values, in order.
 *!   @endarray
 *!
 *!   If the first line has less than two spaces and doesn't start with
 *!   @expr{"HTTP/"@}, it is taken for an HTTP/0.9 request, which has no
 *!   headers, unless the empty line has already been fed. The array is then
 *!   returned immediately, with everything that has been fed, including the
 *!   newline, as the first line. The other elements are empty.
 *!
 *! @throws
 *!   Throws an error if the first line and the headers together are larger
 *!   than 512 kB, if @[data] is a wide string, or if a header is malformed
 *!   and the parser was created with @expr{throw_errors@}.
 *!
 *! @note
 *!   Lines without a colon are malformed, and so are lines that begin with a
 *!   space or a tab but don't continue a header. They are skipped, unless
 *!   @expr{throw_errors@} is used. See @[create()] for what else is malformed
 *!   then.
 *!
 *! @note
 *!   A header value can continue on the next line, if that line begins with a
 *!   space or a tab. The lines are joined without the newline, but with the
 *!   spaces and tabs between them.
 */
{
  struct header_buf *hp = THP;
  struct pike_string *str;
  const char *data;
  int keep_case = hp->mode & FLAG_KEEP_CASE;
  int fold = !(hp->mode & FLAG_NO_FOLD);
  int throw_errors = hp->mode & FLAG_THROW_ERROR;
  int crlf, any_crlf;
  int tot_slash_n=hp->tslash_n, slash_n = hp->slash_n, spc = hp->spc;
  struct svalue *tmp;
  struct mapping *headers;
  ptrdiff_t data_len, max, i, j, l, pos;
  unsigned char *in;

  if( !( args == 1 || args == 2 ) )
    Pike_error("Bad number of arguments to feed().\n");
  if( TYPEOF(Pike_sp[-args]) != PIKE_T_STRING )
    Pike_error("Wrong type of argument to feed()\n");
  if( args == 2 )
  {
    /* It doesn't make sense to allow each different feed call to
       handle case sensitivity differently. Deprecate this when we
       rewrite the HTTP module. */
    if( TYPEOF(Pike_sp[-args+1]) == PIKE_T_INT )
      keep_case = !!Pike_sp[-args+1].u.integer;
    else
      Pike_error("Wrong type of argument to feed()\n");
  }
  str = Pike_sp[-args].u.string;
  if( str->size_shift )
    Pike_error("Wide string headers not supported\n");

  data = str->str;
  data_len = str->len;

  /* Skip empty lines before the first line. */
  if( !hp->len )
    while( data_len && IS_NEWLINE(*data) )
    {
      data++;
      data_len--;
    }

  /* Find the empty line after the headers. */
  /* FIXME: The below does not support lines terminated with just \r. */
  max = MINIMUM(data_len, MAX_HEADER_SIZE - hp->len);
  for( i = 0; i < max && slash_n < 2; i++ )
  {
    if( !slash_n && spc >= 2 )
    {
      /* Only newlines matter now. */
      const char *nl = memchr(data + i, '\n', max - i);
      if( !nl )
      {
        i = max;
        break;
      }
      i = nl - data;
    }

    if( data[i] == ' ' )
    {
      spc++;
      slash_n = 0;
    }
    else if( data[i] == '\n' )
    {
      slash_n++;
      tot_slash_n++;
    }
    else if( data[i] != '\r' )
    {
      slash_n=0;
    }
  }

  if( slash_n != 2 && max < data_len )
    Pike_error("Too many headers\n");

  /* The trailing data isn't added to the buffer. */
  hp_append(hp, data, i);
  hp->slash_n = slash_n;
  hp->spc = spc;
  hp->tslash_n = tot_slash_n;

  if( slash_n != 2 )
  {
    /* No header terminating double newline. */
    if( (spc < 2) && tot_slash_n &&
        strncmp((char *)hp->headers, "HTTP/", 5) )
    {
      /* one newline, but less than 2 space,
       *    --> HTTP/0.9 or broken request
       */
      if( throw_errors )
      {
        /* There must not be anything after the line. */
        for( i = 0; !IS_NEWLINE(hp->headers[i]); i++ )
          ;
        if( hp_skip_newline(hp->headers, i, 1, &crlf) != hp->len )
          hp_malformed();
      }
      push_empty_string();
      /* This includes (all eventual) \r\n etc. */
      push_string(make_shared_binary_string((char *)hp->headers, hp->len));
      f_aggregate_mapping( 0 );
      f_aggregate( 3 );
    }
    else
      push_int( 0 );
    stack_pop_n_elems_keep_top( args );
    return;
  }

  /*leftovers*/
  push_string(make_shared_binary_string(data + i, data_len - i));

  in = hp->headers;
  l = hp->len;

  /* find first line here */
  for( i = 0; i < l; i++ )
    if( IS_NEWLINE(in[i]) )
      break;

  push_string(make_shared_binary_string((char *)in, i));

  i = hp_skip_newline(in, i, throw_errors, &crlf);
  any_crlf = crlf;

  in += i; l -= i;

  headers = allocate_mapping( 5 );
  push_mapping(headers);

  /* Parse headers. pos is the start of a line. */
  for( pos = 0; pos < l-2; )
  {
    int val_cnt = 0;

    /* Find the colon or the end of the line. */
    for( i = pos; i < l && in[i] != ':' && !IS_NEWLINE(in[i]); i++ )
      ;

    if( in[i] != ':' || IS_BLANK(in[pos]) ||
        (throw_errors && !is_token(in + pos, i - pos)) )
    {
      if( throw_errors )
        hp_malformed();

      while( i < l && !IS_NEWLINE(in[i]) ) i++;
      pos = hp_skip_newline(in, i, 0, &crlf);
      continue;
    }

    if( !keep_case )
      for( j = pos; j < i; j++ )
        if( in[j] >= 'A' && in[j] <= 'Z' )
          in[j] += 'a' - 'A';

    push_string(make_shared_binary_string((char*)in+pos, i-pos));
    pos = i+1;

    /* NOTE: We need to support MIME header continuation lines
     *       (Opera uses this...).
     */
    do {
      j = hp_find_newline(in, pos, l);

      if( throw_errors && memchr(in+pos, 0, j-pos) )
        hp_malformed();

      push_string(make_shared_binary_string((char*)in+pos, j-pos));
      val_cnt++;
      if (val_cnt > 32) {
        /* Join as we go, to keep the stack bounded. */
        f_add(val_cnt);
        val_cnt = 1;
      }

      pos = hp_skip_newline(in, j, throw_errors, &crlf);
      any_crlf |= crlf;
      /* Check for continuation line. */
    } while( (pos < l) && fold && IS_BLANK(in[pos]) );

    if (val_cnt > 1) {
      /* Join partial header values. */
      f_add(val_cnt);
    }
    hp_trim();

    if((tmp = low_mapping_lookup(headers, Pike_sp-2)))
    {
      if( TYPEOF(*tmp) == PIKE_T_ARRAY )
      {
        f_aggregate( 1 );
        ref_push_array(tmp->u.array);
        stack_swap();
        map_delete(headers, Pike_sp-3);
        f_add(2);
      } else {
        ref_push_string(tmp->u.string);
        stack_swap();
        map_delete(headers, Pike_sp-3);
        f_aggregate(2);
      }
    }
    mapping_insert(headers, Pike_sp-2, Pike_sp-1);

    pop_n_elems(2);
  }

  /* The header must end with CR LF CR LF if there are any CR LF, or other
   * parsers may not agree on where it ends. */
  if( throw_errors && (any_crlf || l - pos == 2) &&
      !(crlf && l - pos == 2) )
    hp_malformed();

  f_aggregate( 3 );             /* data, firstline, headers */
  stack_pop_n_elems_keep_top( args );
}

static void f_hp_create( INT32 args )
/*! @decl void create(void|int(0..1) throw_errors, void|int(0..1) keep_case, @
 *!                   void|int(0..1) no_fold)
 *!
 *! @param throw_errors
 *!   If true, @[feed()] throws an error if a header is malformed, instead of
 *!   skipping it. It is then also stricter, and doesn't accept:
 *!   @ul
 *!     @item
 *!       Header names that are empty or contain other characters than those
 *!       allowed by @rfc{9110:5.6.2@}, e.g. a space before the colon.
 *!     @item
 *!       NUL characters in header values.
 *!     @item
 *!       @expr{"\r"@} without a following @expr{"\n"@}. It otherwise ends
 *!       the line.
 *!     @item
 *!       An empty line that isn't preceded by and written as
 *!       @expr{"\r\n"@}, if there are any @expr{"\r\n"@} before it.
 *!     @item
 *!       Anything after the line in an HTTP/0.9 request.
 *!   @endul
 *!
 *!   Servers should use this together with @[no_fold], as other software may
 *!   interpret such headers differently.
 *!
 *! @param keep_case
 *!   If true, the names of the headers are kept as they are, instead of being
 *!   converted to lowercase. This is the default for the argument with the
 *!   same name to @[feed()].
 *!
 *! @param no_fold
 *!   If true, header values can't continue on the next line. Lines that begin
 *!   with a space or a tab are then malformed.
 */
{
  INT_TYPE throw_errors = 0;
  INT_TYPE keep_case = 0;
  INT_TYPE no_fold = 0;
  struct header_buf *hp = THP;

  get_all_args(NULL,args,".%i%i%i", &throw_errors, &keep_case, &no_fold);
  pop_n_elems(args);

  hp->mode = 0;
  if(throw_errors) hp->mode |= FLAG_THROW_ERROR;
  if(keep_case) hp->mode |= FLAG_KEEP_CASE;
  if(no_fold) hp->mode |= FLAG_NO_FOLD;

  /* The buffer is allocated by feed(). */
  hp->len = 0;
  hp->spc = hp->slash_n = hp->tslash_n = 0;
}

/*! @endclass
 */

static int valid_header_name(struct pike_string *s)
{
  return !s->size_shift && is_token(STR0(s), s->len);
}

static int valid_header_value(struct pike_string *s)
{
  ptrdiff_t i;
  if (s->size_shift) return 0;
  for (i = 0; i < s->len; i++) {
    int c = s->str[i];
    if ((c == '\n') || (c == '\r') || !c) {
      // The header formatting should not be broken by strange header values.
      return 0;
    }
  }
  return 1;
}

/* Add len to *total, with an error if the sum doesn't fit. */
static void add_length(size_t *total, size_t len)
{
  if (DO_SIZE_T_ADD_OVERFLOW(*total, len, total))
    Pike_error("String is too large.\n");
}

static void f_make_http_headers( INT32 args )
/*! @decl string(8bit) @
 *!         make_http_headers(mapping(string(8bit):string(8bit)|@
 *!                                   array(string(8bit))) headers, @
 *!                           void|int(0..1) no_terminator)
 *!
 *! Format HTTP headers.
 *!
 *! @param headers
 *!   The names and values of the headers. An array gives one header for every
 *!   element.
 *!
 *! @param no_terminator
 *!   If this is @expr{1@}, the empty line that ends the headers is left out.
 *!   More headers can then be added after them.
 *!
 *! @returns
 *!   Returns the headers, each on a line that ends with @expr{"\r\n"@}. They
 *!   are in no particular order, except that the values in an array are in
 *!   the same order as there.
 *!
 *! @throws
 *!   Throws an error if a name is empty or contains other characters than
 *!   those allowed by @rfc{9110:5.6.2@}, i.e. ASCII letters, digits and
 *!   @expr{!#$%&'*+-.^_`|~@}. Also throws an error if a value contains a
 *!   CR, LF, NUL or wide character. Other characters in values aren't
 *!   checked.
 *!
 *! @example
 *!   _Roxen.make_http_headers(([ "Vary": ({ "Accept", "Cookie" }) ]));
 *!   // "Vary: Accept\r\nVary: Cookie\r\n\r\n"
 *!
 *! @seealso
 *!   @[HeaderParser]
 */
{
  size_t total_len = 0;
  int e;
  unsigned char *pnt;
  struct mapping *m;
  struct keypair *k;
  struct pike_string *res;
  int terminator = 2;

  if( !args || TYPEOF(Pike_sp[-args]) != PIKE_T_MAPPING )
    Pike_error("Wrong argument type to make_http_headers(mapping heads)\n");
  m = Pike_sp[-args].u.mapping;

  if (args > 1) {
    if (TYPEOF(Pike_sp[1-args]) != PIKE_T_INT)
      Pike_error("Bad argument 2 to make_http_headers(). Expected int.\n");
    if (Pike_sp[1-args].u.integer)
      terminator = 0;
  }

  /* loop to check len */
  NEW_MAPPING_LOOP( m->data )
  {
    if( TYPEOF(k->ind) != PIKE_T_STRING || !valid_header_name(k->ind.u.string) )
      Pike_error("Wrong argument type to make_http_headers("
            "mapping(string(8bit):string(8bit)|array(string(8bit))) heads)\n");
    if( TYPEOF(k->val) == PIKE_T_STRING && valid_header_value(k->val.u.string) )
    {
      add_length(&total_len, k->val.u.string->len + 2);
      add_length(&total_len, k->ind.u.string->len + 2);
    }
    else if( TYPEOF(k->val) == PIKE_T_ARRAY )
    {
      struct array *a = k->val.u.array;
      ptrdiff_t i, kl = k->ind.u.string->len + 2 ;
      for( i = 0; i<a->size; i++ )
        if( TYPEOF(a->item[i]) != PIKE_T_STRING ||
	    !valid_header_value(a->item[i].u.string) )
          Pike_error("Wrong argument type to make_http_headers("
                "mapping(string(8bit):string(8bit)|"
                "array(string(8bit))) heads)\n");
        else
        {
          add_length(&total_len, kl);
          add_length(&total_len, a->item[i].u.string->len + 2);
        }
    } else
      Pike_error("Wrong argument type to make_http_headers("
            "mapping(string(8bit):string(8bit)|"
            "array(string(8bit))) heads)\n");
  }
  add_length(&total_len, terminator);

  res = begin_shared_string( total_len );
  pnt = STR0(res);
#define STRADD(X)							\
  for( l=(X).u.string->len, s=STR0((X).u.string), c=0; c<l; c++ )	\
    *(pnt++)=*(s++)

  NEW_MAPPING_LOOP( m->data )
  {
    unsigned char *s;
    ptrdiff_t l, c;
    if( TYPEOF(k->val) == PIKE_T_STRING )
    {
      STRADD( k->ind ); *(pnt++) = ':'; *(pnt++) = ' ';
      STRADD( k->val ); *(pnt++) = '\r'; *(pnt++) = '\n';
    }
    else
    {
      struct array *a = k->val.u.array;
      ptrdiff_t i, kl = k->ind.u.string->len + 2;
      for( i = 0; i<a->size; i++ )
      {
        STRADD( k->ind );    *(pnt++) = ':'; *(pnt++) = ' ';
        STRADD( a->item[i] );*(pnt++) = '\r';*(pnt++) = '\n';
      }
    }
  }
  if (terminator) {
    *(pnt++) = '\r';
    *(pnt++) = '\n';
  }

  pop_n_elems( args );
  push_string( end_shared_string( res ) );
}

static void f_http_decode_string(INT32 args)
/*! @decl string http_decode_string(string encoded)
 *!
 *! Decode the percent-encoding that is used in URLs.
 *!
 *! @param encoded
 *!   A string where @expr{%XX@} is the character with the hexadecimal
 *!   character code @expr{XX@}, and @expr{%uXXXX@} or @expr{%UXXXX@} the one
 *!   with the code @expr{XXXX@}. The latter isn't standard, but is generated
 *!   by the function @tt{escape()@} in JavaScript. Everything else is kept
 *!   as it is, including wide characters.
 *!
 *! @returns
 *!   Returns the decoded string. UTF-16 surrogate pairs are combined to one
 *!   character if the second half is written as @expr{%uXXXX@}. Other
 *!   surrogates are kept.
 *!
 *! @throws
 *!   Throws an error if there is a @expr{%@} that isn't followed by the right
 *!   number of hexadecimal digits.
 *!
 *! @note
 *!   @expr{%XX@} isn't decoded as UTF-8, which most URLs use. Use
 *!   @[utf8_to_string()] on the result for that, or
 *!   @[Protocols.HTTP.uri_decode()].
 *!
 *! @note
 *!   @expr{+@} isn't decoded as a space. Replace it before the call when
 *!   decoding form data.
 *!
 *! @example
 *!   _Roxen.http_decode_string("a%20b+c");                  // "a b+c"
 *!   utf8_to_string(_Roxen.http_decode_string("%C3%A5"));  // "\u00e5"
 *!
 *! @seealso
 *!   @[Protocols.HTTP.percent_encode()], @[Protocols.HTTP.uri_decode()]
 */
{
   int proc = 0;
   int size_shift;
   PCHARP foo, end;
   struct string_builder newstr;

   if (!args || TYPEOF(Pike_sp[-args]) != PIKE_T_STRING)
     Pike_error("Invalid argument to http_decode_string(string).\n");

   foo = MKPCHARP_STR(Pike_sp[-args].u.string);
   end = ADD_PCHARP(foo, Pike_sp[-args].u.string->len);

   size_shift = Pike_sp[-args].u.string->size_shift;

   /* Count '%' and wide characters.
    *
    * proc counts the number of characters that are to be removed.
    */
   for (; COMPARE_PCHARP(foo, <, end);) {
     p_wchar2 c = EXTRACT_PCHARP(foo);
     INC_PCHARP(foo, 1);
     if (c != '%') continue;
     /* there are at least 2 more characters */
     if (SUBTRACT_PCHARP(end, foo) <= 1)
       Pike_error("Truncated http transport encoded string.\n");
     c = EXTRACT_PCHARP(foo);
     if (c == 'u' || c == 'U') {
       if (SUBTRACT_PCHARP(end, foo) <= 4)
         Pike_error("Truncated unicode sequence.\n");
       INC_PCHARP(foo, 1);
       if (hex_value(INDEX_PCHARP(foo, 0)) == 16 ||
           hex_value(INDEX_PCHARP(foo, 1)) == 16 ||
           hex_value(INDEX_PCHARP(foo, 2)) == 16 ||
           hex_value(INDEX_PCHARP(foo, 3)) == 16)
           Pike_error("Illegal transport encoding.\n");
       /* %uXXXX */
       if (EXTRACT_PCHARP(foo) != '0' || INDEX_PCHARP(foo, 1) != '0') {
         if (!size_shift) size_shift = 1;
       }
       proc += 5;
       INC_PCHARP(foo, 4);
     } else {
       if (hex_value(INDEX_PCHARP(foo, 0)) == 16 ||
           hex_value(INDEX_PCHARP(foo, 1)) == 16)
           Pike_error("Illegal transport encoding.\n");
       proc += 2;
       INC_PCHARP(foo, 2);
     }
   }

   if (!proc) { pop_n_elems(args-1); return; }

   init_string_builder_alloc(&newstr, Pike_sp[-args].u.string->len - proc,
			     size_shift);

   foo = MKPCHARP_STR(Pike_sp[-args].u.string);

   for (; COMPARE_PCHARP(foo, <, end); INC_PCHARP(foo, 1)) {
     p_wchar2 c = INDEX_PCHARP(foo, 0);
     if (c == '%') {
       c = INDEX_PCHARP(foo, 1);
       /* The above loop checks that the following sequences
        * are correct, i.e. that they are not truncated and consist
        * of hexadecimal chars.
        */
       if (c == 'u' || c == 'U') {
         p_wchar2 hex = INDEX_PCHARP(foo, 2);
         c = hex_value(hex)<<12;
         hex = INDEX_PCHARP(foo, 3);
         c |= hex_value(hex)<<8;
         hex = INDEX_PCHARP(foo, 4);
         c |= hex_value(hex)<<4;
         hex = INDEX_PCHARP(foo, 5);
         c |= hex_value(hex);
	 INC_PCHARP(foo, 5);
         if ((c & ~0x3ff) == 0xdc00 && newstr.s->len) {
           /* Low surrogate. Combine it with a preceding high surrogate. */
           p_wchar2 high = index_shared_string(newstr.s, newstr.s->len - 1);
           if ((high & ~0x3ff) == 0xd800) {
             c = 0x10000 + ((high & 0x3ff) << 10) + (c & 0x3ff);
             newstr.s->len--;
           }
         }
       } else {
         p_wchar2 hex = INDEX_PCHARP(foo, 1);
         c = hex_value(hex)<<4;
         hex = INDEX_PCHARP(foo, 2);
         c |= hex_value(hex);
	 INC_PCHARP(foo, 2);
       }
     }
     string_builder_putchar(&newstr, c);
   }

   pop_n_elems(args);
   push_string(finish_string_builder(&newstr));
}

/* Maximum 63, or the sum may not fit in an unsigned char. */
#define HTML_BLOCK 48

/* The number of characters that encoding adds to a whole block. Written
 * without branches, so that the compiler can vectorize it. */
static inline unsigned int html_extra_block(const unsigned char *s)
{
  unsigned char extra = 0;
  int i;
  for (i = 0; i < HTML_BLOCK; i++) {
    unsigned char c = s[i];
    extra += ((c == 0) | (c == '<') | (c == '>')) * 3 +
      ((c == '&') | (c == '"') | (c == '\'')) * 4;
  }
  return extra;
}

/* Encode s[0..len-1] to d. Returns the end of the result. */
static unsigned char *html_encode_chars(unsigned char *d,
                                        const unsigned char *s, size_t len)
{
#define ADD_ENTITY(X) (memcpy(d, X, sizeof(X) - 1), d += sizeof(X) - 1)
  for (; len; len--, s++)
    switch (*s) {
    case 0:    ADD_ENTITY("&#0;");  break;
    case '&':  ADD_ENTITY("&amp;"); break;
    case '<':  ADD_ENTITY("&lt;");  break;
    case '>':  ADD_ENTITY("&gt;");  break;
    case '"':  ADD_ENTITY("&#34;"); break;
    case '\'': ADD_ENTITY("&#39;"); break;
    default:   *(d++) = *s;         break;
    }
#undef ADD_ENTITY
  return d;
}

/* Encode the 8-bit string at the top of the stack. */
static void html_encode_narrow(void)
{
  struct pike_string *str = Pike_sp[-1].u.string;
  const unsigned char *s = STR0(str);
  size_t len = str->len, newlen = len, i;
  struct pike_string *res;
  unsigned char *d;

  for (i = 0; i + HTML_BLOCK <= len; i += HTML_BLOCK)
    add_length(&newlen, html_extra_block(s + i));
  for (; i < len; i++)
    switch (s[i]) {
    case 0: case '<': case '>':
      add_length(&newlen, 3);
      break;
    case '&': case '"': case '\'':
      add_length(&newlen, 4);
      break;
    }

  if (newlen == len)
    return; /* Already on stack. */

  res = begin_shared_string(newlen);
  d = STR0(res);
  for (i = 0; i + HTML_BLOCK <= len; i += HTML_BLOCK)
    if (html_extra_block(s + i))
      d = html_encode_chars(d, s + i, HTML_BLOCK);
    else {
      memcpy(d, s + i, HTML_BLOCK);
      d += HTML_BLOCK;
    }
  html_encode_chars(d, s + i, len - i);

  pop_stack();
  push_string(end_shared_string(res));
}

static void f_html_encode_string( INT32 args )
/*! @decl string html_encode_string(mixed in)
 *!
 *! Encode a string for use in HTML, either as text or in a quoted attribute.
 *!
 *! @param in
 *!   The value to encode. Anything but a string is first cast to a string,
 *!   which throws an error if it isn't possible. That is the case for
 *!   mappings and arrays of strings, among others.
 *!
 *! @returns
 *!   Returns the string with these characters replaced:
 *!   @string
 *!     @value "&"
 *!       @expr{"&amp;"@}
 *!     @value "<"
 *!       @expr{"&lt;"@}
 *!     @value ">"
 *!       @expr{"&gt;"@}
 *!     @value "\""
 *!       @expr{"&#34;"@}
 *!     @value "'"
 *!       @expr{"&#39;"@}
 *!     @value "\0"
 *!       @expr{"&#0;"@}
 *!   @endstring
 *!
 *! @note
 *!   This isn't enough for attributes without quotes, or inside
 *!   @tt{<script>@} and @tt{<style>@} elements.
 *!
 *! @example
 *!   _Roxen.html_encode_string("a < 'b'");  // "a &lt; &#39;b&#39;"
 */
{
  struct pike_string *str;
  size_t newlen;
  INT32 min;

  if( args != 1 )
    Pike_error("Wrong number of arguments to html_encode_string\n" );

  switch( TYPEOF(Pike_sp[-1]) )
  {
    void o_cast_to_string();

    case PIKE_T_INT:
    case PIKE_T_FLOAT:
      /* Optimization, no need to check the resultstring for
       * unsafe characters.
       */
      o_cast_to_string();
      return;

    default:
      o_cast_to_string();
    case PIKE_T_STRING:
      break;
  }

  str = Pike_sp[-1].u.string;
  if (!str->size_shift) {
    html_encode_narrow();
    return;
  }

  newlen = str->len;

  check_string_range(str, 1, &min, NULL);

  if (min > '>') return;

#define COUNT(T) {							\
    T *s = (T *)str->str;						\
    ptrdiff_t i;							\
    for( i = 0; i<str->len; i++ )					\
      switch( s[i] )							\
      {									\
	case 0:   		   /* &#0; 	*/			\
	case '<': 		   /* &lt; 	*/			\
        case '>': add_length(&newlen, 3); break; /* &gt; */	\
	case '&': 		   /* &amp;	*/			\
	case '"': 		   /* &#34;	*/			\
        case '\'': add_length(&newlen, 4); break; /* &#39; */	\
      }									\
    }

#define ADD(X) if(sizeof(X)-sizeof("")==4) ADD4(X); else ADD5(X)

#define ADD4(X) ((d[0] = X[0]), (d[1] = X[1]), (d[2] = X[2]), (d[3] = X[3]),\
                (d+=3))

#define ADD5(X) ((d[0] = X[0]), (d[1] = X[1]), (d[2] = X[2]), (d[3] = X[3]),\
                 (d[4] = X[4]), (d+=4))

#define REPLACE(T) {							\
    T *s = (T *)str->str;						\
    T *d = (T *)res->str;						\
    ptrdiff_t i;							\
    for( i = 0; i<str->len; i++,s++,d++ )				\
      switch( *s )							\
      {									\
	case 0:   ADD("&#0;");  break;					\
	case '&': ADD("&amp;"); break;					\
	case '<': ADD("&lt;");  break;					\
	case '>': ADD("&gt;");  break;					\
	case '"': ADD("&#34;"); break;					\
	case '\'':ADD("&#39;"); break;					\
	default: *d = *s;   break;					\
      }									\
  }									\

  switch( str->size_shift )
  {
    case 1: COUNT(p_wchar1); break;
    case 2: COUNT(p_wchar2); break;
  }

  if( newlen == (size_t)str->len )
    return; /* Already on stack. */

  {
    struct pike_string *res = begin_wide_shared_string(newlen,str->size_shift);
    switch( str->size_shift )
    {
      case 1: REPLACE(p_wchar1); break;
      case 2: REPLACE(p_wchar2); break;
    }
    pop_stack();
    push_string( low_end_shared_string( res ) );
  }
}

/*! @decl string(8bit) websocket_mask(string(8bit) str, string(8bit) mask)
 *!
 *! Mask or unmask the payload of a WebSocket frame, as described in
 *! @rfc{6455@}.
 *!
 *! @param str
 *!   The string to mask.
 *!
 *! @param mask
 *!   The mask, which must be 4 characters long.
 *!
 *! @returns
 *!   Returns @[str] XOR @[mask], where the mask is repeated as many times as
 *!   needed. Masking the result again with the same mask gives the original
 *!   string.
 *!
 *! @seealso
 *!   @[Protocols.WebSocket]
 */
static void f_websocket_mask( INT32 args ) {
    struct pike_string *str, *mask, *ret;
    const unsigned char *src;
    unsigned char * restrict dst;
    size_t len;
    unsigned INT32 m;

    get_all_args(NULL, args, "%n%n", &str, &mask);

    if (mask->len != 4) Pike_error("Wrong mask length.\n");

    ret = begin_shared_string(str->len);

    len = str->len;
    m = get_unaligned32(STR0(mask));

    dst = STR0(ret);
    src = STR0(str);

    for (;len >= 4; len -= 4, dst += 4, src += 4)
        set_unaligned32(dst, get_unaligned32(src) ^ m);

    if (len) {
#if PIKE_BYTEORDER == 4321
        m = bswap32(m);
#endif

        do {
            *dst++ = *src++ ^ m;
            m >>= 8;
            len --;
        } while (len);
    }

    push_string(end_shared_string(ret));
}

/*! @endmodule
 */

PIKE_MODULE_INIT
{
  ADD_FUNCTION("make_http_headers", f_make_http_headers,
	       tFunc(tMap(tStr,tOr(tStr,tArr(tStr))) tOr(tInt01,tVoid), tStr),
	       0);

  ADD_FUNCTION("http_decode_string", f_http_decode_string,
	       tFunc(tStr,tStr), 0 );

  ADD_FUNCTION("html_encode_string", f_html_encode_string,
	       tFunc(tMix,tStr), 0 );

  ADD_FUNCTION("websocket_mask", f_websocket_mask,
	       tFunc(tStr8 tStr8, tStr8), 0);

  start_new_program();
  ADD_STORAGE( struct header_buf  );
  set_init_callback( f_hp_init );
  set_exit_callback( f_hp_exit );
  ADD_FUNCTION("feed", f_hp_feed,
               tFunc(tStr tOr(tInt01,tVoid),
                     tOr(tArr(tOr(tStr,tMapping)),tZero)), 0);
  ADD_FUNCTION( "create", f_hp_create, tFunc(tOr(tInt,tVoid) tOr(tInt,tVoid) tOr(tInt,tVoid),tVoid), ID_PROTECTED );
  end_class( "HeaderParser", 0 );
}

PIKE_MODULE_EXIT
{
}
