/* -*- mode: C; c-basic-offset: 3; -*-
|| This file is part of Pike. For copyright information see COPYRIGHT.
|| Pike is distributed under GPL, LGPL and MPL. See the file COPYING
|| for more information.
*/

/*! @module Image
 */

/*! @module Color
 *!
 *! This module keeps names and easy handling
 *! for easy color support. It gives you an easy
 *! way to get colors from names.
 *!
 *! A color is here an object, containing color
 *! information and methods for conversion, see below.
 *!
 *! @[Image.Color] can be called to make a color object.
 *! @[Image.Color()] takes the following arguments:
 *! @pre{
 *!     Image.Color(string name)          // "red"
 *!     Image.Color(string prefix_string) // "lightblue"
 *!     Image.Color(string hex_name)      // "#ff00ff"
 *!     Image.Color(string cmyk_string)   // "%17,42,0,19.4"
 *!     Image.Color(string hsv_string)    // "@@327,90,32"
 *!     Image.Color(int red, int green, int blue)
 *!     @}
 *!
 *! The color names available can be listed by using indices
 *! on Image.Color. The colors are available by name directly
 *! as @tt{Image.Color.name@}, too:
 *! @pre{
 *!     ...Image.Color.red...
 *!     ...Image.Color.green...
 *!     or, maybe
 *!     import Image.Color;
 *!     ...red...
 *!     ...green...
 *!     ...lightgreen...
 *!     @}
 *!
 *! Giving red, green and blue values is equal to calling
 *! @[Image.Color.rgb]().
 *!
 *! The prefix_string method is a form for getting modified
 *! colors, it understands all modifiers
 *! (@[Color.light],
 *! @[Color.dark],
 *! @[Color.bright],
 *! @[Color.dull] and
 *! @[Color.neon]). Simply  use
 *! "method"+"color"; (as in @tt{lightgreen@},
 *! @tt{dullmagenta@}, @tt{lightdullorange@}).
 *!
 *! The @tt{hex_name@} form is a simple
 *! @tt{#rrggbb@} form, as in HTML or X-program argument.
 *! A shorter form (@tt{#rgb@}) is also accepted. This
 *! is the inverse to the @[Image.Color.Color->hex]()
 *! method.
 *!
 *! The @tt{cmyk_string@} is a string form of giving
 *! @i{cmyk@} (cyan, magenta, yellow, black) color. These
 *! values are floats representing percent.
 *!
 *! The @tt{hsv_string@} is another hue, saturation, value
 *! representation, but in floats; hue is in degree range (0..360),
 *! and saturation and value is given in percent. @i{This is not
 *! the same as returned or given to the @[hsv]() methods!@}
 *!
 *! This table lists all the different named colors available in Image.Color.
 *! The first column shows the actual color while the five following columns
 *! demonstrates the modifiers neon, light, dark, bright and dull. The color
 *! behind the name of the color is produced by calling neon()->dark()->dark()->dark()
 *! from the color object itself, i.e. Image.Color.mintcream->neon()->dark()->dark()->dark().
 *!
 *! @illustration{
 *!   array(string) modifiers = ({ "neon", "light", "dark", "bright", "dull" });
 *!   object F = Image.Font();
 *!
 *!   int YZ = 14, YZz = YZ + 1, MODX = 32, CXZ = 64, CSP = 8, MSP = 4;
 *!   int LSP = 4, XTEXT = 100, XSP = 4;
 *!   int cPOS = XTEXT + XSP, tPOS = 0, txPOS = XSP * 2;
 *!   int XZ = CXZ + CSP + (MSP + MODX) * sizeof(modifiers) - MSP;
 *!
 *!   // A chart with one row for each color. Returns the image and alpha.
 *!   array(object) color_info(array(object) ac)
 *!   {
 *!     object i = Image.Image(XZ + XTEXT, YZz * sizeof(ac), Image.Color.black);
 *!     object a = Image.Image(XZ + XTEXT, YZz * sizeof(ac), Image.Color.black);
 *!
 *!     int y = 0;
 *!     foreach (ac, object c) {
 *!       i->box(cPOS + 0, y, cPOS + CXZ - 1, y + YZ - 1, c);
 *!       i->box(cPOS + CXZ, y + YZ - LSP, cPOS + XZ, y + YZ - 1, c);
 *!       a->box(cPOS + 0, y, cPOS + CXZ - 1, y + YZ - 1, Image.Color.white);
 *!       a->box(cPOS + CXZ, y + YZ - LSP, cPOS + XZ, y + YZ - 1,
 *!              Image.Color.white);
 *!
 *!       int x = CXZ + CSP + cPOS;
 *!       foreach (modifiers, string mod) {
 *!         i->box(x, y, x + MODX - 1, y + YZ - LSP - 1, c[mod]());
 *!         a->box(x, y, x + MODX - 1, y + YZ - LSP - 1, Image.Color.white);
 *!         x += MSP + MODX;
 *!       }
 *!       i->box(tPOS, y, tPOS + XTEXT - XSP - 1, y + YZ - 1,
 *!              c->neon()->dark()->dark()->dark());
 *!       a->box(tPOS, y, tPOS + XTEXT - XSP - 1, y + YZ - 1, Image.Color.white);
 *!       i->paste_alpha_color(F->write(c->name()), Image.Color.white,
 *!                            txPOS, y + 1);
 *!       y += YZz;
 *!     }
 *!     return ({ i, a });
 *!   };
 *!
 *!   array cs = values(Image.Color);
 *!
 *!   array orig = ({ Image.Color.black, Image.Color.red, Image.Color.green,
 *!                   Image.Color.yellow, Image.Color.blue, Image.Color.violet,
 *!                   Image.Color.cyan, Image.Color.white });
 *!   cs -= orig;
 *!   cs -= ({ Image.Color.pikegreen, Image.Color.avantgardepikegreen,
 *!            Image.Color.roxenorange, Image.Color.pikeblue });
 *!
 *!   array grey = filter(cs, lambda(object c) { return c->s == 0; });
 *!   array colored = cs - grey;
 *!
 *!   sort(grey->name(), grey);
 *!   sort(grey->v, grey);
 *!   sort(colored->name(), colored);
 *!   sort(map(colored, lambda(object c) {
 *!              return (c->h * 50 - c->s) * 10 + c->v;
 *!            }), colored);
 *!
 *!   // The basic colors, the greys and the rest, eight at a time.
 *!   array(array(object)) charts =
 *!     ({ color_info(orig), color_info(grey) }) +
 *!     map(colored / 8.0, color_info);
 *!
 *!   int gap = 8;
 *!   int h = -gap;
 *!   foreach (charts, array(object) c) h += c[0]->ysize() + gap;
 *!   object img = Image.Image(XZ + XTEXT, h);
 *!   object alpha = Image.Image(XZ + XTEXT, h);
 *!   int y;
 *!   foreach (charts, array(object) c) {
 *!     img->paste(c[0], 0, y);
 *!     alpha->paste(c[1], 0, y);
 *!     y += c[0]->ysize() + gap;
 *!   }
 *!   return ([ "image":img, "alpha":alpha ]);
 *! @}
 *!
 *! @note
 *!   @tt{Image.Color["something"]@} will never(!) generate an error,
 *!   but a zero_type 0, if the color is unknown. This is enough
 *!   to give the error "not present in module", if used
 *!   as @tt{Image.Color.something@}, though.
 *!
 *!   If you are using colors from for instance a webpage, you might
 *!   want to create the color from @[Image.Color.guess](),
 *!   since that method is more tolerant for mistakes and errors.
 *!
 *!   @tt{Image.Color@}() is case- and space-sensitive.
 *!   Use @[Image.Color.guess]() to catch all variants.
 *!
 *! @seealso
 *!   @[Image.Color.Color], @[Image.Color.guess], @[Image], @[Image.Colortable], @[Image.Color.Color->name], @[Image.Color.Color->rgb]
 */

/*! @class Color
 *!
 *! This is the color object. It has six readable variables,
 *! @tt{r@}, @tt{g@}, @tt{b@}, for the @i{red@},
 *! @i{green@} and @i{blue@} values,
 *! and @tt{h@}, @tt{s@}, @tt{v@}, for
 *! the @i{hue@}, @i{saturation@} and @i{value@} values.
 */

#include "global.h"

#include "image_machine.h"

#include <math.h>

#include "stralloc.h"
#include "pike_macros.h"
#include "object.h"
#include "interpret.h"
#include "svalue.h"
#include "array.h"
#include "mapping.h"
#include "builtin_functions.h"
#include "operators.h"
#include "module_support.h"
#include "sscanf.h"
#include "program_id.h"
#include "pike_types.h"

#include "image.h"
#include "colortable.h"


#define sp Pike_sp

static struct mapping *colors=NULL;
static size_t max_color_name_len=0;
static struct object *colortable=NULL;
static struct array *colornames=NULL;

struct program *image_color_program=NULL;
extern struct program *image_colortable_program;

static struct pike_string *str_r;
static struct pike_string *str_g;
static struct pike_string *str_b;
static struct pike_string *str_h;
static struct pike_string *str_s;
static struct pike_string *str_v;

static struct pike_string *no_name;

/* forward */
static void _image_make_rgbl_color(INT32 r,INT32 g,INT32 b);
static void _image_make_rgbf_color(double r, double g, double b);
static void image_make_hsv_color(INT32 args);
static void image_make_cmyk_color(INT32 args);
static void image_make_color(INT32 args);
static void image_make_rgb_color(INT32 args);

struct html_color
{
   int r,g,b;
   char *name;
   struct pike_string *pname;
} html_color[]=
{{0,0,0,"black",NULL}, {255,255,255,"white",NULL},
 {0,128,0,"green",NULL}, {192,192,192,"silver",NULL},
 {0,255,0,"lime",NULL}, {128,128,128,"gray",NULL},
 {128,128,0,"olive",NULL}, {255,255,0,"yellow",NULL},
 {128,0,0,"maroon",NULL}, {0,0,128,"navy",NULL},
 {255,0,0,"red",NULL}, {0,0,255,"blue",NULL},
 {128,0,128,"purple",NULL}, {0,128,128,"teal",NULL},
 {255,0,255,"fuchsia",NULL}, {0,255,255,"aqua",NULL}};

static void make_colors(void)
{
   static struct color
   {
      int r,g,b;
      char *name;
      struct pike_string *pname;
   } c[]={
#define COLOR(name,R,G,B) \
   {R,G,B,name,NULL},
#include "colors.h"
#undef COLOR
   };
   int i;
   const int n=sizeof(c)/sizeof(c[0]);

   for (i=0; (size_t)i<sizeof(html_color)/sizeof(html_color[0]); i++)
      html_color[i].pname=make_shared_string(html_color[i].name);

   for (i=0;i<n;i++)
   {
      struct color_struct *cs;
      if (strlen(c[i].name)>max_color_name_len)
         max_color_name_len=strlen(c[i].name);
      push_text(c[i].name);
      copy_shared_string(c[i].pname,sp[-1].u.string);

      push_object(clone_object(image_color_program,0));
      cs=get_storage(sp[-1].u.object,image_color_program);
      cs->rgb.r=(COLORTYPE)c[i].r;
      cs->rgb.g=(COLORTYPE)c[i].g;
      cs->rgb.b=(COLORTYPE)c[i].b;
      RGB_TO_RGBL(cs->rgbl,cs->rgb);
      copy_shared_string(cs->name,c[i].pname);
   }
   f_aggregate_mapping(n*2);
   colors=sp[-1].u.mapping;
   sp--;
   dmalloc_touch_svalue(sp);

   for (i=0;i<n;i++)
   {
      push_int(c[i].r);
      push_int(c[i].g);
      push_int(c[i].b);
      f_aggregate(3);
   }
   f_aggregate(n);
   colortable=clone_object(image_colortable_program,1);
   if (!colortable)
      Pike_fatal("couldn't create colortable\n");

   push_int(12);
   push_int(12);
   push_int(12);
   push_int(1);
   safe_apply(colortable,"cubicles",4);
   pop_stack();

   for (i=0;i<n;i++)
      push_string(c[i].pname);
   f_aggregate(n);

   colornames=sp[-1].u.array;
   sp--;
   dmalloc_touch_svalue(sp);
}

#ifdef THIS
#undef THIS /* Needed for NT */
#endif
#define THIS ((struct color_struct*)(Pike_fp->current_storage))
#define THISOBJ (Pike_fp->current_object)

#ifdef PIKE_NULL_IS_SPECIAL
static void init_color_struct(struct object *UNUSED(dummy))
{
   THIS->name=NULL;
}
#endif

static void exit_color_struct(struct object *UNUSED(dummy))
{
   if (THIS->name)
     free_string(THIS->name);
}

void _img_nct_map_to_flat_cubicles(rgb_group *s,
				   rgb_group *d,
				   int n,
				   struct neo_colortable *nct,
				   struct nct_dither *dith,
				   int rowlen);

static void try_find_name(struct color_struct *this)
{
   rgb_group d;
   static struct nct_dither dith = {
     NCTD_NONE,NULL,NULL,NULL,NULL,-1,
     {{NULL,NULL,0.0,0.0,0.0,0.0,0,0}},	/* Only to avoid warnings. */
   };

   if (!colors)
      make_colors();

   if (this->name)
      Pike_fatal("try_find_name called twice\n");

   if (this->rgbl.r!=COLOR_TO_COLORL(this->rgb.r) ||
       this->rgbl.g!=COLOR_TO_COLORL(this->rgb.g) ||
       this->rgbl.b!=COLOR_TO_COLORL(this->rgb.b))
   {
      copy_shared_string(this->name,no_name);
      return;
   }

   _img_nct_map_to_flat_cubicles(&(this->rgb),&d,1,
				 (struct neo_colortable*)colortable->storage,
				 &dith,1);

   if (d.r==this->rgb.r &&
       d.g==this->rgb.g &&
       d.b==this->rgb.b)
   {
      unsigned short d2;
      image_colortable_index_16bit_image(
	 (struct neo_colortable*)colortable->storage,
	 &(this->rgb),&d2,1,1);

      if (d2<colornames->size)
      {
	 copy_shared_string(this->name,
			    colornames->item[d2].u.string);
	 return;
      }
   }
   copy_shared_string(this->name,no_name);
}

/*! @decl void create(int r,int g,int b)
 *!
 *! This is the main @[Image.Color.Color] creation
 *! method, mostly for internal use.
 */

/*
**----- internal note: it takes a fourth argument, name of color ---
 */
/*! @decl array(int) rgb()
 *! @decl array(float) rgbf()
 *! @decl array(int) hsv()
 *! @decl array(float) hsvf()
 *! @decl array(float) cmyk()
 *! @decl int greylevel()
 *! @decl int greylevel(int r, int g, int b)
 *!
 *! This is methods of getting information from an
 *! @[Image.Color.Color] object.
 *!
 *! They give an array of
 *! red, green and blue (rgb) values (color value),
 *!
 *! hue, saturation and value (hsv) values (range as color value),
 *!
 *! cyan, magenta, yellow, black (cmyk) values (in percent)
 *!
 *! or the greylevel value (range as color value).
 *!
 *! The greylevel is calculated by weighting red, green
 *! and blue. Default weights are 87, 127 and 41, respective,
 *! and could be given by argument.
 *!
 *! @returns
 *!   array(int) respective int
 *!
 *! @seealso
 *!   @[Image.Color.Color], @[grey]
 */

static void image_color_rgb(INT32 args)
{
   pop_n_elems(args);
   push_int(THIS->rgb.r);
   push_int(THIS->rgb.g);
   push_int(THIS->rgb.b);
   f_aggregate(3);
}

static void image_color_rgbf(INT32 args)
{
   pop_n_elems(args);
   push_float(COLORL_TO_FLOAT(THIS->rgbl.r));
   push_float(COLORL_TO_FLOAT(THIS->rgbl.g));
   push_float(COLORL_TO_FLOAT(THIS->rgbl.b));
   f_aggregate(3);
}

static void image_color_greylevel(INT32 args)
{
   INT_TYPE r,g,b;
   if (args==0)
   {
      r=87;
      g=127;
      b=41;
   }
   else
   {
      get_all_args(NULL,args,"%i%i%i",&r,&g,&b);
   }
   pop_n_elems(args);
   if (r+g+b==0) r=g=b=1;
   push_int((r*THIS->rgb.r+g*THIS->rgb.g+b*THIS->rgb.b)/(r+g+b));
}

#define MAX3(X,Y,Z) MAXIMUM(MAXIMUM(X,Y),Z)
#define MIN3(X,Y,Z) MINIMUM(MINIMUM(X,Y),Z)

static void image_color_hsvf(INT32 args)
{
   double max, min;
   double r,g,b, delta;
   double h, s = 0.0, v;

   pop_n_elems(args);

   if((THIS->rgb.r==THIS->rgb.g) && (THIS->rgb.g==THIS->rgb.b))
   {
      push_float(0.0);
      push_float(0.0);
      push_float(COLORL_TO_FLOAT(THIS->rgbl.r));
      f_aggregate(3);
      return;
   }

   r = COLORL_TO_FLOAT(THIS->rgbl.r);
   g = COLORL_TO_FLOAT(THIS->rgbl.g);
   b = COLORL_TO_FLOAT(THIS->rgbl.b);

   max = MAX3(r,g,b);
   min = MIN3(r,g,b);

   v = max;

   if(max != 0.0)
      s = (max - min)/max;
   else
      Pike_error("internal error, max==0.0\n");

   delta = max-min;

   if(r==max) h = (g-b)/delta;
   else if(g==max) h = 2+(b-r)/delta;
   else /*if(b==max)*/ h = 4+(r-g)/delta;
   h *= 60; /* now in degrees. */
   if(h<0) h+=360;

   push_float((FLOAT_TYPE)h);
   push_float((FLOAT_TYPE)s);
   push_float((FLOAT_TYPE)v);
   f_aggregate(3);
}

#define FLOAT_TO_COLOR(X) ((COLORTYPE)((X)*((float)COLORMAX+0.4)))

static void image_color_hsv(INT32 args)
{
   double h,s,v;
   image_color_hsvf(args);
   h=sp[-1].u.array->item[0].u.float_number;
   s=sp[-1].u.array->item[1].u.float_number;
   v=sp[-1].u.array->item[2].u.float_number;

   pop_stack();
   push_int(FLOAT_TO_COLOR(h/360.0));
   push_int(FLOAT_TO_COLOR(s));
   push_int(FLOAT_TO_COLOR(v));
   f_aggregate(3);
}

static void image_color_cmyk(INT32 args)
{
   double c,m,y,k;
   double r,g,b;
   pop_n_elems(args);

   r=COLORL_TO_FLOAT(THIS->rgbl.r);
   g=COLORL_TO_FLOAT(THIS->rgbl.g);
   b=COLORL_TO_FLOAT(THIS->rgbl.b);

   k=1.0-MAX3(r,g,b);

   c=1.0-r-k;
   m=1.0-g-k;
   y=1.0-b-k;

   push_float((FLOAT_TYPE)(c*100.0));
   push_float((FLOAT_TYPE)(m*100.0));
   push_float((FLOAT_TYPE)(y*100.0));
   push_float((FLOAT_TYPE)(k*100.0));
   f_aggregate(4);
}

/*! @decl object grey()
 *! @decl object grey(int red,int green,int blue)
 *!
 *! Gives a new color, containing a grey color,
 *! which is calculated by the @[greylevel] method.
 *!
 *! @returns
 *!   a new @[Image.Color.Color] object
 *!
 *! @seealso
 *!   @[greylevel]
 */

static void image_color_grey(INT32 args)
{
   image_color_greylevel(args);
   stack_dup();
   stack_dup();
   image_make_rgb_color(3);
}

/*! @decl int bits( int rbits, int gbits, int bbits, int rshift, int gshift, int bshift )
 *!
 *! Returns the color as an integer. The first three parameters state how
 *! many bits to use for red, green and blue respectively. The last three
 *! state how many bits each colour should be shifted. For instance,
 *! @tt{Image.Color("#AABBCC")->bits(8, 8, 8, 16, 8, 0)@} returns
 *! the integer 11189196, that is, 0xAABBCC.
 */
static void image_color_bits( INT32 args )
{
  INT_TYPE rb, gb, bb, rs, gs, bs;
  get_all_args( NULL, args, "%i%i%i%i%i%i", &rb,&gb,&bb, &rs, &gs, &bs );
  pop_n_elems( args );


  /* Do it on the stack to support bignums (it's possible to get 2M
   * bits for each channel this way. Not that that's really useful,
   * but...
   */

#define push_int_bits( i, b, s )                \
  if( b <= 31 )                                 \
  {                                             \
    push_int( i );                              \
    push_int( 31-b );                           \
    f_rsh( 2 );                                 \
    push_int( s );                              \
    f_lsh( 2 );                                 \
  }                                             \
  else                                          \
  {                                             \
    int _b = b;                                 \
    int _i = i;                                 \
    push_int( 0 );                              \
    while( _b > -31 )                           \
    {                                           \
      push_int( _i );                           \
      if( _b > 0 )                              \
      {                                         \
        push_int( _b );                         \
        f_lsh( 2 );                             \
      } else {                                  \
        push_int( -_b );                        \
        f_rsh( 2 );                             \
      }                                         \
      f_or( 2 );                                \
      _b -= 31;                                 \
    }                                           \
    push_int( s );                              \
    f_lsh( 2 );                                 \
  }

  push_int_bits( THIS->rgbl.r, rb, rs );
  push_int_bits( THIS->rgbl.g, gb, gs );
  push_int_bits( THIS->rgbl.b, bb, bs );
  f_or( 2 );
  f_or( 2 );
}

/*! @decl string hex()
 *! @decl string hex(int n)
 *! @decl string name()
 *! @decl string html()
 *!
 *! Information methods.
 *!
 *! @[hex]() simply gives a string on the @tt{#rrggbb@}
 *! format. If @tt{n@} is given, the number of significant
 *! digits is set to this number.
 *! (Ie, @tt{n=3@} gives @tt{#rrrgggbbb@}.)
 *!
 *! @[name]() is a simplified method;
 *! if the color exists in the database, the name is returned,
 *! per default is the @[hex]() method use.
 *!
 *! @[html]() gives the @tt{HTML@} name of
 *! the color, or the @[hex](2) if it isn't one
 *! of the 16 @tt{HTML@} colors.
 *!
 *! @returns
 *!   a string
 *!
 *! @seealso
 *!   @[rgb], @[hsv], @[Image.Color]
 */

static void image_color_hex(INT32 args)
{
   char buf[80];
   INT_TYPE i=sizeof(COLORTYPE)*2;

   if (args)
      get_all_args(NULL,args,"%i",&i);

   pop_n_elems(args);
   if (i<1)
   {
      push_static_text("#");  /* stupid */
      return;
   }
   else if (i!=sizeof(COLORTYPE)*2)
   {
      ptrdiff_t sh;
      if (i>8) i=8;

      sh=4*(sizeof(COLORTYPE)*2-i);
      if (sh>0)
         snprintf(buf, sizeof(buf), "#%0*x%0*x%0*x",
                  (int)i, (unsigned)(THIS->rgb.r>>sh),
                  (int)i, (unsigned)(THIS->rgb.g>>sh),
                  (int)i, (unsigned)(THIS->rgb.b>>sh));
      else
      {
	 unsigned INT32 r=THIS->rgbl.r;
	 unsigned INT32 g=THIS->rgbl.g;
	 unsigned INT32 b=THIS->rgbl.b;
	 sh=COLORLBITS-i*4;
	 if (sh<0)
	 {
	    r=(r<<-sh)+(r>>(COLORLBITS+sh));
	    g=(g<<-sh)+(g>>(COLORLBITS+sh));
	    b=(b<<-sh)+(b>>(COLORLBITS+sh));
	    sh=0;
	 }
         snprintf(buf, sizeof(buf), "#%0*x%0*x%0*x",
                  (int)i, (unsigned)(r>>sh),
                  (int)i, (unsigned)(g>>sh),
                  (int)i, (unsigned)(b>>sh));
      }
   }
   else
      switch (sizeof(COLORTYPE)) /* constant */
      {
	 case 1:
            snprintf(buf, sizeof(buf), "#%02x%02x%02x",
                     THIS->rgb.r, THIS->rgb.g, THIS->rgb.b);
	    break;
	 case 2:
            snprintf(buf, sizeof(buf), "#%04x%04x%04x",
                     THIS->rgb.r, THIS->rgb.g, THIS->rgb.b);
	    break;
	 case 4:
            snprintf(buf, sizeof(buf), "#%08x%08x%08x",
                     THIS->rgb.r, THIS->rgb.g, THIS->rgb.b);
	    break;
	 default:
	    Pike_error("unknown size of colortype\n");
      }
   push_text(buf);
}

static void image_color_html(INT32 args)
{
   int i;

   if (!colors) make_colors();

   pop_n_elems(args);

   for (i=0; (size_t)i<sizeof(html_color)/sizeof(html_color[0]); i++)
      if (THIS->rgb.r==html_color[i].r &&
	  THIS->rgb.g==html_color[i].g &&
	  THIS->rgb.b==html_color[i].b)
      {
	 ref_push_string(html_color[i].pname);
	 return;
      }

   push_int(2);
   image_color_hex(1);
}

static void image_color_name(INT32 args)
{
   pop_n_elems(args);
   if (!THIS->name) try_find_name(THIS);

   if (THIS->name==no_name)
      image_color_hex(0);
   else
      ref_push_string(THIS->name);
}

/*! @decl array|string cast(string to)
 *!
 *! cast the object to an array, representing red, green
 *! and blue (equal to @tt{->@[rgb]()@}), or
 *! to a string, giving the name (equal to @tt{->@[name]()@}).
 *!
 *! @returns
 *!   the name as string or rgb as array
 *!
 *! @seealso
 *!   @[rgb], @[name]
 */

static void image_color_cast(INT32 args)
{
  struct pike_string *str;
  get_all_args(NULL, args, "%n", &str);

   if (str==literal_array_string)
   {
      image_color_rgb(args);
      return;
   }
   if (str==literal_string_string)
   {
      image_color_name(args);
      return;
   }
   if (str==literal_int_string)
   {
     pop_stack();
     push_int( (THIS->rgb.r << 8 | THIS->rgb.g)  << 8 | THIS->rgb.b );
     return;
   }
   pop_stack();
   push_undefined();
}

/*! @decl string|int(0..0) _sprintf(int format,mapping(string:mixed) flags)
 *!
 *! Formats the color for @tt{%O@}, @tt{%s@}, @tt{%t@}, or @tt{%x@}.
 *! Returns zero for other formats.
 */
static void image_color__sprintf(INT32 args)
{
   int prec,x;

   if (args<2)
      SIMPLE_WRONG_NUM_ARGS_ERROR("_sprintf",2);

   if (TYPEOF(sp[-args]) != T_INT)
      SIMPLE_ARG_TYPE_ERROR("_sprintf",0,"int");
   if (TYPEOF(sp[1-args]) != T_MAPPING)
      SIMPLE_ARG_TYPE_ERROR("_sprintf",1,"mapping");

   pop_n_elems(args-2);

   push_static_text("precision");
   f_index(2);
   if (TYPEOF(sp[-1]) != T_INT)
      SIMPLE_ARG_TYPE_ERROR("_sprintf",1,"mapping(\"precision\":int)");
   prec=sp[-1].u.integer;
   x=sp[-2].u.integer;
   pop_n_elems(2);

   switch (x)
   {
/*       case 'c': */
/*       case 'd': */
      case 't':
	 push_static_text("Image.Color.Color");
	 return;
      case 'O':
	 if (!THIS->name) try_find_name(THIS);
	 if (THIS->name==no_name)
	 {
	    push_static_text("Image.Color(\"");
	    if (prec)
	    {
	       push_int(prec);
	       image_color_hex(1);
	    }
	    else
	       image_color_hex(0);
	    push_static_text("\")");
	    f_add(3);
	    return;
	 }
	 else
	 {
	    push_static_text("Image.Color.");
	    ref_push_string(THIS->name);
	    f_add(2);
	    return;
	 }
	 break;
      case 's':
	 if (prec)
	 {
	    push_int(prec);
	    image_color_name(1);
	 }
	 else
	    image_color_name(0);
	 return;
      case 'x':
	 if (prec)
	 {
	    push_int(prec);
	    image_color_hex(1);
	 }
	 else
	    image_color_hex(0);
	 push_int(1);
	 push_int(0x7ffff); /* a lot */
	 f_index(3); /* remove the '#' */
	 return;
      default:
	 push_int(0);
	 return;
   }

}

static void image_color_index(INT32 args)
{
   struct svalue s;

   if (args!=1)
      Pike_error("Image.Color[]: illegal number of arguments\n");

   object_index_no_free2(&s, THISOBJ, 0, sp-1);
   if (TYPEOF(s) == T_INT && TYPEOF(sp[-1]) == T_STRING)
   {
      if (sp[-1].u.string==str_r)
      {
	 pop_stack();
	 push_int(THIS->rgb.r);
	 return;
      }
      if (sp[-1].u.string==str_g)
      {
	 pop_stack();
	 push_int(THIS->rgb.g);
	 return;
      }
      if (sp[-1].u.string==str_b)
      {
	 pop_stack();
	 push_int(THIS->rgb.b);
	 return;
      }
      if (sp[-1].u.string==str_h)
      {
	 pop_stack();
	 image_color_hsv(0);
	 push_int(0);
	 f_index(2);
	 return;
      }
      if (sp[-1].u.string==str_s)
      {
	 pop_stack();
	 image_color_hsv(0);
	 push_int(1);
	 f_index(2);
	 return;
      }
      if (sp[-1].u.string==str_v)
      {
	 pop_stack();
	 image_color_hsv(0);
	 push_int(2);
	 f_index(2);
	 return;
      }
   }

   pop_stack();
   *(sp++)=s;
}

/*! @decl int `==(object other_color)
 *! @decl int `==(array(int) rgb)
 *! @decl int `==(string name)
 *!
 *! Compares this object to another color,
 *! or color name. Example:
 *! @pre{
 *! object red=Image.Color.red;
 *! object other=Image.Color. ...;
 *!
 *! if (red==other) ...
 *! if (red==({255,0,0})) ...
 *! if (red=="red") ...
 *! @}
 *!
 *! @returns
 *!   1 or 0
 *!
 *! @note
 *!   The other datatype (not color object) must be to the right!
 *!
 *!   A string is compared to the @[name] of the color. A string in
 *!   the @tt{#rrggbb@} format is never equal to a color.
 *!
 *! @seealso
 *!   @[rgb], @[grey], @[name]
 */

static void image_color_equal(INT32 args)
{
   if (args!=1)
      Pike_error("Image.Color.Color->`==: illegal number of arguments\n");

   if (TYPEOF(sp[-1]) == T_OBJECT)
   {
      struct color_struct *other;
      other=get_storage(sp[-1].u.object,image_color_program);
      if (other&&
	  other->rgbl.r==THIS->rgbl.r &&
	  other->rgbl.g==THIS->rgbl.g &&
	  other->rgbl.b==THIS->rgbl.b)
      {
	 pop_stack();
	 push_int(1);
	 return;
      }
   }
   else if (TYPEOF(sp[-1]) == T_ARRAY)
   {
      if (sp[-1].u.array->size==3 &&
	  TYPEOF(sp[-1].u.array->item[0]) == T_INT &&
	  TYPEOF(sp[-1].u.array->item[1]) == T_INT &&
	  TYPEOF(sp[-1].u.array->item[2]) == T_INT &&
	  sp[-1].u.array->item[0].u.integer == THIS->rgb.r &&
	  sp[-1].u.array->item[1].u.integer == THIS->rgb.g &&
	  sp[-1].u.array->item[2].u.integer == THIS->rgb.b)
      {
	 pop_stack();
	 push_int(1);
	 return;
      }
   }
/*    else if (TYPEOF(sp[-1]) == T_INT) */
/*    { */
/*       if (sp[-1].u.integer == THIS->rgb.r && */
/* 	  THIS->rgb.r==THIS->rgb.g && */
/* 	  THIS->rgb.r==THIS->rgb.b) */
/*       { */
/* 	 pop_stack(); */
/* 	 push_int(1); */
/* 	 return; */
/*       } */
/*    } */
   else if (TYPEOF(sp[-1]) == T_STRING)
   {
      if (!THIS->name)
	 try_find_name(THIS);
      if (sp[-1].u.string==THIS->name && THIS->name!=no_name)
      {
	 pop_stack();
	 push_int(1);
	 return;
      }
   }
   pop_stack();
   push_int(0);
}

static void image_color___hash(INT32 args)
{
   pop_n_elems(args);
   push_int(((THIS->rgb.r<<16)+(THIS->rgb.g<<8)+THIS->rgb.b)
	    +(THIS->rgbl.r+THIS->rgbl.g+THIS->rgbl.b));
}


/*! @decl object light()
 *! @decl object dark()
 *! @decl object neon()
 *! @decl object bright()
 *! @decl object dull()
 *!
 *! Color modification methods. These returns
 *! a new color.
 *! @xml{<table>@}
 *! @xml{<tr><th>@}method@xml{</th><th width='50%'>@}effect@xml{</th>@}
 *! @xml{<th>@}h@xml{</th><th>@}s@xml{</th><th>@}v@xml{</th><th>@}as@xml{</th></tr>@}
 *! @xml{<tr><td>@}light @xml{</td><td>@}raise light level@xml{</td><td>@}±0@xml{</td><td>@} ±0@xml{</td><td>@}+20@xml{</td>@}
 *! @xml{<td>@}@illustration{return Image.Image(20,20,@@(array)Image.Color["#693e3e"])@}
 *! @illustration{return Image.Image(20,20,@@(array)Image.Color["#693e3e"]->light())@}
 *! @illustration{return Image.Image(20,20,@@(array)Image.Color["#693e3e"]->light()->light())@}
 *! @illustration{return Image.Image(20,20,@@(array)Image.Color["#693e3e"]->light()->light()->light())@}@xml{</td></tr>@}
 *! @xml{<tr><td>@}dark  @xml{</td><td>@}lower light level@xml{</td><td>@}±0@xml{</td><td>@} ±0@xml{</td><td>@}-20@xml{</td>@}
 *! @xml{<td>@}@illustration{return Image.Image(20,20,@@(array)Image.Color["#693e3e"])@}
 *! @illustration{return Image.Image(20,20,@@(array)Image.Color["#693e3e"]->dark())@}
 *! @illustration{return Image.Image(20,20,@@(array)Image.Color["#693e3e"]->dark()->dark())@}
 *! @illustration{return Image.Image(20,20,@@(array)Image.Color["#693e3e"]->dark()->dark()->dark())@}@xml{</td></tr>@}
 *! @xml{<tr><td>@}bright@xml{</td><td>@}brighter color   @xml{</td><td>@}±0@xml{</td><td>@}+20@xml{</td><td>@}+20@xml{</td>@}
 *! @xml{<td>@}@illustration{return Image.Image(20,20,@@(array)Image.Color["#693e3e"])@}
 *! @illustration{return Image.Image(20,20,@@(array)Image.Color["#693e3e"]->bright())@}
 *! @illustration{return Image.Image(20,20,@@(array)Image.Color["#693e3e"]->bright()->bright())@}
 *! @illustration{return Image.Image(20,20,@@(array)Image.Color["#693e3e"]->bright()->bright()->bright())@}@xml{</td></tr>@}
 *! @xml{<tr><td>@}dull  @xml{</td><td>@}greyer color     @xml{</td><td>@}±0@xml{</td><td>@}-20@xml{</td><td>@}-20@xml{</td>@}
 *! @xml{<td>@}@illustration{return Image.Image(20,20,@@(array)Image.Color.red)@}
 *! @illustration{return Image.Image(20,20,@@(array)Image.Color.red->dull())@}
 *! @illustration{return Image.Image(20,20,@@(array)Image.Color.red->dull()->dull())@}
 *! @illustration{return Image.Image(20,20,@@(array)Image.Color.red->dull()->dull()->dull())@}@xml{</td></tr>@}
 *! @xml{<tr><td>@}neon  @xml{</td><td>@}set to extreme   @xml{</td><td>@}±0@xml{</td><td>@}max@xml{</td><td>@}max@xml{</td>@}
 *! @xml{<td>@}@illustration{return Image.Image(20,20,@@(array)Image.Color["#693e3e"])@}
 *! @illustration{return Image.Image(20,20,@@(array)Image.Color["#693e3e"]->neon())@}@xml{</td></tr>@}
 *! @xml{</table>@}
 *!
 *! @[light] and @[dark] lowers/raises the saturation
 *! when value is min-/maximised respective.
 *!
 *! @returns
 *!   the new color object
 *!
 *! @note
 *!   The opposites may not always take each other out.
 *!   The color is maximised at white and black levels,
 *!   so, for instance
 *!   @[Image.Color].white->@[light]()->@[dark]()
 *!   doesn't give the white color back, but the equal to
 *!   @[Image.Color].white->@[dark](), since
 *!   white can't get any @[light]er.
 */


static void image_color_light(INT32 args)
{
   pop_n_elems(args);
   image_color_hsvf(0);
   sp--;
   dmalloc_touch_svalue(sp);
   push_array_items(sp->u.array); /* frees */
   sp[-1].u.float_number += (FLOAT_TYPE)0.2;
   if (((double)sp[-1].u.float_number) >= 1.0)
      sp[-2].u.float_number -= (FLOAT_TYPE)(sp[-1].u.float_number - 1.0);

   image_make_hsv_color(3);
}

static void image_color_dark(INT32 args)
{
   pop_n_elems(args);
   image_color_hsvf(0);
   sp--;
   dmalloc_touch_svalue(sp);
   push_array_items(sp->u.array); /* frees */
   sp[-1].u.float_number -= (FLOAT_TYPE)0.2;
   if (sp[-1].u.float_number<0.0)
      sp[-2].u.float_number-=sp[-1].u.float_number;
   image_make_hsv_color(3);
}

static void image_color_neon(INT32 args)
{
   pop_n_elems(args);
   image_color_hsvf(0);
   sp--;
   dmalloc_touch_svalue(sp);
   push_array_items(sp->u.array); /* frees */

   if (sp[-1].u.float_number==0.0 ||
       sp[-2].u.float_number==0.0)
   {
      if (sp[-1].u.float_number<0.5)
	 sp[-1].u.float_number=0.0;
      else
	 sp[-1].u.float_number=1.0;
   }
   else
   {
      sp[-1].u.float_number=1.0;
      sp[-2].u.float_number=1.0;
   }
   image_make_hsv_color(3);
}

static void image_color_dull(INT32 args)
{
   pop_n_elems(args);

   image_color_hsvf(0);
   sp--;
   dmalloc_touch_svalue(sp);
   push_array_items(sp->u.array); /* frees */

   if (sp[-2].u.float_number==0.0)
   {
      sp[-1].u.float_number -= (FLOAT_TYPE)0.2;
   }
   else
   {
      sp[-2].u.float_number -= (FLOAT_TYPE)0.2;
      sp[-1].u.float_number -= (FLOAT_TYPE)0.2;
   }
   image_make_hsv_color(3);
}

static void image_color_bright(INT32 args)
{
   pop_n_elems(args);
   image_color_hsvf(0);
   sp--;
   dmalloc_touch_svalue(sp);
   push_array_items(sp->u.array); /* frees */

   if (sp[-2].u.float_number==0.0)
   {
      sp[-1].u.float_number += (FLOAT_TYPE)0.2;
   }
   else
   {
      sp[-2].u.float_number += (FLOAT_TYPE)0.2;
      sp[-1].u.float_number += (FLOAT_TYPE)0.2;
   }
   image_make_hsv_color(3);
}


/*! @decl Image.Color.Color `*(float factor)
 *!
 *! Gives a new color with the red, green and blue values multiplied
 *! with @[factor]. The values are limited to the range 0 to 255.
 *!
 *! @seealso
 *!   @[`+]
 */
static void image_color_mult(INT32 args)
{
   FLOAT_TYPE x=0.0;
   get_all_args(NULL,args,"%f",&x);
   pop_n_elems(args);
   _image_make_rgb_color((int)(THIS->rgb.r*x),
			 (int)(THIS->rgb.g*x),
			 (int)(THIS->rgb.b*x));
}

int image_color_svalue(struct svalue *v,rgb_group *rgb)
{
   if (TYPEOF(*v) == T_OBJECT)
   {
      struct color_struct *cs=get_storage(v->u.object,image_color_program);

      if (cs)
      {
	 *rgb=cs->rgb;
	 return 1;
      }
   }
   else if (TYPEOF(*v) == T_ARRAY)
   {
      if (v->u.array->size==3 &&
	  TYPEOF(v->u.array->item[0]) == T_INT &&
	  TYPEOF(v->u.array->item[1]) == T_INT &&
	  TYPEOF(v->u.array->item[2]) == T_INT)
      {
	 rgb->r=(COLORTYPE)(v->u.array->item[0].u.integer);
	 rgb->g=(COLORTYPE)(v->u.array->item[1].u.integer);
	 rgb->b=(COLORTYPE)(v->u.array->item[2].u.integer);
	 return 1;
      }
   }
   else if (TYPEOF(*v) == T_STRING)
   {
      push_svalue(v);
      image_make_color(1);
      if (TYPEOF(sp[-1]) == T_OBJECT)
      {
	 struct color_struct *cs=get_storage(sp[-1].u.object,image_color_program);
	 *rgb=cs->rgb;
	 pop_stack();
	 return 1;
      }
      pop_stack();
   }
   return 0;
}

int image_color_arg(INT32 args,rgb_group *rgb)
{
   if (args>=0) return 0;
   return image_color_svalue(sp+args,rgb);
}


/*! @decl Image.Color.Color `+(Image.Color.Color other)
 *!
 *! Gives a new color with the red, green and blue values of the two
 *! colors added. The values are limited to 255.
 *!
 *! @seealso
 *!   @[`*]
 */
static void image_color_add(INT32 args)
{
   rgb_group rgb;

   if (!image_color_arg(-args,&rgb))
      SIMPLE_ARG_TYPE_ERROR("`+",1,"Image.Color");

   pop_n_elems(args);
   _image_make_rgb_color((int)(THIS->rgb.r+rgb.r),
			 (int)(THIS->rgb.g+rgb.g),
			 (int)(THIS->rgb.b+rgb.b));
}



static void image_get_color(INT32 args)
{
   struct svalue s;
   int n;
   static const char *callables[]={"light","dark","neon","dull","bright"};

   if (args!=1)
      Pike_error("Image.Color[]: illegal number of args.\n");

   if (!colors)
      make_colors();

   if (TYPEOF(sp[-1]) == T_STRING)
   {
      mapping_index_no_free(&s,colors,sp-1);
      if (TYPEOF(s) == T_OBJECT)
      {
	 pop_stack();
	 *(sp++)=s;
	 return;
      }
      else
	 free_svalue(&s);
   }

   if (TYPEOF(sp[-1]) == T_STRING &&
       sp[-1].u.string->size_shift==0)
   {
      if (sp[-1].u.string->len>=4 &&
	  sp[-1].u.string->str[0]=='#')
      {
	 /* #rgb, #rrggbb, #rrrgggbbb, etc */

	 size_t i = sp[-1].u.string->len-1, j, k;
	 unsigned INT32 rgb[3];
	 unsigned char *src=(unsigned char *)sp[-1].u.string->str+1;
	 if (!(i%3))
	 {
	    i/=3;
	    for (j=0; j<3; j++)
	    {
	       unsigned INT32 z=0;
	       for (k=0; k<i; k++)
	       {
                  if (hexdecode[*src]==16)
		  {
		     pop_stack();
		     push_undefined();
		     return;
		  }
                  z=z*16+hexdecode[*src],src++;
	       }
	       switch (i)
	       {
		  case 1: z=(z*0x11111111)>>(32-COLORLBITS); break;
		  case 2: z=(z*0x01010101)>>(32-COLORLBITS); break;
		  case 3: z=(z*0x00100100+(z>>8))>>(32-COLORLBITS); break;

		  case 4:
		  case 5:
		  case 6:
		  case 7:
		  case 8:
		     if (i*4<COLORLBITS)
			z=(z<<(COLORLBITS-i*4))+(z>>(i*8-COLORLBITS));
		     else
			z=z>>(i*4-COLORLBITS);
		     break;
	       }
	       rgb[j]=z;
	    }
	    pop_n_elems(args);
	    _image_make_rgbl_color((INT32)rgb[0],
				   (INT32)rgb[1],
				   (INT32)rgb[2]);
	    return;
	 }
      }
      if (sp[-1].u.string->len>=4 &&
	  sp[-1].u.string->str[0]=='@')
      {
	 /* @h,s,v; h=0..359, s,v=0..100 */
	 stack_dup();
	 push_static_text("@%f,%f,%f\n");
	 f_sscanf(2);
	 if (TYPEOF(sp[-1]) == T_ARRAY &&
	     sp[-1].u.array->size==3)
	 {
            FLOAT_TYPE h,s,v;
	    stack_swap();
	    pop_stack();
	    sp--;
	    dmalloc_touch_svalue(sp);
	    push_array_items(sp->u.array);
            get_all_args(NULL,3,"%f%f%f",&h,&s,&v);
	    pop_n_elems(3);
	    push_int((int)(h/360.0*256.0));
	    push_int((int)(s/100.0*255.4));
	    push_int((int)(v/100.0*255.4));
	    image_make_hsv_color(3);
	    return;
	 }
	 pop_stack();
      }
      if (sp[-1].u.string->len>=4 &&
	  sp[-1].u.string->str[0]=='%')
      {
	 /* @c,m,y,k; 0..100 */
	 stack_dup();
	 push_static_text("%%%f,%f,%f,%f\n");
	 f_sscanf(2);
	 if (TYPEOF(sp[-1]) == T_ARRAY &&
	     sp[-1].u.array->size==4)
	 {
	    stack_swap();
	    pop_stack();
	    sp--;
	    dmalloc_touch_svalue(sp);
	    push_array_items(sp->u.array);
	    image_make_cmyk_color(4);
	    return;
	 }
	 pop_stack();
      }
      {
         struct pike_string *str=sp[-1].u.string;
         ptrdiff_t pos=0;
         size_t nmods=0;
         unsigned char *mods=NULL;
         ONERROR err;

         for (;;)
         {
            ptrdiff_t rest=str->len-pos;
            if (pos && (size_t)rest<=max_color_name_len)
            {
               struct svalue *named;
               struct pike_string *name=
                  make_shared_binary_string(str->str+pos,rest);
               named=low_mapping_string_lookup(colors,name);
               free_string(name);
               if (named && TYPEOF(*named)==T_OBJECT)
                 break;
            }
            for (n=0; (size_t)n<sizeof(callables)/sizeof(callables[0]); n++)
               if (rest>(ptrdiff_t)strlen(callables[n]) &&
                   memcmp(str->str+pos,callables[n],strlen(callables[n]))==0)
                  break;
            if ((size_t)n==sizeof(callables)/sizeof(callables[0]))
              break;
            if (!mods)
            {
               /* Each modifier has at least four characters. */
               mods=xalloc(str->len/4+1);
               SET_ONERROR(err,free,mods);
            }
            mods[nmods++]=(unsigned char)n;
            pos+=strlen(callables[n]);
         }

         if (nmods)
         {
            push_string(string_slice(str,pos,str->len-pos));
            image_get_color(1);
            stack_swap();
            pop_stack();
            while (nmods-- && TYPEOF(sp[-1])==T_OBJECT)
            {
               safe_apply(sp[-1].u.object,callables[mods[nmods]],0);
               stack_swap();
               pop_stack();
            }
            CALL_AND_UNSET_ONERROR(err);
            return;
         }
      }
      if (sp[-1].u.string->len>=4 &&
	  sp[-1].u.string->str[0]=='g')
      {
	 /* greyx; x=0..99 */
	 stack_dup();
	 push_static_text("gr%*[ea]y%f\n");
	 f_sscanf(2);
	 if (TYPEOF(sp[-1]) == T_ARRAY &&
	     sp[-1].u.array->size==1)
	 {
	    double f;
	    f = sp[-1].u.array->item[0].u.float_number;
	    pop_stack();
	    pop_stack();
            push_int( (int)(255*f/100) );
                 /* grey100 is white, grey0 is black */
	    stack_dup();
	    stack_dup();
	    image_make_rgb_color(3);

	    return;
	 }
	 pop_stack();
      }
   }

   /* try other stuff here */

   pop_stack();
   push_undefined();
   return;
}

static void image_guess_color(INT32 args)
{
  check_all_args(NULL, args, BIT_STRING, 0);

   f_lower_case(1);
   push_static_text(" ");
   o_subtract();

   stack_dup();
   image_get_color(1);
   if (TYPEOF(sp[-1]) == T_OBJECT)
   {
      stack_swap();
      pop_stack();
      return;
   }
   pop_stack();
   push_static_text("#");
   stack_swap();
   f_add(2);

   image_get_color(1);
}

static void image_colors_index(INT32 args)
{
   struct svalue s;
   object_index_no_free2(&s, THISOBJ, 0, sp-1);
   if (TYPEOF(s) != T_INT)
   {
      pop_stack();
      *(sp++)=s;
      return;
   }
   image_get_color(args);
}

static void image_make_color(INT32 args)
{
   if (args==1 && TYPEOF(sp[-args]) == T_STRING)
   {
      image_get_color(args);
      return;
   }
   image_make_rgb_color(args);
}


/*! @endclass
 */

/*! @decl object guess(string color)
 *!
 *! This is equivalent to
 *! @tt{@[Image.Color](lower_case(str)-" ")@},
 *! and tries the color with a prepending '#' if no
 *! corresponding color is found.
 *!
 *! @returns
 *!   a color object or zero_type
 */

/*! @decl object rgb(int red, int green, int blue)
 *! @decl object hsv(int hue, int saturation, int value)
 *! @decl object cmyk(float c,float m,float y,float k)
 *! @decl object greylevel(int level)
 *! @decl object html(string html_color)
 *!
 *! Creates a new color object from given red, green and blue,
 *! hue, saturation and value, or greylevel, in color value range.
 *! It could also be created from @i{cmyk@} values in percent.
 *!
 *! The @[html]() method only understands the HTML color names,
 *! or the @tt{#rrggbb@} form. It is case insensitive.
 *!
 *! @returns
 *!   the created object.
 *!
 *! @note
 *!   @[html]() returns zero_type if given a string it can't
 *!   parse as a color.
 */

static void _image_make_rgbl_color(INT32 r,INT32 g,INT32 b)
{
   struct color_struct *cs;

   if (r<0) r=0; else if (r>COLORLMAX) r=COLORLMAX; /* >=2^31? no way... */
   if (g<0) g=0; else if (g>COLORLMAX) g=COLORLMAX;
   if (b<0) b=0; else if (b>COLORLMAX) b=COLORLMAX;

   push_object(clone_object(image_color_program,0));

   cs=get_storage(sp[-1].u.object,image_color_program);

   cs->rgbl.r=(INT32)r;
   cs->rgbl.g=(INT32)g;
   cs->rgbl.b=(INT32)b;
   RGBL_TO_RGB(cs->rgb,cs->rgbl);
}

static void image_color__encode( INT32 UNUSED(args) )
{
    push_int( THIS->rgbl.r );
    push_int( THIS->rgbl.g );
    push_int( THIS->rgbl.b );
    f_aggregate( 3 );
}

static void image_color__decode( INT32 UNUSED(args) )
{
    struct svalue *a;
    if( TYPEOF(Pike_sp[-1]) != PIKE_T_ARRAY || Pike_sp[-1].u.array->size != 3 )
	Pike_error("Illegal argument to _decode\n");
    a=Pike_sp[-1].u.array->item;
    THIS->rgbl.r = a[0].u.integer;
    THIS->rgbl.g = a[1].u.integer;
    THIS->rgbl.b = a[2].u.integer;
    RGBL_TO_RGB(THIS->rgb,THIS->rgbl);
    pop_stack();
}

static void _image_make_rgbf_color(double r, double g, double b)
{
#define FOO(X) FLOAT_TO_COLORL((X)<0.0?0.0:(X)>1.0?1.0:(X))
   _image_make_rgbl_color(FOO(r),FOO(g),FOO(b));
#undef FOO
}

void _image_make_rgb_color(INT32 r,INT32 g,INT32 b)
{
   struct color_struct *cs;

   if (r<0) r=0; else if (r>COLORMAX) r=COLORMAX;
   if (g<0) g=0; else if (g>COLORMAX) g=COLORMAX;
   if (b<0) b=0; else if (b>COLORMAX) b=COLORMAX;

   push_object(clone_object(image_color_program,0));

   cs=get_storage(sp[-1].u.object,image_color_program);

   cs->rgb.r=(COLORTYPE)r;
   cs->rgb.g=(COLORTYPE)g;
   cs->rgb.b=(COLORTYPE)b;
   RGB_TO_RGBL(cs->rgbl,cs->rgb);
}

static void image_make_rgb_color(INT32 args)
{
   INT_TYPE r=0,g=0,b=0;

   if( args==1 && TYPEOF(sp[-1]) == T_INT )
   {
     r = sp[-1].u.integer;
     b = r & 0xff;
     r >>= 8;
     g = r & 0xff;
     r >>= 8;
     r &= 0xff;
   }
   else
     get_all_args(NULL,args,"%i%i%i",&r,&g,&b);

   _image_make_rgb_color(r,g,b);
}

static void image_make_hsv_color(INT32 args)
{
   FLOAT_TYPE h,s,v;
   FLOAT_TYPE r=0,g=0,b=0; /* to avoid warning */

   if (args && TYPEOF(sp[-args]) == T_INT)
   {
      INT_TYPE hi,si,vi;
      get_all_args(NULL,args,"%i%i%i",&hi,&si,&vi);
      pop_n_elems(args);

      if (hi<0) hi=(hi%COLORMAX)+COLORMAX;
      else if (hi>COLORMAX) hi%=COLORMAX; /* repeating */
      if (si<0) si=0; else if (si>COLORMAX) si=COLORMAX;
      if (vi<0) vi=0; else if (vi>COLORMAX) vi=COLORMAX;

      h = (hi/((double)COLORMAX))*(360.0/60.0);
      s = si/((double)COLORMAX);
      v = vi/((double)COLORMAX);
   }
   else
   {
      get_all_args(NULL,args,"%f%f%f",&h,&s,&v);
      pop_n_elems(args);
      if (h<0) h = 360 + h - (((int)h/360)*360);
      if (h>360.0) h -= (((int)h/360)*360);
      h/=60;
   }

   if(s==0.0)
   {
      r = g = b = v;
   } else {
#define i floor(h)
#define f (h-i)
#define p ((FLOAT_TYPE)(v * (1 - s)))
#define q ((FLOAT_TYPE)(v * (1 - (s * f))))
#define t ((FLOAT_TYPE)(v * (1 - (s * (1 -f)))))
      switch((int)i)
      {
         case 6: /* 360 degrees. Same as 0.. */
	 case 0: r = v;	 g = t;	 b = p;	 break;
	 case 1: r = q;	 g = v;	 b = p;	 break;
	 case 2: r = p;  g = v;	 b = t;	 break;
	 case 3: r = p;	 g = q;	 b = v;	 break;
	 case 4: r = t;	 g = p;	 b = v;	 break;
	 case 5: r = v;	 g = p;	 b = q;	 break;
	 default: Pike_error("internal error (hue=%d <= hsv[%"PRINTPIKEFLOAT"f,"
			     "%"PRINTPIKEFLOAT"f,%"PRINTPIKEFLOAT"f])\n",
                             (int)i, h, s, v);
      }
   }
#undef i
#undef f
#undef p
#undef q
#undef t

   _image_make_rgbf_color(r,g,b);
}

static void image_make_cmyk_color(INT32 args)
{
   FLOAT_TYPE c,m,y,k,r,g,b;
   get_all_args(NULL,args,"%F%F%F%F",&c,&m,&y,&k);
   pop_n_elems(args);

   r=100-(c+k);
   g=100-(m+k);
   b=100-(y+k);

   _image_make_rgbf_color(r*0.01,g*0.01,b*0.01);
}

static void image_make_greylevel_color(INT32 args)
{
   INT_TYPE i;

   get_all_args(NULL,args,"%i",&i);
   pop_n_elems(args);

   _image_make_rgb_color(i,i,i);
}

static void image_make_html_color(INT32 args)
{
   int i;
   check_all_args(NULL, args, BIT_STRING, 0);

   f_lower_case(1);
   for (i=0; (size_t)i<sizeof(html_color)/sizeof(html_color[0]); i++)
      if (html_color[i].pname==sp[-1].u.string)
      {
	 _image_make_rgb_color(html_color[i].r,
			       html_color[i].g,
			       html_color[i].b);
	 return;
      }

   if (sp[-1].u.string->len>0 &&
       sp[-1].u.string->str[0]=='#')
      image_get_color(1);
   else
   {
      push_static_text("#");
      stack_swap();
      f_add(2);
      image_get_color(1);
   }
}

/*! @decl array(string) _indices()
 *! @decl array(object) _values()
 *!
 *! (ie as @tt{indices(Image.Color)@} or @tt{values(Image.Color)@})
 *! @tt{indices@} gives a list of all the known color names,
 *! @tt{values@} gives their corresponding objects.
 *!
 *! @seealso
 *!   @[Image.Color]
 */

static void image_colors_indices(INT32 args)
{
   pop_n_elems(args);
   if (!colors) make_colors();
   ref_push_mapping(colors);
   f_indices(1);
}

static void image_colors_values(INT32 args)
{
   pop_n_elems(args);
   if (!colors) make_colors();
   ref_push_mapping(colors);
   f_values(1);
}

void init_image_colors(void)
{
   str_r=make_shared_string("r");
   str_g=make_shared_string("g");
   str_b=make_shared_string("b");
   str_h=make_shared_string("h");
   str_s=make_shared_string("s");
   str_v=make_shared_string("v");

   no_name=make_shared_string("");

   /* make color object program */

   start_new_program();

   ADD_STORAGE(struct color_struct);
#ifdef PIKE_NULL_IS_SPECIAL
   set_init_callback(init_color_struct);
#endif
   set_exit_callback(exit_color_struct);

   /* color info methods */

   ADD_FUNCTION("cast",image_color_cast,tFunc(tStr,tOr(tArray,tStr)),ID_PROTECTED);
   ADD_FUNCTION("_sprintf",image_color__sprintf,
                tFunc(tInt tMap(tStr,tMix),tOr(tStr, tZero)),0);
   ADD_FUNCTION("`[]",image_color_index,tFunc(tOr(tStr,tInt),tOr(tInt,tFunction)),0);
   ADD_FUNCTION("`->",image_color_index,tFunc(tOr(tStr,tInt),tOr(tInt,tFunction)),0);
   ADD_FUNCTION("`==",image_color_equal,
                tFunc(tOr4(tObjImpl_IMAGE_COLOR_COLOR,tInt,tArr(tInt),tStr),
                      tInt),0);
   ADD_FUNCTION("__hash",image_color___hash,tFunc(tNone,tInt),0);

   ADD_FUNCTION("_encode", image_color__encode,tFunc(tNone,tArr(tInt)),0);
   ADD_FUNCTION("_decode", image_color__decode,tFunc(tInt,tVoid),0);

   ADD_FUNCTION("name",image_color_name,tFunc(tNone,tStr),0);
   ADD_FUNCTION("hex",image_color_hex,tFunc(tNone,tStr),0);
   ADD_FUNCTION("html",image_color_html,tFunc(tNone,tStr),0);

   ADD_FUNCTION("bits",image_color_bits,tFunc(tInt tInt tInt tInt tInt tInt,tInt),0);
   ADD_FUNCTION("rgb",image_color_rgb,tFunc(tNone,tArr(tInt)),0);
   ADD_FUNCTION("rgbf",image_color_rgbf,tFunc(tNone,tArr(tFlt)),0);
   ADD_FUNCTION("hsv",image_color_hsv,tFunc(tNone,tArr(tInt)),0);
   ADD_FUNCTION("hsvf",image_color_hsvf,tFunc(tNone,tArr(tFlt)),0);
   ADD_FUNCTION("cmyk",image_color_cmyk,tFunc(tNone,tArr(tFlt)),0);
   ADD_FUNCTION("greylevel",image_color_greylevel,tOr(tFunc(tNone,tInt),
                                                      tFunc(tInt tInt tInt,tInt)),0);

   /* color conversion methods */

   ADD_FUNCTION("grey",image_color_grey,
		tOr(tFunc(tNone,tObjIs_IMAGE_COLOR_COLOR),
		    tFunc(tInt tInt tInt,tObjIs_IMAGE_COLOR_COLOR)),0);

   ADD_FUNCTION("light",image_color_light,tFunc(tNone,tObjIs_IMAGE_COLOR_COLOR),0);
   ADD_FUNCTION("dark",image_color_dark,tFunc(tNone,tObjIs_IMAGE_COLOR_COLOR),0);
   ADD_FUNCTION("neon",image_color_neon,tFunc(tNone,tObjIs_IMAGE_COLOR_COLOR),0);
   ADD_FUNCTION("bright",image_color_bright,tFunc(tNone,tObjIs_IMAGE_COLOR_COLOR),0);
   ADD_FUNCTION("dull",image_color_dull,tFunc(tNone,tObjIs_IMAGE_COLOR_COLOR),0);

   ADD_FUNCTION("`*",image_color_mult,tFunc(tFlt,tObjIs_IMAGE_COLOR_COLOR),0);
   ADD_FUNCTION("`+",image_color_add,tFunc(tObjImpl_IMAGE_COLOR_COLOR,
					   tObjIs_IMAGE_COLOR_COLOR),0);

   image_color_program=end_program();
   image_color_program->flags |=
     PROGRAM_CONSTANT |
     PROGRAM_NO_EXPLICIT_DESTRUCT ;

   PIKE_MODULE_EXPORT(Image, image_color_program);

   /* this is the Image.Color stuff */

   ADD_FUNCTION("`[]",image_colors_index,
                tFunc(tStr,tOr(tObjIs_IMAGE_COLOR_COLOR,tZero)),0);
   ADD_FUNCTION("`()",image_make_color,
                tOr3(tFunc(tStr,tOr(tObjIs_IMAGE_COLOR_COLOR,tZero)),
                     tFunc(tInt,tObjIs_IMAGE_COLOR_COLOR),
                     tFunc(tInt tInt tInt,tObjIs_IMAGE_COLOR_COLOR)),0);
   ADD_FUNCTION("rgb",image_make_rgb_color,
                tOr(tFunc(tInt,tObjIs_IMAGE_COLOR_COLOR),
                    tFunc(tInt tInt tInt,tObjIs_IMAGE_COLOR_COLOR)),0);
   ADD_FUNCTION("hsv",image_make_hsv_color,
                tOr(tFunc(tInt tInt tInt,tObjIs_IMAGE_COLOR_COLOR),
                    tFunc(tFlt tFlt tFlt,tObjIs_IMAGE_COLOR_COLOR)),0);
   ADD_FUNCTION("cmyk",image_make_cmyk_color,tFunc(tOr(tInt,tFlt)
                                                   tOr(tInt,tFlt)
                                                   tOr(tInt,tFlt)
                                                   tOr(tInt,tFlt),
                                                   tObjIs_IMAGE_COLOR_COLOR), 0);
   ADD_FUNCTION("html",image_make_html_color,
                tFunc(tStr,tOr(tObjIs_IMAGE_COLOR_COLOR,tZero)),0);
   ADD_FUNCTION("guess",image_guess_color,
                tFunc(tStr,tOr(tObjIs_IMAGE_COLOR_COLOR,tZero)),0);
   ADD_FUNCTION("greylevel",image_make_greylevel_color,
                tFunc(tInt,tObjIs_IMAGE_COLOR_COLOR),0);
   ADD_FUNCTION("_indices",image_colors_indices,
                tFunc(tNone,tArr(tStr)),0);
   ADD_FUNCTION("_values",image_colors_values,
                tFunc(tNone,tArr(tObjIs_IMAGE_COLOR_COLOR)),0);

   image_color_program->id = PROG_IMAGE_COLOR_COLOR_ID;

   add_program_constant("Color",image_color_program,0);
}

void exit_image_colors(void)
{
   free_program(image_color_program);
   if (colors)
   {
      int i;

      free_mapping(colors);
      free_object(colortable);
      free_array(colornames);

      colors=NULL;
      colortable=NULL;
      colornames=NULL;

      for (i=0; (size_t)i<sizeof(html_color)/sizeof(html_color[0]); i++)
	 free_string(html_color[i].pname);
   }
   free_string(str_r);
   free_string(str_g);
   free_string(str_b);
   free_string(str_h);
   free_string(str_s);
   free_string(str_v);

   free_string(no_name);
}

/*! @endmodule
 */

/*! @endmodule
 */
