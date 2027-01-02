/* -*- mode: C; c-basic-offset: 3; -*-
|| This file is part of Pike. For copyright information see COPYRIGHT.
|| Pike is distributed under GPL, LGPL and MPL. See the file COPYING
|| for more information.
*/

/*! @module Image
 */

/*! @module BMP
 *!
 *! This submodule keeps the BMP (Windows Bitmap)
 *! encode/decode capabilities of the @[Image] module.
 *!
 *! BMP is common in the Windows environment.
 *!
 *! Simple encoding:
 *!
 *! @[encode]
 *!
 *! @seealso
 *!   @[Image], @[Image.Image], @[Image.Colortable]
 */
#include "global.h"

#include <math.h>
#include <ctype.h>

#include "stralloc.h"
#include "object.h"
#include "interpret.h"
#include "svalue.h"
#include "pike_threads.h"
#include "mapping.h"
#include "pike_error.h"
#include "operators.h"
#include "pike_types.h"

#include "image.h"
#include "colortable.h"

#include "builtin_functions.h"

#include "encodings.h"


#define sp Pike_sp

extern struct program *image_colortable_program;
extern struct program *image_program;

/*
 * Some popular strings.
 */
static struct pike_string *rle_string = NULL;
static struct pike_string *bpp_string = NULL;
static struct pike_string *colortable_string = NULL;

/*
 * File format description.
 *
 * offset
 * 0000 - 0001	Magic cookie "BM"
 * 0002 - 0005	File size
 * 0006 - 0007	Reserved
 * 0008 - 0009	Reserved
 * 000a - 000d	Offset to bitmap (offs)
 *
 * Bitmap info from this point.
 * 000e - 0011	Size of info struct (0x28)
 * 0012 - 0015	Width
 * 0016 - 0019	Height
 * 001a - 001b	Number of planes for the target device
 * 001c - 001d	Bits per pixel
 * 001e - 0021  Compression method (none=0, 8bit rle=1, 4bit rle=2,
 *              bitfields=3, jpeg=4, png=5, bitfields with alpha=6)
 * 0022 - 0025	Size of image
 * 0026 - 0029	Horizontal resolution (pixels/meter).
 * 002a - 002d	Vertical resolution (pixels/meter).
 * 002e - 0031	Size of colortable.
 * 0032 - 0035	Number of important colors or zero.
 *
 * 0036 -	Colortable in BGRZ format.
 *
 * offs -	Image data
 */


/*
 * Functions to read/write the file data.
 */

static inline void push_ubo_32bit(size_t x)
{
   char buf[4];

   buf[0] = (char)(x);
   buf[1] = (char)(x>>8);
   buf[2] = (char)(x>>16);
   buf[3] = (char)(x>>24);
   push_string(make_shared_binary_string(buf,4));
}

static inline void push_ubo_16bit(unsigned long x)
{
   char buf[2];
   buf[0]=(char)(x);
   buf[1]=(char)(x>>8);
   push_string(make_shared_binary_string(buf,2));
}

static inline unsigned long int_from_32bit(unsigned char *data)
{
   /* NB: Avoid sign-extension in implicit cast from int to unsigned long. */
   return (data[0])|(data[1]<<8)|(data[2]<<16)|(((unsigned long)data[3])<<24);
}

#define int_from_16bit(X) _int_from_16bit((unsigned char*)(X))
static inline unsigned long _int_from_16bit(unsigned char *data)
{
   return (data[0])|(data[1]<<8);

}

static int parameter_int(struct svalue *map,struct pike_string *what,INT32 *p)
{
   struct svalue *v;
   v=low_mapping_string_lookup(map->u.mapping,what);

   if (!v || TYPEOF(*v) != T_INT) return 0;

   *p=v->u.integer;
   return 1;
}

static int parameter(struct svalue *map,struct pike_string *what,struct svalue **d)
{
   struct svalue *v;
   v=low_mapping_string_lookup(map->u.mapping,what);

   if (!v || IS_UNDEFINED(v)) return 0;

   *d=v;
   return 1;
}

/*! @decl string encode(object image)
 *! @decl string encode(object image,mapping options)
 *! @decl string encode(object image,object colortable)
 *! @decl string encode(object image,int bpp)
 *!
 *! Make a BMP. It defaults to a 24 bpp BMP file,
 *! but if a colortable is given, it will be 8bpp
 *! with a palette entry.
 *!
 *! @tt{options@} is a mapping that may contain:
 *! @pre{
 *! "colortable": Image.Colortable   - palette
 *! "bpp":        1|4|8|24           - force this many bits per pixel
 *! "rle":        0|1                - run-length encode (default is 0)
 *!
 *! @}
 *!
 *! @param image
 *!   Source image.
 *!
 *! @param colortable
 *!   Colortable object, shortcut for "colortable" in options.
 *!
 *! @returns
 *!   the encoded image as a string
 *!
 *! @bugs
 *!   Doesn't support old BMP mode, only "windows" mode.
 *!
 *! @seealso
 *!   @[decode]
 */

/*
** 	"windows":    0|1                - windows mode (default is 1)
**      wizard options:
** 	"fuji":       0|1                - fuji-jpeg mode (default is 0)
 */

void img_bmp_encode(INT32 args)
{
   struct object *o=NULL, *oc=NULL;
   struct image *img=NULL;
   struct neo_colortable *nct=NULL;
   int n=0, bpp=0;
   ptrdiff_t size, offs;
   struct pike_string *ps;

   int rle=0;

   if (!args)
      SIMPLE_WRONG_NUM_ARGS_ERROR("encode",1);

   if (TYPEOF(sp[-args]) != T_OBJECT ||
       !(img=get_storage(o=sp[-args].u.object,image_program)))
      SIMPLE_ARG_TYPE_ERROR("encode",1,"Image.Image");

   if (args>1) {
      if (TYPEOF(sp[1-args]) == T_OBJECT)
      {
	 if (!(nct=
	       get_storage(oc=sp[1-args].u.object,image_colortable_program)))
	    SIMPLE_ARG_TYPE_ERROR("encode",2,"Image.Colortable");
      }
      else if (TYPEOF(sp[1-args]) == T_MAPPING)
      {
	 struct svalue *v;

	 if (parameter_int(sp+1-args, rle_string, &rle))
	    rle=!!rle;

	 parameter_int(sp+1-args, bpp_string, &bpp);

	 if (parameter(sp+1-args, colortable_string, &v))
	 {
	    if (TYPEOF(*v) != T_OBJECT  ||
		!(nct=
		  get_storage(oc=v->u.object,image_colortable_program)))
	       SIMPLE_ARG_TYPE_ERROR("encode",2,"colortable object at index \"colortable\"");
	 }
      }
      else if (TYPEOF(sp[1-args]) == T_INT)
      {
	 bpp=sp[1-args].u.integer;
      }
      else
	 SIMPLE_ARG_TYPE_ERROR("encode",2,"mapping|object|int");
   }

   if (bpp==0) {
      if (!nct)
	 bpp=24;
      else if (image_colortable_size(nct)<=2 && !rle)
	 bpp=1;
      else if (image_colortable_size(nct)<=16)
	 bpp=4;
      else
	 bpp=8;
   }

   switch (bpp)
   {
      case 1:
	 if (rle)
            bad_arg_error("encode", args, 2, "mapping",
			  sp+2-1-args,
			  "run-length encoding can only be done on a "
			  "palette-based image with 4 or 8 bits per pixel");
	 /* FALLTHRU */
      case 4:
      case 8:
	 if (!nct)
	 {
	    /* make one */
	    ref_push_object(o);
	    push_int(1<<bpp);
            push_object(oc = clone_object(image_colortable_program, 2));
            args++;
            if (!(nct = get_storage(oc, image_colortable_program)))
	      Pike_error("Unexpected result from clone_object().\n");
	 }
         else if (image_colortable_size(nct)<1)
            bad_arg_error("encode", args, 2, "mapping",
                          sp+2-1-args,
                          "colortable has no colors\n");
	 else if (image_colortable_size(nct)>(1<<bpp))
            bad_arg_error("encode", args, 2, "mapping",
			  sp+2-1-args,
			  "colortable must have at most %d colors "
			  "(has %ld colors)\n",
			  1<<bpp,
                          (long)image_colortable_size(nct));
	 /* FALLTHRU */
      case 24:
	 break;
      default:
         bad_arg_error("encode", args, 2, "mapping",
		       sp+2-1-args,
		       "illegal bits per pixel: %d "
		       "(1, 4, 8 and 24 are valid)\n",
		       bpp);
   }

   apply(o,"mirrory",0);
   if (TYPEOF(sp[-1]) != T_OBJECT ||
       !(img=get_storage(o=sp[-1].u.object,image_program)))
      Pike_error("Weird result from ->mirrory()\n");

   /* The arguments may hold the only reference to the colortable. */
   if (nct) add_ref(oc);
   stack_pop_n_elems_keep_top(args);
   if (nct) push_object(oc);

   /* bitmapinfo */
   push_ubo_32bit(40); /* size of info structure */
   push_ubo_32bit(img->xsize); /* width */
   push_ubo_32bit(img->ysize); /* height */
   push_ubo_16bit(1);  /* "number of planes for the target device" */
   push_ubo_16bit(bpp); /* bits per pixel (see above) */
   push_ubo_32bit(rle?(bpp==4)?2:1:0); /* compression */
   push_ubo_32bit(0); /* size of image (0 is valid if no compression) */
   push_ubo_32bit(0); /* horisontal resolution in pixels/meter */
   push_ubo_32bit(0); /* vertical resolution in pixels/meter */

   if (nct) /* size of colortable */
      push_ubo_32bit(image_colortable_size(nct));
   else
      push_ubo_32bit(0);

   push_ubo_32bit(0); /* number of important colors or zero */
   n=11;

   /* palette */

   if (bpp<24)
   {
      /* FIXME: What if we don't have a nct? */
      ps=begin_shared_string((1<<bpp)*4);
      memset(ps->str,0,(1<<bpp)*4);
      image_colortable_write_bgrz(nct,(unsigned char *)ps->str);
      push_string(end_shared_string(ps));
      n++;
   }

   f_add(n);
   n=1;
   /* the image */
   offs=sp[-1].u.string->len;

   if (bpp<24)
   {
      unsigned char *s;
      unsigned char *d;
      int i;
      unsigned char a,b=0;
      int m;
      int l;

      switch (rle)
      {
	 case 0:
	    ref_push_object(o);
	    push_int(bpp);
	    push_int(32);
	    push_int(bpp);
	    ref_push_object(oc);
	    image_x_encode_pseudocolor(5);

	    n++;
	    break;

	 case 1: /* basic RLE */
	    /* source image */
	    ps=begin_shared_string(img->xsize*img->ysize);
	    image_colortable_index_8bit_image(nct, img->img,
					      (unsigned char *)ps->str,
					      m=img->xsize*img->ysize,
					      img->xsize);
	    push_string(ps=end_shared_string(ps));
	    s=(unsigned char*)ps->str;

	    /* allocate worst case */
	    ps=begin_shared_string((img->xsize+2)*img->ysize*2+2);

	    d=(unsigned char*)ps->str;

	    l=img->xsize;

	    if (bpp==4)
	    {
	       while (m)
	       {
		  a=s[0];
		  if (m>1)
		  {
		     b=s[1];
		     for (i=1; i<m && i<255; i++)
			if (s[i]!=((i&1)?a:b)) break;
		  }
		  else
		     i=1;

		  if (i>l) i=l;

		  *(d++)=(unsigned char)i;
		  *(d++)=(unsigned char)((a<<4)|b);

		  m-=i;
		  s+=i;

		  if (!m) break;

		  l-=i;

		  if (!l)
		  {
		     *(d++)=0; /* EOL */
		     *(d++)=0;
		     l=img->xsize;
		  }
	       }
	    }
	    else /* bpp==8 */
	    {
	       while (m)
	       {
		  a=s[0];
		  if (m < 255) {
		    for (i=1; i<m; i++) {
		      if (s[i]!=a) break;
		    }
		  } else {
		    for (i=1; i<255; i++) {
		      if (s[i]!=a) break;
		    }
		  }

		  /* FIXME: Support for literal run data.
		   * (00 n x x x 00), n >= 3. */

		  if (i>l) i=l;

		  *(d++)=i;
		  *(d++)=a;

		  m-=i;
		  s+=i;

		  if (!m) break;

		  l-=i;

		  if (!l)
		  {
		     *(d++)=0; /* EOL */
		     *(d++)=0;
		     l = img->xsize;
		  }
	       }
	    }
	    *(d++)=0; /* EOD */
	    *(d++)=1;
	    *d = 0;	/* End of string marker. (low level magic) */
	    /* FIXME: Is the following construct really supported? */
	    ps->len = d-(unsigned char*)ps->str;
	    push_string(ps=end_shared_string(ps));

	    stack_swap();
	    pop_stack();

	    n++;

	    break;

	 default:
	    Pike_fatal("reached unknown RLE level\n");
      }
   }
   else
   {
      unsigned char *c;
      int m=img->xsize*img->ysize;
      rgb_group *s=img->img;
      int l=img->xsize-1;
      int skip=(4-((img->xsize*3)&3))&3;
      c=(unsigned char*)((ps=begin_shared_string(m*3+skip*img->ysize))->str);
      while (m--)
      {
	 *(c++)=s->b;
	 *(c++)=s->g;
	 *(c++)=s->r;
	 s++;
	 if (!l--)
	 {
            memset(c, 0, skip); /* Pad the row to 32 bits. */
	    c+=skip;
	    l=img->xsize-1;
	 }
      }
      push_string(end_shared_string(ps));
      n++;
   }

   /* on stack:      source (nct) info*n image */

   /* done */
   f_add(n);

   /* on stack:      source (nct) info+image */

   /* "bitmapfileheader" */
   /* this is last, since we need to know the size of the file here */

   size=sp[-1].u.string->len;

   push_static_text("BM");         /* "BM" */
   push_ubo_32bit(size+14); /* "size of file" */
   push_ubo_16bit(0);       /* reserved */
   push_ubo_16bit(0);       /* reserved */
   push_ubo_32bit(offs+14);    /* offset to bitmap data */

   f_add(5);

   /* on stack:      source (nct) info+image header */

   stack_swap();  /* source (nct) header info+image */
   f_add(2);      /* source (nct) header+info+image */

   if (nct)
   {
      stack_swap();
      pop_stack();
   }
   stack_swap();
   pop_stack();  /* get rid of colortable & source objects */
}

/* Compression methods. 3 and 4 are something else in OS/2 files. */
#define BMP_RGB         0
#define BMP_RLE8        1
#define BMP_RLE4        2
#define BMP_BITFIELDS   3
#define BMP_JPEG        4
#define BMP_PNG         5
#define BMP_ALPHABITFIELDS 6
#define BMP_OS2_HUFFMAN 3
#define BMP_OS2_RLE24   4
#define BMP_FUJI_JPEG   1195724874 /* "JPEG" */

struct bmp_mask
{
   unsigned INT32 mask;
   int shift;  /* Position of the lowest bit. */
   int bits;   /* Number of bits, 0 if the channel is missing. */
};

static void init_mask(struct bmp_mask *m, unsigned INT32 mask)
{
   m->mask = mask;
   m->shift = m->bits = 0;
   if (!mask) return;
   while (!((mask >> m->shift) & 1)) m->shift++;
   while (m->shift + m->bits < 32 && (mask >> (m->shift + m->bits)))
      m->bits++;
}

/* Returns the channel as 8 bits. */
static inline unsigned char get_channel(const struct bmp_mask *m,
                                        unsigned INT32 pixel)
{
   unsigned INT32 v;
   int bits = m->bits;

   if (!bits) return 0;
   v = (pixel & m->mask) >> m->shift;
   if (bits >= 8) return (unsigned char)(v >> (bits - 8));

   /* Repeat the bits. */
   v <<= 8 - bits;
   while (bits < 8)
   {
      v |= v >> bits;
      bits *= 2;
   }
   return (unsigned char)v;
}

/* Decode rows of 1, 2, 4, 8, 16, 24 or 32 bits per pixel. The data may
 * be truncated. ad is NULL if there is no alpha channel. Returns zero if
 * all of the alpha channel is zero. */
static int decode_rows(const unsigned char *s, size_t len,
                       rgb_group *id, rgb_group *ad,
                       size_t xsize, size_t ysize, int top_down, int bpp,
                       const rgb_group *palette, const struct bmp_mask *masks)
{
   /* Computed in 64 bits, since the product may not fit in a 32-bit
    * size_t. The result does, since the image has been allocated. */
   size_t row_bytes = (size_t)(((UINT64)xsize * bpp + 31) / 32 * 4);
   size_t x, y;
   int seen_alpha = 0;

   for (y = 0; y < ysize && len; y++)
   {
      size_t pos = (top_down ? y : ysize - 1 - y) * xsize;
      rgb_group *d = id + pos;
      size_t pixels = xsize;

      if (len < row_bytes && len * 8 / bpp < pixels)
         pixels = len * 8 / bpp;

      switch (bpp)
      {
         case 1: case 2: case 4: case 8:
            {
               int mask = (1 << bpp) - 1;
               for (x = 0; x < pixels; x++)
               {
                  size_t bit = x * bpp;
                  d[x] = palette[(s[bit >> 3] >> (8 - bpp - (bit & 7))) & mask];
               }
            }
            break;

         case 24:
            for (x = 0; x < pixels; x++)
            {
               d[x].b = s[x*3];
               d[x].g = s[x*3 + 1];
               d[x].r = s[x*3 + 2];
            }
            break;

         case 16: case 32:
            for (x = 0; x < pixels; x++)
            {
               unsigned INT32 pixel = bpp == 16 ?
                  _int_from_16bit((unsigned char *)s + x*2) :
                  int_from_32bit((unsigned char *)s + x*4);

               d[x].r = get_channel(masks, pixel);
               d[x].g = get_channel(masks + 1, pixel);
               d[x].b = get_channel(masks + 2, pixel);
               if (ad)
               {
                  unsigned char a = get_channel(masks + 3, pixel);
                  rgb_group *p = ad + pos + x;
                  p->r = p->g = p->b = a;
                  seen_alpha |= a;
               }
            }
            break;
      }

      if (len <= row_bytes) break;
      s += row_bytes;
      len -= row_bytes;
   }
   return seen_alpha;
}

/* Decode run-length encoded data with 4, 8 or 24 bits per pixel.
 *
 *   00 00        -  end of line
 *   00 01        -  end of data
 *   00 02 dx dy  -  move the position
 *   00  n ...    -  n pixels of data, padded to 16 bits
 *    n  a        -  n pixels of a (for 4 bits, the two in a alternate)
 *
 * Pixels outside the row or the image are ignored. */
static void decode_rle(const unsigned char *s, size_t len, rgb_group *id,
                       size_t xsize, size_t ysize, int top_down, int bpp,
                       const rgb_group *palette)
{
   const unsigned char *end = s + len;
   size_t x = 0, y = 0;

   while (y < ysize && end - s >= 2)
   {
      rgb_group *d = id + (top_down ? y : ysize - 1 - y) * xsize;
      size_t i, n = s[0], bytes;
      int literal = !n;

      if (literal)
      {
         n = s[1];
         s += 2;
         if (n == 1) return;
         if (n == 0)
         {
            x = 0;
            y++;
            continue;
         }
         if (n == 2)
         {
            if (end - s < 2) return;
            x += s[0];
            y += s[1];
            s += 2;
            continue;
         }
         bytes = (n * bpp + 15) / 16 * 2;
      }
      else
      {
         s++;
         bytes = bpp == 24 ? 3 : 1;
      }

      if ((size_t)(end - s) < bytes)
      {
         /* Truncated file. Use the pixels that are there. */
         bytes = end - s;
         if (literal)
            n = MINIMUM(n, bytes * 8 / bpp);
         else
            n = 0;
      }

      for (i = 0; i < n && x < xsize; i++, x++)
      {
         size_t j = literal ? i : bpp == 4 ? (i & 1) : 0;
         switch (bpp)
         {
            case 4:
               d[x] = palette[(j & 1) ? s[j >> 1] & 15 : s[j >> 1] >> 4];
               break;
            case 8:
               d[x] = palette[s[j]];
               break;
            case 24:
               d[x].b = s[j*3];
               d[x].g = s[j*3 + 1];
               d[x].r = s[j*3 + 2];
               break;
         }
      }
      s += bytes;
   }
}

/*! @decl object decode(string data)
 *! @decl mapping _decode(string data)
 *! @decl mapping decode_header(string data)
 *! @decl object decode(string data,mapping options)
 *! @decl mapping _decode(string data,mapping options)
 *! @decl mapping decode_header(string data,mapping options)
 *!
 *! Decode a BMP.
 *!
 *! @[decode] gives an image object, while
 *! @[_decode] and @[decode_header] give a mapping.
 *!
 *! @param options
 *!   @mapping
 *!     @member int "quality"
 *!       Quality value for the quantization tables used to decode BMP
 *!       files that contain JPEG data. Default is 50.
 *!   @endmapping
 *!
 *! @returns
 *!   @[decode] returns the decoded image as an object. The mapping
 *!   from @[_decode] and @[decode_header] contains:
 *!   @mapping
 *!     @member string "type"
 *!       @expr{"image/x-MS-bmp"@}
 *!     @member Image.Image "image"
 *!       The decoded image. Not from @[decode_header].
 *!     @member Image.Image "alpha"
 *!       The alpha channel, if the file has one that isn't zero
 *!       everywhere. Not from @[decode_header].
 *!     @member Image.Colortable "colortable"
 *!       The palette, if any. Not from @[decode_header].
 *!     @member int "xsize"
 *!     @member int "ysize"
 *!       Image dimensions.
 *!     @member int "bpp"
 *!       Bits per pixel.
 *!     @member int "compression"
 *!       Compression method, as stored in the file.
 *!     @member int "target_planes"
 *!       Number of planes.
 *!     @member int "xres"
 *!     @member int "yres"
 *!       Resolution in pixels per meter. Not in the oldest format.
 *!     @member int(1..1) "windows"
 *!       Set for the "windows" formats, but not for OS/2 files.
 *!     @member int(1..1) "fuji"
 *!       Set for the "fuji" JPEG format.
 *!   @endmapping
 *!
 *! @bugs
 *!   Doesn't support OS/2 files with Huffman compression, OS/2 bitmap
 *!   arrays or images with 64 bits per pixel. Color profiles are
 *!   ignored.
 *!
 *! @seealso
 *!   @[encode]
 */

void i_img_bmp__decode(INT32 args,int header_only)
{
   unsigned char *s;
   size_t len, header_size, palette_pos, offset;
   INT32 xsize, ysize;
   int bpp, comp = 0, os2, top_down = 0;
   int n = 0;
   int quality = 50; /* for JPEG decoding */
   struct bmp_mask masks[4];
   rgb_group palette[256];

   if (args<1)
      SIMPLE_WRONG_NUM_ARGS_ERROR("decode",1);

   if (TYPEOF(sp[-args]) != T_STRING || sp[-args].u.string->size_shift)
      SIMPLE_ARG_TYPE_ERROR("decode",1,"string(8bit)");

   if (args>1) {
      if (TYPEOF(sp[1-args]) != T_MAPPING)
	 SIMPLE_ARG_TYPE_ERROR("decode",2,"mapping");
      else
      {
	 struct pike_string *qs;
	 MAKE_CONST_STRING(qs,"quality");
	 parameter_int(sp+1-args,qs,&quality);
      }
   }

   pop_n_elems(args-1);

   s = STR0(sp[-1].u.string);
   len = sp[-1].u.string->len;

   if (len<20)
      Pike_error("Image.BMP.decode: not a BMP (file to short)\n");

   if (s[0]!='B' || s[1]!='M')
      Pike_error("Image.BMP.decode: not a BMP (illegal header)\n");

   /* ignore stupid info like file size */

   offset = int_from_32bit(s+10);
   header_size = int_from_32bit(s+14);

   /* 12: OS/2 version 1, 16-64: OS/2 version 2, 40: Windows,
      52, 56, 108, 124: Windows with more fields, 68: Fuji. */
   if (header_size != 12 && (header_size < 16 || header_size > 0xffff))
      Pike_error("Image.BMP.decode: not a known BMP type "
                 "(illegal info size %ld)\n", (long)header_size);

   if (len < 14 + header_size)
      Pike_error("Image.BMP.decode: unexpected EOF in header (at byte %ld)\n",
                 (long)len);

   os2 = header_size < 40 || header_size == 64;

   if (header_size == 12)
   {
      xsize = int_from_16bit(s+18);
      ysize = int_from_16bit(s+20);
      s += 22;
   }
   else
   {
      xsize = (INT32)int_from_32bit(s+18);
      ysize = (INT32)int_from_32bit(s+22);
      s += 26;
   }

   if (ysize < 0)
   {
      if (ysize == MIN_INT32)
         Pike_error("Image.BMP.decode: illegal image size\n");
      top_down = 1;
      ysize = -ysize;
   }

   push_static_text("xsize");
   push_int(xsize);
   n++;

   push_static_text("ysize");
   push_int(ysize);
   n++;

   push_static_text("target_planes");
   push_int(int_from_16bit(s));
   n++;

   push_static_text("bpp");
   push_int(bpp = int_from_16bit(s+2));
   n++;

   s = STR0(sp[-1-n*2].u.string);

   if (header_size >= 20)
      comp = (INT32)int_from_32bit(s+30);
   push_static_text("compression");
   push_int(comp);
   n++;

   if (header_size >= 40)
   {
      push_static_text("xres");
      push_int(int_from_32bit(s+38));
      n++;

      push_static_text("yres");
      push_int(int_from_32bit(s+42));
      n++;
   }

   if (header_size == 68)
   {
      push_static_text("fuji");
      push_int(1);
      n++;
   }
   else if (!os2)
   {
      push_static_text("windows");
      push_int(1);
      n++;
   }

   ref_push_string(literal_type_string);
   push_static_text("image/x-MS-bmp");
   n++;

   if (header_only)
   {
      f_aggregate_mapping(n*2);
      stack_swap();
      pop_stack();
      return;
   }

   if (comp == BMP_FUJI_JPEG ||
       (!os2 && (comp == BMP_JPEG || comp == BMP_PNG)))
   {
      if (offset > len)
         Pike_error("Image.BMP.decode: unexpected EOF in %s data\n",
                    comp == BMP_PNG ? "PNG" : "JFIF");

      push_static_text("image");

      if (comp == BMP_PNG)
         push_static_text("Image.PNG.decode");
      else
         push_static_text("Image.JPEG.decode");
      SAFE_APPLY_MASTER("resolv_or_error",1);

      push_string(make_shared_binary_string((char *)s+offset, len-offset));

      if (comp == BMP_FUJI_JPEG)
      {
         push_static_text("quant_tables");

         push_static_text("Image.JPEG.quant_tables");
         SAFE_APPLY_MASTER("resolv_or_error",1);

         push_int(quality);
         f_call_function(2);

         f_aggregate_mapping(2);

         f_call_function(3);
      }
      else
         f_call_function(2);

      n++;

      goto final;
   }

   if (xsize <= 0 || !ysize)
      Pike_error("Image.BMP.decode: Cannot decode image with less than two dimensions.\n");

   switch (bpp)
   {
      case 1: case 2: case 4: case 8: case 16: case 24: case 32:
         break;
      default:
         Pike_error("Image.BMP.decode: Unexpected bits per pixel value (%d).\n",
                    bpp);
   }

   if (!(comp == BMP_RGB ||
         (comp == BMP_RLE8 && bpp == 8) ||
         (comp == BMP_RLE4 && bpp == 4) ||
         (os2 && comp == BMP_OS2_RLE24 && bpp == 24) ||
         (!os2 && (comp == BMP_BITFIELDS || comp == BMP_ALPHABITFIELDS) &&
          (bpp == 16 || bpp == 32))))
      Pike_error("Image.BMP.decode: can't handle compression %d "
                 "for %dbpp BMP\n", comp, bpp);

   palette_pos = 14 + header_size;

   memset(masks, 0, sizeof(masks));
   if (bpp == 16)
   {
      init_mask(masks, 0x7c00);
      init_mask(masks + 1, 0x03e0);
      init_mask(masks + 2, 0x001f);
   }
   else if (bpp == 32)
   {
      init_mask(masks, 0xff0000);
      init_mask(masks + 1, 0x00ff00);
      init_mask(masks + 2, 0x0000ff);
   }

   if (!os2 && (comp == BMP_BITFIELDS || comp == BMP_ALPHABITFIELDS))
   {
      /* The masks follow a header with 40 bytes, and are a part of the
         longer ones. */
      int i, num = (comp == BMP_ALPHABITFIELDS || header_size >= 56) ? 4 : 3;

      if (len < (size_t)54 + num * 4)
         Pike_error("Image.BMP.decode: unexpected EOF in header "
                    "(at byte %ld)\n", (long)len);

      for (i = 0; i < num; i++)
      {
         unsigned INT32 mask = int_from_32bit(s + 54 + i*4);
         if (bpp == 16) mask &= 0xffff;
         init_mask(masks + i, mask);
      }
      palette_pos = MAXIMUM(palette_pos, (size_t)54 + num * 4);
   }

   memset(palette, 0, sizeof(palette));
   if (bpp <= 8) /* get palette */
   {
      size_t entry = header_size == 12 ? 3 : 4;
      size_t colors = header_size >= 36 ? int_from_32bit(s+46) : 0;
      size_t i, avail = len - palette_pos;

      if (!colors || colors > (size_t)1 << bpp) colors = (size_t)1 << bpp;

      /* The palette may be shorter than it should be. */
      if (offset > palette_pos && offset < len)
         avail = offset - palette_pos;

      /* Some OS/2 version 2 files have the palette from version 1. */
      if (os2 && avail < colors * 4 && avail >= colors * 3) entry = 3;
      colors = MINIMUM(colors, avail / entry);

      if (!colors)
         Pike_error("Image.BMP.decode: unexpected EOF in palette\n");

      for (i = 0; i < colors; i++)
      {
         palette[i].b = s[palette_pos + i*entry];
         palette[i].g = s[palette_pos + i*entry + 1];
         palette[i].r = s[palette_pos + i*entry + 2];
      }

      push_static_text("colortable");
      push_string(make_shared_binary_string((char *)s + palette_pos,
                                            colors * entry));
      push_int(entry == 3 ? 1 : 2);
      push_object(clone_object(image_colortable_program,2));
      n++;

      palette_pos += colors * entry;
   }

   /* Without an offset the image follows the palette. */
   if (!offset) offset = palette_pos;

   if (offset > len)
      Pike_error("Image.BMP.decode: unexpected EOF\n");

   s += offset;
   len -= offset;

   {
      struct image *img, *alpha = NULL;

      push_static_text("image");
      push_int(xsize);
      push_int(ysize);
      push_object(clone_object(image_program,2));
      img = get_storage(sp[-1].u.object, image_program);
      n++;

      if (masks[3].mask)
      {
         push_static_text("alpha");
         push_int(xsize);
         push_int(ysize);
         push_int(255);
         push_int(255);
         push_int(255);
         push_object(clone_object(image_program,5));
         alpha = get_storage(sp[-1].u.object, image_program);
      }

      if (comp == BMP_RLE8 || comp == BMP_RLE4 ||
          (os2 && comp == BMP_OS2_RLE24))
      {
         /* The file doesn't have to contain all pixels. */
         ptrdiff_t i, pixels = (ptrdiff_t)xsize * ysize;
         for (i = 0; i < pixels; i++)
            img->img[i] = palette[0];
         decode_rle(s, len, img->img, xsize, ysize, top_down, bpp, palette);
      }
      else
      {
         int seen_alpha =
            decode_rows(s, len, img->img, alpha ? alpha->img : NULL,
                        xsize, ysize, top_down, bpp, palette, masks);

         if (alpha)
         {
            /* Many programs declare an alpha channel without writing
               anything to it. */
            if (seen_alpha)
               n++;
            else
               pop_n_elems(2);
         }
      }
   }

final:
   f_aggregate_mapping(n*2);
   stack_swap();
   pop_stack();
}


void img_bmp__decode(INT32 args)
{
   i_img_bmp__decode(args,0);
}

void img_bmp_decode_header(INT32 args)
{
   i_img_bmp__decode(args,1);
}

void img_bmp_decode(INT32 args)
{
   img_bmp__decode(args);
   push_static_text("image");
   f_index(2);
}

void init_image_bmp(void)
{
   rle_string = make_shared_string("rle");
   bpp_string = make_shared_string("bpp");
   colortable_string = make_shared_string("colortable");

   ADD_FUNCTION("encode",img_bmp_encode,
		tFunc(tObj tOr4(tVoid,tObj,tInt,tMapping),tStr8), 0);
   ADD_FUNCTION("_decode",img_bmp__decode,
		tFunc(tStr tOr(tVoid,tMapping),tMapping),0);
   ADD_FUNCTION("decode",img_bmp_decode,
		tFunc(tStr tOr(tVoid,tMapping),tObj),0);
   ADD_FUNCTION("decode_header",img_bmp_decode_header,
		tFunc(tStr tOr(tVoid,tMapping),tMapping),0);
}

void exit_image_bmp(void)
{
   free_string(rle_string);
   free_string(bpp_string);
   free_string(colortable_string);
}

/*! @endmodule
 */

/*! @endmodule
 */
