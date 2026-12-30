/*
|| This file is part of Pike. For copyright information see COPYRIGHT.
|| Pike is distributed under GPL, LGPL and MPL. See the file COPYING
|| for more information.
*/

#include "global.h"
#include "config.h"

#if !defined(HAVE_LIBJPEG)
#undef HAVE_JPEGLIB_H
#endif

#include "pike_compiler.h"
#include "pike_macros.h"
#include "object.h"
#include "constants.h"
#include "interpret.h"
#include "svalue.h"
#include "pike_threads.h"
#include "array.h"
#include "mapping.h"
#include "pike_error.h"
#include "stralloc.h"
#include "builtin_functions.h"
#include "module_support.h"
#include "operators.h"
#include "pike_types.h"
#include "bignum.h"
#include <setjmp.h>

#ifdef HAVE_JPEGLIB_H

/* NOTE: INT32 and INT16 are redefined by <jmorecfg.h>. */
#define XMD_H /* Avoid INT16 / INT32 being redefined */

/* FAR is defined by windef.h and jmorecfg.h */
#ifdef FAR
#undef FAR
#endif

#ifdef HAVE_JCONFIG_H_HAVE_BOOLEAN
#ifdef HAVE_WTYPES_H
/* jconfig.h has probably been compiled without WIN32_LEAN_AND_MEAN...
 * So we need this one to get the boolean typedef.
 */
#include <wtypes.h>
#endif
#endif

/* Some releases of <jconfig.h> contain (re-)definitions
 * of HAVE_STDLIB_H...
 */
#ifdef HAVE_STDLIB_H
#undef HAVE_STDLIB_H
#endif

#include <jpeglib.h>
#include "transupp.h" /* Support routines for jpeg transformations */

#endif /* HAVE_JPEGLIB_H */

/* jpeglib defines EXTERN for some reason.
 * This is not good, since it confuses compilation.h.
 */
#ifdef EXTERN
#undef EXTERN
#endif

#define sp Pike_sp

#ifdef HAVE_JPEGLIB_H

/* The counters of IMAGE_THREADS_ALLOW(), from the Image module. */
static int *image_threads_unlocked_p, *image_replace_waiting_p;
#define IMAGE_THREADS_IMPORTED
#define image_threads_unlocked (*image_threads_unlocked_p)
#define image_replace_waiting (*image_replace_waiting_p)

#include "../Image/image.h"

#ifdef DYNAMIC_MODULE
static struct program *image_program;
#else
extern struct program *image_program;
/* Image module is probably linked static too. */
#endif

#endif /* HAVE_JPEGLIB_H */

static struct pike_string *param_baseline = NULL;
static struct pike_string *param_quality;
static struct pike_string *param_optimize;
static struct pike_string *param_smoothing;
static struct pike_string *param_x_density;
static struct pike_string *param_y_density;
static struct pike_string *param_density;
static struct pike_string *param_density_unit;
static struct pike_string *param_method;
static struct pike_string *param_progressive;
static struct pike_string *param_block_smoothing;
static struct pike_string *param_scale_denom;
static struct pike_string *param_scale_num;
static struct pike_string *param_fancy_upsampling;
static struct pike_string *param_quant_tables;
static struct pike_string *param_grayscale;
static struct pike_string *param_marker;
static struct pike_string *param_comment;
static struct pike_string *param_transform;

/* The value in the middle of the luminance table for each quality. */
static const int reverse_quality[101]=
{
   3400,3400,1700,1133,850,680,566,486,425,377,340,309,283,261,243,
   226,212,200,188,179,170,162,154,148,141,136,131,126,121,117,113,109,
   106,103,100,97,94,92,89,87,85,82,81,79,77,75,73,72,71,69,68,67,65,64,
   63,61,60,58,57,56,54,53,52,50,49,48,46,45,
   44,42,41,39,38,37,35,34,33,31,30,29,27,26,24,23,22,20,19,18,
   16,15,14,12,11,10,8,7,5,4,3,1,1
};

#ifdef HAVE_JPEGLIB_H

/*! @module Image
 */

/*! @module JPEG
 *!
 *! Encodes and decodes JPEG images, with @tt{libjpeg@} from the
 *! Independent JPEG Group or a compatible library.
 *!
 *! JPEG is a lossy format made for photographs. The images have no
 *! transparency.
 *!
 *! @[encode()] and @[decode()] convert between @[Image.Image] objects
 *! and JPEG data. @[_decode()] and @[decode_header()] also give
 *! information about the image, and @[exif_decode()] rotates it
 *! according to its EXIF data. @[encode()] can also change JPEG data,
 *! e.g. rotate the image, without decoding it.
 *!
 *! @example
 *!   Image.Image img = Image.JPEG.decode(Stdio.read_file("in.jpg"));
 *!   Stdio.write_file("out.jpg",
 *!                    Image.JPEG.encode(img, ([ "quality": 90 ])));
 *!
 *! @seealso
 *!   @[Image], @[Image.Image], @[Image.Dims]
 */

static void my_output_message(struct jpeg_common_struct *UNUSED(cinfo))
{
   /* no message */
   /* (this should not be called) */
}

struct my_error_mgr
{
   struct jpeg_error_mgr pub;
   int unlocked;        /* Set when other threads are allowed to run. */
   int failed;
   jmp_buf jmp;         /* Used when unlocked is set. */
   char buffer[JMSG_LENGTH_MAX];
};

static void my_throw_error(struct my_error_mgr *em)
{
   Pike_error("Image.JPEG: fatal error in libjpeg; %s\n", em->buffer);
}

static void my_error_exit(struct jpeg_common_struct *cinfo)
{
   struct my_error_mgr *em=(struct my_error_mgr *)cinfo->err;
   (*cinfo->err->format_message) (cinfo, em->buffer);

   if (em->unlocked)
   {
      /* Pike_error() can't be used until the threads are locked again. */
      em->failed=1;
      longjmp(em->jmp, 1);
   }

   /* The caller's free_jpeg_state() destroys cinfo, with the rest. */
   my_throw_error(em);
}

static void my_emit_message(struct jpeg_common_struct *UNUSED(cinfo), int UNUSED(msg_level))
{
   /* no trace */
}

static void init_error_mgr(struct my_error_mgr *em)
{
   jpeg_std_error(&em->pub);

   em->pub.error_exit=my_error_exit;
   em->pub.emit_message=my_emit_message;
   em->pub.output_message=my_output_message;
   em->unlocked=0;
   em->failed=0;
}

struct my_decompress_struct
{
   struct jpeg_decompress_struct cinfo;
   struct my_marker
   {
      struct my_marker *next;
      INT32 id;
      INT32 len;
      unsigned char data[1];
   } *first_marker, *last_marker;
};

/* jpeg_getc is from jpeg-6b/djpeg.c */
static unsigned int jpeg_getc (j_decompress_ptr cinfo)
{
  struct jpeg_source_mgr * datasrc = cinfo->src;

  if (datasrc->bytes_in_buffer == 0)
    if (! (*datasrc->fill_input_buffer) (cinfo))
       return 0; /* ignore the problem */

  datasrc->bytes_in_buffer--;
  return GETJOCTET(*datasrc->next_input_byte++);
}

/* examine_app14 from jpeg6b/jdmarker.c */
static void examine_app14 (j_decompress_ptr cinfo, JOCTET FAR * data,
			  unsigned int datalen)
{
  unsigned int version, flags0, flags1, transform;

  if (datalen >= 12 &&
      GETJOCTET(data[0]) == 0x41 &&
      GETJOCTET(data[1]) == 0x64 &&
      GETJOCTET(data[2]) == 0x6F &&
      GETJOCTET(data[3]) == 0x62 &&
      GETJOCTET(data[4]) == 0x65) {
    /* Found Adobe APP14 marker */
    version = (GETJOCTET(data[5]) << 8) + GETJOCTET(data[6]);
    flags0 = (GETJOCTET(data[7]) << 8) + GETJOCTET(data[8]);
    flags1 = (GETJOCTET(data[9]) << 8) + GETJOCTET(data[10]);
    transform = GETJOCTET(data[11]);
    cinfo->saw_Adobe_marker = TRUE;
    cinfo->Adobe_transform = (UINT8) transform;
  }
}

static boolean my_jpeg_marker_parser(j_decompress_ptr cinfo)
{
   INT32 length;
   struct my_decompress_struct *mds=
      (struct my_decompress_struct*)cinfo;
   struct my_marker *mm;
   char *d;

   length=jpeg_getc(cinfo)<<8;
   length|=jpeg_getc(cinfo);
   /* The length includes itself. Like libjpeg, ignore it if it's less. */
   length = length>2 ? length-2 : 0;

   mm=xalloc(sizeof(struct my_marker)+length);
   mm->id=cinfo->unread_marker;
   mm->len=length;
   mm->next=NULL;
   /* last_marker is only valid when there is a first_marker. */
   if (mds->first_marker)
      mds->last_marker->next=mm;
   else
      mds->first_marker=mm;
   mds->last_marker=mm;

   d = (char *)mm->data;
   while (length--) *(d++)=(char)jpeg_getc(cinfo);

   if (mm->id==JPEG_APP0+14)
      examine_app14(cinfo,mm->data,mm->len);

   return 1;
}

struct my_destination_mgr
{
   struct jpeg_destination_mgr pub;

   char *buf;
   size_t len;
};

#define DEFAULT_BUF_SIZE 8192
#define BUF_INCREMENT 8192

static void my_init_destination(struct jpeg_compress_struct *cinfo)
{
   struct my_destination_mgr *dm=(struct my_destination_mgr *)cinfo->dest;

   dm->buf=malloc(DEFAULT_BUF_SIZE);
   if (dm->buf==0) dm->len=0; else dm->len=DEFAULT_BUF_SIZE;

   dm->pub.free_in_buffer=DEFAULT_BUF_SIZE;
   dm->pub.next_output_byte=(JOCTET*)dm->buf;
}

static boolean my_empty_output_buffer(struct jpeg_compress_struct *cinfo)
{
   struct my_destination_mgr *dm=(struct my_destination_mgr *)cinfo->dest;
   size_t pos;
   char *new;

   pos=dm->len; /* foo! dm->len-dm->pub.free_in_buffer; */
   new=realloc(dm->buf,dm->len+BUF_INCREMENT);
   if (!new) return FALSE;

   dm->buf = new;
   dm->len += BUF_INCREMENT;
   dm->pub.free_in_buffer = dm->len - pos;
   dm->pub.next_output_byte = (JOCTET*)new + pos;

   return TRUE;
}

static void my_term_destination(struct jpeg_compress_struct *UNUSED(cinfo))
{
   /* don't do anything */
}

struct pike_string* my_result_and_clean(struct jpeg_compress_struct *cinfo)
{
   struct my_destination_mgr *dm=(struct my_destination_mgr *)cinfo->dest;

   if (dm->buf)
   {
      struct pike_string *ps;
      ps=make_shared_binary_string(dm->buf,
				   (char*)dm->pub.next_output_byte-(char*)dm->buf);

      free(dm->buf);
      dm->buf=NULL;
      return ps;
   }
   return make_shared_string("");
}

/* What encode(), decode() and quant_tables() have set up. free_jpeg_state()
 * releases it when they are done, or when an error unwinds them: libjpeg's,
 * one in the options, or running out of memory. */
struct jpeg_state
{
   struct jpeg_compress_struct *cinfo;	/* And its output buffer. */
   struct my_decompress_struct *mds;	/* And its markers. */
   unsigned char *tmp;
   struct object *o;
};

static void free_jpeg_state(struct jpeg_state *st)
{
   if (st->cinfo)
   {
      struct my_destination_mgr *dm=(struct my_destination_mgr *)st->cinfo->dest;
      if (dm && dm->buf)
      {
         free(dm->buf);
         dm->buf=NULL;
      }
      jpeg_destroy_compress(st->cinfo);
      st->cinfo=NULL;
   }
   if (st->mds)
   {
      while (st->mds->first_marker)
      {
         struct my_marker *mm=st->mds->first_marker;
         st->mds->first_marker=mm->next;
         free(mm);
      }
      jpeg_destroy_decompress(&st->mds->cinfo);
      st->mds=NULL;
   }
   if (st->tmp)
   {
      free(st->tmp);
      st->tmp=NULL;
   }
   if (st->o)
   {
      free_object(st->o);
      st->o=NULL;
   }
}

static int parameter_int(struct svalue *map,struct pike_string *what,INT32 *p)
{
   struct svalue *v;
   v=low_mapping_string_lookup(map->u.mapping,what);

   if (!v || TYPEOF(*v) != T_INT) return 0;

   *p=v->u.integer;
   return 1;
}

static int store_int_in_table(struct array *a,
			      int len,
			      unsigned int *d)
{
   int i;
   int z=0;
   for (i=0; i<a->size && len; i++)
      if (TYPEOF(a->item[i]) == T_ARRAY)
      {
	 int n;
	 n=store_int_in_table(a->item[i].u.array,len,d);
	 d+=n;
	 len-=n;
	 z+=n;
      }
      else if (TYPEOF(a->item[i]) == T_INT)
      {
	 *(d++)=(unsigned int)(a->item[i].u.integer);
	 len--;
	 z++;
      }
   return z;
}

static int parameter_qt(struct svalue *map,struct pike_string *what,
			j_compress_ptr cinfo)
{
   struct svalue *v;
   unsigned int table[DCTSIZE2];
   struct mapping_data *md;
   INT32 e;
   struct keypair *k;

   v=low_mapping_string_lookup(map->u.mapping,what);

   if (!v) return 0;
   else if (TYPEOF(*v) != T_MAPPING)
      Pike_error("Image.JPEG.encode: illegal value of option quant_table; expected mapping\n");

   md=v->u.mapping->data;
   NEW_MAPPING_LOOP(md)
      {
	 int z;
	 if (TYPEOF(k->ind) != T_INT || TYPEOF(k->val) != T_ARRAY)
	    Pike_error("Image.JPEG.encode: illegal value of option quant_table; expected mapping(int:array)\n");

	 if (k->ind.u.integer<0 || k->ind.u.integer>=NUM_QUANT_TBLS)
	    Pike_error("Image.JPEG.encode: illegal value of option quant_table; expected mapping(int(0..%d):array)\n",NUM_QUANT_TBLS-1);

	 if ((z=store_int_in_table(k->val.u.array,DCTSIZE2,table))!=
	     DCTSIZE2)
	    Pike_error("Image.JPEG.encode: illegal value of option quant_table;"
		       " quant_table %"PRINTPIKEINT"d array is of illegal size (%d), "
		       "expected %d integers\n",
		       k->ind.u.integer,z,DCTSIZE2);

	 jpeg_add_quant_table(cinfo,k->ind.u.integer,table,100,0);
      }

   return 1;
}

static int parameter_qt_d(struct svalue *map,struct pike_string *what,
			  struct jpeg_decompress_struct *cinfo)
{
   struct svalue *v;
   unsigned int table[DCTSIZE2];
   struct mapping_data *md;
   INT32 e;
   struct keypair *k;

   v=low_mapping_string_lookup(map->u.mapping,what);

   if (!v) return 0;
   else if (TYPEOF(*v) != T_MAPPING)
      Pike_error("Image.JPEG.encode: illegal value of option quant_table; expected mapping\n");

   md=v->u.mapping->data;
   NEW_MAPPING_LOOP(md)
      {
	 int z;
	 if (TYPEOF(k->ind) != T_INT || TYPEOF(k->val) != T_ARRAY)
	    Pike_error("Image.JPEG.encode: illegal value of option quant_table; expected mapping(int:array)\n");

	 if (k->ind.u.integer<0 || k->ind.u.integer>=NUM_QUANT_TBLS)
	    Pike_error("Image.JPEG.encode: illegal value of option quant_table; expected mapping(int(0..%d):array)\n",NUM_QUANT_TBLS-1);

	 if ((z=store_int_in_table(k->val.u.array,DCTSIZE2,table))!=
	     DCTSIZE2)
	    Pike_error("Image.JPEG.encode: illegal value of option quant_table;"
		       " quant_table %"PRINTPIKEINT"d array is of illegal size (%d), "
		       "expected %d integers\n",
		       k->ind.u.integer,z,DCTSIZE2);

	 /* jpeg_add_quant_table(cinfo,k->ind.u.integer,table,100,0); */

	 do /* ripped from jpeg_add_quant_table */
	 {
	    JQUANT_TBL ** qtblptr = & cinfo->quant_tbl_ptrs[k->ind.u.integer];
	    int i;
	    long temp;

	    if (*qtblptr == NULL)
	       *qtblptr = jpeg_alloc_quant_table((j_common_ptr) cinfo);

	    for (i = 0; i < DCTSIZE2; i++) {
	       temp = table[i];
	       /* limit the values to the valid range */
	       if (temp <= 0L) temp = 1L;
	       if (temp > 32767L) temp = 32767L;
	       (*qtblptr)->quantval[i] = (UINT16) temp;
	    }

	    (*qtblptr)->sent_table = FALSE;
	 }
	 while (0);
      }

   return 1;
}

static int parameter_marker(struct svalue *map,struct pike_string *what,
			    struct jpeg_compress_struct *cinfo)
{
   struct svalue *v;
   struct mapping_data *md;
   INT32 e;
   struct keypair *k;

   v=low_mapping_string_lookup(map->u.mapping,what);

   if (!v) return 0;
   else if (TYPEOF(*v) != T_MAPPING)
      Pike_error("Image.JPEG.encode: illegal value of option marker;"
		 " expected mapping\n");
   md=v->u.mapping->data;
   NEW_MAPPING_LOOP(md)
      {
	 if (TYPEOF(k->ind) == T_INT) {
	    if (TYPEOF(k->val) == T_STRING && !k->val.u.string->size_shift) {
	       jpeg_write_marker(cinfo, k->ind.u.integer,
				 (const unsigned char *)k->val.u.string->str,
				 k->val.u.string->len);
	       continue;
	    } else if (TYPEOF(k->val) == T_ARRAY) {
	       struct array *a = k->val.u.array;
	       INT32 i;
	       for (i = 0; i < a->size; i++) {
		 struct pike_string *str = ITEM(a)[i].u.string;
		 if (TYPEOF(ITEM(a)[i]) != T_STRING || str->size_shift)
		   goto fail;
		 jpeg_write_marker(cinfo, k->ind.u.integer,
				   STR0(str), str->len);
	       }
	       continue;
	    }
	 }
      fail:
	 Pike_error("Image.JPEG.encode: illegal value of option marker; "
		    "expected mapping(int:string(8bit)|array(string(8bit)))\n");
      }

   return 1;
}

static int parameter_comment(struct svalue *map,struct pike_string *what,
			     struct jpeg_compress_struct *cinfo)
{
   struct svalue *v;

   v=low_mapping_string_lookup(map->u.mapping,what);

   if (!v) return 0;
   else if (TYPEOF(*v) != T_STRING || v->u.string->size_shift)
      Pike_error("Image.JPEG.encode: illegal value of option comment;"
		 " expected 8 bit string\n");

   jpeg_write_marker(cinfo, JPEG_COM,
		     (const unsigned char *)v->u.string->str,
		     v->u.string->len);

   return 1;
}

struct my_source_mgr
{
   struct jpeg_source_mgr pub;
   struct pike_string *str;
};

static void my_init_source(struct jpeg_decompress_struct *cinfo)
{
  struct my_source_mgr *sm = (struct my_source_mgr *)cinfo->src;

  sm->pub.next_input_byte = (JOCTET*)sm->str->str;
  sm->pub.bytes_in_buffer = sm->str->len;
}

static boolean my_fill_input_buffer(struct jpeg_decompress_struct *cinfo)
{
   static const unsigned char my_eoi[2]={0xff,JPEG_EOI};

   struct my_source_mgr *sm=(struct my_source_mgr *)cinfo->src;

   sm->pub.next_input_byte=my_eoi;
   sm->pub.bytes_in_buffer=2;

   return TRUE; /* hope this works */
}

static void my_skip_input_data(struct jpeg_decompress_struct *cinfo,
			       long num_bytes)
{
   struct my_source_mgr *sm=(struct my_source_mgr *)cinfo->src;

   size_t skip = num_bytes > 0 ? (size_t)num_bytes : 0;

   if (skip > sm->pub.bytes_in_buffer)
      skip = sm->pub.bytes_in_buffer;

   sm->pub.next_input_byte += skip;
   sm->pub.bytes_in_buffer -= skip;
}

static void my_term_source(struct jpeg_decompress_struct *UNUSED(cinfo))
{
   /* nop */
}

static int marker_exists_in_args(INT32 args, int which)
{
   struct svalue *map=sp+1-args;
   struct svalue *v=NULL;
   struct mapping_data *md;
   INT32 e;
   struct keypair *k;
   v=low_mapping_string_lookup(map->u.mapping, param_comment);
   if (which==JPEG_COM && v) {
     return (TYPEOF(*v) == T_STRING && !v->u.string->size_shift);
   } else {
     v=low_mapping_string_lookup(map->u.mapping, param_marker);
     if (v && TYPEOF(*v) == T_MAPPING) {
       md=v->u.mapping->data;
       NEW_MAPPING_LOOP(md)
       {
         if (TYPEOF(k->ind) == T_INT && k->ind.u.integer==which
             && (TYPEOF(k->val) == T_ARRAY
                 || (TYPEOF(k->val) == T_STRING
                     && !k->val.u.string->size_shift))) {
           return 1;
         }
       }
     }
   }
   return 0;
}

static void my_copy_jpeg_markers(INT32 args,
				 struct my_decompress_struct *mds,
				 j_compress_ptr cinfo)
{
    while (mds->first_marker) {
	struct my_marker *mm=mds->first_marker;
        /* libjpeg may have written an Adobe marker of its own. */
        int skip = cinfo->write_Adobe_marker && mm->id == JPEG_APP0+14 &&
          mm->len >= 5 && !memcmp(mm->data, "Adobe", 5);
        if (!skip && (args < 2 || !marker_exists_in_args(args, mm->id))) {
	  jpeg_write_marker(cinfo, mm->id,
			    mm->data,
			    mm->len);
	}
	mds->first_marker=mm->next;
	free(mm);
    }
}

static void init_src(struct pike_string *raw_img,
                     struct my_error_mgr *errmgr,
		     struct my_source_mgr *srcmgr,
                     struct my_decompress_struct *mds)
{
   mds->first_marker=NULL;

   init_error_mgr(errmgr);

   srcmgr->pub.init_source=my_init_source;
   srcmgr->pub.fill_input_buffer=my_fill_input_buffer;
   srcmgr->pub.skip_input_data=my_skip_input_data;
   srcmgr->pub.resync_to_restart=jpeg_resync_to_restart;
   srcmgr->pub.term_source=my_term_source;
   srcmgr->str=raw_img;

   mds->cinfo.err=&errmgr->pub;

   jpeg_create_decompress(&mds->cinfo);

   jpeg_set_marker_processor(&mds->cinfo, JPEG_COM, my_jpeg_marker_parser);
   jpeg_set_marker_processor(&mds->cinfo, JPEG_APP0+1, my_jpeg_marker_parser);
   jpeg_set_marker_processor(&mds->cinfo, JPEG_APP0+2, my_jpeg_marker_parser);
   jpeg_set_marker_processor(&mds->cinfo, JPEG_APP0+3, my_jpeg_marker_parser);
   jpeg_set_marker_processor(&mds->cinfo, JPEG_APP0+4, my_jpeg_marker_parser);
   jpeg_set_marker_processor(&mds->cinfo, JPEG_APP0+5, my_jpeg_marker_parser);
   jpeg_set_marker_processor(&mds->cinfo, JPEG_APP0+6, my_jpeg_marker_parser);
   jpeg_set_marker_processor(&mds->cinfo, JPEG_APP0+7, my_jpeg_marker_parser);
   jpeg_set_marker_processor(&mds->cinfo, JPEG_APP0+8, my_jpeg_marker_parser);
   jpeg_set_marker_processor(&mds->cinfo, JPEG_APP0+9, my_jpeg_marker_parser);
   jpeg_set_marker_processor(&mds->cinfo, JPEG_APP0+10, my_jpeg_marker_parser);
   jpeg_set_marker_processor(&mds->cinfo, JPEG_APP0+11, my_jpeg_marker_parser);
   jpeg_set_marker_processor(&mds->cinfo, JPEG_APP0+12, my_jpeg_marker_parser);
   jpeg_set_marker_processor(&mds->cinfo, JPEG_APP0+13, my_jpeg_marker_parser);
   jpeg_set_marker_processor(&mds->cinfo, JPEG_APP0+14, my_jpeg_marker_parser);
   jpeg_set_marker_processor(&mds->cinfo, JPEG_APP0+15, my_jpeg_marker_parser);

   mds->cinfo.src=(struct jpeg_source_mgr*)srcmgr;
   /*jcopy_markers_setup(&mds->cinfo, JCOPYOPT_ALL);*/
   jpeg_read_header(&mds->cinfo,TRUE);
}

#ifdef TRANSFORMS_SUPPORTED
void set_jpeg_transform_options(INT32 args, jpeg_transform_info *options)
{
    INT32 transform = 0;
    INT32 grayscale = 0;
    if (args > 1 && parameter_int(sp+1-args,param_transform,&transform) &&
	((transform == JXFORM_FLIP_H) ||
	(transform == JXFORM_FLIP_V) ||
	(transform == JXFORM_NONE) ||
	(transform == JXFORM_ROT_90) ||
	(transform == JXFORM_ROT_180) ||
	(transform == JXFORM_ROT_270) ||
	(transform == JXFORM_TRANSPOSE) ||
	(transform == JXFORM_TRANSVERSE))) {
	options->transform = transform;
    } else {
	options->transform = JXFORM_NONE;
    }
    options->trim = FALSE;
    options->force_grayscale =
      args > 1 && parameter_int(sp+1-args, param_grayscale, &grayscale) &&
      grayscale;
    options->crop = FALSE;
}
#endif /*TRANSFORMS_SUPPORTED*/

/* The options of encode() that apply to JPEG data too: they don't
 * change the image data. libjpeg needs them before it starts
 * compressing, and progressive after the colour space. */
static void set_coding_options(struct svalue *map,
                               struct jpeg_compress_struct *cinfo)
{
   INT32 p, q;

   if (parameter_int(map,param_optimize,&p))
   {
      cinfo->optimize_coding=!!p;
   }

   if (parameter_int(map,param_x_density,&p) &&
       parameter_int(map,param_y_density,&q))
   {
      cinfo->X_density=p;
      cinfo->Y_density=q;
      cinfo->density_unit=1;
   }

   if (parameter_int(map,param_density,&p))
   {
      cinfo->X_density=p;
      cinfo->Y_density=p;
      cinfo->density_unit=1;
   }

   if (parameter_int(map,param_density_unit,&p))
      cinfo->density_unit=p;

   if (parameter_int(map,param_progressive,&p) && p)
      jpeg_simple_progression(cinfo);
}

/* Compress the image. This is called when other threads are allowed to
 * run, so errors are only noted in the error manager. */
static void low_write_image(struct jpeg_compress_struct *cinfo,
                            struct image *img, unsigned char *tmp)
{
   JSAMPROW row_pointer[8];
   INT32 y=img->ysize;
   rgb_group *s=img->img;

   while (y)
   {
      int n,i,y2=y;
      if (y2>8) y2=8;
      n=img->xsize*y2;
      i=0;
      while (n--)
         tmp[i++]=s->r, tmp[i++]=s->g, tmp[i++]=s->b, s++;

      for (i=0; i<8; i++)
         row_pointer[i]=tmp+img->xsize*3*i;
      jpeg_write_scanlines(cinfo, row_pointer, y2);

      y-=y2;
   }
}

static void write_image(struct jpeg_compress_struct *cinfo,
                        struct image *img, unsigned char *tmp)
{
   struct my_error_mgr *em=(struct my_error_mgr *)cinfo->err;

   em->unlocked=1;
   if (!setjmp(em->jmp))
      low_write_image(cinfo, img, tmp);
   em->unlocked=0;
}

/*! @decl string(8bit) encode(Image.Image image, mapping|void options)
 *! @decl string(8bit) encode(string(8bit) jpeg, mapping|void options)
 *!
 *! Encodes an image as JPEG, or makes changes to JPEG data.
 *!
 *! @param image
 *!   The image to encode.
 *!
 *! @param jpeg
 *!   JPEG data to change. The image isn't decoded and encoded again, so
 *!   no quality is lost. Comments and markers are kept, unless
 *!   @[options] replaces them. This throws an error if Pike was built
 *!   without support for it, in which case @[FLIP_H] and the other
 *!   transform constants are missing as well.
 *!
 *! @param options
 *!   Options that aren't known, and most values of the wrong type, are
 *!   ignored. These options can be used both with an image and with
 *!   JPEG data:
 *! @mapping
 *!   @member int(0..1) "optimize"
 *!     Optimize the Huffman tables, which gives a smaller file but takes
 *!     more time. Defaults to @expr{1@} for images with less than 50000
 *!     pixels, otherwise @expr{0@}. For JPEG data it's always
 *!     @expr{0@} by default.
 *!   @member int(0..1) "progressive"
 *!     Make a progressive JPEG, which can be shown in increasing quality
 *!     while it's loaded. Defaults to @expr{0@}, also for JPEG data that
 *!     is progressive.
 *!   @member int(0..1) "grayscale"
 *!     Make a grayscale image. Defaults to @expr{0@}.
 *!   @member int "density"
 *!     The density of the image, both horizontally and vertically. The
 *!     unit is pixels per inch, unless @expr{"density_unit"@} is given.
 *!   @member int "x_density"
 *!   @member int "y_density"
 *!     The horizontal and vertical density. Both must be given, otherwise
 *!     they are ignored. The unit is pixels per inch, unless
 *!     @expr{"density_unit"@} is given.
 *!   @member int(0..2) "density_unit"
 *!     The unit of the densities:
 *!     @int
 *!       @value 0
 *!         No unit. The densities only give the aspect ratio of the
 *!         pixels.
 *!       @value 1
 *!         Pixels per inch.
 *!       @value 2
 *!         Pixels per centimeter.
 *!     @endint
 *!   @member string(8bit) "comment"
 *!     A comment to store in the file, at most 65533 bytes long. It
 *!     replaces all comments in @[jpeg].
 *!   @member mapping(int:string(8bit)|array(string(8bit))) "marker"
 *!     Application markers and comments to store in the file, where the
 *!     index is one of the constants in @[Marker], e.g.
 *!     @[Marker.APP1]. An array gives several markers of the same
 *!     type. Each string can be at most 65533 bytes long. The markers
 *!     replace all of the same type in @[jpeg], so an empty array
 *!     removes them.
 *! @endmapping
 *!
 *!   These options are only used when encoding an image:
 *! @mapping
 *!   @member int(0..100) "quality"
 *!     The quality of the result. A higher value gives a better image and
 *!     a larger file. Defaults to @expr{75@}.
 *!   @member int(0..1) "baseline"
 *!     Limit the values in the quantization tables to 255, as baseline
 *!     JPEG requires. Defaults to @expr{0@} if @expr{"quality"@} is less
 *!     than 25, otherwise @expr{1@}.
 *!   @member mapping(int(0..3):array(array(int))) "quant_tables"
 *!     Quantization tables to use instead of those given by
 *!     @expr{"quality"@}, in the same format as from
 *!     @[quant_tables()]. Table 0 is used for the brightness and table 1
 *!     for the colors.
 *!   @member int(1..100) "smoothing"
 *!     Smooth the image before it's encoded. A higher value smooths it
 *!     more. The default is no smoothing.
 *!   @member int "method"
 *!     The DCT method to use, one of @[ISLOW], @[IFAST], @[FLOAT],
 *!     @[DEFAULT] and @[FASTEST]. Other values are ignored. Defaults to
 *!     @[DEFAULT].
 *! @endmapping
 *!
 *!   This option is only used with JPEG data:
 *! @mapping
 *!   @member int "transform"
 *!     Flip or rotate the image. One of @[NONE], @[FLIP_H], @[FLIP_V],
 *!     @[ROT_90], @[ROT_180], @[ROT_270], @[TRANSPOSE] and
 *!     @[TRANSVERSE].
 *! @endmapping
 *!
 *! @note
 *!   The transforms move whole blocks of pixels. If the width or height
 *!   isn't a multiple of the block size, usually 8 or 16 pixels, the
 *!   last few columns or rows can't be moved correctly and will look
 *!   wrong.
 *!
 *! @note
 *!   The result isn't identical to the original image even if the quality
 *!   is 100.
 *!
 *! @example
 *!   // Rotate a photo without losing quality.
 *!   string jpeg = Stdio.read_file("photo.jpg");
 *!   jpeg = Image.JPEG.encode(jpeg, ([ "transform": Image.JPEG.ROT_90 ]));
 *!
 *! @seealso
 *!   @[decode()], @[quant_tables()]
 */

static void image_jpeg_encode(INT32 args)
{
   struct my_error_mgr errmgr;
   struct my_destination_mgr destmgr;
   struct jpeg_compress_struct cinfo;
   struct image *img = NULL;

   struct my_source_mgr srcmgr;
   struct my_decompress_struct mds;

   unsigned char *tmp = NULL;

   struct jpeg_state st = { NULL, NULL, NULL, NULL };
   ONERROR uwp;

   if (args<1
       || (TYPEOF(sp[-args]) != T_OBJECT && TYPEOF(sp[-args]) != T_STRING)
       || (TYPEOF(sp[-args]) == T_OBJECT &&
	   !(img= get_storage(sp[-args].u.object,image_program)))
       || (args>1 && TYPEOF(sp[1-args]) != T_MAPPING))
      Pike_error("Image.JPEG.encode: Illegal arguments\n");

   SET_ONERROR(uwp, free_jpeg_state, &st);

   if (img) {
       /* Compression from Image.Image object */
       if (!img->img)
	   Pike_error("Image.JPEG.encode: Given image is empty.\n");

       st.tmp=tmp=malloc(img->xsize*3*8);
       if (!tmp)
	   Pike_error("Image.JPEG.encode: out of memory\n");
       /* init jpeg library objects */

       init_error_mgr(&errmgr);

       destmgr.pub.init_destination=my_init_destination;
       destmgr.pub.empty_output_buffer=my_empty_output_buffer;
       destmgr.pub.term_destination=my_term_destination;
       destmgr.buf=NULL;

       memset(&cinfo, 0, sizeof(cinfo));
       cinfo.err=&errmgr.pub;
       st.cinfo=&cinfo;

       jpeg_create_compress(&cinfo);

       cinfo.dest=(struct jpeg_destination_mgr*)&destmgr;

       cinfo.image_width=img->xsize;
       cinfo.image_height=img->ysize;
       cinfo.input_components=3;     /* 1 */
       cinfo.in_color_space=JCS_RGB; /* JCS_GRAYSCALE */

       jpeg_set_defaults(&cinfo);

       cinfo.optimize_coding=(img->xsize*img->ysize)<50000;
   } else {
       /* "Compression" from JPEG block */
#ifdef TRANSFORMS_SUPPORTED
       jpeg_transform_info transformoption;
       jvirt_barray_ptr *src_coef_arrays, *dst_coef_arrays;
#else
       Pike_error("Image.JPEG.encode: Raw JPEG data transformation not allowed"
                  " when Pike is compiled with this version of libjpeg.\n");
#endif /*TRANSFORMS_SUPPORTED*/

       init_error_mgr(&errmgr);

       destmgr.pub.init_destination=my_init_destination;
       destmgr.pub.empty_output_buffer=my_empty_output_buffer;
       destmgr.pub.term_destination=my_term_destination;
       destmgr.buf=NULL;

       memset(&cinfo, 0, sizeof(cinfo));
       cinfo.err=&errmgr.pub;
       st.cinfo=&cinfo;

       jpeg_create_compress(&cinfo);

       cinfo.dest=(struct jpeg_destination_mgr*)&destmgr;

       memset(&mds, 0, sizeof(mds));
       st.mds=&mds;
       init_src(sp[-args].u.string, &errmgr, &srcmgr, &mds);

#ifdef TRANSFORMS_SUPPORTED
       set_jpeg_transform_options(args, &transformoption);
       jtransform_request_workspace(&mds.cinfo, &transformoption);
       src_coef_arrays = jpeg_read_coefficients(&mds.cinfo);

       jpeg_copy_critical_parameters(&mds.cinfo, &cinfo);

       dst_coef_arrays = jtransform_adjust_parameters(&mds.cinfo, &cinfo,
						      src_coef_arrays,
						      &transformoption);
       if (args>1)
          set_coding_options(sp+1-args, &cinfo);
       jpeg_write_coefficients(&cinfo, dst_coef_arrays);
#endif /*TRANSFORMS_SUPPORTED*/

       my_copy_jpeg_markers(args, &mds, &cinfo);
       /*jcopy_markers_execute(&mds.cinfo, &cinfo, JCOPYOPT_ALL);*/
#ifdef TRANSFORMS_SUPPORTED
       jtransform_execute_transformation(&mds.cinfo, &cinfo,
					 src_coef_arrays,
					 &transformoption);
#endif /*TRANSFORMS_SUPPORTED*/
   }

   /* check configuration (JPEG data got the options it can use above) */
   if (img && args>1)
   {
      INT32 p,q=75;

      p=-1;
      if (parameter_int(sp+1-args,param_quality,&q)) {
	 if (q<25) p=0; else p=1;
      }
      if (parameter_int(sp+1-args,param_baseline,&p) || p!=-1)
      {
	 if (q<0) q=0; else if (q>100) q=100;
	 jpeg_set_quality(&cinfo, q, (boolean)(!!p));
      }

      if (parameter_int(sp+1-args,param_grayscale,&p) && p)
      {
	 jpeg_set_colorspace(&cinfo,JCS_GRAYSCALE);
	 cinfo.input_components=3;     /* 1 */
	 cinfo.in_color_space=JCS_RGB; /* JCS_GRAYSCALE */
      }

      if (parameter_int(sp+1-args,param_smoothing,&p))
      {
	 if (p<1) p=1; else if (p>100) p=100;
	 cinfo.smoothing_factor=p;
      }

      if (parameter_int(sp+1-args,param_method,&p)
	  && (p==JDCT_IFAST ||
	      p==JDCT_FLOAT ||
	      p==JDCT_DEFAULT ||
	      p==JDCT_ISLOW ||
	      p==JDCT_FASTEST))
	 cinfo.dct_method=p;

      parameter_qt(sp+1-args,param_quant_tables,&cinfo);

      set_coding_options(sp+1-args, &cinfo);
   }

   if (img) {
       jpeg_start_compress(&cinfo, TRUE);
   }

   if (args>1)
   {
      parameter_comment(sp+1-args,param_comment,&cinfo);
      parameter_marker(sp+1-args,param_marker,&cinfo);
   }

   if (img) {
       /* Compression from Image.Image object */
       IMAGE_THREADS_ALLOW();
       write_image(&cinfo, img, tmp);
       IMAGE_THREADS_DISALLOW();
       if (errmgr.failed) my_throw_error(&errmgr);
   } else {
       /* "Compression" from JPEG block */

   }
   jpeg_finish_compress(&cinfo);

   if (!img)
     jpeg_finish_decompress(&mds.cinfo);

   pop_n_elems(args);
   push_string(my_result_and_clean(&cinfo));

   CALL_AND_UNSET_ONERROR(uwp);
}

/*! @decl Image.Image decode(string(8bit) data, mapping|void options)
 *!
 *! Decodes a JPEG image.
 *!
 *! @param options
 *!   Options that aren't known are ignored.
 *! @mapping
 *!   @member int(1..) "scale_num"
 *!   @member int(1..) "scale_denom"
 *!     Scale the image by @expr{scale_num/scale_denom@} while decoding,
 *!     which is faster than scaling it afterwards. Both must be given,
 *!     otherwise they are ignored. 1/1, 1/2, 1/4 and 1/8 always work.
 *!     Other values depend on the version of libjpeg, which uses the
 *!     closest scale it supports.
 *!   @member int(0..1) "fancy_upsampling"
 *!     Interpolate the colors if they are stored with a lower resolution
 *!     than the brightness. Defaults to @expr{1@}.
 *!   @member int(0..1) "block_smoothing"
 *!     Smooth the edges between blocks in progressive images that are
 *!     incomplete. Defaults to @expr{1@}.
 *!   @member int "method"
 *!     The DCT method to use, one of @[ISLOW], @[IFAST], @[FLOAT],
 *!     @[DEFAULT] and @[FASTEST]. Other values are ignored. Defaults to
 *!     @[DEFAULT].
 *!   @member mapping(int(0..3):array(array(int))) "quant_tables"
 *!     Quantization tables to use instead of those in the file, in the
 *!     same format as from @[quant_tables()].
 *! @endmapping
 *!
 *! @throws
 *!   Throws an error if @[data] isn't a JPEG image, or if it's too
 *!   damaged to decode.
 *!
 *! @note
 *!   There is no error if the end of the image is missing. The missing
 *!   part is usually gray.
 *!
 *! @note
 *!   Lossless JPEG images and images with more than 8 bits per color
 *!   aren't supported by most versions of libjpeg.
 *!
 *! @seealso
 *!   @[_decode()], @[exif_decode()], @[encode()]
 */

/*! @decl mapping(string:mixed) _decode(string(8bit) data, @
 *!                                     mapping|void options)
 *!
 *! Decodes a JPEG image, and gives information about it.
 *!
 *! @param options
 *!   The same options as for @[decode()].
 *!
 *! @returns
 *!   The same information as @[decode_header()], and also:
 *!   @mapping
 *!     @member Image.Image "image"
 *!       The image.
 *!     @member mapping(int(0..3):array(array(int))) "quant_tables"
 *!       The quantization tables, in the same format as from
 *!       @[quant_tables()].
 *!     @member int(0..100) "quality"
 *!       The quality the image was probably encoded with. It's a guess
 *!       from the quantization tables, and only correct for programs that
 *!       use the same tables as libjpeg.
 *!   @endmapping
 *!
 *! @throws
 *!   Throws an error in the same cases as @[decode()].
 *!
 *! @seealso
 *!   @[decode()], @[decode_header()], @[exif_decode()]
 */

/*! @decl mapping(string:mixed) decode_header(string(8bit) data)
 *!
 *! Gives information about a JPEG image without decoding the image
 *! itself.
 *!
 *! @returns
 *!   @mapping
 *!     @member string "type"
 *!       The MIME type, always @expr{"image/jpeg"@}.
 *!     @member int "xsize"
 *!     @member int "ysize"
 *!       The size of the image in the file. The options
 *!       @expr{"scale_num"@} and @expr{"scale_denom"@} of @[_decode()]
 *!       don't change these.
 *!     @member float "xdpi"
 *!     @member float "ydpi"
 *!       The density in pixels per inch. Only present if the density has
 *!       a unit.
 *!     @member int "x_density"
 *!     @member int "y_density"
 *!       The density, in the unit given by @expr{"density_unit"@}.
 *!     @member int(0..2) "density_unit"
 *!       The unit of the densities:
 *!       @int
 *!         @value 0
 *!           No unit. The densities only give the aspect ratio of the
 *!           pixels.
 *!         @value 1
 *!           Pixels per inch.
 *!         @value 2
 *!           Pixels per centimeter.
 *!       @endint
 *!     @member int "num_components"
 *!       The number of color channels.
 *!     @member string "color_space"
 *!       How the colors are stored in the file. One of
 *!       @expr{"GRAYSCALE"@}, @expr{"RGB"@}, @expr{"YUV"@},
 *!       @expr{"CMYK"@}, @expr{"YCCK"@}, @expr{"UNKNOWN"@} and
 *!       @expr{"?"@}. The decoded image is always RGB.
 *!     @member int(0..1) "adobe_marker"
 *!       @expr{1@} if the file has an Adobe marker.
 *!     @member string(8bit) "comment"
 *!       The first comment. Only present if there is one.
 *!     @member mapping(int(0..255):string(8bit)|array(string(8bit))) "marker"
 *!       The application markers and comments. The index can be compared
 *!       with the constants in @[Marker]. The value is an array if there
 *!       are several of the same type, in the same order as in the file.
 *!       @[Marker.APP0] isn't included.
 *!   @endmapping
 *!
 *! @throws
 *!   Throws an error if @[data] isn't a JPEG image.
 *!
 *! @seealso
 *!   @[_decode()], @[Image.Dims.get_JPEG()]
 */

/* Decompress the image. This is called when other threads are allowed to
 * run, so errors are only noted in the error manager. */
static void low_read_image(struct jpeg_decompress_struct *cinfo,
                           struct image *img, unsigned char *tmp)
{
   JSAMPROW row_pointer[8];
   int bytes_per_pixel=cinfo->output_components;
   INT32 y=img->ysize;
   rgb_group *d=img->img;
   int i;

   for (i=0; i<8; i++)
      row_pointer[i]=tmp+img->xsize*bytes_per_pixel*i;

   while (y)
   {
      unsigned char *s=tmp;
      int n,m;

      if (y<8) n=y; else n=8;

      n=jpeg_read_scanlines(cinfo, row_pointer, n);
      /* read 8 rows */

      m=img->xsize*n;
      if (cinfo->out_color_space == JCS_RGB) {
         while (m--)
            d->r=*(s++),
            d->g=*(s++),
            d->b=*(s++),d++;
      } else if (cinfo->out_color_space == JCS_CMYK) {
         while (m--) {
            d->r = (s[0] * s[3]) / 255;
            d->g = (s[1] * s[3]) / 255;
            d->b = (s[2] * s[3]) / 255;
            s += 4;
            d++;
         }
      } else {
         while (m--)
            d->r = d->g = d->b = *(s++), d++;
      }
      y-=n;
   }
}

static void read_image(struct jpeg_decompress_struct *cinfo,
                       struct image *img, unsigned char *tmp)
{
   struct my_error_mgr *em=(struct my_error_mgr *)cinfo->err;

   em->unlocked=1;
   if (!setjmp(em->jmp))
      low_read_image(cinfo, img, tmp);
   em->unlocked=0;
}

enum { IMG_DECODE_MUCH,IMG_DECODE_IMAGE,IMG_DECODE_HEADER };

static void img_jpeg_decode(INT32 args,int mode)
{
   struct my_error_mgr errmgr;
   struct my_source_mgr srcmgr;
   struct my_decompress_struct mds;

   struct object *o=NULL;
   struct image *img=NULL;

   unsigned char *tmp;

   int n=0;

   struct jpeg_state st = { NULL, NULL, NULL, NULL };
   ONERROR uwp;

   if (args<1
       || TYPEOF(sp[-args]) != T_STRING
       || (args>1 && TYPEOF(sp[1-args]) != T_MAPPING))
      Pike_error("Image.JPEG.decode: Illegal arguments\n");

   SET_ONERROR(uwp, free_jpeg_state, &st);

   /* init jpeg library objects */

   memset(&mds, 0, sizeof(mds));
   st.mds=&mds;
   init_src(sp[-args].u.string, &errmgr, &srcmgr, &mds);

   if (mds.cinfo.jpeg_color_space == JCS_CMYK ||
       mds.cinfo.jpeg_color_space == JCS_YCCK) {
     /* CMYK and YCCK will be decoded as CMYK, i.e. 4 bytes/pixel */
     mds.cinfo.out_color_space = JCS_CMYK;
   } else {
     /* Grayscale and RGB will be decoded as RGB, i.e. 3 bytes/pixel */
     mds.cinfo.out_color_space = JCS_RGB;
   }

   /* check configuration */

   if (args>1)
   {
      INT32 p,q;

      p=0;
      q=75;
      if (parameter_int(sp+1-args,param_method,&p)
	  && (p==JDCT_IFAST ||
	      p==JDCT_FLOAT ||
	      p==JDCT_DEFAULT ||
	      p==JDCT_ISLOW ||
	      p==JDCT_FASTEST))
	 mds.cinfo.dct_method=p;

      if (parameter_int(sp+1-args,param_fancy_upsampling,&p))
	 mds.cinfo.do_fancy_upsampling=!!p;

      if (parameter_int(sp+1-args,param_block_smoothing,&p))
	 mds.cinfo.do_block_smoothing=!!p;

      if (parameter_int(sp+1-args,param_scale_denom,&p)
	 &&parameter_int(sp+1-args,param_scale_num,&q))
	 mds.cinfo.scale_num=q,
	 mds.cinfo.scale_denom=p;

      parameter_qt_d(sp+1-args,param_quant_tables,&mds.cinfo);
   }

   if (mode!=IMG_DECODE_IMAGE)
   {
      struct mapping *markers;
      int got_comment = 0;

      /* standard header info */

      ref_push_string(literal_type_string); n++;
      push_static_text("image/jpeg");

      push_static_text("xsize"); n++;
      push_int(mds.cinfo.image_width);

      push_static_text("ysize"); n++;
      push_int(mds.cinfo.image_height);

      push_static_text("xdpi"); n++;
      push_static_text("ydpi"); n++;
      switch (mds.cinfo.density_unit)
      {
	 default:
	    pop_n_elems(2); n-=2;
	    break;
	 case 1:
	    push_float( mds.cinfo.X_density );
	    stack_swap();
	    push_float( mds.cinfo.Y_density );
	    break;
	 case 2:
            push_float( (FLOAT_TYPE)(mds.cinfo.X_density/2.54) );
	    stack_swap();
            push_float( (FLOAT_TYPE)(mds.cinfo.Y_density/2.54) );
	    break;
      }

      /* JPEG special header */

      push_static_text("num_components"); n++;
      push_int(mds.cinfo.num_components);

      push_static_text("color_space"); n++;
      switch (mds.cinfo.jpeg_color_space)
      {
	 case JCS_UNKNOWN:	push_static_text("UNKNOWN"); break;
	 case JCS_GRAYSCALE:	push_static_text("GRAYSCALE"); break;
	 case JCS_RGB:		push_static_text("RGB"); break;
	 case JCS_YCbCr:	push_static_text("YUV"); break;
	 case JCS_CMYK:		push_static_text("CMYK"); break;
	 case JCS_YCCK:		push_static_text("YCCK"); break;
	 default:		push_static_text("?"); break;
      }

      push_static_text("density_unit"); n++;
      push_int(mds.cinfo.density_unit);

      push_static_text("x_density"); n++;
      push_int(mds.cinfo.X_density);

      push_static_text("y_density"); n++;
      push_int(mds.cinfo.Y_density);

      push_static_text("adobe_marker"); n++;
      push_int(mds.cinfo.saw_Adobe_marker);

      ref_push_string(param_marker); n++;
      push_mapping(markers = allocate_mapping(mds.first_marker?10:0));
      while (mds.first_marker)
      {
	 struct my_marker *mm=mds.first_marker;
	 struct svalue *val;
	 push_int(mm->id);
	 if ((val = low_mapping_lookup(markers, Pike_sp-1))) {
	    if (TYPEOF(*val) == T_STRING) {
	       /* Both values are strings. */
	       ref_push_string(val->u.string);
	       push_string(make_shared_binary_string((char *)mm->data,
						     mm->len));
	       f_aggregate(2);
	    } else {
	       struct array *old = val->u.array;
	       struct array *new;
	       push_string(make_shared_binary_string((char *)mm->data,
						     mm->len));

	       /* Make sure not to free the old array in place
		* on realloc, as that would invalidate the mapping.
		*/
	       add_ref(old);

	       new = append_array(old, Pike_sp-1);
	       pop_stack();
	       if (new == old) {
		 /* Array modified in place.
		  * No need to reassign it.
		  * Remove the extra reference from above.
		  */
		 free_array(old);
                 pop_stack();    /* Zap mm->id from the stack. */
		 goto next_marker;
	       }
	       /* The reference we added to old has migrated to new.
		* Pass it along to the stack.
		*/
	       push_array(new);
	    }
	 } else {
	    push_string(make_shared_binary_string((char *)mm->data, mm->len));
	 }
	 mapping_insert(markers, Pike_sp-2, Pike_sp-1);
	 if ((mm->id == JPEG_COM) && !got_comment) {
	    /* First comment - Add the comment to the main mapping too. */
	    stack_swap();
	    pop_stack();	/* Zap mm->id from the stack. */
	    ref_push_string(param_comment);
	    stack_swap();	/* And replace it with "comment". */
	    n++;		/* One more element for the main mapping. */
	    got_comment = 1;
	 } else {
	    pop_n_elems(2);
	 }
      next_marker:
	 mds.first_marker=mm->next;
	 free(mm);
      }
   }

   while (mds.first_marker)
   {
     struct my_marker *mm=mds.first_marker;
     mds.first_marker=mm->next;
     free(mm);
   }

   if (mode!=IMG_DECODE_HEADER)
   {
      int bytes_per_pixel;
      INT32 bytes_needed;

      jpeg_start_decompress(&mds.cinfo);
      bytes_per_pixel = mds.cinfo.output_components;

      st.o=o=clone_object(image_program,0);
      img=get_storage(o,image_program);
      if (!img) Pike_error("image no image? foo?\n"); /* should never happen */
      if (DO_INT32_MUL_OVERFLOW(sizeof(*img->img), mds.cinfo.output_width,
			        &bytes_needed)
	  || DO_INT32_MUL_OVERFLOW(bytes_needed, mds.cinfo.output_height,
		                   &bytes_needed))
	 Pike_error("Image.JPEG.decode: Image too large (>%d bytes).\n", MAX_INT32);
      img->img=malloc(bytes_needed);
      if (!img->img)
	 Pike_error("Image.JPEG.decode: out of memory\n");
      img->xsize=mds.cinfo.output_width;
      img->ysize=mds.cinfo.output_height;

      st.tmp=tmp=malloc(8 * mds.cinfo.output_width * bytes_per_pixel);
      if (!tmp)
	 Pike_error("Image.JPEG.decode: out of memory\n");

      THREADS_ALLOW();
      read_image(&mds.cinfo, img, tmp);
      THREADS_DISALLOW();
      if (errmgr.failed) my_throw_error(&errmgr);

      if (mode!=IMG_DECODE_IMAGE)
      {
	 int i,m,j;

	 push_static_text("quant_tables");
	 for (i=m=0; i<NUM_QUANT_TBLS; i++)
	 {
	    if (mds.cinfo.quant_tbl_ptrs[i])
	    {
	       push_int(i);
	       for (j=0; j<DCTSIZE2; j++)
	       {
		  push_int(mds.cinfo.quant_tbl_ptrs[i]->quantval[j]);
		  if (!((j+1)%DCTSIZE))
		     f_aggregate(DCTSIZE);
	       }
	       f_aggregate(DCTSIZE);
	       m++;
	    }
	 }
	 f_aggregate_mapping(m*2);
	 n++;

	 if (mds.cinfo.quant_tbl_ptrs[0])
	 {
	    int q=mds.cinfo.quant_tbl_ptrs[0]->quantval[4*DCTSIZE+4];
	    int a=0,b=100,c,w;
	    do
	    {
	       c=(b+a)/2;
	       w=reverse_quality[c];
	       if (w==q) break;
	       else if (w>q) a=++c;
	       else b=c;
	    } while (b>a);
            /* The value is 1 for both 99 and 100. */
            if (q==1 && mds.cinfo.quant_tbl_ptrs[0]->quantval[DCTSIZE2-1]==1)
               c=100;
	    push_static_text("quality");
	    push_int(c);
	    n++;
	 }
      }

      /* The image is complete, so don't call jpeg_finish_decompress(),
       * which fails if there is something wrong after it. */
   }
   st.o=NULL;				/* The result, if any. */
   CALL_AND_UNSET_ONERROR(uwp);

   if (mode==IMG_DECODE_IMAGE)
   {
      pop_n_elems(args);
      push_object(o);
      return;
   }
   else if (mode==IMG_DECODE_MUCH)
   {
      push_static_text("image");
      push_object(o);
      n++;
   }

   f_aggregate_mapping(n*2);
   while (args--)
   {
      stack_swap();
      pop_stack();
   }
}

void image_jpeg_decode(INT32 args)
{
   img_jpeg_decode(args,IMG_DECODE_IMAGE);
}

void image_jpeg_decode_header(INT32 args)
{
   img_jpeg_decode(args,IMG_DECODE_HEADER);
}

void image_jpeg__decode(INT32 args)
{
   img_jpeg_decode(args,IMG_DECODE_MUCH);
}

/*! @decl mapping(int(0..3):array(array(int))) quant_tables(int(0..100)|void quality)
 *!
 *! Gives the quantization tables that @[encode()] uses for a quality.
 *!
 *! @returns
 *!   The tables, each as an array of 8 rows with 8 values. Table 0 is
 *!   used for the brightness and table 1 for the colors. Higher values
 *!   mean that more detail is lost. The mapping is empty if @[quality]
 *!   isn't given.
 *!
 *! @note
 *!   The values aren't limited to 255 for low qualities, as with the
 *!   option @expr{"baseline": 0@} of @[encode()].
 *!
 *! @seealso
 *!   @[encode()], @[_decode()]
 */
void image_jpeg_quant_tables(INT32 args)
{
   struct my_error_mgr errmgr;
   struct my_destination_mgr destmgr;
   struct jpeg_compress_struct cinfo;
   int i,m,j;
   INT_TYPE q = -1;

   struct jpeg_state st = { NULL, NULL, NULL, NULL };
   ONERROR uwp;

   if (args)
      get_all_args(NULL,args,"%i",&q);

   SET_ONERROR(uwp, free_jpeg_state, &st);

   init_error_mgr(&errmgr);

   destmgr.pub.init_destination=my_init_destination;
   destmgr.pub.empty_output_buffer=my_empty_output_buffer;
   destmgr.pub.term_destination=my_term_destination;
   destmgr.buf=NULL;

   memset(&cinfo, 0, sizeof(cinfo));
   cinfo.err=&errmgr.pub;
   st.cinfo=&cinfo;

   jpeg_create_compress(&cinfo);

   cinfo.dest=(struct jpeg_destination_mgr*)&destmgr;

   cinfo.image_width=17;
   cinfo.image_height=17;
   cinfo.input_components=3;
   cinfo.in_color_space=JCS_RGB;

   if (args)
      jpeg_set_quality(&cinfo,q,0);

   for (i=m=0; i<NUM_QUANT_TBLS; i++)
   {
      if (cinfo.quant_tbl_ptrs[i])
      {
	 push_int(i);
	 for (j=0; j<DCTSIZE2; j++)
	 {
	    push_int(cinfo.quant_tbl_ptrs[i]->quantval[j]);
	    if (!((j+1)%DCTSIZE))
	       f_aggregate(DCTSIZE);
	 }
	 f_aggregate(DCTSIZE);
	 m++;
      }
   }
   f_aggregate_mapping(m*2);

   CALL_AND_UNSET_ONERROR(uwp);
}

#endif /* HAVE_JPEGLIB_H */

/*! @decl constant IFAST
 *! DCT method: integers, faster but less accurate than @[ISLOW].
 */

/*! @decl constant FLOAT
 *! DCT method: floating point. The result can differ slightly between
 *! machines.
 */

/*! @decl constant DEFAULT
 *! DCT method: the default of libjpeg, normally the same as @[ISLOW].
 */

/*! @decl constant ISLOW
 *! DCT method: integers, slower but more accurate than @[IFAST].
 */

/*! @decl constant FASTEST
 *! DCT method: the one libjpeg considers fastest, normally the same as
 *! @[IFAST].
 */

/*! @decl constant NONE
 *! Transform for @[encode()]: leave the image as it is.
 */

/*! @decl constant FLIP_H
 *! Transform for @[encode()]: mirror the image left to right.
 */

/*! @decl constant FLIP_V
 *! Transform for @[encode()]: mirror the image top to bottom.
 */

/*! @decl constant ROT_90
 *! Transform for @[encode()]: rotate the image 90 degrees clockwise.
 */

/*! @decl constant ROT_180
 *! Transform for @[encode()]: rotate the image 180 degrees.
 */

/*! @decl constant ROT_270
 *! Transform for @[encode()]: rotate the image 270 degrees clockwise.
 */

/*! @decl constant TRANSPOSE
 *! Transform for @[encode()]: mirror the image in the diagonal from the
 *! upper left corner, so that rows become columns.
 */

/*! @decl constant TRANSVERSE
 *! Transform for @[encode()]: mirror the image in the diagonal from the
 *! upper right corner.
 */

/*! @class Marker
 *!
 *! The marker types, for the option @expr{"marker"@} of @[encode()] and
 *! the result of @[_decode()].
 */

/*! @decl constant EOI
 *! End of image. Not useful with @[encode()].
 */

/*! @decl constant RST0
 *! The first restart marker. Not useful with @[encode()].
 */

/*! @decl constant COM
 *! Comment.
 */

/*! @decl constant APP0
 *! Application marker used for JFIF. @[encode()] writes a JFIF marker
 *! by itself when it's needed.
 */

/*! @decl constant APP1
 *! Application marker used for EXIF and XMP data.
 */

/*! @decl constant APP2
 *! Application marker used for ICC color profiles.
 */

/*! @decl constant APP3
 *! @decl constant APP4
 *! @decl constant APP5
 *! @decl constant APP6
 *! @decl constant APP7
 *! @decl constant APP8
 *! @decl constant APP9
 *! @decl constant APP10
 *! @decl constant APP11
 *! @decl constant APP12
 *! Application markers without a common use.
 */

/*! @decl constant APP13
 *! Application marker used by Photoshop.
 */

/*! @decl constant APP14
 *! Application marker used by Adobe, which tells how the colors are
 *! stored.
 */

/*! @decl constant APP15
 *! Application marker without a common use.
 */

/*! @endclass
 */

/*! @endmodule
 */

/*! @endmodule
 */

/*** module init & exit & stuff *****************************************/


PIKE_MODULE_EXIT
{
   if (!param_baseline) return;
   free_string(param_baseline);
   free_string(param_quality);
   free_string(param_optimize);
   free_string(param_smoothing);
   free_string(param_x_density);
   free_string(param_y_density);
   free_string(param_density);
   free_string(param_density_unit);
   free_string(param_method);
   free_string(param_progressive);
   free_string(param_fancy_upsampling);
   free_string(param_quant_tables);
   free_string(param_block_smoothing);
   free_string(param_scale_denom);
   free_string(param_scale_num);
   free_string(param_grayscale);
   free_string(param_marker);
   free_string(param_comment);
   free_string(param_transform);
}

PIKE_MODULE_INIT
{
#ifdef HAVE_JPEGLIB_H
    image_program = PIKE_MODULE_IMPORT(Image, image_program);
    if(!image_program) {
       yyerror("Could not load Image module.");
       return;
    }
    image_threads_unlocked_p =
      PIKE_MODULE_IMPORT_SYMBOL("Image.image_threads_unlocked", "Image");
    image_replace_waiting_p =
      PIKE_MODULE_IMPORT_SYMBOL("Image.image_replace_waiting", "Image");
    if (!image_threads_unlocked_p || !image_replace_waiting_p) {
       yyerror("Could not load Image module.");
       return;
    }

#define tOptions tMap(tStr,tOr3(					\
    tInt,								\
    tStr,								\
    tMap(tInt,tOr(tStr,tArr(tOr3(tInt,tStr,tArr(tInt)))))))

    ADD_FUNCTION("decode",image_jpeg_decode,tFunc(tStr tOr(tVoid,tOptions),tObj),0);
    ADD_FUNCTION("_decode",image_jpeg__decode,tFunc(tStr tOr(tVoid,tOptions),tMap(tStr,tMixed)),0);
    ADD_FUNCTION("decode_header",image_jpeg_decode_header,
                 tFunc(tStr tOr(tVoid,tOptions),tMap(tStr,tOr4(tStr,tInt,tFlt,
                      tMap(tInt,tOr(tStr,tArr(tStr)))))),0);
    ADD_FUNCTION("encode",image_jpeg_encode,tFunc(tOr(tObj,tStr) tOr(tVoid,tOptions),tStr),0);

   add_integer_constant("IFAST", JDCT_IFAST, 0);
   add_integer_constant("FLOAT", JDCT_FLOAT, 0);
   add_integer_constant("DEFAULT", JDCT_DEFAULT, 0);
   add_integer_constant("ISLOW", JDCT_ISLOW, 0);
   add_integer_constant("FASTEST", JDCT_FASTEST, 0);
#ifdef TRANSFORMS_SUPPORTED
   add_integer_constant("FLIP_H", JXFORM_FLIP_H, 0);
   add_integer_constant("FLIP_V", JXFORM_FLIP_V, 0);
   add_integer_constant("NONE", JXFORM_NONE, 0);
   add_integer_constant("ROT_90", JXFORM_ROT_90, 0);
   add_integer_constant("ROT_180", JXFORM_ROT_180, 0);
   add_integer_constant("ROT_270", JXFORM_ROT_270, 0);
   add_integer_constant("TRANSPOSE", JXFORM_TRANSPOSE, 0);
   add_integer_constant("TRANSVERSE", JXFORM_TRANSVERSE, 0);
#endif /*TRANSFORMS_SUPPORTED*/
   ADD_FUNCTION("quant_tables",image_jpeg_quant_tables,
		tFunc(tOr(tVoid,tInt),tMap(tInt,tArr(tArr(tInt)))),0);


   start_new_program();

   add_integer_constant("EOI",JPEG_EOI,0);
   add_integer_constant("RST0",JPEG_RST0,0);
   add_integer_constant("COM",JPEG_COM,0);
   add_integer_constant("APP0",JPEG_APP0,0);
   add_integer_constant("APP1",JPEG_APP0+1,0);
   add_integer_constant("APP2",JPEG_APP0+2,0);
   add_integer_constant("APP3",JPEG_APP0+3,0);
   add_integer_constant("APP4",JPEG_APP0+4,0);
   add_integer_constant("APP5",JPEG_APP0+5,0);
   add_integer_constant("APP6",JPEG_APP0+6,0);
   add_integer_constant("APP7",JPEG_APP0+7,0);
   add_integer_constant("APP8",JPEG_APP0+8,0);
   add_integer_constant("APP9",JPEG_APP0+9,0);
   add_integer_constant("APP10",JPEG_APP0+10,0);
   add_integer_constant("APP11",JPEG_APP0+11,0);
   add_integer_constant("APP12",JPEG_APP0+12,0);
   add_integer_constant("APP13",JPEG_APP0+13,0);
   add_integer_constant("APP14",JPEG_APP0+14,0);
   add_integer_constant("APP15",JPEG_APP0+15,0);

   push_program(end_program());
   f_call_function(1);
   simple_add_constant("Marker",sp-1,0);
   pop_stack();

#endif /* HAVE_JPEGLIB_H */

   param_baseline=make_shared_string("baseline");
   param_quality=make_shared_string("quality");
   param_optimize=make_shared_string("optimize");
   param_smoothing=make_shared_string("smoothing");
   param_x_density=make_shared_string("x_density");
   param_y_density=make_shared_string("y_density");
   param_density=make_shared_string("density");
   param_density_unit=make_shared_string("density_unit");
   param_method=make_shared_string("method");
   param_progressive=make_shared_string("progressive");
   param_scale_denom=make_shared_string("scale_denom");
   param_scale_num=make_shared_string("scale_num");
   param_fancy_upsampling=make_shared_string("fancy_upsampling");
   param_quant_tables=make_shared_string("quant_tables");
   param_block_smoothing=make_shared_string("block_smoothing");
   param_grayscale=make_shared_string("grayscale");
   param_marker=make_shared_string("marker");
   param_comment=make_shared_string("comment");
   param_transform=make_shared_string("transform");
}
