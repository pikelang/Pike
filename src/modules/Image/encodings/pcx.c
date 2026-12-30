/*
|| This file is part of Pike. For copyright information see COPYRIGHT.
|| Pike is distributed under GPL, LGPL and MPL. See the file COPYING
|| for more information.
*/

#include "global.h"
#include "image_machine.h"

#include "object.h"
#include "module_support.h"
#include "interpret.h"
#include "svalue.h"
#include "pike_threads.h"
#include "mapping.h"
#include "pike_error.h"
#include "stralloc.h"
#include "builtin_functions.h"
#include "operators.h"
#include "bignum.h"

#include "image.h"
#include "colortable.h"


#define sp Pike_sp

extern struct program *image_colortable_program;
extern struct program *image_program;

/*! @module Image
 */

/*! @module PCX
 *!
 *! PCX, standing for Personal Computer Exchange, is an image file
 *! format developed by the now-defunct ZSoft Corporation of Marietta,
 *! Georgia. It was the native file format for PC Paintbrush and
 *! became one of the first widely accepted DOS imaging standards,
 *! although it has since been succeeded by more sophisticated image
 *! formats, such as BMP, JPEG, and PNG. PCX files commonly stored
 *! palette-indexed images ranging from 2 or 4 colors to 16 and 256
 *! colors, although the format has been extended to record true-color
 *! (24-bit) images as well.
 */

struct buffer
{
  size_t len;
  char *str;
};

struct pcx_header /* All fields are little endian. */
{
  unsigned char manufacturer;
  unsigned char version;
  unsigned char rle_encoded;
  unsigned char bpp;
  unsigned short x1, y1;
  unsigned short x2, y2;
  unsigned short hdpi;
  unsigned short vdpi;
  unsigned char palette[48];
  unsigned char reserved;
  unsigned char planes;
  unsigned short bytesperline;
  unsigned short color;
  unsigned char filler[58];
};

unsigned char *get_chunk( struct buffer *b, unsigned int len )
{
  unsigned char *db;
  if(b->len < len)
    return 0;
  db = (unsigned char *)b->str;
  b->str+=len;
  b->len-=len;
  return db;
}

unsigned char get_char( struct buffer *b )
{
  if(b->len)
  {
    b->str++;
    b->len--;
    return b->str[-1];
  }
  return 0; /* This is acceptable for this application... */
}

#define SWAP_S(x) ((unsigned short)((((x)&0x00ff)<<8) | ((x)&0xff00)>>8))
#define SWAP_L(x) (SWAP_S((x)>>16)|SWAP_S((x)&0xffff)<<16)

struct rle_state
{
  unsigned int nitems;
  unsigned char value;
};

void get_rle_decoded_from_data( unsigned char *dest, struct buffer * source,
                                int nelems,
                                struct pcx_header *hdr,
                                struct rle_state *state )
{
  if(!hdr->rle_encoded)
  {
    unsigned char *c = get_chunk( source, nelems );
    if(c)
      memcpy( dest, c, nelems );
    else
      memset( dest, 0, nelems );
    return;
  }

  while (nelems--)
  {
    /* NB: There are files with runs of length zero. get_char() returns
     *     zero at the end of the data, i.e. a run of length one. */
    while(state->nitems == 0)
    {
      unsigned char nb;
      nb = get_char( source );
      if (nb < 0xc0) {
        state->nitems = 1;
        state->value = nb;
      } else {
        state->nitems = nb - 0xc0;
        state->value = get_char( source );
      }
    }
    state->nitems--;
    *(dest++)= state->value;
  }
}

/* alpha is NULL if there isn't a fourth plane. */
static void load_rgb_pcx( struct pcx_header *hdr, struct buffer *b,
                          rgb_group *dest, rgb_group *alpha )
{
  unsigned char *line = xalloc(hdr->bytesperline*hdr->planes);
  struct rle_state state;
  int width, height;
  int x, y;
  IMAGE_THREADS_ALLOW();
  state.nitems = 0;
  state.value = 0;
  width = hdr->x2 - hdr->x1 + 1;
  height = hdr->y2 - hdr->y1 + 1;

  for(y=0; y<height; y++)
  {
    get_rle_decoded_from_data(line, b,hdr->bytesperline*hdr->planes, hdr, &state);
    /* rrrr... ggg... bbb.. */
    for(x=0; x<width; x++)
    {
      dest->r = line[x];
      dest->g = line[x+hdr->bytesperline];
      (dest++)->b = line[x+hdr->bytesperline+hdr->bytesperline];
      if(alpha)
      {
        alpha->r = alpha->g = alpha->b = line[x+hdr->bytesperline*3];
        alpha++;
      }
    }
  }
  free(line);
  IMAGE_THREADS_DISALLOW();
}

/* Load an image with 24 or 32 bits per pixel in a single plane. The order
 * is blue, green, red and, with 32 bits, an unused byte. */
static void load_packed_rgb_pcx( struct pcx_header *hdr, struct buffer *b,
                                 rgb_group *dest )
{
  unsigned char *line = xalloc(hdr->bytesperline);
  struct rle_state state;
  int width, height;
  int x, y;
  IMAGE_THREADS_ALLOW();
  state.nitems = 0;
  state.value = 0;
  width = hdr->x2 - hdr->x1 + 1;
  height = hdr->y2 - hdr->y1 + 1;

  for(y=0; y<height; y++)
  {
    unsigned char *c = line;
    get_rle_decoded_from_data(line, b, hdr->bytesperline, hdr, &state);
    for(x=0; x<width; x++)
    {
      dest->b = c[0];
      dest->g = c[1];
      (dest++)->r = c[2];
      c += hdr->bpp >> 3;
    }
  }
  free(line);
  IMAGE_THREADS_DISALLOW();
}

/* The standard colors of CGA and EGA. */
static const rgb_group ega_palette[16] = {
  {0x00,0x00,0x00}, {0x00,0x00,0xaa}, {0x00,0xaa,0x00}, {0x00,0xaa,0xaa},
  {0xaa,0x00,0x00}, {0xaa,0x00,0xaa}, {0xaa,0x55,0x00}, {0xaa,0xaa,0xaa},
  {0x55,0x55,0x55}, {0x55,0x55,0xff}, {0x55,0xff,0x55}, {0x55,0xff,0xff},
  {0xff,0x55,0x55}, {0xff,0x55,0xff}, {0xff,0xff,0x55}, {0xff,0xff,0xff},
};

/* Get the palette for an image with at most 4 bits per pixel. */
static void get_header_palette( struct pcx_header *hdr, rgb_group *palette )
{
  int bits = hdr->bpp * hdr->planes;
  int width = hdr->x2 - hdr->x1 + 1;
  int height = hdr->y2 - hdr->y1 + 1;
  unsigned char *p = hdr->palette;
  /* The header doesn't have a palette in these versions. */
  int no_palette = hdr->version == 0 || hdr->version == 3;
  int i;

  if( bits == 1 )
  {
    /* The palette is often wrong in black and white images. */
    palette[0] = ega_palette[0];
    palette[1] = ega_palette[15];
    return;
  }

  /* PC Paintbrush stores the settings of the CGA hardware instead of
   * colors for CGA images. There is no flag for it, so look for a full CGA
   * screen where the last two colors are unset. */
  if( hdr->bpp == 2 && hdr->planes == 1 &&
      (no_palette ||
       (width == 320 && height == 200 &&
        !(p[6] | p[7] | p[8] | p[9] | p[10] | p[11]))) )
  {
    int cyan, bright;
    if( hdr->color && !no_palette )
    {
      /* PC Paintbrush IV and later. */
      cyan = p[4] <= p[5];
      bright = p[4] > 200 || p[5] > 200;
    }
    else
    {
      cyan = p[3] & 0x40;
      bright = p[3] & 0x20;
    }
    palette[0] = ega_palette[p[0]>>4];
    /* Green, red and brown, or cyan, magenta and white. */
    for( i=1; i<4; i++ )
      palette[i] = ega_palette[i*2 + !!cyan + (bright ? 8 : 0)];
    return;
  }

  if( no_palette )
    memcpy( palette, ega_palette, sizeof(ega_palette) );
  else
    for( i=0; i<16; i++ )
    {
      palette[i].r = p[i*3];
      palette[i].g = p[i*3+1];
      palette[i].b = p[i*3+2];
    }
}

/* Load an image with at most 4 bits per pixel, in one or more planes. */
static void load_low_palette_pcx( struct pcx_header *hdr, struct buffer *b,
                                  rgb_group *dest )
{
  unsigned char *line = xalloc(hdr->bytesperline*hdr->planes);
  struct rle_state state;
  rgb_group palette[16];
  int width, height;
  int x, y;
  get_header_palette( hdr, palette );
  IMAGE_THREADS_ALLOW();
  state.nitems = 0;
  state.value = 0;
  width = hdr->x2 - hdr->x1 + 1;
  height = hdr->y2 - hdr->y1 + 1;

  for(y=0; y<height; y++)
  {
    get_rle_decoded_from_data(line,b,hdr->bytesperline*hdr->planes,hdr,&state );
    for(x=0; x<width; x++)
    {
      int bit = x * hdr->bpp;
      int shift = 8 - hdr->bpp - (bit & 7);
      int mask = (1 << hdr->bpp) - 1;
      int pixel = 0, plane;
      /* The least significant plane is first. */
      for(plane=0; plane<hdr->planes; plane++)
        pixel |= ((line[(bit>>3) + plane*hdr->bytesperline] >> shift) & mask)
          << (plane*hdr->bpp);
      *(dest++) = palette[pixel];
    }
  }
  free(line);
  IMAGE_THREADS_DISALLOW();
}

static void load_palette_pcx( struct pcx_header *hdr, struct buffer *b,
                             rgb_group *dest)
{
  unsigned char *line = xalloc(hdr->bytesperline*hdr->planes);
  struct rle_state state;
  /* It's at the end of the 'file' */
  rgb_group * palette = (rgb_group *)(b->str+b->len-(256*3));
  int width, height;
  int x, y;
  IMAGE_THREADS_ALLOW();
  state.nitems = 0;
  state.value = 0;
  width = hdr->x2 - hdr->x1 + 1;
  height = hdr->y2 - hdr->y1 + 1;

  /* Don't use the palette as pixels if there is too little data. */
  b->len -= 256*3;
  if( b->len && ((unsigned char *)b->str)[b->len-1] == 0x0c )
    b->len--;

  for(y=0; y<height; y++)
  {
    get_rle_decoded_from_data(line,b,hdr->bytesperline*hdr->planes,hdr,&state );
    for(x=0; x<width; x++)
      *(dest++) = palette[line[x]];
  }
  free(line);
  IMAGE_THREADS_DISALLOW();
}

/* Pushes the image on the stack, followed by the alpha channel if there is
 * one. Returns the number of pushed objects. */
static int low_pcx_decode( struct pike_string *data )
{
  struct buffer b;
  rgb_group *dest, *alpha = NULL;
  struct pcx_header pcx_header;
  ptrdiff_t width, height;
  b.str = data->str;
  b.len = data->len;

  if(b.len < sizeof(struct pcx_header))
    Pike_error("There is not enough data available for this to be a PCX image\n");
  memcpy(&pcx_header, get_chunk(&b,sizeof(struct pcx_header)), sizeof(struct pcx_header));
#if PIKE_BYTEORDER == 4321
  pcx_header.x1 = SWAP_S(pcx_header.x1);
  pcx_header.x2 = SWAP_S(pcx_header.x2);
  pcx_header.y1 = SWAP_S(pcx_header.y1);
  pcx_header.y2 = SWAP_S(pcx_header.y2);
  pcx_header.bytesperline = SWAP_S(pcx_header.bytesperline);
  pcx_header.color = SWAP_S(pcx_header.color);
#endif

  /* NB: The reserved byte should be zero, but isn't always. */
  if((pcx_header.manufacturer != 10) || (pcx_header.rle_encoded & ~1))
    Pike_error("This is not a known type of PCX\n");

  if ((pcx_header.bpp != 8) && (pcx_header.bpp != 4) &&
      (pcx_header.bpp != 2) && (pcx_header.bpp != 1) &&
      (pcx_header.bpp != 24) && (pcx_header.bpp != 32)) {
    Pike_error("Unsupported bits per plane: %d\n", pcx_header.bpp);
  }

  if ((pcx_header.planes < 1) || (pcx_header.planes > 4)) {
    Pike_error("Unsupported number of planes: %d\n", pcx_header.planes);
  }

  if (pcx_header.x2 < pcx_header.x1)
  {
    /* Some programs store the width in x2 even if x1 isn't zero. */
    int bytes = ((pcx_header.x2 + 1) * pcx_header.bpp + 7) >> 3;
    if (pcx_header.bytesperline == bytes ||
        pcx_header.bytesperline == bytes + 1)
      pcx_header.x1 = 0;
  }

  width = pcx_header.x2 - pcx_header.x1 + 1;
  height = pcx_header.y2 - pcx_header.y1 + 1;
  if ((width <= 0) || (height <= 0)) {
    Pike_error("Unsupported PCX image.\n");
  }

  push_int64(width);
  push_int64(height);

  push_object( clone_object( image_program, 2 ) );
  dest = ((struct image*)get_storage( sp[-1].u.object, image_program ))->img;

  switch(pcx_header.bpp)
  {
   case 8:
     switch(pcx_header.planes)
     {
      case 1:
	if (pcx_header.bytesperline < width || b.len < 256 * 3)
	{
	  Pike_error("Malformed PCX Image.\n");
	}
        load_palette_pcx( &pcx_header, &b, dest );
        break;
      case 3:
      case 4:
        if (pcx_header.bytesperline < width)
          Pike_error("Malformed PCX Image.\n");

        if (pcx_header.planes == 4)
        {
          push_int64(width);
          push_int64(height);
          push_object( clone_object( image_program, 2 ) );
          alpha = ((struct image*)get_storage( sp[-1].u.object,
                                               image_program ))->img;
        }
        load_rgb_pcx( &pcx_header, &b, dest, alpha );
        break;
      default:
        Pike_error("Unsupported number of planes for %d bpp image: %d\n",
              pcx_header.bpp, pcx_header.planes);
     }
     break;
   case 1:
   case 2:
   case 4:
     if (pcx_header.bpp * pcx_header.planes > 4)
       Pike_error("Unsupported number of planes for %d bpp image: %d\n",
                  pcx_header.bpp, pcx_header.planes);
     if (pcx_header.bytesperline < (width * pcx_header.bpp + 7) >> 3)
       Pike_error("Malformed PCX Image.\n");
     load_low_palette_pcx( &pcx_header, &b, dest );
     break;
   case 24:
   case 32:
     if (pcx_header.planes != 1)
       Pike_error("Unsupported number of planes for %d bpp image: %d\n",
                  pcx_header.bpp, pcx_header.planes);
     if (pcx_header.bytesperline < width * (pcx_header.bpp >> 3))
       Pike_error("Malformed PCX Image.\n");
     load_packed_rgb_pcx( &pcx_header, &b, dest );
     break;
   default:
     Pike_error("Unsupported bits per plane: %d\n", pcx_header.bpp);
  }
  return alpha ? 2 : 1;
}


/*! @decl object decode(string data)
 *!
 *! Decodes a PCX image.
 *!
 *! Images with 1 to 4 bits per pixel, in one or more color planes, 8 bits
 *! per pixel with a palette, and 24 bits per pixel, with or without an
 *! alpha channel, are supported.
 *!
 *! @seealso
 *!   @[_decode]
 *!
 *! @note
 *!   Throws upon error in data.
 */
void image_pcx_decode( INT32 args )
{
  struct pike_string *data;
  get_all_args( NULL, args, "%n", &data );
  if( low_pcx_decode( data ) == 2 )
    pop_stack();
  stack_pop_n_elems_keep_top( args );
}


/*! @decl mapping _decode(string data)
 *!
 *! Decodes a PCX image to a mapping.
 *!
 *! @returns
 *!   @mapping
 *!     @member string "type"
 *!       @expr{"image/x-pcx"@}
 *!     @member Image.Image "image"
 *!       The decoded image.
 *!     @member Image.Image "alpha"
 *!       The alpha channel, if there is one.
 *!   @endmapping
 *!
 *! @note
 *!   Throws upon error in data.
 */
void image_pcx__decode( INT32 args )
{
  struct pike_string *data;
  int n;
  get_all_args( NULL, args, "%n", &data );
  n = low_pcx_decode( data );
  if( n == 2 )
  {
    stack_swap();
    push_static_text( "alpha" );
    stack_revroll( 3 );
  }
  push_static_text( "image" );
  stack_swap();
  push_static_text( "type" );
  push_static_text( "image/x-pcx" );
  f_aggregate_mapping( n*2 + 2 );
  stack_pop_n_elems_keep_top( args );
}



static struct pike_string *opt_raw,  *opt_dpy,  *opt_xdpy,  *opt_colortable,
                          *opt_ydpy,  *opt_xoffset, *opt_yoffset;
/*! @decl string encode(object image)
 *! @decl string encode(object image, mapping options)
 *! @decl string _encode(object image)
 *! @decl string _encode(object image, mapping options)
 *!
 *! Encodes a PCX image.  The _encode and the encode functions are identical.
 *!
 *! The @tt{options@} argument may be a mapping
 *! containing zero or more encoding options:
 *!
 *! @pre{
 *! normal options:
 *!     "raw":1
 *!         Do not RLE encode the image
 *!     "dpy":int
 *!     "xdpy":int
 *!     "ydpy":int
 *!         Image resolution (in pixels/inch, integer numbers).
 *!         "dpy" sets both directions. Default is 150
 *!     "xoffset":int
 *!     "yoffset":int
 *!         Image offset (not used by most programs, but gimp uses it)
 *!     "colortable":colortable object
 *!         Encode the image with this palette, 8 bits per pixel. It
 *!         must have 1 to 256 colors.
 *!         Default is a 24 bit truecolor image
 *! @}
 */

struct options
{
  int raw;
  int offset_x, offset_y;
  int hdpi, vdpi;
  struct neo_colortable *colortable;
};


/* RLE encode the string on the top of the stack. Runs don't continue
 * between the lines, which are line_len bytes in every color plane.
 */
static void rle_encode( ptrdiff_t line_len )
{
  struct pike_string *data;
  struct string_builder result;
  unsigned char value, *source;
  unsigned char nelems;
  ptrdiff_t i;
  data = sp[-1].u.string;
  init_string_builder( &result, 0 );

  source = (unsigned char *)data->str;
  for(i=0; i<data->len;)
  {
    value = *(source++);
    nelems = 1;
    i++;
    while( i<data->len && i%line_len && nelems<63 && *source == value)
    {
      nelems++;
      source++;
      i++;
    }
    if(nelems == 1 && value < 0xC0 )
      string_builder_putchar( &result, value );
    else
    {
      string_builder_putchar( &result, 0xC0 + nelems );
      string_builder_putchar( &result, value );
    }
  }
#if 0
  fprintf(stderr, "read: %d\n", source-(unsigned char*)data->str);
  fprintf(stderr, "RLE encode source len = %d;  dest len = %d\n",
          sp[-1].u.string->len, result.s->len );
#endif
  pop_stack();
  push_string( finish_string_builder( &result ));
}

static struct pike_string *encode_pcx_24( struct pcx_header *pcx_header,
                                          struct image *data,
                                          struct options *UNUSED(opts) )
{
  struct pike_string *b;
  int x, y;
  char *buffer;
  rgb_group *s;

  pcx_header->planes = 3;

  buffer = xalloc(data->xsize*data->ysize*3);
  push_string( make_shared_binary_string( (char *)pcx_header,
                                          sizeof(struct pcx_header) ) );

  s = data->img;
  for(y=0; y<data->ysize; y++)
  {
    unsigned char *line = (unsigned char *)buffer+y*data->xsize*3;
    for(x=0; x<data->xsize; x++)
    {
      line[x] = s->r;
      line[x+data->xsize] = s->g;
      line[x+data->xsize*2] = s->b;
      s++;
    }
  }
  push_string(make_shared_binary_string(buffer,data->xsize*data->ysize*3));
  free(buffer);

  if(pcx_header->rle_encoded)
    rle_encode( data->xsize );

  f_add( 2 );
  b = sp[-1].u.string;
  sp--;
  return b;
}


static struct pike_string *encode_pcx_8( struct pcx_header *pcx_header,
                                         struct image *data,
                                         struct options *opts )
{
  struct pike_string *b;
  char *buffer;

  pcx_header->planes = 1;
  buffer = xalloc(data->xsize*data->ysize);
  push_string( make_shared_binary_string( (char *)pcx_header,
                                          sizeof(struct pcx_header) ) );

  image_colortable_index_8bit_image( opts->colortable, data->img,
				     (unsigned char *)buffer,
				     data->xsize*data->ysize, data->xsize );
  push_string(make_shared_binary_string(buffer,data->xsize*data->ysize));
  free(buffer);

  if(pcx_header->rle_encoded)
    rle_encode( data->xsize );

  {
    char data[256*3+1];
    memset(data, 0x0c, 256*3+1);
    image_colortable_write_rgb(opts->colortable, (unsigned char *)data+1);
    push_string(make_shared_binary_string(data,256*3+1));
  }

  f_add( 3 );
  b = sp[-1].u.string;
  sp--;
  return b;
}

static struct pike_string *low_pcx_encode(struct image *data,struct options *opts)
{
  struct pcx_header pcx_header;
  pcx_header.x1 = opts->offset_x;
  pcx_header.x2 = opts->offset_x+data->xsize-1;
  pcx_header.y1 = opts->offset_y;
  pcx_header.y2 = opts->offset_y+data->ysize-1;
  pcx_header.hdpi = opts->hdpi;
  pcx_header.vdpi = opts->vdpi;
  pcx_header.bytesperline = data->xsize;
  pcx_header.rle_encoded = opts->raw?0:1;
  pcx_header.manufacturer = 10;
  pcx_header.version = 5;
  pcx_header.reserved = 0;
  pcx_header.bpp = 8;
  memset(pcx_header.palette, 0, 48);
  memset(pcx_header.filler, 0, 58);
  pcx_header.color = 1;
#if PIKE_BYTEORDER == 4321
  pcx_header.hdpi = SWAP_S(pcx_header.hdpi);
  pcx_header.vdpi = SWAP_S(pcx_header.vdpi);
  pcx_header.x1 = SWAP_S(pcx_header.x1);
  pcx_header.y1 = SWAP_S(pcx_header.y1);
  pcx_header.x2 = SWAP_S(pcx_header.x2);
  pcx_header.y2 = SWAP_S(pcx_header.y2);
  pcx_header.bytesperline = SWAP_S(pcx_header.bytesperline);
  pcx_header.color = SWAP_S(pcx_header.color);
#endif
  if(!opts->colortable)
    return encode_pcx_24( &pcx_header, data, opts );
  return encode_pcx_8( &pcx_header, data, opts );
}

static int parameter_int(struct svalue *map,struct pike_string *what,
                         INT32 *p)
{
   struct svalue *v;
   v=low_mapping_string_lookup(map->u.mapping,what);
   if (!v || TYPEOF(*v) != T_INT)
     return 0;
   *p=v->u.integer;
   return 1;
}

static int parameter_colortable(struct svalue *map,struct pike_string *what,
                                struct neo_colortable **p)
{
   struct svalue *v;
   v=low_mapping_string_lookup(map->u.mapping,what);
   if (!v || TYPEOF(*v) != T_OBJECT) return 0;
   if( !(*p = get_storage( v->u.object, image_colortable_program )))
     return 0;
   return 1;
}

void image_pcx_encode( INT32 args )
{
  struct options c;
  struct pike_string *res;
  struct object *i;
  struct image *img;

  get_all_args( NULL, args, "%o", &i );

  img = get_storage( i, image_program );
  if(!img || !img->img)
    SIMPLE_ARG_TYPE_ERROR("encode", 1, "Image.Image");

  memset(&c, 0, sizeof(c));
  c.hdpi = 150;
  c.vdpi = 150;
  c.raw = 0;
  c.offset_x = c.offset_y = 0;
  c.colortable = 0;
  if(args > 1)
  {
    int dpy;
    if(TYPEOF(sp[-args+1]) != T_MAPPING)
      Pike_error("Invalid argument 2 to Image.PCX.encode. Expected mapping.\n");
    parameter_int( sp-args+1, opt_raw, &c.raw );
    if(parameter_int( sp-args+1, opt_dpy, &dpy ))
      c.hdpi = c.vdpi = dpy;
    parameter_int( sp-args+1, opt_xdpy, &c.hdpi );
    parameter_int( sp-args+1, opt_ydpy, &c.vdpi );
    parameter_int( sp-args+1, opt_xoffset, &c.offset_x );
    parameter_int( sp-args+1, opt_yoffset, &c.offset_y );
    if(parameter_colortable( sp-args+1, opt_colortable, &c.colortable ))
    {
      ptrdiff_t colors = image_colortable_size( c.colortable );
      if(colors < 1 || colors > 256)
        Pike_error("The colortable must have 1 to 256 colors.\n");
    }
  }
  res = low_pcx_encode( img, &c );
  pop_n_elems( args );
  push_string( res );
}

static struct program *image_encoding_pcx_program=NULL;
void init_image_pcx( )
{
  ADD_FUNCTION( "_decode", image_pcx__decode,
                tFunc(tStr,tMap(tStr,tOr(tStr,tObj))), 0);
  ADD_FUNCTION( "decode", image_pcx_decode, tFunc(tStr,tObj), 0);
  ADD_FUNCTION( "encode", image_pcx_encode,
		tFunc(tObj tOr(tVoid,tMapping),tStr), 0);
  ADD_FUNCTION( "_encode", image_pcx_encode,
		tFunc(tObj tOr(tVoid,tMapping),tStr), 0);

  opt_raw=make_shared_string("raw");
  opt_dpy=make_shared_string("dpy");
  opt_xdpy=make_shared_string("xdpy");
  opt_ydpy=make_shared_string("ydpy");
  opt_xoffset=make_shared_string("xoffset");
  opt_colortable=make_shared_string("colortable");
  opt_yoffset=make_shared_string("yoffset");
}

void exit_image_pcx(void)
{
   free_string(opt_raw);
   free_string(opt_dpy);
   free_string(opt_xdpy);
   free_string(opt_ydpy);
   free_string(opt_xoffset);
   free_string(opt_colortable);
   free_string(opt_yoffset);
}

/*! @endmodule
 */

/*! @endmodule
 */
