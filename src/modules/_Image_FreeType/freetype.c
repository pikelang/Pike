/*
|| This file is part of Pike. For copyright information see COPYRIGHT.
|| Pike is distributed under GPL, LGPL and MPL. See the file COPYING
|| for more information.
*/

#include "module.h"
#include "config.h"

#ifdef HAVE_LIBFT2

#include "pike_compiler.h"
#include "pike_error.h"
#include "pike_macros.h"
#include "constants.h"
#include "interpret.h"
#include "pike_threads.h"
#include "builtin_functions.h"
#include "module_support.h"
#include "operators.h"
#include "sprintf.h"
#include "../Image/image.h"

/* Freetype 2.6 defines a conflicting TYPEOF() macro. */
#undef TYPEOF

/* Some versions of Freetype define a SIZEOF_LONG that may be invalid.
 * Seen with /usr/sfw/include/freetype2/freetype/config/ftconfig.h
 * on Solaris 10.
 */
#undef SIZEOF_LONG

#ifndef HAVE_FT_FT2BUILD
#include <freetype/freetype.h>
#else
#include <ft2build.h>
#include FT_FREETYPE_H
#endif

#undef SIZEOF_LONG
/* Bad values for SIZEOF_LONG may cause bad values for FT_INT64. */
#undef FT_INT64

/* Restore the Pike TYPEOF() macro. */
#undef TYPEOF
#define TYPEOF(SVAL)    PIKE_TYPEOF(SVAL)
#endif /* HAVE_LIBFT2 */


#ifdef HAVE_LIBFT2

#if !defined(FT_ENC_TAG) && defined(FT_MAKE_TAG)
#define FT_ENC_TAG( value, _x1, _x2, _x3, _x4) \
        value = FT_MAKE_TAG( _x1, _x2, _x3, _x4 )
#endif /* !defined(FT_ENC_TAG) && defined(FT_MAKE_TAG) */

/* Not in older versions of FreeType. */
#ifndef FT_FACE_FLAG_COLOR
#define FT_FACE_FLAG_COLOR      ( 1L << 14 )
#endif

#define sp Pike_sp
#define fp Pike_fp

static FT_Library library;
static struct program *face_program;
#ifdef DYNAMIC_MODULE
static struct program *image_program;
#else
extern struct program *image_program;
#endif

struct face
{
  FT_Face face;
};

#define TFACE   ((struct face*)Pike_fp->current_storage)->face

#undef __FTERRORS_H__
#define FT_ERROR_START_LIST                             \
  static const struct image_ft_error_lookup {           \
    const char *sym;                                    \
    FT_Error code;                                      \
    const char *msg;                                    \
  } image_ft_error_lookup[] = {
#define FT_ERRORDEF(SYM, VAL, MSG) { TOSTR(SYM), VAL, MSG },
#define FT_ERROR_END_LIST                       \
  { NULL, 0, NULL },                            \
    };
#ifdef FT_ERRORS_H
#include FT_ERRORS_H
#else
#include <freetype/fterrors.h>
#endif

static const char *image_ft_error_message(FT_Error errcode)
{
  if (errcode) {
    const struct image_ft_error_lookup *entry;
    for (entry = image_ft_error_lookup; entry->sym; entry++) {
      if (entry->code == errcode)
        return entry->msg;
    }
  }
  return NULL;
}

static void image_ft_error(const char *msg, FT_Error errcode)
{
  const char *errmsg = image_ft_error_message(errcode);
  if (!errmsg) Pike_error("%s\n", msg);
  Pike_error("%s: %s\n", msg, errmsg);
}

/* The face isn't set if create() hasn't been called, e.g. in a class that
 * inherits Face, or if it failed.
 */
#define CHECK_FACE()                                    \
  do {                                                  \
    if( !TFACE ) Pike_error("No font is loaded.\n");    \
  } while(0)

/* Returns zero (the replacement character) for characters that aren't in
 * the font. NB: FreeType truncates the character code to 32 bits.
 */
static FT_UInt get_char_index( INT64 c )
{
  if( c < 0 || (UINT64)c > 0xffffffffU )
    return 0;
  return FT_Get_Char_Index( TFACE, (FT_ULong)c );
}

/*! @module Image */

/*! @module FreeType
 *! Pike glue for the FreeType2 library, @url{https://www.freetype.org/@}.
 */

/*! @class Face
 *! A FreeType font face. We recommend using the more generic font handling
 *! interfaces in @[Image.Fonts] instead.
 *!
 *! Characters are always drawn in shades of gray, also with color fonts.
 *!
 *! @example
 *!   Image.FreeType.Face face = Image.FreeType.Face("DejaVuSans.ttf");
 *!   face->set_size(0, 32);
 *!   Image.Image img = face->write_char('A')->img;
 */
#ifdef PIKE_NULL_IS_SPECIAL
static void image_ft_face_init( struct object *UNUSED(o) )
{
  TFACE = NULL;
}
#endif

static void image_ft_face_free( struct object *UNUSED(o) )
{
  if( TFACE )
    FT_Done_Face( TFACE );
}

/*! @decl mapping(string:int|Image.Image) write_char(int char)
 *!
 *! Render a character. The size must have been set with @[set_size]
 *! first.
 *!
 *! @param char
 *!   The character code in the selected encoding, normally Unicode. See
 *!   @[select_encoding].
 *!
 *! @returns
 *!   All measurements are in pixels.
 *!   @mapping
 *!     @member Image.Image "img"
 *!       The character in white on a black background. The image is only
 *!       as large as the character needs, so it's empty for e.g. a space.
 *!     @member int "x"
 *!       The distance from the current position to the left edge of the
 *!       image.
 *!     @member int "y"
 *!       The distance from the baseline up to the top edge of the image.
 *!     @member int "advance"
 *!       The distance from the current position to that of the next
 *!       character, without kerning.
 *!     @member int "ascender"
 *!       The distance from the baseline up to the top of a line. It's the
 *!       same for all characters in the font.
 *!     @member int "descender"
 *!       The distance from the baseline up to the bottom of a line, i.e.
 *!       it's normally negative. It's the same for all characters in the
 *!       font.
 *!     @member int "height"
 *!       The distance between the baselines of two lines. It's the same
 *!       for all characters in the font.
 *!   @endmapping
 *!
 *! @throws
 *!   An error is thrown if the character can't be rendered.
 *!
 *! @note
 *!   A character that is missing from the font isn't an error. It's
 *!   rendered as the replacement character of the font, often an empty
 *!   box.
 *!
 *! @seealso
 *!   @[get_kerning]
 */
static void image_ft_face_write_char( INT32 args )
{
  FT_GlyphSlot slot;
  FT_Error errcode;
  INT64 c;
  int x, y;
  struct image *i;
  struct object *o;
  rgb_group *d;

  get_all_args( NULL, args, "%l", &c );
  CHECK_FACE();

  /* NB: Bitmap fonts can be used without setting the size. */
  if( FT_IS_SCALABLE( TFACE ) &&
      !TFACE->size->metrics.x_ppem && !TFACE->size->metrics.y_ppem )
    Pike_error("The size must be set with set_size() first.\n");

  if( (errcode = FT_Load_Glyph( TFACE, get_char_index( c ),
                                FT_LOAD_RENDER )) )
  {
    /* Some bitmap fonts, e.g. in TrueType files, do need a size. */
    if( !TFACE->size->metrics.x_ppem && !TFACE->size->metrics.y_ppem )
      Pike_error("The size must be set with set_size() first.\n");
    image_ft_error("Failed to render the character", errcode);
  }
  slot = TFACE->glyph;
  pop_n_elems( args );

  push_static_text( "img" );
  push_int( slot->bitmap.width );
  push_int( slot->bitmap.rows );
  push_object( o = clone_object( image_program, 2 ) );
  i = ((struct image *)o->storage);
  d = i->img;
  if( slot->bitmap.pixel_mode == ft_pixel_mode_grays )
  {
    int p = slot->bitmap.pitch;
    int g = slot->bitmap.num_grays;
    unsigned char *s = slot->bitmap.buffer;
    if( s )
      for( y = 0; y<i->ysize; y++ )
        for( x = 0; x<i->xsize; x++ )
        {
          int pv = (s[ x + y*p ] * g) >> 8;
          d->r = pv;
          d->g = pv;
          d->b = pv;
          d++;
        }
  } else if( slot->bitmap.pixel_mode == ft_pixel_mode_mono ) {
    int p = slot->bitmap.pitch;
    unsigned char *s = slot->bitmap.buffer;
    p *= 8;
    if( s )
      for( y = 0; y<i->ysize; y++ )
        for( x = 0; x<i->xsize; x++ )
        {
          int pv =  ( ((s[(x + y*p) / 8]) << ((x + y*p) % 8)) & 128) ? 255 : 0;
          d->r = pv;
          d->g = pv;
          d->b = pv;
          d++;
        }
  } else if( slot->bitmap.pixel_mode == ft_pixel_mode_pal2 ||
             slot->bitmap.pixel_mode == ft_pixel_mode_pal4 ) {
    /* Bitmap fonts with 2 or 4 bits per pixel. */
    int bits = slot->bitmap.pixel_mode == ft_pixel_mode_pal2 ? 2 : 4;
    int per_byte = 8 / bits, max = (1 << bits) - 1;
    int p = slot->bitmap.pitch;
    unsigned char *s = slot->bitmap.buffer;
    if( s )
      for( y = 0; y<i->ysize; y++ )
        for( x = 0; x<i->xsize; x++ )
        {
          int shift = 8 - bits*(x % per_byte + 1);
          int pv = ((s[ x/per_byte + y*p ] >> shift) & max) * 255 / max;
          d->r = pv;
          d->g = pv;
          d->b = pv;
          d++;
        }
  } else
    Pike_error("Unhandled bitmap format received from renderer\n");

  push_static_text( "x" )  ; push_int( slot->bitmap_left );
  push_static_text( "y" )  ; push_int( slot->bitmap_top );
  push_static_text( "advance" )  ; push_int( (slot->advance.x+62) >> 6 );
  push_static_text( "descender" ); push_int( TFACE->size->metrics.descender>>6 );
  push_static_text( "ascender" ); push_int( TFACE->size->metrics.ascender>>6 );
  push_static_text( "height" ); push_int( TFACE->size->metrics.height>>6 );

  f_aggregate_mapping( 14 );
}

/*! @decl int get_kerning(int l, int r)
 *!
 *! Get the kerning between two characters, i.e. how much the distance
 *! between them should be adjusted. The size must have been set with
 *! @[set_size] first, or the result is always @expr{0@}.
 *!
 *! @param l
 *! @param r
 *!   The character codes of the left and the right character, in the
 *!   selected encoding. See @[select_encoding].
 *!
 *! @returns
 *!   The value to add to @expr{"advance"@} from @[write_char] for the left
 *!   character, in 1/64 pixels. It's negative if the characters should be
 *!   closer to each other, and @expr{0@} if the font has no kerning for
 *!   them. For scalable fonts it's rounded to whole pixels, so it's often
 *!   @expr{0@} for small sizes.
 *!
 *! @note
 *!   FreeType normally doesn't support kerning from the @tt{GPOS@} table,
 *!   which is the only kerning in many OpenType fonts. Newer versions can
 *!   be built with basic support for it.
 *!
 *! @seealso
 *!   @[attach_file], @[FACE_FLAG_KERNING]
 */
static void image_ft_face_get_kerning( INT32 args )
{
  INT64 l, r;
  FT_Vector kern;
  get_all_args( NULL, args, "%l%l", &l, &r );
  CHECK_FACE();
  if( FT_Get_Kerning( TFACE, get_char_index( l ), get_char_index( r ),
                      ft_kerning_default, &kern ) )
    kern.x = 0;
  pop_n_elems( args );
  push_int( kern.x );
}

/*! @decl void attach_file(string(8bit) file)
 *!
 *! Read additional data for the font from another file. This is mainly
 *! used for Type 1 fonts, which have the kerning in a separate
 *! @tt{.afm@} or @tt{.pfm@} file.
 *!
 *! @param file
 *!   The path of the file.
 *!
 *! @throws
 *!   An error is thrown if the file can't be read, or if the font format
 *!   doesn't support additional files.
 *!
 *! @seealso
 *!   @[get_kerning]
 */
static void image_ft_face_attach_file( INT32 args )
{
  char *path;
  FT_Error errcode;
  get_all_args( NULL, args, "%c", &path );
  CHECK_FACE();
  if ((errcode = FT_Attach_File( TFACE, path )))
    image_ft_error("Failed to attach file", errcode);
  pop_n_elems( args );
}

/*! @decl Face set_size(int(0..65535) width, int(0..65535) height)
 *!
 *! Set the size of the font. This must be done before @[write_char] and
 *! @[get_kerning] are used.
 *!
 *! @param width
 *! @param height
 *!   The nominal size of a character in pixels. If one of them is
 *!   @expr{0@}, the value of the other is used for both. If both are
 *!   @expr{0@}, the size of a scalable font is set to one pixel.
 *!   Characters may be larger than this size.
 *!
 *! @returns
 *!   The object itself.
 *!
 *! @throws
 *!   An error is thrown if the font doesn't have the size. This happens
 *!   for bitmap fonts, which only have some fixed sizes. They are listed
 *!   in @expr{"sizes"@} in the result from @[info].
 *!
 *! @seealso
 *!   @[info], @[FACE_FLAG_SCALABLE]
 */
static void image_ft_face_set_size( INT32 args )
{
  INT_TYPE w, h;
  FT_Error errcode;
  if( (args != 2) || (TYPEOF(sp[-args]) != TYPEOF(sp[1-args]))
      || (TYPEOF(sp[-args]) != T_INT) )
    Pike_error("Illegal arguments to set_size\n");
  w = sp[-2].u.integer;
  h = sp[-1].u.integer;
  /* NB: FreeType limits larger sizes to 65535. */
  if( w < 0 || w > 65535 )
    SIMPLE_ARG_TYPE_ERROR("set_size", 1, "int(0..65535)");
  if( h < 0 || h > 65535 )
    SIMPLE_ARG_TYPE_ERROR("set_size", 2, "int(0..65535)");
  CHECK_FACE();

  if((errcode = FT_Set_Pixel_Sizes( TFACE, w, h )))
    image_ft_error("Failed to set size", errcode);
  pop_n_elems( 2 );
  ref_push_object( fp->current_object );
}

/*! @decl array(string(8bit)|zero) list_encodings()
 *!
 *! List the encodings (character maps) in the font.
 *!
 *! @returns
 *!   The four character FreeType names of the encodings, e.g.
 *!   @expr{"unic"@} for Unicode, @expr{"symb"@} for symbol fonts,
 *!   @expr{"armn"@} for Apple Roman and @expr{"ADOB"@} for Adobe
 *!   Standard, or @expr{0@} for an encoding that FreeType doesn't have a
 *!   name for. The same encoding may be listed more than once.
 *!
 *! @seealso
 *!   @[select_encoding]
 */
static void image_ft_face_list_encodings( INT32 args )
{
  FT_Int enc_no;
  CHECK_FACE();
  pop_n_elems( args );
  for(enc_no=0; enc_no<TFACE->num_charmaps; enc_no++) {
    FT_Encoding e = TFACE->charmaps[enc_no]->encoding;
    if(e == ft_encoding_none)
      push_int( 0 );
    else {
      push_static_text( "%4c" );
      push_int( e );
      f_sprintf( 2 );
    }
  }
  f_aggregate( enc_no );
}

/*! @decl void select_encoding(string(8bit)|int encoding)
 *!
 *! Select the encoding of the character codes given to @[write_char] and
 *! @[get_kerning]. Unicode is selected from the start if the font has it,
 *! and otherwise Latin 1. If the font has neither, the first encoding that
 *! isn't for symbols is selected, if there is one.
 *!
 *! @param encoding
 *!   One of the values from @[list_encodings]. A name can also be given
 *!   as an integer, with the first character in the most significant
 *!   byte.
 *!
 *! @throws
 *!   An error is thrown if the font doesn't have the encoding.
 *!
 *! @seealso
 *!   @[list_encodings]
 */
static void image_ft_face_select_encoding( INT32 args )
{
  FT_Encoding e = 0;
  FT_Error er;
  if( args != 1 || (TYPEOF(sp[-args]) != PIKE_T_INT &&
                    TYPEOF(sp[-args]) != PIKE_T_STRING) )
    Pike_error("Illegal arguments to select_encoding\n");
  CHECK_FACE();
  if( TYPEOF(sp[-args]) == PIKE_T_INT ) {
    INT_TYPE i = sp[-args].u.integer;
    if( i < 0 || (UINT64)i > 0xffffffffU )
      Pike_error("Character encoding not available in this font\n");
    e = (i == 0? ft_encoding_none : (FT_Encoding)i);
  }
  else if( sp[-args].u.string->len != 4 || sp[-args].u.string->size_shift )
    Pike_error("Invalid encoding name in select_encoding\n");
  else {
    p_wchar0 *s = STR0(sp[-args].u.string);
    FT_ENC_TAG( e, s[0], s[1], s[2], s[3] );
  }
  er = FT_Select_Charmap(TFACE, e);
  if( er )
    image_ft_error("Character encoding not available in this font", er);
  pop_n_elems( args );
}

/*! @decl mapping(string:string|int|array(array(int))) info()
 *!
 *! Get information about the font.
 *!
 *! @returns
 *!   @mapping
 *!     @member string "family"
 *!       The font family, or @expr{"unknown"@}.
 *!     @member string "style"
 *!       The name of the font style, e.g. @expr{"Bold Italic"@}, or
 *!       @expr{"unknown"@}.
 *!     @member string "ps_name"
 *!       The PostScript name of the font. Only present if the font has
 *!       one.
 *!     @member int "face_count"
 *!       The number of faces in the font file. See @[create].
 *!     @member int "face_flags"
 *!       Properties of the font. A bitwise or of the @tt{FACE_FLAG_*@}
 *!       constants, e.g. @[FACE_FLAG_SCALABLE]. Other bits may also be
 *!       set.
 *!     @member int "style_flags"
 *!       The style of the font. A bitwise or of @[STYLE_FLAG_ITALIC] and
 *!       @[STYLE_FLAG_BOLD]. For variable fonts, bits 16 and up are the
 *!       number of named styles in the font. See @[create].
 *!     @member array(array(int)) "sizes"
 *!       The fixed sizes in the font. Each one is an array with the width
 *!       and the height to give to @[set_size]. Only present if the font
 *!       has fixed sizes, see @[FACE_FLAG_FIXED_SIZES].
 *!   @endmapping
 */
static void image_ft_face_info( INT32 args )
{
  int element_count = 10;
  const char *ps_name;

  CHECK_FACE();
  pop_n_elems( args );
  push_static_text( "family" );
  if( TFACE->family_name )
    push_text( TFACE->family_name );
  else
    push_static_text( "unknown" );
  push_static_text( "face_count" );
  push_int(TFACE->num_faces);
  push_static_text( "style" );
  if( TFACE->style_name )
    push_text( TFACE->style_name );
  else
    push_static_text( "unknown" );
  push_static_text( "face_flags" );  push_int( TFACE->face_flags );
  push_static_text( "style_flags" );  push_int( TFACE->style_flags );

  if( (ps_name = FT_Get_Postscript_Name( TFACE )) )
  {
    push_static_text( "ps_name" );
    push_text( ps_name );
    element_count += 2;
  }

  if( TFACE->num_fixed_sizes > 0 )
  {
    int i;
    push_static_text( "sizes" );
    for( i = 0; i < TFACE->num_fixed_sizes; i++ )
    {
      FT_Bitmap_Size *size = TFACE->available_sizes + i;
      check_stack( 3 );
#if FREETYPE_MAJOR*10000 + FREETYPE_MINOR*100 + FREETYPE_PATCH >= 20200
      /* The same rounding as when FreeType looks for a size. */
      push_int( (size->x_ppem + 32) >> 6 );
      push_int( (size->y_ppem + 32) >> 6 );
#else
      push_int( size->width );
      push_int( size->height );
#endif
      f_aggregate( 2 );
    }
    f_aggregate( TFACE->num_fixed_sizes );
    element_count += 2;
  }

  f_aggregate_mapping( element_count );
}

/*! @decl void create(string(8bit) font, int(0..)|void face_number)
 *!
 *! Load a font file. All formats supported by the FreeType library can be
 *! used, e.g. TrueType, OpenType, Type 1 and several bitmap formats.
 *!
 *! @param font
 *!   The path of the font file.
 *!
 *! @param face_number
 *!   The face to load, if the font file has more than one, e.g. a
 *!   TrueType collection (@tt{.ttc@}). The first face is @expr{0@}, which
 *!   is the default. The number of faces is @expr{"face_count"@} in the
 *!   result from @[info].
 *!
 *!   For variable fonts, bits 16 and up select one of the named styles in
 *!   the font, e.g. @expr{1<<16@} for the first one and @expr{2<<16@} for
 *!   the second one. @expr{0@} there gives the default style. The number
 *!   of styles is in the same bits in @expr{"style_flags"@} in the result
 *!   from @[info].
 *!
 *! @throws
 *!   An error is thrown if the file can't be read, if the format isn't
 *!   supported, or if there is no such face.
 *!
 *! @seealso
 *!   @[set_size]
 */
static void image_ft_face_create( INT32 args )
{
  FT_Error er;
  FT_Face face;
  char *font;
  INT_TYPE face_number = 0;
  FT_Encoding best_enc = ft_encoding_none;
  int enc_no, enc_score, best_enc_score = -2;

  get_all_args(NULL, args, "%c.%i", &font, &face_number);

  if (face_number < 0 || face_number > 0x7fffffff)
    SIMPLE_ARG_TYPE_ERROR("create", 2, "int(0..2147483647)");

  er = FT_New_Face( library, font, (FT_Long)face_number, &face );
  if( er == FT_Err_Unknown_File_Format )
    Pike_error("Failed to parse the font file %s\n", font);
  else if( er == FT_Err_Invalid_Argument && face_number )
    Pike_error("There is no face number %ld in the font file %s\n",
               (long)face_number, font);
  else if( er ) {
    const char *errmsg = image_ft_error_message(er);
    Pike_error("Failed to open the font file %s: %s\n", font,
               errmsg ? errmsg : "unknown error");
  }
  for(enc_no=0; enc_no<face->num_charmaps; enc_no++) {
    switch(face->charmaps[enc_no]->encoding) {
    case ft_encoding_symbol: enc_score = -1; break;
    case ft_encoding_unicode: enc_score = 2; break;
#if HAVE_DECL_FT_ENCODING_LATIN_1
    case ft_encoding_latin_1: enc_score = 1; break;
#endif
#if 0
      /* FIXME: Should we rate any of these? */
    case ft_encoding_none:
    case ft_encoding_latin_2:
    case ft_encoding_sjis:
    case ft_encoding_gb2312:
    case ft_encoding_big5:
    case ft_encoding_wansung:
    case ft_encoding_johab:
    case ft_encoding_adobe_standard:
    case ft_encoding_adobe_expert:
    case ft_encoding_adobe_custom:
    case ft_encoding_apple_roman:
#endif
    default: enc_score = 0; break;
    }
    if(enc_score > best_enc_score) {
      best_enc_score = enc_score;
      best_enc = face->charmaps[enc_no]->encoding;
    }
  }
  er = FT_Select_Charmap(face, best_enc);
  if( er ) {
    FT_Done_Face( face );
    Pike_error("Failed to set a character map for the font %pS\n",
               sp[-args].u.string);
  }

  /* NB: create() may be called more than once. */
  if( TFACE )
    FT_Done_Face( TFACE );
  TFACE = face;
}

/*! @endclass */

PIKE_MODULE_EXIT
{
  if( face_program )
    free_program( face_program );
}

/*! @decl constant FACE_FLAG_SCALABLE
 *! The font has outlines, and can be used in any size. Bitmap fonts don't
 *! have this flag.
 *!
 *! @seealso
 *!   @[Face.info]
 */

/*! @decl constant FACE_FLAG_FIXED_SIZES
 *! The font has bitmaps in some fixed sizes. If it's also
 *! @[FACE_FLAG_SCALABLE], other sizes can be used as well.
 *!
 *! @seealso
 *!   @[Face.info]
 */

/*! @decl constant FACE_FLAG_FIXED_WIDTH
 *! All characters have the same width.
 *!
 *! @seealso
 *!   @[Face.info]
 */

/*! @decl constant FACE_FLAG_SFNT
 *! The font uses the SFNT storage format, i.e. it's a TrueType or OpenType
 *! font.
 *!
 *! @seealso
 *!   @[Face.info]
 */

/*! @decl constant FACE_FLAG_HORIZONTAL
 *! The font has measurements for horizontal text. Nearly all fonts do.
 *!
 *! @seealso
 *!   @[Face.info]
 */

/*! @decl constant FACE_FLAG_VERTICAL
 *! The font has measurements for vertical text.
 *!
 *! @seealso
 *!   @[Face.info]
 */

/*! @decl constant FACE_FLAG_KERNING
 *! The font has kerning that @[Face.get_kerning] can use.
 *!
 *! @seealso
 *!   @[Face.info]
 */

/*! @decl constant FACE_FLAG_FAST_GLYPHS
 *! Deprecated in FreeType, and shouldn't be used.
 *!
 *! @seealso
 *!   @[Face.info]
 */

/*! @decl constant FACE_FLAG_MULTIPLE_MASTERS
 *! The font has several master designs that can be interpolated, e.g. a
 *! variable font.
 *!
 *! @seealso
 *!   @[Face.info]
 */

/*! @decl constant FACE_FLAG_GLYPH_NAMES
 *! The font has names for its glyphs.
 *!
 *! @seealso
 *!   @[Face.info]
 */

/*! @decl constant FACE_FLAG_COLOR
 *! The font has characters in color. They are drawn in shades of gray by
 *! @[Face.write_char].
 *!
 *! @seealso
 *!   @[Face.info]
 */

/*! @decl constant STYLE_FLAG_ITALIC
 *! The font is italic or oblique.
 *!
 *! @seealso
 *!   @[Face.info]
 */

/*! @decl constant STYLE_FLAG_BOLD
 *! The font is bold.
 *!
 *! @seealso
 *!   @[Face.info]
 */

/*! @endmodule */

/*! @endmodule */

PIKE_MODULE_INIT
{
  if( !FT_Init_FreeType( &library ) )
  {
    image_program = PIKE_MODULE_IMPORT(Image, image_program);
    if(!image_program) {
      yyerror("Could not load Image module.");
      return;
    }

    start_new_program( );
    ADD_STORAGE( struct face );

    ADD_FUNCTION("create",image_ft_face_create, tFunc(tStr8 tOr(tIntPos,tVoid),tVoid), 0 );
    ADD_FUNCTION("set_size",image_ft_face_set_size,tFunc(tInt16bit tInt16bit,tObj),0);
    ADD_FUNCTION("attach_file",image_ft_face_attach_file,tFunc(tStr8,tVoid),0);
    ADD_FUNCTION("list_encodings",image_ft_face_list_encodings,tFunc(tNone,tArr(tOr(tStr8, tZero))),0);
    ADD_FUNCTION("select_encoding",image_ft_face_select_encoding,tFunc(tOr(tStr8,tInt),tVoid),0);
    ADD_FUNCTION("info",image_ft_face_info,
                 tFunc(tNone,tMap(tStr,tOr3(tStr,tInt,tArr(tArr(tInt))))),0);
    ADD_FUNCTION("write_char",image_ft_face_write_char,
                 tFunc(tInt,tMap(tStr,tOr(tInt,tObjImpl_IMAGE_IMAGE))),0);
    ADD_FUNCTION("get_kerning",image_ft_face_get_kerning,
                 tFunc(tInt tInt,tInt),0);

#ifdef PIKE_NULL_IS_SPECIAL
    set_init_callback( image_ft_face_init );
#endif
    set_exit_callback( image_ft_face_free );

    face_program = end_program();
    add_program_constant("Face", face_program, 0 );
    add_integer_constant( "FACE_FLAG_SCALABLE", FT_FACE_FLAG_SCALABLE, 0 );
    add_integer_constant( "FACE_FLAG_FIXED_SIZES", FT_FACE_FLAG_FIXED_SIZES, 0 );
    add_integer_constant( "FACE_FLAG_FIXED_WIDTH", FT_FACE_FLAG_FIXED_WIDTH ,0);
    add_integer_constant( "FACE_FLAG_SFNT", FT_FACE_FLAG_SFNT, 0 );
    add_integer_constant( "FACE_FLAG_HORIZONTAL", FT_FACE_FLAG_HORIZONTAL, 0 );
    add_integer_constant( "FACE_FLAG_VERTICAL", FT_FACE_FLAG_VERTICAL, 0 );
    add_integer_constant( "FACE_FLAG_KERNING", FT_FACE_FLAG_KERNING, 0 );
    add_integer_constant( "FACE_FLAG_FAST_GLYPHS", FT_FACE_FLAG_FAST_GLYPHS, 0 );
    add_integer_constant( "FACE_FLAG_MULTIPLE_MASTERS", FT_FACE_FLAG_MULTIPLE_MASTERS, 0 );
    add_integer_constant( "FACE_FLAG_GLYPH_NAMES", FT_FACE_FLAG_GLYPH_NAMES, 0 );
    add_integer_constant( "FACE_FLAG_COLOR", FT_FACE_FLAG_COLOR, 0 );

    add_integer_constant( "STYLE_FLAG_ITALIC", FT_STYLE_FLAG_ITALIC, 0 );
    add_integer_constant( "STYLE_FLAG_BOLD", FT_STYLE_FLAG_BOLD, 0 );

  } else {
    yyerror("Failed to initialize FreeType.");
  }
}
#else
PIKE_MODULE_EXIT{}
PIKE_MODULE_INIT{}
#endif
