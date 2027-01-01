/*
|| This file is part of Pike. For copyright information see COPYRIGHT.
|| Pike is distributed under GPL, LGPL and MPL. See the file COPYING
|| for more information.
*/

#include "module.h"
#include "config.h"
#include "pike_float.h"

#include "math_module.h"
#include "transforms.h"


/*** module init & exit & stuff *****************************************/

/* add other parsers here */

struct program *math_matrix_program;
struct program *math_imatrix_program;
struct program *math_fmatrix_program;
struct program *math_smatrix_program;
struct program *math_lmatrix_program;
struct program *math_transforms_program;

static const struct math_class
{
   char *name;
   void (*func)(void);
   struct program **pd;
} sub[] = {
   {"Matrix",init_math_matrix,&math_matrix_program},
   {"IMatrix",init_math_imatrix,&math_imatrix_program},
   {"LMatrix",init_math_lmatrix,&math_lmatrix_program},
   {"FMatrix",init_math_fmatrix,&math_fmatrix_program},
   {"SMatrix",init_math_smatrix,&math_smatrix_program},
   {"Transforms",init_math_transforms,&math_transforms_program},
};

/*! @module Math */

/*! @decl constant pi
 *! The constant pi (3.14159265358979323846).
 */

/*! @decl constant e
 *! The constant e (2.7182818284590452354).
 */

/*! @decl constant inf
 *! Floating point infinity. Use @expr{-Math.inf@} for negative infinity.
 */

/*! @decl constant nan
 *! Floating point not-a-number (e.g. inf/inf). It isn't equal to
 *! anything, not even itself.
 *! @seealso
 *!   @[Float.isnan()]
 */

/*! @decl MPI.Op Matrix_op_create(function(Matrix, Matrix:void) ufun, @
 *!                               int(0..1) commute, int xsize, int ysize)
 *! @decl MPI.Op FMatrix_op_create(function(FMatrix, FMatrix:void) ufun, @
 *!                                int(0..1) commute, int xsize, int ysize)
 *! @decl MPI.Op LMatrix_op_create(function(LMatrix, LMatrix:void) ufun, @
 *!                                int(0..1) commute, int xsize, int ysize)
 *! @decl MPI.Op IMatrix_op_create(function(IMatrix, IMatrix:void) ufun, @
 *!                                int(0..1) commute, int xsize, int ysize)
 *! @decl MPI.Op SMatrix_op_create(function(SMatrix, SMatrix:void) ufun, @
 *!                                int(0..1) commute, int xsize, int ysize)
 *! Creates an operation that combines matrices from several processes,
 *! for use in e.g. @[MPI.Comm()->Reduce()] with buffers from
 *! @[Matrix()->get_sentinel()].
 *!
 *! @param ufun
 *!   The function that combines two matrices. See @[MPI.Op_create()]. Note
 *!   that the methods of the matrices return new matrices, while this
 *!   function has to change its second argument.
 *!
 *! @param commute
 *!   @expr{1@} if the order of the two matrices doesn't matter.
 *!
 *! @param xsize
 *! @param ysize
 *!   The size of the matrices.
 *!
 *! @note
 *!   Only available if Pike has support for MPI.
 *!
 *! @seealso
 *!   @[MPI.Op_create()]
 */

/*! @endmodule */

PIKE_MODULE_EXIT
{
   int i;
   for (i=0; i<(int)(sizeof(sub)/sizeof(sub[0])); i++)
      if (sub[i].pd && sub[i].pd[0])
	 free_program(sub[i].pd[0]);

   exit_math_matrix();
   exit_math_imatrix();
   exit_math_fmatrix();
   exit_math_smatrix();
   exit_math_transforms();
}


#ifdef HAS_MPI
void matrix_op_create(INT32 args);
void imatrix_op_create(INT32 args);
void lmatrix_op_create(INT32 args);
void fmatrix_op_create(INT32 args);
void smatrix_op_create(INT32 args);
#endif

PIKE_MODULE_INIT
{
   int i;
   for (i=0; i<(int)(sizeof(sub)/sizeof(sub[0])); i++)
   {
      struct program *p;

      start_new_program();
      sub[i].func();
      p=end_program();
      add_program_constant(sub[i].name,p,0);
      if (sub[i].pd) sub[i].pd[0]=p;
      else free_program(p);
   }

   add_float_constant("pi",PIKEFLOAT_C(3.1415926535897932384626433832795029),ID_LOCAL);
   add_float_constant("e", PIKEFLOAT_C(2.7182818284590452353602874713526625),ID_LOCAL);
   add_float_constant("inf", MAKE_INF(), ID_LOCAL);
   add_float_constant("nan", MAKE_NAN(), ID_LOCAL);
#ifdef HAS_MPI
   add_function_constant("Matrix_op_create", matrix_op_create, "function(function,int,int,int:object)", 0);
   add_function_constant("IMatrix_op_create", imatrix_op_create, "function(function,int,int,int:object)", 0);
   add_function_constant("LMatrix_op_create", lmatrix_op_create, "function(function,int,int,int:object)", 0);
   add_function_constant("FMatrix_op_create", fmatrix_op_create, "function(function,int,int,int:object)", 0);
   add_function_constant("SMatrix_op_create", smatrix_op_create, "function(function,int,int,int:object)", 0);
#endif
}
