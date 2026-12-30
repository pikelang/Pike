/*
|| This file is part of Pike. For copyright information see COPYRIGHT.
|| Pike is distributed under GPL, LGPL and MPL. See the file COPYING
|| for more information.
*/

#include "global.h"
#include "interpret.h"
#include "object.h"

#include "atari.h"

extern struct program *image_program;

/* Move the colors from first to last, inclusive, one step up if up is true,
 * and otherwise one step down. */
void rotate_atari_palette(struct atari_palette* pal, unsigned int first,
                          unsigned int last, int up)
{
  rgb_group tmp;
  size_t len;

  if(first >= last || last >= pal->size) return;

  len = (last - first) * sizeof(rgb_group);
  if(up) {
    tmp = pal->colors[last];
    memmove(pal->colors + first + 1, pal->colors + first, len);
    pal->colors[first] = tmp;
  }
  else {
    tmp = pal->colors[first];
    memmove(pal->colors + first, pal->colors + first + 1, len);
    pal->colors[last] = tmp;
  }
}

void free_atari_palette(struct atari_palette* pal)
{
  if(pal) {
    if(pal->colors) free(pal->colors);
    free(pal);
  }
}

/* pal is 2*size of palette data */
struct atari_palette* decode_atari_palette(unsigned char *pal,
					  unsigned int size)
{
  unsigned int i, ste=0;
  struct atari_palette* ret_pal = xalloc(sizeof(struct atari_palette));

  ret_pal->size=size;
  ret_pal->colors=xalloc(size*sizeof(rgb_group) + RGB_VEC_PAD);

  if(size==2)
  {
    /* Monochrome. The lowest bit of the first color is the color of the
     * pixels that are 0, which normally is white. */
    COLORTYPE zero = pal[1]&1 ? 255 : 0;
    rgb_group *c = ret_pal->colors;
    c[0].r = c[0].g = c[0].b = zero;
    c[1].r = c[1].g = c[1].b = 255-zero;
    return ret_pal;
  }

  /* STE palettes have a fourth, lowest, bit for each channel. ST palettes
   * don't, and 7 is full intensity. */
  for(i=0; i<size && !ste; i++)
    ste = (pal[i*2]&0x08) || (pal[i*2+1]&0x88);

  for(i=0; i<size; i++)
  {
    unsigned int v[3], j;
    v[0] = pal[i*2];
    v[1] = pal[i*2+1]>>4;
    v[2] = pal[i*2+1];
    for(j=0; j<3; j++)
      if(ste)
        v[j] = (v[j]&7)*0x22 + ((v[j]&8)?0x11:0);
      else
        v[j] = ((v[j]&7)*0x124)>>3;
    ret_pal->colors[i].r = v[0];
    ret_pal->colors[i].g = v[1];
    ret_pal->colors[i].b = v[2];
  }
  return ret_pal;
}

/* q is 32000 bytes of data.
   resolution is { 0=low, 1=medium, 2=high }
*/
struct object* decode_atari_screendump(unsigned char *q,
				      unsigned int resolution,
				      struct atari_palette *pal)
{
  struct object *img=0;
  unsigned int by, bi, c=0;

  switch(resolution)
  {
  case 0:
    /* Low resolution (320x200x16) */
    if(pal->size < 16)
      Pike_error("Low res palette too small.\n");

    push_int( 320 );
    push_int( 200 );
    img = clone_object( image_program, 2 );
    for(by=0; by<32000; by+=8)
    {
      for(bi=128; bi!=0; bi=bi>>1)
	((struct image *)img->storage)->img[c++] =
	  pal->colors[ !!(q[by]&bi) + 2*!!(q[by+2]&bi) +
                      4*!!(q[by+4]&bi) + 8*!!(q[by+6]&bi) ];
      for(bi=128; bi!=0; bi=bi>>1)
	((struct image *)img->storage)->img[c++] =
	  pal->colors[ !!(q[by+1]&bi) + 2*!!(q[by+3]&bi) +
                      4*!!(q[by+5]&bi) + 8*!!(q[by+7]&bi) ];
    }
    break;

  case 1:
    /* Medium resolution (640x200x4) */
    if(pal->size < 4)
      Pike_error("Low res palette too small.\n");

    push_int( 640 );
    push_int( 200 );
    img = clone_object( image_program, 2 );
    for(by=0; by<32000; by+=4)
    {
      for(bi=128; bi!=0; bi=bi>>1)
	((struct image *)img->storage)->img[c++] =
	  pal->colors[ !!(q[by]&bi) + 2*!!(q[by+2]&bi) ];
      for(bi=128; bi!=0; bi=bi>>1)
	((struct image *)img->storage)->img[c++] =
	  pal->colors[ !!(q[by+1]&bi) + 2*!!(q[by+3]&bi) ];
    }
    break;

  case 2:
    /* High resolution (640x400x2) */
    if(pal->size < 2)
      Pike_error("High res palette too small.\n");

    push_int( 640 );
    push_int( 400 );
    img = clone_object( image_program, 2 );
    for(by=0; by<32000; by++)
    {
      for(bi=128; bi!=0; bi=bi>>1)
      {
        ((struct image *)img->storage)->img[c++] = pal->colors[ !!(q[by]&bi) ];
      }
    }
    break;
  }

  return img;
}
