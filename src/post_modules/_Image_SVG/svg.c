/*
|| This file is part of Pike. For copyright information see COPYRIGHT.
|| Pike is distributed under GPL, LGPL and MPL. See the file COPYING
|| for more information.
*/

#include "config.h"
#include "module.h"

#ifdef HAVE_SVG

#include "pike_macros.h"
#include "constants.h"
#include "interpret.h"
#include "pike_error.h"
#include "pike_threads.h"
#include "builtin_functions.h"
#include "module_support.h"
#include "operators.h"
#include "mapping.h"
#include "pike_types.h"

#include "modules/Image/image.h"

#include <math.h>
#include <ctype.h>
#include <librsvg/rsvg.h>


/*! @module Image
 */

/*! @module SVG
 *!
 *! Draws images in the Scalable Vector Graphics (SVG) format, using the
 *! @tt{librsvg@} library. The module only exists if Pike was compiled
 *! with librsvg 2.14 or later.
 *!
 *! @note
 *!   Lengths in physical units, like @expr{"10mm"@}, are converted with 90
 *!   pixels per inch. Web browsers use 96.
 *!
 *! @seealso
 *!   @url{https://wiki.gnome.org/Projects/LibRsvg@}
 */

/* The largest size that cairo supports. */
#define MAX_SIZE 32767

struct svg
{
  RsvgHandle *handle;
  GError *err;
  cairo_surface_t *surface;
  cairo_t *cr;
};

static void free_svg( struct svg *svg )
{
  if( svg->cr ) cairo_destroy( svg->cr );
  if( svg->surface ) cairo_surface_destroy( svg->surface );
  if( svg->handle ) g_object_unref( svg->handle );
  if( svg->err ) g_error_free( svg->err );
}

static void svg_error( struct svg *svg, const char *what )
{
  Pike_error( "Failed to %s SVG: %s.\n", what,
              svg->err ? svg->err->message : "Unknown error" );
}

/* Returns 1 if the data should be given to librsvg as it is, and 0 if it is
 * a decoded string that needs to be encoded.
 */
static int is_encoded( struct pike_string *data )
{
  const unsigned char *s = STR0( data );
  ptrdiff_t len = data->len, i;
  int res;

  if( data->size_shift )
    return 0;

  /* UTF-16 or compressed with gzip. */
  if( len >= 2 && ((s[0] == 0xff && s[1] == 0xfe) ||
                   (s[0] == 0xfe && s[1] == 0xff) ||
                   (s[0] == 0x1f && s[1] == 0x8b)) )
    return 1;

  ref_push_string( data );
  f_validate_utf8( 1 );
  res = !UNSAFE_IS_ZERO( Pike_sp-1 );
  pop_stack();
  if( res )
    return 1;

  /* Other 8 bit encodings have to be declared in the first tag. A decoded
   * string can still have a declaration of UTF-8. */
  if( len > 5 && !memcmp( s, "<?xml", 5 ) )
    for( i = 5; i < len - 15 && s[i] != '>'; i++ )
      if( !memcmp( s + i, "encoding", 8 ) )
      {
        i += 8;
        while( i < len - 6 && (isspace( s[i] ) || s[i] == '=' ||
                               s[i] == '"' || s[i] == '\'') )
          i++;
        return g_ascii_strncasecmp( (const char *)s + i, "utf-8", 5 ) &&
          g_ascii_strncasecmp( (const char *)s + i, "utf8", 4 );
      }

  return 0;
}

#ifdef HAVE_RSVG_HANDLE_RENDER_DOCUMENT
/* Returns -1.0 if the length isn't known. */
static double length_in_pixels( gboolean has_length, const RsvgLength *l )
{
  const double dpi = 90.0, font_size = 12.0; /* The defaults in librsvg. */

  if( !has_length )
    return -1.0;

  switch( l->unit )
  {
  case RSVG_UNIT_PX: return l->length;
  case RSVG_UNIT_EM: return l->length * font_size;
  case RSVG_UNIT_EX: return l->length * font_size / 2;
  case RSVG_UNIT_IN: return l->length * dpi;
  case RSVG_UNIT_CM: return l->length * dpi / 2.54;
  case RSVG_UNIT_MM: return l->length * dpi / 25.4;
  case RSVG_UNIT_PT: return l->length * dpi / 72;
  case RSVG_UNIT_PC: return l->length * dpi / 6;
  default:           return -1.0; /* Percent of something unknown. */
  }
}
#endif

/* Finds the size of the image before any scaling. */
static void get_size( struct svg *svg, double *width, double *height )
{
#ifdef HAVE_RSVG_HANDLE_RENDER_DOCUMENT
  gboolean has_width, has_height, has_viewbox;
  RsvgLength w, h;
  RsvgRectangle viewbox;

#ifdef HAVE_RSVG_HANDLE_GET_INTRINSIC_SIZE_IN_PIXELS
  if( rsvg_handle_get_intrinsic_size_in_pixels( svg->handle, width, height ) )
    return;
#endif

  rsvg_handle_get_intrinsic_dimensions( svg->handle, &has_width, &w,
                                        &has_height, &h,
                                        &has_viewbox, &viewbox );
  *width = length_in_pixels( has_width, &w );
  *height = length_in_pixels( has_height, &h );

  if( has_viewbox && viewbox.width > 0.0 && viewbox.height > 0.0 )
  {
    /* Use the proportions of the view box for what is missing. */
    if( *width >= 0.0 && *height < 0.0 )
      *height = *width * viewbox.height / viewbox.width;
    else if( *height >= 0.0 && *width < 0.0 )
      *width = *height * viewbox.width / viewbox.height;
    else if( *width < 0.0 )
    {
      *width = viewbox.width;
      *height = viewbox.height;
    }
  }
  else if( *width < 0.0 || *height < 0.0 )
  {
    /* Make room for everything that is drawn. */
    RsvgRectangle viewport = { 0.0, 0.0, 300.0, 150.0 }, ink;
    if( *width > 0.0 ) viewport.width = *width;
    if( *height > 0.0 ) viewport.height = *height;
    if( !rsvg_handle_get_geometry_for_layer( svg->handle, NULL, &viewport,
                                             &ink, NULL, &svg->err ) )
      svg_error( svg, "decode" );
    if( *width < 0.0 ) *width = ink.x + ink.width;
    if( *height < 0.0 ) *height = ink.y + ink.height;
  }
#else
  /* NB: Obsoleted in librsvg-2.52. */
  RsvgDimensionData dimensions;
  rsvg_handle_get_dimensions( svg->handle, &dimensions );
  *width = dimensions.width;
  *height = dimensions.height;
#endif
}

/* Returns 0 if the option isn't given. */
static int get_int_option( struct mapping *opts, const char *name )
{
  struct svalue *v = opts ? simple_mapping_string_lookup( opts, name ) : NULL;
  if( !v || IS_UNDEFINED( v ) )
    return 0;
  if( TYPEOF(*v) != PIKE_T_INT || v->u.integer < 1 ||
      v->u.integer > MAX_SIZE )
    Pike_error( "The option %s must be an integer between 1 and %d.\n",
                name, MAX_SIZE );
  return v->u.integer;
}

static double get_scale_option( struct mapping *opts )
{
  struct svalue *v =
    opts ? simple_mapping_string_lookup( opts, "scale" ) : NULL;
  double scale = 0.0;
  if( !v || IS_UNDEFINED( v ) )
    return 1.0;
  if( TYPEOF(*v) == PIKE_T_INT )
    scale = v->u.integer;
  else if( TYPEOF(*v) == PIKE_T_FLOAT )
    scale = v->u.float_number;
  if( !(scale > 0.0) )
    Pike_error( "The option scale must be a positive number.\n" );
  return scale;
}

/* Many files have sizes like 16.01, where rounding up would add an almost
 * empty row of pixels.
 */
static int round_size( double size )
{
  size = floor( size + 0.5 );
  if( !(size <= MAX_SIZE) )
    Pike_error( "The image is too large.\n" );
  return size < 1.0 ? 1 : (int)size;
}

static void draw( struct svg *svg, double orig_width, double orig_height,
                  double xscale, double yscale, int width, int height )
{
  cairo_status_t status;
  gboolean ok;

  svg->surface = cairo_image_surface_create( CAIRO_FORMAT_ARGB32,
                                             width, height );
  svg->cr = cairo_create( svg->surface );
  if( (status = cairo_status( svg->cr )) )
    Pike_error( "Failed to create cairo surface: %s.\n",
                cairo_status_to_string( status ) );

  cairo_scale( svg->cr, xscale, yscale );

#ifdef HAVE_RSVG_HANDLE_RENDER_DOCUMENT
  {
    /* This is before the scaling above. */
    RsvgRectangle viewport = { 0.0, 0.0, 0.0, 0.0 };
    viewport.width = orig_width;
    viewport.height = orig_height;
    ok = rsvg_handle_render_document( svg->handle, svg->cr, &viewport,
                                      &svg->err );
  }
#else
  /* NB: Obsoleted in librsvg-2.52. */
  ok = rsvg_handle_render_cairo( svg->handle, svg->cr );
#endif
  if( !ok )
    svg_error( svg, "draw" );

  cairo_surface_flush( svg->surface );
}

/* Pushes a new Image.Image on the stack. */
static struct image *push_image( int width, int height )
{
  push_static_text( "Image.Image" );
  APPLY_MASTER( "resolv", 1 );
  push_int( width );
  push_int( height );
  f_call_function( 3 );
  return (struct image *)Pike_sp[-1].u.object->storage;
}

/* Converts from premultiplied alpha. */
static inline COLORTYPE divide_alpha( unsigned INT32 color, int alpha )
{
  color = ((color & 0xff) * 0xff + alpha / 2) / alpha;
  return color > 0xff ? 0xff : color;
}

static void low__decode( const char *name, INT32 args, int header_only )
{
  struct svg svg;
  struct pike_string *data;
  struct mapping *opts = NULL;
  struct svalue *osp;
  double orig_width = 0.0, orig_height = 0.0, xscale, yscale;
  int width, height;
  ONERROR err;

  get_all_args( name, args, "%W.%G", &data, &opts );
  width = get_int_option( opts, "xsize" );
  height = get_int_option( opts, "ysize" );
  xscale = yscale = get_scale_option( opts );

  if( !is_encoded( data ) )
  {
    /* The byte order mark takes precedence over any declared encoding. */
    push_static_text( "\357\273\277" );
    ref_push_string( data );
    f_string_to_utf8( 1 );
    f_add( 2 );
    args++;
    data = Pike_sp[-1].u.string;
  }

  memset( &svg, 0, sizeof(svg) );
  SET_ONERROR( err, free_svg, &svg );

  svg.handle = rsvg_handle_new_from_data( STR0(data), data->len, &svg.err );
  if( !svg.handle )
    svg_error( &svg, "decode" );

  get_size( &svg, &orig_width, &orig_height );
  if( !(orig_width > 0.0 && orig_height > 0.0) )
    Pike_error( "The image is empty.\n" );

  if( width && height )
  {
    xscale = width / orig_width;
    yscale = height / orig_height;
  }
  else if( width )
  {
    xscale = yscale = width / orig_width;
    height = round_size( orig_height * yscale );
  }
  else if( height )
  {
    xscale = yscale = height / orig_height;
    width = round_size( orig_width * xscale );
  }
  else
  {
    width = round_size( orig_width * xscale );
    height = round_size( orig_height * yscale );
  }

  osp = Pike_sp;
  push_static_text( "xsize" ); push_int( width );
  push_static_text( "ysize" ); push_int( height );
  ref_push_string( literal_type_string ); push_static_text( "image/svg" );

  if( !header_only )
  {
    rgb_group *ip, *ap;
    const unsigned char *row;
    int stride, x, y;

    draw( &svg, orig_width, orig_height, xscale, yscale, width, height );

    push_static_text( "image" );
    ip = push_image( width, height )->img;
    push_static_text( "alpha" );
    ap = push_image( width, height )->img;

    row = cairo_image_surface_get_data( svg.surface );
    stride = cairo_image_surface_get_stride( svg.surface );
    for( y = 0; y < height; y++, row += stride )
    {
      const unsigned INT32 *argb = (const unsigned INT32 *)row;
      for( x = 0; x < width; x++, argb++, ip++, ap++ )
      {
        int alpha = *argb >> 24;
        if( alpha )
        {
          ap->r = ap->g = ap->b = alpha;
          ip->r = divide_alpha( *argb >> 16, alpha );
          ip->g = divide_alpha( *argb >> 8, alpha );
          ip->b = divide_alpha( *argb, alpha );
        }
      }
    }
  }

  CALL_AND_UNSET_ONERROR( err );

  f_aggregate_mapping( Pike_sp - osp );
  stack_pop_n_elems_keep_top( args );
}

static void f_decode_header( INT32 args )
/*! @decl mapping(string:string|int) decode_header(string data, @
 *!                                                mapping|void options)
 *!
 *! Reads the size of an SVG image, without drawing it.
 *!
 *! @param data
 *! @param options
 *!   The same as for @[_decode()].
 *!
 *! @returns
 *!   @mapping
 *!     @member string "type"
 *!       Always @expr{"image/svg"@}. Note that the registered MIME type is
 *!       @expr{"image/svg+xml"@}.
 *!     @member int(1..) "xsize"
 *!     @member int(1..) "ysize"
 *!       Width and height in pixels of the image that @[_decode()] returns
 *!       with the same options.
 *!   @endmapping
 *!
 *! @throws
 *!   Throws an error if the data isn't an SVG image, or if an option has
 *!   an invalid value.
 *!
 *! @seealso
 *!   @[_decode()]
 */
{
  low__decode( "decode_header", args, 1 );
}

static void f__decode( INT32 args )
/*! @decl mapping(string:Image.Image|string|int) _decode(string data, @
 *!                                                      mapping|void options)
 *!
 *! Draws an SVG image, including the alpha channel.
 *!
 *! @param data
 *!   The SVG file. This is either the contents of the file as they are, or
 *!   a string where the characters have been decoded. An 8-bit string that
 *!   is valid UTF-8 is always seen as the contents of a file.
 *!
 *! @param options
 *!   The size of the image. By default, the size given in the file is
 *!   used. If only the width or the height is known, or none of them, the
 *!   rest is taken from the view box. Without a view box, the image gets
 *!   room for everything that is drawn. Sizes are rounded to the nearest
 *!   whole number of pixels, but never to zero.
 *!   @mapping
 *!     @member int(1..32767) "xsize"
 *!     @member int(1..32767) "ysize"
 *!       Width and height in pixels. If only one of them is given, the
 *!       other is calculated to keep the proportions. If both are given,
 *!       the image is stretched to that size.
 *!     @member float|int "scale"
 *!       Scale the image. @expr{2.0@} gives an image that is twice as wide
 *!       and twice as high. Not used together with @expr{"xsize"@} or
 *!       @expr{"ysize"@}.
 *!   @endmapping
 *!
 *! @returns
 *!   @mapping
 *!     @member Image.Image "image"
 *!       The image. The colors are not multiplied by alpha. Pixels that
 *!       are completely transparent are black.
 *!     @member Image.Image "alpha"
 *!       The alpha channel. Always present.
 *!     @member string "type"
 *!       Always @expr{"image/svg"@}. Note that the registered MIME type is
 *!       @expr{"image/svg+xml"@}.
 *!     @member int(1..32767) "xsize"
 *!     @member int(1..32767) "ysize"
 *!       Width and height of the image in pixels.
 *!   @endmapping
 *!
 *! @throws
 *!   Throws an error if the data isn't an SVG image, if the image is empty
 *!   or larger than 32767 pixels in any direction, or if an option has an
 *!   invalid value.
 *!
 *! @note
 *!   Other files that the image refers to are not loaded. Images that are
 *!   included in the file with @expr{data:@} URLs work.
 *!
 *! @seealso
 *!   @[decode()], @[decode_layers()], @[decode_header()]
 */
{
  low__decode( "_decode", args, 0 );
}

static void f_decode_layers( INT32 args )
/*! @decl array(Image.Layer) decode_layers(string data, mapping|void options)
 *!
 *! Draws an SVG image as a layer, including the alpha channel.
 *!
 *! @param data
 *! @param options
 *!   The same as for @[_decode()].
 *!
 *! @returns
 *!   An array with one layer, that contains the whole image.
 *!
 *! @throws
 *!   Throws the same errors as @[_decode()].
 *!
 *! @seealso
 *!   @[_decode()], @[Image.Layer]
 */
{
  low__decode( "decode_layers", args, 0 );
  /* stack: mapping */
  push_static_text( "Image.Layer" );
  APPLY_MASTER( "resolv", 1 );
  /* stack: mapping Image.Layer */
  stack_swap();
  f_call_function( 2 );
  f_aggregate( 1 );
}

static void f_decode( INT32 args )
/*! @decl Image.Image decode(string data, mapping|void options)
 *!
 *! Draws an SVG image, without the alpha channel. Pixels that are
 *! completely transparent are black. Use @[_decode()] to get the alpha
 *! channel.
 *!
 *! @param data
 *! @param options
 *!   The same as for @[_decode()].
 *!
 *! @throws
 *!   Throws the same errors as @[_decode()].
 *!
 *! @seealso
 *!   @[_decode()], @[decode_layers()], @[decode_header()]
 */
{
  low__decode( "decode", args, 0 );
  push_static_text( "image" );
  f_index( 2 );
}
#endif

PIKE_MODULE_INIT
{
#ifdef HAVE_SVG
#ifdef HAVE_SVG_2_36_OR_NEWER
#if GLIB_MINOR_VERSION < 36
  /* Obsoleted in glib 2.36. */
  g_type_init(); /* Initialize the glib type system. */
#endif
#else
  rsvg_init(); /* Initialize librsvg */
#endif

  ADD_FUNCTION( "decode", f_decode, tFunc(tStr tOr(tMapping,tVoid), tObj), 0 );
  ADD_FUNCTION( "_decode", f__decode, tFunc(tStr tOr(tMapping,tVoid),
                                            tMap(tStr,tOr3(tInt,tStr,tObj))),
                0 );
  ADD_FUNCTION( "decode_layers", f_decode_layers,
                tFunc(tStr tOr(tMapping,tVoid), tArr(tObj)), 0 );
  ADD_FUNCTION( "decode_header", f_decode_header,
                tFunc(tStr tOr(tMapping,tVoid),tMap(tStr,tOr(tInt,tStr))), 0);
#endif
}

PIKE_MODULE_EXIT
{
}

/*! @endmodule
 */

/*! @endmodule
 */
