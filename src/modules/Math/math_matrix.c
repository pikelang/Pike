/*
|| This file is part of Pike. For copyright information see COPYRIGHT.
|| Pike is distributed under GPL, LGPL and MPL. See the file COPYING
|| for more information.
*/

#include "global.h"
#include "config.h"

#include <math.h>

#include "pike_error.h"
#include "interpret.h"
#include "svalue.h"
#include "operators.h"
#include "builtin_functions.h"
#include "module_support.h"
#include "pike_types.h"

#include "math_module.h"

#include "bignum.h"

#ifdef HAVE_MPI_H
#include <mpi.h>
#endif

/*! @module Math
 */

/*! @class Matrix
 *! Matrix representation with double precision floating point values.
 *!
 *! The functions return new objects, and never change the matrix. When
 *! two matrices are used together, both have to be of the same class,
 *! i.e. a @[Matrix] can't be added to an @[IMatrix].
 *!
 *! @note
 *!   Matrices with the same contents aren't equal according to
 *!   @[predef::`==()] and @[equal()]. Compare the arrays from @[cast]
 *!   instead.
 */

static struct pike_string *s__clr;
static struct pike_string *s_identity;
static struct pike_string *s_rotate;

extern struct program *math_matrix_program;
extern struct program *math_smatrix_program;
extern struct program *math_imatrix_program;
extern struct program *math_fmatrix_program;
extern struct program *math_lmatrix_program;

#ifdef HAS_MPI
struct size_info {
    int x, y;
};

struct op_info {
    struct object *o;
    void **data;
};

extern PMOD_EXPORT struct object *mpi_ex_op(struct op_info (*create)(void *),
					    struct svalue *ufun, int commute,
					    void *info, int shift, int len);

#endif

#define PNAME "Matrix"
#define FTYPE double
#define PTYPE tFloat
#define matrixX(X) PIKE_CONCAT(matrix,X)
#define Xmatrix(X) PIKE_CONCAT(X,matrix)
#define XmatrixY(X,Y) PIKE_CONCAT3(X,matrix,Y)
#define PUSH_ELEM( X )  push_float( (FLOAT_TYPE)(X) )
#define MATRIX_MPI_TYPE MPI_DOUBLE
#define MATRIX_MPI_SHIFT (17<<3)
#include <matrix_code.h>
#undef MATRIX_MPI_SHIFT
#undef MATRIX_MPI_TYPE
#undef PUSH_ELEM
#undef matrixX
#undef Xmatrix
#undef XmatrixY
#undef FTYPE
#undef PTYPE
#undef PNAME

#define PNAME "IMatrix"
#define FTYPE int
#define PTYPE tInt
#define matrixX(X) PIKE_CONCAT(imatrix,X)
#define Xmatrix(X) PIKE_CONCAT(X,imatrix)
#define XmatrixY(X,Y) PIKE_CONCAT3(X,imatrix,Y)
#define PUSH_ELEM( X )  push_int( (INT_TYPE)(X) )
#define MATRIX_MPI_TYPE MPI_INT
#define MATRIX_MPI_SHIFT (18<<3)
#include <matrix_code.h>
#undef MATRIX_MPI_SHIFT
#undef MATRIX_MPI_TYPE
#undef PUSH_ELEM
#undef Xmatrix
#undef matrixX
#undef XmatrixY
#undef FTYPE
#undef PTYPE
#undef PNAME

#define PNAME "LMatrix"
#define FTYPE INT64
#define PTYPE tInt
#define matrixX(X) PIKE_CONCAT(lmatrix,X)
#define Xmatrix(X) PIKE_CONCAT(X,lmatrix)
#define XmatrixY(X,Y) PIKE_CONCAT3(X,lmatrix,Y)
#define PUSH_ELEM( X )  push_int64( (INT64)(X) )
#define MATRIX_MPI_TYPE MPI_LONG_LONG_INT
#define MATRIX_MPI_SHIFT (19<<3)
#include <matrix_code.h>
#undef MATRIX_MPI_SHIFT
#undef MATRIX_MPI_TYPE
#undef PUSH_ELEM
#undef Xmatrix
#undef matrixX
#undef XmatrixY
#undef FTYPE
#undef PTYPE
#undef PNAME

#define PNAME "FMatrix"
#define FTYPE float
#define PTYPE tFloat
#define matrixX(X) PIKE_CONCAT(fmatrix,X)
#define Xmatrix(X) PIKE_CONCAT(X,fmatrix)
#define XmatrixY(X,Y) PIKE_CONCAT3(X,fmatrix,Y)
#define PUSH_ELEM( X )  push_float( (FLOAT_TYPE)(X) )
#define MATRIX_MPI_TYPE MPI_FLOAT
#define MATRIX_MPI_SHIFT (20<<3)
#include <matrix_code.h>
#undef MATRIX_MPI_SHIFT
#undef MATRIX_MPI_TYPE
#undef PUSH_ELEM
#undef Xmatrix
#undef matrixX
#undef XmatrixY
#undef FTYPE
#undef PTYPE
#undef PNAME

#define PNAME "SMatrix"
#define FTYPE short
#define PTYPE tInt
#define matrixX(X) PIKE_CONCAT(smatrix,X)
#define Xmatrix(X) PIKE_CONCAT(X,smatrix)
#define XmatrixY(X,Y) PIKE_CONCAT3(X,smatrix,Y)
#define PUSH_ELEM( X )  push_int( (INT_TYPE)(X) )
#define MATRIX_MPI_TYPE MPI_SHORT_INT
#define MATRIX_MPI_SHIFT (21<<3)
#include <matrix_code.h>
#undef MATRIX_MPI_SHIFT
#undef MATRIX_MPI_TYPE
#undef PUSH_ELEM
#undef Xmatrix
#undef matrixX
#undef XmatrixY
#undef FTYPE
#undef PTYPE
#undef PNAME

/*! @decl void create(array(array(int|float)) matrix_2d)
 *! @decl void create(array(int|float) matrix_1d)
 *!  Initializes the matrix from an array of rows, that all must have the
 *!  same size, e.g. @expr{Math.Matrix( ({({1,2}),({3,4})}) )@}. An array
 *!  of numbers gives a matrix with one row.
 */

/*! @decl void create(int(1..) width, int(1..) height)
 *! @decl void create(int(1..) width, int(1..) height, string type)
 *! @decl void create(int(1..) width, int(1..) height, float|int init)
 *! Initializes the matrix with @[init] in every element. If no third
 *! argument is given, or the third argument is @expr{"identity"@}, the
 *! matrix will be initialized with all zeroes except for the diagonal
 *! which will be @expr{1@}.
 *!
 *! @note
 *!   The width comes first, unlike how the size of a matrix usually is
 *!   written in mathematics.
 */

/*! @decl void create(string type, int size)
 *! When @[type] is @expr{"identity"@} the matrix is initialized as a
 *! square identity matrix.
 */

/*! @decl void create(string type, int(2..) size, float rads, Matrix axis)
 *! @decl void create(string type, int(2..) size, float rads, @
 *!                   int|float x, int|float y, int|float z)
 *!
 *! When @[type] is @expr{"rotate"@} the matrix is initialized as a
 *! square matrix for rotation around an axis, by the angle @[rads] in
 *! radians. It should be multiplied with a matrix that has a vector in
 *! each column. Only the first three rows and columns are used for the
 *! rotation, and the rest is the same as in an identity matrix.
 *!
 *! The axis must have the length @expr{1@}, or the result isn't a
 *! rotation. Use @[normv()] to get that.
 */

/*! @decl array(array(int|float)) cast(string to_what)
 *!
 *! It is possible to cast the matrix to an array, which gives an array
 *! with the rows of the matrix.
 *! @seealso
 *!   @[vect]
 */

/*! @decl array(int|float) vect()
 *! Return all the elements of the matrix as a single array, row by row.
 *! @seealso
 *!   @[cast]
 */

/*! @decl Matrix transpose()
 *! @decl Matrix t()
 *! Returns the transpose of the matrix, i.e. with the rows and columns
 *! exchanged.
 */

/*! @decl float norm()
 *! @decl float norm2()
 *! @decl Matrix normv()
 *!     The norm (length) of a vector, the square of the norm, and a
 *!     vector with the same direction and the norm @expr{1@}. (@[norm2()]
 *!     is there because you may skip a square root sometimes.)
 *!
 *!     The norm equals |A| or sqrt( A@sub{0@}@sup{2@} +
 *!     A@sub{1@}@sup{2@} + ... + A@sub{n@}@sup{2@} ).
 *!
 *!     @[normv()] returns the zero vector for the zero vector. The
 *!     decimals are dropped in the integer classes, so it isn't very
 *!     useful there.
 *!
 *! @throws
 *!   Throws an error if the matrix has more than one row and more than
 *!   one column.
 */

/*! @decl Matrix `+(Matrix with)
 *! @decl Matrix add(Matrix with)
 *!     Add this matrix to another matrix.
 *!     The matrices must have the same size.
 */

/*! @decl Matrix `-()
 *! @decl Matrix `-(Matrix with)
 *! @decl Matrix sub(Matrix with)
 *!     Subtracts another matrix from this one. The matrices must have the
 *!     same size. Without an argument all elements are negated.
 */

/*! @decl int|float sum()
 *!     Returns the sum of all the elements in the matrix.
 */

/*! @decl int|float max()
 *! @decl int|float min()
 *! Returns the maximum or minimum value of all the elements in the
 *! matrix.
 */

/*! @decl Matrix `*(Matrix|int|float with)
 *! @decl Matrix ``*(int|float with)
 *! @decl Matrix mult(Matrix|int|float with)
 *!     Matrix multiplication, or multiplication of every element with a
 *!     number.
 *!
 *!     The width of this matrix must be the same as the height of
 *!     @[with]. The result has the height of this matrix and the width of
 *!     @[with].
 *!
 *!     If @[with] is some other object that has @[lfun::``*()], that
 *!     function is called with this matrix, and its result is returned.
 *!
 *! @note
 *!   The integer classes convert the number to an integer first, so
 *!   multiplying them with @expr{0.5@} gives only zeroes.
 *!
 *! @note
 *!   Prior to Pike 9.1 only square matrices were multiplied correctly.
 */

/*! @decl Matrix cross(Matrix with)
 *!     The cross product of two vectors with three elements.
 *!     The result has the same shape as this matrix.
 */


/*! @decl int|float dot_product(Matrix with)
 *!     The dot product of two vectors. They must have the same size, and
 *!     be either rows or columns.
 */

/*! @decl Matrix convolve(Matrix with)
 *!     The full two-dimensional convolution of the matrices. The width of
 *!     the result is the sum of the widths minus one, and the same goes
 *!     for the height.
 */

/*! @decl int xsize()
 *!     Returns the width of the matrix.
 */

/*! @decl int ysize()
 *!     Returns the height of the matrix.
 */

/*! @decl MPI.Sentinel get_sentinel()
 *!     Returns an @[MPI.Sentinel] representing the matrix. Only available
 *!     if Pike has support for MPI.
 */

/*! @endclass
 */

/*! @class FMatrix
 *! @inherit Matrix
 *! Matrix representation with single precision floating point values.
 *! @endclass
 */

/*! @class LMatrix
 *! @inherit Matrix
 *! Matrix representation with 64 bit integer values. Decimals are dropped,
 *! and the values wrap around if they are too large.
 *! @endclass
 */

/*! @class IMatrix
 *! @inherit Matrix
 *! Matrix representation with 32 bit integer values. Decimals are dropped,
 *! and the values wrap around if they are too large.
 *! @endclass
 */

/*! @class SMatrix
 *! @inherit Matrix
 *! Matrix representation with 16 bit integer values. Decimals are dropped,
 *! and the values wrap around if they are too large.
 *! @endclass
 */

/*! @endmodule
 */
