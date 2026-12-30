/*
|| This file is part of Pike. For copyright information see COPYRIGHT.
|| Pike is distributed under GPL, LGPL and MPL. See the file COPYING
|| for more information.
*/

#include "global.h"
#include "image_machine.h"

#include "interpret.h"
#include "svalue.h"
#include "object.h"
#include "program.h"
#include "pike_error.h"
#include "mapping.h"
#include "stralloc.h"
#include "operators.h"
#include "pike_threads.h"
#include "module_support.h"
#include "builtin_functions.h"

#include "image.h"
#include "colortable.h"



extern struct program *image_colortable_program;
extern struct program *image_program;

/*! @module Image
 */

/*! @module XBM
 *!
 *! Decode and encode X BitMap images.
 *!
 *! This is a monochrome format historically used in the X Window
 *! System. It is a plain text image format, mainly used for storing
 *! cursor and icon bitmaps used in the X GUI. The XBM format was
 *! officially deprecated in 1989, replaced with the XPM format.
 */


struct buffer
{
  size_t len;
  const unsigned char *str;
};

static int is_xbm_space( int c )
{
  return c == ' ' || (c >= 9 && c <= 13);
}

static int is_xbm_word( int c )
{
  return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') ||
    (c >= 'A' && c <= 'Z') || c == '_' || c >= 0x80;
}

/* Skip whitespace and comments. */
static void skip_space( struct buffer *b )
{
  while( b->len )
  {
    if( is_xbm_space( *b->str ) )
    {
      b->str++;
      b->len--;
    }
    else if( b->len > 1 && b->str[0] == '/' && b->str[1] == '*' )
    {
      b->str += 2;
      b->len -= 2;
      while( b->len && !(b->len > 1 && b->str[0] == '*' && b->str[1] == '/') )
      {
        b->str++;
        b->len--;
      }
      if( b->len )
      {
        b->str += 2;
        b->len -= 2;
      }
    }
    else if( b->len > 1 && b->str[0] == '/' && b->str[1] == '/' )
    {
      while( b->len && *b->str != '\n' )
      {
        b->str++;
        b->len--;
      }
    }
    else
      break;
  }
}

/* Get the next identifier, number or other character. Returns the length,
 * which is 0 at the end of the data. */
static size_t get_word( struct buffer *b, const unsigned char **word )
{
  size_t len = 0;
  skip_space( b );
  *word = b->str;
  while( len < b->len && is_xbm_word( b->str[len] ) ) len++;
  if( !len && b->len ) len = 1;
  b->str += len;
  b->len -= len;
  return len;
}

#define IS_WORD(LIT) \
  (len == CONSTANT_STRLEN(LIT) && !memcmp(word, LIT, len))
#define ENDS_WITH(LIT) \
  (len >= CONSTANT_STRLEN(LIT) && \
   !memcmp(word + len - CONSTANT_STRLEN(LIT), LIT, CONSTANT_STRLEN(LIT)))

/* Parse a hexadecimal or decimal number. Returns -1 if it isn't one, or if
 * it's too large. Emacs has the values as '\x01', i.e. without the 0. */
static INT32 parse_number( const unsigned char *word, size_t len )
{
  INT32 res = 0;
  int base = 10;
  if( len > 1 && word[0] == 'x' )
  {
    base = 16;
    word++;
    len--;
  }
  else if( len > 2 && word[0] == '0' && (word[1] == 'x' || word[1] == 'X') )
  {
    base = 16;
    word += 2;
    len -= 2;
  }
  if( !len ) return -1;
  while( len-- )
  {
    int c = *(word++);
    if( c >= '0' && c <= '9' ) c -= '0';
    else if( base == 16 && c >= 'a' && c <= 'f' ) c -= 'a' - 10;
    else if( base == 16 && c >= 'A' && c <= 'F' ) c -= 'A' - 10;
    else return -1;
    if( res > (MAX_INT32 - c) / base ) return -1;
    res = res * base + c;
  }
  return res;
}

/* Pushes the image on the stack. */
static void load_xbm( struct pike_string *data )
{
  INT32 width = -1, height = -1, first = -1, second = -1;
  INT32 x, y;
  int bits = 0;
  size_t len, count;
  const unsigned char *word;
  struct buffer b;
  rgb_group *dest;

  b.str = STR0(data);
  b.len = data->len;

  /* The size, and the type of the data. */
  while( (len = get_word( &b, &word )) && *word != '{' )
  {
    if( *word == '#' )
    {
      INT32 value;
      int is_width, is_height;
      len = get_word( &b, &word );
      if( !IS_WORD("define") ) continue;
      /* The name can contain any character, e.g. "foo-bar.xbm_width". */
      skip_space( &b );
      word = b.str;
      while( b.len && !is_xbm_space( *b.str ) )
      {
        b.str++;
        b.len--;
      }
      len = b.str - word;
      is_width = ENDS_WITH("width");
      is_height = ENDS_WITH("height");
      len = get_word( &b, &word );
      if( len == 1 && *word == '{' ) break;
      value = parse_number( word, len );
      if( value < 0 ) continue;
      if( is_width ) width = value;
      else if( is_height ) height = value;
      if( first < 0 ) first = value;
      else if( second < 0 ) second = value;
    }
    else if( !bits && IS_WORD("char") )
      bits = 8;
    else if( !bits && IS_WORD("short") )
      bits = 16; /* X10 */
  }

  if( !bits ) bits = 8;

  /* The names could be something else. */
  if( width < 0 && height < 0 )
  {
    width = first;
    height = second;
  }

  if( !len || width <= 0 || height <= 0 )
    Pike_error("This is not a XBM image!\n");

  /* Every value but the last is at least a digit and a comma. */
  count = ((size_t)width + bits - 1) / bits;
  if( count > (b.len + 1) / 2 / height )
    Pike_error("Too little data in XBM image.\n");

  push_int( width );
  push_int( height );
  push_object( clone_object( image_program, 2 ) );
  dest = ((struct image*)get_storage(Pike_sp[-1].u.object,
                                     image_program))->img;

  for(y=0; y<height; y++)
  {
    INT32 value = 0;
    for(x=0; x<width; x++)
    {
      if( !(x % bits) )
      {
        do
          len = get_word( &b, &word );
        while( len && (*word == ',' || *word == '\'' || *word == '\\') );
        value = parse_number( word, len );
        if( value < 0 )
          Pike_error("Illegal or missing data in XBM image.\n");
      }
      if( value & (1 << (x % bits)) )
        dest->r = dest->g = dest->b = 255;
      dest++;
    }
  }
}

static struct pike_string *save_xbm( struct image *i, struct pike_string *name )
{
  struct byte_buffer buf;
  char size[32];
  int x, y, first=-1;

#define ccat( X )   buffer_memcpy(&buf, X, (sizeof(X)-sizeof("")))

#define cname()  do{                                          \
      if(name)                                                \
        buffer_memcpy( &buf, name->str, name->len );          \
      else                                                    \
        ccat( "image" );                                      \
   } while(0)                                                 \

#define OUTPUT_BYTE(X) do{                                              \
      if(!++first)                                                      \
        snprintf( size, sizeof(size), " 0x%02x", (X) );                 \
      else                                                              \
        snprintf( size, sizeof(size), ",%s0x%02x", (first%12?" ":"\n "), (X) ); \
      (X)=0;                                                            \
      buffer_add_str( &buf, size );                                     \
  } while(0)

  buffer_init(&buf);
  ccat( "#define ");  cname();  ccat( "_width " );
  snprintf( size, sizeof(size), "%"PRINTPIKEINT"d\n", i->xsize );
  buffer_add_str( &buf, size );

  ccat( "#define ");  cname();  ccat( "_height " );
  snprintf( size, sizeof(size), "%"PRINTPIKEINT"d\n", i->ysize );
  buffer_add_str( &buf, size );

  ccat( "static char " );  cname();  ccat( "_bits[] = {\n" );

  for(y=0; y<i->ysize; y++)
  {
    rgb_group *p = i->img+y*i->xsize;
    int next_byte = 0;
    for(x=0; x<i->xsize; x++)
    {
      if((p->r || p->g || p->b ))
        next_byte |= (1<<(x%8));
      if((x % 8) == 7)
        OUTPUT_BYTE( next_byte );
      p++;
    }
    if(i->xsize%8)
      OUTPUT_BYTE( next_byte );
  }
  ccat( "};\n" );
  return buffer_finish_pike_string(&buf);
}



/*! @decl object decode(string data)
 *!
 *! Decodes a XBM image. The bits that are set, which usually are
 *! shown as black, are white in the returned image, and the other ones
 *! are black. Use @[_decode] to get other colors.
 *!
 *! Both the current format and the older X10 format, with 16 bit
 *! values, are supported.
 *!
 *! @note
 *!   Throws upon error in data.
 */
static void image_xbm_decode( INT32 args )
{
  struct pike_string *data;
  get_all_args( NULL, args, "%n", &data );
  load_xbm( data );
  stack_pop_n_elems_keep_top( args );
}


/*! @decl mapping _decode(string data)
 *! @decl mapping _decode(string data, mapping options)
 *!
 *! Decodes a XBM image to a mapping.
 *!
 *! @param options
 *!   @mapping
 *!     @member array(int) "fg"
 *!       Foreground color, as an array of red, green and blue. Default
 *!       is black.
 *!     @member array(int) "bg"
 *!       Background color. Default is white.
 *!     @member int(0..1) "invert"
 *!       Swap the foreground and the background.
 *!   @endmapping
 *!
 *! @returns
 *!   @mapping
 *!     @member Image.Image "image"
 *!       The image, in the given colors. If neither @expr{"fg"@} nor
 *!       @expr{"bg"@} is given, it's the same as from @[decode], or the
 *!       inverse of it with @expr{"invert"@}.
 *!     @member Image.Image "alpha"
 *!       The same as from @[decode], i.e. white for the foreground. It's
 *!       not changed by @expr{"invert"@}.
 *!   @endmapping
 *!
 *! @note
 *!   Throws upon error in data.
 */


static struct pike_string *param_fg;
static struct pike_string *param_bg;
static struct pike_string *param_invert;

/* Get a color from the options. Returns 0 if it isn't there. */
static int get_color( struct mapping *options, struct pike_string *name,
                      const char *what, rgb_group *color )
{
  struct svalue *v = low_mapping_string_lookup( options, name );
  int ele;
  if( !v || UNSAFE_IS_ZERO( v ) )
    return 0;
  if( TYPEOF(*v) != PIKE_T_ARRAY || v->u.array->size != 3 )
    Pike_error("Wrong type for %s. Should be array(int(0..255))"
               " with 3 elements\n", what);
  for( ele=0; ele<3; ele++ )
  {
    struct svalue *c = ITEM(v->u.array) + ele;
    if( TYPEOF(*c) != PIKE_T_INT || c->u.integer < 0 || c->u.integer > 255 )
      Pike_error("Wrong type for %s. Should be array(int(0..255))"
                 " with 3 elements\n", what);
  }
  color->r = (COLORTYPE)ITEM(v->u.array)[0].u.integer;
  color->g = (COLORTYPE)ITEM(v->u.array)[1].u.integer;
  color->b = (COLORTYPE)ITEM(v->u.array)[2].u.integer;
  return 1;
}

static void image_xbm__decode( INT32 args )
{
  rgb_group fg = {0,0,0}, bg = {255,255,255};
  int invert=0, colors=0;
  struct pike_string *data;
  struct image *src, *dst;
  ptrdiff_t n;
  get_all_args( NULL, args, "%n", &data );

  if (args>1)
  {
    struct mapping *options;
    struct svalue *v;
    if (TYPEOF(Pike_sp[1-args]) != PIKE_T_MAPPING)
      Pike_error("Image.XBM._decode: illegal argument 2\n");
    options = Pike_sp[1-args].u.mapping;

    colors = get_color( options, param_fg, "foreground", &fg );
    colors |= get_color( options, param_bg, "background", &bg );
    v = low_mapping_string_lookup( options, param_invert );
    invert = v && !UNSAFE_IS_ZERO( v );
  }

  push_static_text( "alpha" );
  load_xbm( data );
  push_static_text( "image" );

  if( !colors && !invert )
    push_svalue( Pike_sp-2 );
  else
  {
    if( !colors )
    {
      fg.r = fg.g = fg.b = 255;
      bg.r = bg.g = bg.b = 0;
    }
    if( invert )
    {
      rgb_group tmp = fg;
      fg = bg;
      bg = tmp;
    }
    src = get_storage( Pike_sp[-2].u.object, image_program );
    push_int( src->xsize );
    push_int( src->ysize );
    push_object( clone_object( image_program, 2 ) );
    dst = get_storage( Pike_sp[-1].u.object, image_program );
    for( n = (ptrdiff_t)src->xsize * src->ysize; n--; )
      dst->img[n] = src->img[n].r ? fg : bg;
  }

  f_aggregate_mapping(4);
  stack_pop_n_elems_keep_top( args );
}




/*! @decl string encode(object image)
 *! @decl string encode(object image, mapping options)
 *!
 *! Encodes a XBM image.
 *!
 *! The @tt{options@} argument may be a mapping
 *! containing zero or more encoding options.
 *!
 *! @pre{
 *!    normal options:
 *!        "name":"xbm_image_name"
 *!            The name of the XBM. Defaults to 'image'
 *!    @}
 */

static struct pike_string *param_name;
void image_xbm_encode( INT32 args )
{
  struct image *img = NULL;
  struct pike_string *name = NULL, *buf;
  if (!args)
    Pike_error("Image.XBM.encode: too few arguments\n");

  if (TYPEOF(Pike_sp[-args]) != PIKE_T_OBJECT ||
      !(img=get_storage(Pike_sp[-args].u.object,image_program)))
    Pike_error("Image.XBM.encode: illegal argument 1\n");

  if (!img->img)
    Pike_error("Image.XBM.encode: no image\n");

  if (args>1)
  {
    if (TYPEOF(Pike_sp[1-args]) != PIKE_T_MAPPING)
      Pike_error("Image.XBM.encode: illegal argument 2\n");

    push_svalue(Pike_sp+1-args);
    ref_push_string(param_name);
    f_index(2);
    if(TYPEOF(Pike_sp[-1]) == PIKE_T_STRING)
    {
      if(Pike_sp[-1].u.string->size_shift)
        Pike_error("The name of the image must be a normal non-wide string (sorry, not my fault)\n");
      name = Pike_sp[-1].u.string;
    }
    pop_stack();
  }

  buf = save_xbm( img, name );
  pop_n_elems(args);
  push_string( buf );
}


static struct program *image_encoding_xbm_program=NULL;
void init_image_xbm(void)
{
  ADD_FUNCTION( "_decode", image_xbm__decode,
		tFunc(tStr tOr(tVoid,tMapping),tMap(tStr,tObj)), 0);
  ADD_FUNCTION( "decode", image_xbm_decode, tFunc(tStr,tObj), 0);
  ADD_FUNCTION( "encode", image_xbm_encode,
		tFunc(tObj tOr(tVoid,tMapping),tStr), 0);
  param_name=make_shared_string("name");
  param_fg=make_shared_string("fg");
  param_bg=make_shared_string("bg");
  param_invert=make_shared_string("invert");
}

void exit_image_xbm(void)
{
   free_string(param_name);
   free_string(param_fg);
   free_string(param_bg);
   free_string(param_invert);
}

/*! @endmodule
 */

/*! @endmodule
 */
