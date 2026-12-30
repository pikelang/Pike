/* -*- mode: C; c-basic-offset: 3; -*-
|| This file is part of Pike. For copyright information see COPYRIGHT.
|| Pike is distributed under GPL, LGPL and MPL. See the file COPYING
|| for more information.
*/

#include "global.h"

#define SPACE_CHAR 'i'

extern const unsigned char image_default_font[];
#define IMAGE_DEFAULT_FONT_SIZE 30560


/*! @module Image
 */

/*! @class Font
 *!
 *! Short technical documentation on a font file:
 *! This object adds the text-drawing and -creation
 *! capabilities of the @[Image] module.
 *!
 *! For simple usage, see @[write] and @[load].
 *!
 *! @note
 *!   @pre{
 *!	       struct file_head
 *!	       {
 *!		  unsigned INT32 cookie;   - 0x464f4e54
 *!		  unsigned INT32 version;  - 1
 *!		  unsigned INT32 chars;    - number of chars
 *!		  unsigned INT32 height;   - height of font
 *!		  unsigned INT32 baseline; - font baseline
 *!		  unsigned INT32 o[1];     - position of char_head's
 *!	       } *fh;
 *!	       struct char_head
 *!	       {
 *!		  unsigned INT32 width;    - width of this character
 *!		  unsigned INT32 spacing;  - spacing to next character
 *!		  unsigned char data[1];   - pixmap data (1byte/pixel)
 *!	       } *ch;
 *!
 *!            version 2:
 *!
 *!
 *!            	  On-disk syntax (everything in N.B.O), int is 4 bytes, a byte is 8 bits:
 *!
 *!            pos
 *!            	0   int cookie = 'FONT';     or 0x464f4e54
 *!            	4   int version = 2;         1 was the old version without the last four chars
 *!            	8   int numchars;            Always 256 in this version of the dump program
 *!            12   int height;              in (whole) pixels
 *!            16   int baseline;            in (whole) pixels
 *!            20   char direction;          1==right to left, 0 is left to right
 *!            21   char format;             Font format
 *!            22   char colortablep;        Colortable format
 *!            23   char kerningtablep;      Kerning table format
 *!
 *!            24   int offsets[numchars];   pointers into the data, relative to &cookie.
 *!            	    [colortable]
 *!            	    [kerningtable]
 *!
 *!            	  At each offset:
 *!
 *!
 *!            0   int width;               in pixels
 *!            4   int spacing;             in 1/1000:th of a pixels
 *!            8   char data[];             Enough data to plot width * font->height pixels
 *!            				    Please note that if width is 0, there is no data.
 *!
 *!            Font formats:
 *!            	id type
 *!            	 0 Raw 8bit data
 *!            	 1 RLE encoded data,  char length, char data,   70% more compact than raw data
 *!            	 2 ZLib compressed data                         60% more compact than RLE
 *!
 *!            Colortable types:
 *!            	 0 No colortable		 (the data is an alpha channel)
 *!            	 1 24bit RGB with alpha         (index->color, 256*4 bytes, rgba)
 *!            	 2 8bit Greyscale with alpha    (index->color, 256*2 bytes)
 *!
 *!            Kerningtable types:
 *!            	 0 No kerning table
 *!            	 1 numchars*numchars entries, each a signed char with the kerning value
 *!            	 2 numchar entries, each with a list of kerning pairs, like this:
 *!            	    int len
 *!            	    len * (short char, short value)
 *! @}
 *!
 *! @seealso
 *!  @[Image], @[Image.Image]
 */

#include "image_machine.h"

#include <sys/stat.h>


#ifdef HAVE_FCNTL_H
#include <fcntl.h>
#elif defined(HAVE_SYS_FCNTL_H)
#include <sys/fcntl.h>
#endif

#ifdef HAVE_NETINET_IN_H
#include <netinet/in.h>
#endif

#ifdef HAVE_WINSOCK2_H
#include <winsock2.h>
#elif defined(HAVE_WINSOCK_H)
#include <winsock.h>
#endif

#include <errno.h>

#include "stralloc.h"
#include "object.h"
#include "interpret.h"
#include "svalue.h"
#include "pike_threads.h"
#include "builtin_functions.h"
#include "module_support.h"

#include "image.h"

#ifdef HAVE_MMAP
#include <sys/mman.h>
#endif

#include "fdlib.h"

#include "bignum.h"


#define sp Pike_sp

extern struct program *font_program;
extern struct program *image_program;

#undef THIS
#define THIS (*(struct font **)(Pike_fp->current_storage))
#define THISOBJ (Pike_fp->current_object)

struct font
{
   unsigned long height;      /* height of character rectangles */
   unsigned long baseline;    /* baseline of characters */
#ifdef HAVE_MMAP
   unsigned long mmaped_size; /* if 0 - not mmaped: just free() mem */
#endif
   void *mem;         /* pointer to mmaped/malloced memory */
   unsigned long chars;       /* number of characters */
  double xspacing_scale; /* Fraction of spacing to use */
  double yspacing_scale; /* Fraction of spacing to use */
  enum {
    J_LEFT,
    J_RIGHT,
    J_CENTER
  } justification;
   struct _char
   {
      unsigned long width;   /* character rectangle has this width in pixels */
      unsigned long spacing; /* pixels to next character */
      unsigned char *pixels; /* character rectangle */
   } charinfo [1]; /* many!! */
};

/***************** init & exit *********************************/

static inline void free_font_struct(struct font *font)
{
   if (font)
   {
      if (font->mem && font->mem!=image_default_font)
      {
#ifdef HAVE_MMAP
         if (font->mmaped_size)
	    munmap(font->mem,font->mmaped_size);
#else
         free(font->mem);
#endif
      }
      free(font);
   }
}

#ifdef PIKE_NULL_IS_SPECIAL
static void init_font_struct(struct object *UNUSED(o))
{
  THIS=NULL;
}
#endif

static void exit_font_struct(struct object *UNUSED(obj))
{
   free_font_struct(THIS);
}

/***************** internals ***********************************/

/* Sizes are computed in doubles and INT64s, and limited to this, which
 * is too large for an image, so that they don't overflow. */
#define FONT_MAX_SIZE ((INT64)0x7fffffff)

static inline INT64 font_size_limit(double size)
{
  if (!(size > 0.0)) return 0;
  if (size > (double)FONT_MAX_SIZE) return FONT_MAX_SIZE;
  return (INT64)size;
}

/* The height of an image with the given number of lines. */
static INT64 font_text_height(struct font *this, int lines)
{
  if (lines < 2) return font_size_limit((double)this->height);
  return font_size_limit(this->height+
                         ((double)this->height*(double)(lines-1)*
                          (double)this->yspacing_scale)+1);
}

static inline INT64 char_space(struct font *this, INT32 c)
{
  if(c==0x20)
    return font_size_limit((double)this->height*this->xspacing_scale/4.5);
  else if(c==0x20+128)
    return font_size_limit((double)this->height*this->xspacing_scale/18);
  return font_size_limit((double)this->charinfo[c].spacing*
                         this->xspacing_scale);
}

static inline INT64 char_width(struct font *this, INT32 c)
{
  if(c==0x20 || c==0x20+128)  return 0;
  return this->charinfo[c].width;
}

static inline ptrdiff_t my_read(int fd, void *t, size_t towrite)
{
  ptrdiff_t res;
  while((res = fd_read(fd, t, towrite)) < 0)
  {
    switch(errno)
    {
     case EAGAIN: case EINTR:
      continue;

     default:
      res = 0;
      return 0;
    }
  }
  return res;
}

static inline off_t file_size(int fd)
{
  PIKE_STAT_T tmp;
  if((!fd_fstat(fd, &tmp)) &&
     ( tmp.st_mode & S_IFMT) == S_IFREG)
     return (off_t)tmp.st_size;
  return -1;
}

static inline void write_char(struct _char *ci,
			      rgb_group *pos,
			      INT32 xsize,
			      INT32 height)
{
   rgb_group *nl;
   INT32 x,y;
   unsigned char *p;
   p=ci->pixels;

   for (y=height; y>0; y--)
   {
      nl=pos+xsize;
      for (x=(INT32)ci->width; x>0; x--)
      {
	 int r,c;
	 if((c=255-*p)) {
	   if ((r=pos->r+c)>255)
	     pos->r=pos->g=pos->b=255;
	   else
	     pos->r=pos->g=pos->b=r;
	 }
	 pos++;
	 p++;
      }
      pos=nl;
   }
}

/***************** methods *************************************/

/*! @decl Image.Font|int load(string filename)
 *!  Loads a font file to this font object.
 *! @returns
 *!  Returns zero upon failure and a font object upon success.
 *! @param filename
 *!  The path to the font file.
 *! @seealso
 *!  @[write]
 */

#ifndef MAP_FAILED
#define MAP_FAILED	((void *)-1)
#endif

void font_load(INT32 args)
{
  struct file_head
  {
    unsigned INT32 cookie;
    unsigned INT32 version;
    unsigned INT32 chars;
    unsigned INT32 height;
    unsigned INT32 baseline;
    unsigned INT32 o[1];
  } *fh = NULL;
#ifdef HAVE_MMAP
  size_t mmaped_size = 0;
#endif
  int size = 0;
  char *filename = NULL;

  get_all_args(NULL, args, ".%c", &filename);

  if (!filename)
  {
    fh = (struct file_head *)image_default_font;
    size = IMAGE_DEFAULT_FONT_SIZE;
  } else {
    int fd = -1;

    do
    {
#ifdef FONT_DEBUG
      fprintf(stderr,"FONT open '%s'\n",sp[-args].u.string->str);
#endif
      fd = fd_open(filename,fd_RDONLY,0);
      if (errno == EINTR) check_threads_etc();
    } while(fd < 0 && errno == EINTR);

    if (fd >= 0)
    {
      size = file_size(fd);
      if (size > 0)
      {
	IMAGE_THREADS_ALLOW();
#ifdef HAVE_MMAP
	fh = (struct file_head *)
	  mmap(0, size, PROT_READ, MAP_SHARED, fd, 0);
	if (fh != (struct file_head *)MAP_FAILED)
	  mmaped_size = size;
	else
	{
#endif
	  fh = xalloc(size);
#ifdef FONT_DEBUG
	  fprintf(stderr,"FONT Malloced %p (%d)\n", fh, size);
#endif
	  if (fh && (!my_read(fd, fh, size)))
	  {
	    free(fh);
	    fh = NULL;
	  }
#ifdef HAVE_MMAP
	}
#endif
	IMAGE_THREADS_DISALLOW();

      } /* size failure */
#ifdef FONT_DEBUG
      else fprintf(stderr,"FONT size failure\n");
#endif
      fd_close(fd);
    } /* fd failure */
#ifdef FONT_DEBUG
    else fprintf(stderr,"FONT fd failure\n");
#endif
  }

  if (THIS)
  {
    free_font_struct(THIS);
    THIS=NULL;
  }

  if (fh)
  {
    struct char_head
    {
      unsigned INT32 width;
      unsigned INT32 spacing;
      unsigned char data[1];
    } *ch;

#ifdef FONT_DEBUG
    fprintf(stderr,"FONT mapped ok\n");
#endif

    if ((size_t)size>=OFFSETOF(file_head, o) &&
        ntohl(fh->cookie)==0x464f4e54) /* "FONT" */
    {
#ifdef FONT_DEBUG
      fprintf(stderr,"FONT cookie ok\n");
#endif
      /* The offsets of all the characters must be in the file. */
      if (ntohl(fh->version)==1 &&
          ntohl(fh->chars)<=((size_t)size-OFFSETOF(file_head, o))/4)
      {
	struct font *new_font;
	unsigned long num_chars;
	unsigned long i;

#ifdef FONT_DEBUG
	fprintf(stderr,"FONT version 1\n");
#endif

	num_chars = ntohl(fh->chars);

	new_font=malloc(sizeof(struct font)+
			sizeof(struct _char)*(num_chars-1));
	if(!new_font) {
	  if (filename) {
#ifdef HAVE_MMAP
	    if (mmaped_size)
	      munmap((void *)fh, mmaped_size);
	    else
#endif
	      free(fh);
	  }
	  SIMPLE_OUT_OF_MEMORY_ERROR(0,0);
	}

	new_font->mem = (void *)fh;
#ifdef HAVE_MMAP
	new_font->mmaped_size = mmaped_size;
#endif
	new_font->chars = num_chars;
	new_font->xspacing_scale = 1.0;
	new_font->yspacing_scale = 1.0;
	new_font->justification = J_LEFT;
	new_font->height=ntohl(fh->height);
	new_font->baseline=ntohl(fh->baseline);

	for (i=0; i<num_chars; i++)
	{
          size_t o=ntohl(fh->o[i]), pixels;
          int ok=0;

          /* The character must be aligned, and its width, spacing and
           * pixels must be in the file. */
          if (!(o%4) && o<=(size_t)size-OFFSETOF(char_head, data))
          {
            ch = (struct char_head*)(((char *)(fh)) + o);
            ok = !DO_SIZE_T_MUL_OVERFLOW(ntohl(ch->width), new_font->height,
                                         &pixels) &&
              pixels<=(size_t)size-o-OFFSETOF(char_head, data);
          }
          if (ok)
	  {
	    new_font->charinfo[i].width = ntohl(ch->width);
	    new_font->charinfo[i].spacing = ntohl(ch->spacing);
	    new_font->charinfo[i].pixels = ch->data;
	  }
	  else /* illegal <tm> offset or illegal align */
	  {
#ifdef FONT_DEBUG
	    fprintf(stderr,"FONT failed on char %02xh %d '%c'\n",
		    i,i,i);
#endif
	    free_font_struct(new_font);
	    pop_n_elems(args);
	    push_int(0);
	    return;
	  }
	}

	pop_n_elems(args);
	THIS = new_font;
	ref_push_object(THISOBJ);   /* success */
#ifdef FONT_DEBUG
	fprintf(stderr,"FONT successfully loaded\n");
#endif
	return;
      } /* wrong version */
#ifdef FONT_DEBUG
      else fprintf(stderr,"FONT unknown version\n");
#endif
    } /* wrong cookie */
#ifdef FONT_DEBUG
    else fprintf(stderr,"FONT wrong cookie\n");
#endif
    if (filename) {
#ifdef HAVE_MMAP
      if (mmaped_size)
	munmap((void *)fh, mmaped_size);
      else
#endif
	free(fh);
    }
  } /* mem failure */
#ifdef FONT_DEBUG
  else fprintf(stderr,"FONT mem failure\n");
#endif

  pop_n_elems(args);
  push_int(0);
  return;
}

/*! @decl void create(void|string filename)
 *!  Loads a font file to this font object.
 *!  Similar to @[load()].
 *!
 *!  The built-in default font is used if no @[filename] is given.
 *!
 *! @note
 *!  No error is thrown if the file can't be loaded. The font object is
 *!  then empty, and @[write()] will throw an error.
 */

void font_create(INT32 args)
{
   font_load(args);
   pop_stack();
}

/*! @decl Image.Image write(string text, string ... more_text_lines)
 *!  Writes some text; thus creating an image object
 *!  that can be used as mask or as a complete picture.
 *!  One or more text lines may be provided.
 *!
 *!  The lines are aligned according to the latest call of @[left],
 *!  @[center] or @[right].
 *!
 *! @seealso
 *!   @[text_extents], @[load], @[Image.Image->paste_mask], @[Image.Image->paste_alpha_color]
*/

void font_write(INT32 args)
{
   struct object *o;
   struct image *img;
   INT64 xsize=0,maxwidth2,ysize;
   INT32 i,j;
   INT64 *width_of;
   p_wchar0 *to_write0;
   p_wchar1 *to_write1;
   p_wchar2 *to_write2;
   ptrdiff_t to_write_len;
   INT32 c;
   struct font *this = (*(struct font **)(Pike_fp->current_storage));
   ONERROR err;

   if (!this)
      Pike_error("font->write: no font loaded\n");

   if (args==0)
   {
      push_empty_string();
      args=1;
   }

   maxwidth2=1;

   width_of=xalloc((args+1)*sizeof(INT64));
   SET_ONERROR(err, free, width_of);

   for (j=0; j<args; j++)
   {
      INT64 max;
      if (TYPEOF(sp[j-args]) != T_STRING)
        SIMPLE_ARG_TYPE_ERROR("write",1,"string");

      xsize = max = 1;
      to_write_len = sp[j-args].u.string->len;
      switch(sp[j-args].u.string->size_shift)
      {
       case 0:
	 to_write0 = STR0(sp[j-args].u.string);
	 for (i = 0; i < to_write_len; i++)
	 {
	   if (to_write0[i] < (INT32)this->chars)
	   {
	     if (xsize+char_width(this,to_write0[i]) > max)
	       max=xsize+char_width(this,to_write0[i]);
	     xsize += char_space(this,to_write0[i]);
	     if (xsize > max) max=xsize;
	   }
	 }
	 break;
       case 1:
	 to_write1 = STR1(sp[j-args].u.string);
	 for (i = 0; i < to_write_len; i++)
	 {
	   if (to_write1[i] < (INT32)this->chars)
	   {
	     if (xsize+char_width(this,to_write1[i]) > max)
	       max=xsize+char_width(this,to_write1[i]);
	     xsize += char_space(this,to_write1[i]);
	     if (xsize > max) max=xsize;
	   }
	 }
	 break;
       case 2:
	 to_write2 = STR2(sp[j-args].u.string);
	 for (i = 0; i < to_write_len; i++)
	 {
	   if ((unsigned INT32)to_write2[i] < this->chars)
	   {
	     if (xsize+char_width(this,to_write2[i]) > max)
	       max=xsize+char_width(this,to_write2[i]);
	     xsize += char_space(this,to_write2[i]);
	     if (xsize > max) max=xsize;
	   }
	 }
	 break;
      }
      width_of[j]=max;
      if (max>maxwidth2) maxwidth2=max;
   }

   ysize = font_text_height(this, args);
   if (maxwidth2 >= FONT_MAX_SIZE || ysize >= FONT_MAX_SIZE ||
       maxwidth2 * ysize >
       (INT64)((0x7fffffff - RGB_VEC_PAD) / sizeof(rgb_group)))
      Pike_error("font->write: The text is too large.\n");

   o = clone_object(image_program,0);
   img = ((struct image*)o->storage);
   img->xsize = (INT32)maxwidth2;
   img->ysize = (INT32)ysize;
   img->rgb.r=img->rgb.g=img->rgb.b=255;
   img->img=malloc(img->xsize*img->ysize*sizeof(rgb_group)+RGB_VEC_PAD);

   if (!img->img) {
     free_object(o);
     SIMPLE_OUT_OF_MEMORY_ERROR("write",
				img->xsize*img->ysize*sizeof(rgb_group)+1);
   }

   memset(img->img,0,img->xsize*img->ysize*sizeof(rgb_group));

   for (j=0; j<args; j++)
   {
     to_write_len = sp[j-args].u.string->len;
     switch(this->justification)
     {
      case J_LEFT:   xsize = 0; break;
      case J_RIGHT:  xsize = img->xsize-width_of[j]-1; break;
      case J_CENTER: xsize = img->xsize/2-width_of[j]/2-1; break;
     }
     if(xsize<0) xsize=0;

     switch(sp[j-args].u.string->size_shift)
     {
      case 0:
	to_write0 = STR0(sp[j-args].u.string);
	/* IMAGE_THREADS_ALLOW(); */
	/* Can't release the thread here; this would point to freed
	 * memory if font_load gets called. We'd have to refcount font
	 * structs to cope with that, but since the released window
	 * typically is short and since this code isn't used much now
	 * when we have Image.FreeType, I bluntly disable it instead.
	 * /mast */
	for (i = 0; i < to_write_len; i++)
        {
	  c=*(to_write0++);
          if (c < (INT32)this->chars)
          {
	    if(char_width(this,c))
	      write_char(this->charinfo+c,
			 (img->img+xsize)+
                         (img->xsize*(int)(j*this->height*
                                           this->yspacing_scale)),
			 img->xsize,
			 this->height);
	    xsize += char_space(this, c);
	  }
	}
	/* IMAGE_THREADS_DISALLOW(); */
	break;
      case 1:
	to_write1 = STR1(sp[j-args].u.string);
	/* IMAGE_THREADS_ALLOW(); */
	for (i = 0; i < to_write_len; i++)
        {
	  c=*(to_write1++);
          if (c < (INT32)this->chars)
          {
	    if(char_width(this,c))
	      write_char(this->charinfo+c,
			 (img->img+xsize)+
                         (img->xsize*(int)(j*this->height*
                                           this->yspacing_scale)),
			 img->xsize,
			 this->height);
	    xsize += char_space(this, c);
	  }
	}
	/* IMAGE_THREADS_DISALLOW(); */
	break;
      case 2:
	to_write2 = STR2(sp[j-args].u.string);
	/* IMAGE_THREADS_ALLOW(); */
	for (i = 0; i < to_write_len; i++)
        {
	  c=*(to_write2++);
          if (c < (INT32)this->chars)
          {
	    if(char_width(this,c))
	      write_char(this->charinfo+c,
			 (img->img+xsize)+
                         (img->xsize*(int)(j*this->height*
                                           this->yspacing_scale)),
			 img->xsize,
			 this->height);
	    xsize += char_space(this, c);
	  }
	}
	/* IMAGE_THREADS_DISALLOW(); */
	break;
     }
   }
   CALL_AND_UNSET_ONERROR(err);

   pop_n_elems(args);
   push_object(o);
}

/*! @decl int height()
 *!  Returns the font height.
 *!
 *! @seealso
 *!   @[baseline], @[text_extents]
 */

void font_height(INT32 args)
{
   pop_n_elems(args);
   if (THIS)
      push_int(THIS->height);
   else
      push_int(0);
}


/*! @decl array(int) text_extents(string text, string ... more_text_lines)
 *! @decl array(int) extents(string text, string ... more_text_lines)
 *!  Calculate extents of a text-image,
 *!  that would be created by calling @[write]
 *!  with the same arguments. One or more lines
 *!  of text may be provided.
 *!
 *!  @[extents] is an alias for @[text_extents].
 *!
 *! @returns
 *!   @array
 *!     @elem int width
 *!
 *!     @elem int height
 *!   @endarray
 *!
 *! @seealso
 *!   @[write], @[height], @[baseline]
 */

void font_text_extents(INT32 args)
{
  INT64 xsize,maxwidth2;
  INT32 i,j,lines;

  if (!THIS) Pike_error("font->text_extents: no font loaded\n");

  maxwidth2=1;

  if (args==0)
  {
     push_empty_string();
     args=1;
  }

  for (j=0; j<args; j++)
  {
     INT64 max;
     p_wchar0 *to_write0;
     p_wchar1 *to_write1;
     p_wchar2 *to_write2;
     ptrdiff_t to_write_len;
     if (TYPEOF(sp[j-args]) != T_STRING)
       SIMPLE_ARG_TYPE_ERROR("text_extents",1,"string");

     xsize = max = 1;
     to_write_len = sp[j-args].u.string->len;
     switch(sp[j-args].u.string->size_shift)
     {
      case 0:
	to_write0 = STR0(sp[j-args].u.string);
	for (i = 0; i < to_write_len; i++)
	{
          if (to_write0[i] >= (INT32)THIS->chars) continue;
	  if (xsize+char_width(THIS,to_write0[i]) > max)
	    max=xsize+char_width(THIS,to_write0[i]);
	  xsize += char_space(THIS,to_write0[i]);
	  if (xsize > max) max=xsize;
	}
	break;
      case 1:
	to_write1 = STR1(sp[j-args].u.string);
	for (i = 0; i < to_write_len; i++)
	{
          if (to_write1[i] >= (INT32)THIS->chars) continue;
	  if (xsize+char_width(THIS,to_write1[i]) > max)
	    max=xsize+char_width(THIS,to_write1[i]);
	  xsize += char_space(THIS,to_write1[i]);
	  if (xsize > max) max=xsize;
	}
	break;
      case 2:
	to_write2 = STR2(sp[j-args].u.string);
	for (i = 0; i < to_write_len; i++)
	{
          if ((unsigned INT32)to_write2[i] >= THIS->chars) continue;
	  if (xsize+char_width(THIS,to_write2[i]) > max)
	    max=xsize+char_width(THIS,to_write2[i]);
	  xsize += char_space(THIS,to_write2[i]);
	  if (xsize > max) max=xsize;
	}
	break;
     }
     if (max>maxwidth2) maxwidth2=max;
  }

  lines = args;
  pop_n_elems(args);
  push_int64(maxwidth2);
  push_int64(font_text_height(THIS, lines));
  f_aggregate(2);
}


/*! @decl void set_x_spacing(float scale)
 *! @decl void set_y_spacing(float scale)
 *!
 *!  Set the spacing scale, to write characters (@[set_x_spacing])
 *!  or lines (@[set_y_spacing]) closer together or further apart.
 *!  This does not change the scale of the characters, only the space
 *!  between them. The default is @expr{1.0@}.
 */

void font_set_xspacing_scale(INT32 args)
{
  FLOAT_TYPE f;

  if(!THIS) Pike_error("font->set_x_spacing(): No font loaded.\n");
  get_all_args(NULL, args, "%f", &f);

  if (!(f >= 0.0)) f = (FLOAT_TYPE)0.1;
  THIS->xspacing_scale = (double)f;
}


void font_set_yspacing_scale(INT32 args)
{
  FLOAT_TYPE f;

  if(!THIS) Pike_error("font->set_y_spacing(): No font loaded.\n");
  get_all_args(NULL, args, "%f", &f);

  if (!(f > 0.0)) f = (FLOAT_TYPE)0.1;
  THIS->yspacing_scale = (double)f;
}


/*! @decl int baseline()
 *!
 *! Returns font baseline (pixels from top)
 *!
 *! @seealso
 *!   @[height], @[text_extents]
 */

void font_baseline(INT32 args)
{
   pop_n_elems(args);
   if (THIS)
      push_int(THIS->baseline);
   else
      push_int(0);
}

/*! @decl void center()
 *!
 *! Center the lines when @[write] is called with more than one line of
 *! text.
 *!
 *! @seealso
 *!   @[left], @[right], @[write]
 */

void font_set_center(INT32 UNUSED(args))
{
  if(THIS) THIS->justification=J_CENTER;
}

/*! @decl void right()
 *!
 *! Align the lines to the right when @[write] is called with more than one line of
 *! text.
 *!
 *! @seealso
 *!   @[left], @[center], @[write]
 */

void font_set_right(INT32 UNUSED(args))
{
  if(THIS) THIS->justification=J_RIGHT;
}

/*! @decl void left()
 *!
 *! Align the lines to the left when @[write] is called with more than one line of
 *! text. This is the default.
 *!
 *! @seealso
 *!   @[center], @[right], @[write]
 */

void font_set_left(INT32 UNUSED(args))
{
  if(THIS) THIS->justification=J_LEFT;
}


/***************** global init etc *****************************/

/*

int load(string filename);  // load font file, true is success
object write(string text);  // new image object
int height();               // font heigth
int baseline();             // font baseline

*/

/*! @endclass
 */

/*! @endmodule
 */

void init_image_font(void)
{
   ADD_STORAGE(struct font*);

   /* function(string:object|int) */
   ADD_FUNCTION("load",font_load,tFunc(tStr,tOr(tObj,tInt)),0);

   /* function(void|string:void) */
   ADD_FUNCTION("create",font_create,tFunc(tOr(tVoid,tStr),tVoid),0);

   /* function(string:object) */
   ADD_FUNCTION("write",font_write,tFuncV(tNone,tStr,tObj),0);

   /* function(void:int) */
   ADD_FUNCTION("height",font_height,tFunc(tNone,tInt),0);

   /* function(void:int) */
   ADD_FUNCTION("baseline",font_baseline,tFunc(tNone,tInt),0);

   /* function(string ...:array(int)) */
   ADD_FUNCTION("extents",font_text_extents,tFuncV(tNone,tStr,tArr(tInt)),0);

   /* function(string ...:array(int)) */
   ADD_FUNCTION("text_extents",font_text_extents,tFuncV(tNone,tStr,tArr(tInt)),0);

   /* function(float:void) */
   ADD_FUNCTION("set_x_spacing",font_set_xspacing_scale,tFunc(tFlt,tVoid),0);

   /* function(float:void) */
   ADD_FUNCTION("set_y_spacing",font_set_yspacing_scale,tFunc(tFlt,tVoid),0);

   /* function(void:void) */
   ADD_FUNCTION("center", font_set_center,tFunc(tVoid,tVoid), 0);

   /* function(void:void) */
   ADD_FUNCTION("left", font_set_left,tFunc(tVoid,tVoid), 0);

   /* function(void:void) */
   ADD_FUNCTION("right", font_set_right,tFunc(tVoid,tVoid), 0);

#ifdef PIKE_NULL_IS_SPECIAL
   set_init_callback(init_font_struct);
#endif
   set_exit_callback(exit_font_struct);
}

void exit_image_font(void)
{
}
