/*
|| This file is part of Pike. For copyright information see COPYRIGHT.
|| Pike is distributed under GPL, LGPL and MPL. See the file COPYING
|| for more information.
*/

#include "global.h"
#include "image_machine.h"
#include <math.h>

#include "pike_macros.h"
#include "object.h"
#include "module_support.h"
#include "interpret.h"
#include "svalue.h"
#include "pike_threads.h"
#include "mapping.h"
#include "pike_error.h"
#include "stralloc.h"
#include "builtin_functions.h"

#include "image.h"
#include "colortable.h"
#include "bignum.h"

#ifdef HAVE_NETINET_IN_H
#include <netinet/in.h>
#endif


#define sp Pike_sp

extern struct program *image_colortable_program;
extern struct program *image_program;

#define STRING(X) static struct pike_string *PIKE_CONCAT(s_, X)
#include "psd_constant_strings.h"
#undef STRING

/*! @module Image
 */

/*! @module _PSD
 *!
 *!   Support for the Adobe Photoshop PSD file format.
 *!
 *! @seealso
 *!   @[Image.PSD]
 */

struct buffer
{
  size_t len;
  unsigned char *str;
};

static unsigned int psd_read_uint( struct buffer *from )
{
  unsigned int res;
  if(from->len < 4)
    Pike_error("Not enough space for 4 bytes (uint32)\n");
  res = from->str[0]<<24|from->str[1]<<16|from->str[2]<<8|from->str[3];
  from->str += 4;
  from->len -= 4;
  return res;
}

static int psd_read_int( struct buffer *from )
{
  return (int)psd_read_uint( from );
}

static unsigned short psd_read_ushort( struct buffer *from )
{
  unsigned short res;
  if(from->len < 2)
    Pike_error("Not enough space for 2 bytes (uint16)\n");
  res = from->str[0]<<8 | from->str[1];
  from->str += 2;
  from->len -= 2;
  return res;
}

static int psd_read_short( struct buffer *from )
{
  return (short)psd_read_ushort( from );
}

static unsigned char psd_read_uchar( struct buffer *from )
{
  unsigned char res = 0;
  if(from->len)
  {
    res = from->str[0];
    from->str++;
    from->len--;
  }
  return res;
}

/* Lengths are 64 bits in some places in PSB files. */
static size_t psd_read_length( struct buffer *from, int is_64bit )
{
  if( is_64bit && psd_read_uint( from ) )
    Pike_error("Too large block in PSD file.\n");
  return psd_read_uint( from );
}

static char *psd_read_data( struct buffer * from, size_t len )
{
  char *res;
  if( from->len < len )
    Pike_error("Not enough space for %lu bytes\n", (unsigned long)len);
  res = (char *)from->str;
  from->str += len;
  from->len -= len;
  return res;
}

/* Reads a block that starts with its length. */
static struct buffer psd_read_block( struct buffer *data, int is_64bit )
{
  struct buffer res;
  res.len = psd_read_length( data, is_64bit );
  res.str = (unsigned char *)psd_read_data( data, res.len );
  return res;
}

static struct buffer psd_read_pstring( struct buffer *data )
{
  struct buffer res;
  res.len = psd_read_uchar( data );
  res.str = (unsigned char *)psd_read_data( data, res.len );
  return res;
}

enum image_mode
{
  Bitmap = 0,
  Greyscale = 1,
  Indexed = 2,
  RGB = 3,
  CMYK = 4,
  Multichannel = 7,
  Duotone = 8,
  Lab = 9,
};


/* The most channels an image can have according to the specification,
 * and some more for the masks in the layers. */
#define MAX_CHANNELS 60

struct psd_image
{
  int version;          /* 1 for PSD and 2 for PSB. */
  int transparency;     /* The first extra channel is the alpha. */
  unsigned short num_channels;
  unsigned int rows;
  unsigned int columns;
  unsigned int compression;
  unsigned short depth;
  enum image_mode mode;
  struct buffer color_data;
  struct buffer resource_data;
  struct buffer layer_data;
  struct buffer image_data;


  struct layer *first_layer;
};

struct channel_info
{
  short id;
  struct buffer data;
};

struct layer
{
  struct layer *next;
  struct layer *prev;
  int top;
  int left;
  int right;
  int bottom;

  int mask_top;
  int mask_left;
  int mask_right;
  int mask_bottom;
  unsigned int mask_default_color;
  unsigned int mask_flags;

  unsigned int opacity;
  unsigned int num_channels;
  unsigned int clipping;
  unsigned int flags;
  unsigned int section;
  struct channel_info channel_info[MAX_CHANNELS];
  struct buffer mode;
  struct buffer extra_data;
  struct buffer name;
  struct buffer unicode_name;
};

/* The keys of the blocks that have a 64 bit length in PSB files. */
static int has_64bit_length( const unsigned char *key )
{
  static const char keys[][5] = {
    "LMsk", "Lr16", "Lr32", "Layr", "Mt16", "Mt32", "Mtrn", "Alph",
    "FMsk", "lnk2", "FEid", "FXid", "PxSD",
  };
  size_t i;
  for( i=0; i<NELEM(keys); i++ )
    if( !memcmp( key, keys[i], 4 ) )
      return 1;
  return 0;
}

/* Reads a block of additional layer information. Returns zero if there
 * are no more. */
static int psd_read_extra_block( struct buffer *src, int version,
                                 unsigned char **key, struct buffer *data )
{
  int is_64bit;
  if( src->len < 12 || src->str[0] != '8' || src->str[1] != 'B' )
    return 0;
  *key = src->str + 4;
  is_64bit = version == 2 && has_64bit_length( *key );
  psd_read_data( src, 8 );
  if( src->len < (size_t)(is_64bit? 8 : 4) )
    return 0;
  data->len = psd_read_length( src, is_64bit );
  if( data->len > src->len )
    return 0;
  data->str = (unsigned char *)psd_read_data( src, data->len );
  return 1;
}

static void decode_layer_extra_data( struct layer *layer, int version )
{
  struct buffer tmp = layer->extra_data;
  struct buffer tmp2;
  unsigned char *key;
  size_t pad;

  if( !tmp.len )
    return;

  tmp2 = psd_read_block( &tmp, 0 );
  if( tmp2.len )
  {
    layer->mask_top    = psd_read_int( &tmp2 );
    layer->mask_left   = psd_read_int( &tmp2 );
    layer->mask_bottom = psd_read_int( &tmp2 );
    layer->mask_right  = psd_read_int( &tmp2 );
    layer->mask_default_color = psd_read_uchar( &tmp2 );
    layer->mask_flags = psd_read_uchar( &tmp2 );
  }
  psd_read_block( &tmp, 0 ); /* Layer blending ranges data */
  layer->name = psd_read_pstring( &tmp );

  /* The name is padded to a multiple of 4 bytes. */
  pad = 3 - (layer->name.len & 3);
  if( pad > tmp.len )
    return;
  psd_read_data( &tmp, pad );
  while( psd_read_extra_block( &tmp, version, &key, &tmp2 ) )
  {
    if( (!memcmp( key, "lsct", 4 ) || !memcmp( key, "lsdk", 4 )) &&
        tmp2.len >= 4 )
      layer->section = psd_read_uint( &tmp2 );
    else if( !memcmp( key, "luni", 4 ) )
      layer->unicode_name = tmp2;
    if( tmp2.len & 1 )
      psd_read_uchar( &tmp );
  }
}

static void decode_layers( struct psd_image *dst, struct buffer *src )
{
  int count;
  struct layer *layer = NULL;

  if( src->len < 2 )
    return;

  count = psd_read_short( src );

  if( count < 0 )
  {
    count = -count;
    dst->transparency = 1;
  }
  if( !count )
    return;

  while( count-- )
  {
    unsigned int cnt;
    layer = xcalloc( sizeof( struct layer ), 1);
    layer->next = dst->first_layer;
    if(dst->first_layer) dst->first_layer->prev = layer;
    dst->first_layer = layer;
    layer->top = psd_read_int( src );
    layer->left = psd_read_int( src );
    layer->bottom = psd_read_int( src );
    layer->right = psd_read_int( src );
    layer->num_channels = psd_read_ushort( src );
    if (layer->num_channels > MAX_CHANNELS)
      Pike_error("Cannot process layers with more than %d channels "
                 "(PSD claims to have: %d).\n",
                 MAX_CHANNELS, layer->num_channels);

    for(cnt=0; cnt<layer->num_channels; cnt++)
    {
      layer->channel_info[cnt].id = psd_read_ushort(src);
      layer->channel_info[cnt].data.len =
        psd_read_length(src, dst->version == 2);
    }
    psd_read_uint( src ); /* '8BIM' */
    layer->mode.len = 4;
    layer->mode.str = (unsigned char *)psd_read_data( src, 4 );
    layer->opacity = psd_read_uchar( src );
    layer->clipping = psd_read_uchar( src );
    layer->flags = psd_read_uchar( src );
    psd_read_uchar( src ); /* filler byte */
    layer->extra_data = psd_read_block( src, 0 );
    decode_layer_extra_data( layer, dst->version );
  }
  while(layer->next)
    layer = layer->next;
  /* Now process the layer channel data.. */
  while(layer)
  {
    unsigned int i;
    for(i=0; i<layer->num_channels; i++)
    {
      layer->channel_info[i].data.str=
        (unsigned char *)psd_read_data(src,layer->channel_info[i].data.len);
    }
    layer = layer->prev;
  }
}

static void decode_layers_and_masks( struct psd_image *dst,
                                     struct buffer *src )
{
  struct buffer data;
  unsigned char *key;

  if(!src->len)
    return;

  data = psd_read_block( src, dst->version == 2 );
  if( data.len )
  {
    decode_layers( dst, &data );
    return;
  }

  /* Files with 16 or 32 bits per channel have the layers in a block
   * after the global layer mask instead. */
  if( src->len < 4 )
    return;
  psd_read_block( src, 0 );
  while( psd_read_extra_block( src, dst->version, &key, &data ) )
  {
    size_t pad = (4 - (data.len & 3)) & 3;
    if( !memcmp( key, "Lr16", 4 ) || !memcmp( key, "Lr32", 4 ) ||
        !memcmp( key, "Layr", 4 ) )
    {
      decode_layers( dst, &data );
      return;
    }
    if( pad > src->len )
      return;
    psd_read_data( src, pad );
  }
}

/* Unpacks one line of PackBits data. Missing data becomes zero. */
static void unpack_line( unsigned char *src, size_t len,
                         unsigned char *dst, size_t left )
{
  while( len > 1 && left )
  {
    size_t n = *src++;
    len--;
    if( n < 128 )
    {
      n = MINIMUM( MINIMUM( n+1, len ), left );
      memcpy( dst, src, n );
      src += n;
      len -= n;
    }
    else if( n > 128 )
    {
      n = MINIMUM( 257-n, left );
      memset( dst, *src++, n );
      len--;
    }
    else
      continue;
    dst += n;
    left -= n;
  }
  memset( dst, 0, left );
}

/* Undoes the prediction in a line of ZIP compressed data. */
static void undo_prediction( unsigned char *line, int w, int depth,
                             unsigned char *tmp )
{
  int x;
  switch( depth )
  {
    case 8:
      for( x=1; x<w; x++ )
        line[x] += line[x-1];
      break;
    case 16:
      for( x=1; x<w; x++ )
      {
        unsigned int v = ((line[x*2]<<8)|line[x*2+1]) +
          ((line[x*2-2]<<8)|line[x*2-1]);
        line[x*2] = v>>8;
        line[x*2+1] = v;
      }
      break;
    case 32:
      /* The most significant bytes of all pixels are first. */
      for( x=1; x<w*4; x++ )
        line[x] += line[x-1];
      memcpy( tmp, line, (size_t)w*4 );
      for( x=0; x<w; x++ )
      {
        line[x*4] = tmp[x];
        line[x*4+1] = tmp[x+w];
        line[x*4+2] = tmp[x+w*2];
        line[x*4+3] = tmp[x+(size_t)w*3];
      }
      break;
  }
}

/* Converts a line to 8 bits per pixel. */
static void convert_line( unsigned char *src, unsigned char *dst, int w,
                          int depth, int is_color )
{
  int x;
  switch( depth )
  {
    case 1:
      for( x=0; x<w; x++ )
        dst[x] = (src[x>>3] & (0x80>>(x&7)))? 0 : 255;
      break;
    case 8:
      memcpy( dst, src, w );
      break;
    case 16:
      for( x=0; x<w; x++ )
        dst[x] = (((src[x*2]<<8)|src[x*2+1])*255U + 32767) / 65535;
      break;
    case 32:
      for( x=0; x<w; x++ )
      {
        union { unsigned INT32 i; float f; } u;
        double v;
        u.i = ((unsigned INT32)src[x*4]<<24)|(src[x*4+1]<<16)|
          (src[x*4+2]<<8)|src[x*4+3];
        v = u.f;
        if( !(v > 0.0) )        /* Also NaN. */
          v = 0.0;
        else if( v > 1.0 )
          v = 1.0;
        else if( is_color )     /* The colors are linear. */
          v = v <= 0.0031308? v*12.92 : 1.055*pow( v, 1/2.4 ) - 0.055;
        dst[x] = (unsigned char)(v*255.0 + 0.5);
      }
      break;
  }
}

/* Decodes the planes first to first+count-1 to a string with 8 bits
 * per pixel, and pushes it. ZIP compressed data must be inflated
 * already. */
static void push_planes( struct buffer src, int compression, int depth,
                         int version, INT_TYPE w, INT_TYPE h, int planes,
                         int first, int count, int is_color )
{
  struct pike_string *res;
  unsigned char *dst, *line, *tmp;
  size_t linelen, y, lines, skip;
  int entry = version == 2? 4 : 2;

  if( w <= 0 || h <= 0 || w > 300000 || h > 300000 || planes <= 0 )
    Pike_error("Malformed Photoshop PSD file.\n");
  if( depth != 1 && depth != 8 && depth != 16 && depth != 32 )
    Pike_error("Unsupported depth (%d)!\n", depth);
  if( (INT64)w*h*count > 0x7fffffff )
    Pike_error("Too large image.\n");

  linelen = depth == 1? ((size_t)w+7)/8 : (size_t)w*(depth/8);
  lines = (size_t)h*count;
  skip = (size_t)h*first;

  switch( compression )
  {
    case 1:
      if( src.len/entry < (unsigned INT64)h*planes )
        Pike_error("Not enough space for %ld line lengths.\n",
                   (long)h*planes);
      break;
    case 0:
    case 2:
    case 3:
      if( src.len/linelen < skip+lines )
        Pike_error("Not enough data in string for this channel\n");
      break;
    default:
      Pike_error("Unsupported compression (%d)!\n", compression);
  }

  line = xalloc( linelen*2 );
  tmp = line + linelen;
  res = begin_shared_string( (size_t)w*lines );
  dst = (unsigned char *)res->str;

  if( compression == 1 )
  {
    struct buffer lengths = src;
    size_t pos = (size_t)h*planes*entry;
    for( y=0; y<skip+lines; y++ )
    {
      size_t len = lengths.str[y*entry]<<8|lengths.str[y*entry+1];
      if( entry == 4 )
        len = len<<16|lengths.str[y*4+2]<<8|lengths.str[y*4+3];
      if( len > src.len-pos )
        len = src.len-pos;
      if( y >= skip )
      {
        unpack_line( src.str+pos, len, line, linelen );
        convert_line( line, dst, w, depth, is_color );
        dst += w;
      }
      pos += len;
    }
  }
  else
  {
    src.str += skip*linelen;
    for( y=0; y<lines; y++ )
    {
      memcpy( line, src.str, linelen );
      if( compression == 3 )
        undo_prediction( line, w, depth, tmp );
      convert_line( line, dst, w, depth, is_color );
      src.str += linelen;
      dst += w;
    }
  }
  free( line );
  push_string( end_shared_string( res ) );
}

/* The number of planes with colors. */
static int color_planes( int mode, int channels )
{
  switch( mode )
  {
    case Bitmap:
    case Greyscale:
    case Indexed:
    case Duotone:
      return 1;
    case RGB:
    case Lab:
      return 3;
    case CMYK:
      return 4;
    case Multichannel:
      return channels >= 3? 3 : 1;
  }
  Pike_error("Unsupported color mode (%d)!\n", mode);
  return 0;
}

static unsigned char lab_gamma( double v )
{
  if( v <= 0.0 ) return 0;
  if( v >= 1.0 ) return 255;
  v = v <= 0.0031308? v*12.92 : 1.055*pow( v, 1/2.4 ) - 0.055;
  return (unsigned char)(v*255.0 + 0.5);
}

static double lab_inverse( double t )
{
  return t > 6.0/29? t*t*t : (t - 4.0/29)*(108.0/841);
}

static void lab_to_rgb( rgb_group *dst, int L, int a, int b )
{
  double y = (L*100/255.0 + 16)/116;
  /* The white point is D50. */
  double X = 0.96422*lab_inverse( y + (a-128)/500.0 );
  double Y = lab_inverse( y );
  double Z = 0.82521*lab_inverse( y - (b-128)/200.0 );
  dst->r = lab_gamma(  3.1338561*X - 1.6168667*Y - 0.4906146*Z );
  dst->g = lab_gamma( -0.9787684*X + 1.9161415*Y + 0.0334540*Z );
  dst->b = lab_gamma(  0.0719453*X - 0.2289914*Y + 1.4052427*Z );
}

/* Converts planes with 8 bits per pixel, after each other in s, to an
 * image, and pushes it. */
static void push_planes_image( struct pike_string *s, INT_TYPE w, INT_TYPE h,
                               int mode, int planes, struct pike_string *ct )
{
  struct object *io;
  unsigned char *p0, *p1, *p2, *p3;
  rgb_group *dst;
  size_t n, len = (size_t)w*h;

  if( w <= 0 || h <= 0 || s->len/w/h < planes )
    Pike_error("Not enough data in string for this channel\n");
  if( mode == Indexed && ct->len < 256*3 )
    Pike_error("Not enough data in color table.\n");

  push_int( w ); push_int( h );
  io = clone_object( image_program, 2 );
  push_object( io );
  dst = ((struct image*)get_storage(io,image_program))->img;

  p0 = (unsigned char *)s->str;
  p1 = p0 + (planes > 1? len : 0);
  p2 = p0 + (planes > 2? len*2 : 0);
  p3 = p0 + (planes > 3? len*3 : 0);

  for( n=0; n<len; n++, dst++ )
    switch( mode )
    {
      case CMYK:
        /* Stored inverted, so that 255 is no ink. */
        dst->r = (p0[n]*p3[n] + 127)/255;
        dst->g = (p1[n]*p3[n] + 127)/255;
        dst->b = (p2[n]*p3[n] + 127)/255;
        break;
      case Lab:
        lab_to_rgb( dst, p0[n], p1[n], p2[n] );
        break;
      case Indexed:
        dst->r = ((unsigned char *)ct->str)[p0[n]];
        dst->g = ((unsigned char *)ct->str)[p0[n]+256];
        dst->b = ((unsigned char *)ct->str)[p0[n]+512];
        break;
      default:
        dst->r = p0[n];
        dst->g = p1[n];
        dst->b = p2[n];
        break;
    }
}

/*! @decl string(8bit) ___decode_plane(int width, int height, @
 *!                                    string(8bit) source, @
 *!                                    int|void depth, int|void version, @
 *!                                    int(0..1)|void is_color)
 *!
 *! Decodes the data of one channel of a layer to a string with one byte
 *! per pixel.
 *!
 *! @param source
 *!   The channel data, starting with the 16 bit compression type. If
 *!   it is 2 or 3 (ZIP), the rest of the data must be inflated already.
 *!
 *! @param depth
 *!   The number of bits per channel. The default is 8.
 *!
 *! @param version
 *!   1 for PSD files (default) and 2 for PSB files.
 *!
 *! @param is_color
 *!   Set for colors, as opposed to alpha and masks. Only makes a
 *!   difference with 32 bits per channel, where colors are linear.
 *!
 *! @seealso
 *!   @[___planes_to_image], @[___decode_image_channel]
 */
static void f_decode_plane( INT32 args )
{
  INT_TYPE w, h, depth = 8, version = 1, is_color = 0;
  struct pike_string *s;
  struct buffer b;
  int compression;

  get_all_args( NULL, args, "%i%i%n.%i%i%i",
                &w, &h, &s, &depth, &version, &is_color );
  b.str = (unsigned char *)s->str;
  b.len = s->len;
  compression = psd_read_ushort( &b );
  push_planes( b, compression, depth, version, w, h, 1, 0, 1, is_color );
  stack_pop_n_elems_keep_top( args );
}

/*! @decl Image.Image ___planes_to_image(int width, int height, int mode, @
 *!                                      string(8bit) planes, @
 *!                                      string(8bit) ct)
 *!
 *! Makes an image of planes with one byte per pixel.
 *!
 *! @param mode
 *!   Color mode, ie one of the constants @[Bitmap], @[Greyscale] etc.
 *!
 *! @param planes
 *!   The planes with colors after each other.
 *!
 *! @param ct
 *!   Palette with 256 red, 256 green and 256 blue values. Only used if
 *!   the mode is @[Indexed].
 */
static void f_planes_to_image( INT32 args )
{
  INT_TYPE w, h, mode;
  struct pike_string *s, *ct;
  int planes;

  get_all_args( NULL, args, "%i%i%i%n%n", &w, &h, &mode, &s, &ct );
  if( w <= 0 || h <= 0 )
    Pike_error("Malformed Photoshop PSD file.\n");
  planes = color_planes( mode, (int)MINIMUM( s->len/w/h, 56 ) );
  push_planes_image( s, w, h, mode, planes, ct );
  stack_pop_n_elems_keep_top( args );
}

/*! @decl Image.Image ___decode_image_channel(int width, int height, @
 *!                                           string(8bit) source, @
 *!                                           int|void depth, @
 *!                                           int|void version)
 *!
 *! Decodes the data of one channel of a layer to a grey image. The
 *! arguments are the same as for @[___decode_plane].
 */
static void f_decode_image_channel( INT32 args )
{
  INT_TYPE w, h, depth = 8, version = 1;
  struct pike_string *s;

  get_all_args( NULL, args, "%i%i%n.%i%i", &w, &h, &s, &depth, &version );
  push_int( w );
  push_int( h );
  ref_push_string( s );
  push_int( depth );
  push_int( version );
  f_decode_plane( 5 );
  s = sp[-1].u.string;
  push_planes_image( s, w, h, Greyscale, 1, s );
  stack_pop_n_elems_keep_top( args+1 );
}

/*! @decl Image.Image ___decode_image_data(int width, int height, @
 *!                                        int d, int m, @
 *!                                        int c, string(8bit) s, @
 *!                                        string(8bit) ct, @
 *!                                        int|void depth, @
 *!                                        int|void version)
 *!
 *! Decodes the data of the merged image.
 *!
 *! @param d
 *!   Number of channels.
 *!
 *! @param m
 *!   Color mode, ie one of the constants @[Bitmap], @[Greyscale] etc.
 *!
 *! @param c
 *!   Compression type. If it is 2 or 3 (ZIP), @[s] must be inflated
 *!   already.
 *!
 *! @param s
 *!   Image data.
 *!
 *! @param ct
 *!   Palette with 256 red, 256 green and 256 blue values. Only used if
 *!   the mode is @[Indexed].
 *!
 *! @param depth
 *!   The number of bits per channel. The default is 8.
 *!
 *! @param version
 *!   1 for PSD files (default) and 2 for PSB files.
 */
static void f_decode_image_data( INT32 args )
{
  INT_TYPE w, h, c, d, m, depth = 8, version = 1;
  struct pike_string *s, *ct;
  struct buffer b;
  int planes;

  get_all_args( NULL, args, "%i%i%i%i%i%n%n.%i%i",
                &w,&h,&d,&m,&c,&s,&ct,&depth,&version);

  planes = color_planes( m, d );
  if( d < planes )
    Pike_error("Too few channels in PSD file.\n");
  b.str = (unsigned char *)s->str;
  b.len = s->len;
  push_planes( b, c, depth, version, w, h, d, 0, planes, 1 );
  push_planes_image( sp[-1].u.string, w, h, m, planes, ct );
  stack_pop_n_elems_keep_top( args+1 );
}

/*! @decl Image.Image|zero ___decode_image_alpha(int width, int height, @
 *!                                              int d, int m, @
 *!                                              int c, string(8bit) s, @
 *!                                              int|void depth, @
 *!                                              int|void version)
 *!
 *! Decodes the first extra channel of the merged image to a grey image.
 *! The arguments are the same as for @[___decode_image_data].
 *!
 *! @returns
 *!   Zero if there are no extra channels.
 */
static void f_decode_image_alpha( INT32 args )
{
  INT_TYPE w, h, c, d, m, depth = 8, version = 1;
  struct pike_string *s;
  struct buffer b;
  int planes;

  get_all_args( NULL, args, "%i%i%i%i%i%n.%i%i",
                &w,&h,&d,&m,&c,&s,&depth,&version);

  planes = color_planes( m, d );
  if( d <= planes )
  {
    pop_n_elems( args );
    push_int( 0 );
    return;
  }
  b.str = (unsigned char *)s->str;
  b.len = s->len;
  push_planes( b, c, depth, version, w, h, d, planes, 1, 0 );
  s = sp[-1].u.string;
  push_planes_image( s, w, h, Greyscale, 1, s );
  stack_pop_n_elems_keep_top( args+1 );
}

/*! @decl void ___remove_matte(Image.Image image, Image.Image alpha)
 *!
 *! Photoshop blends the merged image with white where it's
 *! transparent. This undoes that. The image is modified, unless it has
 *! colors that show that it wasn't blended with white.
 */
static void f_remove_matte( INT32 args )
{
  struct object *io, *ao;
  struct image *i, *a;
  rgb_group *d, *s;
  size_t n, len;

  get_all_args( NULL, args, "%o%o", &io, &ao );
  if( !(i = get_storage( io, image_program )) ||
      !(a = get_storage( ao, image_program )) ||
      !i->img || !a->img || i->xsize != a->xsize || i->ysize != a->ysize )
    Pike_error("Invalid image object\n");

  len = (size_t)i->xsize*i->ysize;
  d = i->img;
  s = a->img;
  for( n=0; n<len; n++ )
  {
    /* Allow for rounding. */
    int white = 255 - s[n].r - 2;
    if( d[n].r < white || d[n].g < white || d[n].b < white )
      break;
  }
  if( n == len )
    for( n=0; n<len; n++ )
    {
      int alpha = s[n].r;
      if( alpha && alpha < 255 )
      {
#define UNBLEND(C) do {                                                 \
          int v = ((d[n].C + alpha - 255)*255 + alpha/2)/alpha;         \
          d[n].C = v < 0? 0 : v > 255? 255 : v;                         \
        } while(0)
        UNBLEND(r);
        UNBLEND(g);
        UNBLEND(b);
#undef UNBLEND
      }
    }
  pop_n_elems( args );
}

static void free_image( struct psd_image *i )
{
  while(i->first_layer)
  {
    struct layer *t = i->first_layer;
    i->first_layer = t->next;
    free(t);
  }
}

static struct psd_image low_psd_decode( struct buffer *b, int version )
{
  struct psd_image i;
  ONERROR err;
  memset(&i, 0, sizeof(i));
  SET_ONERROR( err, free_image, &i );
  i.version = version;
  i.num_channels = psd_read_ushort( b );
  i.rows = psd_read_uint( b );
  i.columns = psd_read_uint( b );
  i.depth = psd_read_ushort( b );
  i.mode = psd_read_ushort( b );
  i.color_data = psd_read_block( b, 0 );
  i.resource_data = psd_read_block( b, 0 );
  i.layer_data = psd_read_block( b, version == 2 );
  /* The merged image may be missing. */
  if( b->len >= 2 )
    i.compression = psd_read_ushort( b );
  i.image_data = *b;
  decode_layers_and_masks( &i, &i.layer_data );
  UNSET_ONERROR( err );
  return i;
}

void push_buffer( struct buffer *b )
{
  push_string( make_shared_binary_string( (char *)b->str, b->len ) );
}

void push_layer( struct layer  *l)
{
  unsigned int i;
  struct svalue *osp = sp;
  ref_push_string( s_top );           push_int( l->top );
  ref_push_string( s_left );          push_int( l->left );
  ref_push_string( s_right );         push_int( l->right );
  ref_push_string( s_bottom );        push_int( l->bottom );
  ref_push_string( s_mask_top );      push_int( l->mask_top );
  ref_push_string( s_mask_left );     push_int( l->mask_left );
  ref_push_string( s_mask_right );    push_int( l->mask_right );
  ref_push_string( s_mask_bottom );   push_int( l->mask_bottom );
  ref_push_string( s_mask_flags );    push_int( l->mask_flags );
  ref_push_string( s_mask_default_color ); push_int( l->mask_default_color );
  ref_push_string( s_opacity );       push_int( l->opacity );
  ref_push_string( s_clipping );      push_int( l->clipping );
  ref_push_string( s_flags );         push_int( l->flags );
  ref_push_string( s_mode );          push_buffer( &l->mode );
  ref_push_string( s_extra_data );    push_buffer( &l->extra_data );
  ref_push_string( s_name );          push_buffer( &l->name );
  if( l->unicode_name.str )
  {
    ref_push_string( s_unicode_name );
    push_buffer( &l->unicode_name );
  }
  ref_push_string( s_section );       push_int( l->section );
  ref_push_string( s_channels );
  BEGIN_AGGREGATE_ARRAY(10);
  for( i = 0; i<l->num_channels; i++ )
  {
    DO_AGGREGATE_ARRAY(120);
    ref_push_string( s_id );
    push_int( l->channel_info[i].id );
    ref_push_string( s_data );
    push_buffer( &l->channel_info[i].data );
    f_aggregate_mapping( 4 );
  }
  END_AGGREGATE_ARRAY;
  f_aggregate_mapping((INT32)(sp - osp));
}


static void decode_resources( struct buffer *b );
void push_psd_image( struct psd_image *i )
{
  struct svalue *osp = sp;
  struct layer *l;
  ref_push_string( s_version ); push_int( i->version );
  ref_push_string( s_transparency ); push_int( i->transparency );
  ref_push_string( s_channels ); push_int( i->num_channels );
  ref_push_string( s_height ); push_int( i->rows );
  ref_push_string( s_width );  push_int( i->columns );
  ref_push_string( s_compression ); push_int( i->compression );
  ref_push_string( s_depth ); push_int( i->depth );
  ref_push_string( s_mode ); push_int( i->mode );
  ref_push_string( s_color_data ); push_buffer( &i->color_data );
  ref_push_string( s_resources ); decode_resources( &i->resource_data );
  ref_push_string( s_image_data ); push_buffer( &i->image_data );
  ref_push_string( s_layers );
  l = i->first_layer;
  BEGIN_AGGREGATE_ARRAY(10);
  while( l )
  {
    DO_AGGREGATE_ARRAY(120);
    push_layer( l );
    l = l->next;
  }
  END_AGGREGATE_ARRAY;
  f_aggregate_mapping((INT32)(sp - osp));
}

static void decode_resources( struct buffer *b )
{
  struct mapping *m = allocate_mapping( 8 );
  struct svalue *osp;
  push_mapping( m );
  osp = Pike_sp;

  while( b->len > 11 )
  {
    char  *signature = psd_read_data( b, 4 );

    int id;
    struct buffer data;
    struct buffer name;

    /* Non-photoshop software may use another identifier and
       still be compatible with the Adobe PSD file format specification.
       FIXME? */
    if( signature[0] != '8' ||  signature[1] != 'B' ||
        signature[2] != 'I' ||  signature[3] != 'M' )
      break;

    id = psd_read_short( b );
    name = psd_read_pstring( b );
    if( !(name.len & 1) ) psd_read_uchar( b );
    data = psd_read_block( b, 0 );

    if( data.len & 1 ) psd_read_uchar( b );

    switch( id )
    {
      case 0x03f0: /* caption */
	{
	  struct buffer b = psd_read_pstring( &data );
	  push_static_text( "caption" );
	  push_buffer( &b );
	}
	break;

      case 0x0400: /* layer state info */
	push_static_text( "active_layer" );
	push_int( psd_read_short( &data ) );
	break;
      case 0x0408: /* guides */
	push_static_text( "guides" );
	{
	  int i,num_guides;
          /* Version and the size of the grid. */
          psd_read_data( &data, 12 );
          num_guides = psd_read_int( &data );

          if( num_guides < 0 || data.len != (size_t)num_guides * 5 )
	  {
	    f_aggregate( 0 );
	    break;
	  }
          BEGIN_AGGREGATE_ARRAY(10);
	  for (i=0; i<num_guides; i++)
	  {
            /* The position is in 1/32 pixels. */
            int p = psd_read_int( &data ) / 32;
            int h = psd_read_uchar( &data );
            push_static_text( "pos" );      push_int( p );
	    push_static_text( "vertical" ); push_int( !h );
	    f_aggregate_mapping( 4 );
            DO_AGGREGATE_ARRAY(120);
	  }
          END_AGGREGATE_ARRAY;
	}
	break;
      case 0x040b: /* URL */
        /* Not a pascal string, in contrast to the caption. */
        push_static_text( "url" );
        push_buffer( &data );
	break;
      case 0x03ed: /* res. info. */
	push_static_text( "resinfo" );

	push_static_text( "hres" );       push_int(psd_read_int( &data ) );
	push_static_text( "hres_unit" );  push_int(psd_read_short( &data ) );
	push_static_text( "width_unit" ); push_int(psd_read_short( &data ) );

	push_static_text( "vres" );       push_int(psd_read_int( &data ) );
	push_static_text( "vres_unit" );  push_int(psd_read_short( &data ) );
	push_static_text( "height_unit" );push_int(psd_read_short( &data ) );

	f_aggregate_mapping( 12 );
	break;

      case 0x03fc: /* Declared completely obsolete by Adobe */
      case 0x03ff:
      case 0x0403:
	break;

      case 0x03e8: /* Photoshop 2.0. Obsolete! */
	/* 5*int16  channels, rows, columns, depth, mode */

      case 0x03e9: /* Machintosh print manager print info record. */

      case 0x03eb: /* Photoshop 2.0. Obsolete! Indexed color table */

      case 0x03ee:
        /* Names of alpha channels as a series of pascal strings */

      case 0x03ef: /* DisplayInfo structure */

      case 0x03f1: /* Border information */
	/* Contains a fixed-number for the border width and an int16 for the
	   border units (1=inches, 2=cm, 3=points, 4=picas, 5=columns) */

      case 0x03f2: /* Background color. */

      case 0x03f3: /* Print flags */
	/* A series of one byte boolean values for
	   labels, crop marks, color bars, registration marks, negative, flip
	   interpolate and caption */

      case 0x03f4: /* Grayscale and multichannel halftoning information. */
      case 0x03f5: /* Color halftoning information. */
      case 0x03f6: /* Duotone halftoning information. */
      case 0x03f7: /* Grayscale and multichannel transfer functions. */
      case 0x03f8: /* Color transfer functions. */
      case 0x03f9: /* Duotone transfer functions. */
      case 0x03fa: /* Duotone image information. */
      case 0x03fb: /* Two bytes for the effective black and white values
		      for the dot range. */
      case 0x03fd: /* EPS options */
      case 0x03fe: /* Quick Mask information. 2 bytes containing Quick Mask
		      channel ID. One byte boolean indicating whether the
		      mask was initially empty. */
      case 0x0401: /* Working path */
      case 0x0402: /* Layers group information. 2 bytes per layer containing a
		      group ID for the dragging groups. */
      case 0x0404: /* IPTC-NAA record */
      case 0x0405: /* Image mode for raw format files. */
      case 0x0406: /* JPEG quality */
      case 0x040A: /* Copyright flag */
      case 0x0bb7: /* Name of clipping path */
      case 0x2710: /* Print flags information .
		      2 bytes version (=1), 1 byte center crop marks,
		      1 zeroed byte, 4 bytes bleed width value,
		      2 bytes bleed width scale. */
      default:
	if ((id >= 0x07d0) && (id <= 0x0bb6)) {
	  /* Path information */
	}
	push_int( id );
	push_buffer( &data );
	break;
    }
    if( Pike_sp - osp == 2 )
    {
      mapping_insert( m, Pike_sp-2, Pike_sp-1 );
      pop_n_elems( 2 );
    }
  }
}

/*! @decl mapping(string:mixed) ___decode(string(8bit) psd_data)
 *!
 *! Splits a PSD file into its parts, without decoding the images.
 *!
 *! @returns
 *!   The same mapping as @[Image.PSD.__decode] returns, except that each
 *!   layer is a mapping:
 *!   @mapping
 *!     @member int "top"
 *!     @member int "left"
 *!     @member int "right"
 *!     @member int "bottom"
 *!       The area of the layer in the image. @expr{"right"@} and
 *!       @expr{"bottom"@} are the first positions outside of it.
 *!     @member int "mask_top"
 *!     @member int "mask_left"
 *!     @member int "mask_right"
 *!     @member int "mask_bottom"
 *!       The area of the layer mask. It's relative to the layer if bit 0
 *!       in @expr{"mask_flags"@} is set, and otherwise to the image.
 *!     @member int "mask_flags"
 *!     @member int "mask_default_color"
 *!     @member int(0..255) "opacity"
 *!     @member int "flags"
 *!     @member string "mode"
 *!     @member int "section"
 *!       The same as the variables in @[Image.PSD.Layer].
 *!     @member int "clipping"
 *!       1 if the layer is clipped to the shape of the layer below, and
 *!       otherwise 0.
 *!     @member string "name"
 *!       The old kind of name, in the character set of the system that
 *!       the file was written on.
 *!     @member string "unicode_name"
 *!       The number of characters as a 32 bit integer, followed by the
 *!       name in UTF-16. Only included if it's in the file.
 *!     @member string "extra_data"
 *!       All data about the layer after the flags.
 *!     @member array(mapping(string:int|string)) "channels"
 *!       The channels of the layer.
 *!       @mapping
 *!         @member int "id"
 *!           @int
 *!             @value -3
 *!               The layer mask, if there is a vector mask too.
 *!             @value -2
 *!               The layer mask, combined with the vector mask.
 *!             @value -1
 *!               The transparency.
 *!             @value 0
 *!               Red, or the first color in other color modes.
 *!             @value 1
 *!               Green, or the second color.
 *!             @value 2
 *!               Blue, or the third color.
 *!             @value 3
 *!               Black in CMYK images.
 *!           @endint
 *!         @member string "data"
 *!           The compression type as a 16 bit integer, followed by the
 *!           pixels.
 *!       @endmapping
 *!   @endmapping
 *!
 *! @seealso
 *!   @[Image.PSD.__decode]
 */
static void image_f_psd___decode( INT32 args )
{
  struct pike_string *s;
  struct buffer b;
  get_all_args( NULL, args, "%n", &s );
  if(args > 1)
    pop_n_elems( args-1 );
  if(s->len < 26+4+4+4 ) /* header+color mode+image res+layers */
    Pike_error("This is not a Photoshop PSD file (too short)\n");
  if(s->str[0] != '8' || s->str[1] != 'B'
     || s->str[2] != 'P'  || s->str[3] != 'S' )
    Pike_error("This is not a Photoshop PSD file (invalid signature)\n");
  if(s->str[4] || (s->str[5] != 1 && s->str[5] != 2))
    Pike_error("This is not a Photoshop PSD file (invalid version)\n");

  b.len = s->len-12;
  b.str = (unsigned char *)s->str+12;
  {
    ONERROR onerr;
    struct psd_image i = low_psd_decode( &b, s->str[5] );
    SET_ONERROR( onerr, free_image, &i );
    push_psd_image( &i );
    UNSET_ONERROR( onerr );
    free_image( &i );
    stack_swap();
    pop_stack();
  }
}

/*! @decl void __apply_cmap(Image.Image io, string(8bit) cmap)
 *!
 *! Replaces the color indices in a grey image with the colors in a
 *! palette. The image is modified.
 *!
 *! @param cmap
 *!   Palette with 256 red, 256 green and 256 blue values.
 */
static void f_apply_cmap( INT32 args )
{
  struct object *io;
  struct image *i;
  rgb_group *d;
  struct pike_string *cmap;
  int n;
  get_all_args( NULL, args, "%o%n", &io, &cmap );
  if(cmap->len < 256*3)
    Pike_error("Invalid colormap resource\n");
  if(!(i = get_storage( io, image_program )))
    Pike_error("Invalid image object\n");
  n = i->xsize * i->ysize;
  d = i->img;
  IMAGE_THREADS_ALLOW();
  while(n--)
  {
    int i = d->g;
    d->r = cmap->str[i];
    d->g = cmap->str[i+256];
    d->b = cmap->str[i+512];
    d++;
  }
  IMAGE_THREADS_DISALLOW();
}

static struct program *image_encoding_psd_program=NULL;
void init_image_psd(void)
{
  ADD_FUNCTION( "___decode", image_f_psd___decode, tFunc(tStr8,tMap(tStr,tMix)), 0);
  ADD_FUNCTION( "___decode_image_channel", f_decode_image_channel,tFunction,0);
  ADD_FUNCTION( "___decode_image_data", f_decode_image_data,tFunction,0);
  ADD_FUNCTION( "___decode_image_alpha", f_decode_image_alpha,tFunction,0);
  ADD_FUNCTION( "___decode_plane", f_decode_plane,tFunction,0);
  ADD_FUNCTION( "___planes_to_image", f_planes_to_image,tFunction,0);
  ADD_FUNCTION( "___remove_matte", f_remove_matte,tFunc(tObj tObj,tVoid),0);
  ADD_FUNCTION( "__apply_cmap", f_apply_cmap, tFunc(tObj tStr,tVoid), 0);

  /*! @decl constant Bitmap
   *! @decl constant Greyscale
   *! @decl constant Indexed
   *! @decl constant RGB
   *! @decl constant CMYK
   *! @decl constant Multichannel
   *! @decl constant Duotone
   *! @decl constant Lab
   *!
   *! The color modes.
   */
  add_integer_constant("Bitmap" , Bitmap, 0 );

  add_integer_constant("Greyscale" , Greyscale, 0 );

  add_integer_constant("Indexed" , Indexed, 0 );

  add_integer_constant("RGB" , RGB, 0 );

  add_integer_constant("CMYK" , CMYK, 0 );

  add_integer_constant("Multichannel" , Multichannel, 0 );

  add_integer_constant("Duotone" , Duotone, 0 );

  add_integer_constant("Lab" , Lab, 0 );

  /*! @decl constant LAYER_FLAG_PRESERVE_TRANSPARENCY
   *! @decl constant LAYER_FLAG_INVISIBLE
   *! @decl constant LAYER_FLAG_BIT4
   *! @decl constant LAYER_FLAG_NOPIX
   *!
   *! Bits in the flags of a layer. @[LAYER_FLAG_NOPIX] means that the
   *! pixels of the layer don't matter for how the image looks, which is
   *! normal for groups and adjustment layers.
   */
  add_integer_constant("LAYER_FLAG_PRESERVE_TRANSPARENCY", 0x01, 0 );

  add_integer_constant("LAYER_FLAG_INVISIBLE", 0x02, 0 );

  add_integer_constant("LAYER_FLAG_BIT4", 0x04, 0 );

  add_integer_constant("LAYER_FLAG_NOPIX", 0x10, 0 );

#define STRING(X) PIKE_CONCAT(s_, X) = \
  make_shared_binary_string(#X,sizeof( #X )-sizeof(""))
#include "psd_constant_strings.h"
#undef STRING
}


void exit_image_psd(void)
{
#define STRING(X) free_string(PIKE_CONCAT(s_, X))
#include "psd_constant_strings.h"
#undef STRING
}

/*! @endmodule
 */

/*! @endmodule
 */
