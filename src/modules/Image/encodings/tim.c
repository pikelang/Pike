/*
|| This file is part of Pike. For copyright information see COPYRIGHT.
|| Pike is distributed under GPL, LGPL and MPL. See the file COPYING
|| for more information.
*/

#include "global.h"
#include "image_machine.h"
#include <math.h>
#include <ctype.h>

#include "object.h"
#include "interpret.h"
#include "svalue.h"
#include "mapping.h"
#include "pike_error.h"
#include "operators.h"
#include "builtin_functions.h"
#include "module_support.h"
#include "pike_types.h"
#include "bignum.h"


#include "image.h"

#include "encodings.h"



extern struct program *image_program;

/*! @module Image
 */

/*! @module TIM
 *!
 *! Handle encoding and decoding of TIM images.
 *!
 *! TIM is the framebuffer format of the PSX game system.
 *! It is a simple, uncompressed, truecolor or CLUT format
 *! with a one bit alpha channel.
 */

/* See also "The TIM file format explained":
 *   https://www.psxdev.net/forum/viewtopic.php?t=109
 * and "Parsing PSX TIM Images with Typescript":
 *   https://jackrobinson.co.nz/blog/tim-image-parsing/
 */

/*! @decl object decode(string data)
 *! @decl object decode_alpha(string data)
 *! @decl mapping decode_header(string data)
 *! @decl mapping _decode(string data)
 *!
 *! decodes a TIM image
 *!
 *! The @[decode_header] and @[_decode]
 *! has these elements:
 *!
 *! @pre{
 *!    "image":object            - image object    \- not decode_header
 *!    "alpha":object            - decoded alpha   /
 *!
 *!    "type":"image/x-tim"      - image type
 *!    "xsize":int               - horizontal size in pixels
 *!    "ysize":int               - vertical size in pixels
 *!    "attr":int                - texture attributes
 *! @}
 *!
 *! The alpha is black for transparent pixels, white for opaque pixels
 *! and @expr{0x7f@} grey for pixels that are semi transparent when
 *! they are drawn with semi transparency. Images with 24 bit color
 *! have no alpha.
 */

#define MODE_CLUT4              0
#define MODE_CLUT8              1
#define MODE_DC15               2
#define MODE_DC24               3
#define MODE_MIXED              4
#define FLAG_CLUT               8


static void tim_decode_rect(INT32 attr, unsigned char *src, rgb_group *dst,
			    unsigned char *clut, int clutlength,
                            unsigned int h, unsigned int w,
                            unsigned int linelen)
{
  INT32 cnt = h * w;
  switch(attr&7) {
   case MODE_DC15:
     while(cnt--) {
       unsigned int p = src[0]|(src[1]<<8);
       dst->b = ((p&0x7c00)>>7)|((p&0x7000)>>12);
       dst->g = ((p&0x03e0)>>2)|((p&0x0380)>>7);
       dst->r = ((p&0x001f)<<3)|((p&0x001c)>>2);
       src+=2;
       dst++;
     }
     break;
   case MODE_DC24:
     {
       unsigned int x;
       while(h--) {
         unsigned char *line = src;
         for(x=0; x<w; x++) {
           dst->r = *line++;
           dst->g = *line++;
           dst->b = *line++;
           dst++;
         }
         src += linelen;
       }
     }
     break;
   case MODE_CLUT4:
     if (!clut)
       Pike_error("Malformed TIM image.\n");
     cnt = cnt/2;
     while(cnt--) {
       int i, cluti = (src[0]&0xf)*2;

       if (clutlength <= cluti + 1)
         Pike_error("Malformed TIM image.\n");

       for(i=0; i<2; i++)
       {
         unsigned int p = clut[cluti]|(clut[cluti+1]<<8);

         dst->b = ((p&0x7c00)>>7)|((p&0x7000)>>12);
         dst->g = ((p&0x03e0)>>2)|((p&0x0380)>>7);
         dst->r = ((p&0x001f)<<3)|((p&0x001c)>>2);
         dst++;
         cluti = (src[0]>>4)*2;

         if (clutlength <= cluti + 1)
           Pike_error("Malformed TIM image.\n");
       }
       src++;
     }
     break;
   case MODE_CLUT8:
     if (!clut)
       Pike_error("Malformed TIM image.\n");
     while(cnt--) {
       int cluti = (src[0])*2;
       unsigned int p;

       if (clutlength <= cluti + 1)
         Pike_error("Malformed TIM image.\n");

       p = clut[cluti]|(clut[cluti+1]<<8);

       dst->b = ((p&0x7c00)>>7)|((p&0x7000)>>12);
       dst->g = ((p&0x03e0)>>2)|((p&0x0380)>>7);
       dst->r = ((p&0x001f)<<3)|((p&0x001c)>>2);
       dst++;
       src++;
     }
     break;
  }
}

/* p is the 16 bit color. The high bit is the semi transparency flag. */
static void set_alpha(rgb_group *dst, unsigned int p)
{
  if(!p)                                  /* Transparent */
    dst->r = dst->g = dst->b = 0;
  else if((p&0x8000) && (p&0x7fff))       /* Semi transparent */
    dst->r = dst->g = dst->b = 0x7f;
  else                                    /* Opaque, including 0x8000, black */
    dst->r = dst->g = dst->b = 0xff;
}

#define CLUT_COLOR(i) (clut[(i)*2]|(clut[(i)*2+1]<<8))

static void tim_decode_alpha_rect(INT32 attr, unsigned char *src,
				  rgb_group *dst, unsigned char *clut,
				  unsigned int h, unsigned int w)
{
  /* Pixels rendereding on the PSX is made in one of two modes. One of
     them has semi transparency, but what mode to use is not indicated
     in the TIM as far as I know. Let's render everything in semi
     transparent mode with .5 from source and .5 from destination. */

  INT32 cnt = h * w;
  switch(attr&7) {
   case MODE_DC15:
     while(cnt--) {
       set_alpha(dst, src[0]|(src[1]<<8));
       src+=2;
       dst++;
     }
     break;
   case MODE_CLUT4:
     if (!clut)
       Pike_error("Malformed TIM image.\n");
     cnt = cnt/2;
     while(cnt--) {
       set_alpha(dst, CLUT_COLOR(src[0]&0xf));
       dst++;
       set_alpha(dst, CLUT_COLOR(src[0]>>4));
       src++;
       dst++;
     }
     break;
   case MODE_CLUT8:
     if (!clut)
       Pike_error("Malformed TIM image.\n");
     while(cnt--) {
       set_alpha(dst, CLUT_COLOR(src[0]));
       src++;
       dst++;
     }
     break;
  }
}

void img_tim_decode(INT32 args, int header_only)
{
  struct pike_string *str;
  unsigned char *s, *clut = NULL;
  int n=0, hasalpha=0, bsize=0, clutlength=0;
  ptrdiff_t len;
  INT32 attr;
  unsigned int h=0, w=0, linelen;

  get_all_args(NULL, args, "%n", &str);
  s=(unsigned char *)str->str;
  len = str->len;
  pop_n_elems(args-1);

  if(len < 12 || (s[0] != 0x10 || s[2] != 0 || s[3] != 0))
    Pike_error("not a TIM texture\n");
  else if(s[1] != 0)
    Pike_error("unknown version of TIM texture\n");

  s += 4; len -= 4;

  ref_push_string(literal_type_string);
  push_static_text("image/x-tim");
  n++;

  /* The other bits should be zero, but there are files where they
   * aren't. */
  attr = s[0]&0xf;

  s += 4; len -= 4;

  push_static_text("attr");
  push_int(attr);
  n++;

  if(attr&FLAG_CLUT) {
    bsize = s[0]|(s[1]<<8)|(s[2]<<16)|(s[3]<<24);
    /* The size includes the 12 bytes of header. */
    if (bsize > len || bsize < 12)
      Pike_error("Malformed TIM.\n");
    clut = s + 12;
    clutlength = bsize - 12;
#ifdef TIM_DEBUG
    fprintf(stderr, "bsize: %d\n", bsize);
#endif
    s += bsize; len -= bsize;
  }

  if (len < 12)
    Pike_error("Malformed TIM.\n");

  /* The size of the image data, including the 12 bytes of header. It
   * is wrong in some files, so it isn't used as the size. */
  bsize = s[0]|(s[1]<<8)|(s[2]<<16)|(s[3]<<24);
  s += 4; len -= 4;

  /* The width is in units of 16 bits in all modes. */
  linelen = (s[4]|(s[5]<<8))*2;

  switch(attr&7) {
   case MODE_DC15:
#ifdef TIM_DEBUG
     fprintf(stderr, "15bit\n");
     fprintf(stderr, "dx: %d, dy: %d\n", s[0]|(s[1]<<8), s[2]|(s[3]<<8));
#endif
     s += 4; len -= 4;
     w = s[0]|(s[1]<<8);
     h = s[2]|(s[3]<<8);
     s += 4; len -= 4;
     hasalpha = 1;
     break;
   case MODE_DC24:
#ifdef TIM_DEBUG
     fprintf(stderr, "24bit\n");
#endif
     s += 4; len -= 4;
     w = s[0]|(s[1]<<8);
     h = s[2]|(s[3]<<8);
     s += 4; len -= 4;
     if (h && (INT64)bsize == (INT64)(w*3 + (w&1))*h + 12) {
       /* Written by an old version of Pike, with the width in pixels. */
       linelen = w*3 + (w&1);
     } else
       w = linelen/3;
     hasalpha = 0;
     break;
   case MODE_CLUT4:
     /* dx and dy word ignored */
#ifdef TIM_DEBUG
     fprintf(stderr, "CLUT4\n");
     fprintf(stderr, "dx: %d, dy: %d\n", s[0]|(s[1]<<8), s[2]|(s[3]<<8));
#endif
     if (!(attr&FLAG_CLUT))
       Pike_error("Malformed TIM image (CLUT mode but no CLUT bit)\n");

     s += 4; len -= 4;
     w = (s[0]|(s[1]<<8))*4;
     h = s[2]|(s[3]<<8);
     s += 4; len -= 4;
     hasalpha = 1;
     break;
   case MODE_CLUT8:
     /* dx and dy word ignored */
#ifdef TIM_DEBUG
     fprintf(stderr, "CLUT8\n");
     fprintf(stderr, "dx: %d, dy: %d\n", s[0]|(s[1]<<8), s[2]|(s[3]<<8));
#endif
     if (!(attr&FLAG_CLUT))
       Pike_error("Malformed TIM image (CLUT mode but no CLUT bit)\n");
     s += 4; len -= 4;
     w = (s[0]|(s[1]<<8))*2;
     h = s[2]|(s[3]<<8);
     s += 4; len -= 4;
     hasalpha = 1;
     break;
   case MODE_MIXED:
#ifdef TIM_DEBUG
     fprintf(stderr, "Mixed\n");
#endif
     Pike_error("mixed TIMs not supported\n");
   default:
     Pike_error("unknown TIM format\n");
  }

  push_static_text("xsize");
  push_int(w);
  n++;
  push_static_text("ysize");
  push_int(h);
  n++;

#ifdef TIM_DEBUG
  fprintf(stderr, "w: %d, h: %d\n", w, h);
#endif

  if(!header_only) {
    struct object *o;
    struct image *img;
    INT32 pixels = 0;
    INT64 bytes_needed = (INT64)linelen * h;

    if (DO_INT32_MUL_OVERFLOW(h, w, &pixels))
      Pike_error("TIM Image too large.\n");

    if(len < bytes_needed)
      Pike_error("short pixel data (%ld < %ld)\n",
                 (long)len, (long)bytes_needed);

    push_static_text("image");
    push_int(w);
    push_int(h);
    o=clone_object(image_program,2);
    img=get_storage(o,image_program);
    push_object(o);
    n++;

    tim_decode_rect(attr, s, img->img, clut, clutlength, h, w, linelen);

    if(hasalpha) {
      push_static_text("alpha");
      push_int(w);
      push_int(h);
      o=clone_object(image_program,2);
      img=get_storage(o,image_program);
      push_object(o);
      n++;

      tim_decode_alpha_rect(attr, s, img->img, clut, h, w);
    }
  }

  f_aggregate_mapping(2*n);

  stack_swap();
  pop_stack();
}

static void image_tim_f_decode(INT32 args)
{
   img_tim_decode(args,0);
   push_constant_text("image");
   f_index(2);
}

static void image_tim_f_decode_alpha(INT32 args)
{
   img_tim_decode(args,0);
   push_constant_text("alpha");
   f_index(2);
}

void image_tim_f_decode_header(INT32 args)
{
   img_tim_decode(args,1);
}

void image_tim_f__decode(INT32 args)
{
   img_tim_decode(args,0);
}

/*! @decl string encode(Image.Image image, void|int(2..3) mode)
 *!
 *! Encodes a TIM image.
 *!
 *! @param mode
 *!   Pixel format:
 *!   @int
 *!     @value 2
 *!       15 bit color (default). Black pixels get the transparency bit
 *!       set, which makes them black instead of transparent.
 *!     @value 3
 *!       24 bit color.
 *!   @endint
 */
static void image_tim_f_encode(INT32 args)
{
  struct image *img = NULL;
  size_t x, y;
  rgb_group *s;
  struct pike_string *res = NULL;
  p_wchar0 *pos;
  int encoding = MODE_DC15;
  size_t image_size = 0, width;

  if (!args) {
     SIMPLE_WRONG_NUM_ARGS_ERROR("encode", 1);
  }

  if (TYPEOF(Pike_sp[-args]) != PIKE_T_OBJECT ||
      !(img = get_storage(Pike_sp[-args].u.object, image_program))) {
    SIMPLE_ARG_TYPE_ERROR("encode", 1, "Image.Image");
  }

  if (!img->img) {
    PIKE_ERROR("encode", "No image.\n", Pike_sp, args);
  }

  if ((img->xsize & ~0xffff) || (img->ysize & ~0xffff)) {
    PIKE_ERROR("encode", "Invalid dimensions.\n", Pike_sp, args);
  }

  if (args>1) {
    if ((TYPEOF(Pike_sp[1-args]) != PIKE_T_INT) ||
        ((Pike_sp[1-args].u.integer != MODE_DC15) &&
         (Pike_sp[1-args].u.integer != MODE_DC24))) {
      SIMPLE_ARG_TYPE_ERROR("encode", 2, "int(2..3)");
    }
    encoding = Pike_sp[1-args].u.integer;
  }

  /* The width in the header is in units of 16 bits. */
  width = img->xsize;
  if (encoding == MODE_DC24) {
    width = (width*3 + 1)/2;
    if (width > 0xffff)
      PIKE_ERROR("encode", "Invalid dimensions.\n", Pike_sp, args);
  }

  if (encoding == MODE_DC24) {
    /* 12 bytes of header.
     * 3 bytes per pixel
     * 1 byte padding per line if the width is odd.
     */
    image_size = width * 2 * img->ysize + 12;
  } else {
    /* MODE_DC15
     *
     * 12 bytes of header.
     * 2 bytes per pixel
     */
    image_size = width * 2 * img->ysize + 12;
  }

  /* 8 bytes of file header. */
  res = begin_shared_string(image_size + 8);
  pos = STR0(res);

  *pos++ = 0x10;
  *pos++ = 0x0;
  *pos++ = 0x0;
  *pos++ = 0x0;
  *pos++ = encoding;
  *pos++ = 0x0;
  *pos++ = 0x0;
  *pos++ = 0x0;

  /* No CLUT for DC15 and DC24. */

  /* Number of bytes of image data including header (32bit). */
  *pos++ = image_size & 0xff;
  *pos++ = (image_size>>8) & 0xff;
  *pos++ = (image_size>>16) & 0xff;
  *pos++ = (image_size>>24) & 0xff;

  /* Texture position x, y (16 + 16 bit). */
  *pos++ = 0x00;
  *pos++ = 0x00;
  *pos++ = 0x00;
  *pos++ = 0x00;

  /* Texture width (16bit). */
  *pos++ = width & 0xff;
  *pos++ = (width>>8) & 0xff;

  /* Texture height (16bit). */
  y = (size_t)img->ysize;
  *pos++ = y & 0xff;
  *pos++ = (y>>8) & 0xff;

  s = img->img;
  if (encoding == MODE_DC24) {
    /* Direct color 24bit. */
    for (y = (size_t)img->ysize; y--;) {
      for (x = (size_t)img->xsize; x--;) {
        *pos++ = s->r;
        *pos++ = s->g;
        *pos++ = s->b;
        s++;
      }
      if (img->xsize & 1) {
        *pos++ = 0x00;	/* Pad to 16bit. */
      }
    }
  } else {
    /* Direct color 15+1bit. */
    for (y = (size_t)img->ysize; y--;) {
      for (x = (size_t)img->xsize; x--;) {
        unsigned char r = s->r>>3;
        unsigned char g = s->g>>3;
        unsigned char b = s->b>>3;
        unsigned int c = r | (g << 5) | (b << 10);
        if (!c) {
          /* Transparent -- Set STP to get black. */
          c |= 0x8000;
        }
        *pos++ = c & 0xff;
        *pos++ = (c>>8) & 0xff;
        s++;
      }
    }
  }

  push_string(end_shared_string(res));
}


void init_image_tim(void)
{
  ADD_FUNCTION( "decode",  image_tim_f_decode,  tFunc(tStr,tObj), 0);
  ADD_FUNCTION( "decode_alpha",  image_tim_f_decode_alpha,  tFunc(tStr,tObj), 0);
  ADD_FUNCTION( "_decode", image_tim_f__decode, tFunc(tStr,tMapping), 0);
  ADD_FUNCTION( "decode_header", image_tim_f_decode_header, tFunc(tStr,tMapping), 0);

  ADD_FUNCTION( "encode",  image_tim_f_encode,
                tFunc(tObj tOr3(tInt2, tInt3, tVoid), tStr), 0);
}

void exit_image_tim(void)
{
}

/*! @endmodule
 */

/*! @endmodule
 */
