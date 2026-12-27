/* -*- mode: C; c-basic-offset: 3; -*-
|| This file is part of Pike. For copyright information see COPYRIGHT.
|| Pike is distributed under GPL, LGPL and MPL. See the file COPYING
|| for more information.
*/

/*! @module Image
 */

/*! @module X
 *!
 *! This submodule handles encoding and decoding of
 *! the binary formats of X11, and can also be used for other
 *! non-compressed image formats.
 *!
 *! @seealso
 *!   @[Image], @[Image.Image], @[Image.Colortable]
 */
#include "module.h"

#include <math.h>
#include <ctype.h>

#include <sys/stat.h>
#ifdef HAVE_NETINET_IN_H
#include <netinet/in.h>
#endif
#ifdef HAVE_SYS_SOCKET_H
#include <sys/socket.h>
#endif
#ifdef HAVE_WINSOCK2_H
#include <winsock2.h>
#elif defined(HAVE_WINSOCK_H)
#include <winsock.h>
#endif

#include "pike_macros.h"
#include "interpret.h"
#include "pike_threads.h"
#include "pike_error.h"

#include "image.h"
#include "colortable.h"
#include "builtin_functions.h"
#include "module_support.h"


#define sp Pike_sp

/* #define BITDEBUG */

extern struct program *image_colortable_program;
extern struct program *image_program;

/*! @decl string encode_truecolor(object image,int bpp,int alignbits,int swapbytes,int rbits,int rshift,int gbits,int gshift,int bbits,int bshift)
 *! @decl string encode_truecolor_masks(object image,int bpp,int alignbits,int swapbytes,int rmask,int gmask,int bmask)
 *! @decl string encode_truecolor(object image,int bpp,int alignbits,int swapbytes,int rbits,int rshift,int gbits,int gshift,int bbits,int bshift,object ct)
 *! @decl string encode_truecolor_masks(object image,int bpp,int alignbits,int swapbytes,int rmask,int gmask,int bmask,object ct)
 *!
 *! Pack an image into a truecolor string. You will get a string
 *! of packed red, green and blue bits;
 *! ie:
 *!
 *! @tt{encode_truecolor(img, 12,32, 0, 3,5, 4,0, 3,8)@}
 *! will give (aligned to even 32 bits for each row):
 *!
 *! @tt{0bbbrrr0 gggg0bbb rrr0gggg 0bbb@}...
 *!
 *! @tt{<--pixel 1--><--pixel 2--> <--3-->@}
 *!
 *! @tt{10987654 32101098 76543210 1098@}... <- bit position
 *! @tt{ <-><->  <-->@}
 *! @tt{  |  |    +--- 4,0@}: 4 bits green shifted 0 bits
 *! @tt{  |  +-------- 3,5@}: 3 bits red shifted 5 bits
 *! @tt{  +----------- 3,8@}: 3 bits blue shifted 8 bits
 *!
 *! The above call is equal to
 *!
 *! @tt{encode_truecolor_masks(img, 12,32, 0, 224, 15, 1792)@}
 *! and
 *!
 *! @tt{encode_truecolor(img, 12,32, 0, 3,5,4,0,3,8, colortable(1<<3,1<<4,1<<3))@}.
 *!
 *! The latter gives possibility to use dither algorithms,
 *! but is slightly slower.
 *!
 *! @param image
 *!   the image object to encode
 *!
 *! @param bpp
 *!   bits per pixel, how many bits each pixel should take
 *!
 *! @param alignbits
 *!   the number of even bits each line should be padded to
 *!
 *! @param rbits
 *! @param gbits
 *! @param bbits
 *!   bits for each basecolor
 *!
 *! @param rshift
 *! @param gshift
 *! @param bshift
 *!   leftshifts for each basecolor
 *!
 *! @param rmask
 *! @param gmask
 *! @param bmask
 *!   masks for each basecolor (the bits and shifts are calculated from this),
 *!   needs to be massive (no zeroes among the ones in the mask).
 *!
 *! @param ct
 *!   colortable object (for dithering, or whatever)
 *!
 *! @param swapbytes
 *!   swap bytes for bpp==16,24,32,
 *!   swaps bits in the bytes if bpp==1,
 *!   for change of byte/bitorder between client and server.
 */

static const unsigned char swap_bits[256] =
{ 0,128,64,192,32,160,96,224,16,144,80,208,48,176,112,
  240,8,136,72,200,40,168,104,232,24,152,88,216,56,184,
  120,248,4,132,68,196,36,164,100,228,20,148,84,212,52,
  180,116,244,12,140,76,204,44,172,108,236,28,156,92,220,
  60,188,124,252,2,130,66,194,34,162,98,226,18,146,82,
  210,50,178,114,242,10,138,74,202,42,170,106,234,26,154,
  90,218,58,186,122,250,6,134,70,198,38,166,102,230,22,
  150,86,214,54,182,118,246,14,142,78,206,46,174,110,238,
  30,158,94,222,62,190,126,254,1,129,65,193,33,161,97,
  225,17,145,81,209,49,177,113,241,9,137,73,201,41,169,
  105,233,25,153,89,217,57,185,121,249,5,133,69,197,37,
  165,101,229,21,149,85,213,53,181,117,245,13,141,77,205,
  45,173,109,237,29,157,93,221,61,189,125,253,3,131,67,
  195,35,163,99,227,19,147,83,211,51,179,115,243,11,139,
  75,203,43,171,107,235,27,155,91,219,59,187,123,251,7,
  135,71,199,39,167,103,231,23,151,87,215,55,183,119,247,
  15,143,79,207,47,175,111,239,31,159,95,223,63,191,127,255};

static void image_x_encode_truecolor(INT32 args)
{
   struct image *img = NULL;
   struct neo_colortable *nct=NULL;
   int rbits=0, rshift=0, gbits=0, gshift=0, bbits=0, bshift=0;
   int bpp=0, alignbits=0;
   unsigned char *d;
   struct pike_string *dest;
   ptrdiff_t x,y,linebits,size;
   rgb_group *s,*tmp=NULL;
   int swap_bytes=0;

   if (args<10)
      Pike_error("Image.X.encode_truecolor: too few arguments (expected 10 arguments)\n");

   if (TYPEOF(sp[-args]) != T_OBJECT ||
       !(img=get_storage(sp[-args].u.object,image_program)))
      Pike_error("Image.X.encode_truecolor: illegal argument 1 (expected image object)\n");
   if (args>10)
      if (TYPEOF(sp[10-args]) != T_OBJECT ||
	  !(nct=get_storage(sp[10-args].u.object,image_colortable_program)))
	 Pike_error("Image.X.encode_truecolor: illegal argument 10 (expected colortable object)\n");

   if (TYPEOF(sp[1-args]) != T_INT)
      Pike_error("Image.X.encode_truecolor: illegal argument 2 (expected integer)\n");
   else
      bpp=sp[1-args].u.integer;

   if (TYPEOF(sp[2-args]) != T_INT)
      Pike_error("Image.X.encode_truecolor: illegal argument 3 (expected integer)\n");
   else
      alignbits=sp[2-args].u.integer;

   if (!alignbits) alignbits=1;

   if (TYPEOF(sp[3-args]) != T_INT)
      Pike_error("Image.X.encode_truecolor: illegal argument 4 (expected integer)\n");
   else
      swap_bytes=sp[3-args].u.integer;

   if (TYPEOF(sp[4-args]) != T_INT)
      Pike_error("Image.X.encode_truecolor: illegal argument 5 (expected integer)\n");
   else
      rbits=sp[4-args].u.integer;

   if (TYPEOF(sp[5-args]) != T_INT)
      Pike_error("Image.X.encode_truecolor: illegal argument 6 (expected integer)\n");
   else
      rshift=sp[5-args].u.integer;

   if (TYPEOF(sp[6-args]) != T_INT)
      Pike_error("Image.X.encode_truecolor: illegal argument 7 (expected integer)\n");
   else
      gbits=sp[6-args].u.integer;

   if (TYPEOF(sp[7-args]) != T_INT)
      Pike_error("Image.X.encode_truecolor: illegal argument 8 (expected integer)\n");
   else
      gshift=sp[7-args].u.integer;

   if (TYPEOF(sp[8-args]) != T_INT)
      Pike_error("Image.X.encode_truecolor: illegal argument 9 (expected integer)\n");
   else
      bbits=sp[8-args].u.integer;

   if (TYPEOF(sp[9-args]) != T_INT)
      Pike_error("Image.X.encode_truecolor: illegal argument 10 (expected integer)\n");
   else
      bshift=sp[9-args].u.integer;

   if (bpp<1 || bpp>64)
      Pike_error("Image.X.encode_truecolor: illegal argument 2 (expected 1 to 64 bits per pixel)\n");
   if (alignbits<0)
      Pike_error("Image.X.encode_truecolor: illegal argument 3 (expected a non-negative integer)\n");
   if (rbits<0 || rshift<0 || rbits>64 || rshift>64-rbits ||
       gbits<0 || gshift<0 || gbits>64 || gshift>64-gbits ||
       bbits<0 || bshift<0 || bbits>64 || bshift>64-bbits)
      Pike_error("Image.X.encode_truecolor: illegal bits or shift (outside of 64 bits)\n");

   if (nct)
   {
      tmp=xalloc(sizeof(rgb_group)*img->xsize*img->ysize +RGB_VEC_PAD);
      if (!image_colortable_map_image(nct,img->img,tmp,
				      img->xsize*img->ysize,img->xsize))
      {
	 free(tmp);
	 Pike_error("Image.X.encode_truecolor(): called colortable is not initiated\n");
      }
      s=tmp;
   }
   else
      s=img->img;


   /* The number of bits in each line, including the padding. */
   linebits=((ptrdiff_t)img->xsize*bpp+alignbits-1)/alignbits*alignbits;
   size=(linebits*img->ysize+7)/8;

   dest=begin_shared_string(size);
   d=(unsigned char*)(dest->str);
   *d=0;

   y=img->ysize;

   IMAGE_THREADS_ALLOW();

   if (!(rshift&7) && !(gshift&7) && !(bshift&7)
       && sizeof(COLORTYPE)==1
       && rbits==8 && gbits==8 && bbits==8 && !(bpp&7)
       && rshift<bpp && gshift<bpp && bshift<bpp
       && rshift!=gshift && gshift!=bshift && rshift!=bshift
       && (!(alignbits&7) || !(bpp%alignbits)) )
   {
      INT32 Bpp=bpp>>3;
      INT32 rpos=-(rshift>>3)-1;
      INT32 gpos=-(gshift>>3)-1;
      INT32 bpos=-(bshift>>3)-1;
      ptrdiff_t linemod=(linebits-(ptrdiff_t)img->xsize*bpp)>>3;

      if (!linemod && Bpp==4 && rpos!=gpos && gpos!=bpos)
      {
	 INT32 zpos=-4;
	 while (rpos==zpos||gpos==zpos||bpos==zpos) zpos++;
	 while (y--)
	 {
	    x=img->xsize;
	    while (x--)
	       d+=4,d[rpos]=s->r,d[gpos]=s->g,d[bpos]=s->b,
		  d[zpos]=0,s++;
	 }
      }
      else if (!linemod && Bpp==3 && rpos!=gpos && gpos!=bpos)
      {
	 while (y--)
	 {
	    x=img->xsize;
	    while (x--)
	       d+=3,d[rpos]=s->r,d[gpos]=s->g,d[bpos]=s->b,
		  s++;
	 }
      }
      else
      {
         memset(d,0,size);
	 while (y--)
	 {
	    x=img->xsize;
	    while (x--)
	       d+=Bpp,d[rpos]=s->r,d[gpos]=s->g,d[bpos]=s->b,
		  s++;
	    d+=linemod;
	 }
      }
   }
   else
   {
      ptrdiff_t rfshift,gfshift,bfshift,rzshift,gzshift,bzshift;
      ptrdiff_t bpshift,blinemod,bit;
      unsigned INT64 rfmask,gfmask,bfmask;

      rfshift = rshift-(8-rbits);
      gfshift = gshift-(8-gbits);
      bfshift = bshift-(8-bbits);
      if (rfshift<0) rzshift=-rfshift,rfshift=0; else rzshift=0;
      if (gfshift<0) gzshift=-gfshift,gfshift=0; else gzshift=0;
      if (bfshift<0) bzshift=-bfshift,bfshift=0; else bzshift=0;

      /* The highest bits of the 8 bits in each channel. */
      rfmask = rbits<8 ? 0xff & (0xff00>>rbits) : 0xff;
      gfmask = gbits<8 ? 0xff & (0xff00>>gbits) : 0xff;
      bfmask = bbits<8 ? 0xff & (0xff00>>bbits) : 0xff;

      /* The pixel is placed in the highest bits of a 64 bit integer. */
      bpshift=64-bpp;
      blinemod=linebits-(ptrdiff_t)img->xsize*bpp;

      bit=0;

      while (y--)
      {
         ptrdiff_t bp;

         x=img->xsize;
         while (x--) /* write bits from this line */
         {
            unsigned INT64 b =
               ((((s->r&rfmask)>>rzshift)<<rfshift)|
                (((s->g&gfmask)>>gzshift)<<gfshift)|
                (((s->b&bfmask)>>bzshift)<<bfshift))<<bpshift;
            bp = bpp;
            while (bp>8-bit)
            {
               *d|=(unsigned char)(b>>(56+bit));
               b<<=8-bit;
               bp-=8-bit;
               *(++d)=0; bit=0;
            }
            *d|=(unsigned char)(b>>(56+bit));
            bit+=bp;
            if (bit==8) *(++d)=0,bit=0;
            s++;
         }
         bp=blinemod;
         while (bp>8-bit) *(++d)=0,bp-=8-bit,bit=0;
         bit+=bp;
         if (bit==8) *(++d)=0,bit=0;
      }
   }


   if (swap_bytes)
   {
      d=(unsigned char*)dest->str;

      if (bpp==1)
      {
         x=size;
         while (x--) { *d=swap_bits[*d]; d++; } /* Hope this is correct - Hubbe */
      }
      else if ((bpp==16 || bpp==24 || bpp==32) && !(linebits&7))
      {
         ptrdiff_t Bpp=bpp>>3;
         ptrdiff_t linemod=(linebits>>3)-img->xsize*Bpp;

         y=img->ysize;
         while (y--)
         {
            x=img->xsize;
            while (x--)
            {
               unsigned char t=d[0];
               d[0]=d[Bpp-1]; d[Bpp-1]=t;
               if (Bpp==4) t=d[1],d[1]=d[2],d[2]=t;
               d+=Bpp;
            }
            d+=linemod;
         }
      }
   }

   IMAGE_THREADS_DISALLOW();

   if (nct) free(tmp);

   pop_n_elems(args);
   push_string(end_shared_string(dest));
}

static void image_x_examine_mask(struct svalue *mask,
					const char *what,
					int *bits,int *shift)
{
   unsigned long x;
   if (TYPEOF(*mask) != T_INT)
      Pike_error("Image.X.encode_truecolor_masks: illegal %s (expected integer)\n",what);

   x=(unsigned long)mask->u.integer;
   x&=(unsigned long)((INT32)-1); /* i hope this works... */
   /* what i _really_ want to do is cast INT32 to unsigned INT32... */

   *bits=0;
   *shift=0;
   if (!x) return;
   while (!(x&1)) x>>=1,(*shift)++;
   while (x&1) x>>=1,(*bits)++;

   if (x)
      Pike_error("Image.X.encode_truecolor_masks: illegal %s (nonmassive bitfield)\n",what);
}

/*! @decl array(int) examine_mask(int mask)
 *!
 *! Finds the position of the bits in a color mask.
 *!
 *! @param mask
 *!   The mask. The ones in it must be adjacent.
 *!
 *! @returns
 *!   @array
 *!     @elem int bits
 *!       The number of ones in the mask.
 *!     @elem int shift
 *!       The number of zeroes to the right of the ones.
 *!   @endarray
 *!
 *! @seealso
 *!   @[encode_truecolor], @[encode_truecolor_masks]
 */
static void image_x_call_examine_mask(INT32 args)
{
   int bits,shift;
   if (args<1 || TYPEOF(sp[-args]) != T_INT)
      Pike_error("Image.X.examine_mask: illegal argument(s)\n");

   image_x_examine_mask(sp-args,"argument 1",&bits,&shift);
   pop_n_elems(args);

   push_int(bits);
   push_int(shift);
   f_aggregate(2);
}

static void image_x_encode_truecolor_masks(INT32 args)
{
   struct object *ct=NULL;
   int rbits,rshift,gbits,gshift,bbits,bshift;

   if (args<7)
      Pike_error("Image.X.encode_truecolor_masks: too few arguments (expected 7 arguments)\n");
   if (TYPEOF(sp[-args]) != T_OBJECT ||
       !get_storage(sp[-args].u.object,image_program))
      Pike_error("Image.X.encode_truecolor_masks: illegal argument 1 (expected image object)\n");

   if (args>7)
       if (TYPEOF(sp[7-args]) != T_OBJECT ||
	  !get_storage(ct=sp[7-args].u.object,image_colortable_program))
	 Pike_error("Image.X.encode_truecolor_masks: illegal argument 8 (expected colortable object)\n");

   if (TYPEOF(sp[1-args]) != T_INT)
      Pike_error("Image.X.encode_truecolor_masks: illegal argument 2 (expected integer)\n");
   if (TYPEOF(sp[2-args]) != T_INT)
      Pike_error("Image.X.encode_truecolor_masks: illegal argument 3 (expected integer)\n");

   if (TYPEOF(sp[3-args]) != T_INT)
      Pike_error("Image.X.encode_truecolor_masks: illegal argument 4 (expected integer)\n");

   image_x_examine_mask(sp+4-args,"argument 3 (red mask)",&rbits,&rshift);
   image_x_examine_mask(sp+5-args,"argument 4 (blue mask)",&gbits,&gshift);
   image_x_examine_mask(sp+6-args,"argument 5 (green mask)",&bbits,&bshift);

   if (ct) add_ref(ct);
   pop_n_elems(args-4);
   push_int(rbits);
   push_int(rshift);
   push_int(gbits);
   push_int(gshift);
   push_int(bbits);
   push_int(bshift);
   if (ct)
   {
      push_object(ct);
      image_x_encode_truecolor(11);
   }
   else
      image_x_encode_truecolor(10);
}

/*! @decl string encode_pseudocolor(object image,int bpp,int alignbits,int vbpp,object colortable)
 *! @decl string encode_pseudocolor(object image,int bpp,int alignbits,int vbpp,object colortable,string translate)
 *!
 *! Pack an image into a string of color indices.
 *!
 *! @param image
 *!   the image object to encode
 *!
 *! @param bpp
 *!   bits per pixel, how many bits each pixel should take
 *!
 *! @param vbpp
 *!   value bits per pixel; how many bits per pixel that really
 *!   contains information
 *!
 *! @param alignbits
 *!   the number of even bits each line should be padded to
 *!
 *! @param colortable
 *!   colortable to get indices for pseudocolor
 *!
 *! @param translate
 *!   translate table for colors. Length of this string should be
 *!   1<<vbpp (or 2<<vbpp if vbpp are greater than 8).
 *!
 *! @note
 *!   currently, only up to 16 bits pseudocolor is supported.
 */

static void image_x_encode_pseudocolor_1byte_exact(INT32 args,
						   struct image *img,
						   struct neo_colortable *nct,
						   int bpp,int vbpp,
						   int alignbits,
						   unsigned char* translate)
{
   struct pike_string *dest;
   INT32 linemod=(alignbits-((img->xsize*bpp+alignbits-1)%alignbits)-1)>>3;
   INT32 mask=((1<<vbpp)-1);

   dest=begin_shared_string(img->xsize*img->ysize);

   if (!image_colortable_index_8bit_image(nct,img->img,
					  (unsigned char*)(dest->str),
					  img->xsize*img->ysize,img->xsize))
   {
      do_free_unlinked_pike_string (dest);
      Pike_error("Image.x.encode_pseudocolor: colortable not initialised.\n");
   }

   if (!translate && !linemod)
   {
      pop_n_elems(args);
      push_string(end_shared_string(dest));
      return;
   }

   if (!linemod)
   {
      unsigned char *d;
      INT32 n;
      d=(unsigned char*)dest->str;
      n=img->xsize*img->ysize;
      while (n--) *d=translate[(*d)&mask],d++;
      pop_n_elems(args);
      push_string(end_shared_string(dest));
      return;
   }

   do
   {
      unsigned char *d;
      unsigned char *s;
      INT32 y,x,m;

      struct pike_string *dest2;
      dest2=begin_shared_string((img->xsize+linemod)*img->ysize);

      s=(unsigned char*)(dest->str);
      d=(unsigned char*)(dest2->str);

      y=img->ysize;
      while (y--)
      {
	 if (translate)
	    { x=img->xsize; while (x--) *(d++)=translate[(*(s++))&mask]; }
	 else memcpy(d,s,img->xsize),d+=img->xsize,s+=img->xsize;
	 m=linemod;
	 while (m--) *(d++)=0;
      }

      do_free_unlinked_pike_string (dest);
      pop_n_elems(args);
      push_string(end_shared_string(dest2));
   }
   while (0);
}

static void image_x_encode_pseudocolor_1byte(INT32 args,
					     struct image *img,
					     struct neo_colortable *nct,
					     int bpp,int vbpp,int alignbits,
					     unsigned char* translate)
{
   struct pike_string *dest;
   INT32 blinemod=(alignbits-((img->xsize*bpp+alignbits-1)%alignbits)-1);
   unsigned char *d;
   unsigned char *s;
   INT32 y,x,bit,bp;
   unsigned long b;
   struct pike_string *dest2;

   dest=begin_shared_string(img->xsize*img->ysize);

   if (!image_colortable_index_8bit_image(nct,img->img,
					  (unsigned char*)(dest->str),
					  img->xsize*img->ysize,img->xsize))
   {
      do_free_unlinked_pike_string (dest);
      Pike_error("Image.x.encode_pseudocolor: colortable not initialised.\n");
   }

   dest2=begin_shared_string(((img->xsize*bpp+blinemod)*img->ysize+7)/8);

   s=(unsigned char*)(dest->str);
   d=(unsigned char*)(dest2->str);
   bit=0;
   *d=0;

#ifdef BITDEBUG
   fprintf(stderr, "image_x_encode_pseudo_color(%d, [%d,%d], X, %d, %d, %d, X)\n",
	   args, img->xsize, img->ysize,
	   bpp, vbpp, alignbits);
#endif /* BITDEBUG */

   y=img->ysize;
   while (y--)
   {
      if (translate)
      {
	 x=img->xsize;
	 while (x--)
	 {
	    b = (translate[*(s++)]<<(32-vbpp)) & 0xffffffff;
	    bp = bpp;
	    while (bp>8-bit)
	    {
	       *d|=(unsigned char)(b>>(24+bit));
	       b<<=8-bit;
	       bp-=8-bit;
	       *(++d)=0; bit=0;
	    }
	    *d|=b>>24;
	    bit+=bp;
	    if (bit==8) *(++d)=0,bit=0;
	 }
      }
      else
      {
	 x=img->xsize;
	 while (x--)
	 {
	    b = (((unsigned long)*(s++))<<(32-bpp)) & 0xffffffff;
	    bp = bpp;
	    while (bp>8-bit)
	    {
#ifdef BITDEBUG
	       fprintf(stderr,"   b=%08x *d=%02x bp=%d bit=%d\n",b,*d,bp,bit);
#endif
	       *d|=(unsigned char)(b>>(24+bit));
	       b<<=8-bit;
	       bp-=8-bit;
#ifdef BITDEBUG
	       fprintf(stderr,">  b=%08x *d=%02x bp=%d bit=%d\n",b,*d,bp,bit);
#endif
	       *(++d)=0; bit=0;
	    }
#ifdef BITDEBUG
	    fprintf(stderr," - b=%08x *d=%02x bp=%d bit=%d\n",b,*d,bp,bit);
#endif
	    *d|=(unsigned char)(b>>(24+bit));
	    bit+=bp;
	    if (bit==8) *(++d)=0,bit=0;
#ifdef BITDEBUG
	    fprintf(stderr,"^- b=%08x *d=%02x bp=%d bit=%d\n",b,*d,bp,bit);
#endif
	 }
      }
      bp=blinemod;
      while (bp>8-bit) *(++d)=0,bp-=8-bit,bit=0;
      bit+=bp;
      if (bit==8) *(++d)=0,bit=0;
   }

   do_free_unlinked_pike_string (dest);
   pop_n_elems(args);
   push_string(end_shared_string(dest2));
}

static void image_x_encode_pseudocolor_2byte(INT32 args,
					     struct image *img,
					     struct neo_colortable *nct,
					     int bpp,int vbpp,int alignbits,
					     unsigned short  *translate)
{
   struct pike_string *dest;
   INT32 blinemod=(alignbits-((img->xsize*bpp+alignbits-1)%alignbits)-1);
   unsigned char *d;
   unsigned char *s;
   unsigned long b;
   INT32 y,x,bit,bp;
   struct pike_string *dest2;

   dest=begin_shared_string(img->xsize*img->ysize);

   if (!image_colortable_index_8bit_image(nct,img->img,
					  (unsigned char*)(dest->str),
					  img->xsize*img->ysize,img->xsize))
   {
      do_free_unlinked_pike_string (dest);
      Pike_error("Image.x.encode_pseudocolor: colortable not initialised.\n");
   }

   dest2=begin_shared_string(((img->xsize*bpp+blinemod)*img->ysize+7)/8);

   s=(unsigned char*)(dest->str);
   d=(unsigned char*)(dest2->str);
   *d=0;
   bit=0;

   y=img->ysize;
   while (y--)
   {
      if (translate)
      {
	 x=img->xsize;
	 while (x--)
	 {
	   /* NOTE: The ntohs macro may evaluate it's argument more
	    * than once. */
	    unsigned short t = translate[*(s++)];
	    b=(unsigned long)ntohs(t)<<(32-vbpp);
	    bp = bpp;
	    while (bp>8-bit)
	    {
	       *d|=(unsigned char)(b>>(24+bit));
	       b<<=8-bit;
	       bp-=8-bit;
	       *(++d)=0; bit=0;
	    }
	    *d|=b>>24;
	    bit+=bp;
	    if (bit==8) *(++d)=0,bit=0;
	 }
      }
      else
      {
	 x=img->xsize;
	 while (x--)
	 {
	    b=(unsigned long)(*(s++))<<(32-bpp);
	    bp = bpp;
	    while (bp>8-bit)
	    {
	       *d|=(unsigned char)(b>>(24+bit));
	       b<<=8-bit;
	       bp-=8-bit;
	       *(++d)=0; bit=0;
	    }
	    *d|=b>>24;
	    bit+=bp;
	    if (bit==8) *(++d)=0,bit=0;
	 }
      }
      bp=blinemod;
      while (bp>8-bit) *(++d)=0,bp-=8-bit,bit=0;
      bit+=bp;
      if (bit==8) *(++d)=0,bit=0;
   }

   do_free_unlinked_pike_string (dest);
   pop_n_elems(args);
   push_string(end_shared_string(dest2));
}

void image_x_encode_pseudocolor(INT32 args)
{
   INT32 bpp,alignbits,vbpp;
   struct image *img = NULL;
   struct neo_colortable *nct = NULL;
   char *translate=NULL;

   if (args<5)
      Pike_error("Image.X.encode_pseudocolor: too few arguments.\n");
   if (TYPEOF(sp[1-args]) != T_INT)
      Pike_error("Image.X.encode_pseudocolor: illegal argument 2 (expected integer)\n");
   if (TYPEOF(sp[2-args]) != T_INT)
      Pike_error("Image.X.encode_pseudocolor: illegal argument 3 (expected integer)\n");
   if (TYPEOF(sp[3-args]) != T_INT)
      Pike_error("Image.X.encode_pseudocolor: illegal argument 4 (expected integer)\n");
   bpp=sp[1-args].u.integer;
   alignbits=sp[2-args].u.integer;
   vbpp=sp[3-args].u.integer;
   if (!alignbits) alignbits=1;

   if (TYPEOF(sp[-args]) != T_OBJECT ||
       !(img=get_storage(sp[-args].u.object,image_program)))
      Pike_error("Image.X.encode_pseudocolor: illegal argument 1 (expected image object)\n");
   if (TYPEOF(sp[4-args]) != T_OBJECT ||
       !(nct=get_storage(sp[4-args].u.object,image_colortable_program)))
      Pike_error("Image.X.encode_pseudocolor: illegal argument 4 (expected colortable object)\n");

   if (args>5) {
      if (TYPEOF(sp[5-args]) != T_STRING)
	 Pike_error("Image.X.encode_pseudocolor: illegal argument 6 (expected string)\n");
      else if (sp[5-args].u.string->len!=((vbpp>8)?2:1)<<vbpp)
	 Pike_error("Image.X.encode_pseudocolor: illegal argument 6 "
	       "(expected translate string of length %d, not %ld)\n",
               ((vbpp>8)?2:1)<<vbpp, (long)sp[5-args].u.string->len);
      else
	 translate=sp[5-args].u.string->str;
   }
   if ( vbpp==8 && bpp==8 && !((bpp*img->xsize)%alignbits) )
      image_x_encode_pseudocolor_1byte_exact(args,img,nct,bpp,vbpp,alignbits,
					     (unsigned char*)translate);
   else if (vbpp<=8)
      image_x_encode_pseudocolor_1byte(args,img,nct,bpp,vbpp,alignbits,
				       (unsigned char*)translate);
   else if (vbpp<=16)
      image_x_encode_pseudocolor_2byte(args,img,nct,bpp,vbpp,alignbits,
				       (unsigned short*)translate);
   else Pike_error("Image.X.encode_pseudocolor: sorry, too many bits (%d>16)\n",
	      vbpp);
}

/*! @decl object decode_truecolor(string data,int width,int height,int bpp,int alignbits,int swapbytes,int rbits,int rshift,int gbits,int gshift,int bbits,int bshift)
 *! @decl object decode_truecolor_masks(string data,int width,int height,int bpp,int alignbits,int swapbytes,int rmask,int gmask,int bmask)
 *!
 *! lazy support for truecolor ZPixmaps
 *!
 *! @note
 *!   currently, only byte-aligned masks are supported
 */

static void image_x_decode_truecolor(INT32 args)
{
   struct pike_string *ps;
   unsigned char *s;
   size_t len;
   INT32 width,height,bpp,alignbits,swapbytes;
   INT32 rbits,rshift,gbits,gshift,bbits,bshift;
   int i;
   INT32 n;
   rgb_group *d;
   struct neo_colortable *nct=NULL;

   if (args<12)
      Pike_error("Image.X.decode_truecolor: too few arguments\n");
   if (TYPEOF(sp[-args]) != T_STRING)
      Pike_error("Image.X.decode_truecolor: illegal argument 1\n");
   for (i=1; i<12; i++)
      if (TYPEOF(sp[i-args]) != T_INT)
	 Pike_error("Image.X.decode_truecolor: illegal argument %d\n",i+1);

   ps=sp[-args].u.string;
   s=(unsigned char*)ps->str;
   len = ps->len;
   width=sp[1-args].u.integer;
   height=sp[2-args].u.integer;
   bpp=sp[3-args].u.integer;
   alignbits=sp[4-args].u.integer;
   swapbytes=sp[5-args].u.integer;
   rbits=sp[6-args].u.integer;
   rshift=sp[7-args].u.integer;
   gbits=sp[8-args].u.integer;
   gshift=sp[9-args].u.integer;
   bbits=sp[10-args].u.integer;
   bshift=sp[11-args].u.integer;

   if (rshift>=bpp || rshift<0 ||
       gshift>=bpp || gshift<0 ||
       bshift>=bpp || bshift<0)
      Pike_error("Image.X.decode_truecolor: illegal colorshifts (%d, %d, %d), bpp: %d\n",
                 rshift, gshift, bshift, bpp);

   if (rbits < 0 || gbits < 0 || bbits < 0 ||
       rbits > 24 || gbits > 24 || bbits > 24 ||
       rbits + gbits + bbits > 24)
   {
	 Pike_error("Image.X.decode_truecolor: illegal colorbits\n");
   }

   if (args>12)
   {
      if (TYPEOF(sp[12-args]) != T_OBJECT ||
	  !(nct=get_storage(sp[12-args].u.object,image_colortable_program)))
	 Pike_error("Image.X.decode_truecolor: illegal argument 13, expected colortable\n");
      if (nct->type!=NCT_FLAT)
	 Pike_error("Image.X.decode_truecolor: illegal argument 13, expected colortable in flat mode\n");

      if (nct->u.flat.numentries<(1<<rbits) ||
	  nct->u.flat.numentries<(1<<gbits) ||
	  nct->u.flat.numentries<(1<<bbits))
	 Pike_error("Image.X.decode_truecolor: colortable too small\n");
   }

   if (bbits==8 && rbits==8 && gbits==8  &&
       !((rshift|gshift|bshift|alignbits|bpp)&7))
   {
      int rpos=(rshift>>3);
      int gpos=(gshift>>3);
      int bpos=(bshift>>3);
      int Bpp=(bpp>>3);
      struct object *o;
      struct image *img;

      if (swapbytes)
	 rpos=Bpp-1-rpos,
	    gpos=Bpp-1-gpos,
	    bpos=Bpp-1-bpos;

      n=width*height;

      if (n && ((rpos < 0 || gpos < 0 || bpos < 0) ||
          !((size_t)rpos < len && (size_t)gpos < len && (size_t)bpos < len)))
      {
         Pike_error("Image.X.decode_trucolor: Malformed X image data\n");
      }

      push_int(width);
      push_int(height);
      o=clone_object(image_program,2);
      img=get_storage(o,image_program);

      d=img->img;

      if (nct)
	 while (n--)
	 {
	    d->r=nct->u.flat.entries[s[rpos]].color.r;
	    d->g=nct->u.flat.entries[s[gpos]].color.g;
	    d->b=nct->u.flat.entries[s[bpos]].color.b;
	    d++;

            /* Stop unless there is another complete pixel. */
            if (len < 2*(size_t)Bpp)
	       break;
	    len-=Bpp;
	    s+=Bpp;
	 }
      else
	 while (n--)
	 {
	    d->r=s[rpos];
	    d->g=s[gpos];
	    d->b=s[bpos];
	    d++;

            /* Stop unless there is another complete pixel. */
            if (len < 2*(size_t)Bpp)
	       break;
	    len-=Bpp;
	    s+=Bpp;
	 }

      pop_n_elems(args);
      push_object(o);
   }
   else if (bpp==16 && !(alignbits&15))
   {
      struct object *o;
      struct image *img;
      int rmask=(1<<rbits)-1;
      int gmask=(1<<gbits)-1;
      int bmask=(1<<bbits)-1;

      push_int(width);
      push_int(height);
      o=clone_object(image_program,2);
      img=get_storage(o,image_program);

      if (nct)
      {
	 d=img->img;
	 n=width*height;
	 while (n-- && len>=2)
	 {
	    int x;
	    if (swapbytes)
	       x=s[0]+(((int)s[1])<<8);
	    else
	       x=s[1]+(((int)s[0])<<8);

	    d->r=nct->u.flat.entries[(x>>rshift)&rmask].color.r;
	    d->g=nct->u.flat.entries[(x>>gshift)&gmask].color.g;
	    d->b=nct->u.flat.entries[(x>>bshift)&bmask].color.b;
	    d++;

	    len-=2;
	    s+=2;
	 }
      }
      else
      {
	 int i,j;
	 COLORTYPE *rtbl;
	 COLORTYPE *gtbl;
	 COLORTYPE *btbl;

	 if (!(rbits && gbits && bbits))
	   Pike_error("Image.X.decode_truecolor: illegal colorshifts\n");

	 check_c_stack((1 << rbits) + (1 << gbits) + (1 << bbits));

	 rtbl = alloca(1<<rbits);
	 gtbl = alloca(1<<gbits);
	 btbl = alloca(1<<bbits);

	 if (!rtbl || !gtbl || !btbl)
	   SIMPLE_OUT_OF_MEMORY_ERROR("decode_truecolor",
				      (1<<rbits)+(1<<rbits)+(1<<rbits));

	 for (j=0,i=24-rbits; i>0; i-=rbits) j+=1<<i;
	 for (i=0; i<(1<<rbits); i++) rtbl[i]=(j*i)>>16;
	 for (j=0,i=24-gbits; i>0; i-=gbits) j+=1<<i;
	 for (i=0; i<(1<<gbits); i++) gtbl[i]=(j*i)>>16;
	 for (j=0,i=24-bbits; i>0; i-=bbits) j+=1<<i;
	 for (i=0; i<(1<<bbits); i++) btbl[i]=(j*i)>>16;

	 d=img->img;
	 n=width*height;
	 while (n-- && len>=2)
	 {
	    int x;
	    if (swapbytes)
	       x=s[0]+(((int)s[1])<<8);
	    else
	       x=s[1]+(((int)s[0])<<8);

	    d->r=rtbl[(x>>rshift)&rmask];
	    d->g=gtbl[(x>>gshift)&gmask];
	    d->b=btbl[(x>>bshift)&bmask];
	    d++;

	    len-=2;
	    s+=2;
	 }
      }
      pop_n_elems(args);
      push_object(o);
   }
   else
   {
      Pike_error("Image.X.decode_truecolor: currently not supported non-byte ranges\n");
   }
}

void image_x_decode_truecolor_masks(INT32 args)
{
   struct object *ct=NULL;
   int rbits,rshift,gbits,gshift,bbits,bshift;

   if (args<9)
      Pike_error("Image.X.decode_truecolor_masks: too few arguments (expected 9 arguments)\n");
   if (TYPEOF(sp[-args]) != T_STRING)
      Pike_error("Image.X.decode_truecolor_masks: illegal argument 1 (expected string)\n");

   if (args>9)
       if (TYPEOF(sp[9-args]) != T_OBJECT ||
          !get_storage(ct=sp[9-args].u.object,image_colortable_program))
         Pike_error("Image.X.decode_truecolor_masks: illegal argument 10 (expected colortable object)\n");

   if (TYPEOF(sp[6-args]) != T_INT)
      Pike_error("Image.X.decode_truecolor_masks: illegal argument 7 (expected integer)\n");
   if (TYPEOF(sp[7-args]) != T_INT)
      Pike_error("Image.X.decode_truecolor_masks: illegal argument 8 (expected integer)\n");

   if (TYPEOF(sp[8-args]) != T_INT)
      Pike_error("Image.X.decode_truecolor_masks: illegal argument 9 (expected integer)\n");

   image_x_examine_mask(sp+6-args,"argument 7 (red mask)",&rbits,&rshift);
   image_x_examine_mask(sp+7-args,"argument 8 (green mask)",&gbits,&gshift);
   image_x_examine_mask(sp+8-args,"argument 9 (blue mask)",&bbits,&bshift);

   if (ct) add_ref(ct);
   pop_n_elems(args-6);
   push_int(rbits);
   push_int(rshift);
   push_int(gbits);
   push_int(gshift);
   push_int(bbits);
   push_int(bshift);
   if (ct)
   {
      push_object(ct);
      image_x_decode_truecolor(13);
   }
   else
      image_x_decode_truecolor(12);
}

/*! @decl object decode_pseudocolor(string data,int width,int height,int bpp,int alignbits,int swapbytes,object colortable)
 *!
 *! lazy support for pseudocolor ZPixmaps
 *!
 *! @note
 *!   currently, only byte-aligned pixmaps are supported
 */

void image_x_decode_pseudocolor(INT32 args)
{
   struct pike_string *ps;
   unsigned char *s;
   size_t len;
   INT32 width,height,bpp,alignbits,swapbytes;
   int i;
   INT32 n, m;
   rgb_group *d;
   struct neo_colortable *nct = NULL;
   struct object *ncto = NULL;

   if (args<7)
      Pike_error("Image.X.decode_pseudocolor: too few arguments\n");
   if (TYPEOF(sp[-args]) != T_STRING)
      Pike_error("Image.X.decode_pseudocolor: illegal argument 1\n");
   for (i=1; i<6; i++)
      if (TYPEOF(sp[i-args]) != T_INT)
	 Pike_error("Image.X.decode_pseudocolor: illegal argument %d\n",i+1);
   if (TYPEOF(sp[6-args]) != T_OBJECT ||
       !(nct=get_storage(ncto=sp[6-args].u.object,image_colortable_program)))
      Pike_error("Image.X.decode_pseudocolor: illegal argument 7\n");

   if (nct->type!=NCT_FLAT)
      /* fix me some other day */
      Pike_error("Image.X.decode_pseudocolor: argument 7, colortable, needs to be a flat colortable\n");

   add_ref(ps=sp[-args].u.string);
   s=(unsigned char*)ps->str;
   len = ps->len;
   width=sp[1-args].u.integer;
   height=sp[2-args].u.integer;
   bpp=sp[3-args].u.integer;
   alignbits=sp[4-args].u.integer;
   swapbytes=sp[5-args].u.integer;

   add_ref(ncto);

   pop_n_elems(args);

   if (bpp==8)
   {
      struct object *o;
      struct image *img;

      push_int(width);
      push_int(height);
      o=clone_object(image_program,2);
      img=get_storage(o,image_program);

      d=img->img;
      n=width*height;
      while (n--)
      {
	 if (*s>=nct->u.flat.numentries)
	    *d=nct->u.flat.entries[0].color;
	 else
	    *d=nct->u.flat.entries[*s].color;
	 d++;

	 if (n && len<=1)
	    break;
	 len--;
	 s++;
      }

      free_string(ps);
      free_object(ncto);
      push_object(o);
   }
   else if (bpp>=0 && bpp<8)
   {
      struct object *o;
      struct image *img;

      push_int(width);
      push_int(height);
      o=clone_object(image_program,2);
      img=get_storage(o,image_program);

      d=img->img;
      m=height;
      while (m--)
      {
	int bits=0, x=0, p;
	n=width;
	while (n--)
	{
	  if(bits<bpp && len>0)
	  {
	    x = (x<<8)|(*s++);
	    len--;
	    bits += 8;
	  }
	  p = (x>>(bits-bpp))&((1<<bpp)-1);
	  bits -= bpp;
	  if (p>=nct->u.flat.numentries)
	    *d=nct->u.flat.entries[0].color;
	  else
	    *d=nct->u.flat.entries[p].color;
	  d++;
	}
      }
      free_string(ps);
      free_object(ncto);
      push_object(o);
   }
   else
   {
      free_object(ncto);
      free_string(ps);
      Pike_error("Image.X.decode_pseudocolor: currently not supported non-byte ranges\n");
   }
}

/*! @decl string convert_xy_to_z(string data,int width,int height,int bpp,int|void alignbits,int|void bitmap_bit_order,int|void byte_order)
 *!
 *! lazy support for converting XYPixmaps to ZPixmaps.
 *!
 *! alignbits defaults to 8 bits (ie byte-aligned), bitmap_bit_order to
 *! zero (ie LSBFirst) and byte_order to the same as bitmap_bit_order.
 *!
 *! @note
 *!   currently, only byte-aligned pixmaps are supported
 */

void image_x_convert_xy_to_z(INT32 args)
{
   struct pike_string *data;
   unsigned int xsz, ysz, bits, align = 8, bit_order = 0, byte_order = 2;
   struct pike_string *res;
   int bytes_per_pixel, dalign = 0;
   unsigned int bytes_per_16pixel = 0;
   unsigned int bytes_per_line;
   unsigned int b, boff, bit;
   unsigned char *s;
   get_all_args(NULL, args, "%n%d%d%d.%d%d%d",
                &data, &xsz, &ysz, &bits, &align, &bit_order, &byte_order);

   if (byte_order == 2) byte_order = bit_order;

   if (!align) {
      Pike_error("Image.X.convert_xy_to_z: Invalid alignment.\n");
   }
   b = (xsz % align);
   if (b) b = align - b;        /* Number of pad bits per scan line. */

   /* Number of pad bytes per scan line. Any remaining pad bits are in the
    * last byte with pixels, since whole bytes are read. */
   align = b>>3;

   if (!xsz || !ysz || !bits) {
      pop_n_elems(args);
      push_empty_string();
      return;
   }

   if (bits > 0xffff) {
      Pike_error("Image.X.convert_xy_to_z: Invalid number of bitplanes.\n");
   }

   /* Every bitplane has ysz scan lines. Divide, since the product may
    * overflow.
    *
    * NB: No need for pad bytes for the last scan line.
    */
   if ((size_t)(xsz>>3) + !!(xsz & 7) + align >
       ((size_t)data->len + align) / ysz / bits) {
      Pike_error("Image.X.convert_xy_to_z: Insufficient bitplane data.\n");
   }

   bytes_per_pixel = (bits + 7)>>3;
   if (xsz > (unsigned int)0x7fffffff / bytes_per_pixel / ysz) {
      Pike_error("Image.X.convert_xy_to_z: Image too large.\n");
   }
   bytes_per_line = xsz * bytes_per_pixel;
   res = begin_shared_string(ysz * bytes_per_line);

   s = STR0(data);
   memset(STR0(res), 0, res->len);

   dalign = (-xsz) & 7;		/* Byte alignment. */
   dalign *= -bytes_per_pixel;

   if (!bit_order) {
      /* LSBFirst. */
      bytes_per_16pixel = bytes_per_pixel<<4;
      bytes_per_pixel = -bytes_per_pixel;
   }

   for (b = 0; b < bits; b++) {
      unsigned int y;
      unsigned char *nextd = STR0(res);
      unsigned char *d = nextd;
      if (!bit_order) {
         /* Initial step should only advance 8pixels. */
         d -= bytes_per_16pixel>>1;
         d += bytes_per_pixel;
      }
      if (byte_order) {
         /* MSBFirst. */
         boff = b>>3;
      } else {
         /* LSBFirst. */
         boff = (bits - b - 1)>>3;
      }
      /* NB: The bitmaps come with the most significant bitplane first. */
      bit = 0x80 >> (b & 7);
      for (y = 0; y < ysz; y++) {
         unsigned int x;
         unsigned char mask = 0;
         unsigned char byte = 0;
         nextd += bytes_per_line;
         /* NB: We need to read even bytes due to LSBFirst mode. */
         for (x = 0; x < ((xsz + 7) & ~7); x++) {
            mask >>= 1;
            if (!mask) {
               mask = 0x80;
               byte = *s;
               s++;
               d += bytes_per_16pixel;
            }
            if ((byte & mask) && (d + boff < nextd)) {
               /* Bit is set and is not a pad bit. */
               d[boff] |= bit;
            }
            d += bytes_per_pixel;
         }
         s += align;
         d += dalign;
      }
   }
   pop_n_elems(args);
   push_string(end_shared_string(res));
}

/*! @decl string encode_bitmap(Image.Image image)
 *!
 *! Pack an image into a bitmap with one bit for each pixel. Pixels
 *! that aren't black become 1.
 *!
 *! @returns
 *!   the bitmap, row by row. The leftmost pixel is in the least
 *!   significant bit of a byte, and each row is padded to whole
 *!   bytes.
 *!
 *! @seealso
 *!   @[Image.Image->tobitmap]
 */
void image_x_encode_bitmap(INT32 args)
{
   int xs;
   int i,j,left,bit,dbits;
   struct pike_string *res;
   unsigned char *d;
   rgb_group *s;
   struct image *img = NULL;

   if (!args)
      SIMPLE_WRONG_NUM_ARGS_ERROR("encode_bitmap",1);

   if (TYPEOF(sp[-args]) != T_OBJECT ||
       !(img=get_storage(sp[-args].u.object,image_program)))
      SIMPLE_ARG_TYPE_ERROR("encode_bitmap",1,"Image.Image");

   if (!img->img)
      SIMPLE_ARG_TYPE_ERROR("encode_bitmap",1,"image object with image");

   xs=(img->xsize+7)>>3;

   res=begin_shared_string(xs*img->ysize);
   d=(unsigned char *)res->str;

   s=img->img;

   j=img->ysize;
   while (j--)
   {
      i=img->xsize;
      while (i)
      {
	 left=8;
	 bit=1;
	 dbits=0;
	 while (left-- && i)
	 {
	    if (s->r||s->g||s->b) dbits|=bit;
	    bit<<=1;
	    s++;
	    i--;
	 }
	 *(d++)=(unsigned char)dbits;
      }
   }

   pop_n_elems(args);
   push_string(end_shared_string(res));
}

/**** init module ********************************************/

struct program *image_x_module_program=NULL;

void init_image_x(void)
{
   ADD_FUNCTION("encode_truecolor",image_x_encode_truecolor,
		tFunc(tObj tInt tInt tInt
		      tInt tInt tInt tInt tInt tInt tOr(tObj,tVoid), tStr), 0);

   ADD_FUNCTION("encode_truecolor_masks",image_x_encode_truecolor_masks,
		tFunc(tObj tInt tInt tInt
		      tInt tInt tInt tOr(tObj,tVoid), tStr), 0);

   ADD_FUNCTION("encode_pseudocolor",image_x_encode_pseudocolor,
		tFunc(tObj tInt tInt tInt tObj tOr(tStr,tVoid), tStr), 0);

   ADD_FUNCTION("encode_bitmap",image_x_encode_bitmap, tFunc(tObj,tStr8), 0);

   ADD_FUNCTION("examine_mask",image_x_call_examine_mask,
		tFunc(tInt,tArr(tInt)), 0);

   ADD_FUNCTION("decode_truecolor",image_x_decode_truecolor,
		tFunc(tStr tInt tInt tInt tInt tInt tInt
		      tInt tInt tInt tInt tInt, tObj), 0);

   ADD_FUNCTION("decode_truecolor_masks",image_x_decode_truecolor_masks,
		tFunc(tStr tInt tInt tInt tInt
		      tInt tInt tInt tInt, tObj), 0);

   ADD_FUNCTION("decode_pseudocolor",image_x_decode_pseudocolor,
		tFunc(tStr tInt tInt tInt tInt tInt tObj,tObj), 0);

   ADD_FUNCTION("convert_xy_to_z", image_x_convert_xy_to_z,
                tFunc(tStr8 tInt tInt tInt tOr(tInt1Plus,tVoid)
                      tOr(tInt01,tVoid) tOr(tInt01,tVoid), tStr8), 0);
}

void exit_image_x(void)
{
}

/*! @endmodule
 */

/*! @endmodule
 */
