/* -*- mode: C; c-basic-offset: 3; -*-
|| This file is part of Pike. For copyright information see COPYRIGHT.
|| Pike is distributed under GPL, LGPL and MPL. See the file COPYING
|| for more information.
*/

#include "global.h"
#include "image_machine.h"

#include "interpret.h"
#include "svalue.h"
#include "program.h"
#include "pike_error.h"
#include "stralloc.h"
#include "operators.h"
#include "threads.h"
#include "module_support.h"
#include "pike_types.h"

#include "image.h"
#include "colortable.h"


#define sp Pike_sp

/*! @module Image
 *!
 *! @module _XPM
 */

extern struct program *image_program;

/* The X11 colors that are missing in Image.Color, or different there. */
static const struct
{
   const char *name;
   unsigned char r, g, b;
} x11_colors[] = {
   { "gray", 190, 190, 190 },
   { "lightgray", 211, 211, 211 },
   { "darkgray", 169, 169, 169 },
   { "dimgray", 105, 105, 105 },
   { "slategray", 112, 128, 144 },
   { "slategray1", 198, 226, 255 },
   { "slategray2", 185, 211, 238 },
   { "slategray3", 159, 182, 205 },
   { "slategray4", 108, 123, 139 },
   { "lightslategray", 119, 136, 153 },
   { "darkslategray", 47, 79, 79 },
   { "darkslategray1", 151, 255, 255 },
   { "darkslategray2", 141, 238, 238 },
   { "darkslategray3", 121, 205, 205 },
   { "darkslategray4", 82, 139, 139 },
   { "crimson", 220, 20, 60 },
   { "indigo", 75, 0, 130 },
};

static int hextoint( int what )
{
  if(what >= '0' && what <= '9')
    return what-'0';
  if(what >= 'a' && what <= 'f')
    return 10+what-'a';
  if(what >= 'A' && what <= 'F')
    return 10+what-'A';
  return -1;
}

static int is_blank( int c )
{
  return c == ' ' || (c >= 9 && c <= 13);
}

/* The longest color value, without spaces. */
#define MAX_COLOR 64

/* Decode a color value, in lower case and without spaces. Unknown colors
 * become black. */
static rgba_group decode_color( char *s, ptrdiff_t len )
{
  rgba_group res;
  rgb_group rgb;
  char *p;
  size_t i;

  res.r = res.g = res.b = 0;
  res.alpha = 255;

  if( len == 4 && !memcmp( s, "none", 4 ) )
  {
    res.alpha = 0;
    return res;
  }

  if( len && s[0] == '#' )
  {
    /* The same number of digits, usually 1, 2 or 4, for each channel. */
    ptrdiff_t n = (len-1) / 3, j;
    int v[3];
    if( !n || (len-1) % 3 ) return res;
    for( j=1; j<len; j++ )
      if( hextoint( s[j] ) < 0 ) return res;
    for( j=0; j<3; j++ )
    {
      char *digits = s + 1 + j*n;
      v[j] = hextoint( digits[0] )*16 + hextoint( digits[n > 1] );
    }
    res.r = v[0];
    res.g = v[1];
    res.b = v[2];
    return res;
  }

  if( !len || s[0] < 'a' || s[0] > 'z' ) return res;

  /* The names are the same with "grey". */
  s[len] = 0;
  if( (p = strstr( s, "grey" )) )
    p[2] = 'a';

  if( len > 4 && len < 8 && !memcmp( s, "gray", 4 ) &&
      s[4] >= '0' && s[4] <= '9' )
  {
    /* Percent, rounded in the same way as in the X11 list. */
    char *end;
    long v = strtol( s+4, &end, 10 );
    if( !*end && v <= 100 )
    {
      res.r = res.g = res.b = (v*255 + 50) / 100 - (v == 50 || v == 90);
      return res;
    }
  }

  for( i=0; i<NELEM(x11_colors); i++ )
    if( !strcmp( s, x11_colors[i].name ) )
    {
      res.r = x11_colors[i].r;
      res.g = x11_colors[i].g;
      res.b = x11_colors[i].b;
      return res;
    }

  push_string( make_shared_binary_string( s, len ) );
  if( image_color_svalue( sp-1, &rgb ) )
  {
    res.r = rgb.r;
    res.g = rgb.g;
    res.b = rgb.b;
  }
  pop_stack();
  return res;
}

/* Decode a line with one or more pairs of a key and a color, after the first
 * sl characters. Uses the value for color displays ("c"), or otherwise the
 * best one of "g", "g4" and "m". */
static rgba_group parse_color_line( struct pike_string *cn, ptrdiff_t sl )
{
  static const char *const keys[] = { "s", "m", "g4", "g", "c" };
  char best[MAX_COLOR+1];
  ptrdiff_t best_len = 0, value_len = 0, i = sl;
  int best_key = 0, key = -1;
  char value[MAX_COLOR+1];

  while( 1 )
  {
    ptrdiff_t start, len;
    int k = -1;

    while( i < cn->len && is_blank( cn->str[i] ) ) i++;
    start = i;
    while( i < cn->len && !is_blank( cn->str[i] ) ) i++;
    len = i - start;

    /* A key can't follow directly after another key. */
    if( len && (key < 0 || value_len) )
      for( k = NELEM(keys)-1; k >= 0; k-- )
        if( len == (ptrdiff_t)strlen( keys[k] ) &&
            !memcmp( cn->str+start, keys[k], len ) )
          break;

    if( !len || k >= 0 )
    {
      if( key > best_key && value_len )
      {
        memcpy( best, value, value_len );
        best_len = value_len;
        best_key = key;
      }
      if( !len ) break;
      key = k;
      value_len = 0;
    }
    else
      /* Color names can contain spaces. */
      while( len-- && value_len < MAX_COLOR )
      {
        int c = cn->str[start++];
        if( c >= 'A' && c <= 'Z' ) c += 'a' - 'A';
        value[value_len++] = c;
      }
  }

  return decode_color( best, best_len );
}

struct xpm_color
{
  const char *key;
  rgba_group color;
};

static size_t hash_key( const char *key, ptrdiff_t bpc )
{
  size_t hash = 0;
  while( bpc-- )
    hash = hash*31 + *(const unsigned char *)(key++);
  return hash ^ (hash>>7);
}

/* Find the color, or the slot where it should be. There are always free
 * slots. */
static struct xpm_color *find_color( struct xpm_color *table, size_t mask,
                                     const char *key, ptrdiff_t bpc )
{
  size_t pos = hash_key( key, bpc ) & mask;
  while( table[pos].key && memcmp( table[pos].key, key, bpc ) )
    pos = (pos+1) & mask;
  return table + pos;
}

/*! @decl int(0..0) _xpm_write_rows(Image.Image img, Image.Image alpha, @
 *!                 int bpc, array(string) colors, array(string) pixels)
 *!
 *! Fills in @[img] and @[alpha] according to xpm data in @[bpc], @[colors]
 *! and @[pixels].
 *!
 *! @param bpc
 *!   Bytes per color. Number of bytes used to encode each color in @[pixels].
 *!
 *! @param colors
 *!   Array of color definitions.
 *!
 *!   A color definition is on the format @tt{"ee c #RRGGBB"@},
 *!   where @tt{ee@} is a @[bpc] long string used to encode the color,
 *!   @tt{c@} is a literal @tt{"c"@}, and @tt{RRGGBB@} is a hexadecimal
 *!   RGB code. It can also be the name of a color, or @tt{None@} for
 *!   transparent pixels.
 *!
 *! @param pixels
 *!   Raw picture information.
 *!
 *!   @array pixels
 *!     @elem string 0
 *!       Size information on the format
 *!         (@expr{sprintf("%d %d %d %d", w, h, ncolors, bpc)@}).
 *!     @elem string 1..ncolors
 *!       Same as @[colors].
 *!     @elem string ncolors_plus_one..ncolors_plus_h
 *!       Line information. Strings of length @[bpc]*w with encoded
 *!       pixels for each line.
 *!   @endarray
 */
void f__xpm_write_rows( INT32 args )
{
  struct object *img;
  struct object *alpha;
  struct array *pixels;
  struct array *colors;
  struct image *iimg, *ialpha;
  struct xpm_color *table;
  size_t mask = 1;
  rgb_group *dst, *adst;
  INT_TYPE y, x, bpc;
  ONERROR err;

  get_all_args("_xpm_write_rows",args,"%o%o%i%a%a",
               &img,&alpha,&bpc,&colors,&pixels);

  iimg = get_storage( img, image_program );
  ialpha = get_storage( alpha, image_program );
  if(!iimg || !ialpha || !iimg->img || !ialpha->img)
    Pike_error("Expected images as arguments\n");
  if(iimg->xsize != ialpha->xsize || iimg->ysize != ialpha->ysize)
    Pike_error("The images must have the same size.\n");
  if(bpc < 1)
    SIMPLE_ARG_ERROR("_xpm_write_rows", 3, "Illegal number of bytes.");

  if (pixels->size - 1 - colors->size < iimg->ysize) {
    SIMPLE_ARG_ERROR("_xpm_write_rows", 5, "pixel array is too short.");
  }

  for(y = 0; y < colors->size; y++) {
    if ((TYPEOF(colors->item[y]) != T_STRING) ||
        (colors->item[y].u.string->size_shift) ||
        (colors->item[y].u.string->len < bpc)) {
      SIMPLE_ARG_ERROR("_xpm_write_rows", 4,
                       "Color array contains elements other than 8bit "
                       "strings, or too short strings.");
    }
  }
  for(y = 0; y < iimg->ysize; y++) {
    struct svalue *row = pixels->item + 1 + colors->size + y;
    if ((TYPEOF(*row) != T_STRING) || (row->u.string->size_shift)) {
      SIMPLE_ARG_ERROR("_xpm_write_rows", 5,
                       "Pixel array contains elements other than 8bit strings.");
    }
    if (row->u.string->len / bpc < iimg->xsize) {
      SIMPLE_ARG_ERROR("_xpm_write_rows", 5,
                       "Pixel array contains too short string (bad bpc?).");
    }
  }

  while( mask < (size_t)colors->size * 2 ) mask <<= 1;
  table = xcalloc( mask, sizeof(struct xpm_color) );
  mask--;
  SET_ONERROR( err, free, table );

  for(y = 0; y < colors->size; y++)
  {
    struct pike_string *c = colors->item[y].u.string;
    struct xpm_color *color = find_color( table, mask, c->str, bpc );
    color->key = c->str;
    color->color = parse_color_line( c, bpc );
  }

  dst = iimg->img;
  adst = ialpha->img;

  for(y = 0; y < iimg->ysize; y++)
  {
    char *ss = pixels->item[1 + colors->size + y].u.string->str;
    struct xpm_color *color = NULL;
    for(x = 0; x < iimg->xsize; x++)
    {
      if( !color || !color->key || memcmp( color->key, ss, bpc ) )
        color = find_color( table, mask, ss, bpc );
      /* Pixels with a color that isn't in the list are transparent. */
      dst->r = color->color.r;
      dst->g = color->color.g;
      dst->b = color->color.b;
      if( !color->color.alpha )
        adst->r = adst->g = adst->b = 0;
      dst++;
      adst++;
      ss += bpc;
    }
  }

  CALL_AND_UNSET_ONERROR( err );
  pop_n_elems(args);
  push_int(0);
}

/*! @decl array(string)|zero _xpm_strings(string data)
 *!
 *! Get the contents of the C strings in the array in an XPM file.
 *! Comments are skipped, and backslashes have no special meaning.
 *!
 *! @returns
 *!   Returns @expr{0@} if there's XPM comment before the array.
 */
void f__xpm_strings( INT32 args )
{
  struct pike_string *data;
  char *s, *end, *p;
  int found = 0;

  get_all_args( "_xpm_strings", args, "%n", &data );
  s = data->str;
  end = s + data->len;

  BEGIN_AGGREGATE_ARRAY( 100 ) {
    int in_array = 0;
    while( s < end )
    {
      if( *s == '/' && end-s > 1 && s[1] == '*' )
      {
        s += 2;
        for( p=s; p < end && !(*p == '*' && end-p > 1 && p[1] == '/'); p++ )
          ;
        if( !in_array )
        {
          char *stop = p;
          while( s < stop && is_blank( *s ) ) s++;
          while( s < stop && is_blank( stop[-1] ) ) stop--;
          if( stop-s == 3 && !memcmp( s, "XPM", 3 ) )
            found = 1;
        }
        s = p < end ? p+2 : end;
      }
      else if( *s == '/' && end-s > 1 && s[1] == '/' )
      {
        while( s < end && *s != '\n' ) s++;
      }
      else if( *s == '"' )
      {
        s++;
        p = memchr( s, '"', end-s );
        if( !p ) break;
        if( in_array )
        {
          push_string( make_shared_binary_string( s, p-s ) );
          DO_AGGREGATE_ARRAY( 100 );
        }
        s = p+1;
      }
      else if( *s == '{' )
      {
        if( !found ) break;
        in_array = 1;
        s++;
      }
      else if( *s == '}' && in_array )
        break;
      else
        s++;
    }
  } END_AGGREGATE_ARRAY;

  if( !found )
  {
    pop_stack();
    push_int( 0 );
  }
  stack_pop_n_elems_keep_top( args );
}

/*! @endmodule
 *!
 *! @endmodule
 */

void init_image__xpm( )
{
   ADD_FUNCTION( "_xpm_write_rows", f__xpm_write_rows,
		 tFunc(tObj tObj tInt tArr(tStr) tArr(tStr), tInt), 0);
   ADD_FUNCTION( "_xpm_strings", f__xpm_strings,
                 tFunc(tStr8,tOr(tArr(tStr8),tZero)), 0);
}

void exit_image__xpm(void)
{
}
