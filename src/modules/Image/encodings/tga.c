/*
|| This file is part of Pike. For copyright information see COPYRIGHT.
|| Pike is distributed under GPL, LGPL and MPL. See the file COPYING
|| for more information.
*/

/*
 *  Targa codec for pike. Based on the tga plugin for gimp.
 *
 *  The information below is from the original TGA module.
 *
 *
 * TrueVision Targa loading and saving file filter for the Gimp.
 * Targa code Copyright (C) 1997 Raphael FRANCOIS and Gordon Matzigkeit
 *
 * The Targa reading and writing code was written from scratch by
 * Raphael FRANCOIS <fraph@ibm.net> and Gordon Matzigkeit
 * <gord@gnu.ai.mit.edu> based on the TrueVision TGA File Format
 * Specification, Version 2.0:
 *
 *   <URL:ftp://ftp.truevision.com/pub/TGA.File.Format.Spec/>
 *
 * It does not contain any code written for other TGA file loaders.
 * Not even the RLE handling. ;)
 *
 */


/*! @module Image
 */

/*! @module TGA
 *!
 *! TrueVision TGA image decoding and encoding support.
 *!
 *! Truevision TGA, often referred to as TARGA, is a raster graphics
 *! file format created by Truevision Inc. It was the native format of
 *! TARGA and VISTA boards, which were the first graphic cards for
 *! IBM-compatible PCs to support Highcolor/truecolor display.
 *!
 *! @note
 *! TGA images were commonly used for screenshots in games, although
 *! since about 2010 most games have started to migrate to PNG images.
 */

#include "global.h"
#include "interpret.h"
#include "svalue.h"
#include "pike_macros.h"
#include "object.h"
#include "program.h"
#include "pike_error.h"
#include "mapping.h"
#include "stralloc.h"
#include "operators.h"
#include "pike_memory.h"
#include "pike_threads.h"
#include "module_support.h"
#include "builtin_functions.h"
#include "pike_types.h"


#include "image.h"
#include "colortable.h"

#define ROUNDUP_DIVIDE(n,d) (((n) + (d - 1)) / (d))

extern struct program *image_colortable_program;
extern struct program *image_program;

typedef unsigned char guint8;
typedef unsigned char gchar;
typedef unsigned char guchar;
typedef char gint8;
typedef unsigned INT32 guint32;
typedef INT32 gint32;

enum {
  RGB,
  GRAY,
  INDEXED,
};

struct tga_header
{
  guint8 idLength;
  guint8 colorMapType;

  /* The image type. */
#define TGA_TYPE_MAPPED 1
#define TGA_TYPE_COLOR 2
#define TGA_TYPE_GRAY 3
#define TGA_TYPE_MAPPED_RLE 9
#define TGA_TYPE_COLOR_RLE 10
#define TGA_TYPE_GRAY_RLE 11
  guint8 imageType;

  /* Color Map Specification. */
  /* We need to separately specify high and low bytes to avoid endianness
     and alignment problems. */
  guint8 colorMapIndexLo, colorMapIndexHi;
  guint8 colorMapLengthLo, colorMapLengthHi;
  guint8 colorMapSize;

  /* Image Specification. */
  guint8 xOriginLo, xOriginHi;
  guint8 yOriginLo, yOriginHi;

  guint8 widthLo, widthHi;
  guint8 heightLo, heightHi;

  guint8 bpp;

  /* Image descriptor.
     3-0: alpha bpp
     4:   left-to-right ordering
     5:   top-to-bottom ordering
     7-6: zero
     */
#define TGA_DESC_ABITS 0x0f
#define TGA_DESC_HORIZONTAL 0x10
#define TGA_DESC_VERTICAL 0x20
  guint8 descriptor;
};

/* The footer is the offsets of the extension area and the developer
   directory, 4 bytes each, the signature, a dot and a null. */
#define TGA_SIGNATURE "TRUEVISION-XFILE"
#define TGA_FOOTER_SIZE 26

struct buffer
{
  size_t len;
  char *str;
};

struct image_alpha
{
  struct image *img;
  struct object *io;
  struct image *alpha;
  struct object *ao;
};

static struct image_alpha ReadImage (struct buffer *, struct tga_header *,
                                     int);

/* Offset of the attributes type in the extension area. */
#define TGA_EXT_ATTRIBUTES 494

/* Returns the attributes type from the extension area of a version 2
   file, or -1 if there is none. 1 and 2 mean that the alpha channel
   holds undefined data. */
static int attributes_type(struct pike_string *str)
{
  unsigned char *s = STR0(str);
  size_t len = str->len;
  size_t offset;

  if (len < sizeof(struct tga_header) + TGA_FOOTER_SIZE ||
      memcmp(s + len - 18, TGA_SIGNATURE, 16))
    return -1;

  s += len - TGA_FOOTER_SIZE;
  offset = s[0] | (s[1] << 8) | (s[2] << 16) | ((size_t)s[3] << 24);
  if (!offset || len <= TGA_EXT_ATTRIBUTES ||
      offset >= len - TGA_EXT_ATTRIBUTES)
    return -1;
  return STR0(str)[offset + TGA_EXT_ATTRIBUTES];
}

static struct image_alpha load_image(struct pike_string *str)
{
  struct tga_header hdr;
  struct buffer buffer;

  buffer.str = str->str;
  buffer.len = str->len;

  /* The footer only exists in version 2 files. */
  if(buffer.len < sizeof(struct tga_header))
    Pike_error("Data (%ld bytes) is too short\n", (long)buffer.len);

  hdr = *((struct tga_header *)buffer.str);
  buffer.len -= sizeof(struct tga_header);
  buffer.str += sizeof(struct tga_header);
  buffer.str += hdr.idLength;
  buffer.len -= hdr.idLength;

  if( (hdr.bpp != 8) && (hdr.bpp != 15) && (hdr.bpp != 16) &&
      (hdr.bpp != 24) && (hdr.bpp != 32) )
    Pike_error("Unsupported TGA file (bpp==%d)\n", hdr.bpp);

  if( hdr.imageType > 11 )
    Pike_error("Unsupported TGA image type\n");

  if(!buffer.len)
    Pike_error("Not enough data in buffer to decode a TGA image\n");
  if (buffer.len > str->len - sizeof(struct tga_header))
    Pike_error("Malformed TGA header.\n");

  return ReadImage (&buffer, &hdr, attributes_type(str));
}

static ptrdiff_t std_fread (unsigned char *buf,
			    size_t datasize, size_t nelems, struct buffer *fp)
{
  size_t amnt = MINIMUM((nelems*datasize), fp->len);
  memcpy(buf, fp->str, amnt);
  fp->len -= amnt;
  fp->str += amnt;
  return amnt / datasize;
}

static ptrdiff_t std_fwrite (unsigned char *buf,
			     size_t datasize, size_t nelems, struct buffer *fp)
{
  size_t amnt = MINIMUM((nelems*datasize), fp->len);
  memcpy(fp->str, buf, amnt);
  fp->len -= amnt;
  fp->str += amnt;
  return amnt / datasize;
}

static int std_fgetc( struct buffer *fp )
{
  if(fp->len >= 1)
  {
    fp->len--;
    return (int)*((unsigned char *)fp->str++);
  }
  return EOF;
}

static int std_fputc( int c, struct buffer *fp )
{
  if(fp->len >= 1)
  {
    fp->len--;
    *fp->str++=c;
    return 1;
  }
  return EOF;
}

#define RLE_PACKETSIZE 0x80

/* Decode a bufferful of file. */

static ptrdiff_t rle_fread (guchar *buf, size_t datasize, size_t nelems,
			    struct buffer *fp)
{
  /* If we want to call this function more than once per image, change the
     variables below to be static..  */
  guchar *statebuf = 0;
  ptrdiff_t statelen = 0;
  ptrdiff_t laststate = 0;

  /* end static variables.. */
  ptrdiff_t j, k;
  ptrdiff_t buflen, count, bytes;
  guchar *p;

  /* Scale the buffer length. */
  buflen = nelems * datasize;

  j = 0;
  while (j < buflen)
  {
    if (laststate < statelen)
    {
      /* Copy bytes from our previously decoded buffer. */
      bytes = MINIMUM (buflen - j, statelen - laststate);
      memcpy (buf + j, statebuf + laststate, bytes);
      j += bytes;
      laststate += bytes;

      /* If we used up all of our state bytes, then reset them. */
      if (laststate >= statelen)
      {
        laststate = 0;
        statelen = 0;
      }

      /* If we filled the buffer, then exit the loop. */
      if (j >= buflen)
        break;
    }

    /* Decode the next packet. */
    count = std_fgetc (fp);
    if (count == EOF)
    {
      if (statebuf)
	free(statebuf);
      return j / datasize;
    }

    /* Scale the byte length to the size of the data. */
    bytes = ((count & ~RLE_PACKETSIZE) + 1) * datasize;

    if (j + bytes <= buflen)
    {
      /* We can copy directly into the image buffer. */
      p = buf + j;
    }
    else
    {
      /* Allocate the state buffer if we haven't already. */
      if (!statebuf)
        statebuf = xalloc (RLE_PACKETSIZE * datasize);
      p = statebuf;
    }

    if (count & RLE_PACKETSIZE)
    {
      /* Fill the buffer with the next value. */
      if (std_fread (p, datasize, 1, fp) != 1)
      {
	if (statebuf)
	  free(statebuf);
        return j / datasize;
      }

      /* Optimized case for single-byte encoded data. */
      if (datasize == 1)
        memset (p + 1, *p, bytes - 1);
      else
        for (k = datasize; k < bytes; k += datasize)
          memcpy (p + k, p, datasize);
    }
    else
    {
      /* Read in the buffer. */
      k = std_fread (p, datasize, bytes / datasize, fp) * datasize;
      if (k < bytes) {
        /* Truncated file. Keep the pixels that are there. */
        k = MINIMUM (k, buflen - j);
        if (p == statebuf)
          memcpy (buf + j, statebuf, k);
        free(statebuf);
        return (j + k) / datasize;
      }
    }

    /* We may need to copy bytes from the state buffer. */
    if (p == statebuf)
      statelen = bytes;
    else
      j += bytes;
  }
  if (statebuf)
    free(statebuf);
  return nelems;
}


/* This function is stateless, which means that we always finish packets
   on buffer boundaries.  As a beneficial side-effect, rle_fread
   never has to allocate a state buffer when it loads our files, provided
   it is called using the same buffer lengths!

   So, we get better compression than line-by-line encoders, and better
   loading performance than whole-stream images.
*/

/* RunLength Encode a bufferful of file. */
static ptrdiff_t rle_fwrite (guchar *buf, size_t datasize, size_t nelems,
			     struct buffer *fp)
{
  /* Now runlength-encode the whole buffer. */
  ptrdiff_t count, j, buflen;
  guchar *begin;

  /* Scale the buffer length. */
  buflen = datasize * nelems;

  begin = buf;
  j = datasize;
  while (j < buflen)
  {
    /* BUF[J] is our lookahead element, BEGIN is the beginning of this
       run, and COUNT is the number of elements in this run. */
    if (memcmp (buf + j, begin, datasize) == 0)
    {
      /* We have a run of identical characters. */
      count = 1;
      do
      {
        j += datasize;
        count ++;
      }
      while (j < buflen && count < RLE_PACKETSIZE &&
             memcmp (buf + j, begin, datasize) == 0);

      /* J now either points to the beginning of the next run,
         or close to the end of the buffer. */

      /* Write out the run. */
      if (std_fputc((int)(count - 1)|RLE_PACKETSIZE, fp) == EOF ||
	  std_fwrite(begin, datasize, 1, fp) != 1)
        return 0;

    }
    else
    {
      /* We have a run of raw characters. */
      count = 0;
      do
      {
        j += datasize;
        count ++;
      }
      while (j < buflen && count < RLE_PACKETSIZE &&
             memcmp (buf + j - datasize, buf + j, datasize) != 0);

      /* Back up to the previous character. */
      j -= datasize;

      /* J now either points to the beginning of the next run,
         or at the end of the buffer. */

      /* Write out the raw packet. */
      if (std_fputc((int)(count - 1), fp) == EOF ||
          std_fwrite(begin, datasize, count, fp) != count)
        return 0;
    }

    /* Set the beginning of the next run and the next lookahead. */
    begin = buf + j;
    j += datasize;
  }

  /* If we didn't encode all the elements, write one last packet. */
  if (begin < buf + buflen)
  {
    if (std_fputc (0, fp) == EOF ||
        std_fwrite (begin, datasize, 1, fp) != 1)
      return 0;
  }

  return nelems;
}

static unsigned char c5to8bit( unsigned char v )
{
  return (v << 3) + (v >> 2);
}

/* Decode a color from the file, with the size in bytes. */
static void decode_color(const unsigned char *s, int size, rgb_group *color,
                         unsigned char *alpha)
{
  if (size == 2)
  {
    /* ARRRRRGG GGGBBBBB, little endian. */
    unsigned int pixel = s[0] | (s[1] << 8);
    color->r = c5to8bit((pixel >> 10) & 31);
    color->g = c5to8bit((pixel >> 5) & 31);
    color->b = c5to8bit(pixel & 31);
    *alpha = (pixel & 0x8000) ? 255 : 0;
  }
  else
  {
    color->b = s[0];
    color->g = s[1];
    color->r = s[2];
    *alpha = size > 3 ? s[3] : 255;
  }
}

static struct image_alpha ReadImage(struct buffer *fp, struct tga_header *hdr,
                                    int attributes)
{
  int width, height, bpp, bypp;
  int pelbytes=0, rle=0, has_alpha, colors=0;
  unsigned char *cmap=NULL, *data;
  int itype=0;
  ptrdiff_t pels, npels;
  ONERROR cmap_err, data_err;

  /* Find out whether the image is horizontally or vertically reversed.
     The GIMP likes things left-to-right, top-to-bottom. */
  int horzrev = hdr->descriptor & TGA_DESC_HORIZONTAL;
  int vertrev = !(hdr->descriptor & TGA_DESC_VERTICAL);

  /* Reassemble the multi-byte values correctly, regardless of
     host endianness. */
  width = (hdr->widthHi << 8) | hdr->widthLo;
  height = (hdr->heightHi << 8) | hdr->heightLo;

  if (!width || !height)
    Pike_error("TGA: image without pixels\n");

  bpp = hdr->bpp;
  bypp = ROUNDUP_DIVIDE(bpp, 8);

  /* The number of alpha bits is often wrong, so only use it to see if
     there is an alpha channel. */
  has_alpha = (hdr->descriptor & TGA_DESC_ABITS) &&
    attributes != 1 && attributes != 2;

  if((double)width * (double)height * bpp  > (double)INT_MAX )
    Pike_error("Too large image (width * height * bpp overflows)\n");


  switch (hdr->imageType)
  {
   case TGA_TYPE_MAPPED_RLE:
     rle = 1;
     /* FALLTHRU */

   case TGA_TYPE_MAPPED:
     itype = INDEXED;
     if (bpp != 8 && bpp != 16)
       Pike_error ("TGA: index sizes other than 8 and 16 bits are "
                   "unimplemented\n");
     if (hdr->colorMapType != 1)
       Pike_error ("TGA: indexed image has invalid color map type %d\n",
                   hdr->colorMapType);
     break;

   case TGA_TYPE_GRAY_RLE:
     rle = 1;
     /* FALLTHRU */

   case TGA_TYPE_GRAY:
     itype = GRAY;
     if (bpp != 8 && bpp != 16)
       Pike_error("Malformed TGA.\n");
     break;

   case TGA_TYPE_COLOR_RLE:
     rle = 1;
     /* FALLTHRU */

   case TGA_TYPE_COLOR:
     itype = RGB;
     if (bpp == 8)
       Pike_error("Malformed TGA.\n");
     break;

   default:
     Pike_error ("TGA: unrecognized image type %d\n", hdr->imageType);
  }

  if (hdr->colorMapType == 1)
  {
    int index, length;
    size_t bytes;

    index = (hdr->colorMapIndexHi << 8) | hdr->colorMapIndexLo;
    length = (hdr->colorMapLengthHi << 8) | hdr->colorMapLengthLo;
    pelbytes = ROUNDUP_DIVIDE (hdr->colorMapSize, 8);
    bytes = (size_t)length * pelbytes;

    if (itype == INDEXED)
    {
      if (length == 0)
        Pike_error ("TGA: invalid color map length %d\n", length);

      if (hdr->colorMapSize != 15 && hdr->colorMapSize != 16 &&
          hdr->colorMapSize != 24 && hdr->colorMapSize != 32)
        Pike_error ("TGA: unsupported color map entry size %d\n",
                    hdr->colorMapSize);
    }

    if (fp->len < bytes)
      Pike_error ("TGA: error reading colormap\n");

    if (itype == INDEXED)
    {
      colors = length + index;
      cmap = xcalloc (colors, pelbytes);
      memcpy (cmap + index * pelbytes, fp->str, bytes);
    }

    /* Other images may have a color map too, but don't use it. */
    fp->str += bytes;
    fp->len -= bytes;
  }
  else if (hdr->colorMapType != 0)
    Pike_error ("TGA: invalid color map type %d\n", hdr->colorMapType);

  SET_ONERROR(cmap_err, free, cmap);

  /* Allocate the data. */
  npels = (ptrdiff_t)width*height;
  data = xcalloc (npels, bypp);
  SET_ONERROR(data_err, free, data);

  /* Suck in the data. Missing pixels are left as zero. */
  if (rle)
    pels = rle_fread(data, bypp, npels, fp);
  else
    pels = std_fread(data, bypp, npels, fp);
  if (pels < npels)
    memset(data + pels*bypp, 0, (npels - pels)*bypp);

  /* Now convert the data to two image objects.  */
  {
    ptrdiff_t n;
    int seen_alpha = 0;
    struct image_alpha i;
    unsigned char *sd = data;
    rgb_group *id;
    rgb_group *ad;
    push_int( width );
    push_int( height );
    i.io = clone_object( image_program, 2 );
    i.img = get_storage(i.io,image_program);
    push_int( width );
    push_int( height );
    push_int( 255 );
    push_int( 255 );
    push_int( 255 );
    i.ao = clone_object( image_program, 5 );
    i.alpha = get_storage(i.ao,image_program);

    id = i.img->img;
    ad = i.alpha->img;

    /* Color maps with 32 bits always have alpha. */
    if (itype == INDEXED && pelbytes == 4)
      has_alpha = 1;

    for (n = 0; n < npels; n++, sd += bypp, id++, ad++)
    {
      unsigned char alpha = 255;

      switch( itype )
      {
       case INDEXED:
         {
           int index = bypp == 2 ? sd[0] | (sd[1] << 8) : sd[0];
           /* Colors outside the color map are black. */
           if (index < colors)
             decode_color(cmap + index * pelbytes, pelbytes, id, &alpha);
         }
         break;
       case GRAY:
         id->r = id->g = id->b = sd[0];
         if (bypp == 2)
           alpha = sd[1];
         break;
       case RGB:
         decode_color(sd, bypp, id, &alpha);
         break;
      }

      if (has_alpha)
      {
        ad->r = ad->g = ad->b = alpha;
        seen_alpha |= alpha;
      }
    }

    /* Many programs declare the attribute bit in 16-bit colors, but
       leave it cleared in all of them. */
    if (has_alpha && !seen_alpha &&
        (itype == INDEXED ? pelbytes : itype == RGB ? bypp : 0) == 2)
      memset(i.alpha->img, 255, npels * sizeof(rgb_group));

    UNSET_ONERROR(data_err);
    UNSET_ONERROR(cmap_err);
    free (data);
    if(cmap) free (cmap);
    if(horzrev)
    {
      apply( i.io, "mirrorx", 0 );
      free_object(i.io);
      i.io = Pike_sp[-1].u.object;
      i.img = (struct image*)get_storage(i.io, image_program);
      Pike_sp--;
      apply( i.ao, "mirrorx", 0 );
      free_object(i.ao);
      i.ao = Pike_sp[-1].u.object;
      Pike_sp--;
    }
    if(vertrev)
    {
      apply( i.io, "mirrory", 0 );
      free_object(i.io);
      i.io = Pike_sp[-1].u.object;
      i.img = (struct image*)get_storage(i.io, image_program);
      Pike_sp--;
      apply( i.ao, "mirrory", 0 );
      free_object(i.ao);
      i.ao = Pike_sp[-1].u.object;
      Pike_sp--;
    }
    return i;
  }
}


#define SAVE_ID_STRING "Pike image library TGA"

static struct buffer save_tga(struct image *img, struct image *alpha,
                              int rle_encode)
{
  int width, height;
  struct buffer buf;
  struct buffer obuf;
  struct buffer *fp = &buf;
  struct tga_header hdr;
  ONERROR err;
  ptrdiff_t (*myfwrite)(unsigned char *, size_t, size_t,
			struct buffer *);


  if(alpha &&
     (alpha->xsize != img->xsize ||
      alpha->ysize != img->ysize ))
    Pike_error("Alpha and image objects are not equally sized.\n");

  width = img->xsize;
  height = img->ysize;

  memset (&hdr, 0, sizeof (hdr));

  /* We like our images top-to-bottom, thank you! */
  hdr.descriptor |= TGA_DESC_VERTICAL;

  /* Choose the imageType based on alpha presence and compression options. */

  hdr.bpp = 24;
  hdr.imageType = TGA_TYPE_COLOR;

  if(alpha)
  {
    hdr.bpp += 8;
    hdr.descriptor |= 8;
  }

  if (rle_encode)
  {
    /* Here we take advantage of the fact that the RLE image type codes
       are exactly 8 greater than the non-RLE. */
    hdr.imageType += 8;
    myfwrite = rle_fwrite;
  }
  else
    myfwrite = std_fwrite;

  hdr.widthLo = (width & 0xff);
  hdr.widthHi = (width >> 8);

  hdr.heightLo = (height & 0xff);
  hdr.heightHi = (height >> 8);

  /* Mark our save ID. */
  hdr.idLength = (unsigned INT32)strlen(SAVE_ID_STRING);

  buf.len = width*height*(alpha?4:3)+strlen(SAVE_ID_STRING)+sizeof(hdr)+65535;
  buf.str = xalloc(buf.len);
  obuf = buf;
  SET_ONERROR(err, free, obuf.str);

  /* Just write the header. */
  if (std_fwrite((void *)&hdr, sizeof (hdr), 1, fp) != 1)
    out_of_memory_error(NULL, -1, sizeof(hdr));

  if (std_fwrite ((void *)SAVE_ID_STRING, hdr.idLength, 1, fp) != 1)
    out_of_memory_error(NULL, -1, hdr.idLength);

  /* Allocate a new set of pixels. */

  /* Write out the pixel data. */
  {
    char *data, *p;
    int datalen;
    int pixsize=3;
    int x, y;
    rgb_group *is = img->img;
    if(alpha)
    {
      rgb_group *as = alpha->img;
      pixsize++;
      p = data = xalloc( width*height*4 );
      datalen = width*height*4;
      for(y=0; y<height; y++)
        for(x=0; x<width; x++)
        {
          *(p++) = is->b;
          *(p++) = is->g;
          *(p++) = (is++)->r;
          *(p++) = ((int)as->r+(int)as->g*2+as->b)/4;
	  as++;
        }
    } else {
      p = data = xalloc( width*height*3 );
      datalen = width*height*3;
      for(y=0; y<height; y++)
        for(x=0; x<width; x++)
        {
          *(p++) = is->b;
          *(p++) = is->g;
          *(p++) = (is++)->r;
        }
    }
    if (myfwrite((void *)data, pixsize,datalen/pixsize, fp) !=
	datalen/pixsize)
    {
      free(data);
      out_of_memory_error(NULL, -1, datalen);
    }
    free(data);
  }
  UNSET_ONERROR(err);

  obuf.len -= fp->len;
  return obuf;
}






/* Pike functions. */
/*! @decl mapping _decode(string data)
 *!
 *! Decodes a Targa image to a mapping.
 *! The mapping follows this format:
 *! @mapping
 *!   @member Image.Image "image"
 *!     The image.
 *!   @member Image.Image "alpha"
 *!     The alpha channel.
 *!   @member string "type"
 *!     @expr{"image/x-targa"@}
 *!   @member int "xsize"
 *!   @member int "ysize"
 *!     Image dimensions.
 *! @endmapping
 *!
 *! @note
 *!   Throws upon error in data.
 */
void image_tga__decode( INT32 args )
{
  struct pike_string *data;
  struct image_alpha i;
  get_all_args( NULL, args, "%n", &data );
  i = load_image( data );

  pop_n_elems(args);

  push_static_text( "alpha" );
  push_object( i.ao );
  push_static_text( "image" );
  push_object( i.io );

  ref_push_string( literal_type_string );
  push_static_text( "image/x-targa" );

  push_static_text( "xsize" );
  push_int( i.img->xsize );
  push_static_text( "ysize" );
  push_int( i.img->ysize );

  f_aggregate_mapping( 10 );
}

/*! @decl object decode(string data)
 *!
 *! Decodes a Targa image.
 *!
 *! @note
 *!   Throws upon error in data.
 */
void image_tga_decode( INT32 args )
{
  struct pike_string *data;
  struct image_alpha i;
  get_all_args( NULL, args, "%n", &data );
  i = load_image(data);
  pop_n_elems(args);
  free_object( i.ao );
  push_object( i.io );
}


/*! @decl string encode(object image)
 *! @decl string encode(object image, mapping options)
 *!
 *! Encodes a Targa image.
 *!
 *! The @tt{options@} argument may be a mapping
 *! containing zero or more encoding options:
 *!
 *! @pre{
 *! normal options:
 *!     "alpha":image object
 *!         Use this image as alpha channel
 *!         (Note: Targa alpha channel is grey.
 *!          The values are calculated by (r+2g+b)/4.)
 *!
 *!     "raw":1
 *!         Do not RLE encode the image
 *!
 *! @}
 */

static struct pike_string *param_raw;
static struct pike_string *param_alpha;
void image_tga_encode( INT32 args )
{
  struct image *img = NULL;
  struct image *alpha = NULL;
  struct buffer buf;
  int rle = 1;
  if (!args)
    Pike_error("Image.TGA.encode: too few arguments\n");

  if (TYPEOF(Pike_sp[-args]) != PIKE_T_OBJECT ||
      !(img=get_storage(Pike_sp[-args].u.object,image_program)))
    Pike_error("Image.TGA.encode: illegal argument 1\n");

  if (!img->img)
    Pike_error("Image.TGA.encode: no image\n");

  if (args>1)
  {
    if (TYPEOF(Pike_sp[1-args]) != PIKE_T_MAPPING)
      Pike_error("Image.TGA.encode: illegal argument 2\n");

    push_svalue(Pike_sp+1-args);
    ref_push_string(param_alpha);
    f_index(2);
    if (!(TYPEOF(Pike_sp[-1]) == PIKE_T_INT
          && SUBTYPEOF(Pike_sp[-1]) == NUMBER_UNDEFINED))
      if (TYPEOF(Pike_sp[-1]) != PIKE_T_OBJECT ||
          !(alpha=get_storage(Pike_sp[-1].u.object,image_program)))
        Pike_error("Image.TGA.encode: option (arg 2) \"alpha\" has illegal type\n");
    pop_stack();

    if (alpha &&
        (alpha->xsize!=img->xsize ||
         alpha->ysize!=img->ysize))
      Pike_error("Image.TGA.encode option (arg 2) \"alpha\"; images differ in size\n");
    if (alpha && !alpha->img)
      Pike_error("Image.TGA.encode option (arg 2) \"alpha\"; no image\n");

    push_svalue(Pike_sp+1-args);
    ref_push_string(param_raw);
    f_index(2);
    rle = !Pike_sp[-1].u.integer;
    pop_stack();
  }

  buf = save_tga( img, alpha, rle );
  pop_n_elems(args);
  push_string( make_shared_binary_string( buf.str, buf.len ));
  free(buf.str);
}


static struct program *image_encoding_tga_program=NULL;
void init_image_tga( )
{
   ADD_FUNCTION( "_decode", image_tga__decode, tFunc(tStr,tMap(tStr,tObj)), 0);
   ADD_FUNCTION( "decode", image_tga_decode, tFunc(tStr,tObj), 0);
   ADD_FUNCTION( "encode", image_tga_encode,
		 tFunc(tObj tOr(tVoid,tMapping),tStr), 0);

   param_alpha=make_shared_string("alpha");
   param_raw=make_shared_string("raw");
}

void exit_image_tga(void)
{
   free_string(param_alpha);
   free_string(param_raw);
}

/*! @endmodule
 */

/*! @endmodule
 */
