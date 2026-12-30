/* -*- mode: C; c-basic-offset: 3; -*-
|| This file is part of Pike. For copyright information see COPYRIGHT.
|| Pike is distributed under GPL, LGPL and MPL. See the file COPYING
|| for more information.
*/

/*! @module Image
 */

/*! @module GIF
 *!
 *! Encodes and decodes GIF images.
 *!
 *! GIF images have at most 256 colors. The format supports transparency,
 *! but not partly transparent pixels, and animations.
 *!
 *! There are three levels of functions:
 *! @ul
 *!   @item
 *!     @[encode()], @[encode_trans()], @[encode_fs()], @[decode()],
 *!     @[decode_layers()], @[decode_layer()] and @[decode_map()] handle
 *!     complete files.
 *!   @item
 *!     @[header_block()], @[netscape_loop_block()], @[render_block()] and
 *!     @[end_block()] create the parts of a file, e.g. to make an
 *!     animation.
 *!   @item
 *!     The functions that begin with an underscore, @[lzw_encode()] and
 *!     @[lzw_decode()] give access to the details of the format.
 *! @endul
 *!
 *! @seealso
 *!   @[Image], @[Image.Image], @[Image.Colortable]
 */
#include "module.h"
#include "config.h"

#ifdef WITH_GIF

#include <math.h>
#include <ctype.h>

#include "pike_compiler.h"
#include "pike_macros.h"
#include "constants.h"
#include "interpret.h"
#include "pike_threads.h"
#include "pike_error.h"
#include "pike_types.h"

#include "../Image/image.h"
#include "../Image/colortable.h"

#include "builtin_functions.h"
#include "operators.h"
#include "bignum.h"
#include "module_support.h"
#include "buffer.h"

#include "gif_lzw.h"

#endif /* WITH_GIF */

#ifdef WITH_GIF

#define sp Pike_sp

#ifdef DYNAMIC_MODULE
static struct program *image_program = NULL;
static struct program *image_colortable_program = NULL;
static struct program *image_layer_program = NULL;

/* These should really be cached in local, static variables */
#define image_lay ((void(*)(INT32))PIKE_MODULE_IMPORT(Image,image_lay))

#define image_colortable_write_rgb \
 ((void(*)(struct neo_colortable *,unsigned char *))PIKE_MODULE_IMPORT(Image,image_colortable_write_rgb))

#define image_colortable_size \
  ((ptrdiff_t(*)(struct neo_colortable *))PIKE_MODULE_IMPORT(Image,image_colortable_size))

#define image_colortable_index_8bit_image \
  ((int(*)(struct neo_colortable *,rgb_group *,unsigned char *,int,int))PIKE_MODULE_IMPORT(Image,image_colortable_index_8bit_image))

#define image_colortable_internal_floyd_steinberg \
  ((void(*)(struct neo_colortable *))PIKE_MODULE_IMPORT(Image,image_colortable_internal_floyd_steinberg))

#else
extern struct program *image_program;
extern struct program *image_colortable_program;
extern struct program *image_layer_program;

#endif /* DYNAMIC_MODULE */

enum
{
   GIF_ILLEGAL,

   GIF_RENDER,
   GIF_EXTENSION,

   GIF_LOOSE_GCE,
   GIF_NETSCAPE_LOOP,

   GIF_ERROR_PREMATURE_EOD,
   GIF_ERROR_UNKNOWN_DATA,
   GIF_ERROR_TOO_MUCH_DATA
};

#if 0
#include <sys/resource.h>
#define CHRONO(X) chrono(X);

static void chrono(char *x)
{
   struct rusage r;
   static struct rusage rold;
   getrusage(RUSAGE_SELF,&r);
   fprintf(stderr,"%s: %ld.%06ld - %ld.%06ld\n",x,
	   (long)r.ru_utime.tv_sec,(long)r.ru_utime.tv_usec,

	   (long)(((r.ru_utime.tv_usec-rold.ru_utime.tv_usec<0)?-1:0)
		  +r.ru_utime.tv_sec-rold.ru_utime.tv_sec),
	   (long)(((r.ru_utime.tv_usec-rold.ru_utime.tv_usec<0)?1000000:0)
		  + r.ru_utime.tv_usec-rold.ru_utime.tv_usec)
      );

   rold=r;
}
#else
#define CHRONO(X)
#endif

/*! @decl string header_block(int xsize, int ysize, int numcolors)
 *! @decl string header_block(int xsize, int ysize, @
 *!                           Image.Colortable colortable)
 *! @decl string header_block(int xsize, int ysize, @
 *!                           Image.Colortable colortable, @
 *!                           int background_color_index, int gif87a, @
 *!                           int aspectx, int aspecty)
 *! @decl string header_block(int xsize, int ysize, @
 *!                           Image.Colortable colortable, @
 *!                           int background_color_index, int gif87a, @
 *!                           int aspectx, int aspecty, @
 *!                           int r, int g, int b)
 *!
 *! Creates the header that begins a GIF file.
 *!
 *! @param xsize
 *! @param ysize
 *!   Size of the drawing area, usually the same as the size of the first
 *!   image.
 *!
 *! @param numcolors
 *!   The number of colors, at most 256. No global palette is written, so
 *!   all images need a local one.
 *!
 *! @param colortable
 *!   The colors to write as the global palette, at most 256.
 *!
 *! @param background_color_index
 *!   Index in the palette of the background color, which is visible where
 *!   the images don't cover the drawing area or are transparent. Most
 *!   decoders ignore this value.
 *!
 *! @param gif87a
 *!   Write @expr{"GIF87a"@} instead of @expr{"GIF89a"@} if set.
 *!
 *! @param aspectx
 *! @param aspecty
 *!   Aspect ratio of the pixels, from 4:1 to 1:4 in steps of 1/64. No
 *!   aspect ratio is written if either is zero. Most decoders ignore it.
 *!
 *! @param r
 *! @param g
 *! @param b
 *!   Adds this color to the end of the palette, for transparent pixels.
 *!   This is needed if @[render_block()] is used with an alpha channel
 *!   and the global palette. The colortable can then have at most 255
 *!   colors.
 *!
 *! @returns
 *!   The header.
 *!
 *! @throws
 *!   Throws an error if there are too many colors.
 *!
 *! @seealso
 *!   @[render_block()], @[netscape_loop_block()], @[end_block()]
 */

void image_gif_header_block(INT32 args)
{
   int xs,ys,bkgi=0,aspect=0,gif87a=0;
   struct neo_colortable *nct=NULL;
   int globalpalette=0;
   ptrdiff_t numcolors=0;
   int bpp=1;
   char buf[20];
   struct pike_string *ps;
   rgb_group alphacolor={0,0,0};
   int alphaentry=0;

   if (args<3)
      Pike_error("Image.GIF.header_block(): too few arguments\n");
   if (TYPEOF(sp[-args]) != T_INT ||
       TYPEOF(sp[1-args]) != T_INT)
      Pike_error("Image.GIF.header_block(): illegal argument(s) 1..2 (expected int)\n");

   xs=sp[-args].u.integer;
   ys=sp[1-args].u.integer;

   if (TYPEOF(sp[2-args]) == T_INT)
   {
      numcolors=sp[2-args].u.integer;
      if (numcolors<2) numcolors=2;
      globalpalette=0;
   }
   else if (TYPEOF(sp[2-args]) == T_OBJECT &&
	    (nct=get_storage(sp[2-args].u.object,image_colortable_program)))
   {
      numcolors=image_colortable_size(nct);
      globalpalette=1;
   }
   else
      Pike_error("Image.GIF.header_block(): illegal argument 3 (expected int or colortable object)\n");

   if (args>=4) {
      if (TYPEOF(sp[3-args]) != T_INT)
	 Pike_error("Image.GIF.header_block(): illegal argument 4 (expected int)\n");
      else
	 bkgi=sp[3-args].u.integer;
   }
   if (args>=5) {
      if (TYPEOF(sp[4-args]) != T_INT)
	 Pike_error("Image.GIF.header_block(): illegal argument 4 (expected int)\n");
      else
	 gif87a=sp[4-args].u.integer;
   }
   if (args>=7) {
      if (TYPEOF(sp[5-args]) != T_INT ||
	  TYPEOF(sp[6-args]) != T_INT)
	 Pike_error("Image.GIF.header_block(): illegal argument(s) 5..6 (expected int)\n");
      else
	 if (sp[5-args].u.integer &&
	     sp[6-args].u.integer)
	 {
	    aspect=(64*sp[5-args].u.integer)/sp[6-args].u.integer-15;
	    if (aspect>241) aspect=241; else if (aspect<1) aspect=1;
	 }
   }
   if (args>=10)
   {
      if (TYPEOF(sp[7-args]) != T_INT ||
	  TYPEOF(sp[8-args]) != T_INT ||
	  TYPEOF(sp[9-args]) != T_INT)
	 Pike_error("Image.GIF.header_block(): illegal argument 8..10 (expected int)\n");
      alphacolor.r=(unsigned char)(sp[7-args].u.integer);
      alphacolor.g=(unsigned char)(sp[8-args].u.integer);
      alphacolor.b=(unsigned char)(sp[9-args].u.integer);
      alphaentry=1;
   }

   if (numcolors+alphaentry>256)
      Pike_error("Image.GIF.header_block(): too many colors (%ld%s)\n",
            (long)(numcolors + alphaentry),
	    alphaentry?" including alpha channel color":"");

   while ((1<<bpp)<numcolors+alphaentry) bpp++;

   snprintf(buf, sizeof(buf), "GIF8%ca%c%c%c%c%c%c%c",
            gif87a?'7':'9',
            xs&255, (xs>>8)&255, /* width */
            ys&255, (ys>>8)&255, /* height */
            ((globalpalette<<7)
             | ((bpp-1)<<4) /* color resolution = 2^bpp */
             | (0 <<3) /* palette is sorted, most used first */
             | ((bpp)-1)), /* palette size = 2^bpp */
            bkgi,
            aspect);

   push_string(make_shared_binary_string(buf,13));

   if (globalpalette)
   {
      ps=begin_shared_string((1<<bpp)*3);
      image_colortable_write_rgb(nct,(unsigned char *)ps->str);
      memset(ps->str + (numcolors + alphaentry) * 3, 0,
	     ((1 << bpp) - numcolors - alphaentry) * 3);

      if (alphaentry)
      {
	 ps->str[3*numcolors+0]=alphacolor.r;
	 ps->str[3*numcolors+1]=alphacolor.g;
	 ps->str[3*numcolors+2]=alphacolor.b;
      }
      /* note: same as _calculated_ 'alphaidx'
	       in image_gif_render_block */

      push_string(end_shared_string(ps));
      f_add(2);
   }

   add_ref(ps=sp[-1].u.string);

   pop_n_elems(args+1);
   push_string(ps);
}

/*! @decl string end_block()
 *!
 *! Creates the trailer that ends a GIF file.
 *!
 *! @returns
 *!   The trailer, which always is @expr{";"@}.
 *!
 *! @seealso
 *!   @[header_block()], @[render_block()]
 */

void image_gif_end_block(INT32 args)
{
   pop_n_elems(args);
   push_static_text("\x3b");
}

/*! @decl string _gce_block(int transparency, int transparency_index, @
 *!                         int delay, int user_input, int disposal)
 *!
 *! Creates a Graphic Control Extension block, which applies to the image
 *! that follows it. @[render_block()] adds this block when it's needed.
 *!
 *! @param transparency
 *!   Set if the image has a transparent color.
 *!
 *! @param transparency_index
 *!   Index in the palette of the transparent color.
 *!
 *! @param delay
 *!   Time to show the image, in 1/100 seconds (0..65535).
 *!
 *! @param user_input
 *!   Set to wait for user input before the next image is shown. If
 *!   @[delay] isn't zero, that is the longest time to wait. Most decoders
 *!   ignore this.
 *!
 *! @param disposal
 *!   What to do with the image before the next one is shown.
 *!   @int
 *!     @value 0
 *!       Not specified.
 *!     @value 1
 *!       Leave the image in place.
 *!     @value 2
 *!       Clear the area of the image to the background color.
 *!     @value 3
 *!       Restore what was in the area before the image was drawn.
 *!     @value 4..7
 *!       Undefined.
 *!   @endint
 *!
 *! @returns
 *!   The block.
 *!
 *! @seealso
 *!   @[_render_block()], @[render_block()]
 */

static void image_gif__gce_block(INT32 args)
{
   char buf[20];
   if (args<5)
      Pike_error("Image.GIF._gce_block(): too few arguments\n");
   if (TYPEOF(sp[-args]) != T_INT ||
       TYPEOF(sp[1-args]) != T_INT ||
       TYPEOF(sp[2-args]) != T_INT ||
       TYPEOF(sp[3-args]) != T_INT ||
       TYPEOF(sp[4-args]) != T_INT)
      Pike_error("Image.GIF._gce_block(): Illegal argument(s)\n");
   snprintf(buf, sizeof(buf), "%c%c%c%c%c%c%c%c",
            0x21, /* extension intruder */
            0xf9, /* gce extension */
            4, /* block size */
            ((((int) sp[4-args].u.integer & 7)<<2) /* disposal */
             | ((!!(int) sp[3-args].u.integer)<<1) /* user input */
             | (!!(int) sp[-args].u.integer)), /* transparency */
            (int) sp[2-args].u.integer & 255, /* delay, ls8 */
            ((int) sp[2-args].u.integer>>8) & 255, /* delay, ms8 */
            (int) sp[1-args].u.integer & 255, /* transparency index */
            0 /* end block */
            );

   pop_n_elems(args);
   push_string(make_shared_binary_string(buf,8));
}


/*! @decl string _render_block(int x, int y, int xsize, int ysize, int bpp, @
 *!                            string(8bit) indices, @
 *!                            zero|string(8bit) colortable, int interlace)
 *!
 *! Creates an image block from data that already is converted to color
 *! indices.
 *!
 *! @param x
 *! @param y
 *!   Position of the image in the drawing area.
 *!
 *! @param xsize
 *! @param ysize
 *!   Size of the image.
 *!
 *! @param bpp
 *!   Bits per pixel, 1..8. All indices must be less than
 *!   @expr{1<<bpp@}.
 *!
 *! @param indices
 *!   One index in the palette per character, row by row. The length must
 *!   be @expr{xsize*ysize@}.
 *!
 *! @param colortable
 *!   Local palette for this image, as three characters (red, green and
 *!   blue) per color. The length must be @expr{3*(1<<bpp)@}. If zero, the
 *!   global palette is used.
 *!
 *! @param interlace
 *!   Set to @expr{1@} to write the image interlaced. This function reorders
 *!   the rows. Otherwise @expr{0@}.
 *!
 *! @returns
 *!   The block.
 *!
 *! @throws
 *!   Throws an error if @[indices] or @[colortable] has the wrong length.
 *!
 *! @seealso
 *!   @[render_block()], @[_gce_block()], @[header_block()]
 */

static void image_gif__render_block(INT32 args)
{
   int xpos,ypos,xs,ys,bpp,interlace;
   int localpalette=0;
   struct pike_string *ips,*cps=NULL,*ps;
   char buf[20];
   struct gif_lzw lzw;
   int i;
   int numstrings=0;

CHRONO("gif _render_block begun");

   if (args<8)
      Pike_error("Image.GIF._render_block(): Too few arguments\n");

   if (TYPEOF(sp[-args]) != T_INT ||
       TYPEOF(sp[1-args]) != T_INT ||
       TYPEOF(sp[2-args]) != T_INT ||
       TYPEOF(sp[3-args]) != T_INT ||
       TYPEOF(sp[4-args]) != T_INT ||
       TYPEOF(sp[5-args]) != T_STRING ||
       TYPEOF(sp[7-args]) != T_INT)
      Pike_error("Image.GIF._render_block(): Illegal argument(s)\n");

   xpos=sp[-args].u.integer;
   ypos=sp[1-args].u.integer;
   xs=sp[2-args].u.integer;
   ys=sp[3-args].u.integer;
   bpp=sp[4-args].u.integer;
   ips=sp[5-args].u.string;
   interlace=sp[7-args].u.integer;

   if (bpp<1) bpp=1;
   else if (bpp>8) bpp=8;

   if (TYPEOF(sp[6-args]) == T_INT)
   {
      localpalette=0;
   }
   else if (TYPEOF(sp[6-args]) == T_STRING)
   {
      cps=sp[6-args].u.string;
      localpalette=1;
      if (cps->len!=3*(1<<bpp))
	 Pike_error("Image.GIF._render_block(): colortable string has wrong length\n");
   }
   else
      Pike_error("Image.GIF._render_block(): Illegal argument(s)\n");

   if (xs*ys!=ips->len)
      Pike_error("Image.GIF._render_block(): indices string has wrong length\n");

/*** write image rendering header */

   snprintf(buf, sizeof(buf), "%c%c%c%c%c%c%c%c%c%c",
            0x2c, /* render block initiator */
            xpos&255, (xpos>>8)&255, /* left position */
            ypos&255, (ypos>>8)&255, /* top position */
            xs&255, (xs>>8)&255, /* width */
            ys&255, (ys>>8)&255, /* height */
            /* packed field */
            ((localpalette<<7)
             | (interlace<<6)
             | (0 <<5) /* palette is sorted, most used first */
             | ((bpp)-1)) /* palette size = 2^bpp */
            );
   push_string(make_shared_binary_string(buf,10));
   numstrings++;

/*** write local palette if needed */

   if (localpalette)
   {
     ref_push_string(cps);
     numstrings++;
   }
/*** write the image */

   /* write lzw minimum code size */
   if (bpp<2)
      snprintf(buf, sizeof(buf), "%c", 2);
   else
      snprintf(buf, sizeof(buf), "%c", bpp);

   push_string(make_shared_binary_string(buf,1));
   numstrings++;

   image_gif_lzw_init(&lzw, (bpp<2)?2:bpp, 0, 0);
   if (lzw.broken) Pike_error("out of memory\n");

   THREADS_ALLOW();

   if (!interlace)
      image_gif_lzw_add(&lzw,(unsigned char *)ips->str,ips->len);
   else
   {
      int y;
      for (y=0; y<ys; y+=8)
         image_gif_lzw_add(&lzw,((unsigned char *)ips->str)+y*xs,xs);
      for (y=4; y<ys; y+=8)
         image_gif_lzw_add(&lzw,((unsigned char *)ips->str)+y*xs,xs);
      for (y=2; y<ys; y+=4)
         image_gif_lzw_add(&lzw,((unsigned char *)ips->str)+y*xs,xs);
      for (y=1; y<ys; y+=2)
         image_gif_lzw_add(&lzw,((unsigned char *)ips->str)+y*xs,xs);
   }

   image_gif_lzw_finish(&lzw);

   THREADS_DISALLOW();

   if (lzw.broken) Pike_error("out of memory\n");

CHRONO("gif _render_block push of packed data begin");

   for (i=0;;)
      if (lzw.outpos-i==0)
      {
	 push_string(make_shared_binary_string("\0",1));
	 numstrings++;
         break;
      }
      else if (lzw.outpos-i>=255)
      {
	 ps=begin_shared_string(256);
	 *((unsigned char*)(ps->str))=255;
	 memcpy(ps->str+1,lzw.out+i,255);
	 push_string(end_shared_string(ps));
	 numstrings++;
	 if (numstrings>32) /* shrink stack */
	 {
	    f_add(numstrings);
	    numstrings=1;
	 }
	 i+=255;
      }
      else
      {
	 ps=begin_shared_string(lzw.outpos-i+2);
         ps->str[0] = (char)(lzw.outpos-i);
	 memcpy(ps->str+1,lzw.out+i,lzw.outpos-i);
	 ps->str[lzw.outpos-i+1]=0;
	 push_string(end_shared_string(ps));
	 numstrings++;
	 break;
      }

CHRONO("gif _render_block push of packed data end");

   image_gif_lzw_free(&lzw);

/*** done */

   f_add(numstrings);

   add_ref(ps=sp[-1].u.string);

   pop_n_elems(args+1);
   push_string(ps);

CHRONO("gif _render_block end");
}

/*! @decl string render_block(Image.Image img, Image.Colortable colortable, @
 *!                           int|void x, int|void y, int|void localpalette)
 *! @decl string render_block(Image.Image img, Image.Colortable colortable, @
 *!                           int x, int y, int localpalette, @
 *!                           Image.Image alpha)
 *! @decl string render_block(Image.Image img, Image.Colortable colortable, @
 *!                           int x, int y, int localpalette, @
 *!                           Image.Image alpha, int r, int g, int b, @
 *!                           int|void delay, int|void interlace, @
 *!                           int|void user_input, int|void disposal)
 *! @decl string render_block(Image.Image img, Image.Colortable colortable, @
 *!                           int x, int y, int localpalette, @
 *!                           int delay, int|void transp_index, @
 *!                           int|void interlace, int|void user_input, @
 *!                           int|void disposal)
 *!
 *! Creates an image block for a GIF file. A Graphic Control Extension
 *! block is added before it if the image has transparency, or if
 *! @[delay], @[user_input] or @[disposal] is set.
 *!
 *! @param img
 *!   The image.
 *!
 *! @param colortable
 *!   The colors to use. Unless @[localpalette] is set, this must be the
 *!   colortable that was given to @[header_block()].
 *!
 *! @param x
 *! @param y
 *!   Position of the image in the drawing area.
 *!
 *! @param localpalette
 *!   If set, @[colortable] is written as a local palette for this image.
 *!
 *! @param alpha
 *!   Alpha channel. Black pixels are transparent, and all others are
 *!   opaque. A color is added after those in @[colortable] for the
 *!   transparent pixels, so @[colortable] can have at most 255 colors.
 *!   If @[localpalette] isn't set, the color has to be added to the global
 *!   palette with the arguments @expr{r, g, b@} to @[header_block()].
 *!
 *! @param r
 *! @param g
 *! @param b
 *!   Color of the transparent pixels, for decoders that don't support
 *!   transparency. The default is black. This is only used if
 *!   @[localpalette] is set.
 *!
 *! @param delay
 *!   Time to show the image, in 1/100 seconds (0..65535).
 *!
 *! @param transp_index
 *!   Index in @[colortable] of the transparent color, or @expr{-1@} if
 *!   there is none, which is the default.
 *!
 *! @param interlace
 *!   Set to write the image interlaced.
 *!
 *! @param user_input
 *! @param disposal
 *!   See @[_gce_block()].
 *!
 *! @returns
 *!   One or two blocks.
 *!
 *! @throws
 *!   Throws an error if there are too many colors, or if @[alpha] has
 *!   another size than @[img].
 *!
 *! @example
 *!   // An animation of a square that moves to the right.
 *!   Image.Colortable colors =
 *!     Image.Colortable(({ Image.Color.white, Image.Color.red }));
 *!   string gif = Image.GIF.header_block(100, 20, colors) +
 *!     Image.GIF.netscape_loop_block(0);
 *!   for (int x = 0; x <= 80; x += 10) {
 *!     Image.Image frame = Image.Image(100, 20, 255, 255, 255);
 *!     frame->box(x, 0, x+19, 19, 255, 0, 0);
 *!     gif += Image.GIF.render_block(frame, colors, 0, 0, 0, 10);
 *!   }
 *!   gif += Image.GIF.end_block();
 *!
 *! @seealso
 *!   @[encode()], @[header_block()], @[netscape_loop_block()],
 *!   @[end_block()]
 */

void image_gif_render_block(INT32 args)
{
   struct image *img=NULL,*alpha=NULL;
   struct neo_colortable *nct=NULL;
   ptrdiff_t numcolors;
   int localpalette,xpos,ypos;
   ptrdiff_t alphaidx=-1;
   rgb_group alphacolor;
   int alphaentry=0;
   int transparency;
   int n=0;
   int delay=0;
   int user_input=0;
   int disposal=0;
   int numstrings=0;
   int interlace=0;
   int bpp;
   struct pike_string *ps;

CHRONO("gif render_block begin");

   alphacolor.r=alphacolor.g=alphacolor.b=0;

   if (args<2)
      Pike_error("Image.GIF.render_block(): Too few arguments\n");
   if (TYPEOF(sp[-args]) != T_OBJECT ||
       !(img=get_storage(sp[-args].u.object,image_program)))
      Pike_error("Image.GIF.render_block(): Illegal argument 1 (expected image object)\n");
   else if (!img->img)
      Pike_error("Image.GIF.render_block(): given image has no image\n");
   if (TYPEOF(sp[1-args]) != T_OBJECT ||
       !(nct=get_storage(sp[1-args].u.object,image_colortable_program)))
      Pike_error("Image.GIF.render_block(): Illegal argument 2 (expected colortable object)\n");

   if (args>=4)
   {
      if (TYPEOF(sp[2-args]) != T_INT)
	 Pike_error("Image:GIF.render_block(): Illegal argument 3 (expected int)\n");
      if (TYPEOF(sp[3-args]) != T_INT)
	 Pike_error("Image:GIF.render_block(): Illegal argument 4 (expected int)\n");
      xpos=sp[2-args].u.integer;
      ypos=sp[3-args].u.integer;
   }
   else xpos=ypos=0;

   numcolors=image_colortable_size(nct);
   if (numcolors==0)
      Pike_error("Image.GIF.render_block(): no colors in colortable\n");
   else if (numcolors>256)
      Pike_error("Image.GIF.render_block(): too many colors in given colortable: "
	    "%ld (256 is max)\n",
            (long)numcolors);

   if (args>=5)
   {
      if (TYPEOF(sp[4-args]) != T_INT)
	 Pike_error("Image:GIF.render_block(): Illegal argument 5 (expected int)\n");
      localpalette=sp[4-args].u.integer;
   }
   else localpalette=0;
   if (args>=6)
   {
      if (TYPEOF(sp[5-args]) == T_OBJECT &&
	  (alpha=get_storage(sp[5-args].u.object,image_program)))
      {
	 if (!alpha->img)
	    Pike_error("Image.GIF.render_block(): given alpha channel has no image\n");
	 else if (alpha->xsize != img->xsize ||
		  alpha->ysize != img->ysize)
	    Pike_error("Image.GIF.render_block(): given alpha channel differ in size from given image\n");
         /* note: same as transparent color index
                  in image_gif_header_block */
         alphaidx=numcolors;
         alphaentry=1;
         if (numcolors>255)
            Pike_error("Image.GIF.render_block(): too many colors in colortable (255 is max, need one for transparency)\n");
         n=9;

	 if (args>=9)
	 {
	    if (TYPEOF(sp[6-args]) != T_INT ||
		TYPEOF(sp[7-args]) != T_INT ||
		TYPEOF(sp[8-args]) != T_INT)
	       Pike_error("Image.GIF.render_block(): illegal argument 7..9 (expected int)\n");
	    alphacolor.r=(unsigned char)(sp[6-args].u.integer);
	    alphacolor.g=(unsigned char)(sp[7-args].u.integer);
	    alphacolor.b=(unsigned char)(sp[8-args].u.integer);
	 }
      }
      else if (TYPEOF(sp[5-args]) == T_INT)
      {
	 n=5;
      }
      else
	 Pike_error("Image:GIF.render_block(): Illegal argument 6 (expected int or image object)\n");
      if (alphaidx!=-1) transparency=1; else transparency=0;

      if (args>n) /* interlace and gce arguments */
      {
	 if (args>n) {
	    if (TYPEOF(sp[n-args]) != T_INT)
	       Pike_error("Image:GIF.render_block(): Illegal argument %d (expected int)\n",n+1);
	    else
	       delay=sp[n-args].u.integer;
	 }
	 n++;
	 if (!alpha)
	 {
	    if (args>n) {
	       if (TYPEOF(sp[n-args]) != T_INT)
	          Pike_error("Image:GIF.render_block(): Illegal argument %d (expected int)\n",n+1);
	       else
	       {
	          alphaidx=sp[n-args].u.integer;
	          alpha=0;
	          alphaentry=0;
	          if (alphaidx!=-1)
		  {
		     transparency=1;
		     if (numcolors<=alphaidx || alphaidx<0)
			Pike_error("Image.GIF.render_block(): illegal index to transparent color\n");
		  }
	          n=6;
	       }
	    }
	    n++;
	 }
	 if (args>n) {
	    if (TYPEOF(sp[n-args]) != T_INT)
	       Pike_error("Image:GIF.render_block(): Illegal argument %d (expected int)\n",n+1);
	    else
	       interlace=!!sp[n-args].u.integer;
	 }
	 n++;
	 if (args>n) {
	    if (TYPEOF(sp[n-args]) != T_INT)
	       Pike_error("Image:GIF.render_block(): Illegal argument %d (expected int)\n",n+1);
	    else
	       user_input=!!sp[n-args].u.integer;
	 }
	 n++;
	 if (args>n) {
	    if (TYPEOF(sp[n-args]) != T_INT)
	       Pike_error("Image:GIF.render_block(): Illegal argument %d (expected int)\n",n+1);
	    else
	       disposal=sp[n-args].u.integer&7;
	 }
      }
   }
   else
      transparency=0;

   bpp=1;
   while ((1<<bpp)<numcolors+alphaentry) bpp++;

/*** write GCE if needed */

   if (transparency || delay || user_input || disposal)
      /* write gce control block */
   {
      push_int(transparency);
      if (alphaidx!=-1)
	push_int64(alphaidx);
      else
	push_int(0);
      push_int(delay);
      push_int(user_input);
      push_int(disposal);
      image_gif__gce_block(5);
      numstrings++;
   }

   ps=begin_shared_string(img->xsize*img->ysize);
CHRONO("render_block index begin");
   image_colortable_index_8bit_image(nct,img->img,(unsigned char *)ps->str,
				     img->xsize*img->ysize,img->xsize);
CHRONO("render_block index end");

   if (alpha)
   {
      rgb_group *a=alpha->img;
      int n2=img->xsize*img->ysize;
      unsigned char *d=(unsigned char *)ps->str;
      while (n2--)
      {
	 if (!(a->r||a->g||a->b))
            *d = (unsigned char)alphaidx;
	 d++;
	 a++;
      }
   }

   ps=end_shared_string(ps);

   push_int(xpos);
   push_int(ypos);
   push_int(img->xsize);
   push_int(img->ysize);
   push_int(bpp);
   push_string(ps);
   if (localpalette)
   {
CHRONO("gif render_block write local colortable begin");
      ps=begin_shared_string((1<<bpp)*3);
      image_colortable_write_rgb(nct,(unsigned char *)ps->str);
      memset(ps->str+(numcolors+alphaentry)*3,0,
             ((1<<bpp)-numcolors-alphaentry)*3);
      if (alphaentry)
      {
	 ps->str[3*alphaidx+0]=alphacolor.r;
	 ps->str[3*alphaidx+1]=alphacolor.g;
	 ps->str[3*alphaidx+2]=alphacolor.b;
      }
      push_string(end_shared_string(ps));
CHRONO("gif render_block write local colortable end");
   }
   else
      push_int(0);
   push_int(interlace);

CHRONO("gif render_block _render_block begin");
   image_gif__render_block(8);
CHRONO("gif render_block _render_block end");

   numstrings++;

/*** done */

   f_add(numstrings);

   add_ref(ps=sp[-1].u.string);

   pop_n_elems(args+1);
   push_string(ps);

CHRONO("gif render_block end");
}

/*! @decl string encode(Image.Image img)
 *! @decl string encode(Image.Image img, int colors)
 *! @decl string encode(Image.Image img, Image.Colortable colortable)
 *! @decl string encode_fs(Image.Image img)
 *! @decl string encode_fs(Image.Image img, int colors)
 *! @decl string encode_fs(Image.Image img, Image.Colortable colortable)
 *!
 *! Creates a complete GIF file. @[encode_fs()] uses Floyd-Steinberg
 *! dithering.
 *!
 *! @param img
 *!   The image to encode.
 *!
 *! @param colors
 *!   The largest number of colors to use, 2..256. A colortable is created
 *!   from the image. The default is 256.
 *!
 *! @param colortable
 *!   The colors to use, at most 256. If a dithering method is set in it,
 *!   that is used by @[encode()].
 *!
 *! @returns
 *!   The GIF file.
 *!
 *! @example
 *!   Stdio.write_file("image.gif", Image.GIF.encode(img));
 *!
 *! @note
 *!   Both functions also take the arguments of @[encode_trans()].
 *!
 *! @seealso
 *!   @[encode_trans()], @[decode()], @[render_block()]
 */

/*! @decl string encode_trans(Image.Image img, Image.Image alpha)
 *! @decl string encode_trans(Image.Image img, int tr_r, int tr_g, int tr_b)
 *! @decl string encode_trans(Image.Image img, int colors, @
 *!                           Image.Image alpha)
 *! @decl string encode_trans(Image.Image img, int colors, @
 *!                           int tr_r, int tr_g, int tr_b)
 *! @decl string encode_trans(Image.Image img, int colors, @
 *!                           Image.Image alpha, int a_r, int a_g, int a_b)
 *! @decl string encode_trans(Image.Image img, Image.Colortable colortable, @
 *!                           Image.Image alpha)
 *! @decl string encode_trans(Image.Image img, Image.Colortable colortable, @
 *!                           int tr_r, int tr_g, int tr_b)
 *! @decl string encode_trans(Image.Image img, Image.Colortable colortable, @
 *!                           Image.Image alpha, int a_r, int a_g, int a_b)
 *! @decl string encode_trans(Image.Image img, Image.Colortable colortable, @
 *!                           int transp_index)
 *!
 *! Creates a complete GIF file with transparency.
 *!
 *! @param img
 *!   The image to encode.
 *!
 *! @param colors
 *! @param colortable
 *!   The number of colors or the colors to use, as for @[encode()]. With
 *!   @[alpha], there can be at most 255 colors, since one more is needed
 *!   for the transparent pixels.
 *!
 *! @param alpha
 *!   Alpha channel. Black pixels are transparent, and all others are
 *!   opaque. An alpha channel with shades of grey can be dithered first,
 *!   see the example.
 *!
 *! @param tr_r
 *! @param tr_g
 *! @param tr_b
 *!   Make all pixels with this color transparent. If the color isn't
 *!   in the colortable, the closest one is used.
 *!
 *! @param a_r
 *! @param a_g
 *! @param a_b
 *!   Color of the transparent pixels, for decoders that don't support
 *!   transparency. The default is black.
 *!
 *! @param transp_index
 *!   Index in @[colortable] of the transparent color.
 *!
 *! @returns
 *!   The GIF file.
 *!
 *! @throws
 *!   Throws an error if there are too many colors, or if @[alpha] has
 *!   another size than @[img].
 *!
 *! @example
 *!   Image.Colortable bw =
 *!     Image.Colortable(({ Image.Color.black, Image.Color.white }));
 *!   bw->floyd_steinberg();
 *!   string gif = Image.GIF.encode_trans(img, bw->map(alpha));
 *!
 *! @note
 *!   @expr{encode_trans(img, colortable, alpha, r, g, b)@} gives the same
 *!   result as
 *!   @code
 *!   Image.GIF.header_block(img->xsize(), img->ysize(), colortable,
 *!                          sizeof(colortable), 0, 0, 0, r, g, b) +
 *!   Image.GIF.render_block(img, colortable, 0, 0, 0, alpha, r, g, b) +
 *!   Image.GIF.end_block()
 *!   @endcode
 *!
 *! @seealso
 *!   @[encode()], @[decode_layer()], @[render_block()]
 */

/* The dithering of a colortable, to be restored when encode_fs() is done. */
struct saved_dither
{
   struct object *o;
   struct neo_colortable *nct;
   struct neo_colortable dither; /* only dither_type and du are used */
};

static void restore_dither(struct saved_dither *d)
{
   d->nct->dither_type=d->dither.dither_type;
   d->nct->du=d->dither.du;
   free_object(d->o);
}

void _image_gif_encode(INT32 args,int fs)
{
   struct image *img=NULL;
   struct object *imgobj=NULL;

   struct object *nctobj=NULL;
   struct neo_colortable *nct=NULL;

   struct object *alphaobj=NULL;
   struct image *alpha=NULL;

   rgbl_group ac={0,0,0};
   int alphaentry=0;
   int trans=0;
   ptrdiff_t tridx=0;

   int n=0;
   int arg=2;

   struct saved_dither saved;
   ONERROR uwp;

   if (args<1)
      Pike_error("Image.GIF.encode(): Too few arguments\n");

   if (TYPEOF(sp[-args]) != T_OBJECT ||
       !(img=get_storage(imgobj=sp[-args].u.object,
					image_program)))
      Pike_error("Image.GIF.encode(): Illegal argument 1 (expected image object)\n");
   add_ref(imgobj);


   if (args>=2) {
      if (TYPEOF(sp[1-args]) == T_INT)
      {
	 if (args!=4)
	 {
	    n=sp[1-args].u.integer;
	    if (n>256) n=256;
	    if (n<2) n=2;

	    ref_push_object(imgobj);
	    push_int(n);
	    nctobj=clone_object(image_colortable_program,2);
	    nct=get_storage(nctobj,image_colortable_program);
            if (!nct) {
               free_object(imgobj);
               free_object(nctobj);
	       Pike_error("Image.GIF.encode(): Internal error; colortable isn't colortable\n");
            }
	    arg=2;
	 }
	 else arg=1;
      }
      else if (TYPEOF(sp[1-args]) != T_OBJECT) {
         free_object(imgobj);
	 Pike_error("Image.GIF.encode(): Illegal argument 2 (expected image or colortable object or int)\n");
      } else if ((nct=get_storage(nctobj=sp[1-args].u.object,image_colortable_program)))
      {
	add_ref(nctobj);
      }
      else
      {
	 nctobj=NULL;
	 arg=1;
      }
   }
   /* check transparency arguments */
   if (args-arg>0) {
      if (TYPEOF(sp[arg-args]) == T_OBJECT &&
	  (alpha=get_storage(alphaobj=sp[arg-args].u.object,image_program)))
      {
	add_ref(alphaobj);
	 if (args-arg>1) {
	    if (args-arg<4 ||
		TYPEOF(sp[1+arg-args]) != T_INT ||
		TYPEOF(sp[2+arg-args]) != T_INT ||
                TYPEOF(sp[3+arg-args]) != T_INT) {
               free_object(imgobj);
               if (nctobj) free_object(nctobj);
	       Pike_error("Image.GIF.encode: Illegal arguments %d..%d (expected int)\n",arg+2,arg+4);
            } else
	    {
	       ac.r=sp[1+arg-args].u.integer;
	       ac.g=sp[2+arg-args].u.integer;
	       ac.b=sp[3+arg-args].u.integer;
	       alphaentry=1;
	    }
	 }
	 trans=1;
	 if (!nct) tridx=255;
	 else tridx=image_colortable_size(nct);
      }
      else if (args-arg<3 ||
	       TYPEOF(sp[arg-args]) != T_INT ||
	       TYPEOF(sp[1+arg-args]) != T_INT ||
	       TYPEOF(sp[2+arg-args]) != T_INT)
      {
	 if (arg==2 &&
	     TYPEOF(sp[arg-args]) == T_INT)
	    tridx=sp[arg-args].u.integer;
         else {
            free_object(imgobj);
            if (nctobj) free_object(nctobj);
	    Pike_error("Image.GIF.encode(): Illegal argument %d or %d..%d\n",
		  arg+1,arg+1,arg+3);
         }
	 trans=1;
      }
      else
      {
	 rgb_group tr;
	 unsigned char trd;

	 /* make a colortable if we don't have one */
	 if (!nct)
	 {
            add_ref(imgobj);
	    push_object(imgobj);
	    push_int(256);
	    nctobj=clone_object(image_colortable_program,2);
	    nct=get_storage(nctobj,image_colortable_program);
            if (!nct) {
               free_object(imgobj);
               free_object(nctobj);
	       Pike_error("Image.GIF.encode(): Internal error; colortable isn't colortable\n");
            }
	 }

	 tr.r=(unsigned char)sp[arg-args].u.integer;
	 tr.g=(unsigned char)sp[1+arg-args].u.integer;
	 tr.b=(unsigned char)sp[2+arg-args].u.integer;

	 image_colortable_index_8bit_image(nct,&tr,&trd,1,1);

	 tridx=trd;
	 trans=2;
      }
   }
   /* make a colortable if we don't have one */
   if (!nct)
   {
      ref_push_object(imgobj);
      if (alpha) push_int(255); else push_int(256);
      nctobj=clone_object(image_colortable_program,2);
      nct=get_storage(nctobj,image_colortable_program);
      if (!nct) {
         free_object(imgobj);
         free_object(nctobj);
	 Pike_error("Image.GIF.encode(): Internal error; colortable isn't colortable\n");
      }
   }

   if (fs)
   {
      add_ref(saved.o=nctobj);
      saved.nct=nct;
      saved.dither.dither_type=nct->dither_type;
      saved.dither.du=nct->du;
      SET_ONERROR(uwp, restore_dither, &saved);
      image_colortable_internal_floyd_steinberg(nct);
   }

   pop_n_elems(args);

   /* build header */

   push_int(img->xsize);
   push_int(img->ysize);
   ref_push_object(nctobj);
   if (!trans)
      image_gif_header_block(3);
   else if (trans==1)
   {
      push_int64(tridx);
      push_int(0);
      push_int(0);
      push_int(0);
      push_int(ac.r);
      push_int(ac.g);
      push_int(ac.b);
      image_gif_header_block(10);
   }
   else
   {
      push_int64(tridx);
      image_gif_header_block(4);
   }

   /* build renderblock */

   push_object(imgobj);
   push_object(nctobj);
   push_int(0);
   push_int(0);
   push_int(0);
   if (!trans)
      image_gif_render_block(5);
   else
      if (alpha)
      {
	 push_object(alphaobj);
	 push_int(ac.r);
	 push_int(ac.g);
	 push_int(ac.b);
	 image_gif_render_block(9);
      }
      else
      {
	 push_int(0);
	 push_int64(tridx);
	 image_gif_render_block(7);
      }

   if (fs) CALL_AND_UNSET_ONERROR(uwp);

   /* build trailer */

   image_gif_end_block(0);

   /* add them and return */

   f_add(3);
}

void image_gif_encode(INT32 args)
{
   _image_gif_encode(args,0);
}

void image_gif_encode_fs(INT32 args)
{
   _image_gif_encode(args,1);
}

/*! @decl string netscape_loop_block(int|void number_of_loops)
 *!
 *! Creates an application extension block that makes decoders repeat an
 *! animation. It should be placed directly after the header.
 *!
 *! @param number_of_loops
 *!   The number of times to repeat the animation, 0..65535. 0 means
 *!   forever. The default is 65535.
 *!
 *! @returns
 *!   The block.
 *!
 *! @seealso
 *!   @[header_block()], @[render_block()]
 */

void image_gif_netscape_loop_block(INT32 args)
{
   unsigned short loops=0;
   char buf[30];
   if (args) {
      if (TYPEOF(sp[-args]) != T_INT)
	 Pike_error("Image.GIF.netscape_loop_block: illegal argument (exected int)\n");
      else
	/* Should check range here, but that wouldn't be strictly compatible. */
	loops= (unsigned short) sp[-args].u.integer;
   } else
      loops=65535;
   pop_n_elems(args);

   snprintf(buf, sizeof(buf), "%c%c%cNETSCAPE2.0%c%c%c%c%c",
            33, 255, 11, 3, 1, loops&255, (loops>>8)&255, 0);

   push_string(make_shared_binary_string(buf,19));
}

/** decoding *****************************************/

/*! @decl array __decode(string(8bit) data)
 *!
 *! Splits a GIF file into its parts, without decoding the images.
 *!
 *! @returns
 *!   @array
 *!     @elem int 0..1
 *!       Width and height of the drawing area.
 *!     @elem int 2
 *!       Suggested number of colors.
 *!     @elem zero|string 3
 *!       The global palette, as three characters (red, green and blue) per
 *!       color, or zero if there is none.
 *!     @elem array(int) 4
 *!       @array
 *!         @elem int 0..1
 *!           Aspect ratio of the pixels (x and y), or zeroes if it isn't
 *!           set.
 *!         @elem int 2
 *!           Index of the background color.
 *!       @endarray
 *!     @elem array 5..
 *!       The blocks in the file. The first element of each block tells what
 *!       kind it is. See below.
 *!   @endarray
 *!
 *!   An image:
 *!   @array
 *!     @elem int 0
 *!       @[RENDER]
 *!     @elem int 1..2
 *!       Position (x and y) in the drawing area.
 *!     @elem int 3..4
 *!       Width and height.
 *!     @elem int 5
 *!       Set if the image is interlaced.
 *!     @elem zero|string 6
 *!       The local palette, or zero if there is none.
 *!     @elem int 7
 *!       The initial code size of the LZW data.
 *!     @elem string 8
 *!       The LZW data.
 *!   @endarray
 *!
 *!   An extension:
 *!   @array
 *!     @elem int 0
 *!       @[EXTENSION]
 *!     @elem int 1
 *!       The kind of extension, e.g. @expr{0xf9@} for a Graphic Control
 *!       Extension.
 *!     @elem string 2
 *!       The data. The sub-blocks in the file are joined.
 *!   @endarray
 *!
 *!   If something is wrong in the file, the last block is an error:
 *!   @array
 *!     @elem int 0
 *!       @[ERROR_PREMATURE_EOD], @[ERROR_TOO_MUCH_DATA] or
 *!       @[ERROR_UNKNOWN_DATA]
 *!     @elem string 1
 *!       The rest of the file. Not present for @[ERROR_PREMATURE_EOD].
 *!   @endarray
 *!
 *! @throws
 *!   Throws an error if the header is missing or incomplete.
 *!
 *! @seealso
 *!   @[_decode()]
 */

/* These return the number of values pushed, 0 if the block is truncated. */

static int _decode_get_extension(unsigned char **s,
                                     size_t *len)
{
   int ext;

   if (*len<3) { (*s)+=*len; (*len)=0; return 0; }

   ext=(*s)[1];

   (*len)-=2;
   (*s)+=2;

   push_int(GIF_EXTENSION);

   push_int(ext);

   if (*len && **s) {
      struct string_builder data;
      ONERROR uwp;
      size_t sz;

      init_string_builder_alloc(&data, **s, 0);
      SET_ONERROR(uwp, free_string_builder, &data);

      while (*len && (sz=**s))
      {
	 if ((*len)-1<sz) sz=(*len)-1;

	 string_builder_binary_strcat0(&data, (*s)+1, sz);

	 (*len)-=(sz+1);
	 (*s)+=(sz+1);
      }

      push_string(finish_string_builder(&data));
      UNSET_ONERROR(uwp);
   } else {
      push_empty_string();
   }

   if (*len) { (*len)-=1; (*s)+=1; }

   f_aggregate(3);
   return 1;
}

static int _decode_get_render(unsigned char **s,
                                  size_t *len)
{
   int bpp;

/* byte ...
   0  0x2c (render block init)
   1  xpos, low 8 bits
   2  xpos, high 8 bits
   3  ypos, low 8 bits
   4  ypos, high 8 bits
   5  xsize, low 8 bits
   6  xsize, high 8 bits
   7  ysize, low 8 bits
   8  ysize, high 8 bits
   9  packed field
      7 (128)  local palette
      6 (64)   interlace
      5 (32)   sorted palette (ignored)
      4 (16)   unused
      3 (8)    unused
      2..0 (7) bits per pixel - 1 (ie, palette size)
   10+ ...local palette...
   y-1  lzw minimum code
   y+0  size
   y+1+ size bytes of packed lzw codes
   ..repeat from y+0
   z    0 (end)
*/

   if (*len<11 ||
       (((*s)[9]&128) && *len<11+((size_t)6<<((*s)[9]&7))))
   {
      (*s)+=*len;
      *len=0;
      return 0;
   }

   push_int( GIF_RENDER );
   push_int( (*s)[1]+((*s)[2]<<8) );
   push_int( (*s)[3]+((*s)[4]<<8) );
   push_int( (*s)[5]+((*s)[6]<<8) );
   push_int( (*s)[7]+((*s)[8]<<8) );
   bpp=((*s)[9]&7)+1;
   push_int( !!((*s)[9]&64) );

   if ( ((*s)[9]&128) ) {
      push_string(make_shared_binary_string((char *)(*s)+10,3<<bpp));
      (*s)+=10+(3<<bpp);
      (*len)-=10+(3<<bpp);
   } else {
      push_int(0);
      (*s)+=10;
      (*len)-=10;
   }

   push_int(**s); (*s)++; (*len)--;

   if (*len && **s) {
      struct string_builder data;
      ONERROR uwp;
      size_t sz;

      init_string_builder_alloc(&data, **s, 0);
      SET_ONERROR(uwp, free_string_builder, &data);

      while (*len && (sz=**s))
      {
	 if ((*len)-1<sz) sz=(*len)-1;

	 string_builder_binary_strcat0(&data, (*s)+1, sz);

	 (*len)-=(sz+1);
	 (*s)+=(sz+1);
      }

      push_string(finish_string_builder(&data));
      UNSET_ONERROR(uwp);
   } else {
      push_empty_string();
   }

   if (*len) { (*len)-=1; (*s)+=1; }

   f_aggregate(9);
   return 1;
}

static void image_gif___decode(INT32 args)
{
   int xsize,ysize,globalpalette,colorres,bpp,bkgi,aspect;
   unsigned char *s;
   size_t len;
   struct pike_string *str;
   int n;
   ONERROR uwp;

   if (args!=1
       || TYPEOF(sp[-args]) != T_STRING)
      Pike_error("Image.GIF.__decode: illegal or illegal number of arguments\n");

   add_ref(str=sp[-args].u.string);
   s=(unsigned char *)str->str;
   len = str->len;
   pop_n_elems(args);
   SET_ONERROR(uwp,do_free_string,str);

/* byte ... is
   0  'G'
   1  'I'
   2  'F'
   3  '8' (ignored)
   4  '9' / '7' (ignored)
   5  'a' (ignored)
   6  xsize, low 8 bits
   7  xsize, high 8 bits
   8  ysize, low 8 bits
   9  ysize, high 8 bits
   10 bitfield :
      7 (128)    global palette flag
      6..4 (112) color resolution (= 2<<x)
      3 (8)      palette is sorted (ignored)
      2..0 (7)   palette size (= 2<<x)
   11 background color index
   12 aspect     (64*aspx/aspy-15)
   +numcolors*3 bytes of palette

   blocks
 */

   if (len<13 ||
       s[0]!='G' ||
       s[1]!='I' ||
       s[2]!='F')
      Pike_error("Image.GIF.__decode: not a GIF (no GIF header found)\n");

   xsize=s[6]+(s[7]<<8);
   ysize=s[8]+(s[9]<<8);

   globalpalette=s[10]&128;
   colorres=((s[10]>>4)&7)+1;
   bpp=(s[10]&7)+1;
   bkgi=s[11];
   aspect=s[12];

   s+=13; len-=13;
   if (globalpalette && len<(unsigned long)(3<<bpp))
      Pike_error("Image.GIF.__decode: premature EOD (in global palette)\n");

   push_int(xsize);
   push_int(ysize);
   push_int(1<<colorres);

   if (globalpalette)
   {
      push_string(make_shared_binary_string((char *)s,3<<bpp));
      s+=3<<bpp;
      len-=3<<bpp;
   }
   else
      push_int(0);

   if (aspect)
   {
      int aspx=aspect+15;
      int aspy=64;
      int prim[]={2,3,5,7};
      int i;
      for (i=0; i<4; i++)
	 while (!(aspx%prim[i]) && !(aspy%prim[i]))
	    aspx/=prim[i],aspy/=prim[i];
      push_int(aspx); /* aspectx */
      push_int(aspy); /* aspecty */
   }
   else
   {
      push_int(0); /* aspectx */
      push_int(0); /* aspecty */
   }
   push_int(bkgi); /* background */
   f_aggregate(3);

   n=5; /* end aggregate size */

   /* blocks */

   for (;;)
   {
      if (!len)
      {
	 push_int(GIF_ERROR_PREMATURE_EOD);
	 f_aggregate(1);
	 s+=len;
	 len=0;
	 n++;
	 break;
      }
      if (*s==0x3b && len==1) break;
      switch (*s)
      {
         case 0x21: n+=_decode_get_extension(&s, &len); continue;
         case 0x2c: n+=_decode_get_render(&s, &len); continue;
	 case 0x3b:
	    push_int(GIF_ERROR_TOO_MUCH_DATA);
	    push_string(make_shared_binary_string((char *)s+1,len-1));
	    f_aggregate(2);
	    s+=len;
	    len=0;
	    n++;
	    break;
	 default:
	    push_int(GIF_ERROR_UNKNOWN_DATA);
	    push_string(make_shared_binary_string((char *)s,len));
	    f_aggregate(2);
	    s+=len;
	    len=0;
	    n++;
	    break;
      }
      break; /* there is nothing more after an error */
   }

   /* all done */

   f_aggregate(n);
   UNSET_ONERROR(uwp);
   free_string(str);
}

/*! @decl array _decode(string(8bit) data)
 *! @decl array _decode(array __decoded)
 *!
 *! Splits a GIF file into its parts and decodes the images.
 *!
 *! @param data
 *!   A GIF file.
 *!
 *! @param __decoded
 *!   The result of @[__decode()].
 *!
 *! @returns
 *!   @array
 *!     @elem int 0..1
 *!       Width and height of the drawing area.
 *!     @elem zero|Image.Colortable 2
 *!       The global palette, or zero if there is none.
 *!     @elem array(int) 3
 *!       @array
 *!         @elem int 0..1
 *!           Aspect ratio of the pixels (x and y), or zeroes if it isn't
 *!           set.
 *!         @elem int 2
 *!           Index of the background color.
 *!       @endarray
 *!     @elem array 4..
 *!       The blocks in the file. Extensions and errors are the same as from
 *!       @[__decode()], except that Graphic Control Extensions are included
 *!       in the image that follows them. Images are described below.
 *!   @endarray
 *!
 *!   An image:
 *!   @array
 *!     @elem int 0
 *!       @[RENDER]
 *!     @elem int 1..2
 *!       Position (x and y) in the drawing area.
 *!     @elem Image.Image 3
 *!       The image.
 *!     @elem zero|Image.Image 4
 *!       The alpha channel, or zero if the image isn't transparent.
 *!     @elem zero|Image.Colortable 5
 *!       The palette used by the image. This is the same object as the
 *!       global palette if there is no local one.
 *!     @elem int 6
 *!       Set if the image is interlaced.
 *!     @elem int 7
 *!       Index of the transparent color. Only valid if there is an alpha
 *!       channel.
 *!     @elem int 8
 *!       Time to show the image, in 1/100 seconds.
 *!     @elem int 9
 *!       Set if the decoder should wait for user input.
 *!     @elem int 10
 *!       Disposal method. See @[_gce_block()].
 *!   @endarray
 *!
 *! @throws
 *!   Throws an error if the header is missing or incomplete, or if the LZW
 *!   code size of an image is invalid. Other errors in the LZW data are
 *!   ignored, and the pixels that can't be decoded are black.
 *!
 *! @example
 *!   // Draw all images, as decode() does.
 *!   array parts = Image.GIF._decode(data);
 *!   Image.Image res = Image.Image(parts[0], parts[1]);
 *!   foreach (parts[4..], array block)
 *!     if (block[0] == Image.GIF.RENDER) {
 *!       [int x, int y, Image.Image img, Image.Image alpha] = block[1..4];
 *!       if (alpha)
 *!         res->paste_mask(img, alpha, x, y);
 *!       else
 *!         res->paste(img, x, y);
 *!     }
 *!
 *! @seealso
 *!   @[decode()], @[decode_layers()], @[_encode()]
 */

static void _gif_decode_lzw(unsigned char *s,
			    size_t len,
			    int obits,
			    struct object *ncto,
			    rgb_group *dest,
			    rgb_group *alpha,
			    size_t dlen,
			    int tidx)
{
   struct neo_colortable *nct;

   rgb_group white={255,255,255},black={0,0,0};

   int bit=0,bits=obits+1;
   unsigned short n,last,maxcode=(1<<bits);
   unsigned short clearcode=(1<<(bits-1));
   unsigned short endcode=clearcode+1;
   int m=endcode;
   unsigned int q;
   unsigned int mask=(unsigned short)((1<<bits)-1);
   struct lzwc *c;
   struct lzwc *last_last_seq = NULL;

#ifdef GIF_DEBUG
   int debug=0;

fprintf(stderr,"_gif_decode_lzw(%lx,%lu,%d,%lx,%lx,%lx,%lu,%d)\n",
	s,len,obits,ncto,dest,alpha,dlen,tidx);
#endif

   nct=get_storage(ncto,image_colortable_program);
   if (!nct || nct->type!=NCT_FLAT) return; /* uh? */

   if (!dlen || obits<1 || obits>11) return;

   q=0;

   last=clearcode;

#define MAX_GIF_CODE 4096

   if (maxcode > MAX_GIF_CODE) return;

   c=xalloc(sizeof(struct lzwc)*MAX_GIF_CODE);

   for (n=0; n<clearcode; n++)
      c[n].prev=0xffff,c[n].len=1,c[n].c=n;
   c[clearcode].len=0;
   c[endcode].len=0;
   last_last_seq = c+clearcode;

   for (;;)
   {
      while (bit<bits && len)
         q|=((*s)<<bit),bit+=8,s++,len--;
      if (bit<bits) break; /* no more data */

      /* get next code */

      n=q&mask;
      q>>=bits;
      bit-=bits;

#ifdef GIF_DEBUG
      if (debug) fprintf(stderr,"code=%d 0x%02x bits=%d\n",n,n,bits);
#endif

      if (n==m && last!=n && last!=clearcode)
      {
	// Copy the last color from the previous sequence
	 c[n].prev=last;
	 c[n].c=last_last_seq->c;
	 c[n].len=c[last].len+1;
      }
      else if (n>=m)
      {
#ifdef GIF_DEBUG
	 fprintf(stderr,"cancel; illegal code, %d>=%d at %lx\n",n,m,s);
#endif
	 break; /* illegal code */
      }
      if (!c[n].len) {
	 if (n==clearcode)
	 {
	    bits=obits+1;
	    mask=(1<<bits)-1;
	    m=endcode;
	    last=clearcode;
	    maxcode=1<<bits;
	    last_last_seq = c+clearcode;
	 }
	 else
	 {
	    /* endcode */
#ifdef GIF_DEBUG
	    fprintf(stderr,"endcode at %lx\n",s);
#endif
	    break;
	 }
      } else {
	 struct lzwc *myc;
	 rgb_group *d,*da=NULL;
         size_t skip;
	 unsigned short lc;
	 myc=c+n;

         /* Ignore the pixels that are outside the image. */
         skip=myc->len>dlen? myc->len-dlen:0;
         d=(dest+=myc->len-skip);
         if (alpha) da=(alpha+=myc->len-skip);
         dlen-=myc->len-skip;

         for (;;)
         {
            lc=myc->c;
            if (skip) skip--;
            else
            {
               d--;
               if (lc<nct->u.flat.numentries)
                  *d=nct->u.flat.entries[lc].color;
               if (alpha) {
                  if (tidx==lc)
                     *(--da)=black;
                  else
                     *(--da)=white;
               }
            }
            if (myc->prev==0xffff) break;
            myc=c+myc->prev;
         }

         if (!dlen) break;

	 last_last_seq = myc;  // Keep for use in next iteration

         /* When all codes are used, the table is kept as it is until the
          * next clear code. */
         if (m<MAX_GIF_CODE)
         {
            if (last!=clearcode)
            {
               c[m].prev=last;
               c[m].len=c[last].len+1;
               c[m].c=lc;
            }
            m++;
            if (m==maxcode && bits<12)
            {
               bits++;
               mask=(1<<bits)-1;
               maxcode<<=1;
            }
         }
         last=n;
      }
   }
#ifdef GIF_DEBUG
   fprintf(stderr,"end. bit=%d\n",bit);
#endif

   free(c);
}

static void gif_deinterlace(rgb_group *s,
			    unsigned long xsize,
			    unsigned long ysize)
{
   rgb_group *tmp;
   unsigned long y,n;

   tmp=malloc(xsize*ysize*sizeof(rgb_group));
   if (!tmp) return;

   memcpy(tmp,s,xsize*ysize*sizeof(rgb_group));

   n=0;
   for (y=0; y<ysize; y+=8)
      memcpy(s+y*xsize,tmp+n++*xsize,xsize*sizeof(rgb_group));
   for (y=4; y<ysize; y+=8)
      memcpy(s+y*xsize,tmp+n++*xsize,xsize*sizeof(rgb_group));
   for (y=2; y<ysize; y+=4)
      memcpy(s+y*xsize,tmp+n++*xsize,xsize*sizeof(rgb_group));
   for (y=1; y<ysize; y+=2)
      memcpy(s+y*xsize,tmp+n++*xsize,xsize*sizeof(rgb_group));

   free(tmp);
}

void image_gif__decode(INT32 args)
{
   struct array *a,*b=NULL;
   int n,i;
   struct object *o,*o2,*cto,*lcto;
   int transparency_index=0,transparency=0,
      disposal=0,user_input=0,delay=0,interlace;
   unsigned char *s=NULL;
   struct image *img,*aimg=NULL;

   if (!args)
      Pike_error("Image.GIF._decode: too few argument\n");

   if (TYPEOF(sp[-args]) == T_ARRAY)
      pop_n_elems(args-1);
   else
      image_gif___decode(args);

   if (TYPEOF(sp[-1]) != T_ARRAY)
      Pike_error("Image.GIF._decode: internal error: "
	    "illegal result from __decode\n");

   a=sp[-1].u.array;
   if (a->size<5)
      Pike_error("Image.GIF._decode: given (__decode'd) array "
	    "is too small\n");

   push_svalue(a->item+0); /* xsize */
   push_svalue(a->item+1); /* ysize */

   if (TYPEOF(a->item[3]) == T_STRING)
   {
      push_svalue(a->item+3);
      push_object(cto=clone_object(image_colortable_program,1));
   }
   else
   {
      push_int(0);
      cto=0;
   }

   push_svalue(a->item+4); /* misc array */

   n=4;

   i=5;
   for (; i<a->size; i++)
      if (TYPEOF(a->item[i]) != T_ARRAY ||
	  (b=a->item[i].u.array)->size<1 ||
	  TYPEOF(b->item[0]) != T_INT)
	 Pike_error("Image.GIF._decode: given (__decode'd) "
	       "array has illegal contents (position %d)\n",i);
      else
	 switch (b->item[0].u.integer)
	 {
	    case GIF_RENDER:
	       if (b->size!=9)
		  Pike_error("Image.GIF._decode: given (__decode'd) "
			"array has illegal contents "
			"(illegal size of block array in position %d)\n",i);
	       if (TYPEOF(b->item[0]) != T_INT ||
		   TYPEOF(b->item[1]) != T_INT ||
		   TYPEOF(b->item[2]) != T_INT ||
		   TYPEOF(b->item[3]) != T_INT ||
		   TYPEOF(b->item[4]) != T_INT ||
		   TYPEOF(b->item[5]) != T_INT ||
		   TYPEOF(b->item[7]) != T_INT ||
		   TYPEOF(b->item[8]) != T_STRING)
		  Pike_error("Image.GIF._decode: given (__decode'd) "
			"array has illegal contents "
			"(illegal type(s) in block array in position %d)\n",i);

               /* The code size doesn't matter if there are no pixels. */
               if ((b->item[7].u.integer > 12 || b->item[7].u.integer < 1) &&
                   b->item[3].u.integer && b->item[4].u.integer)
                  Pike_error("Image.GIF._decode: given (__decode'd) "
                             "array has illegal contents "
                             "(illegal bit count in block array in position %d)\n",
                             i);

	       push_int(GIF_RENDER);

	       push_svalue(b->item+1);
	       push_svalue(b->item+2);

	       interlace=b->item[5].u.integer;

	       if (TYPEOF(b->item[6]) == T_STRING)
	       {
		  push_svalue(b->item+6);
		  lcto=clone_object(image_colortable_program,1);
                  push_object(lcto);
	       }
	       else
	       {
		  lcto=cto;
		  if (lcto) {
                      ref_push_object(lcto);
                  } else {
                      push_int(0);
                  }
	       }

	       push_int(b->item[3].u.integer);
	       push_int(b->item[4].u.integer);
	       o=clone_object(image_program,2);
	       img=get_storage(o,image_program);
	       push_object(o);

               /* Swap colortable and image program */
               stack_swap();

	       if (transparency)
	       {
		  push_int(b->item[3].u.integer);
		  push_int(b->item[4].u.integer);
		  o2=clone_object(image_program,2);
		  aimg=get_storage(o2,image_program);
		  push_object(o2);
		  if (lcto)
		     _gif_decode_lzw((unsigned char *)
				     b->item[8].u.string->str, /* lzw string */
				     b->item[8].u.string->len, /* lzw len */
				     b->item[7].u.integer,     /* lzw bits */
				     lcto, /* colortable */
				     img->img,
				     aimg->img,
				     img->xsize*img->ysize,
				     transparency_index);
	       }
	       else
	       {
                  aimg=NULL;
                  push_int(0);
                  if (lcto)
		     _gif_decode_lzw((unsigned char *)
				     b->item[8].u.string->str, /* lzw string */
				     b->item[8].u.string->len, /* lzw len */
				     b->item[7].u.integer,     /* lzw bits */
				     lcto, /* colortable */
				     img->img,
				     NULL,
				     img->xsize*img->ysize,
				     0);
	       }

               /* Swap colortable and image program */
               stack_swap();

	       if (interlace)
	       {
		  gif_deinterlace(img->img,img->xsize,img->ysize);
		  if (aimg)
		     gif_deinterlace(aimg->img,aimg->xsize,aimg->ysize);
	       }

	       push_int(interlace);
	       push_int(transparency_index);
	       push_int(delay);
	       push_int(user_input);
	       push_int(disposal);

	       f_aggregate(11);
	       n++;

	       transparency=disposal=user_input=delay=0;
	       break;
	    case GIF_EXTENSION:
	       if (b->size!=3)
		  Pike_error("Image.GIF._decode: given (__decode'd) "
			"array has illegal contents "
			"(illegal size of block array in position %d)\n",i);
	       if (TYPEOF(b->item[2]) != T_STRING)
		  Pike_error("Image.GIF._decode: given (__decode'd) "
			"array has illegal contents "
			"(no data string of block array in position %d)\n",i);
	       switch (b->item[1].u.integer)
	       {
		  case 0xf9: /* GCE (Graphic Control Extension). */
		     if (b->item[2].u.string->len>=4) {
		        s=(unsigned char *)b->item[2].u.string->str;
			transparency=s[0]&1;
			user_input=!!(s[0]&2);
			disposal=(s[0]>>2)&7;
			delay=s[1]+(s[2]<<8);
			transparency_index=s[3];
		     }
		     break;
	          case 0x01: /* Plain Text Extension. */
	          case 0xfe: /* Comment Extension. */
	          case 0xff: /* Application Extension. */
		  default: /* unknown */
		     push_svalue(a->item+i);
		     n++;
		     break;
	       }
	       break;
	    case GIF_ERROR_PREMATURE_EOD:
	    case GIF_ERROR_UNKNOWN_DATA:
	    case GIF_ERROR_TOO_MUCH_DATA:
	       push_svalue(a->item+i);
	       i=a->size;
	       n++;
	       break;
	    default:
	       Pike_error("Image.GIF._decode: given (__decode'd) "
		     "array has illegal contents (illegal type of "
		     "block in position %d)\n",i);
	 }

   f_aggregate(n);
   stack_swap();
   pop_stack();
}

/*! @decl Image.Image decode(string(8bit) data)
 *! @decl Image.Image decode(array decoded)
 *!
 *! Decodes a GIF file to a single image, without transparency.
 *!
 *! All images in the file are drawn in order on a black background. The
 *! disposal methods are ignored, so the result for an animation can differ
 *! from what other programs show.
 *!
 *! @param data
 *!   A GIF file.
 *!
 *! @param decoded
 *!   The result of @[_decode()] or @[__decode()].
 *!
 *! @returns
 *!   The image, with the size of the drawing area.
 *!
 *! @throws
 *!   Throws an error if the data is invalid.
 *!
 *! @seealso
 *!   @[decode_layers()], @[decode_map()], @[encode()]
 */

void image_gif_decode(INT32 args)
{
   struct array *a,*b;
   struct image *alpha;
   struct object *o;
   int n;

   if (!args)
      Pike_error("Image.GIF._decode: too few argument\n");

   if (TYPEOF(sp[-args]) == T_ARRAY)
   {
      pop_n_elems(args-1);
      if (sp[-args].u.array->size<4)
	 Pike_error("Image.GIF.decode: illegal argument\n");
      if (TYPEOF(sp[-args].u.array->item[3]) != T_ARRAY)
	 image_gif__decode(1);
   }
   else
      image_gif__decode(args);

   if (TYPEOF(sp[-1]) != T_ARRAY)
      Pike_error("Image.GIF.decode: internal error: "
	    "illegal result from _decode\n");

   a=sp[-1].u.array;
   if (a->size<4)
      Pike_error("Image.GIF.decode: given (_decode'd) array "
	    "is too small\n");

   push_svalue(a->item+0);
   push_svalue(a->item+1);
   o=clone_object(image_program,2);

   for (n=4; n<a->size; n++)
      if (TYPEOF(a->item[n]) == T_ARRAY
	  && (b=a->item[n].u.array)->size==11
	  && TYPEOF(b->item[0]) == T_INT
	  && b->item[0].u.integer==GIF_RENDER
          && TYPEOF(b->item[3]) == T_OBJECT
	  && get_storage(b->item[3].u.object, image_program) )
      {
	 if (TYPEOF(b->item[4]) == T_OBJECT)
	    alpha=get_storage(b->item[4].u.object,
                              image_program);
	 else
	    alpha=NULL;

	 if (alpha)
	 {
	    push_svalue(b->item+3);
	    push_svalue(b->item+4);
	    push_svalue(b->item+1);
	    push_svalue(b->item+2);
	    apply(o,"paste_mask",4);
	    pop_stack();
	 }
	 else
	 {
	    push_svalue(b->item+3);
	    push_svalue(b->item+1);
	    push_svalue(b->item+2);
	    apply(o,"paste",3);
	    pop_stack();
	 }
      }

   push_object(o);
   stack_swap();
   pop_stack();
}

/*! @decl array(Image.Layer) decode_layers(string(8bit) data)
 *! @decl array(Image.Layer) decode_layers(array decoded)
 *! @decl Image.Layer decode_layer(string(8bit) data)
 *! @decl Image.Layer decode_layer(array decoded)
 *!
 *! Decodes a GIF file to layers. @[decode_layers()] returns one layer for
 *! each image in the file, and @[decode_layer()] combines them into one.
 *!
 *! @param data
 *!   A GIF file.
 *!
 *! @param decoded
 *!   The result of @[_decode()] or @[__decode()].
 *!
 *! @throws
 *!   Throws an error if the data is invalid.
 *!
 *! @note
 *!   The layers have the size of the images, with their position as
 *!   offset. The layer from @[decode_layer()] covers all of the images,
 *!   which can be less than the drawing area. Delays and disposal methods
 *!   aren't included. Use @[_decode()] to get them.
 *!
 *! @seealso
 *!   @[decode()], @[decode_map()], @[_decode()]
 */

void image_gif_decode_layers(INT32 args)
{
   struct array *a,*b;
   struct image *alpha;
   int n;
   int numlayers=0;

   if (!args)
      Pike_error("Image.GIF.decode_layers: too few argument\n");

   if (TYPEOF(sp[-args]) == T_ARRAY)
   {
      pop_n_elems(args-1);
      if (sp[-args].u.array->size<4)
	 Pike_error("Image.GIF.decode: illegal argument\n");
      if (TYPEOF(sp[-args].u.array->item[3]) != T_ARRAY)
	 image_gif__decode(1);
   }
   else
      image_gif__decode(args);

   if (TYPEOF(sp[-1]) != T_ARRAY)
      Pike_error("Image.GIF.decode: internal error: "
	    "illegal result from _decode\n");

   a=sp[-1].u.array;
   if (a->size<4)
      Pike_error("Image.GIF.decode: given (_decode'd) array "
	    "is too small\n");

   for (n=4; n<a->size; n++)
      if (TYPEOF(a->item[n]) == T_ARRAY
	  && (b=a->item[n].u.array)->size==11
	  && TYPEOF(b->item[0]) == T_INT
	  && b->item[0].u.integer==GIF_RENDER
          && TYPEOF(b->item[3]) == T_OBJECT
	  && get_storage(b->item[3].u.object, image_program) )
      {
	 if (TYPEOF(b->item[4]) == T_OBJECT)
	    alpha=get_storage(b->item[4].u.object,
                              image_program);
	 else
	    alpha=NULL;

	 if (alpha)
	 {
	    push_static_text("image");
	    push_svalue(b->item+3);
	    push_static_text("alpha");
	    push_svalue(b->item+4);
	    push_static_text("xoffset");
	    push_svalue(b->item+1);
	    push_static_text("yoffset");
	    push_svalue(b->item+2);
	    f_aggregate_mapping(8);
	    push_object(clone_object(image_layer_program,1));
	    numlayers++;
	 }
	 else
	 {
	    push_static_text("image");
	    push_svalue(b->item+3);
	    push_static_text("xoffset");
	    push_svalue(b->item+1);
	    push_static_text("yoffset");
	    push_svalue(b->item+2);
	    f_aggregate_mapping(6);
	    push_object(clone_object(image_layer_program,1));
	    numlayers++;
	 }
      }

   f_aggregate(numlayers);
   stack_swap();
   pop_stack();
}

void image_gif_decode_layer(INT32 args)
{
   image_gif_decode_layers(args);
   image_lay(1);
}

/*! @decl mapping(string:mixed) decode_map(string(8bit) data)
 *! @decl mapping(string:mixed) decode_map(array decoded)
 *!
 *! Decodes a GIF file to a mapping. This corresponds to the function
 *! @expr{_decode()@} in the modules for other image formats.
 *!
 *! @param data
 *!   A GIF file.
 *!
 *! @param decoded
 *!   The result of @[_decode()] or @[__decode()].
 *!
 *! @returns
 *!   @mapping
 *!     @member Image.Image "image"
 *!       The image.
 *!     @member Image.Image "alpha"
 *!       The alpha channel.
 *!     @member int "xsize"
 *!     @member int "ysize"
 *!       Size of @expr{"image"@}. As for @[decode_layer()], this can be
 *!       less than the size of the drawing area.
 *!     @member string "type"
 *!       The MIME type, @expr{"image/gif"@}.
 *!   @endmapping
 *!
 *! @throws
 *!   Throws an error if the data is invalid.
 *!
 *! @seealso
 *!   @[decode()], @[decode_layer()]
 */

void image_gif_decode_map(INT32 args)
{
   image_gif_decode_layer(args);

   push_static_text("image");
   push_static_text("alpha");
   push_static_text("xsize");
   push_static_text("ysize");
   f_aggregate(4);
#define stack_swap_behind() do { struct svalue _=sp[-2]; sp[-2]=sp[-3]; sp[-3]=_; } while(0)
   stack_dup();
   stack_swap_behind();
   f_rows(2);
   f_call_function(1);
   f_mkmapping(2);
   ref_push_string(literal_type_string);
   push_static_text("image/gif");
   f_aggregate_mapping(2);
   f_add(2);
}

/*! @decl string _encode(array data)
 *! @decl string _encode_render(array block, int localpalette)
 *! @decl string _encode_extension(array block)
 *!
 *! Encodes the result of @[_decode()]. @[_encode()] creates a complete GIF
 *! file, while @[_encode_render()] and @[_encode_extension()] encode a
 *! single @[RENDER] or @[EXTENSION] block.
 *!
 *! @param data
 *!   An array as returned from @[_decode()]. Encoding stops at the first
 *!   error block.
 *!
 *! @param block
 *!   One of the blocks in the array.
 *!
 *! @param localpalette
 *!   Set to write the palette of the image as a local palette. @[_encode()]
 *!   does this for the images that don't use the global palette.
 *!
 *! @throws
 *!   Throws an error if the array has the wrong contents.
 *!
 *! @note
 *!   The result shows the same images, but it isn't always identical to the
 *!   original file. The data can be compressed in another way, and pixels
 *!   can get another index if there are several similar colors in the
 *!   palette. Extensions are divided into sub-blocks of the largest
 *!   possible size, except for the header of application and plain text
 *!   extensions.
 *!
 *! @seealso
 *!   @[_decode()], @[render_block()]
 */

void image_gif__encode_render(INT32 args)
{
   struct array *a;
   int localp;
   int i;

   if (args<2 ||
       TYPEOF(sp[-args]) != T_ARRAY ||
       TYPEOF(sp[1-args]) != T_INT)
      Pike_error("Image.GIF._encode_render: Illegal argument(s) (expected array, int)\n");

   localp=sp[1-args].u.integer;
   a=sp[-args].u.array; /* The arguments are kept on the stack until done. */

   if (a->size<11)
      Pike_error("Image.GIF._encode_render: Illegal size of array\n");

   for (i=1; i<11; i++)
      if ((i<3 || i>5) && TYPEOF(a->item[i]) != T_INT)
         Pike_error("Image.GIF._encode_render: Illegal type in index %d (expected int)\n",i);

   if (TYPEOF(a->item[4]) == T_OBJECT)
   {
      /* The transparent color is already in the colortable, so
       * render_block() can't be used, since it adds one. */
      struct image *img=NULL,*alpha;
      struct neo_colortable *nct=NULL;
      struct pike_string *ps;
      unsigned char palette[256*3];
      ptrdiff_t numcolors,n;
      INT_TYPE tidx=a->item[7].u.integer;
      int bpp=1,other=0,best=-1;
      rgb_group *m;
      unsigned char *d;

      if (TYPEOF(a->item[3]) != T_OBJECT ||
          !(img=get_storage(a->item[3].u.object,image_program)) ||
          !img->img)
         Pike_error("Image.GIF._encode_render: Illegal image\n");
      if (!(alpha=get_storage(a->item[4].u.object,image_program)) ||
          !alpha->img)
         Pike_error("Image.GIF._encode_render: Illegal alpha channel\n");
      if (alpha->xsize!=img->xsize || alpha->ysize!=img->ysize)
         Pike_error("Image.GIF._encode_render: Image and alpha channel differ in size\n");
      if (TYPEOF(a->item[5]) != T_OBJECT ||
          !(nct=get_storage(a->item[5].u.object,image_colortable_program)))
         Pike_error("Image.GIF._encode_render: Illegal colortable\n");

      numcolors=image_colortable_size(nct);
      if (numcolors<1 || numcolors>256)
         Pike_error("Image.GIF._encode_render: Illegal number of colors in colortable\n");
      if (tidx<0 || tidx>=numcolors)
         Pike_error("Image.GIF._encode_render: Illegal index to transparent color\n");

      while ((1<<bpp)<numcolors) bpp++;
      memset(palette,0,sizeof(palette));
      image_colortable_write_rgb(nct,palette);

      /* Find the closest color to use for opaque pixels that have
       * the same color as the transparent ones. */
      for (i=0; i<numcolors; i++)
      {
         int dr=palette[i*3]-palette[tidx*3];
         int dg=palette[i*3+1]-palette[tidx*3+1];
         int db=palette[i*3+2]-palette[tidx*3+2];
         int dist=dr*dr+dg*dg+db*db;
         if (i!=tidx && (best<0 || dist<best)) best=dist,other=i;
      }

      push_int(1);
      push_int(tidx);
      push_svalue(a->item+8); /* delay */
      push_svalue(a->item+9); /* user_input */
      push_svalue(a->item+10); /* disposal */
      image_gif__gce_block(5);

      push_svalue(a->item+1); /* x */
      push_svalue(a->item+2); /* y */
      push_int(img->xsize);
      push_int(img->ysize);
      push_int(bpp);

      n=(ptrdiff_t)img->xsize*img->ysize;
      ps=begin_shared_string(n);
      image_colortable_index_8bit_image(nct,img->img,(unsigned char *)ps->str,
                                        n,img->xsize);
      for (d=(unsigned char *)ps->str,m=alpha->img; n--; d++,m++)
         if (!(m->r||m->g||m->b))
            *d=(unsigned char)tidx;
         else if (*d==tidx)
            *d=(unsigned char)other;
      push_string(end_shared_string(ps));

      if (localp)
         push_string(make_shared_binary_string((char *)palette,3<<bpp));
      else
         push_int(0);
      push_int(!!a->item[6].u.integer); /* interlace */
      image_gif__render_block(8);
      f_add(2);
   }
   else
   {
      push_svalue(a->item+3); /* img */
      push_svalue(a->item+5); /* colortable */
      push_svalue(a->item+1); /* x */
      push_svalue(a->item+2); /* y */
      push_int(localp);
      push_svalue(a->item+8); /* delay */
      push_int(-1); /* no transparency */
      push_svalue(a->item+6); /* interlace */
      push_svalue(a->item+9); /* user_input */
      push_svalue(a->item+10); /* disposal */
      image_gif_render_block(10);
   }

   stack_pop_n_elems_keep_top(args);
}

void image_gif__encode_extension(INT32 args)
{
   struct array *a;
   struct pike_string *s;
   struct byte_buffer buf;
   ptrdiff_t pos=0,first=255;
   int ext;

   if (args<1 ||
       TYPEOF(sp[-args]) != T_ARRAY)
      Pike_error("Image.GIF._encode_extension: Illegal argument(s) (expected array)\n");

   a=sp[-args].u.array;

   if (a->size<3)
      Pike_error("Image.GIF._encode_extension: Illegal size of array\n");
   if (TYPEOF(a->item[1]) != T_INT ||
       TYPEOF(a->item[2]) != T_STRING ||
       a->item[2].u.string->size_shift)
      Pike_error("Image.GIF._encode_extension: Illegal type in indices 1 or 2\n");

   ext=a->item[1].u.integer&255;
   s=a->item[2].u.string;

   /* The headers of these extensions have to be in a block of their own. */
   if (ext==0xff) first=11; /* application */
   else if (ext==0x01) first=12; /* plain text */

   buffer_init(&buf);
   buffer_add_char(&buf,0x21);
   buffer_add_char(&buf,ext);
   while (pos<s->len)
   {
      ptrdiff_t n=s->len-pos,max=pos? 255:first;
      if (n>max) n=max;
      buffer_add_char(&buf,(char)n);
      buffer_memcpy(&buf,s->str+pos,n);
      pos+=n;
   }
   buffer_add_char(&buf,0);

   pop_n_elems(args);
   push_string(buffer_finish_pike_string(&buf));
}

void image_gif__encode(INT32 args)
{
   struct array *a,*b;
   INT32 pos;
   int n;

   if (args<1 ||
       TYPEOF(sp[-args]) != T_ARRAY)
      Pike_error("Image.GIF._encode: Illegal argument (expected array)\n");

   a=sp[-args].u.array; /* The arguments are kept on the stack until done. */
   pos=0;
   n=0;

   if (a->size<4)
      Pike_error("Image.GIF._encode: Given array too small\n");

   push_svalue(a->item+0); /* xsize */
   push_svalue(a->item+1); /* ysize */
   push_svalue(a->item+2); /* colortable or void */

   if (TYPEOF(a->item[3]) != T_ARRAY
      || a->item[3].u.array->size<3)
   {
      Pike_error("Image.GIF._encode: Illegal type on array index 3 (expected array)\n");
   }

   push_svalue(a->item[3].u.array->item+2); /* bkgi */
   push_int(0); /* GIF87a-flag */
   push_svalue(a->item[3].u.array->item+0); /* aspectx */
   push_svalue(a->item[3].u.array->item+1); /* aspecty */

   image_gif_header_block(7); n++;

   pos=4;

   while (pos<a->size)
   {
      if (TYPEOF(a->item[pos]) != T_ARRAY)
      {
	 Pike_error("Image.GIF._encode: Illegal type on array index %d (expected array)\n",pos);
      }
      b=a->item[pos].u.array;

      if (b->size<1
	  || TYPEOF(b->item[0]) != T_INT)
      {
	 Pike_error("Image.GIF._encode: Illegal array on array index %d\n",pos);
      }

      if (b->item[0].u.integer==GIF_RENDER)
      {
         if (b->size<11)
         {
            Pike_error("Image.GIF._encode: Illegal array on array index %d\n",pos);
         }
	 push_svalue(a->item+pos);
         push_int(!is_equal(b->item+5,a->item+2)); /* local palette */
	 image_gif__encode_render(2);
	 n++;
      }
      else if (b->item[0].u.integer==GIF_EXTENSION)
      {
	 push_svalue(a->item+pos);
	 image_gif__encode_extension(1);
	 n++;
      }
      else break; /* unknown, bail! */
      pos++;
   }

   image_gif_end_block(0); n++;


   f_add(n); /* add the strings */
   stack_pop_n_elems_keep_top(args);
}

/** lzw stuff ***************************************************/

/*! @decl string(8bit) lzw_encode(string(8bit) data, @
 *!                               int|void earlychange, @
 *!                               int|void reversebits)
 *! @decl string(8bit) lzw_decode(string(8bit) data, @
 *!                               int|void earlychange, @
 *!                               int|void reversebits)
 *!
 *! Compresses and uncompresses data with the LZW algorithm, using an
 *! initial code size of 8 bits and codes of at most 12 bits.
 *!
 *! @param earlychange
 *!   Set to increase the code size one code earlier. This is used in TIFF
 *!   and normally in PDF, but not in GIF.
 *!
 *! @param reversebits
 *!   Set to store the codes with the most significant bit first. This is
 *!   used in TIFF and PDF, but not in GIF.
 *!
 *! @note
 *!   Both flags must be the same when the data is uncompressed as when it
 *!   was compressed. @[lzw_decode()] doesn't throw an error for invalid
 *!   data, but returns what could be uncompressed.
 */

static void image_gif_lzw_encode(INT32 args)
{
   struct gif_lzw lzw;

   if (!args || TYPEOF(sp[-args]) != T_STRING)
      Pike_error("Image.GIF.lzw_encode(): illegal argument\n");

   image_gif_lzw_init(&lzw, 8,
                      args>=2 && !UNSAFE_IS_ZERO(sp+1-args),
                      args>=3 && !UNSAFE_IS_ZERO(sp+2-args));
   if (lzw.broken) Pike_error("out of memory\n");

   image_gif_lzw_add(&lzw,
		     (unsigned char *)sp[-args].u.string->str,
		     sp[-args].u.string->len);

   image_gif_lzw_finish(&lzw);

   if (lzw.broken) Pike_error("out of memory\n");

   pop_n_elems(args);
   push_string(make_shared_binary_string((char*)lzw.out,lzw.outpos));

   image_gif_lzw_free(&lzw);
}

static void image_gif_lzw_decode(INT32 args)
{
   unsigned char *s,*dest0,*dest;
   int earlychange=0;
   ptrdiff_t len;
   signed long n;
   signed long clearcode,endcode,last,q,bit,m;
   ptrdiff_t dlen,dlen0;
   unsigned int mask;
   struct lzwc *c;
   struct lzwc *last_last_seq = NULL;
   signed long bits,obits=8;
   signed long maxcode;
   int reversebits=0;

   if (!args || TYPEOF(sp[-args]) != T_STRING)
      Pike_error("Image.GIF.lzw_decode(): illegal argument\n");

   s=(unsigned char*)sp[-args].u.string->str;
   len = (ptrdiff_t)sp[-args].u.string->len;

   if (args>=2 && !UNSAFE_IS_ZERO(sp+1-args))
      earlychange=1;
   if (args>=3 && !UNSAFE_IS_ZERO(sp+2-args))
      reversebits=1;

   if (len<1)
   {
      pop_n_elems(args);
      push_empty_string();
      return;
   }

   clearcode=(1<<obits);
   endcode=clearcode+1;
   bits=obits+1;
   mask=(unsigned short)((1<<bits)-1);
   m=endcode;
   maxcode=(1<<bits);

   last=clearcode;

   c=xalloc(sizeof(struct lzwc)*MAX_GIF_CODE);

   dest0=malloc(dlen0=len*4);
   if (!dest0)
   {
      free(c);
      Pike_error("Image.GIF.lzw_decode: out of memory\n");
   }
   dest=dest0; dlen=dlen0;

   for (n=0; n<clearcode; n++) {
      c[n].prev=0xffff;
      c[n].len=1;
      c[n].c = (unsigned short)n;
   }
   c[clearcode].len=0;
   c[endcode].len=0;

   last_last_seq = c+clearcode;

   if (len>1)
   {
      if (reversebits) q=s[1]|(s[0]<<8);
      else q=s[0]|(s[1]<<8);
      bit=16;
      s+=2; len-=2;
   }
   else
   {
      q=s[0];
      bit=8;
      s+=1; len-=1;
   }

   while (bit>=bits)
   {
      /* get next code */

#ifdef GIF_DEBUG
      fprintf(stderr,"q=0x%04x bit=%2d bits=%2d ... ",q,bit,bits);
#endif

      if (reversebits)
	 n=(q>>(bit-bits))&mask;
      else
      {
	 n=q&mask;
	 q>>=bits;
      }
      bit-=bits;

#ifdef GIF_DEBUG
      fprintf(stderr,"code=%3d 0x%02x bits=%d bit=%2d *s=0x%02x len=%d\n",n,n,bits,bit,*s,len);
#endif

      if (n==m && last!=clearcode)
      {
         c[n].prev = (unsigned short)last;
	 c[n].c=last_last_seq->c;
	 c[n].len=c[last].len+1;
      }
      else if (n>=m)
      {
#ifdef GIF_DEBUG
	 fprintf(stderr,"cancel; illegal code, %d>=%d at %lx\n",n,m,s);
#endif
	 break; /* illegal code */
      }
      if (!c[n].len)
	 if (n==clearcode)
	 {
	    bits=obits+1;
	    mask=(1<<bits)-1;
	    m=endcode;
	    last=clearcode;
	    maxcode=1<<bits;
	 }
	 else
	 {
	    /* endcode */
#ifdef GIF_DEBUG
	    fprintf(stderr,"endcode at %lx\n",s);
#endif
	    break;
	 }
      else
      {
	 struct lzwc *myc;
	 unsigned char *d;
	 unsigned short lc;
	 myc=c+n;

	 if (myc->len>dlen)
	 {
	    ptrdiff_t p;
	    p = (dest - dest0);

#ifdef GIF_DEBUG
	    fprintf(stderr,"increase at dlen left=%lu p=%ld dlen0=%d\n",dlen,p,dlen0);
#endif
	    dest=realloc(dest0,dlen0*2);
	    if (!dest)
	    {
	       dest=dest0+p;
	       break; /* out of memory */
	    }
	    dest0=dest;
	    dest=dest0+p;
	    dlen+=dlen0;
	    dlen0+=dlen0;

#ifdef GIF_DEBUG
	    fprintf(stderr,"increase at dlen left=%lu p=%ld dlen0=%d\n",dlen,dest-dest0,dlen0);
#endif
	 }

	 d=(dest+=myc->len);
	 dlen-=myc->len;

	 for (;;)
	 {
	    lc=myc->c;
	    *(--d)=(unsigned char)lc;
	    if (myc->prev==0xffff) break;
	    myc=c+myc->prev;
	 }

	 last_last_seq = myc;

         if (m<MAX_GIF_CODE)
         {
            if (last!=clearcode)
            {
               c[m].prev = (unsigned short)last;
               c[m].len=c[last].len+1;
               c[m].c=lc;
            }
            m++;
            if (m==maxcode-earlychange && bits<12)
            {
               bits++;
               mask=(1<<bits)-1;
               maxcode<<=1;
            }
         }
         last=n;
      }

      if (reversebits)
	 while (bit<bits && len)
	    q=(q<<8)|(*s),bit+=8,s++,len--;
      else
	 while (bit<bits && len)
	    q|=((long)(*s)<<bit),bit+=8,s++,len--;
   }
   free(c);

   pop_n_elems(args);
   push_string(make_shared_binary_string((char*)dest0,dest-dest0));
   free(dest0);
}

/** module *******************************************/

struct program *image_encoding_gif_program=NULL;

PIKE_MODULE_INIT
{
  image_program = PIKE_MODULE_IMPORT(Image, image_program);
  image_colortable_program=PIKE_MODULE_IMPORT(Image, image_colortable_program);
  image_layer_program = PIKE_MODULE_IMPORT(Image, image_layer_program);

  if (!image_program || !image_colortable_program || !image_layer_program) {
    yyerror("Could not load Image module.");
    return;
  }

  ADD_FUNCTION("render_block", image_gif_render_block,
	       tFunc(tObj tObj
		     tOr(tInt,tVoid) tOr(tInt,tVoid) tOr(tInt,tVoid)
		     tOr3(tInt,tObj,tVoid)
		     tOr(tInt,tVoid) tOr(tInt,tVoid) tOr(tInt,tVoid)
		     tOr(tInt,tVoid) tOr(tInt,tVoid)
		     tOr(tInt,tVoid) tOr(tInt,tVoid), tStr), 0);
  ADD_FUNCTION("_gce_block", image_gif__gce_block,
	       tFunc(tInt tInt tInt tInt tInt, tStr), 0);
  ADD_FUNCTION("_render_block", image_gif__render_block,
	       tFunc(tInt tInt tInt tInt tInt tStr tOr(tStr, tZero) tInt, tStr), 0);

  ADD_FUNCTION("header_block", image_gif_header_block,
	       tFunc(tInt tInt tOr(tInt,tObj)
		     tOr(tInt,tVoid) tOr(tInt,tVoid) tOr(tInt,tVoid)
		     tOr(tInt,tVoid) tOr(tInt,tVoid) tOr(tInt,tVoid)
		     tOr(tInt,tVoid), tStr), 0);
  ADD_FUNCTION("end_block", image_gif_end_block,
	       tFunc(tNone,tStr), 0);
  ADD_FUNCTION("encode", image_gif_encode,
	       tFunc(tObj tOr3(tInt,tObj,tVoid) tOr3(tInt,tObj,tVoid)
		     tOr(tInt,tVoid) tOr(tInt,tVoid) tOr(tInt,tVoid),
		     tStr), 0);
  ADD_FUNCTION("encode_trans",image_gif_encode,
	       tFunc(tObj tOr3(tInt,tObj,tVoid) tOr3(tInt,tObj,tVoid)
		     tOr(tInt,tVoid) tOr(tInt,tVoid) tOr(tInt,tVoid),
		     tStr), 0);
  ADD_FUNCTION("encode_fs", image_gif_encode_fs,
	       tFunc(tObj tOr3(tInt,tObj,tVoid) tOr3(tInt,tObj,tVoid)
		     tOr(tInt,tVoid) tOr(tInt,tVoid) tOr(tInt,tVoid),
		     tStr), 0);

  ADD_FUNCTION("netscape_loop_block", image_gif_netscape_loop_block,
	       tFunc(tOr(tInt,tVoid),tStr), 0);

  ADD_FUNCTION("__decode", image_gif___decode,
	       tFunc(tStr,tArray), 0);
  ADD_FUNCTION("_decode", image_gif__decode,
	       tFunc(tOr(tStr,tArray),tArray), 0);
  ADD_FUNCTION("decode", image_gif_decode,
	       tFunc(tOr(tStr,tArray),tObj), 0);
  ADD_FUNCTION("decode_layers", image_gif_decode_layers,
	       tFunc(tOr(tStr,tArray),tArr(tObj)), 0);
  ADD_FUNCTION("decode_layer", image_gif_decode_layer,
	       tFunc(tOr(tStr,tArray),tObj), 0);
  ADD_FUNCTION("decode_map", image_gif_decode_map,
	       tFunc(tOr(tStr,tArray),tMapping), 0);

  ADD_FUNCTION("_encode", image_gif__encode,
	       tFunc(tArray,tStr), 0);
  ADD_FUNCTION("_encode_render", image_gif__encode_render,
               tFunc(tArray tInt,tStr), 0);
  ADD_FUNCTION("_encode_extension", image_gif__encode_extension,
	       tFunc(tArray,tStr), 0);

  ADD_FUNCTION("lzw_encode", image_gif_lzw_encode,
	       tFunc(tStr tOr(tInt,tVoid) tOr(tInt,tVoid), tStr), 0);
  ADD_FUNCTION("lzw_decode", image_gif_lzw_decode,
	       tFunc(tStr tOr(tInt,tVoid) tOr(tInt,tVoid), tStr), 0);

  /** constants **/

  /*! @decl constant RENDER
   *! @decl constant EXTENSION
   *!
   *! Identifies images and extensions in the result of @[__decode()] and
   *! @[_decode()].
   */
  add_integer_constant("RENDER",GIF_RENDER,0);
  add_integer_constant("EXTENSION",GIF_EXTENSION,0);

  /*! @decl constant LOOSE_GCE
   *! @decl constant NETSCAPE_LOOP
   *!
   *! Not used.
   */
  add_integer_constant("LOOSE_GCE",GIF_LOOSE_GCE,0);
  add_integer_constant("NETSCAPE_LOOP",GIF_NETSCAPE_LOOP,0);

  /*! @decl constant ERROR_PREMATURE_EOD
   *!
   *! The file ends without a trailer. Used in the result of @[__decode()]
   *! and @[_decode()].
   */

  /*! @decl constant ERROR_UNKNOWN_DATA
   *!
   *! There is something else than a block where one should begin. Used in
   *! the result of @[__decode()] and @[_decode()].
   */

  /*! @decl constant ERROR_TOO_MUCH_DATA
   *!
   *! There is data after the trailer. Used in the result of @[__decode()]
   *! and @[_decode()].
   */
  add_integer_constant("ERROR_PREMATURE_EOD",GIF_ERROR_PREMATURE_EOD,0);
  add_integer_constant("ERROR_UNKNOWN_DATA",GIF_ERROR_UNKNOWN_DATA,0);
  add_integer_constant("ERROR_TOO_MUCH_DATA",GIF_ERROR_TOO_MUCH_DATA,0);

  /** done **/
}

#else /* !WITH_GIF */
PIKE_MODULE_INIT
{
}
#endif /* WITH_GIF */

PIKE_MODULE_EXIT
{
}

/*! @endmodule
 */

/*! @endmodule
 */
