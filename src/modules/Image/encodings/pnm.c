/* -*- mode: C; c-basic-offset: 3; -*-
|| This file is part of Pike. For copyright information see COPYRIGHT.
|| Pike is distributed under GPL, LGPL and MPL. See the file COPYING
|| for more information.
*/

/*! @module Image
 */

/*! @module PNM
 *!
 *! This submodule keeps the PNM encode/decode capabilities
 *! of the @[Image] module.
 *!
 *! PNM is a common image storage format on unix systems,
 *! and is a very simple format.
 *!
 *! This format doesn't use any color palette.
 *!
 *! The format is divided into seven subformats;
 *!
 *! @pre{
 *! P1(PBM) - ascii bitmap (only two colors)
 *! P2(PGM) - ascii greymap (only grey levels)
 *! P3(PPM) - ascii truecolor
 *! P4(PBM) - binary bitmap
 *! P5(PGM) - binary greymap
 *! P6(PPM) - binary truecolor
 *! P7(PAM) - binary greymap or truecolor with optional alpha channel
 *!           (only decoding)
 *! @}
 *!
 *! Simple encoding:
 *!
 *! @[encode],
 *!
 *! @[encode_binary],
 *!
 *! @[encode_ascii]
 *!
 *! Simple decoding:
 *!
 *! @[decode], @[_decode]
 *!
 *! Advanced encoding:
 *!
 *! @[encode_P1],
 *!
 *! @[encode_P2],
 *!
 *! @[encode_P3],
 *!
 *! @[encode_P4],
 *!
 *! @[encode_P5],
 *!
 *! @[encode_P6]
 *!
 *! @seealso
 *!   @[Image], @[Image.Image], @[Image.GIF]
 */
#include "global.h"

#include <math.h>
#include <ctype.h>

#include "stralloc.h"
#include "pike_macros.h"
#include "object.h"
#include "interpret.h"
#include "svalue.h"
#include "pike_error.h"
#include "operators.h"
#include "mapping.h"
#include "builtin_functions.h"
#include "module_support.h"
#include "pike_types.h"

#include "image.h"

#include "encodings.h"


#define sp Pike_sp

extern struct program *image_colortable_program;
extern struct program *image_program;


/* internal read foo */

struct pnm_reader
{
   const unsigned char *s, *end;
};

static int is_pnm_space(unsigned char c)
{
   return c==' ' || (c>=9 && c<=13);
}

static void skip_to_eol(struct pnm_reader *r)
{
   while (r->s<r->end && *r->s!='\n') r->s++;
}

/* Skip whitespace and comments. */
static void skipwhite(struct pnm_reader *r)
{
   while (r->s<r->end)
   {
      if (*r->s=='#')
         skip_to_eol(r);
      else if (is_pnm_space(*r->s))
         r->s++;
      else
         break;
   }
}

/* Read a number. It is limited to MAX_INT32 if it is larger, and 0 if
 * there isn't any. */
static INT32 getnextnum(struct pnm_reader *r)
{
   INT32 i=0;
   skipwhite(r);
   while (r->s<r->end && *r->s>='0' && *r->s<='9')
   {
      int digit=*(r->s++)-'0';
      if (i>(MAX_INT32-digit)/10)
         i=MAX_INT32;
      else
         i=i*10+digit;
   }
   return i;
}

/* A single whitespace separates the header from binary data. It may be
 * the end of a comment. */
static void skip_header_end(struct pnm_reader *r)
{
   if (r->s<r->end && *r->s=='#') skip_to_eol(r);
   if (r->s<r->end) r->s++;
}

static inline unsigned char scale_sample(INT32 c, INT32 maxval)
{
   if (c>=maxval) return 255;
   if (maxval==255) return (unsigned char)c;
   return (unsigned char)((c*(INT64)255+maxval/2)/maxval);
}

/* Read a binary sample with one or two bytes. The missing ones in
 * truncated files are 0. */
static inline unsigned char getsample(struct pnm_reader *r, INT32 maxval)
{
   INT32 c;
   if (maxval<256)
   {
      if (r->s>=r->end) return 0;
      c=*(r->s++);
   }
   else
   {
      if (r->end-r->s<2)
      {
         r->s=r->end;
         return 0;
      }
      c=(r->s[0]<<8)|r->s[1];
      r->s+=2;
   }
   return scale_sample(c,maxval);
}

struct pam_header
{
   INT32 width, height, depth, maxval;
};

#define IS_WORD(LIT) (len==CONSTANT_STRLEN(LIT) && !memcmp(word,LIT,len))

/* Read the header of a P7 file, after the magic number. */
static void read_pam_header(struct pnm_reader *r, struct pam_header *h)
{
   int color=0, alpha=0;

   h->width=h->height=h->depth=0;
   h->maxval=255;

   /* "P7 332" is the start of the thumbnails that xv writes. */
   if (r->s<r->end && *r->s!='\n' && *r->s!='\r')
      Pike_error("Image.PNM.decode(): given pnm data has illegal or unknown type\n");

   for (;;)
   {
      const unsigned char *word;
      size_t len;

      skipwhite(r);
      word=r->s;
      while (r->s<r->end && !is_pnm_space(*r->s)) r->s++;
      len=r->s-word;

      if (IS_WORD("ENDHDR"))
      {
         skip_to_eol(r);
         if (r->s<r->end) r->s++;
         break;
      }
      else if (IS_WORD("WIDTH"))
         h->width=getnextnum(r);
      else if (IS_WORD("HEIGHT"))
         h->height=getnextnum(r);
      else if (IS_WORD("DEPTH"))
         h->depth=getnextnum(r);
      else if (IS_WORD("MAXVAL"))
         h->maxval=getnextnum(r);
      else if (IS_WORD("TUPLTYPE"))
      {
         while (r->s<r->end && (*r->s==' ' || *r->s=='\t')) r->s++;
         word=r->s;
         skip_to_eol(r);
         len=r->s-word;
         while (len && is_pnm_space(word[len-1])) len--;

         if (IS_WORD("BLACKANDWHITE") || IS_WORD("GRAYSCALE"))
            color=1, alpha=0;
         else if (IS_WORD("BLACKANDWHITE_ALPHA") || IS_WORD("GRAYSCALE_ALPHA"))
            color=1, alpha=1;
         else if (IS_WORD("RGB"))
            color=3, alpha=0;
         else if (IS_WORD("RGB_ALPHA"))
            color=3, alpha=1;
         else if (len)
            Pike_error("Image.PNM.decode(): unsupported tuple type in pam data\n");
      }
      else
         Pike_error("Image.PNM.decode(): illegal header in pam data\n");
   }

   if (!h->depth)
      h->depth=color+alpha;

   if (h->depth<1 || h->depth>4 || (color && h->depth!=color+alpha))
      Pike_error("Image.PNM.decode(): unsupported depth in pam data\n");
}

/* Pushes the image on the stack. If alpha isn't NULL it is set to one if
 * there is an alpha channel, which then is pushed after the image. */
static void low_pnm_decode(struct pike_string *s, int *alpha)
{
   struct pnm_reader r;
   INT32 type,maxval=255,x,y;
   int depth=1;
   ptrdiff_t n;
   struct image *img;
   rgb_group *d, *a=NULL;

   r.s=STR0(s);
   r.end=r.s+s->len;

   skipwhite(&r);
   if (r.end-r.s<2 || r.s[0]!='P')
      Pike_error("Image.PNM.decode(): given string is not a pnm file\n");
   type=r.s[1];
   if (type<'1'||type>'7')
      Pike_error("Image.PNM.decode(): given pnm data has illegal or unknown type\n");
   r.s+=2;

   if (type=='7')
   {
      struct pam_header h;
      read_pam_header(&r,&h);
      x=h.width;
      y=h.height;
      depth=h.depth;
      maxval=h.maxval;
   }
   else
   {
      x=getnextnum(&r);
      y=getnextnum(&r);
      if (type!='1' && type!='4')
         maxval=getnextnum(&r);
      if (type>='4')
         skip_header_end(&r);
      if (type=='3' || type=='6')
         depth=3;
   }

   if (x<=0||y<=0)
      Pike_error("Image.PNM.decode(): given pnm data has illegal size\n");
   if (maxval==0)
      Pike_error("Image.PNM.decode(): Color maxvalue was 0.\n");
   if (maxval>65535 && type>='4')
      Pike_error("Image.PNM.decode(): Color maxvalue is too large.\n");

   push_int(x);
   push_int(y);
   push_object(clone_object(image_program,2));
   img=get_storage(sp[-1].u.object,image_program);
   d=img->img;
   n=(ptrdiff_t)x*y;

   if (alpha && (*alpha=!(depth&1)))
   {
      push_int(x);
      push_int(y);
      push_object(clone_object(image_program,2));
      a=((struct image *)get_storage(sp[-1].u.object,image_program))->img;
   }

   switch (type)
   {
      case '1':
         /* There doesn't have to be any whitespace between the bits. */
         while (n--)
         {
            int c='0';
            skipwhite(&r);
            if (r.s<r.end && *r.s>='0' && *r.s<='9') c=*(r.s++);
            d->r=d->g=d->b=c=='0'?255:0;
            d++;
         }
         break;

      case '2':
         while (n--)
         {
            d->r=d->g=d->b=scale_sample(getnextnum(&r),maxval);
            d++;
         }
         break;

      case '3':
         while (n--)
         {
            d->r=scale_sample(getnextnum(&r),maxval);
            d->g=scale_sample(getnextnum(&r),maxval);
            d->b=scale_sample(getnextnum(&r),maxval);
            d++;
         }
         break;

      case '4':
         while (y--)
         {
            INT32 i;
            int c=0;
            /* The last byte in the row is padded. */
            for (i=0; i<x; i++)
            {
               if (!(i&7)) c=r.s<r.end?*(r.s++):0;
               d->r=d->g=d->b=(c&128)?0:255;
               c<<=1;
               d++;
            }
         }
         break;

      default: /* P5, P6 and P7 */
         if (depth==3 && maxval==255 && sizeof(rgb_group)==3)  /* optimize */
         {
            memcpy(d,r.s,MINIMUM(n*3,r.end-r.s));
            break;
         }
         while (n--)
         {
            d->r=getsample(&r,maxval);
            if (depth>=3)
            {
               d->g=getsample(&r,maxval);
               d->b=getsample(&r,maxval);
            }
            else
               d->g=d->b=d->r;
            d++;
            if (!(depth&1))
            {
               unsigned char c=getsample(&r,maxval);
               if (a)
               {
                  a->r=a->g=a->b=c;
                  a++;
               }
            }
         }
         break;
   }
}

/*! @decl object decode(string data)
 *!
 *! Decodes PNM (PBM/PGM/PPM/PAM) data and creates an image object.
 *!
 *! @returns
 *!   the decoded image as an image object
 *!
 *! @note
 *!   This function may throw errors upon illegal PNM data.
 *!
 *! @seealso
 *!   @[_decode], @[encode]
 */

void img_pnm_decode(INT32 args)
{
   struct pike_string *s;
   get_all_args(NULL,args,"%n",&s);
   low_pnm_decode(s,NULL);
   stack_pop_n_elems_keep_top(args);
}

/*! @decl mapping _decode(string data)
 *!
 *! Decodes PNM (PBM/PGM/PPM/PAM) data to a mapping.
 *!
 *! @returns
 *!   @mapping
 *!     @member string "type"
 *!       @expr{"image/x-pnm"@}
 *!     @member Image.Image "image"
 *!       The decoded image.
 *!     @member Image.Image "alpha"
 *!       The alpha channel, if there is one. Only PAM files can have it.
 *!   @endmapping
 *!
 *! @note
 *!   This function may throw errors upon illegal PNM data.
 *!
 *! @seealso
 *!   @[decode]
 */

void img_pnm__decode(INT32 args)
{
   struct pike_string *s;
   int alpha=0;
   get_all_args(NULL,args,"%n",&s);

   ref_push_string(literal_type_string);
   push_static_text("image/x-pnm");
   push_static_text("image");
   low_pnm_decode(s,&alpha);
   if (alpha)
   {
      push_static_text("alpha");
      stack_swap();
   }
   f_aggregate_mapping(alpha?6:4);
   stack_pop_n_elems_keep_top(args);
}

/*
**! method string encode(object image)
**! method string encode_binary(object image)
**! method string encode_ascii(object image)
**! method string encode_P1(object image)
**! method string encode_P2(object image)
**! method string encode_P3(object image)
**! method string encode_P4(object image)
**! method string encode_P5(object image)
**! method string encode_P6(object image)
**  method string encode_P7(object image)
**!	Make a complete PNM file from an image.
**!
**!	<ref>encode_binary</ref>() and <ref>encode_ascii</ref>()
**!	uses the most optimized encoding for this image (bitmap, grey
**!	or truecolor) - P4, P5 or P6 respective P1, P2 or P3.
**!
**!	<ref>encode_P1</ref>/<ref>encode_P4</ref>
**!	assumes the image is black and white. Use
**!	<ref>Image.Image->threshold</ref>() or something like
**!	<tt><ref>Image.Colortable</ref>( ({({0,0,0}),({255,255,255})}) )<wbr>->floyd_steinberg()<wbr>->map(my_image)</tt>
**!	to get a black and white image.
**!
**!	<ref>encode_P2</ref>/<ref>encode_P5</ref> assumes the image is greyscale. Use
**!	<ref>Image.Image->grey</ref>() to get a greyscale image.
**!
**! see also: decode
**!
**! returns the encoded image as a string
**!
**! note
**!	<ref>encode</ref>() is equal to <ref>encode_binary</ref>(),
**!	but may change in a future release.
*/

void img_pnm_encode_P1(INT32 args) /* ascii PBM */
{
   char buf[80];
   struct pike_string *a,*b;
   struct image *img = NULL;
   unsigned char *c;
   int x,y;
   rgb_group *s;

   if (args<1 || TYPEOF(sp[-args]) != T_OBJECT ||
       !(img=get_storage(sp[-args].u.object,image_program)))
      Pike_error("Image.PNM.encode_P1(): Illegal arguments\n");
   if (!img->img)
      Pike_error("Image.PNM.encode_P1(): Given image is empty\n");

   snprintf(buf, sizeof(buf),
            "P1\n%"PRINTPIKEINT"d %"PRINTPIKEINT"d\n", img->xsize, img->ysize);
   a=make_shared_string(buf);

   y=img->ysize;
   s=img->img;
   c=(unsigned char*)((b=begin_shared_string((img->xsize*2)*
					     img->ysize))->str);
   if (img->xsize)
   while (y--)
   {
      x=img->xsize;
      while (x--)
      {
	 *(c++)=48+!(s->r|s->g|s->b);
	 *(c++)=' ';
	 s++;
      }
      *(c-1)='\n';
   }
   b=end_shared_string(b);

   pop_n_elems(args);
   push_string(add_shared_strings(a,b));
   free_string(a);
   free_string(b);
}

void img_pnm_encode_P2(INT32 args) /* ascii PGM */
{
   char buf[80];
   struct image *img = NULL;
   int y,x;
   rgb_group *s;
   int n;
   struct object *o = NULL;

   if (args<1 || TYPEOF(sp[-args]) != T_OBJECT ||
       !(img=get_storage((o=sp[-args].u.object),image_program)))
      Pike_error("Image.PNM.encode_P2(): Illegal arguments\n");
   if (!img->img)
      Pike_error("Image.PNM.encode_P2(): Given image is empty\n");

   add_ref(o);
   pop_n_elems(args);

   snprintf(buf, sizeof(buf),
            "P2\n%"PRINTPIKEINT"d %"PRINTPIKEINT"d\n255\n",
            img->xsize, img->ysize);
   push_text(buf);
   n=1;

   y=img->ysize;
   s=img->img;
   while (y--)
   {
      x=img->xsize;
      while (x--)
      {
         snprintf(buf, sizeof(buf), "%d%c", (s->r+s->g*2+s->b)/4, x?' ':'\n');
	 push_text(buf);
	 n++;
	 if (n>32) { f_add(n); n=1; }
	 s++;
      }
   }
   f_add(n);
   free_object(o);
}

void img_pnm_encode_P3(INT32 args) /* ascii PPM */
{
   char buf[80];
   struct image *img = NULL;
   int y,x;
   rgb_group *s;
   int n;
   struct object *o = NULL;

   if (args<1 || TYPEOF(sp[-args]) != T_OBJECT ||
       !(img=get_storage((o=sp[-args].u.object),image_program)))
      Pike_error("Image.PNM.encode_P3(): Illegal arguments\n");
   if (!img->img)
      Pike_error("Image.PNM.encode_P3(): Given image is empty\n");

   add_ref(o);
   pop_n_elems(args);

   snprintf(buf, sizeof(buf),
            "P3\n%"PRINTPIKEINT"d %"PRINTPIKEINT"d\n255\n",
            img->xsize, img->ysize);
   push_text(buf);
   n=1;

   y=img->ysize;
   s=img->img;
   while (y--)
   {
      x=img->xsize;
      while (x--)
      {
         snprintf(buf, sizeof(buf), "%d %d %d%c", s->r, s->g, s->b, x?' ':'\n');
	 push_text(buf);
	 n++;
	 if (n>32) { f_add(n); n=1; }
	 s++;
      }
   }
   f_add(n);
   free_object(o);
}

void img_pnm_encode_P4(INT32 args) /* binary PBM */
{
   char buf[80];
   struct pike_string *a,*b;
   struct image *img=NULL;
   unsigned char *c;
   int y,x,bit;
   rgb_group *s;

   if (args<1 || TYPEOF(sp[-args]) != T_OBJECT ||
       !(img=get_storage(sp[-args].u.object,image_program)))
      Pike_error("Image.PNM.encode_P4(): Illegal arguments\n");
   if (!img->img)
      Pike_error("Image.PNM.encode_P4(): Given image is empty\n");

   snprintf(buf, sizeof(buf),
            "P4\n%"PRINTPIKEINT"d %"PRINTPIKEINT"d\n", img->xsize, img->ysize);
   a=make_shared_string(buf);

   y=img->ysize;
   s=img->img;

   c=(unsigned char*)((b=begin_shared_string(((img->xsize+7)>>3)*
					     img->ysize))->str);
   if (img->xsize)
   while (y--)
   {
      x=img->xsize;
      bit=128;
      *c=0;
      while (x--)
      {
	 *c|=bit*!(s->r|s->g|s->b);
	 if (!(bit>>=1)) { *(++c)=0; bit=128; }
	 s++;
      }
      if (bit!=128) ++c;
   }
   b=end_shared_string(b);

   pop_n_elems(args);
   push_string(add_shared_strings(a,b));
   free_string(a);
   free_string(b);
}

void img_pnm_encode_P5(INT32 args) /* binary PGM */
{
   char buf[80];
   struct pike_string *a,*b;
   struct image *img=NULL;
   unsigned char *c;
   int n;
   rgb_group *s;

   if (args<1 || TYPEOF(sp[-args]) != T_OBJECT ||
       !(img=get_storage(sp[-args].u.object,image_program)))
      Pike_error("Image.PNM.encode_P5(): Illegal arguments\n");
   if (!img->img)
      Pike_error("Image.PNM.encode_P5(): Given image is empty\n");

   snprintf(buf, sizeof(buf),
            "P5\n%"PRINTPIKEINT"d %"PRINTPIKEINT"d\n255\n",
            img->xsize, img->ysize);
   a=make_shared_string(buf);

   n=img->xsize*img->ysize;
   s=img->img;
   c=(unsigned char*)((b=begin_shared_string(n))->str);
   while (n--)
   {
      *(c++)=(s->r+s->g*2+s->b)/4;
      s++;
   }
   b=end_shared_string(b);

   pop_n_elems(args);
   push_string(add_shared_strings(a,b));
   free_string(a);
   free_string(b);
}

void img_pnm_encode_P6(INT32 args)
{
   char buf[80];
   struct pike_string *a,*b;
   struct image *img=NULL;

   if (args<1 || TYPEOF(sp[-args]) != T_OBJECT ||
       !(img=get_storage(sp[-args].u.object,image_program)))
      Pike_error("Image.PNM.encode_P6(): Illegal arguments\n");
   if (!img->img)
      Pike_error("Image.PNM.encode_P6(): Given image is empty\n");

   snprintf(buf, sizeof(buf),
            "P6\n%"PRINTPIKEINT"d %"PRINTPIKEINT"d\n255\n",
            img->xsize, img->ysize);
   a=make_shared_string(buf);
   if (sizeof(rgb_group)==3)
      b=make_shared_binary_string((char*)img->img,
				  img->xsize*img->ysize*3);
   else
   {
      unsigned char *c;
      int n=img->xsize*img->ysize;
      rgb_group *s=img->img;
      c=(unsigned char*)((b=begin_shared_string(n*3))->str);
      while (n--)
      {
	 *(c++)=s->r;
	 *(c++)=s->g;
	 *(c++)=s->b;
	 s++;
      }
      b=end_shared_string(b);
   }
   pop_n_elems(args);
   push_string(add_shared_strings(a,b));
   free_string(a);
   free_string(b);
}


void img_pnm_encode_ascii(INT32 args)
{
   struct image *img=NULL;
   rgb_group *s;
   int n;
   void (*func)(INT32);

   if (args<1 || TYPEOF(sp[-args]) != T_OBJECT ||
       !(img=get_storage(sp[-args].u.object,image_program)))
      Pike_error("Image.PNM.encode_ascii(): Illegal arguments\n");
   if (!img->img)
      Pike_error("Image.PNM.encode_ascii(): Given image is empty\n");

   func=img_pnm_encode_P1; /* PBM */
   n=img->xsize*img->ysize;
   s=img->img;
   while (n--)
   {
      if (s->r!=s->g || s->g!=s->b)
      {
	 func=img_pnm_encode_P3;
	 break;
      }
      else if ((s->r!=0 && s->r!=255) ||
	       (s->g!=0 && s->g!=255) ||
	       (s->b!=0 && s->b!=255))
	 func=img_pnm_encode_P2;
      s++;
   }

   (*func)(args);
}

void img_pnm_encode_binary(INT32 args)
{
   struct image *img=NULL;
   rgb_group *s;
   int n;
   void (*func)(INT32);

   if (args<1 || TYPEOF(sp[-args]) != T_OBJECT ||
       !(img=get_storage(sp[-args].u.object,image_program)))
      Pike_error("Image.PNM.encode_binary(): Illegal arguments\n");
   if (!img->img)
      Pike_error("Image.PNM.encode_binary(): Given image is empty\n");

   func=img_pnm_encode_P4; /* PBM */
   n=img->xsize*img->ysize;
   s=img->img;
   while (n--)
   {
      if (s->r!=s->g || s->g!=s->b)
      {
	 func=img_pnm_encode_P6;
	 break;
      }
      else if ((s->r!=0 && s->r!=255) ||
	       (s->g!=0 && s->g!=255) ||
	       (s->b!=0 && s->b!=255))
	 func=img_pnm_encode_P5;
      s++;
   }

   (*func)(args);
}


struct program *image_pnm_module_program=NULL;

void init_image_pnm(void)
{
   ADD_FUNCTION("encode",img_pnm_encode_binary,tFunc(tObj,tStr),0);
   ADD_FUNCTION("encode_binary",img_pnm_encode_binary,tFunc(tObj,tStr),0);
   ADD_FUNCTION("encode_ascii",img_pnm_encode_ascii,tFunc(tObj,tStr),0);

   ADD_FUNCTION("encode_P1",img_pnm_encode_P1,tFunc(tObj,tStr),0);
   ADD_FUNCTION("encode_P2",img_pnm_encode_P2,tFunc(tObj,tStr),0);
   ADD_FUNCTION("encode_P3",img_pnm_encode_P3,tFunc(tObj,tStr),0);

   ADD_FUNCTION("encode_P4",img_pnm_encode_P4,tFunc(tObj,tStr),0);
   ADD_FUNCTION("encode_P5",img_pnm_encode_P5,tFunc(tObj,tStr),0);
   ADD_FUNCTION("encode_P6",img_pnm_encode_P6,tFunc(tObj,tStr),0);

   ADD_FUNCTION("decode",img_pnm_decode,tFunc(tStr,tObj),0);
   ADD_FUNCTION("_decode",img_pnm__decode,tFunc(tStr,tMapping),0);
}

void exit_image_pnm(void)
{
}
