/* -*- mode: C; c-basic-offset: 3; -*-
|| This file is part of Pike. For copyright information see COPYRIGHT.
|| Pike is distributed under GPL, LGPL and MPL. See the file COPYING
|| for more information.
*/

/*! @module Image
 */

/*! @class Image
 */

#include "global.h"

#include <math.h>
#include <ctype.h>

#include "pike_macros.h"
#include "object.h"
#include "interpret.h"
#include "svalue.h"
#include "pike_error.h"
#include "pike_threads.h"
#include "builtin_functions.h"

#include "image.h"
#include "image_machine.h"
#include "assembly.h"


#define sp Pike_sp

extern struct program *image_program;
#ifdef THIS
#undef THIS
#endif
#define THIS ((struct image *)(Pike_fp->current_storage))
#define THISOBJ (Pike_fp->current_object)

#define STANDARD_OPERATOR_HEADER(what)					\
   struct object *o;							\
   struct image *img,*oper;					        \
   rgb_group *s1,*s2,*d;						\
   rgbl_group rgb;							\
   rgb_group trgb;                                                      \
   INT32 i;								\
									\
   CHECK_INIT();                                                        \
									\
   if (args && TYPEOF(sp[-args]) == T_INT)				\
   {									\
      rgb.r=sp[-args].u.integer;					\
      rgb.g=sp[-args].u.integer;					\
      rgb.b=sp[-args].u.integer;					\
      oper=NULL;							\
   }									\
   else if (args && TYPEOF(sp[-args]) == T_FLOAT)			\
   {									\
     rgb.r=(int)(255*sp[-args].u.float_number);                         \
     rgb.g=(int)(255*sp[-args].u.float_number);                         \
     rgb.b=(int)(255*sp[-args].u.float_number);                         \
     oper=NULL;                                                         \
   }									\
   else if (args && (TYPEOF(sp[-args]) == T_ARRAY ||			\
		     TYPEOF(sp[-args]) == T_OBJECT ||			\
		     TYPEOF(sp[-args]) == T_STRING) &&			\
            image_color_arg(-args,&trgb))				\
   {									\
      rgb.r=trgb.r; rgb.g=trgb.g; rgb.b=trgb.b; 			\
      oper=NULL;							\
   }									\
   else									\
   {									\
      if (args<1 || TYPEOF(sp[-args]) != T_OBJECT			\
          || !sp[-args].u.object					\
          || sp[-args].u.object->prog!=image_program)			\
         Pike_error("illegal arguments to "what".\n");			\
									\
      oper=(struct image*)sp[-args].u.object->storage;			\
      if (!oper->img) Pike_error("no image (operand)\n");		\
      if (oper->xsize!=THIS->xsize					\
          || oper->ysize!=THIS->ysize)					\
         Pike_error("operands differ in size.\n");                       \
      rgb.r=rgb.b=rgb.g=0;    /*silence warning,hyperminimal suboptimization..*/ \
   }									\
									\
   push_int(THIS->xsize);						\
   push_int(THIS->ysize);						\
   o=clone_object(image_program,2);					\
   img=(struct image*)o->storage;					\
   if (!img->img) { free_object(o); Pike_error("out of memory\n"); }	\
									\
   s1=THIS->img;							\
   if (oper) s2=oper->img; else s2=NULL;				\
   d=img->img;								\
									\
   i=img->xsize*img->ysize;						\
   IMAGE_THREADS_ALLOW();							\
   if (oper)


/*! @decl object `-(object operand)
 *! @decl object `-(array(int) color)
 *! @decl object `-(int|float value)
 *!
 *! makes a new image out of the (absolute) difference
 *!
 *! @param operand
 *!   the other image to compare with;
 *!   the images must have the same size.
 *!
 *! @param color
 *!   an array in format ({r,g,b}), this is equal
 *!   to using an uniform-colored image.
 *!
 *! @param value
 *!   equal to ({value,value,value}).
 *!   A float is multiplied with 255 first.
 *!
 *! @returns
 *!   the new image object
 *!
 *! @seealso
 *!   @[`+], @[`|], @[`&], @[`*], @[Image.Layer], @[min], @[max], @[`==]
 */

void image_operator_minus(INT32 args)
{
STANDARD_OPERATOR_HEADER("`-")
   while (i--)
   {
      d->r=absdiff(s1->r,s2->r);
      d->g=absdiff(s1->g,s2->g);
      d->b=absdiff(s1->b,s2->b);
      s1++; s2++; d++;
   }
   else
   while (i--)
   {
      d->r=absdiff(s1->r,rgb.r);
      d->g=absdiff(s1->g,rgb.g);
      d->b=absdiff(s1->b,rgb.b);
      s1++; d++;
   }
   IMAGE_THREADS_DISALLOW();
   pop_n_elems(args);
   push_object(o);
}

/*! @decl object `+(object operand)
 *! @decl object `+(array(int) color)
 *! @decl object `+(int|float value)
 *!
 *! adds two images; values are truncated at 255.
 *!
 *! @param operand
 *!   the image which to add.
 *!
 *! @param color
 *!   an array in format ({r,g,b}), this is equal
 *!   to using an uniform-colored image.
 *!
 *! @param value
 *!   equal to ({value,value,value}).
 *!   A float is multiplied with 255 first.
 *!
 *! @returns
 *!   the new image object
 *!
 *! @seealso
 *!   @[`-], @[`|], @[`&], @[`*], @[Image.Layer]
 */

void image_operator_plus(INT32 args)
{
STANDARD_OPERATOR_HEADER("`+")
   {
#ifdef ASSEMBLY_OK
     if( image_cpuid & IMAGE_MMX )
     {
       int nleft;
       image_add_buffers_mmx_x86asm( d, s1, s2, (i*3)/8 );
       nleft = (i*3)%8;
       for( ; nleft; nleft-- )
         ((unsigned char *)d)[i * 3 - nleft] =
                    MINIMUM((((unsigned char *)s1)[i * 3 - nleft] +
                             ((unsigned char *)s2)[i * 3 - nleft]), 255 );
     } else
#endif
     while (i--)
     {
       d->r=MINIMUM(s1->r+s2->r,255);
       d->g=MINIMUM(s1->g+s2->g,255);
       d->b=MINIMUM(s1->b+s2->b,255);
       s1++; s2++; d++;
     }
   }
   else
   {
#ifdef ASSEMBLY_OK
     if( image_cpuid & IMAGE_MMX )
     {
       if( (rgb.r >= 0) && (rgb.g >= 0) && (rgb.b >= 0) )
       {
         if( rgb.r > 255 )   rgb.r = 255;
         if( rgb.g > 255 )   rgb.g = 255;
         if( rgb.b > 255 )   rgb.b = 255;
         image_add_buffer_mmx_x86asm( d,s1,i/4,RGB2ASMCOL(rgb) );
       } else  if( (rgb.r < 0) && (rgb.g < 0) && (rgb.b < 0) ) {
         rgb.r = -rgb.r;
         rgb.g = -rgb.g;
         rgb.b = -rgb.b;
         if( rgb.r > 255 )   rgb.r = 255;
         if( rgb.g > 255 )   rgb.g = 255;
         if( rgb.b > 255 )   rgb.b = 255;
         image_sub_buffer_mmx_x86asm( d,s1,i/4,RGB2ASMCOL(rgb) );
       }
       d += i;  s1 += i;
       i = i%4;
       d -= i;  s1 -= i;
     }
#endif
     while (i--)
     {
       d->r=MAXIMUM(MINIMUM(s1->r+rgb.r,255),0);
       d->g=MAXIMUM(MINIMUM(s1->g+rgb.g,255),0);
       d->b=MAXIMUM(MINIMUM(s1->b+rgb.b,255),0);
       s1++; d++;
     }
   }
   IMAGE_THREADS_DISALLOW();
   pop_n_elems(args);
   push_object(o);
}

/*! @decl object `*(object operand)
 *! @decl object `*(array(int) color)
 *! @decl object `*(int value)
 *! @decl object `*(float value)
 *!
 *! Multiplies pixel values and creates a new image.
 *! This can be useful to lower the values of an image,
 *! making it greyer, for instance:
 *!
 *! @pre{image=image*128+64;@}
 *!
 *! @param operand
 *!   the other image to multiply with;
 *!   the images must have the same size.
 *!
 *! @param color
 *!   an array in format ({r,g,b}), this is equal
 *!   to using an uniform-colored image.
 *!
 *! @param value
 *!   equal to ({value,value,value}).
 *!   A float is multiplied with 255 first.
 *!
 *! @returns
 *!   the new image object
 *!
 *! @seealso
 *!   @[`-], @[`+], @[`|], @[`&], @[Image.Layer]
 */

void image_operator_multiply(INT32 args)
{
   double q=1/255.0;
STANDARD_OPERATOR_HEADER("`*")
  {
#if 0
#ifdef ASSEMBLY_OK
     if( image_cpuid & IMAGE_MMX )
     {
       int nleft;
       image_mult_buffers_mmx_x86asm( d,s1,s2,(i*3)/4 );
       nleft =  (i*3)%4;
       for( ; nleft; nleft-- )
         ((unsigned char *)d)[i-nleft-1]  =
                    (((unsigned char *)s1)[i-nleft-1] *
                     ((unsigned char *)s2)[i-nleft-1]) / 255;
     } else
#endif
#endif
     while (i--)
     {
        d->r=(s1->r * s2->r) / 255;
        d->g=(s1->g * s2->g) / 255;
        d->b=(s1->b * s2->b) / 255;
        s1++; s2++; d++;
     }
  }
   else if( (rgb.r < 256) &&
            (rgb.g < 256) &&
            (rgb.b < 256) )
   {
#if 0
#ifdef ASSEMBLY_OK
     /* there is some overhead in setting this up */
     if( (image_cpuid & IMAGE_MMX) && (i>40) )
     {
       image_mult_buffer_mmx_x86asm( d,s1,i/4,RGB2ASMCOL(rgb) );
       d += i;  s1 += i;
       i = i%4;
       d -= i;  s1 -= i;
     }
#endif
#endif
     while (i--)
     {
       d->r=(s1->r * rgb.r) / 255;
       d->g=(s1->g * rgb.g) / 255;
       d->b=(s1->b * rgb.b) / 255;
       s1++; d++;
     }
   }
   else
   {
     while (i--)
     {
       int r, g, b;
       r = (s1->r * rgb.r) / 255;
       g = (s1->g * rgb.g) / 255;
       b = (s1->b * rgb.b) / 255;
       d->r=MINIMUM(r,255);
       d->g=MINIMUM(g,255);
       d->b=MINIMUM(b,255);
       s1++; d++;
     }
   }
   IMAGE_THREADS_DISALLOW();
   pop_n_elems(args);
   push_object(o);
}

/*! @decl object `/(object operand)
 *! @decl object `/(Color color)
 *! @decl object `/(int|float value)
 *! @decl object `%(object operand)
 *! @decl object `%(Color color)
 *! @decl object `%(int|float value)
 *!
 *! Divides pixel values and creates a new image from the result or
 *! the rest.
 *!
 *! @param operand
 *!   the other image to divide with;
 *!   the images must have the same size.
 *!
 *! @param color
 *! @param value
 *!   if specified as color or value, it will act as a whole
 *!   image of that color (or value).
 *!
 *!   For `% a float is multiplied with 255 first.
 *!
 *! @returns
 *!   the new image object
 *!
 *! @note
 *!   For the object and Color overloads, divide is really not a/b
 *!   but a/((b+1)/255). The int|float value overload of `/ instead
 *!   divides by multiplying with the reciprocal (a*(1.0/b)), and does
 *!   not have this quantization.
 *!   Division with the integer or float zero throws an error.
 *!
 *!   It isn't possible to do a modulo 256 with an image or a color,
 *!   since their values are at most 255. Modulo zero is treated as
 *!   modulo 1, ie gives 0.
 *!
 *! @seealso
 *!   @[`-], @[`+], @[`|], @[`&], @[`*], @[Image.Layer]
 */

void image_operator_rest(INT32 args)
{
   double q=1/255.0;
STANDARD_OPERATOR_HEADER("`%%")
   while (i--)
   {
      d->r=s1->r%(s2->r?s2->r:1);
      d->g=s1->g%(s2->g?s2->g:1);
      d->b=s1->b%(s2->b?s2->b:1);
      s1++; s2++; d++;
   }
   else
   while (i--)
   {
      d->r=s1->r%(rgb.r?rgb.r:1);
      d->g=s1->g%(rgb.g?rgb.g:1);
      d->b=s1->b%(rgb.b?rgb.b:1);
      s1++; d++;
   }
   IMAGE_THREADS_DISALLOW();
   pop_n_elems(args);
   push_object(o);
}

void image_operator_divide(INT32 args)
{

  if( args == 1 &&
      (TYPEOF(Pike_sp[-1]) == T_INT ||
       TYPEOF(Pike_sp[-1]) == T_FLOAT ) )
  {
    extern void f_divide( int x );
    /* Major optimization for this not totally uncommon case. Perhaps
       not 100% correct (10/3.0 != 10*(1.0/3.0) when operating with 32
       bit floats), but more than good enough.

       Also, mult has MMX optimizations, while divide does not.
    */
    push_float( 1.0 );
    stack_swap();
    f_divide( 2 );
    image_operator_multiply( 1 );
    return;
  }
  else
  {
    double q=1/255.0;
    STANDARD_OPERATOR_HEADER("`/")
      while (i--)
      {
	d->r=testrange(floor(s1->r/(q*(s2->r+1))+0.5));
	d->g=testrange(floor(s1->g/(q*(s2->g+1))+0.5));
	d->b=testrange(floor(s1->b/(q*(s2->b+1))+0.5));
	s1++; s2++; d++;
      }
    else
      while (i--)
      {
	d->r=testrange(floor(s1->r/(q*(rgb.r+1))+0.5));
	d->g=testrange(floor(s1->g/(q*(rgb.g+1))+0.5));
	d->b=testrange(floor(s1->b/(q*(rgb.b+1))+0.5));
	s1++; d++;
      }
    IMAGE_THREADS_DISALLOW();
    pop_n_elems(args);
    push_object(o);
  }
}


/*! @decl object `|(object operand)
 *! @decl object `|(array(int) color)
 *! @decl object `|(int|float value)
 *!
 *! makes a new image out of the maximum pixels values
 *!
 *! @param operand
 *!   the other image to compare with;
 *!   the images must have the same size.
 *!
 *! @param color
 *!   an array in format ({r,g,b}), this is equal
 *!   to using an uniform-colored image.
 *!
 *! @param value
 *!   equal to ({value,value,value}).
 *!   A float is multiplied with 255 first.
 *!
 *! @returns
 *!   the new image object
 *!
 *! @seealso
 *!   @[`-], @[`+], @[`&], @[`*], @[Image.Layer]
 */

void image_operator_maximum(INT32 args)
{
STANDARD_OPERATOR_HEADER("`| 'maximum'")
   while (i--)
   {
      d->r=MAXIMUM(s1->r,s2->r);
      d->g=MAXIMUM(s1->g,s2->g);
      d->b=MAXIMUM(s1->b,s2->b);
      s1++; s2++; d++;
   }
   else
   while (i--)
   {
      d->r=MAXIMUM(s1->r,rgb.r);
      d->g=MAXIMUM(s1->g,rgb.g);
      d->b=MAXIMUM(s1->b,rgb.b);
      s1++; s2++; d++;
   }
   IMAGE_THREADS_DISALLOW();
   pop_n_elems(args);
   push_object(o);
}

/*! @decl object `&(object operand)
 *! @decl object `&(array(int) color)
 *! @decl object `&(int|float value)
 *!
 *! makes a new image out of the minimum pixels values
 *!
 *! @param operand
 *!   the other image to compare with;
 *!   the images must have the same size.
 *!
 *! @param color
 *!   an array in format ({r,g,b}), this is equal
 *!   to using an uniform-colored image.
 *!
 *! @param value
 *!   equal to ({value,value,value}).
 *!   A float is multiplied with 255 first.
 *!
 *! @returns
 *!   the new image object
 *!
 *! @seealso
 *!   @[`-], @[`+], @[`|], @[`*], @[Image.Layer]
 */

void image_operator_minimum(INT32 args)
{
STANDARD_OPERATOR_HEADER("`& 'minimum'")
   while (i--)
   {
      d->r=MINIMUM(s1->r,s2->r);
      d->g=MINIMUM(s1->g,s2->g);
      d->b=MINIMUM(s1->b,s2->b);
      s1++; s2++; d++;
   }
   else
   while (i--)
   {
      d->r=MINIMUM(s1->r,rgb.r);
      d->g=MINIMUM(s1->g,rgb.g);
      d->b=MINIMUM(s1->b,rgb.b);
      s1++; d++;
   }
   IMAGE_THREADS_DISALLOW();
   pop_n_elems(args);
   push_object(o);
}


/*! @decl int `==(object operand)
 *! @decl int `==(array(int) color)
 *! @decl int `==(int value)
 *! @decl int `<(object operand)
 *! @decl int `<(array(int) color)
 *! @decl int `<(int value)
 *! @decl int `>(object operand)
 *! @decl int `>(array(int) color)
 *! @decl int `>(int value)
 *!
 *! Compares an image with another image or a color.
 *!
 *! Comparison is strict and on pixel-by-pixel basis.
 *! (Means if not all pixel r,g,b values are
 *! correct compared with the corresponding
 *! pixel values, 0 is returned.)
 *!
 *! @param operand
 *!   the other image to compare with;
 *!   the images must have the same size.
 *!
 *! @param color
 *!   an array in format ({r,g,b}), this is equal
 *!   to using an uniform-colored image.
 *!
 *! @param value
 *!   equal to ({value,value,value}).
 *!
 *! @returns
 *!   true (1) or false (0).
 *!
 *! @note
 *!   `< or `> on empty ("no image") image objects or images
 *!   with different size will result in an error.
 *!   `== is always true on two empty image objects and
 *!   always false if one and only one of the image objects
 *!   is empty or the images differs in size.
 *!
 *!   a>=b and a<=b between objects is equal to !(a<b) and !(a>b),
 *!   which may not be what you want (since both < and > can return
 *!   false, comparing the same images).
 *!
 *!   A color object can't be used here: `== is always false, and `<
 *!   and `> throw an error.
 *!
 *! @seealso
 *!   @[`-], @[`+], @[`|], @[`*], @[`&]
 */

void image_operator_equal(INT32 args)
{
   struct image *oper = NULL;
   rgb_group *s1,*s2,rgb;
   INT32 i;
   int res=1;

   if (args!=1)
     SIMPLE_WRONG_NUM_ARGS_ERROR ("`==", 1);

   if (TYPEOF(sp[-args]) == T_INT)
   {
      rgb.r=sp[-args].u.integer;
      rgb.g=sp[-args].u.integer;
      rgb.b=sp[-args].u.integer;
      oper=NULL;
      if (!THIS->img)
      {
	 pop_n_elems(args);
	 push_int(1); /* no image has all colors */
	 return;
      }
   }
   else if (TYPEOF(sp[-args]) == T_ARRAY
       && sp[-args].u.array->size>=3
       && TYPEOF(sp[-args].u.array->item[0]) == T_INT
       && TYPEOF(sp[-args].u.array->item[1]) == T_INT
       && TYPEOF(sp[-args].u.array->item[2]) == T_INT)
   {
      rgb.r=sp[-args].u.array->item[0].u.integer;
      rgb.g=sp[-args].u.array->item[1].u.integer;
      rgb.b=sp[-args].u.array->item[2].u.integer;
      oper=NULL;
      if (!THIS->img)
      {
	 pop_n_elems(args);
	 push_int(1); /* no image has all colors */
	 return;
      }
   }
   else
   {
      if (TYPEOF(sp[-args]) != T_OBJECT
       || !(oper=get_storage(sp[-args].u.object,image_program))) {
	/* `== must be able to compare anything with anything -
	 * shouldn't throw an error here. */
	pop_n_elems (args);
	push_int (0);
	return;
      }

      if (!oper->img || !THIS->img)
      {
	 pop_n_elems(args);
	 push_int(oper->img == THIS->img); /* 1 if NULL == NULL */
	 return;
      }
      if (oper->xsize!=THIS->xsize
          || oper->ysize!=THIS->ysize)
      {
	 pop_n_elems(args);
	 push_int(0);
	 return;
      }
      /* silence warning.. */
      rgb.r = rgb.g = rgb.b = 0;
   }

   s1=THIS->img;
   if (oper) s2=oper->img; else s2=NULL;

   if (s1==s2)
   {
      pop_n_elems(args);
      push_int(1);
      return; /* same image is equal */
   }

   i=THIS->xsize*THIS->ysize;
   IMAGE_THREADS_ALLOW();
   if (s2)
      while (i--)
      {
	 if (s1->r!=s2->r || s1->g!=s2->g || s1->b!=s2->b) { res=0; break; }
	 s1++; s2++;
      }
   else
      while (i--)
      {
	 if (s1->r!=rgb.r || s1->g!=rgb.g || s1->b!=rgb.b) { res=0; break; }
	 s1++;
      }
   IMAGE_THREADS_DISALLOW();
   pop_n_elems(args);
   push_int(res);
}

void image_operator_lesser(INT32 args)
{
   struct image *oper = NULL;
   rgb_group *s1,*s2,rgb;
   INT32 i;
   int res=1;

   CHECK_INIT();

   if (args && TYPEOF(sp[-args]) == T_INT)
   {
      rgb.r=sp[-args].u.integer;
      rgb.g=sp[-args].u.integer;
      rgb.b=sp[-args].u.integer;
      oper=NULL;
   }
   else if (args && TYPEOF(sp[-args]) == T_ARRAY
       && sp[-args].u.array->size>=3
       && TYPEOF(sp[-args].u.array->item[0]) == T_INT
       && TYPEOF(sp[-args].u.array->item[1]) == T_INT
       && TYPEOF(sp[-args].u.array->item[2]) == T_INT)
   {
      rgb.r=sp[-args].u.array->item[0].u.integer;
      rgb.g=sp[-args].u.array->item[1].u.integer;
      rgb.b=sp[-args].u.array->item[2].u.integer;
      oper=NULL;
   }
   else
   {
      if (args<1 || TYPEOF(sp[-args]) != T_OBJECT
       || !sp[-args].u.object
       || !(oper=get_storage(sp[-args].u.object,image_program)))
         Pike_error("Illegal argument 2.\n");

      if (!oper->img)
         Pike_error("Operator 2 has no image.\n");
      if (oper->xsize!=THIS->xsize
          || oper->ysize!=THIS->ysize)
         Pike_error("Operators differ in size.\n");
      rgb.r = 0;
      rgb.g = 0;
      rgb.b = 0;
   }

   s1=THIS->img;
   if (oper) s2=oper->img; else s2=NULL;

   if (s1==s2)
   {
      pop_n_elems(args);
      push_int(0);
      return; /* same image is not less */
   }

   i=THIS->xsize*THIS->ysize;
   IMAGE_THREADS_ALLOW();
   if (s2)
      while (i--)
      {
	 if (s1->r>=s2->r || s1->g>=s2->g || s1->b>=s2->b) { res=0; break; }
	 s1++; s2++;
      }
   else
      while (i--)
      {
	 if (s1->r>=rgb.r || s1->g>=rgb.g || s1->b>=rgb.b) { res=0; break; }
	 s1++;
      }
   IMAGE_THREADS_DISALLOW();
   pop_n_elems(args);
   push_int(res);
}


void image_operator_greater(INT32 args)
{
   struct image *oper = NULL;
   rgb_group *s1,*s2,rgb;
   INT32 i;
   int res=1;

   CHECK_INIT();

   if (args && TYPEOF(sp[-args]) == T_INT)
   {
      rgb.r=sp[-args].u.integer;
      rgb.g=sp[-args].u.integer;
      rgb.b=sp[-args].u.integer;
      oper=NULL;
   }
   else if (args && TYPEOF(sp[-args]) == T_ARRAY
       && sp[-args].u.array->size>=3
       && TYPEOF(sp[-args].u.array->item[0]) == T_INT
       && TYPEOF(sp[-args].u.array->item[1]) == T_INT
       && TYPEOF(sp[-args].u.array->item[2]) == T_INT)
   {
      rgb.r=sp[-args].u.array->item[0].u.integer;
      rgb.g=sp[-args].u.array->item[1].u.integer;
      rgb.b=sp[-args].u.array->item[2].u.integer;
      oper=NULL;
   }
   else
   {
      if (args<1 || TYPEOF(sp[-args]) != T_OBJECT
       || !sp[-args].u.object
       || !(oper=get_storage(sp[-args].u.object,image_program)))
         Pike_error("Illegal argument 2.\n");

      if (!oper->img)
         Pike_error("Operator 2 has no image.\n");
      if (oper->xsize!=THIS->xsize
          || oper->ysize!=THIS->ysize)
         Pike_error("Operators differ in size.\n");
      rgb.r = 0;
      rgb.g = 0;
      rgb.b = 0;
   }

   s1=THIS->img;
   if (oper) s2=oper->img; else s2=NULL;

   if (s1==s2)
   {
      pop_n_elems(args);
      push_int(0);
      return; /* same image is not less */
   }

   i=THIS->xsize*THIS->ysize;
   IMAGE_THREADS_ALLOW();
   if (s2)
      while (i--)
      {
	 if (s1->r<=s2->r || s1->g<=s2->g || s1->b<=s2->b) { res=0; break; }
	 s1++; s2++;
      }
   else
      while (i--)
      {
	 if (s1->r<=rgb.r || s1->g<=rgb.g || s1->b<=rgb.b) { res=0; break; }
	 s1++;
      }
   IMAGE_THREADS_DISALLOW();
   pop_n_elems(args);
   push_int(res);
}


/*! @decl array(float) average()
 *! @decl array(int) min()
 *! @decl array(int) max()
 *! @decl array(int) sum()
 *! @decl array(float) sumf()
 *!
 *! Gives back the average, minimum, maximum color value,
 *! and the sum of all pixel's color value.
 *!
 *! @note
 *!   sum() values can wrap! Most systems only have 31 bits
 *!   available for positive integers. (Meaning, be careful
 *!   with images that have more than 8421504 pixels.)
 *!
 *!   average() and sumf() may also wrap, but on a line basis.
 *!   (Meaning, be careful with images that are wider
 *!   than 8421504 pixels.) These functions may have a precision
 *!   problem instead, due to limits in the 'double' C type and/or
 *!   'float' Pike type.
 */

void image_average(INT32 args)
{
   unsigned long x,y,xz;
   struct { double r,g,b; } sumy={0.0,0.0,0.0};
   rgb_group *s=THIS->img;

   pop_n_elems(args);

   CHECK_INIT();
   if (!THIS->xsize || !THIS->ysize)
      Pike_error("No pixels in image (division by zero).\n");

   y=THIS->ysize;
   xz=THIS->xsize;
   IMAGE_THREADS_ALLOW();
   while (y--)
   {
      rgbl_group sumx={0,0,0};
      x=xz;
      while (x--)
      {
	 sumx.r+=s->r;
	 sumx.g+=s->g;
	 sumx.b+=s->b;
	 s++;
      }
      sumy.r+=((float)sumx.r)/(float)xz;
      sumy.g+=((float)sumx.g)/(float)xz;
      sumy.b+=((float)sumx.b)/(float)xz;
   }
   IMAGE_THREADS_DISALLOW();

   push_float((FLOAT_TYPE)(sumy.r/(float)THIS->ysize));
   push_float((FLOAT_TYPE)(sumy.g/(float)THIS->ysize));
   push_float((FLOAT_TYPE)(sumy.b/(float)THIS->ysize));

   f_aggregate(3);
}


void image_sumf(INT32 args)
{
   unsigned long x,y,xz;
   struct { double r,g,b; } sumy={0.0,0.0,0.0};
   rgb_group *s=THIS->img;

   pop_n_elems(args);

   CHECK_INIT();

   y=THIS->ysize;
   xz=THIS->xsize;
   IMAGE_THREADS_ALLOW();
   while (y--)
   {
      rgbl_group sumx={0,0,0};
      x=xz;
      while (x--)
      {
	 sumx.r+=s->r;
	 sumx.g+=s->g;
	 sumx.b+=s->b;
	 s++;
      }
      sumy.r+=(float)sumx.r;
      sumy.g+=(float)sumx.g;
      sumy.b+=(float)sumx.b;
   }
   IMAGE_THREADS_DISALLOW();

   push_float((FLOAT_TYPE)sumy.r);
   push_float((FLOAT_TYPE)sumy.g);
   push_float((FLOAT_TYPE)sumy.b);

   f_aggregate(3);
}

void image_sum(INT32 args)
{
   unsigned long n;
   rgb_group *s=THIS->img;
   rgbl_group sum={0,0,0};

   pop_n_elems(args);

   CHECK_INIT();

   n=THIS->ysize*THIS->xsize;
   IMAGE_THREADS_ALLOW();
   while (n--)
   {
      sum.r+=s->r;
      sum.g+=s->g;
      sum.b+=s->b;
      s++;
   }
   IMAGE_THREADS_DISALLOW();

   push_int(sum.r);
   push_int(sum.g);
   push_int(sum.b);

   f_aggregate(3);
}

void image_min(INT32 args)
{
   unsigned long n;
   rgb_group *s=THIS->img;
   rgb_group x={255,255,255};

   pop_n_elems(args);

   CHECK_INIT();

   n=THIS->ysize*THIS->xsize;
   IMAGE_THREADS_ALLOW();
   while (n--)
   {
      if (x.r>s->r) x.r=s->r;
      if (x.g>s->g) x.g=s->g;
      if (x.b>s->b) x.b=s->b;
      s++;
   }
   IMAGE_THREADS_DISALLOW();

   push_int(x.r);
   push_int(x.g);
   push_int(x.b);

   f_aggregate(3);
}

void image_max(INT32 args)
{
   unsigned long n;
   rgb_group *s=THIS->img;
   rgb_group x={0,0,0};

   pop_n_elems(args);

   CHECK_INIT();

   n=THIS->ysize*THIS->xsize;
   IMAGE_THREADS_ALLOW();
   while (n--)
   {
      if (x.r<s->r) x.r=s->r;
      if (x.g<s->g) x.g=s->g;
      if (x.b<s->b) x.b=s->b;
      s++;
   }
   IMAGE_THREADS_DISALLOW();

   push_int(x.r);
   push_int(x.g);
   push_int(x.b);

   f_aggregate(3);
}


/*! @decl array(int) find_min()
 *! @decl array(int) find_max()
 *! @decl array(int) find_min(int r,int g,int b)
 *! @decl array(int) find_max(int r,int g,int b)
 *!
 *! Gives back the position of the minimum or maximum
 *! pixel value, weighted to grey.
 *!
 *! @param r
 *! @param g
 *! @param b
 *!   weight of color, default is r=87,g=127,b=41, same
 *!   as the @[grey]() method.
 */

static inline void getrgbl(rgbl_group *rgb,INT32 args_start,INT32 args,
                           char *name)
{
   INT32 i;
   if (args-args_start<3) return;
   for (i=0; i<3; i++)
      if (TYPEOF(sp[-args+i+args_start]) != T_INT)
         Pike_error("Illegal r,g,b argument to %s\n",name);
   rgb->r=sp[-args+args_start].u.integer;
   rgb->g=sp[1-args+args_start].u.integer;
   rgb->b=sp[2-args+args_start].u.integer;
}

void image_find_min(INT32 args)
{
   unsigned long x,y,xz,xp=0,yp=0,yz;
   rgb_group *s=THIS->img;
   rgbl_group rgb;
   double div,min;

   if (args<3)
   {
      rgb.r=87;
      rgb.g=127;
      rgb.b=41;
   }
   else
      getrgbl(&rgb,0,args,"find_min");
   if (rgb.r||rgb.g||rgb.b)
      div=1.0/(rgb.r+rgb.g+rgb.b);
   else
      div=1.0;

   pop_n_elems(args);

   CHECK_INIT();
   if (!THIS->xsize || !THIS->ysize)
      Pike_error("No pixels in image (none to find).\n");

   yz=THIS->ysize;
   xz=THIS->xsize;
   min=(rgb.r+rgb.g+rgb.b)*256.0;
   IMAGE_THREADS_ALLOW();
   for (y=0; y<yz; y++)
   {
      for (x=0; x<xz; x++)
      {
	 double val=(s->r*rgb.r+s->g*rgb.g+s->b*rgb.b)*div;
	 if (val<min) xp=x,yp=y,min=val;
	 s++;
      }
   }
   IMAGE_THREADS_DISALLOW();

   push_int(xp);
   push_int(yp);

   f_aggregate(2);
}

void image_find_max(INT32 args)
{
   unsigned long x,y,xz,xp=0,yp=0,yz;
   rgb_group *s=THIS->img;
   rgbl_group rgb;
   double div,max;

   if (args<3)
   {
      rgb.r=87;
      rgb.g=127;
      rgb.b=41;
   }
   else
      getrgbl(&rgb,0,args,"find_max");
   if (rgb.r||rgb.g||rgb.b)
      div=1.0/(rgb.r+rgb.g+rgb.b);
   else
      div=1.0;

   pop_n_elems(args);

   CHECK_INIT();
   if (!THIS->xsize || !THIS->ysize)
      Pike_error("No pixels in image (none to find).\n");

   yz=THIS->ysize;
   xz=THIS->xsize;
   max=0.0;
   IMAGE_THREADS_ALLOW();
   for (y=0; y<yz; y++)
   {
      for (x=0; x<xz; x++)
      {
	 double val=(s->r*rgb.r+s->g*rgb.g+s->b*rgb.b)*div;
	 if (val>max) xp=x,yp=y,max=val;
	 s++;
      }
   }
   IMAGE_THREADS_DISALLOW();

   push_int(xp);
   push_int(yp);

   f_aggregate(2);
}

/*! @endclass
 */

/*! @endmodule
 */
