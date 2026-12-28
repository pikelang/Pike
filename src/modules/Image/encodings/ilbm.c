/*
|| This file is part of Pike. For copyright information see COPYRIGHT.
|| Pike is distributed under GPL, LGPL and MPL. See the file COPYING
|| for more information.
*/

/*! @module Image
 */

/*! @module ILBM
 *!
 *! This submodule keeps the ILBM encode/decode capabilities
 *! of the @[Image] module.
 *!
 *! ILBM is a subtype of the Interchange File Format (IFF) used for
 *! storing picture data. ILBM stands for InterLeaved BitMap which
 *! refers to the way the pictures are stored. The image data is
 *! stored as a varying number of bitplanes, each storing one bit of
 *! data for each pixel in the image. The format supports horizontal
 *! and vertical RLE (Run Length Encoding) compression.
 *!
 *! The format also natively supports images using the somewhat
 *! esoteric image modes of the original Commodore Amiga, such as HAM
 *! (Hold And Modify)
 *!
 *! The format was commonly used for images on the Amiga.
 *!
 *! The related PBM type of IFF files, with one byte per pixel, can be
 *! decoded as well. It was used by PC programs, often with the
 *! extension @tt{.lbm@}.
 *!
 *! Images where the palette changes between the lines can be decoded
 *! if the changes are stored in a @tt{SHAM@}, @tt{CTBL@} or
 *! @tt{PCHG@} chunk.
 *!
 *! @seealso
 *!   @[Image], @[Image.Image], @[Image.Colortable]
 */
#include "global.h"

#include "stralloc.h"
#include "object.h"
#include "interpret.h"
#include "svalue.h"
#include "array.h"
#include "mapping.h"
#include "pike_error.h"
#include "pike_threads.h"
#include "builtin_functions.h"
#include "module_support.h"

#include "image.h"
#include "colortable.h"

#include "encodings.h"


#define sp Pike_sp

extern struct program *image_colortable_program;
extern struct program *image_program;

#define string_BMHD 0
#define string_CMAP 1
#define string_CAMG 2
#define string_BODY 3

static struct svalue string_[4];

struct BMHD {
    unsigned INT16 w, h;
    unsigned INT16 x, y;
    unsigned char nPlanes, masking, compression, pad1;
    unsigned INT16 transparentColor;
    unsigned char xAspect, yAspect;
    unsigned INT16 pageWidth, pageHeight;
};

#define mskNone                 0
#define mskHasMask              1
#define mskHasTransparentColor  2
#define mskLasso                3

#define cmpNone                 0
#define cmpByteRun1             1
#define cmpVertical             2

#define CAMG_HAM 0x800
#define CAMG_EHB 0x080


/** decoding *****************************************/

/*! @decl array __decode(string data)
 *!
 *! Decodes an ILBM image structure down to chunks:
 *! @pre{
 *! ({int xsize,int ysize,      // 0: size of image drawing area
 *!   string bitmapheader,      // 2: BMHD chunk
 *!   void|string colortable,   // 3: opt. colortable chunk (CMAP)
 *!   void|string colormode,    // 4: opt. colormode chunk (CAMG)
 *!   string body,              // 5: BODY chunk
 *!   mapping more_chunks,      // 6: mapping with other chunks
 *!   string type})             // 7: "ILBM", or "PBM " for chunky pixels
 *! @}
 *!
 *! @returns
 *!   the above array
 *!
 *! @note
 *!   May throw errors if the ILBM header is incomplete or illegal.
 */

static void image_ilbm___decode(INT32 args)
{
   unsigned char *s;
   ptrdiff_t len;
   struct pike_string *str;
   struct mapping *m;
   int n;
   char *id = "ILBM";
   extern void parse_iff(char *, unsigned char *, ptrdiff_t,
			 struct mapping *, char *);

   get_all_args(NULL, args, "%n", &str);

   s = (unsigned char *)str->str;
   len = str->len;
   pop_n_elems(args-1);

   for(n=0; n<5; n++)
     push_int(0);
   push_mapping(m = allocate_mapping(4));

   if(len >= 12 && !memcmp(s+8, "PBM ", 4))
     id = "PBM ";

   parse_iff(id, s, len, m, "BODY");

   mapping_index_no_free(sp-5, m, &string_[string_BMHD]);
   mapping_index_no_free(sp-4, m, &string_[string_CMAP]);
   mapping_index_no_free(sp-3, m, &string_[string_CAMG]);
   mapping_index_no_free(sp-2, m, &string_[string_BODY]);

   map_delete(m, &string_[string_BMHD]);
   map_delete(m, &string_[string_CMAP]);
   map_delete(m, &string_[string_CAMG]);
   map_delete(m, &string_[string_BODY]);

   if(TYPEOF(sp[-5]) != T_STRING)
     Pike_error("Missing BMHD chunk\n");
   if(TYPEOF(sp[-2]) != T_STRING)
     Pike_error("Missing BODY chunk\n");

   /* Extract image size from BMHD */
   s = (unsigned char *)STR0(sp[-5].u.string);
   len = sp[-5].u.string->len;

   if(len<20)
     Pike_error("Short BMHD chunk\n");

   free_svalue(sp-7);

   SET_SVAL(sp[-7], T_INT, NUMBER_NUMBER, integer, (s[0]<<8)|s[1]);
   SET_SVAL(sp[-6], T_INT, NUMBER_NUMBER, integer, (s[2]<<8)|s[3]);

   push_text(id);

   f_aggregate(8);
}


/*! @decl mapping decode_header(string data)
 *!
 *! Decodes the header of an ILBM image file. Only the start of the
 *! file, up to and including the @tt{BMHD@} chunk, is needed.
 *!
 *! @returns
 *!   @mapping
 *!     @member string "type"
 *!       The MIME type, @expr{"image/x-ilbm"@}.
 *!     @member int "xsize"
 *!     @member int "ysize"
 *!       The size of the image.
 *!   @endmapping
 */
void image_ilbm_decode_header(INT32 args)
{
   struct pike_string *str;
   struct mapping *m;
   struct svalue *sv;
   unsigned char *s;
   int w, h;
   extern void parse_iff(char *, unsigned char *, ptrdiff_t,
                         struct mapping *, char *);

   get_all_args(NULL, args, "%n", &str);
   pop_n_elems(args-1);
   s = (unsigned char *)str->str;

   push_mapping(m = allocate_mapping(4));
   parse_iff((str->len >= 12 && !memcmp(s+8, "PBM ", 4))? "PBM " : "ILBM",
             s, str->len, m, "BMHD");

   sv = low_mapping_lookup(m, &string_[string_BMHD]);
   if(!sv)
     Pike_error("Missing BMHD chunk\n");
   if(sv->u.string->len < 20)
     Pike_error("Short BMHD chunk\n");
   s = STR0(sv->u.string);
   w = (s[0]<<8)|s[1];
   h = (s[2]<<8)|s[3];
   pop_n_elems(2);

   push_static_text("type");
   push_static_text("image/x-ilbm");
   push_static_text("xsize");
   push_int(w);
   push_static_text("ysize");
   push_int(h);
   f_aggregate_mapping(6);
}


/*! @decl mapping _decode(string|array data)
 *!
 *! Decode an ILBM image file.
 *!
 *! Result is a mapping,
 *! @pre{
 *! ([
 *!    "image": object image,
 *!    "alpha": object alpha,         // if the image has a mask
 *!    "palette": object colortable,  // if there is a CMAP chunk
 *!    "ham": 1,                      // if it is a HAM image
 *!    "ehb": 1,                      // if it is an Extra Half-Brite image
 *! ])
 *! @}
 *!
 *! @tt{image@} is the stored image. Images without a palette, and with
 *! at most 8 bitplanes, are greyscale.
 *!
 *! @tt{palette@} is the palette in the @tt{CMAP@} chunk, also when the
 *! image has a palette that changes between the lines.
 *!
 *! @note
 *!   If the image data ends too early, the missing part of the image
 *!   is black. An error is thrown only if all of it is missing.
 */

static void parse_bmhd(struct BMHD *bmhd, unsigned char *s, ptrdiff_t len)
{
  if(len<20)
    Pike_error("Short BMHD chunk\n");

  bmhd->w = (s[0]<<8)|s[1];
  bmhd->h = (s[2]<<8)|s[3];
  bmhd->x = (EXTRACT_CHAR(s+4)<<8)|s[5];
  bmhd->y = (EXTRACT_CHAR(s+6)<<8)|s[7];
  bmhd->nPlanes = s[8];
  bmhd->masking = s[9];
  bmhd->compression = s[10];
  bmhd->pad1 = s[11];
  bmhd->transparentColor = (s[12]<<8)|s[13];
  bmhd->xAspect = s[14];
  bmhd->yAspect = s[15];
  bmhd->pageWidth = (EXTRACT_CHAR(s+16)<<8)|s[17];
  bmhd->pageHeight = (EXTRACT_CHAR(s+18)<<8)|s[19];

#ifdef ILBM_DEBUG
  fprintf(stderr, "w = %d, h = %d, x = %d, y = %d, nPlanes = %d,\n"
	  "masking = %d, compression = %d, pad1 = %d, transparentColor = %d,\n"
	  "xAspect = %d, yAspect = %d, pageWidth = %d, pageHeight = %d\n",
	  bmhd->w, bmhd->h, bmhd->x, bmhd->y, bmhd->nPlanes, bmhd->masking,
	  bmhd->compression, bmhd->pad1, bmhd->transparentColor, bmhd->xAspect,
	  bmhd->yAspect, bmhd->pageWidth, bmhd->pageHeight);
#endif
}

/* State for reading the BODY chunk. Runs may continue in the next
 * plane or line. */
struct body_reader {
  unsigned char *src;
  ptrdiff_t len;        /* Bytes left in src. */
  int compressed;
  int left;             /* Bytes left in the current run. */
  int repeat;           /* The current run repeats the byte at src. */
};

/* Reads len bytes to dest. If there is too little data, the rest of
 * dest is cleared. Returns the number of bytes read. */
static ptrdiff_t read_body(struct body_reader *r, unsigned char *dest,
                           ptrdiff_t len)
{
  ptrdiff_t left = len;

  while(left > 0 && r->len > 0) {
    ptrdiff_t n;

    if(!r->compressed) {
      n = MINIMUM(left, r->len);
      memcpy(dest, r->src, n);
      r->src += n;
      r->len -= n;
    } else if(!r->left) {
      int c = *r->src++;
      r->len--;
      if(c != 128) {
        r->repeat = c > 128;
        r->left = r->repeat? 257-c : c+1;
      }
      continue;
    } else {
      n = MINIMUM(left, r->left);
      if(r->repeat) {
        memset(dest, *r->src, n);
        if(!(r->left -= n)) {
          r->src++;
          r->len--;
        }
      } else {
        n = MINIMUM(n, r->len);
        memcpy(dest, r->src, n);
        r->src += n;
        r->len -= n;
        r->left -= n;
      }
    }
    dest += n;
    left -= n;
  }

  if(left > 0)
    memset(dest, 0, left);
  return len - left;
}

#define GET16(P) (((P)[0]<<8)|(P)[1])
#define GET32(P) (((unsigned INT32)GET16(P)<<16)|GET16((P)+2))

/* Unpacks a BODY with vertical runs, as used on the Atari ST, and
 * pushes the result, which has the same layout as an uncompressed
 * BODY. There is one VDAT chunk for each plane, where the image is
 * stored as columns of 16 bit words. */
static void push_vertical_body(unsigned char *src, ptrdiff_t len,
                               int rbyt, int eplanes, int h)
{
  ptrdiff_t linelen = (ptrdiff_t)rbyt*eplanes;
  struct pike_string *str = begin_shared_string(linelen*h);
  int p;

  memset(str->str, 0, linelen*h);

  /* NB: Nothing fits in the result if there are no lines. */
  for(p=0; h>0 && p<eplanes && len>=10 && !memcmp(src, "VDAT", 4); p++) {
    ptrdiff_t clen = GET32(src+4), cend, cmd, data;
    int x = 0, y = 0;

    src += 8;
    len -= 8;
    if(clen > len)
      clen = len;
    if(clen < 2)
      break;

    cend = data = GET16(src);
    if(cend > clen)
      cend = clen;
    for(cmd=2; cmd<cend && x<rbyt; cmd++) {
      int c = src[cmd], n, repeat;

      if(c < 2) {
        if(data+2 > clen)
          break;
        n = GET16(src+data);
        data += 2;
        repeat = c;
      } else {
        repeat = c < 128;
        n = repeat? c : 256-c;
      }

      while(n-- && x<rbyt) {
        unsigned char *d = (unsigned char *)str->str + y*linelen + p*rbyt + x;
        if(data+2 > clen)
          break;
        d[0] = src[data];
        d[1] = src[data+1];
        if(!repeat)
          data += 2;
        if(++y == h) {
          y = 0;
          x += 2;
        }
      }
      if(repeat)
        data += 2;
    }

    clen += clen & 1;
    if(clen > len)
      clen = len;
    src += clen;
    len -= clen;
  }

  push_string(end_shared_string(str));
}

/* The colors to use, and how they change between the lines. */
struct line_palette {
  rgb_group *colors;
  int size;             /* Always at least 256. */
  int half;             /* First half-brite color, or 0. */

  unsigned char *data;
  ptrdiff_t len;
  enum { PAL_FIXED, PAL_TABLE, PAL_PCHG12, PAL_PCHG32 } type;

  int step;             /* PAL_TABLE: Lines per palette. */

  unsigned char *mask;  /* PCHG: Bitmap of the lines with changes. */
  int next, start, count;
};

static void set_color(struct line_palette *pal, int n, int r, int g, int b)
{
  rgb_group *c;
  if(n >= pal->size)
    return;
  c = pal->colors + n;
  c->r = r;
  c->g = g;
  c->b = b;
  if(n < pal->half) {
    c += pal->half;
    c->r = r>>1;
    c->g = g>>1;
    c->b = b>>1;
  }
}

static void set_color12(struct line_palette *pal, int n, unsigned char *s)
{
  set_color(pal, n, (s[0]&15)*17, (s[1]>>4)*17, (s[1]&15)*17);
}

/* Updates the palette for line y. Called once for each line. */
static void next_line_palette(struct line_palette *pal, int y)
{
  int i, n;

  switch(pal->type) {
  case PAL_FIXED:
    break;

  case PAL_TABLE:
    if(!(y % pal->step) && pal->len >= 32) {
      for(i=0; i<16; i++)
        set_color12(pal, i, pal->data + i*2);
      pal->data += 32;
      pal->len -= 32;
    }
    break;

  case PAL_PCHG12:
  case PAL_PCHG32:
    for(; pal->next < pal->count && pal->next + pal->start <= y; pal->next++) {
      if(!(pal->mask[pal->next>>3] & (0x80 >> (pal->next&7))))
        continue;
      if(pal->len < 2) {
        pal->count = 0;
        break;
      }
      if(pal->type == PAL_PCHG12) {
        int low = pal->data[0];
        n = low + pal->data[1];
        pal->data += 2;
        pal->len -= 2;
        for(i=0; i<n && pal->len >= 2; i++) {
          set_color12(pal, (pal->data[0]>>4) + (i<low? 0 : 16), pal->data);
          pal->data += 2;
          pal->len -= 2;
        }
      } else {
        n = GET16(pal->data);
        pal->data += 2;
        pal->len -= 2;
        if(n > pal->len/6)
          n = pal->len/6;
        for(i=0; i<n; i++) {
          /* The order is alpha, red, blue, green. */
          set_color(pal, GET16(pal->data),
                    pal->data[3], pal->data[5], pal->data[4]);
          pal->data += 6;
          pal->len -= 6;
        }
      }
    }
    break;
  }
}

/* Unpacks Huffman compressed PCHG data and pushes the result. The
 * tree is an array of 16 bit words, which is read from the end. */
static void push_unpacked_pchg(unsigned char *src, ptrdiff_t len)
{
  ptrdiff_t treelen, size, root, pos, n = 0, i;
  unsigned char *tree;
  struct pike_string *str;

  if(len < 8)
    Pike_error("Short PCHG chunk\n");
  treelen = GET32(src);
  size = GET32(src+4);
  src += 8;
  len -= 8;
  if(treelen < 2 || treelen > len || (treelen & 1))
    Pike_error("Invalid PCHG chunk\n");
  tree = src;
  src += treelen;
  len -= treelen;
  /* Every byte needs at least one bit. */
  if(size > len*8)
    size = len*8;

  str = begin_shared_string(size);
  pos = root = treelen-2;
  for(i=0; n<size && i<len*8; i++) {
    int v;
    if(src[i>>3] & (0x80 >> (i&7))) {
      v = GET16(tree+pos);
      if(v & 0x8000) {
        pos += v - 0x10000;
        if(pos < 0 || (pos & 1))
          break;
        continue;
      }
    } else {
      pos -= 2;
      if(pos < 0)
        break;
      v = GET16(tree+pos);
      if((v & 0x8000) || !(v & 0x100))
        continue;
    }
    str->str[n++] = v;
    pos = root;
  }
  memset(str->str+n, 0, size-n);
  push_string(end_shared_string(str));
}

/* Finds the chunk with palette changes, if any. Pushes one value. */
static void init_line_palette(struct line_palette *pal, struct mapping *m,
                              int h)
{
  struct svalue *sv;
  unsigned char *s;
  ptrdiff_t len;

  pal->type = PAL_FIXED;

  if((sv = simple_mapping_string_lookup(m, "PCHG")) &&
     TYPEOF(*sv) == T_STRING && !sv->u.string->size_shift &&
     sv->u.string->len >= 20) {
    int compression, flags;
    ptrdiff_t masklen;

    s = STR0(sv->u.string);
    len = sv->u.string->len - 20;
    compression = GET16(s);
    flags = GET16(s+2);
    pal->start = (INT16)GET16(s+4);
    pal->count = GET16(s+6);
    pal->next = 0;
    s += 20;

    if(compression == 1) {
      push_unpacked_pchg(s, len);
      s = STR0(sp[-1].u.string);
      len = sp[-1].u.string->len;
    } else if(compression)
      Pike_error("Unsupported PCHG compression %d\n", compression);
    else
      push_int(0);

    masklen = ((pal->count+31)>>5)*4;
    if(masklen > len)
      return;
    pal->mask = s;
    pal->data = s + masklen;
    pal->len = len - masklen;
    if(flags & 1)
      pal->type = PAL_PCHG12;
    else if(flags & 2)
      pal->type = PAL_PCHG32;
    return;
  }

  push_int(0);

  if((sv = simple_mapping_string_lookup(m, "SHAM")) &&
     TYPEOF(*sv) == T_STRING && !sv->u.string->size_shift &&
     sv->u.string->len >= 34) {
    /* Starts with a version number. */
    pal->data = STR0(sv->u.string) + 2;
    pal->len = sv->u.string->len - 2;
  } else if((sv = simple_mapping_string_lookup(m, "CTBL")) &&
            TYPEOF(*sv) == T_STRING && !sv->u.string->size_shift &&
            sv->u.string->len >= 32) {
    pal->data = STR0(sv->u.string);
    pal->len = sv->u.string->len;
  } else
    return;

  pal->type = PAL_TABLE;
  /* Interlaced images have one palette for every two lines. */
  pal->step = (pal->len/32*2 <= h? 2 : 1);
}

static void planar2chunky(unsigned char *src, int srcmod, int depth,
			  int w, INT32 *dest)
{
  int x, p, bit=0x80;
  /* Really slow... */
  for(x=0; x<w; x++) {
    INT32 pix = 0;
    for(p=0; p<depth; p++)
      if(src[p*srcmod]&bit)
        pix |= 1U<<p;
    *dest++ = pix;
    if(!(bit>>=1)) {
      bit = 0x80;
      src++;
    }
  }
}

static void parse_body(struct BMHD *bmhd, unsigned char *body, ptrdiff_t blen,
                       struct image *img, struct image *alpha,
                       struct line_palette *pal, int ham, int chunky)
{
  int x, y, w = bmhd->w;
  int rbyt = chunky? w+(w&1) : ((w+15)&~15)>>3;
  int eplanes = chunky? 1 :
    (bmhd->masking == mskHasMask? bmhd->nPlanes+1 : bmhd->nPlanes);
  ptrdiff_t linelen = (ptrdiff_t)rbyt*eplanes;
  unsigned char *line;
  unsigned INT32 *cline;
  struct body_reader reader;
  rgb_group *dest = img->img;
  rgb_group *adest = (alpha==NULL? NULL : alpha->img);

  if(!w || !bmhd->h)
    return;
  if(linelen && !blen)
    Pike_error("Empty BODY chunk\n");

  reader.src = body;
  reader.len = blen;
  reader.compressed = bmhd->compression == cmpByteRun1;
  reader.left = reader.repeat = 0;

  check_c_stack(w*sizeof(unsigned INT32) + linelen);
  cline = alloca(w*sizeof(unsigned INT32));
  line = alloca(linelen+1);

  IMAGE_THREADS_ALLOW();

  for(y=0; y<bmhd->h; y++) {
    if(linelen && !read_body(&reader, line, linelen)) {
      /* No more data. */
      ptrdiff_t left = (ptrdiff_t)(bmhd->h-y)*w;
      memset(dest, 0, left*sizeof(rgb_group));
      if(adest)
        memset(adest, 0, left*sizeof(rgb_group));
      break;
    }

    if(chunky)
      for(x=0; x<w; x++)
        cline[x] = line[x];
    else
      planar2chunky(line, rbyt, bmhd->nPlanes, w, (INT32 *)cline);

    if(adest) {
      unsigned char *mask = line + (ptrdiff_t)bmhd->nPlanes*rbyt;
      for(x=0; x<w; x++, adest++) {
        int opaque;
        if(bmhd->masking == mskHasMask)
          opaque = mask[x>>3] & (0x80 >> (x&7));
        else
          opaque = cline[x] != bmhd->transparentColor;
        adest->r = adest->g = adest->b = opaque? 0xff : 0;
      }
    }

    if(!pal) {
      /* ILBM-24 */
      for(x=0; x<w; x++, dest++) {
        dest->r = cline[x] & 0xff;
        dest->g = (cline[x]>>8) & 0xff;
        dest->b = (cline[x]>>16) & 0xff;
      }
      continue;
    }

    next_line_palette(pal, y);

    if(ham) {
      /* HAM5/HAM6 have 4 bits of data, and HAM7/HAM8 have 6. Every line
       * starts with the background color. */
      int bits = bmhd->nPlanes>6? 6 : 4;
      rgb_group hold = pal->colors[0];
      for(x=0; x<w; x++) {
        int v = cline[x] & ((1<<bits)-1);
        int level = bits==6? (v<<2)|(v>>4) : v*17;
        switch((cline[x]>>bits) & 3) {
        case 0: hold = pal->colors[v]; break;
        case 1: hold.b = level; break;
        case 2: hold.r = level; break;
        case 3: hold.g = level; break;
        }
        *dest++ = hold;
      }
    } else {
      for(x=0; x<w; x++, dest++)
        if(cline[x] < (unsigned INT32)pal->size)
          *dest = pal->colors[cline[x]];
        else
          dest->r = dest->g = dest->b = 0;
    }
  }

  IMAGE_THREADS_DISALLOW();
}

void image_ilbm__decode(INT32 args)
{
  struct array *arr;
  struct object *o;
  struct image *img, *alpha = NULL;
  struct BMHD bmhd;
  struct line_palette pal;
  unsigned char *body;
  ptrdiff_t blen, ncol = 0;
  INT32 col, mcol;
  int n = 0, chunky, ham, ehb;
  INT32 camg = 0;
  ONERROR err;

  if(args>0 && TYPEOF(sp[-args]) == T_STRING) {
    image_ilbm___decode(args);
    args = 1;
  }

  get_all_args(NULL, args, "%a", &arr);

  if(args>1)
    pop_n_elems(args-1);

  if(arr->size < 6 ||
     TYPEOF(ITEM(arr)[2]) != T_STRING ||
     ITEM(arr)[2].u.string->size_shift != 0 ||
     TYPEOF(ITEM(arr)[5]) != T_STRING ||
     ITEM(arr)[5].u.string->size_shift != 0)
    Pike_error("Image.ILBM._decode: illegal argument\n");

  parse_bmhd(&bmhd, STR0(ITEM(arr)[2].u.string), ITEM(arr)[2].u.string->len);

  chunky = arr->size > 7 && TYPEOF(ITEM(arr)[7]) == T_STRING &&
    ITEM(arr)[7].u.string->size_shift == 0 &&
    ITEM(arr)[7].u.string->len == 4 &&
    !memcmp(ITEM(arr)[7].u.string->str, "PBM ", 4);

  if(chunky) {
    if(bmhd.nPlanes != 8)
      Pike_error("Unsupported PBM depth %d\n", bmhd.nPlanes);
    /* There are no planes, and hence no mask plane. */
    if(bmhd.masking == mskHasMask)
      bmhd.masking = mskNone;
  } else if(bmhd.nPlanes > 32)
    Pike_error("Unsupported number of ILBM planes %d\n", bmhd.nPlanes);

  if(bmhd.compression > (chunky? cmpByteRun1 : cmpVertical))
    Pike_error("Unsupported ILBM compression %d\n", bmhd.compression);

  switch(bmhd.masking) {
  case mskNone:
  case mskHasMask:
  case mskHasTransparentColor:
    break;
  case mskLasso:
    Pike_error("Lasso masking not supported\n");
  default:
    Pike_error("Unsupported ILBM masking %d\n", bmhd.masking);
  }

  push_static_text("image");
  push_int(bmhd.w);
  push_int(bmhd.h);
  o=clone_object(image_program,2);
  img=get_storage(o,image_program);
  push_object(o);
  n++;

  if(bmhd.masking != mskNone) {
    push_static_text("alpha");
    push_int(bmhd.w);
    push_int(bmhd.h);
    o=clone_object(image_program,2);
    alpha=get_storage(o,image_program);
    push_object(o);
    n++;
  }

  /* The display modes only make sense for bitplanes. */
  if(!chunky && TYPEOF(ITEM(arr)[4]) == T_STRING &&
     ITEM(arr)[4].u.string->size_shift == 0 &&
     ITEM(arr)[4].u.string->len>=4)
    camg = GET32(STR0(ITEM(arr)[4].u.string));
  else if(!chunky && bmhd.nPlanes == 6 &&
          TYPEOF(ITEM(arr)[3]) == T_STRING &&
          ITEM(arr)[3].u.string->len <= 32*3)
    /* Extra Half-Brite is the only mode with 32 colors and 6 planes. */
    camg = CAMG_EHB;

  if((camg & CAMG_HAM)) {
    push_static_text("ham");
    push_int(1);
    n++;
  }
  if((camg & CAMG_EHB)) {
    push_static_text("ehb");
    push_int(1);
    n++;
  }

  ham = !!(camg & CAMG_HAM);
  ehb = !ham && (camg & CAMG_EHB) && bmhd.nPlanes && bmhd.nPlanes <= 8;

  if(ham)
    mcol = bmhd.nPlanes>6? 64 : 16;
  else if(bmhd.nPlanes >= 24)
    mcol = 256;
  else
    mcol = 1<<(bmhd.nPlanes-ehb);

  if(TYPEOF(ITEM(arr)[3]) == T_STRING &&
     ITEM(arr)[3].u.string->size_shift == 0)
    ncol = MINIMUM(ITEM(arr)[3].u.string->len/3, mcol);
  if(!ncol)
    ehb = 0;

  pal.size = MAXIMUM(ncol, 256);
  pal.half = ehb? mcol : 0;
  pal.type = PAL_FIXED;
  pal.colors = xcalloc(pal.size, sizeof(rgb_group));
  SET_ONERROR(err, free, pal.colors);

  if(ncol) {
    unsigned char *s = STR0(ITEM(arr)[3].u.string);
    for(col=0; col<ncol; col++, s+=3)
      set_color(&pal, col, s[0], s[1], s[2]);
    if(ehb)
      ncol = mcol*2;

    push_static_text("palette");
    check_stack(ncol+16);
    for(col=0; col<ncol; col++) {
      push_int(pal.colors[col].r);
      push_int(pal.colors[col].g);
      push_int(pal.colors[col].b);
      f_aggregate(3);
    }
    f_aggregate(ncol);
    push_object(clone_object(image_colortable_program,1));
    n++;
  } else if(bmhd.nPlanes <= 8) {
    /* No palette. */
    for(col=0; col<mcol; col++) {
      int v = mcol>1? col*255/(mcol-1) : 0;
      set_color(&pal, col, v, v, v);
    }
  }

  f_aggregate_mapping(2*n);

  body = STR0(ITEM(arr)[5].u.string);
  blen = ITEM(arr)[5].u.string->len;

  /* Two temporary values on the stack: */
  if(bmhd.compression == cmpVertical) {
    if(blen < 10 || memcmp(body, "VDAT", 4))
      Pike_error("Missing VDAT chunk\n");
    push_vertical_body(body, blen, ((bmhd.w+15)&~15)>>3,
                       bmhd.nPlanes + (bmhd.masking == mskHasMask), bmhd.h);
    body = STR0(sp[-1].u.string);
    blen = sp[-1].u.string->len;
  } else
    push_int(0);

  if(arr->size > 6 && TYPEOF(ITEM(arr)[6]) == T_MAPPING)
    init_line_palette(&pal, ITEM(arr)[6].u.mapping, bmhd.h);
  else
    push_int(0);

  parse_body(&bmhd, body, blen, img, alpha,
             (ham || ncol || bmhd.nPlanes <= 8) && bmhd.nPlanes < 24?
             &pal : NULL, ham, chunky);

  pop_n_elems(2);
  CALL_AND_UNSET_ONERROR(err);

  stack_swap();
  pop_stack();
}

/*! @decl object decode(string data)
 *! @decl object decode(mapping _decoded)
 *! @decl object decode(array __decoded)
 *!
 *! Decodes ILBM data and creates an image object. The data can also be
 *! the result of @[_decode] or @[__decode].
 *!
 *! @returns
 *!   the decoded image as an image object
 *!
 *! @note
 *!   This function may throw errors upon illegal ILBM data.
 *!   This function uses @[__decode] and
 *!   @[_decode] internally.
 *!
 *! @seealso
 *!   @[encode]
 */

void img_ilbm_decode(INT32 args)
{
   struct svalue *sv;

   if (!args)
      Pike_error("Image.ILBM.decode: too few argument\n");

   if (TYPEOF(sp[-args]) != T_MAPPING) {
     image_ilbm__decode(args);
     args = 1;
   }

   if (TYPEOF(sp[-args]) != T_MAPPING)
     Pike_error("Image.ILBM.decode: illegal argument\n");

   if(args>1)
     pop_n_elems(args-1);

   sv = simple_mapping_string_lookup(sp[-args].u.mapping, "image");

   if(sv == NULL || TYPEOF(*sv) != T_OBJECT)
     Pike_error("Image.ILBM.decode: illegal argument\n");

   ref_push_object(sv->u.object);
   stack_swap();
   pop_stack();
}



/** encoding *****************************************/

/*! @decl string encode(object image)
 *! @decl string encode(object image, mapping options)
 *!
 *! Encodes an ILBM image.
 *!
 *! The @tt{options@} argument may be a mapping
 *! containing zero or more encoding options:
 *!
 *! @pre{
 *! normal options:
 *!     "alpha":image object
 *!         Use this image as mask. It must have the same size as
 *!         the image.
 *!         (Note: ILBM mask is boolean.
 *!          The values are calculated by (r+2g+b)/4>=128.)
 *!
 *!     "palette":colortable object
 *!         Use this as palette for pseudocolor encoding
 *!
 *! @}
 */

static struct pike_string *make_bmhd(struct BMHD *bmhd)
{
  unsigned char bdat[20];

  bdat[0] = (bmhd->w>>8); bdat[1] = bmhd->w&0xff;
  bdat[2] = (bmhd->h>>8); bdat[3] = bmhd->h&0xff;
  bdat[4] = (bmhd->x>>8); bdat[5] = bmhd->x&0xff;
  bdat[6] = (bmhd->y>>8); bdat[7] = bmhd->y&0xff;
  bdat[8] = bmhd->nPlanes;
  bdat[9] = bmhd->masking;
  bdat[10] = bmhd->compression;
  bdat[11] = bmhd->pad1;
  bdat[12] = (bmhd->transparentColor>>8); bdat[13]=bmhd->transparentColor&0xff;
  bdat[14] = bmhd->xAspect;
  bdat[15] = bmhd->yAspect;
  bdat[16] = (bmhd->pageWidth>>8); bdat[17] = bmhd->pageWidth&0xff;
  bdat[18] = (bmhd->pageHeight>>8); bdat[19] = bmhd->pageHeight&0xff;

  return make_shared_binary_string((char *)bdat, 20);
}

static void packByteRun1(unsigned char *src, int srclen, int depth,
			 struct string_builder *dest)
{
  while(depth>0) {
    int c, left = srclen;
    while(left>0) {
      if(left<2 || src[0] != src[1]) {
	for(c=1; c<128 && c<left; c++)
	  if(c+2<left && src[c] == src[c+1] && src[c] == src[c+2])
	    break;
	string_builder_putchar(dest, c-1);
	string_builder_binary_strcat(dest, (char *)src, c);
      } else {
	for(c=2; c<128 && c<left && src[c]==src[0]; c++);
	string_builder_putchar(dest, (1-c)&0xff);
	string_builder_putchar(dest, src[0]);
      }
      src += c;
      left -= c;
    }
    --depth;
  }
}

static void chunky2planar(INT32 *src, int w,
			  unsigned char *dest, int destmod, int depth)
{
  int x, p, bit=0x80;
  for(x=0; x<w; x+=8) {
    INT32 p0, p1, p2, p3, p4, p5, p6, p7;
    switch(w-x) {
    default:
      p0 = *src++; p1 = *src++; p2 = *src++; p3 = *src++;
      p4 = *src++; p5 = *src++; p6 = *src++; p7 = *src++; break;
    case 7:
      p0 = *src++; p1 = *src++; p2 = *src++; p3 = *src++;
      p4 = *src++; p5 = *src++; p6 = *src++; p7 = 0; break;
    case 6:
      p0 = *src++; p1 = *src++; p2 = *src++; p3 = *src++;
      p4 = *src++; p5 = *src++; p6 = p7 = 0; break;
    case 5:
      p0 = *src++; p1 = *src++; p2 = *src++; p3 = *src++;
      p4 = *src++; p5 = p6 = p7 = 0; break;
    case 4:
      p0 = *src++; p1 = *src++; p2 = *src++; p3 = *src++;
      p4 = p5 = p6 = p7 = 0; break;
    case 3:
      p0 = *src++; p1 = *src++; p2 = *src++;
      p3 = p4 = p5 = p6 = p7 = 0; break;
    case 2:
      p0 = *src++; p1 = *src++; p2 = p3 = p4 = p5 = p6 = p7 = 0; break;
    case 1:
      p0 = *src; p1 = p2 = p3 = p4 = p5 = p6 = p7 = 0; break;
    }
    for(p=0; p<depth; p++) {
      dest[p*destmod] =
	((p0&1)<<7)|((p1&1)<<6)|((p2&1)<<5)|((p3&1)<<4)|
	((p4&1)<<3)|((p5&1)<<2)|((p6&1)<<1)|(p7&1);
      p0>>=1; p1>>=1; p2>>=1; p3>>=1;
      p4>>=1; p5>>=1; p6>>=1; p7>>=1;
    }
    dest++;
  }
}

static struct pike_string *make_body(struct BMHD *bmhd,
                                     struct image *img, struct image *alpha,
				     struct neo_colortable *ctable)
{
  unsigned int x, y;
  int rbyt = ((bmhd->w+15)&~15)>>3;
  int eplanes = alpha? bmhd->nPlanes+1 : bmhd->nPlanes;
  unsigned char *line = xcalloc(rbyt, eplanes);
  INT32 *cptr, *cline = alloca((rbyt<<3)*sizeof(INT32));
  rgb_group *src = img->img;
  rgb_group *asrc = alpha? alpha->img : NULL;
  struct string_builder bldr;
  struct nct_dither dith;
  void (*ctfunc)(rgb_group *, unsigned INT32 *, int,
		 struct neo_colortable *, struct nct_dither *, int) = NULL;

  if(ctable != NULL) {
    image_colortable_initiate_dither(ctable, &dith, bmhd->w);
    ctfunc = image_colortable_index_32bit_function(ctable);
  }

  init_string_builder(&bldr, 0);
  for(y=0; y<bmhd->h; y++) {
    if(ctfunc != NULL) {
      ctfunc(src, (unsigned INT32 *)cline, bmhd->w, ctable, &dith, bmhd->w);
      src += bmhd->w;
    } else {
      cptr = cline;
      for(x=0; x<bmhd->w; x++) {
	/* ILBM-24 */
	*cptr++ = (src->b<<16)|(src->g<<8)|src->r;
	src++;
      }
    }
    chunky2planar(cline, bmhd->w, line, rbyt, bmhd->nPlanes);
    if(asrc) {
      unsigned char *mask = line + bmhd->nPlanes*rbyt;
      memset(mask, 0, rbyt);
      for(x=0; x<bmhd->w; x++, asrc++)
        if((asrc->r + 2*asrc->g + asrc->b)/4 >= 128)
          mask[x>>3] |= 0x80 >> (x&7);
    }
    if(bmhd->compression == cmpByteRun1)
      packByteRun1(line, rbyt, eplanes, &bldr);
    else
      string_builder_binary_strcat(&bldr, (char *)line, rbyt*eplanes);
  }
  if(ctable != NULL)
    image_colortable_free_dither(&dith);
  free(line);
  return finish_string_builder(&bldr);
}

static void image_ilbm_encode(INT32 args)
{
  struct object *imgo;
  struct mapping *optm = NULL;
  struct image *alpha = NULL, *img;
  struct neo_colortable *ct = NULL;
  struct pike_string *res;
  struct BMHD bmhd;
  int bpp, n = 0;

  extern struct pike_string *make_iff(char *id, struct array *chunks);

  get_all_args(NULL, args, (args>1 && !UNSAFE_IS_ZERO(&sp[1-args])? "%o%m":"%o"),
	       &imgo, &optm);

  if((img=get_storage(imgo, image_program))==NULL)
     Pike_error("Image.ILBM.encode: illegal argument 1\n");

  if(optm != NULL) {
    struct svalue *s;
    if((s = simple_mapping_string_lookup(optm, "alpha"))!=NULL && !UNSAFE_IS_ZERO(s))
      if(TYPEOF(*s) != T_OBJECT ||
	 (alpha=get_storage(s->u.object, image_program))==NULL)
	Pike_error("Image.ILBM.encode: option (arg 2) \"alpha\" has illegal type\n");
    if((s=simple_mapping_string_lookup(optm, "palette"))!=NULL && !UNSAFE_IS_ZERO(s))
      if(TYPEOF(*s) != T_OBJECT ||
	 (ct=
	  get_storage(s->u.object, image_colortable_program))==NULL)
	Pike_error("Image.ILBM.encode: option (arg 2) \"palette\" has illegal type\n");
  }

  if (!img->img)
    Pike_error("Image.ILBM.encode: no image\n");
  if (alpha && !alpha->img)
    Pike_error("Image.ILBM.encode: no alpha image\n");
  if (alpha && (alpha->xsize != img->xsize || alpha->ysize != img->ysize))
    Pike_error("Image.ILBM.encode: alpha and image differ in size\n");

  if(ct && ct->type == NCT_NONE)
    ct = NULL;

  if(ct) {
    ptrdiff_t sz = image_colortable_size(ct);
    if(sz < 1)
      Pike_error("There are no colors in the colortable.\n");
    for(bpp=1; (1<<bpp)<sz; bpp++);
  } else
    bpp = 24;

  bmhd.w = img->xsize;
  bmhd.h = img->ysize;
  bmhd.x = bmhd.y = 0;
  bmhd.nPlanes = bpp;
  bmhd.masking = alpha? mskHasMask : mskNone;
  bmhd.compression = (img->xsize>32? cmpByteRun1:cmpNone);
  bmhd.pad1 = 0;
  bmhd.transparentColor = 0;
  bmhd.xAspect = bmhd.yAspect = 1;
  bmhd.pageWidth = img->xsize;
  bmhd.pageHeight = img->ysize;

  push_svalue(&string_[string_BMHD]);
  push_string(make_bmhd(&bmhd));
  f_aggregate(2);
  n++;

  if(ct) {
    struct pike_string *str = begin_shared_string(image_colortable_size(ct)*3);
    push_svalue(&string_[string_CMAP]);
    image_colortable_write_rgb(ct, STR0(str));
    push_string(end_shared_string(str));
    f_aggregate(2);
    n++;
  }

  push_svalue(&string_[string_BODY]);
  push_string(make_body(&bmhd, img, alpha, ct));
  f_aggregate(2);
  n++;

  f_aggregate(n);
  res = make_iff("ILBM", sp[-1].u.array);
  pop_n_elems(args+1);
  push_string(res);
}


/** module *******************************************/

struct program *image_encoding_ilbm_program=NULL;

void init_image_ilbm(void)
{
   static const char *str[] = { "BMHD", "CMAP", "CAMG", "BODY" };
   int n;

   for(n=0; n<4; n++) {
     push_string(make_shared_binary_string(str[n], 4));
     assign_svalue_no_free(&string_[n], sp-1);
     pop_stack();
   }

   ADD_FUNCTION("__decode",image_ilbm___decode,tFunc(tStr,tArray),0);
   ADD_FUNCTION("_decode",image_ilbm__decode,
		tFunc(tOr(tStr,tArray),tMapping),0);
   ADD_FUNCTION("decode",img_ilbm_decode,tFunc(tOr(tStr,tArray),tObj),0);
   ADD_FUNCTION("decode_header",image_ilbm_decode_header,
                tFunc(tStr,tMapping),0);
   ADD_FUNCTION("encode",image_ilbm_encode,
		tFunc(tObj tOr(tVoid,tMap(tStr,tMix)),tStr),0);
}

void exit_image_ilbm(void)
{
  int n;
  for(n=0; n<4; n++)
    free_svalue(&string_[n]);
}

/*! @endmodule
 */

/*! @endmodule
 */
