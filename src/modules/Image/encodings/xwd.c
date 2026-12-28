/* -*- mode: C; c-basic-offset: 3; -*-
|| This file is part of Pike. For copyright information see COPYRIGHT.
|| Pike is distributed under GPL, LGPL and MPL. See the file COPYING
|| for more information.
*/

/*! @module Image
 */

/*! @module XWD
 *!
 *! This submodule keeps the XWD (X Windows Dump)
 *! decode capabilities of the @[Image] module.
 *!
 *! XWD is the output format for the xwd program.
 *!
 *! Simple decoding:
 *!
 *! @[decode]
 *!
 *! Advanced decoding:
 *!
 *! @[_decode]
 *!
 *! @seealso
 *!   @[Image], @[Image.Image], @[Image.PNM], @[Image.X]
 */
#include "global.h"
#include "image_machine.h"

#include <math.h>
#include <ctype.h>

#ifdef HAVE_NETINET_IN_H
#include <netinet/in.h>
#endif
#ifdef HAVE_SYS_SOCKET_H
#include <sys/socket.h>
#endif

#include "stralloc.h"
#include "object.h"
#include "interpret.h"
#include "svalue.h"
#include "pike_error.h"
#include "mapping.h"

#include "image.h"
#include "builtin_functions.h"
#include "operators.h"
#include "encodings.h"
#include "pike_types.h"

#define sp Pike_sp

extern struct program *image_colortable_program;
extern struct program *image_program;

void image_x_decode_truecolor_masks(INT32 args);
void image_x_decode_pseudocolor(INT32 args);
void image_x_convert_xy_to_z(INT32 args);

/*! @decl mapping _decode(string data)
 *! @decl mapping decode_header(string data)
 *!
 *! Decodes XWD data and returns the result.
 *!
 *! All visual classes (StaticGray, GrayScale, StaticColor, PseudoColor,
 *! TrueColor and DirectColor) and pixmap formats (XYBitmap, XYPixmap and
 *! ZPixmap) are supported. Images with a colormap can have at most 8 bits
 *! per pixel. Colors with more than 8 bits per channel, such as those from
 *! a 30 bit display, are reduced to 8 bits.
 *!
 *! @returns
 *!   the decoded image as a mapping
 *!
 *! @note
 *!   This function may throw errors upon illegal or unknown XWD data.
 *!   The missing pixels in a truncated file are black, but it's an error
 *!   if almost all of the data is missing.
 *!
 *! @seealso
 *!   @[decode]
 */

static inline unsigned long int_from_32bit(unsigned char *data)
{
   return ((unsigned long)data[0]<<24)|(data[1]<<16)|(data[2]<<8)|(data[3]);
}

static inline unsigned long int_from_16bit(unsigned char *data)
{
   return (data[0]<<8)|(data[1]);
}

#define CARD32n(S,N) int_from_32bit((unsigned char*)(S)->str+(N)*4)

struct xwd_header
{
   unsigned INT32 header_size;      /* Header size + window name */

   unsigned INT32 file_version;     /* = XWD_FILE_VERSION above */
   unsigned INT32 pixmap_format;    /* ZPixmap or XYPixmap */
   unsigned INT32 pixmap_depth;     /* Pixmap depth */
   unsigned INT32 pixmap_width;     /* Pixmap width */
   unsigned INT32 pixmap_height;    /* Pixmap height */
   unsigned INT32 xoffset;          /* Bitmap x offset, normally 0 */
   unsigned INT32 byte_order;       /* of image data: MSBFirst, LSBFirst */

   unsigned INT32 bitmap_unit;      /* scanline padding for bitmaps */

   unsigned INT32 bitmap_bit_order; /* bitmaps only: MSBFirst, LSBFirst */

   unsigned INT32 bitmap_pad;       /* scanline padding for pixmaps */

   unsigned INT32 bits_per_pixel;   /* Bits per pixel */

   /* bytes_per_line is pixmap_width padded to bitmap_unit (bitmaps)
    * or bitmap_pad (pixmaps).  It is the delta (in bytes) to get
    * to the same x position on an adjacent row. */
   unsigned INT32 bytes_per_line;
   unsigned INT32 visual_class;     /* Class of colormap */
   unsigned INT32 red_mask;         /* Z red mask */
   unsigned INT32 green_mask;       /* Z green mask */
   unsigned INT32 blue_mask;        /* Z blue mask */
   unsigned INT32 bits_per_rgb;     /* Log2 of distinct color values */
   unsigned INT32 colormap_entries; /* Number of entries in colmap unused?*/
   unsigned INT32 ncolors;          /* Number of XWDColor structures */
   unsigned INT32 window_width;     /* Window width */
   unsigned INT32 window_height;    /* Window height */
   unsigned INT32 window_x;         /* Window upper left X coordinate */
   unsigned INT32 window_y;         /* Window upper left Y coordinate */
   unsigned INT32 window_bdrwidth;  /* Window border width */
};

/* Convert the image data on the top of the stack, so that it can be decoded
 * as a ZPixmap, and update the header accordingly.
 */
static void image_xwd_unpack(struct xwd_header *header)
{
   UINT64 row_bits, row_bytes;
   int planes = header->pixmap_format != 2;

   if (header->pixmap_format > 2)
      Pike_error("Image.XWD._decode: Unknown pixmap format %u.\n",
                 header->pixmap_format);

   if (!header->pixmap_format)
      header->pixmap_depth = 1;                 /* XYBitmap */

   /* Use the real length of the rows if it's valid, since it doesn't
    * always agree with bitmap_pad. */
   row_bits = (UINT64)header->pixmap_width *
      (planes ? 1 : header->bits_per_pixel);
   if (header->bytes_per_line <= 0x0fffffff &&
       header->bytes_per_line >= (row_bits + 7)/8 &&
       header->bytes_per_line)
      header->bitmap_pad = header->bytes_per_line * 8;
   else if (!header->bitmap_pad || header->bitmap_pad > 0x7fffffff)
      header->bitmap_pad = 8;

   /* Bitmaps are stored in units of 8, 16 or 32 bits. The bytes in them are
    * reversed if the byte order differs from the bit order. */
   if ((planes || header->bits_per_pixel == 1) &&
       (header->bitmap_unit == 16 || header->bitmap_unit == 32) &&
       !header->byte_order != !header->bitmap_bit_order)
   {
      struct pike_string *data = sp[-1].u.string;
      struct pike_string *res = begin_shared_string(data->len);
      ptrdiff_t i, unit = header->bitmap_unit/8;
      for (i = 0; i < data->len; i++)
      {
         ptrdiff_t from = i - i%unit + unit - 1 - i%unit;
         STR0(res)[i] = from < data->len ? STR0(data)[from] : 0;
      }
      pop_stack();
      push_string(end_shared_string(res));
   }

   row_bytes = ((row_bits + header->bitmap_pad - 1) / header->bitmap_pad *
                header->bitmap_pad + 7) / 8;

   /* Remove the unused pixels at the start of every row. xoffset is only
    * used with one bit per pixel. Ignore it if there is no room for it. */
   if ((planes || header->bits_per_pixel == 1) && header->xoffset &&
       ((UINT64)header->xoffset + header->pixmap_width + 7)/8 <= row_bytes)
   {
      struct pike_string *data = sp[-1].u.string;
      struct pike_string *res = begin_shared_string(data->len);
      size_t len = data->len, row, i;
      size_t skip = header->xoffset/8;
      int bit = header->xoffset & 7;
      for (row = 0; row < len; row += row_bytes)
      {
         size_t left = MINIMUM(len - row, (size_t)row_bytes);
         unsigned char *from = STR0(data) + row;
         for (i = 0; i < left; i++)
         {
            unsigned int a = i + skip < left ? from[i + skip] : 0;
            unsigned int b = i + skip + 1 < left ? from[i + skip + 1] : 0;
            STR0(res)[row + i] = (unsigned char)
               (header->bitmap_bit_order ? ((a<<8) | b) >> (8 - bit) :
                (a | (b<<8)) >> bit);
         }
      }
      pop_stack();
      push_string(end_shared_string(res));
   }

   /* Don't create a huge image from a small damaged file.
    * image_x_convert_xy_to_z() checks the size of the bitplanes. */
   if (!planes && header->pixmap_height &&
       row_bytes > ((UINT64)sp[-1].u.string->len*16 + 0x100000) /
         header->pixmap_height)
      Pike_error("Image.XWD._decode: Too little image data.\n");

   if (planes)
   {
      push_int(header->pixmap_width);
      push_int(header->pixmap_height);
      push_int(header->pixmap_depth);
      push_int(header->bitmap_pad);
      push_int(header->bitmap_bit_order != 0);
      push_int(header->byte_order != 0);
      image_x_convert_xy_to_z(7);
      header->pixmap_format = 2;
      header->bits_per_pixel = (header->pixmap_depth + 7) & ~7;
      header->bitmap_pad = 8;
   }
}

/* Push a colortable from black to white, for grayscale images without a
 * colormap. NB: 0 is white in images with only one bit.
 */
static void push_gray_colortable(unsigned INT32 depth)
{
   int i, n;
   if (depth < 1 || depth > 8)
      Pike_error("Image.XWD._decode: Unsupported depth %u.\n", depth);
   n = 1<<depth;
   check_stack(n + 3);
   for (i = 0; i < n; i++)
   {
      int v = i*255/(n-1);
      if (depth == 1) v = 255 - v;
      push_int(v);
      push_int(v);
      push_int(v);
      f_aggregate(3);
   }
   f_aggregate(n);
   push_object(clone_object(image_colortable_program, 1));
}

void img_xwd__decode(INT32 args,int header_only,int skipcmap)
{
   struct object *co=NULL;

   struct pike_string *s;

   struct xwd_header header;

   int n=0;
   int cmap_fits;

   ONERROR uwp;

   if (args<1 || TYPEOF(sp[-args]) != T_STRING)
      Pike_error("Image.XWD._decode(): Illegal arguments\n");

   s=sp[-args].u.string;

   /* header_size = SIZEOF(XWDheader) + length of null-terminated
    * window name. */

   if (s->len<4)
      Pike_error("Image.XWD._decode: header to small\n");
   header.header_size=CARD32n(s,0);

   if ((size_t)s->len < header.header_size || s->len<100)
      Pike_error("Image.XWD._decode: header to small\n");

   header.file_version=CARD32n(s,1);

   if (header.file_version!=7)
      Pike_error("Image.XWD._decode: don't understand any other file format than 7\n");

   add_ref(s);
   pop_n_elems(args);
   SET_ONERROR(uwp,do_free_string,s);

   header.pixmap_format=CARD32n(s,2);
   header.pixmap_depth=CARD32n(s,3);
   header.pixmap_width=CARD32n(s,4);
   header.pixmap_height=CARD32n(s,5);
   header.xoffset=CARD32n(s,6);
   header.byte_order=CARD32n(s,7);
   header.bitmap_unit=CARD32n(s,8);
   header.bitmap_bit_order=CARD32n(s,9);
   header.bitmap_pad=CARD32n(s,10);
   header.bits_per_pixel=CARD32n(s,11);
   header.bytes_per_line=CARD32n(s,12);
   header.visual_class=CARD32n(s,13);
   header.red_mask=CARD32n(s,14);
   header.green_mask=CARD32n(s,15);
   header.blue_mask=CARD32n(s,16);
   header.bits_per_rgb=CARD32n(s,17);
   header.colormap_entries=CARD32n(s,18);
   header.ncolors=CARD32n(s,19);
   header.window_width=CARD32n(s,20);
   header.window_height=CARD32n(s,21);
   header.window_x=CARD32n(s,22);
   header.window_y=CARD32n(s,23);
   header.window_bdrwidth=CARD32n(s,24);

   push_static_text("header_size");
   push_int(header.header_size);
   push_static_text("file_version");
   push_int(header.file_version);
   push_static_text("pixmap_format");
   push_int(header.pixmap_format);
   push_static_text("pixmap_depth");
   push_int(header.pixmap_depth);
   push_static_text("pixmap_width");
   push_int(header.pixmap_width);

   push_static_text("pixmap_height");
   push_int(header.pixmap_height);
   push_static_text("xoffset");
   push_int(header.xoffset);
   push_static_text("byte_order");
   push_int(header.byte_order);
   push_static_text("bitmap_unit");
   push_int(header.bitmap_unit);
   push_static_text("bitmap_bit_order");
   push_int(header.bitmap_bit_order);

   push_static_text("bitmap_pad");
   push_int(header.bitmap_pad);
   push_static_text("bits_per_pixel");
   push_int(header.bits_per_pixel);
   push_static_text("bytes_per_line");
   push_int(header.bytes_per_line);
   push_static_text("visual_class");
   push_int(header.visual_class);
   push_static_text("red_mask");
   push_int(header.red_mask);

   push_static_text("green_mask");
   push_int(header.green_mask);
   push_static_text("blue_mask");
   push_int(header.blue_mask);
   push_static_text("bits_per_rgb");
   push_int(header.bits_per_rgb);
   push_static_text("colormap_entries");
   push_int(header.colormap_entries);
   push_static_text("ncolors");
   push_int(header.ncolors);

   push_static_text("window_width");
   push_int(header.window_width);
   push_static_text("window_height");
   push_int(header.window_height);
   push_static_text("window_x");
   push_int(header.window_x);
   push_static_text("window_y");
   push_int(header.window_y);
   push_static_text("window_bdrwidth");
   push_int(header.window_bdrwidth);

   n+=25;

   ref_push_string(literal_type_string);
   push_static_text("image/x-xwd");
   n++;

   /* the size of the header is 100 bytes, name is null-terminated */
   push_static_text("windowname");
   if (header.header_size > sizeof(header))
      push_string(make_shared_binary_string(s->str + sizeof(header),
                                            header.header_size-sizeof(header)-1));
   else
      push_int(0);
   n++;

   /* header.ncolors XWDColor structs. Divide, since the size of them
    * may overflow. */
   cmap_fits = header.ncolors <= ((size_t)s->len-header.header_size)/12;

   /* NB: The cmap needs to be decoded if the image is to be decoded. */
   if (!skipcmap || !header_only ||
       header.visual_class==3 ||
       header.visual_class==5)
   {
      if (header.ncolors) {
         push_static_text("colors");
         if (cmap_fits)
         {
            unsigned long i;

            check_stack((ptrdiff_t)header.ncolors+10);

            if (skipcmap)
               push_int(0);
            else
            {
               for (i=0; i<header.ncolors; i++)
               {
                  push_int(int_from_32bit((unsigned char*)s->str+header.header_size+i*12 +0));
                  push_int(int_from_16bit((unsigned char*)s->str+header.header_size+i*12 +4));
                  push_int(int_from_16bit((unsigned char*)s->str+header.header_size+i*12 +6));
                  push_int(int_from_16bit((unsigned char*)s->str+header.header_size+i*12 +8));
                  push_int(*(unsigned char*)(s->str+header.header_size+i*12 +10));
                  push_int(*(unsigned char*)(s->str+header.header_size+i*12 +11));
                  f_aggregate(6);
               }
               f_aggregate(header.ncolors);
            }

            push_static_text("colortable");

            for (i=0; i<header.ncolors; i++)
            {
               push_int(int_from_16bit((unsigned char*)s->str+header.header_size+i*12 +4)>>8);
               push_int(int_from_16bit((unsigned char*)s->str+header.header_size+i*12 +6)>>8);
               push_int(int_from_16bit((unsigned char*)s->str+header.header_size+i*12 +8)>>8);
               f_aggregate(3);
            }

            f_aggregate(header.ncolors);
            push_object(co=clone_object(image_colortable_program,1));
         }
         else
         {
            f_aggregate(0); /* no room for colors */
            push_static_text("colortable");
            push_int(0);
         }
         n+=2;
         skipcmap=0;
      }
   }

   if (!header_only)
   {
      n++;
      push_static_text("image");

      /* There is no image data either. */
      if (!cmap_fits)
         Pike_error("Image.XWD._decode: Too little colormap data.\n");

      {
         size_t offset = (size_t)header.header_size +
           (size_t)header.ncolors*12;

         push_string(make_shared_binary_string(s->str+offset,
                                               s->len-offset));
         image_xwd_unpack(&header);
      }

      switch (header.visual_class)
      {
         /*
           #define StaticGray              0
           #define GrayScale               1
           #define StaticColor             2
           #define PseudoColor             3
           #define TrueColor               4
           #define DirectColor             5
         */
         case 4: /* TrueColor */
         case 5: /* DirectColor */
            push_int(header.pixmap_width);
            push_int(header.pixmap_height);
            push_int(header.bits_per_pixel);
            push_int(header.bitmap_pad);
            push_int(header.byte_order!=1);
            push_int(header.red_mask);
            push_int(header.green_mask);
            push_int(header.blue_mask);
            if (!co || header.visual_class == 4)
               image_x_decode_truecolor_masks(9);
            else
            {
               ref_push_object(co);
               image_x_decode_truecolor_masks(10);
            }
            break;

         case 0: /* StaticGray */
         case 1: /* GrayScale */
         case 2: /* StaticColor */
         case 3: /* PseudoColor */
            push_int(header.pixmap_width);
            push_int(header.pixmap_height);
            push_int(header.bits_per_pixel);
            push_int(header.bitmap_pad);
            if (header.bits_per_pixel == 1)
               push_int(header.bitmap_bit_order!=1);
            else
               push_int(header.byte_order!=1);
            if (co)
               ref_push_object(co);
            else if (header.visual_class <= 1)
               push_gray_colortable(header.pixmap_depth);
            else
               Pike_error("Image.XWD._decode: No colormap.\n");
            image_x_decode_pseudocolor(7);
            break;

         default:
            Pike_error("Image.XWD._decode: Unknown visual class %u.\n",
                       header.visual_class);
      }
   }

   free_string(s);

   f_aggregate_mapping(n*2);

   UNSET_ONERROR(uwp);
}

void image_xwd__decode(INT32 args)
{
   img_xwd__decode(args,0,0);
}

void image_xwd_decode_header(INT32 args)
{
   img_xwd__decode(args,1,0);
}

/*! @decl object decode(string data)
 *!
 *! Simple decodes a XWD image file.
 */

static void image_xwd_decode(INT32 args)
{
   if (!args)
      Pike_error("Image.XWD.decode: missing argument\n");

   pop_n_elems(args-1);
   push_int(1);
   img_xwd__decode(2,0,1);

   push_static_text("image");
   f_index(2);
}

/*! @decl string encode(object image)
 *!
 *! Encode an image to an XWD image file.
 *!
 *! Currently always encodes the image to
 *! ZPixmap 24bit TrueColor in MSBFirst byteorder
 *! with no colormap or padding, and an empty title.
 *!
 *! @note
 *!   Other programs couldn't read the result in Pike 9.0 and earlier.
 */

static void image_xwd_encode(INT32 args)
{
   struct image *img = NULL;
   struct pike_string *res = NULL;
   size_t image_size = 0;
   struct xwd_header *header;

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

   image_size = (size_t)img->xsize * img->ysize * sizeof(rgb_group);

   /* The header is followed by the title, which is only a NUL. xwud
    * doesn't accept files without it. */
   res = begin_shared_string(image_size + sizeof(struct xwd_header) + 1);
   header = (void *)STR0(res);

   header->header_size = sizeof(struct xwd_header) + 1; /* Empty title. */
   header->file_version = 7;
   header->pixmap_format = 2;           /* ZPixmap. */
   header->pixmap_depth = 24;
   header->pixmap_width = img->xsize;
   header->pixmap_height = img->ysize;
   header->xoffset = 0;
   /* The bytes are red, green and blue, so this is MSBFirst with the usual
    * masks. NB: xwud ignores the masks. */
   header->byte_order = 1;
   header->bitmap_unit = 32;
   header->bitmap_bit_order = 1;
   header->bitmap_pad = 8;
   header->bits_per_pixel = sizeof(rgb_group) * 8;
   header->bytes_per_line = img->xsize * (unsigned INT32)sizeof(rgb_group);
   header->visual_class = 4;            /* TrueColor. */
   header->red_mask = 0xff0000;
   header->green_mask = 0xff00;
   header->blue_mask = 0xff;
   header->bits_per_rgb = 8;
   header->colormap_entries = 0;        /* No colortable. */
   header->ncolors = 0;
   header->window_width = img->xsize;
   header->window_height = img->ysize;
   header->window_x = 0;
   header->window_y = 0;
   header->window_bdrwidth = 0;

#if PIKE_BYTEORDER != 4321
   {
      unsigned INT32 *fixup = &header->header_size;
      while (fixup <= &header->window_bdrwidth) {
         *fixup = htonl(*fixup);
         fixup++;
      }
   }
#endif

   /* FIXME: Add a non-empty color table to make old versions of Pike happy? */

   STR0(res)[sizeof(struct xwd_header)] = 0;
   memcpy(STR0(res) + sizeof(struct xwd_header) + 1, img->img, image_size);

   push_string(end_shared_string(res));
}

struct program *image_xwd_module_program=NULL;

void init_image_xwd(void)
{
   ADD_FUNCTION("_decode",image_xwd__decode,
		tFunc(tStr tOr(tInt,tVoid),
		      tMap(tStr,tOr3(tInt,tArray,tObj))),0);

   ADD_FUNCTION("decode",image_xwd_decode,tFunc(tStr,tObj),0);

   ADD_FUNCTION("decode_header",image_xwd_decode_header,
                tFunc(tStr,tMap(tStr,tOr3(tInt,tArray,tObj))),0);

   ADD_FUNCTION("encode", image_xwd_encode, tFunc(tObj, tStr), 0);
}

void exit_image_xwd(void)
{
}

/*! @endmodule
 */

/*! @endmodule
 */
