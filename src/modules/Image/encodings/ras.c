/*
|| This file is part of Pike. For copyright information see COPYRIGHT.
|| Pike is distributed under GPL, LGPL and MPL. See the file COPYING
|| for more information.
*/

/*! @module Image
 */

/*! @module RAS
 *!
 *! This submodule keeps the RAS (Sun Raster, files commonly use the
 *! 'sun' file extension) encode/decode capabilities of the
 *! @[Image] module.
 *!
 *! The format was commonly used in the 1990:s for images in research
 *! papers and such, since SUN workstations were the standard computer
 *! in university settings.
 *!
 *! The format uses RLE compression, supports rgb24, rgb32, 8-bit and
 *! 4-bit palette, grayscale and monochrome without alpha channels.
 *!
 *! @seealso
 *!   @[Image], @[Image.Image], @[Image.Colortable]
 */
#include "global.h"

#include "stralloc.h"
#include "object.h"
#include "interpret.h"
#include "svalue.h"
#include "mapping.h"
#include "pike_error.h"
#include "builtin_functions.h"
#include "module_support.h"
#include "operators.h"
#include "program.h"

#include "image.h"
#include "colortable.h"

#include "encodings.h"


#define sp Pike_sp

extern struct program *image_colortable_program;
extern struct program *image_program;


struct rasterfile {
  INT32 ras_magic;              /* magic number */
  INT32 ras_width;              /* width (pixels) of image */
  INT32 ras_height;             /* height (pixels) of image */
  INT32 ras_depth;              /* depth (1, 4, 8, 24 or 32 bits) of pixel */
  INT32 ras_length;             /* length (bytes) of image */
  INT32 ras_type;               /* type of file; see RT_* below */
  INT32 ras_maptype;            /* type of colormap; see RMT_* below */
  INT32 ras_maplength;          /* length (bytes) of following map */
  /* color map follows for ras_maplength bytes, followed by image */
};

#define RT_OLD          0       /* Raw pixrect image in 68000 byte order */
#define RT_STANDARD     1       /* Raw pixrect image in 68000 byte order */
#define RT_BYTE_ENCODED 2       /* Run-length compression of bytes */
#define RT_FORMAT_RGB   3       /* XRGB or RGB instead of XBGR or BGR */
#define RT_FORMAT_TIFF  4       /* tiff <-> standard rasterfile */
#define RT_FORMAT_IFF   5       /* iff (TAAC format) <-> standard rasterfile */
#define RT_EXPERIMENTAL 0xffff  /* Reserved for testing */

#define RMT_NONE        0       /* ras_maplength is expected to be 0 */
#define RMT_EQUAL_RGB   1       /* red[ras_maplength/3],green[],blue[] */
#define RMT_RAW         2


/** decoding *****************************************/

/*! @decl object decode(string data)
 *!
 *! Decodes RAS data and creates an image object.
 *!
 *! @returns
 *!   the decoded image as an image object
 *!
 *! @note
 *!   This function may throw errors upon illegal RAS data.
 *!
 *! @seealso
 *!   @[encode]
 */

static void decode_ras_header(struct rasterfile *rs, unsigned char *p)
{
  INT32 *rp = (INT32*)rs;
  int i;
  for(i=0; i<8; i++) {
    *rp++ = (((p[0]&0x80)? p[0]-0x100:p[0])<<24)|(p[1]<<16)|(p[2]<<8)|p[3];
    p += 4;
  }
}

static ptrdiff_t unpack_rle(unsigned char *src, ptrdiff_t srclen,
			    unsigned char *dst, ptrdiff_t dstlen)
{
  unsigned char *dst0 = dst;
  while(srclen>0 && dstlen>0)
    if((*dst++ = *src++) == 0x80 &&
       --srclen && *src++!=0 && --srclen) {
      int n = src[-1];
      int c = *src++;
      --dst;
      while(n-->=0 && dstlen>0) {
	*dst++ = c;
	--dstlen;
      }
      --srclen;
    } else {
      --srclen;
      --dstlen;
    }
  return dst-dst0;
}

/*! @decl mapping _decode(string data)
 *!
 *! Decodes RAS data to a mapping.
 *!
 *! @returns
 *!   @mapping
 *!     @member Image.Image "image"
 *!       The decoded image.
 *!     @member string "format"
 *!       @expr{"image/x-sun-raster"@}
 *!   @endmapping
 *!
 *! @note
 *!   This function may throw errors upon illegal RAS data.
 *!
 *! @seealso
 *!   @[decode]
 */
void img_ras__decode(INT32 args)
{
  /* Double check args to give the correct function name in the error
     messages. */
  if(args<1)
    SIMPLE_WRONG_NUM_ARGS_ERROR("_decode", 1);
  if(TYPEOF(Pike_sp[-1]) != T_STRING)
    SIMPLE_ARG_TYPE_ERROR("_decode", 1, "string");
  img_ras_decode(args);
  push_static_text("image");
  stack_swap();
  push_static_text("format");
  push_static_text("image/x-sun-raster");
  f_aggregate_mapping(4);
}

/* The number of bytes in a row, which is padded to 16 bits. It is
 * computed in 64 bits, since it may not fit in a 32-bit size_t. */
static UINT64 ras_row_bytes(INT32 width, int depth)
{
  return ((UINT64)width * depth + 15) / 16 * 2;
}

void img_ras_decode(INT32 args)
{
   struct pike_string *str;
   struct rasterfile rs;
   struct object *o;
   struct image *img;
   rgb_group *rgb;
   rgb_group palette[256];
   unsigned char *src, *tmpdata=NULL;
   ptrdiff_t len;
   UINT64 row_bytes;
   INT32 x, y;
   int has_palette = 0;

   get_all_args(NULL, args, "%n", &str);

   if(str->len < 32)
     Pike_error("Image.RAS.decode: header too small\n");

   decode_ras_header(&rs, STR0(str));

   if(rs.ras_magic != 0x59a66a95)
     Pike_error("Image.RAS.decode: bad magic\n");

   if(rs.ras_type < 0 || rs.ras_type > RT_FORMAT_RGB)
     Pike_error("Image.RAS.decode: unsupported ras_type %d\n", rs.ras_type);

   if(rs.ras_maptype < 0 || rs.ras_maptype > RMT_RAW)
     Pike_error("Image.RAS.decode: unsupported ras_maptype %d\n", rs.ras_maptype);

   if(rs.ras_depth != 1 && rs.ras_depth != 4 && rs.ras_depth != 8 &&
      rs.ras_depth != 24 && rs.ras_depth != 32)
     Pike_error("Image.RAS.decode: unsupported ras_depth %d\n", rs.ras_depth);

   if(rs.ras_width < 0)
     Pike_error("Image.RAS.decode: negative ras_width\n");

   if(rs.ras_height < 0)
     Pike_error("Image.RAS.decode: negative ras_height\n");

   if(rs.ras_maplength < 0)
     Pike_error("Image.RAS.decode: negative ras_maplength\n");

   src = (unsigned char *)(STR0(str)+32);
   len = str->len - 32;

   if(rs.ras_maplength != 0) {

     unsigned char *map = src;

     if(len < rs.ras_maplength)
       Pike_error("Image.RAS.decode: colormap truncated\n");

     src += rs.ras_maplength;
     len -= rs.ras_maplength;

     /* The contents of other maps are unknown, so ignore them. */
     if(rs.ras_maptype == RMT_EQUAL_RGB) {
       INT32 col, ncol = rs.ras_maplength / 3;
       /* Colors outside the map are black. */
       memset(palette, 0, sizeof(palette));
       for(col=0; col<ncol && col<256; col++) {
         palette[col].r = map[col];
         palette[col].g = map[col + ncol];
         palette[col].b = map[col + ncol*2];
       }
       has_palette = ncol > 0;
     }
   }

   /* Don't trust ras_length. It is 0 in old files, and for compressed
    * images some programs store the length of the uncompressed data. */

   if(!len)
     Pike_error("Image.RAS.decode: no image data\n");

   row_bytes = ras_row_bytes(rs.ras_width, rs.ras_depth);

   if( (double)MAXIMUM(row_bytes, (UINT64)rs.ras_width * 3) *
       (double)rs.ras_height > (double)INT_MAX )
       Pike_error("Too large RAS image (overflow imminent).\n");

   if(!has_palette && rs.ras_depth <= 8) {
     /* Grayscale. 0 is white in monochrome images, but otherwise black. */
     int i, n = 1 << rs.ras_depth;
     memset(palette, 0, sizeof(palette));
     for(i=0; i<n; i++) {
       int c = n == 2 ? (i? 0:255) : i*255/(n-1);
       palette[i].r = palette[i].g = palette[i].b = c;
     }
   }

   push_int(rs.ras_width);
   push_int(rs.ras_height);
   push_object(o=clone_object(image_program,2));
   img=get_storage(o,image_program);

   if(rs.ras_type == RT_BYTE_ENCODED) {
     size_t img_sz = (size_t)row_bytes * rs.ras_height;
     tmpdata = xalloc(img_sz);
     len = unpack_rle(src, len, tmpdata, img_sz);
     src = tmpdata;
   }

   /* The pixels that are missing in a truncated file are left black. */
   for(y=0; y<rs.ras_height && len>0; y++) {
     INT32 width = rs.ras_width;

     if((size_t)len < row_bytes)
       width = MINIMUM(width, len * 8 / rs.ras_depth);

     rgb = img->img + (ptrdiff_t)y * rs.ras_width;

     switch(rs.ras_depth) {
      case 32:
      case 24:
        {
          unsigned char *p = src;
          for(x=0; x<width; x++, rgb++) {
            /* The unused byte is first. */
            if(rs.ras_depth == 32) p++;
            if(rs.ras_type == RT_FORMAT_RGB) {
              rgb->r = p[0];
              rgb->b = p[2];
            } else {
              rgb->b = p[0];
              rgb->r = p[2];
            }
            rgb->g = p[1];
            p += 3;
          }
        }
        break;
      case 8:
        for(x=0; x<width; x++)
          *rgb++ = palette[src[x]];
        break;
      case 4:
        for(x=0; x<width; x++)
          *rgb++ = palette[(x&1)? src[x>>1]&15 : src[x>>1]>>4];
        break;
      case 1:
        for(x=0; x<width; x++)
          *rgb++ = palette[(src[x>>3] >> (7-(x&7))) & 1];
        break;
     }

     src += row_bytes;
     len -= row_bytes;
   }

   if(tmpdata != NULL)
     free(tmpdata);
   stack_pop_n_elems_keep_top(args);
}


/** encoding *****************************************/

/*! @decl string encode(object image)
 *! @decl string encode(object image, mapping options)
 *!
 *! Encodes a RAS image.
 *!
 *! The @tt{options@} argument may be a mapping
 *! containing zero or more encoding options:
 *!
 *! @pre{
 *! normal options:
 *!
 *!     "palette":colortable object
 *!         Use this as palette for pseudocolor encoding
 *!
 *! @}
 */

static void encode_ras_header(struct rasterfile *rs, unsigned char *p)
{
  INT32 *rp = (INT32*)rs;
  int i;
  for(i=0; i<8; i++) {
    *p++ = (*rp>>24)&0xff;
    *p++ = (*rp>>16)&0xff;
    *p++ = (*rp>>8)&0xff;
    *p++ = (*rp)&0xff;
    rp ++;
  }
}

static ptrdiff_t pack_rle(unsigned char *src, ptrdiff_t srclen,
			  unsigned char *dst, ptrdiff_t dstlen)
{
  unsigned char *dst0 = dst;
  while(srclen>0 && dstlen>0) {
    int run;
    for(run=1; run<srclen && src[run]==*src && run<256; run++);
    if(run>3 || *src==0x80)
      if(run==1 && *src==0x80) {
	if(dstlen<2) break;
	*dst++ = 0x80;
	*dst++ = 0x00;
	dstlen -= 2;
	src++;
	--srclen;
      } else {
	if(dstlen<3) break;
	*dst++ = 0x80;
	*dst++ = run-1;
	*dst++ = *src;
	dstlen -= 3;
	src += run;
	srclen -= run;
      }
    else {
	*dst++ = *src++;
	--srclen;
	--dstlen;
      }
  }
  return dst-dst0;
}

static void img_ras_encode(INT32 args)
{
  struct object *imgo;
  struct mapping *optm = NULL;
  struct image *alpha = NULL, *img;
  struct neo_colortable *ct = NULL;
  struct pike_string *res, *res2;
  struct rasterfile rs;
  struct nct_dither dith;
  rgb_group *rgb;
  INT32 x, y, llen = 0;
  unsigned char *dst;
  void (*ctfunc)(rgb_group *, unsigned char *, int,
		 struct neo_colortable *, struct nct_dither *, int) = NULL;

  get_all_args(NULL, args,
	       (args>1 && !UNSAFE_IS_ZERO(&sp[1-args])? "%o%m":"%o"),
	       &imgo, &optm);

  if((img=get_storage(imgo, image_program))==NULL)
     Pike_error("Image.RAS.encode: illegal argument 1\n");

  if(optm != NULL) {
    struct svalue *s;

    if((s=simple_mapping_string_lookup(optm, "palette"))!=NULL && !UNSAFE_IS_ZERO(s))
      if(TYPEOF(*s) != T_OBJECT ||
	 (ct=get_storage(s->u.object, image_colortable_program))==NULL)
	Pike_error("Image.RAS.encode: option (arg 2) \"palette\" has illegal type\n");
  }

  if (!img->img)
    Pike_error("Image.RAS.encode: no image\n");

  rgb = img->img;

  if(ct && ct->type == NCT_NONE)
    ct = NULL;

  rs.ras_magic = 0x59a66a95;
  rs.ras_width = img->xsize;
  rs.ras_height = img->ysize;
  rs.ras_depth = 0;
  rs.ras_length = 0;
  rs.ras_type = RT_STANDARD;
  rs.ras_maptype = RMT_NONE;
  rs.ras_maplength = 0;

  if(ct) {
    struct pike_string *cts;
    ptrdiff_t i, m, n = image_colortable_size(ct);
    unsigned char *tmp;
    if(n < 1)
      Pike_error("There are no colors in the colortable.\n");
    /* Add an unused color if needed, to keep the length even. */
    m = n + (n&1);
    rs.ras_depth = 8;
    rs.ras_maptype = RMT_EQUAL_RGB;
    rs.ras_maplength = (INT32)m*3;
    cts = begin_shared_string(rs.ras_maplength);
    memset(STR0(cts), 0, rs.ras_maplength);
    tmp = xalloc(n*3);
    image_colortable_write_rgb(ct, tmp);
    for(i=0; i<n; i++) {
      STR0(cts)[i] = tmp[i*3];
      STR0(cts)[i+m] = tmp[i*3+1];
      STR0(cts)[i+2*m] = tmp[i*3+2];
    }
    free(tmp);
    push_string(end_shared_string(cts));
    image_colortable_initiate_dither(ct, &dith, img->xsize);
    ctfunc = image_colortable_index_8bit_function(ct);
  } else
    push_empty_string();

  if(!rs.ras_depth) {
    INT32 px = img->xsize * img->ysize;
    while(px--)
      if((rgb[px].r != 0 || rgb[px].g != 0 || rgb[px].b != 0) &&
	 (rgb[px].r != 255 || rgb[px].g != 255 || rgb[px].b != 255)) {
	rs.ras_depth = 24;
	break;
      }
    if(!rs.ras_depth)
      rs.ras_depth = 1;
  }

  llen = (INT32)ras_row_bytes(img->xsize, rs.ras_depth);

  rs.ras_length = llen*img->ysize;

  res2 = begin_shared_string(rs.ras_length);
  dst = (unsigned char *)STR0(res2);
  for(y=0; y<img->ysize; y++)
    switch(rs.ras_depth) {
     case 1:
       for(x=0; x<img->xsize; x+=16) {
	 int bit, data = 0;
	 INT32 xx=x;
	 for(bit=0x8000; bit!=0 && xx<img->xsize; xx++, (bit>>=1))
	   if((rgb++)->r == 0)
	     data |= bit;
	 *dst++ = (data>>8)&0xff;
	 *dst++ = data&0xff;
       }
       break;
     case 8:
       ctfunc(rgb, dst, img->xsize, ct, &dith, img->xsize);
       rgb += img->xsize;
       dst += img->xsize;
       if(img->xsize&1)
	 *dst++ = 0;
       break;
     case 24:
       for(x=0; x<img->xsize; x++) {
	 *dst++ = rgb->b;
	 *dst++ = rgb->g;
	 *dst++ = rgb->r;
	 rgb++;
       }
       if(img->xsize&1)
	 *dst++ = 0;
       break;
    }
  if(ct != NULL)
    image_colortable_free_dither(&dith);

  {
    unsigned char *pkdata = xalloc(rs.ras_length+16);
    unsigned char *pk = pkdata, *src = STR0(res2);
    ptrdiff_t pklen = 0, pkleft = rs.ras_length+16;
    for(y=0; y<img->ysize; y++) {
      ptrdiff_t n = pack_rle(src, llen, pk, pkleft);
      src += llen;
      pk += n;
      pkleft -= n;
      if((pklen += n)>rs.ras_length)
	break;
    }

    if(pklen<rs.ras_length) {
      do_free_unlinked_pike_string(res2);
      res2 = make_shared_binary_string((char *)pkdata, pklen);
      rs.ras_length = (INT32)pklen;
      rs.ras_type = RT_BYTE_ENCODED;
    } else
      res2 = end_shared_string(res2);

    free(pkdata);
  }

  res = begin_shared_string(32);
  encode_ras_header(&rs, STR0(res));
  push_string(end_shared_string(res));
  stack_swap();
  push_string(res2);
  f_add(3);
  res = (--sp)->u.string;
  pop_n_elems(args);
  push_string(res);
}


/** module *******************************************/

void init_image_ras(void)
{
  ADD_FUNCTION("decode",img_ras_decode, tFunc(tStr,tObj), 0);
  ADD_FUNCTION("_decode",img_ras__decode, tFunc(tStr,tMapping), 0);
  ADD_FUNCTION("encode",img_ras_encode,
	       tFunc(tObj tOr(tVoid,tMap(tStr,tMix)),tStr), 0);
}

void exit_image_ras(void)
{
}

/*! @endmodule
 */

/*! @endmodule
 */
