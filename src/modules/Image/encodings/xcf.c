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
#include "bignum.h"
#include "pike_types.h"
#include "sprintf.h"

#include "image.h"
#include "colortable.h"


#define sp Pike_sp
#define fp Pike_fp

extern struct program *image_colortable_program;
extern struct program *image_program;

/*! @module Image
 */

/*! @module _XCF
 *!
 *! XCF is short for the eXperimental Computing Facility, and is
 *! the native image file format for the GNU Image Manipulation
 *! Program (aka the GIMP).
 *!
 *! This module has the low level parts of @[Image.XCF].
 */

#define TILE_WIDTH 64
#define TILE_HEIGHT 64

#define STRING(X) static struct pike_string *s_##X
#include "xcf_constant_strings.h"
#undef STRING


struct buffer
{
  struct pike_string *s;
  unsigned char *str;
  size_t len;
  int wide;             /* Pointers are 64 bits. */
};

struct substring
{
  struct pike_string *s;
  ptrdiff_t offset;
  ptrdiff_t len;
};

static struct program *substring_program;
#undef SS
#define SS(X) ((struct substring*)X->storage)

static void f_substring_cast( INT32 args )
{
  struct pike_string *type = sp[-args].u.string;
  pop_n_elems(args); /* type have at least one more reference. */

  if( type == literal_string_string )
  {
    struct substring *s = SS(fp->current_object);
    push_string( make_shared_binary_string( (((char *)s->s->str)+s->offset),
                                            s->len ) );
  }
  else
    push_undefined();
}

static void f_substring_index( INT32 args )
{
  ptrdiff_t i = sp[-1].u.integer;
  struct substring *s = SS(fp->current_object);
  pop_n_elems( args );

  if( i < 0 ) i = s->len + i;
  if( i < 0 || i >= s->len ) {
    Pike_error("Index out of bounds, %"PRINTPTRDIFFT"d > %ld\n", i, (long)s->len-1 );
  }
  push_int( ((unsigned char *)s->s->str)[s->offset+i] );
}

static void f_substring__sprintf( INT32 args )
{
  int x;
  struct substring *s = SS(fp->current_object);

  if (args != 2 )
    SIMPLE_WRONG_NUM_ARGS_ERROR("_sprintf",2);
  if (TYPEOF(sp[-2]) != T_INT)
    SIMPLE_ARG_TYPE_ERROR("_sprintf",0,"int");
  if (TYPEOF(sp[-1]) != T_MAPPING)
    SIMPLE_ARG_TYPE_ERROR("_sprintf",1,"mapping");
  x = sp[-2].u.integer;
  pop_n_elems( args );

  switch( x )
  {
   case 't':
     push_static_text("SubString");
     return;
   case 'O':
     push_static_text("SubString( %O /* [+%d .. %d] */ )" );
     ref_push_string(literal_string_string); f_substring_cast( 1 );

     push_int64( s->len );
     push_int64( s->offset );
     f_sprintf( 4 );
     return;
   default:
     push_int(0);
     return;
  }
}

static void f_substring_get_int( INT32 UNUSED(args) )
{
  struct substring *s = SS(fp->current_object);
  int res;
  unsigned char *p;
  int x = sp[-1].u.integer;
  if( x < 0 || x >= s->len>>2 )
    Pike_error("Index %d out of range.\n", x );

  p = ((unsigned char *)s->s->str) + s->offset + x*4;
  res = (p[0]<<24) | (p[1]<<16) | (p[2]<<8) | p[3];
  push_int( res );
}


static void f_substring_get_uint( INT32 UNUSED(args) )
{
  struct substring *s = SS(fp->current_object);
  unsigned int res;
  unsigned char *p;
  int x = sp[-1].u.integer;
  if( x < 0 || x >= s->len>>2 )
    Pike_error("Index %d out of range.\n", x );

  p = ((unsigned char *)s->s->str) + s->offset + x*4;
  res = (p[0]<<24) | (p[1]<<16) | (p[2]<<8) | p[3];
  push_int64( res );
}

static void f_substring_get_ushort( INT32 UNUSED(args) )
{
  struct substring *s = SS(fp->current_object);
  unsigned short res;
  unsigned char *p;
  int x = sp[-1].u.integer;
  if( x < 0 || x >= s->len>>1 )
    Pike_error("Index %d out of range.\n", x );

  p = ((unsigned char *)s->s->str) + s->offset + x*2;
  res = (p[0]<<8) | p[1];
  push_int( res );
}

static void f_substring_get_short( INT32 UNUSED(args) )
{
  struct substring *s = SS(fp->current_object);
  short res;
  unsigned char *p;
  int x = sp[-1].u.integer;
  if( x < 0 || x >= s->len>>1 )
    Pike_error("Index %d out of range.\n", x );

  p = ((unsigned char *)s->s->str) + s->offset + x*2;
  res = (p[0]<<8) | p[1];
  push_int( res );
}

static void push_substring( struct pike_string *s,
                            ptrdiff_t offset,
                            ptrdiff_t len )
{
  struct object *o = clone_object( substring_program, 0 );
  struct substring *ss = SS(o);
  ss->s = s;
  s->refs++;
  ss->offset = offset;
  ss->len = len;
  push_object( o );
}

static void free_substring(struct object *UNUSED(o))
{
  if( SS(fp->current_object)->s )
    free_string( SS(fp->current_object)->s );
}


typedef enum
{
  PROP_END = 0,
  PROP_COLORMAP = 1,
  PROP_ACTIVE_LAYER = 2,
  PROP_ACTIVE_CHANNEL = 3,
  PROP_SELECTION = 4,
  PROP_FLOATING_SELECTION = 5,
  PROP_OPACITY = 6,
  PROP_MODE = 7,
  PROP_VISIBLE = 8,
  PROP_LINKED = 9,
  PROP_PRESERVE_TRANSPARENCY = 10,
  PROP_APPLY_MASK = 11,
  PROP_EDIT_MASK = 12,
  PROP_SHOW_MASK = 13,
  PROP_SHOW_MASKED = 14,
  PROP_OFFSETS = 15,
  PROP_COLOR = 16,
  PROP_COMPRESSION = 17,
  PROP_GUIDES = 18,
  PROP_RESOLUTION = 19,
  PROP_TATTOO = 20,
  PROP_PARASITES = 21,
  PROP_UNIT = 22,
  PROP_PATHS = 23,
  PROP_USER_UNIT = 24,
  PROP_VECTORS = 25,
  PROP_TEXT_LAYER_FLAGS = 26,
  PROP_LOCK_CONTENT = 28,
  PROP_GROUP_ITEM = 29,
  PROP_ITEM_PATH = 30,
  PROP_GROUP_ITEM_FLAGS = 31,
  PROP_LOCK_POSITION = 32,
  PROP_FLOAT_OPACITY = 33,
  PROP_COLOR_TAG = 34,
  PROP_COMPOSITE_MODE = 35,
  PROP_COMPOSITE_SPACE = 36,
  PROP_BLEND_SPACE = 37,
  PROP_FLOAT_COLOR = 38
} property_type;


typedef enum
{
  RGB = 0,
  GRAY = 1,
  INDEXED = 2,
} image_type;

typedef enum
{
  Red,
  Green,
  Blue,
  Gray,
  Indexed,
  Auxillary
} channel_type;

typedef enum
{
  RGB_GIMAGE,
  RGBA_GIMAGE,
  GRAY_GIMAGE,
  GRAYA_GIMAGE,
  INDEXED_GIMAGE,
  INDEXEDA_GIMAGE
} layer_type;


/* The values in the file. The first ones are from before GIMP 2.10, and
 * have replacements that work in a slightly different way. */
typedef enum
{
  NORMAL_MODE,
  DISSOLVE_MODE,
  BEHIND_MODE,
  MULTIPLY_MODE,
  SCREEN_MODE,
  OVERLAY_MODE,
  DIFFERENCE_MODE,
  ADDITION_MODE,
  SUBTRACT_MODE,
  DARKEN_ONLY_MODE,
  LIGHTEN_ONLY_MODE,
  HUE_MODE,
  SATURATION_MODE,
  COLOR_MODE,
  VALUE_MODE,
  DIVIDE_MODE,
  DODGE_MODE,
  BURN_MODE,
  HARDLIGHT_MODE,
  SOFTLIGHT_MODE,
  GRAIN_EXTRACT_MODE,
  GRAIN_MERGE_MODE,
  COLOR_ERASE_MODE,

  /* GIMP 2.10 and later. */
  NEW_OVERLAY_MODE,
  LCH_HUE_MODE,
  LCH_CHROMA_MODE,
  LCH_COLOR_MODE,
  LCH_LIGHTNESS_MODE,
  NEW_NORMAL_MODE,
  NEW_BEHIND_MODE,
  NEW_MULTIPLY_MODE,
  NEW_SCREEN_MODE,
  NEW_DIFFERENCE_MODE,
  NEW_ADDITION_MODE,
  NEW_SUBTRACT_MODE,
  NEW_DARKEN_ONLY_MODE,
  NEW_LIGHTEN_ONLY_MODE,
  NEW_HUE_MODE,
  NEW_SATURATION_MODE,
  NEW_COLOR_MODE,
  NEW_VALUE_MODE,
  NEW_DIVIDE_MODE,
  NEW_DODGE_MODE,
  NEW_BURN_MODE,
  NEW_HARDLIGHT_MODE,
  NEW_SOFTLIGHT_MODE,
  NEW_GRAIN_EXTRACT_MODE,
  NEW_GRAIN_MERGE_MODE,
  VIVID_LIGHT_MODE,
  PIN_LIGHT_MODE,
  LINEAR_LIGHT_MODE,
  HARD_MIX_MODE,
  EXCLUSION_MODE,
  LINEAR_BURN_MODE,
  LUMA_DARKEN_ONLY_MODE,
  LUMA_LIGHTEN_ONLY_MODE,
  LUMINANCE_MODE,
  NEW_COLOR_ERASE_MODE,
  ERASE_MODE,
  MERGE_MODE,
  SPLIT_MODE,
  PASS_THROUGH_MODE,
  REPLACE_MODE,
} LayerModeEffects;

typedef enum
{
  COMPOSITE_UNION = 1,
  COMPOSITE_CLIP_TO_BACKDROP = 2,
  COMPOSITE_CLIP_TO_LAYER = 3,
  COMPOSITE_INTERSECTION = 4,
} composite_mode;

typedef enum
{
  SPACE_RGB_LINEAR = 1,
  SPACE_RGB_NON_LINEAR = 2,
  SPACE_LAB = 3,
  SPACE_RGB_PERCEPTUAL = 4,
} color_space;


typedef enum
{
  COMPRESS_NONE = 0,
  COMPRESS_RLE = 1,
  COMPRESS_ZLIB = 2,
  COMPRESS_FRACTAL = 3,
} compression_type;

struct property
{
  int type;
  struct buffer data;
  struct property *next;
};

static unsigned int read_uint( struct buffer *from )
{
  unsigned int res;
  if(from->len < 4)
    Pike_error("Not enough space for 4 bytes (uint32)\n");
  res = (from->str[0]<<24)|(from->str[1]<<16)|(from->str[2]<<8)|from->str[3];
  from->str += 4;
  from->len -= 4;
  return res;
}

static int xcf_read_int( struct buffer *from )
{
  return (int)read_uint( from );
}

/* Pointers are 64 bits in version 11 and later. */
static size_t read_offset( struct buffer *from )
{
  size_t high;
  if( !from->wide )
    return read_uint( from );
  high = read_uint( from );
#if SIZEOF_CHAR_P > 4
  return high<<32 | read_uint( from );
#else
  if( high )
    Pike_error("Too large XCF file.\n");
  return read_uint( from );
#endif
}

static char *read_data( struct buffer *from, size_t len )
{
  char *res;
  if( from->len < len )
    Pike_error("Not enough space for %lu bytes\n", (unsigned long)len);
  res = (char *)from->str;
  from->str += len;
  from->len -= len;
  return res;
}

static struct buffer read_string( struct buffer *data )
{
  struct buffer res = *data;
  res.len = xcf_read_int( data );
  res.str = (unsigned char *)read_data( data, res.len );
  if(res.len > 0)  res.len--;  /* len includes ending \0 */
  if(!res.str)
    Pike_error("String read failed\n");
  return res;
}

static struct property read_property( struct buffer * data )
{
  struct property res;
  res.type = read_uint( data );
  res.data = *data;
  if(res.type == PROP_COLORMAP)
  {
    unsigned int foo;
    read_uint(data); /* bogus 'len'... */
    foo = read_uint( data );
    if( foo > 256 )
      Pike_error("Too many colors in the palette.\n");
    res.data.len = foo*3;
    res.data.str = (unsigned char *)read_data( data,foo*3 );
  } else {
    res.data.len = read_uint( data );
    res.data.str = (unsigned char *)read_data( data,res.data.len );
  }
  res.data.wide = data->wide;
  res.next = NULL;
  return res;
}


struct tile
{
  struct tile *next;
  struct buffer data;
};

struct level
{
  unsigned int width;
  unsigned int height;

  struct tile *first_tile;
};

struct hierarchy
{
  unsigned int width;
  unsigned int height;
  unsigned int bpp;
  struct level level;
};


struct channel
{
  struct channel *next;
  unsigned int width;
  unsigned int height;
  struct buffer name;
  struct hierarchy image_data;
  struct property *first_property;
};

struct layer_mask
{
  unsigned int width;
  unsigned int height;
  struct buffer name;
  struct hierarchy image_data;
  struct property *first_property;
};

struct layer
{
  struct layer *next;
  unsigned int width;
  unsigned int height;
  int type;
  struct buffer name;
  struct hierarchy image_data;
  struct property *first_property;
  struct layer_mask *mask;
};

struct gimp_image
{
  unsigned int width;
  unsigned int height;
  int type;
  int version;
  int precision;
  struct property *first_property;
  struct layer *first_layer;      /* OBS: In reverse order! */
  struct channel *first_channel;      /* OBS: In reverse order! */
};



static void free_level( struct level *l )
{
  struct tile *t;
  while( (t = l->first_tile) )
  {
    l->first_tile = t->next;
    free(t);
  }
}

static void free_layer_mask( struct layer_mask *l )
{
  struct property *p;

  while( (p = l->first_property) )
  {
    l->first_property = p->next;
    free(p);
  }
  free_level( &l->image_data.level );
}


static void free_layer( struct layer *l )
{
  struct property *p;

  while( (p = l->first_property) )
  {
    l->first_property = p->next;
    free(p);
  }
  if(l->mask)
  {
    free_layer_mask( l->mask );
    free( l->mask );
  }
  free_level( &l->image_data.level );
}

static void free_channel( struct channel *l )
{
  struct property *p;

  while( (p = l->first_property) )
  {
    l->first_property = p->next;
    free(p);
  }
  free_level( &l->image_data.level );
}


static void free_image( struct gimp_image *i )
{
  struct property *p;
  struct layer *l;
  struct channel *c;
  while( (p = i->first_property) )
  {
    i->first_property = p->next;
    free(p);
  }
  while( (l = i->first_layer) )
  {
    i->first_layer = l->next;
    free_layer( l );
    free( l );
  }
  while( (c = i->first_channel) )
  {
    i->first_channel = c->next;
    free_channel(c);
    free(c);
  }
}

static struct level read_level( struct buffer *buff,
                                struct buffer *initial )
{
  struct level res;
  ONERROR err;
  size_t offset;
  unsigned INT64 left;
  struct tile *last_tile = NULL;
  memset(&res, 0, sizeof(res));
  res.width = read_uint( buff );
  res.height = read_uint( buff );

  /* There is no use for more tiles than this. */
  left = (((unsigned INT64)res.width + TILE_WIDTH-1)/TILE_WIDTH) *
    (((unsigned INT64)res.height + TILE_HEIGHT-1)/TILE_HEIGHT);

  SET_ONERROR( err, free_level, &res );
  while( left-- && (offset = read_offset( buff )) )
  {
    struct buffer ob = *initial;
    struct tile *tile;
    read_data( &ob, offset );
    tile = ALLOC_STRUCT(tile);
    if(last_tile)
      last_tile->next = tile;
    last_tile = tile;
    if(!res.first_tile)
      res.first_tile = tile;
    tile->data = ob;
    tile->next = NULL;
  }
  UNSET_ONERROR( err );
  return res;
}

static struct hierarchy read_hierarchy( struct buffer *buff,
                                        struct buffer *initial )
{
  struct hierarchy res;
  size_t offset;
  struct buffer ob;

  memset(&res, 0, sizeof(res));
  res.width = read_uint( buff );
  res.height = read_uint( buff );
  res.bpp = read_uint( buff );
  offset = read_offset( buff );
  ob = *initial;
  read_data( &ob, offset );
  res.level = read_level( &ob, initial );
  return res;
}

static struct layer_mask read_layer_mask( struct buffer *buff,
                                          struct buffer *initial )
{
  struct layer_mask res;
  ONERROR err;
  size_t offset;
  struct property tmp;

  memset(&res, 0, sizeof(res));
  res.width = read_uint( buff );
  res.height = read_uint( buff );
  res.name = read_string( buff );

  SET_ONERROR( err, free_layer_mask, &res );
  do
  {
    tmp = read_property( buff );
    if(tmp.type)
    {
      struct property *s = ALLOC_STRUCT(property);
      *s = tmp;
      s->next = res.first_property;
      res.first_property = s;
    }
  } while(tmp.type);
  offset = read_offset( buff );

  if(offset)
  {
    struct buffer ob = *initial;
    read_data( &ob, offset );
    res.image_data = read_hierarchy( &ob, initial );
  }
  UNSET_ONERROR( err );
  return res;
}

static struct channel read_channel( struct buffer *buff,
                                    struct buffer *initial )
{
  struct channel res;
  ONERROR err;
  size_t offset;
  struct property tmp;

  memset(&res, 0, sizeof(res));
  res.width = read_uint( buff );
  res.height = read_uint( buff );
  res.name = read_string( buff );

  SET_ONERROR( err, free_channel, &res );
  do
  {
    tmp = read_property( buff );
    if(tmp.type)
    {
      struct property *s = ALLOC_STRUCT(property);
      *s = tmp;
      s->next = res.first_property;
      res.first_property = s;
    }
  }  while( tmp.type );
  offset = read_offset( buff );

  if(offset)
  {
    struct buffer ob = *initial;
    read_data( &ob, offset );
    res.image_data = read_hierarchy( &ob, initial );
  }
  UNSET_ONERROR( err );
  return res;
}

static struct layer read_layer( struct buffer *buff, struct buffer *initial )
{
  struct layer res;
  struct property tmp;
  size_t lm_offset;
  size_t h_offset;
  ONERROR err;

  memset(&res, 0, sizeof(res));
  SET_ONERROR( err, free_layer, &res );
  res.width = read_uint( buff );
  res.height = read_uint( buff );
  res.type = xcf_read_int( buff );
  res.name = read_string( buff );


  do
  {
    tmp = read_property( buff );
    if(tmp.type)
    {
      struct property *s=ALLOC_STRUCT(property);
      *s = tmp;
      s->next = res.first_property;
      res.first_property = s;
    }
  } while( tmp.type );

  h_offset = read_offset( buff );
  lm_offset = read_offset( buff );

  if(lm_offset)
  {
    struct buffer loffset = *initial;
    struct layer_mask *m=ALLOC_STRUCT(layer_mask);
    res.mask = m;
    memset(m, 0, sizeof( struct layer_mask ));
    read_data( &loffset, lm_offset );
    *m = read_layer_mask( &loffset, initial );
  }

  if(h_offset)
  {
    struct buffer loffset = *initial;
    read_data( &loffset, h_offset );
    res.image_data = read_hierarchy( &loffset, initial );
  }

  UNSET_ONERROR( err );
  return res;
}


static struct gimp_image read_image( struct buffer * data )
{
  struct gimp_image res;
  struct property tmp;
  struct buffer initial;
  size_t offset;
  ONERROR err;

  memset(&res, 0, sizeof(res));
  initial = *data;
  if(data->len < 34)
    Pike_error("This is not an XCF file\n");
  if(!(data->str[0] == 'g' &&
       data->str[1] == 'i' &&
       data->str[2] == 'm' &&
       data->str[3] == 'p' &&
       data->str[4] == ' ' &&
       data->str[5] == 'x' &&
       data->str[6] == 'c' &&
       data->str[7] == 'f' &&
       data->str[8] == ' ' &&
       !data->str[13]))
  {
    Pike_error("This is not an XCF file\n");
  }
  /* Either "file" or "v" and three digits. */
  if(data->str[9] == 'v')
    res.version = atoi( (char *)data->str + 10 );
  data->str+=14; data->len-=14;
  data->wide = initial.wide = res.version >= 11;

  res.width = read_uint( data );
  res.height = read_uint( data );
  res.type = xcf_read_int( data );
  res.precision = 150;
  if( res.version >= 4 )
  {
    res.precision = read_uint( data );
    /* These are from development versions. */
    if( res.version == 4 )
    {
      static const int precisions[] = { 150, 250, 300, 500, 600 };
      if( (unsigned)res.precision < NELEM(precisions) )
        res.precision = precisions[res.precision];
    }
    else if( res.version < 7 && res.precision >= 400 )
      res.precision += 100;
  }

  SET_ONERROR( err, free_image, &res );

  do
  {
    tmp = read_property( data );
    if(tmp.type)
    {
      struct property *s=ALLOC_STRUCT(property);
      *s = tmp;
      s->next = res.first_property;
      res.first_property = s;
    }
  } while( tmp.type );

  while( (offset = read_offset( data )) )
  {
    struct buffer layer_data = initial;
    struct layer tmp;
    read_data( &layer_data, offset );
    tmp = read_layer( &layer_data, &initial );
    if( tmp.width && tmp.height )
    {
      struct layer *s = ALLOC_STRUCT(layer);
      *s = tmp;
      s->next = res.first_layer;
      res.first_layer = s;
    }
    else
      free_layer( &tmp );
  }

  while( (offset = read_offset( data )) )
  {
    struct buffer channel_data = initial;
    struct channel tmp;
    read_data( &channel_data, offset );
    tmp = read_channel( &channel_data, &initial );
    if( tmp.width && tmp.height )
    {
      struct channel *s = ALLOC_STRUCT(channel);
      *s = tmp;
      s->next = res.first_channel;
      res.first_channel = s;
    }
    else
      free_channel( &tmp );
  }
  UNSET_ONERROR( err );
  return res;
}

static void push_buffer( struct buffer *b )
{
  push_substring( b->s, b->str - (unsigned char *)b->s->str, b->len );
/* push_string( make_shared_binary_string( (char *)b->str, b->len ) );*/
}

static void push_properties( struct property *p )
{
  BEGIN_AGGREGATE_ARRAY(10);
  while(p)
  {
    DO_AGGREGATE_ARRAY(120);
    ref_push_string( s_type );    push_int( p->type );
    ref_push_string( s_data );    push_buffer( &p->data );
    f_aggregate_mapping( 4 );
    p = p->next;
  }
  END_AGGREGATE_ARRAY;
}

static void push_tile( struct tile *t, unsigned int bpp )
{
  /* The length isn't known, but no compression makes the data several
   * times as large. */
  struct buffer b = t->data;
  size_t max = (size_t)MINIMUM(bpp, 32)*TILE_WIDTH*TILE_HEIGHT*4 + 1024;
  b.len = MINIMUM( b.len, max );
  push_buffer( &b );
}

static void push_hierarchy( struct hierarchy * h )
{
  struct tile *t = h->level.first_tile;
  struct svalue *osp = sp;
  if(h->level.width != h->width ||
     h->level.height != h->height)
    Pike_error("Illegal hierarchy level sizes!\n");

  ref_push_string( s_width );  push_int( h->width );
  ref_push_string( s_height ); push_int( h->height );
  ref_push_string( s_bpp ); push_int( h->bpp );

  ref_push_string( s_tiles );
  BEGIN_AGGREGATE_ARRAY(10);
  while(t)
  {
    DO_AGGREGATE_ARRAY(120);
    push_tile( t, h->bpp );
    t=t->next;
  }
  END_AGGREGATE_ARRAY;
  f_aggregate_mapping((INT32)(sp - osp));
}

static void push_layer_mask(struct layer_mask *i)
{
  struct svalue *osp = sp;
  ref_push_string( s_width );  push_int( i->width );
  ref_push_string( s_height ); push_int( i->height );
  ref_push_string( s_properties );
  push_properties( i->first_property );
  ref_push_string( s_name );  push_buffer( &i->name );
  ref_push_string( s_image_data );
  push_hierarchy( &i->image_data );
  f_aggregate_mapping((INT32)(sp-osp));
}

static void push_channel(struct channel *i)
{
  struct svalue *osp = sp;
  ref_push_string( s_width );  push_int( i->width );
  ref_push_string( s_height ); push_int( i->height );
  ref_push_string( s_properties );
  push_properties( i->first_property );
  ref_push_string( s_name );  push_buffer( &i->name );
  ref_push_string( s_image_data );
  push_hierarchy( &i->image_data );
  f_aggregate_mapping((INT32)(sp-osp));
}

static void push_layer(struct layer *i)
{
  struct svalue *osp = sp;
  ref_push_string( s_width );  push_int( i->width );
  ref_push_string( s_height ); push_int( i->height );
  ref_push_string( s_type );   push_int( i->type );
  ref_push_string( s_properties );
  push_properties( i->first_property );
  ref_push_string( s_name );  push_buffer( &i->name );
  ref_push_string( s_image_data );
  push_hierarchy( &i->image_data );
  if( i->mask )
  {
    ref_push_string( s_mask );
    push_layer_mask( i->mask );
  }
  f_aggregate_mapping((INT32)(sp - osp));
}


static void push_image( struct gimp_image *i )
{
  struct layer *l;
  struct channel *c;
  struct svalue *osp = sp;
  ref_push_string( s_width );  push_int( i->width );
  ref_push_string( s_height ); push_int( i->height );
  ref_push_string( s_type );   push_int( i->type );
  ref_push_string( s_version ); push_int( i->version );
  ref_push_string( s_precision ); push_int( i->precision );
  ref_push_string( s_properties ); push_properties( i->first_property );

  ref_push_string( s_layers );
  l = i->first_layer;
  BEGIN_AGGREGATE_ARRAY(10);
  while(l)
  {
    DO_AGGREGATE_ARRAY(120);
    push_layer( l );
    l = l->next;
  }
  END_AGGREGATE_ARRAY;

  ref_push_string( s_channels );
  c = i->first_channel;
  BEGIN_AGGREGATE_ARRAY(10);
  while(c)
  {
    DO_AGGREGATE_ARRAY(120);
    push_channel( c );
    c = c->next;
  }
  END_AGGREGATE_ARRAY;
  f_aggregate_mapping((INT32)(sp-osp));
}


static void image_xcf____decode( INT32 args )
{
  struct pike_string *s;
  struct buffer b;
  struct gimp_image res;
  ONERROR err;
  get_all_args( NULL, args, "%n", &s );
  if(args > 1)
    Pike_error("Too many arguments to Image.XCF.___decode()\n");

  b.s = s;
  b.wide = 0;
  b.len = s->len;
  b.str = (unsigned char *)s->str;

  res = read_image( &b );
  SET_ONERROR( err, free_image, &res );
  push_image( &res );
  UNSET_ONERROR( err );
  free_image( &res );
  stack_swap();
  pop_stack();
}


/*! @decl mapping ___decode(string data)
 *!
 *! Decodes a XCF image to a mapping. The values are the ones in the file,
 *! e.g. the names are encoded as UTF-8. Use @[Image.XCF.__decode] to get
 *! them in a more useful form.
 *!
 *! @pre{Structure reference
 *!
 *!     ([
 *!       "width":int,
 *!       "height":int,
 *!       "type":int,
 *!       "version":int,
 *!       "precision":int,
 *!       "properties":({
 *!         ([
 *!           "type":int,
 *!           "data":string,
 *!         ]),
 *!         ...
 *!       }),
 *!       "layers":({
 *!         ([
 *!           "name":string,
 *!           "width":int,
 *!           "height":int,
 *!           "type":type,
 *!           "properties":({
 *!             ([
 *!               "type":int,
 *!               "data":string,
 *!             ]),
 *!             ...
 *!           }),
 *!           "mask":0 || ([
 *!             "name":string,
 *!             "width":int,
 *!             "height":int,
 *!             "properties":({
 *!               ([
 *!                 "type":int,
 *!                 "data":string,
 *!               ]),
 *!               ...
 *!             }),
 *!             "image_data":([
 *!               "bpp":int,
 *!               "width":int,
 *!               "height":int,
 *!               "tiles":({
 *!                 string,
 *!                 ...
 *!               }),
 *!             ]),
 *!           ]),
 *!           "image_data":([
 *!             "bpp":int,
 *!             "width":int,
 *!             "height":int,
 *!             "tiles":({
 *!               string,
 *!               ...
 *!             }),
 *!           ]),
 *!         ]),
 *!         ...
 *!       }),
 *!       "channels":({
 *!         "name":string,
 *!         "width":int,
 *!         "height":int,
 *!         "properties":({
 *!           ([
 *!             "type":int,
 *!             "data":string,
 *!           ]),
 *!           ...
 *!         }),
 *!         "image_data":([
 *!           "bpp":int,
 *!           "width":int,
 *!           "height":int,
 *!           "tiles":({
 *!             string,
 *!             ...
 *!           }),
 *!         ]),
 *!       }),
 *!     ])
 *! @}
 *!
 *! @seealso
 *!   @[Image.XCF.__decode]
 */

/* What the pixels are stored as, from the precision in the file. */
static int component_size( int precision )
{
  switch( precision )
  {
    case 100: case 150: return 1;
    case 200: case 250: return 2;
    case 300: case 350: return 4;
    case 500: case 550: return 2;
    case 600: case 650: return 4;
    case 700: case 750: return 8;
  }
  Pike_error("Unsupported precision (%d).\n", precision);
  return 0;
}

/* Tables for sRGB. They are filled in when the module is loaded. */
#define GAMMA_SIZE 16384
static float to_linear[GAMMA_SIZE+1], from_linear[GAMMA_SIZE+1];

static void init_gamma(void)
{
  int i;
  for( i=0; i<=GAMMA_SIZE; i++ )
  {
    double v = i/(double)GAMMA_SIZE;
    to_linear[i] = (float)(v <= 0.04045? v/12.92 :
                           pow( (v+0.055)/1.055, 2.4 ));
    from_linear[i] = (float)(v <= 0.0031308? v*12.92 :
                             1.055*pow( v, 1/2.4 ) - 0.055);
  }
}

static float clamp01( float v )
{
  /* The first test is false for NaN. */
  return v > 0.0? (v < 1.0? v : 1.0) : 0.0;
}

static float gamma_lookup( const float *table, float v )
{
  return table[(int)(clamp01(v)*GAMMA_SIZE + 0.5)];
}

#define TO_BYTE(X) ((COLORTYPE)(clamp01(X)*255.0 + 0.5))

/* Reads one component. The bytes are step bytes apart. */
static float read_component( const unsigned char *s, size_t step,
                             int precision, int little_endian )
{
  unsigned INT64 v = 0;
  int i, n = component_size( precision );

  for( i=0; i<n; i++ )
    v = v<<8 | s[step * (little_endian? n-1-i : i)];

  switch( precision )
  {
    case 100: case 150:
      return v/255.0;
    case 200: case 250:
      return v/65535.0;
    case 300: case 350:
      return v/4294967295.0;
    case 500: case 550:
    {
      int e = (v>>10) & 31;
      double f = v & 1023;
      if( v & 0x8000 ) return 0.0;
      if( e == 31 ) return f? 0.0 : 1.0;
      return e? ldexp( f+1024, e-25 ) : ldexp( f, -24 );
    }
    case 600: case 650:
    {
      union { unsigned INT32 i; float f; } u;
      u.i = (unsigned INT32)v;
      return u.f;
    }
    default:
    {
      union { unsigned INT64 i; double f; } u;
      u.i = v;
      return (float)clamp01( u.f );
    }
  }
}

/* Unpacks a RLE compressed tile. The bytes of the pixels are stored in
 * separate planes. Missing data becomes zero. */
static void unpack_tile( const unsigned char *s, size_t len,
                         unsigned char *d, size_t pixels, int bpp )
{
  const unsigned char *end = s+len;
  while( bpp-- )
  {
    size_t left = pixels;
    while( left && end-s >= 2 )
    {
      size_t n = *s++;
      int literal = n >= 128;
      n = literal? 256-n : n+1;
      if( n == 128 )
      {
        if( end-s < 3 )
        {
          s = end;
          break;
        }
        n = s[0]<<8 | s[1];
        s += 2;
      }
      n = MINIMUM( n, left );
      if( literal )
      {
        n = MINIMUM( n, (size_t)(end-s) );
        memcpy( d, s, n );
        s += n;
      }
      else
        memset( d, *s++, n );
      d += n;
      left -= n;
    }
    memset( d, 0, left );
    d += left;
  }
}

/*! @decl void _decode_tiles(Image.Image image, Image.Image|zero alpha, @
 *!                          array(object|string(8bit)) tiles, @
 *!                          int compression, int bpp, @
 *!                          Image.Colortable|zero colormap, int shrink, @
 *!                          int width, int height, int|void precision, @
 *!                          int|void version)
 *!
 *! Decodes the tiles from @[___decode] into the image and the alpha
 *! channel.
 *!
 *! @param tiles
 *!   The tiles from @[___decode], or strings.
 *!
 *! @param compression
 *!   Either @tt{COMPRESS_NONE@} or @tt{COMPRESS_RLE@}. Tiles that are
 *!   compressed in another way must be uncompressed first.
 *!
 *! @param bpp
 *!   Number of bytes per pixel.
 *!
 *! @param colormap
 *!   The palette, if the image is indexed. Colors that don't exist
 *!   become black.
 *!
 *! @param shrink
 *!   Factor to scale down the image with.
 *!
 *! @param width
 *! @param height
 *!   Size of the image before it's scaled down.
 *!
 *! @param precision
 *!   How the values are stored, as in the XCF file. The default is 150,
 *!   ie 8 bits.
 *!
 *! @param version
 *!   Version of the XCF format.
 */
void image_xcf_f__decode_tiles( INT32 args )
{
  struct object *io, *ao, *cmapo;
  struct array *tiles;
  struct image *i = NULL, *a = NULL;
  struct neo_colortable *cmap = NULL;
  rgb_group *colortable = NULL;
  unsigned char *buf, table[256];
  size_t colors = 0;
  int comps, csize, c, l, little_endian;
  INT_TYPE compression, bpp, shrink, precision = 150, version = 0;
  INT32 width, height, x, y;

  get_all_args( NULL, args, "%o%O%a%i%i%O%i%d%d.%i%i",
                &io, &ao, &tiles, &compression, &bpp, &cmapo, &shrink,
                &width, &height, &precision, &version );

  if( !(i = get_storage( io, image_program )) || !i->img )
    Pike_error("Wrong type object argument 1 (image)\n");

  if( ao && (!(a = get_storage( ao, image_program )) || !a->img) )
    Pike_error("Wrong type object argument 2 (image)\n");

  if( cmapo && !(cmap = get_storage( cmapo, image_colortable_program )) )
    Pike_error("Wrong type object argument 6 (colortable)\n");

  for( l=0; l<tiles->size; l++ )
    if( !(TYPEOF(tiles->item[l]) == T_STRING &&
          !tiles->item[l].u.string->size_shift) &&
        !(TYPEOF(tiles->item[l]) == T_OBJECT &&
          tiles->item[l].u.object->prog == substring_program) )
      Pike_error("Wrong type array argument 3 (tiles)\n");

  if( a && ((i->xsize != a->xsize) || (i->ysize != a->ysize)) )
    Pike_error("Image and alpha objects are not identically sized.\n");

  if( compression != COMPRESS_NONE && compression != COMPRESS_RLE )
    Pike_error("Unsupported compression (%ld).\n", (long)compression);

  csize = component_size( precision );
  if( bpp < csize || bpp > csize*4 || bpp % csize )
    Pike_error("Unsupported number of bytes per pixel (%ld).\n", (long)bpp);
  comps = bpp/csize;

  if( width <= 0 || height <= 0 || shrink <= 0 )
    Pike_error("Invalid image size.\n");

  /* Only files from development versions have other byte orders. */
  little_endian = version < 12;

  if( cmap )
  {
    colors = image_colortable_size( cmap );
    colortable = xcalloc( sizeof(rgb_group), MAXIMUM(colors, 256) + 1 );
    image_colortable_write_rgb( cmap, (unsigned char *)colortable );
  }
  buf = malloc( TILE_WIDTH*TILE_HEIGHT*bpp );
  if( !buf )
  {
    free( colortable );
    Pike_error("Out of memory.\n");
  }
  for( c=0; c<256; c++ )
    table[c] = precision == 100?
      TO_BYTE( gamma_lookup( from_linear, c/255.0 ) ) : c;

  /* Nothing below may throw errors. */
  x = y = 0;
  IMAGE_THREADS_ALLOW();
  for( l=0; l<tiles->size && y<height; l++ )
  {
    const unsigned char *s;
    size_t len, pixels, next_byte, next_pixel;
    int tw = MINIMUM( TILE_WIDTH, width-x );
    int th = MINIMUM( TILE_HEIGHT, height-y );
    int cx, cy;

    if( TYPEOF(tiles->item[l]) == T_STRING )
    {
      s = STR0( tiles->item[l].u.string );
      len = tiles->item[l].u.string->len;
    }
    else
    {
      struct substring *ss = SS( tiles->item[l].u.object );
      s = STR0( ss->s ) + ss->offset;
      len = ss->len;
    }

    pixels = tw*th;
    if( compression == COMPRESS_RLE )
    {
      unpack_tile( s, len, buf, pixels, bpp );
      s = buf;
      next_byte = pixels;
      next_pixel = 1;
    }
    else
    {
      if( len < pixels*bpp )
      {
        memcpy( buf, s, len );
        memset( buf+len, 0, pixels*bpp - len );
        s = buf;
      }
      next_byte = 1;
      next_pixel = bpp;
    }

    /* Start at the first pixel in the tile that is a multiple of
     * shrink. */
    for( cy=(shrink - y%shrink)%shrink; cy<th; cy+=shrink )
    {
      INT_TYPE iy = (y+cy)/shrink;
      if( iy >= i->ysize ) break;
      for( cx=(shrink - x%shrink)%shrink; cx<tw; cx+=shrink )
      {
        INT_TYPE ix = (x+cx)/shrink;
        const unsigned char *p = s + (cy*(size_t)tw + cx)*next_pixel;
        COLORTYPE v[4] = { 0, 0, 0, 0 };
        rgb_group *d;

        if( ix >= i->xsize ) break;
        d = i->img + iy*i->xsize + ix;

        for( c=0; c<comps; c++, p += csize*next_byte )
        {
          /* The last one is alpha if there are 2 or 4. */
          int is_alpha = c == comps-1 && !(comps & 1);
          if( csize == 1 )
            v[c] = is_alpha || colortable? *p : table[*p];
          else
          {
            float f = read_component( p, next_byte, precision,
                                      little_endian );
            if( !is_alpha && precision % 100 == 0 )
              f = gamma_lookup( from_linear, f );
            v[c] = TO_BYTE( f );
          }
        }

        if( colortable )
        {
          if( v[0] < colors )
            *d = colortable[v[0]];
          else
            d->r = d->g = d->b = 0;
        }
        else if( comps < 3 )
          d->r = d->g = d->b = v[0];
        else
        {
          d->r = v[0];
          d->g = v[1];
          d->b = v[2];
        }
        if( a && !(comps & 1) )
        {
          d = a->img + iy*a->xsize + ix;
          d->r = d->g = d->b = v[comps-1];
        }
      }
    }

    x += TILE_WIDTH;
    if( x >= width )
    {
      x = 0;
      y += TILE_HEIGHT;
    }
  }
  IMAGE_THREADS_DISALLOW();
  free( buf );
  free( colortable );

  pop_n_elems( args );
  push_int( 0 );
}

/* Layer modes. All values are from 0 to 1. b is the image below and l
 * is the layer. */

static float max3( const float *c )
{
  return MAXIMUM( c[0], MAXIMUM( c[1], c[2] ) );
}

static float min3( const float *c )
{
  return MINIMUM( c[0], MINIMUM( c[1], c[2] ) );
}

static float luminance( const float *c )
{
  return c[0]*0.22248840 + c[1]*0.71690369 + c[2]*0.06060791;
}

/* Hue and saturation from hs, and value from v. */
static void hsv_mix( const float *h, float sat, float value, float *d )
{
  int c;
  float max = max3( h ), delta = max-min3( h );
  for( c=0; c<3; c++ )
    /* Hue 0 is red. */
    d[c] = value*(1 - sat*(delta > 0? (max-h[c])/delta : c > 0));
}

static float hsv_saturation( const float *c )
{
  float max = max3( c );
  return max > 0? (max-min3( c ))/max : 0;
}

/* Hue and saturation in the HSL model from hs, lightness from l. */
static void hsl_mix( const float *hs, float light, float *d )
{
  int c;
  float max = max3( hs ), min = min3( hs ), l2 = (max+min)/2, sat = 0;
  float chroma;
  if( max > min )
    sat = (max-min)/(l2 <= 0.5? max+min : 2-max-min);
  chroma = sat*(light <= 0.5? light : 1-light);
  for( c=0; c<3; c++ )
    d[c] = max > min?
      light + chroma*(2*(hs[c]-min)/(max-min) - 1) : light;
}

static float lab_f( float t )
{
  return t > 216.0/24389? (float)pow( t, 1.0/3 ) :
    (24389.0/27*t + 16)/116;
}

static float lab_finv( float t )
{
  return t > 6.0/29? t*t*t : (116*t - 16)*27/24389;
}

/* From and to linear RGB with the white point D50. */
static void to_lab( const float *c, float *lab )
{
  float x = lab_f( (0.43606567*c[0] + 0.38514709*c[1] +
                    0.14307404*c[2])/0.96420288 );
  float y = lab_f( luminance( c ) );
  float z = lab_f( (0.01391602*c[0] + 0.09707642*c[1] +
                    0.71409607*c[2])/0.82490540 );
  lab[0] = 116*y - 16;
  lab[1] = 500*(x-y);
  lab[2] = 200*(y-z);
}

static void from_lab( const float *lab, float *c )
{
  float fy = (lab[0] + 16)/116;
  float x = 0.96420288*lab_finv( fy + lab[1]/500 );
  float y = lab_finv( fy );
  float z = 0.82490540*lab_finv( fy - lab[2]/200 );
  c[0] =  3.13427276*x - 1.61727583*y - 0.49072500*z;
  c[1] = -0.97879561*x + 1.91616187*y + 0.03344273*z;
  c[2] =  0.07195539*x - 0.22898585*y + 1.40537846*z;
}

static void lch_mode( int mode, const float *b, const float *l, float *d )
{
  float bl[3], ll[3], bc, lc;
  to_lab( b, bl );
  to_lab( l, ll );
  bc = (float)hypot( bl[1], bl[2] );
  lc = (float)hypot( ll[1], ll[2] );
  switch( mode )
  {
    case LCH_HUE_MODE:
      if( lc > 0.01 )
      {
        bl[1] = ll[1]*bc/lc;
        bl[2] = ll[2]*bc/lc;
      }
      break;
    case LCH_CHROMA_MODE:
      if( bc > 0.01 )
      {
        bl[1] *= lc/bc;
        bl[2] *= lc/bc;
      }
      break;
    case LCH_COLOR_MODE:
      bl[1] = ll[1];
      bl[2] = ll[2];
      break;
    default:
      bl[0] = ll[0];
  }
  from_lab( bl, d );
}

static float safe_div( float a, float b )
{
  return b > 1e-6? a/b : (a > 1e-6? 1 : 0);
}

/* What to add to avoid division with zero in the old modes. */
#define OLD 1.0f/255

static float blend_channel( int mode, float b, float l )
{
  switch( mode )
  {
    case MULTIPLY_MODE: case NEW_MULTIPLY_MODE:
      return b*l;
    case SCREEN_MODE: case NEW_SCREEN_MODE:
      return 1 - (1-b)*(1-l);
    case OVERLAY_MODE: case SOFTLIGHT_MODE: case NEW_SOFTLIGHT_MODE:
      /* The old overlay mode was in fact soft light. */
      return (1-b)*b*l + b*(1 - (1-b)*(1-l));
    case NEW_OVERLAY_MODE:
      return b < 0.5? 2*b*l : 1 - 2*(1-b)*(1-l);
    case DIFFERENCE_MODE: case NEW_DIFFERENCE_MODE:
      return b > l? b-l : l-b;
    case ADDITION_MODE: case NEW_ADDITION_MODE:
      return b+l;
    case SUBTRACT_MODE: case NEW_SUBTRACT_MODE:
      return b-l;
    case DARKEN_ONLY_MODE: case NEW_DARKEN_ONLY_MODE:
      return MINIMUM( b, l );
    case LIGHTEN_ONLY_MODE: case NEW_LIGHTEN_ONLY_MODE:
      return MAXIMUM( b, l );
    case DIVIDE_MODE:
      return b*256/255/(l+OLD);
    case NEW_DIVIDE_MODE:
      return safe_div( b, l );
    case DODGE_MODE:
      return b*256/255/(1-l+OLD);
    case NEW_DODGE_MODE:
      return safe_div( b, 1-l );
    case BURN_MODE:
      return 1 - (1-b)*256/255/(l+OLD);
    case NEW_BURN_MODE:
      return 1 - safe_div( 1-b, l );
    case HARDLIGHT_MODE: case NEW_HARDLIGHT_MODE:
      return l > 0.5? 1 - 2*(1-b)*(1-l) : 2*b*l;
    case GRAIN_EXTRACT_MODE:
      return b - l + 128.0/255;
    case NEW_GRAIN_EXTRACT_MODE:
      return b - l + 0.5;
    case GRAIN_MERGE_MODE:
      return b + l - 128.0/255;
    case NEW_GRAIN_MERGE_MODE:
      return b + l - 0.5;
    case VIVID_LIGHT_MODE:
      return l <= 0.5? 1 - safe_div( 1-b, 2*l ) : safe_div( b, 2*(1-l) );
    case PIN_LIGHT_MODE:
      return l > 0.5? MAXIMUM( b, 2*l-1 ) : MINIMUM( b, 2*l );
    case LINEAR_LIGHT_MODE:
      return b + 2*l - 1;
    case HARD_MIX_MODE:
      return b+l < 1? 0 : 1;
    case EXCLUSION_MODE:
      return 0.5 - 2*(b-0.5)*(l-0.5);
    case LINEAR_BURN_MODE:
      return b + l - 1;
  }
  return l;
}

static void blend_pixel( int mode, const float *b, const float *l, float *d )
{
  float f;
  int c;
  switch( mode )
  {
    case HUE_MODE: case NEW_HUE_MODE:
      if( max3( l ) > min3( l ) )
        hsv_mix( l, hsv_saturation( b ), max3( b ), d );
      else
        memcpy( d, b, 3*sizeof(float) );
      break;
    case SATURATION_MODE:
      hsv_mix( b, hsv_saturation( l ), max3( b ), d );
      break;
    case NEW_SATURATION_MODE:
      if( max3( b ) > min3( b ) )
        hsv_mix( b, hsv_saturation( l ), max3( b ), d );
      else
        memcpy( d, b, 3*sizeof(float) );
      break;
    case VALUE_MODE: case NEW_VALUE_MODE:
      hsv_mix( b, hsv_saturation( b ), max3( l ), d );
      break;
    case COLOR_MODE: case NEW_COLOR_MODE:
      hsl_mix( l, (max3( b ) + min3( b ))/2, d );
      break;
    case LCH_HUE_MODE: case LCH_CHROMA_MODE:
    case LCH_COLOR_MODE: case LCH_LIGHTNESS_MODE:
      lch_mode( mode, b, l, d );
      break;
    case LUMA_DARKEN_ONLY_MODE:
      memcpy( d, luminance( b ) <= luminance( l )? b : l, 3*sizeof(float) );
      break;
    case LUMA_LIGHTEN_ONLY_MODE:
      memcpy( d, luminance( b ) >= luminance( l )? b : l, 3*sizeof(float) );
      break;
    case LUMINANCE_MODE:
      f = safe_div( luminance( l ), luminance( b ) );
      for( c=0; c<3; c++ ) d[c] = b[c]*f;
      break;
    default:
      for( c=0; c<3; c++ ) d[c] = blend_channel( mode, b[c], l[c] );
  }
  for( c=0; c<3; c++ ) d[c] = clamp01( d[c] );
}

/* The space that a mode works in, if the file doesn't tell. */
static int default_blend_space( int mode )
{
  switch( mode )
  {
    case NEW_MULTIPLY_MODE: case NEW_ADDITION_MODE: case NEW_SUBTRACT_MODE:
    case NEW_DIVIDE_MODE: case LUMA_DARKEN_ONLY_MODE:
    case LUMA_LIGHTEN_ONLY_MODE: case LUMINANCE_MODE:
      return SPACE_RGB_LINEAR;
  }
  return SPACE_RGB_PERCEPTUAL;
}

static void convert_space( float *c, int from_is_linear, int to_is_linear )
{
  int n;
  if( from_is_linear != to_is_linear )
    for( n=0; n<3; n++ )
      c[n] = gamma_lookup( to_is_linear? to_linear : from_linear, c[n] );
}

/*! @decl void _compose(Image.Image image, Image.Image alpha, @
 *!                     Image.Image layer, Image.Image|zero layer_alpha, @
 *!                     Image.Image|zero mask, int xoffset, int yoffset, @
 *!                     int mode, float opacity, int|void composite_mode, @
 *!                     int|void blend_space, int|void composite_space)
 *!
 *! Draws a layer on an image in the same way as GIMP.
 *!
 *! @param image
 *! @param alpha
 *!   The image to draw on, and its alpha channel. They are modified.
 *!
 *! @param layer
 *! @param layer_alpha
 *! @param mask
 *!   The layer. All images must have the same size.
 *!
 *! @param xoffset
 *! @param yoffset
 *!   Position of the layer.
 *!
 *! @param mode
 *!   Layer mode, as in the XCF file.
 *!
 *! @param opacity
 *!   Opacity of the layer, between 0.0 and 1.0.
 *!
 *! @param composite_mode
 *! @param blend_space
 *! @param composite_space
 *!   The properties with those names in the XCF file. They aren't used
 *!   for the old modes, ie the ones below 23. If they are zero, the
 *!   defaults for the mode are used.
 */
static void image_xcf_f__compose( INT32 args )
{
  struct object *o[5];
  struct image *im[5];
  INT_TYPE xoffset, yoffset, mode, cmode = 0, bspace = 0, cspace = 0;
  INT_TYPE x, y, x1, y1, x2, y2;
  FLOAT_TYPE opacity;
  int i, blend_linear, comp_linear, is_normal, is_old;

  get_all_args( NULL, args, "%o%o%o%O%O%i%i%i%f.%i%i%i",
                &o[0], &o[1], &o[2], &o[3], &o[4], &xoffset, &yoffset,
                &mode, &opacity, &cmode, &bspace, &cspace );

  for( i=0; i<5; i++ )
  {
    im[i] = NULL;
    if( !o[i] && i >= 3 )
      continue;
    if( !o[i] || !(im[i] = get_storage( o[i], image_program )) ||
        !im[i]->img )
      Pike_error("Bad argument %d. Expected image.\n", i < 5? i+1 : i);
    if( im[i]->xsize != im[i<2? 0 : 2]->xsize ||
        im[i]->ysize != im[i<2? 0 : 2]->ysize )
      Pike_error("The images are not identically sized.\n");
  }

  if( mode < 0 || mode > REPLACE_MODE )
    mode = NORMAL_MODE;
  if( cmode < 0 ) cmode = -cmode;
  if( bspace < 0 ) bspace = -bspace;
  if( cspace < 0 ) cspace = -cspace;

  is_old = mode < NEW_OVERLAY_MODE;
  is_normal = mode == NORMAL_MODE || mode == DISSOLVE_MODE ||
    mode == NEW_NORMAL_MODE || mode == PASS_THROUGH_MODE;
  if( is_old )
    cspace = bspace = SPACE_RGB_PERCEPTUAL;
  if( cmode < COMPOSITE_UNION || cmode > COMPOSITE_INTERSECTION )
    cmode = is_normal? COMPOSITE_UNION : COMPOSITE_CLIP_TO_BACKDROP;
  if( !bspace ) bspace = default_blend_space( mode );
  /* The LCH modes start with linear values. */
  blend_linear = bspace == SPACE_RGB_LINEAR ||
    (mode >= LCH_HUE_MODE && mode <= LCH_LIGHTNESS_MODE);
  comp_linear = !cspace || cspace == SPACE_RGB_LINEAR;

  /* No overflows, as the sizes are limited. */
  x1 = MAXIMUM( xoffset, 0 );
  y1 = MAXIMUM( yoffset, 0 );
  x2 = xoffset >= im[0]->xsize? 0 :
    MINIMUM( im[0]->xsize, xoffset + im[2]->xsize );
  y2 = yoffset >= im[0]->ysize? 0 :
    MINIMUM( im[0]->ysize, yoffset + im[2]->ysize );

  IMAGE_THREADS_ALLOW();
  for( y=y1; y<y2; y++ )
    for( x=x1; x<x2; x++ )
    {
      size_t dpos = y*im[0]->xsize + x;
      size_t lpos = (y-yoffset)*im[2]->xsize + x-xoffset;
      rgb_group *d = im[0]->img + dpos, *da = im[1]->img + dpos;
      rgb_group *s = im[2]->img + lpos;
      float layer_alpha = im[3]? im[3]->img[lpos].r/255.0f : 1.0f;
      float strength = opacity*(im[4]? im[4]->img[lpos].r/255.0f : 1.0f);
      float la = layer_alpha*strength, ba = da->r/255.0f, na, t;
      float b[3], l[3], r[3], bb[3], lb[3];
      int c;

      if( mode == REPLACE_MODE? strength <= 0 : la <= 0 &&
          cmode < COMPOSITE_CLIP_TO_LAYER )
        continue;

      if( mode == DISSOLVE_MODE )
      {
        /* The same pattern every time. */
        unsigned INT32 h = (unsigned INT32)x*374761393U +
          (unsigned INT32)y*668265263U;
        h = (h ^ (h>>13))*1274126177U;
        h ^= h>>16;
        if( (h & 0xffff)/65536.0f >= la )
          continue;
        la = 1;
      }

      if( is_normal && cmode == COMPOSITE_UNION &&
          (la >= 1 || da->r == 0) )
      {
        *d = *s;
        da->r = da->g = da->b = TO_BYTE( la );
        continue;
      }

      b[0] = d->r/255.0f; b[1] = d->g/255.0f; b[2] = d->b/255.0f;
      l[0] = s->r/255.0f; l[1] = s->g/255.0f; l[2] = s->b/255.0f;

      if( is_normal || mode == BEHIND_MODE || mode == NEW_BEHIND_MODE )
      {
        convert_space( b, 0, comp_linear );
        convert_space( l, 0, comp_linear );
        memcpy( r, l, sizeof(r) );
      }
      else
      {
        memcpy( bb, b, sizeof(b) );
        memcpy( lb, l, sizeof(l) );
        convert_space( bb, 0, blend_linear );
        convert_space( lb, 0, blend_linear );
        blend_pixel( mode, bb, lb, r );
        convert_space( r, blend_linear, comp_linear );
        convert_space( b, 0, comp_linear );
        convert_space( l, 0, comp_linear );
      }

      switch( mode )
      {
        case BEHIND_MODE: case NEW_BEHIND_MODE:
          na = ba + (1-ba)*la;
          t = ba/na;
          for( c=0; c<3; c++ ) r[c] = l[c] + (b[c]-l[c])*t;
          break;

        case ERASE_MODE:
          na = ba*(1-la);
          memcpy( r, b, sizeof(r) );
          break;

        case SPLIT_MODE:
          na = ba-la;
          memcpy( r, b, sizeof(r) );
          break;

        case MERGE_MODE:
          na = MINIMUM( ba+la, 1 );
          for( c=0; c<3; c++ ) r[c] = b[c] + (l[c]-b[c])*la/na;
          break;

        case REPLACE_MODE:
          na = ba + (layer_alpha-ba)*strength;
          if( na > 0 )
            for( c=0; c<3; c++ )
              r[c] = b[c] + (l[c]-b[c])*layer_alpha*strength/na;
          break;

        case COLOR_ERASE_MODE: case NEW_COLOR_ERASE_MODE:
        {
          /* How much of the color of the layer there is. */
          float left = 0;
          for( c=0; c<3; c++ )
          {
            float q = b[c] > l[c]? (b[c]-l[c])/(1-l[c]) :
              b[c] < l[c]? (l[c]-b[c])/l[c] : 0;
            left = MAXIMUM( left, q );
          }
          t = 1-la + la*left;
          na = ba*t;
          if( t > 0 )
            for( c=0; c<3; c++ )
              r[c] = (b[c]*(1-la) +
                      la*(left > 0? b[c]-l[c] + l[c]*left : 0))/t;
          break;
        }

        default:
          if( is_old && !is_normal )
          {
            /* Clipped to what is below, with an odd formula. */
            float a = MINIMUM( ba, layer_alpha )*strength;
            na = ba + (1-ba)*a;
            t = na > 0? a/na : 0;
            for( c=0; c<3; c++ ) r[c] = b[c] + (r[c]-b[c])*t;
            na = ba;
          }
          else switch( cmode )
          {
            case COMPOSITE_UNION:
              na = la + (1-la)*ba;
              t = la/na;
              for( c=0; c<3; c++ )
                r[c] = b[c] + t*(ba*(r[c]-l[c]) + l[c]-b[c]);
              break;
            case COMPOSITE_CLIP_TO_LAYER:
              na = la;
              for( c=0; c<3; c++ ) r[c] = l[c] + (r[c]-l[c])*ba;
              break;
            case COMPOSITE_INTERSECTION:
              na = ba*la;
              break;
            default:
              na = ba;
              for( c=0; c<3; c++ ) r[c] = b[c] + (r[c]-b[c])*la;
          }
      }

      da->r = da->g = da->b = TO_BYTE( na );
      if( !da->r )
        r[0] = r[1] = r[2] = 0;
      else
        convert_space( r, comp_linear, 0 );
      d->r = TO_BYTE( r[0] );
      d->g = TO_BYTE( r[1] );
      d->b = TO_BYTE( r[2] );
    }

  if( !is_old && cmode >= COMPOSITE_CLIP_TO_LAYER )
  {
    static const rgb_group black = { 0, 0, 0 };
    /* Nothing remains outside the layer. */
    for( y=0; y<im[0]->ysize; y++ )
      for( x=0; x<im[0]->xsize; x++ )
        if( y < y1 || y >= y2 || x < x1 || x >= x2 )
          im[0]->img[y*im[0]->xsize + x] =
            im[1]->img[y*im[0]->xsize + x] = black;
  }
  IMAGE_THREADS_DISALLOW();

  pop_n_elems( args );
  push_int( 0 );
}

void init_image_xcf(void)
{
  ADD_FUNCTION( "___decode", image_xcf____decode, tFunc(tStr,tMapping), 0);

  ADD_FUNCTION( "_decode_tiles", image_xcf_f__decode_tiles, tFunction, 0);

  ADD_FUNCTION( "_compose", image_xcf_f__compose, tFunction, 0);

  init_gamma();

  add_integer_constant( "PROP_END", PROP_END,0 );
  add_integer_constant( "PROP_COLORMAP", PROP_COLORMAP, 0 );
  add_integer_constant( "PROP_ACTIVE_LAYER", PROP_ACTIVE_LAYER, 0 );
  add_integer_constant( "PROP_ACTIVE_CHANNEL", PROP_ACTIVE_CHANNEL, 0 );
  add_integer_constant( "PROP_SELECTION", PROP_SELECTION, 0 );
  add_integer_constant( "PROP_FLOATING_SELECTION", PROP_FLOATING_SELECTION, 0 );
  add_integer_constant( "PROP_OPACITY", PROP_OPACITY, 0 );
  add_integer_constant( "PROP_MODE", PROP_MODE, 0 );
  add_integer_constant( "PROP_VISIBLE", PROP_VISIBLE, 0 );
  add_integer_constant( "PROP_LINKED", PROP_LINKED, 0 );
  add_integer_constant( "PROP_PRESERVE_TRANSPARENCY",
                        PROP_PRESERVE_TRANSPARENCY, 0);
  add_integer_constant( "PROP_APPLY_MASK", PROP_APPLY_MASK, 0 );
  add_integer_constant( "PROP_EDIT_MASK", PROP_EDIT_MASK, 0 );
  add_integer_constant( "PROP_SHOW_MASK", PROP_SHOW_MASK, 0 );
  add_integer_constant( "PROP_SHOW_MASKED", PROP_SHOW_MASKED, 0 );
  add_integer_constant( "PROP_OFFSETS", PROP_OFFSETS, 0 );
  add_integer_constant( "PROP_COLOR", PROP_COLOR, 0 );
  add_integer_constant( "PROP_COMPRESSION", PROP_COMPRESSION, 0 );
  add_integer_constant( "PROP_GUIDES", PROP_GUIDES, 0 );
  add_integer_constant( "PROP_RESOLUTION", PROP_RESOLUTION, 0 );
  add_integer_constant( "PROP_TATTOO", PROP_TATTOO, 0 );
  add_integer_constant( "PROP_PARASITES", PROP_PARASITES, 0 );
  add_integer_constant( "PROP_UNIT", PROP_UNIT, 0 );
  add_integer_constant( "PROP_PATHS", PROP_PATHS, 0 );
  add_integer_constant( "PROP_USER_UNIT", PROP_USER_UNIT, 0 );
  add_integer_constant( "PROP_VECTORS", PROP_VECTORS, 0 );
  add_integer_constant( "PROP_TEXT_LAYER_FLAGS", PROP_TEXT_LAYER_FLAGS, 0 );
  add_integer_constant( "PROP_LOCK_CONTENT", PROP_LOCK_CONTENT, 0 );
  add_integer_constant( "PROP_GROUP_ITEM", PROP_GROUP_ITEM, 0 );
  add_integer_constant( "PROP_ITEM_PATH", PROP_ITEM_PATH, 0 );
  add_integer_constant( "PROP_GROUP_ITEM_FLAGS", PROP_GROUP_ITEM_FLAGS, 0 );
  add_integer_constant( "PROP_LOCK_POSITION", PROP_LOCK_POSITION, 0 );
  add_integer_constant( "PROP_FLOAT_OPACITY", PROP_FLOAT_OPACITY, 0 );
  add_integer_constant( "PROP_COLOR_TAG", PROP_COLOR_TAG, 0 );
  add_integer_constant( "PROP_COMPOSITE_MODE", PROP_COMPOSITE_MODE, 0 );
  add_integer_constant( "PROP_COMPOSITE_SPACE", PROP_COMPOSITE_SPACE, 0 );
  add_integer_constant( "PROP_BLEND_SPACE", PROP_BLEND_SPACE, 0 );
  add_integer_constant( "PROP_FLOAT_COLOR", PROP_FLOAT_COLOR, 0 );

  add_integer_constant( "RGB", RGB, 0 );
  add_integer_constant( "GRAY", GRAY, 0 );
  add_integer_constant( "INDEXED", INDEXED, 0 );

  add_integer_constant( "COMPRESS_NONE", COMPRESS_NONE, 0 );
  add_integer_constant( "COMPRESS_RLE", COMPRESS_RLE, 0 );
  add_integer_constant( "COMPRESS_ZLIB", COMPRESS_ZLIB, 0 );
  add_integer_constant( "COMPRESS_FRACTAL", COMPRESS_FRACTAL, 0 );


  add_integer_constant( "NORMAL_MODE", NORMAL_MODE, 0 );
  add_integer_constant( "DISSOLVE_MODE", DISSOLVE_MODE, 0 );
  add_integer_constant( "BEHIND_MODE", BEHIND_MODE, 0 );
  add_integer_constant( "MULTIPLY_MODE", MULTIPLY_MODE, 0 );
  add_integer_constant( "SCREEN_MODE", SCREEN_MODE, 0 );
  add_integer_constant( "OVERLAY_MODE", OVERLAY_MODE, 0 );
  add_integer_constant( "DIFFERENCE_MODE", DIFFERENCE_MODE, 0 );
  add_integer_constant( "ADDITION_MODE", ADDITION_MODE, 0 );
  add_integer_constant( "SUBTRACT_MODE", SUBTRACT_MODE, 0 );
  add_integer_constant( "DARKEN_ONLY_MODE", DARKEN_ONLY_MODE, 0 );
  add_integer_constant( "LIGHTEN_ONLY_MODE", LIGHTEN_ONLY_MODE, 0 );
  add_integer_constant( "HUE_MODE", HUE_MODE, 0 );
  add_integer_constant( "SATURATION_MODE", SATURATION_MODE, 0 );
  add_integer_constant( "COLOR_MODE", COLOR_MODE, 0 );
  add_integer_constant( "VALUE_MODE", VALUE_MODE, 0 );
  add_integer_constant( "DIVIDE_MODE", DIVIDE_MODE, 0 );
  add_integer_constant( "DODGE_MODE", DODGE_MODE, 0 );
  add_integer_constant( "BURN_MODE", BURN_MODE, 0 );
  add_integer_constant( "HARDLIGHT_MODE", HARDLIGHT_MODE, 0 );
  add_integer_constant( "SOFTLIGHT_MODE", SOFTLIGHT_MODE, 0 );
  add_integer_constant( "GRAIN_EXTRACT_MODE", GRAIN_EXTRACT_MODE, 0 );
  add_integer_constant( "GRAIN_MERGE_MODE", GRAIN_MERGE_MODE, 0 );
  add_integer_constant( "COLOR_ERASE_MODE", COLOR_ERASE_MODE, 0 );
  add_integer_constant( "NEW_OVERLAY_MODE", NEW_OVERLAY_MODE, 0 );
  add_integer_constant( "LCH_HUE_MODE", LCH_HUE_MODE, 0 );
  add_integer_constant( "LCH_CHROMA_MODE", LCH_CHROMA_MODE, 0 );
  add_integer_constant( "LCH_COLOR_MODE", LCH_COLOR_MODE, 0 );
  add_integer_constant( "LCH_LIGHTNESS_MODE", LCH_LIGHTNESS_MODE, 0 );
  add_integer_constant( "NEW_NORMAL_MODE", NEW_NORMAL_MODE, 0 );
  add_integer_constant( "NEW_BEHIND_MODE", NEW_BEHIND_MODE, 0 );
  add_integer_constant( "NEW_MULTIPLY_MODE", NEW_MULTIPLY_MODE, 0 );
  add_integer_constant( "NEW_SCREEN_MODE", NEW_SCREEN_MODE, 0 );
  add_integer_constant( "NEW_DIFFERENCE_MODE", NEW_DIFFERENCE_MODE, 0 );
  add_integer_constant( "NEW_ADDITION_MODE", NEW_ADDITION_MODE, 0 );
  add_integer_constant( "NEW_SUBTRACT_MODE", NEW_SUBTRACT_MODE, 0 );
  add_integer_constant( "NEW_DARKEN_ONLY_MODE", NEW_DARKEN_ONLY_MODE, 0 );
  add_integer_constant( "NEW_LIGHTEN_ONLY_MODE", NEW_LIGHTEN_ONLY_MODE, 0 );
  add_integer_constant( "NEW_HUE_MODE", NEW_HUE_MODE, 0 );
  add_integer_constant( "NEW_SATURATION_MODE", NEW_SATURATION_MODE, 0 );
  add_integer_constant( "NEW_COLOR_MODE", NEW_COLOR_MODE, 0 );
  add_integer_constant( "NEW_VALUE_MODE", NEW_VALUE_MODE, 0 );
  add_integer_constant( "NEW_DIVIDE_MODE", NEW_DIVIDE_MODE, 0 );
  add_integer_constant( "NEW_DODGE_MODE", NEW_DODGE_MODE, 0 );
  add_integer_constant( "NEW_BURN_MODE", NEW_BURN_MODE, 0 );
  add_integer_constant( "NEW_HARDLIGHT_MODE", NEW_HARDLIGHT_MODE, 0 );
  add_integer_constant( "NEW_SOFTLIGHT_MODE", NEW_SOFTLIGHT_MODE, 0 );
  add_integer_constant( "NEW_GRAIN_EXTRACT_MODE", NEW_GRAIN_EXTRACT_MODE, 0 );
  add_integer_constant( "NEW_GRAIN_MERGE_MODE", NEW_GRAIN_MERGE_MODE, 0 );
  add_integer_constant( "VIVID_LIGHT_MODE", VIVID_LIGHT_MODE, 0 );
  add_integer_constant( "PIN_LIGHT_MODE", PIN_LIGHT_MODE, 0 );
  add_integer_constant( "LINEAR_LIGHT_MODE", LINEAR_LIGHT_MODE, 0 );
  add_integer_constant( "HARD_MIX_MODE", HARD_MIX_MODE, 0 );
  add_integer_constant( "EXCLUSION_MODE", EXCLUSION_MODE, 0 );
  add_integer_constant( "LINEAR_BURN_MODE", LINEAR_BURN_MODE, 0 );
  add_integer_constant( "LUMA_DARKEN_ONLY_MODE", LUMA_DARKEN_ONLY_MODE, 0 );
  add_integer_constant( "LUMA_LIGHTEN_ONLY_MODE", LUMA_LIGHTEN_ONLY_MODE, 0 );
  add_integer_constant( "LUMINANCE_MODE", LUMINANCE_MODE, 0 );
  add_integer_constant( "NEW_COLOR_ERASE_MODE", NEW_COLOR_ERASE_MODE, 0 );
  add_integer_constant( "ERASE_MODE", ERASE_MODE, 0 );
  add_integer_constant( "MERGE_MODE", MERGE_MODE, 0 );
  add_integer_constant( "SPLIT_MODE", SPLIT_MODE, 0 );
  add_integer_constant( "PASS_THROUGH_MODE", PASS_THROUGH_MODE, 0 );
  add_integer_constant( "REPLACE_MODE", REPLACE_MODE, 0 );

  add_integer_constant( "Red", Red, 0 );
  add_integer_constant( "Green", Green, 0 );
  add_integer_constant( "Blue", Blue, 0 );
  add_integer_constant( "Gray", Gray, 0 );
  add_integer_constant( "Indexed", Indexed, 0 );
  add_integer_constant( "Auxillary", Auxillary, 0 );

  add_integer_constant( "RGB_GIMAGE", RGB_GIMAGE, 0 );
  add_integer_constant( "RGBA_GIMAGE", RGBA_GIMAGE, 0 );
  add_integer_constant( "GRAY_GIMAGE", GRAY_GIMAGE, 0 );
  add_integer_constant( "GRAYA_GIMAGE", GRAYA_GIMAGE, 0 );
  add_integer_constant( "INDEXED_GIMAGE", INDEXED_GIMAGE, 0 );
  add_integer_constant( "INDEXEDA_GIMAGE", INDEXEDA_GIMAGE, 0 );

#define STRING(X) s_##X = make_shared_binary_string(#X,sizeof( #X )-sizeof(""))
#include "xcf_constant_strings.h"
#undef STRING

  start_new_program();
  ADD_STORAGE( struct substring );
  ADD_FUNCTION("cast", f_substring_cast, tFunc(tStr,tStr), ID_PROTECTED);
  ADD_FUNCTION("`[]", f_substring_index, tFunc(tInt,tInt), 0);
  ADD_FUNCTION("get_short", f_substring_get_short, tFunc(tInt,tInt), 0 );
  ADD_FUNCTION("get_ushort", f_substring_get_ushort, tFunc(tInt,tInt), 0 );
  ADD_FUNCTION("get_int", f_substring_get_int, tFunc(tInt,tInt), 0 );
  ADD_FUNCTION("get_uint", f_substring_get_uint, tFunc(tInt,tInt), 0 );
  ADD_FUNCTION("_sprintf",f_substring__sprintf, tFunc(tInt tMapping,tMix), 0);

  set_exit_callback(free_substring);
  substring_program = end_program();
}


void exit_image_xcf(void)
{
#define STRING(X) free_string(s_##X)
#include "xcf_constant_strings.h"
#undef STRING
  free_program( substring_program );
}

/*! @endmodule
 */

/*! @endmodule
 */
