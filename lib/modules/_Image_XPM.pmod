#pike __REAL_VERSION__

//! @appears Image.XPM
//! X PixMap image format.
//! Specifically, XPM3.
//!
//! XPM1 and XPM2 are not supported.  (XPM3 has been the standard since
//! 1991).

inherit Image._XPM;
#if 0
# define TE( X )  werror("XPM profile: %-20s ... ", (X));
int old_time,start_time;
# define TI(X) start_time=old_time=gethrtime();TE(X)
# define TD( X ) do{\
 werror("%3.02f (%3.02f)\n", (gethrtime()-old_time)/1000000.0,(gethrtime()-start_time)/1000000.0);\
 TE(X);  \
 old_time = gethrtime(); \
} while(0);
#else
# define TI(X)
# define TD(X)
# define TE(X)
#endif

//! @decl mapping _decode(string bytes, mapping|void options)
//! @belongs Image.XPM
//!
//! Decode the given XPM image.
//!
//! @mapping
//!   @member Image.Image "image"
//!   @member Image.Image "alpha"
//!     Black for transparent pixels and white for the other ones.
//!   @member string "format"
//!     The MIME type, @expr{"image/xpm"@}.
//!   @member int "hot_x"
//!   @member int "hot_y"
//!     The position of the hotspot. Only present if the image has one.
//! @endmapping
//!
//! No options are currently supported.

#if constant(Image._XPM._xpm_strings)
mapping _decode( string what, void|mapping opts )
{
  if(!opts)
    opts = ([]);
  mapping retopts = ([ ]);
  retopts->format = "image/xpm";
  TI("Find strings");
  array(string) data = _xpm_strings(what);
  if(!data || !sizeof(data))
    error("This is not a XPM image\n");

  int width, height, ncolors, cpp, hot_x, hot_y;
  int n = sscanf(data[0], "%*[ \t]%d%*[ \t]%d%*[ \t]%d%*[ \t]%d"
                 "%*[ \t]%d%*[ \t]%d",
                 width, height, ncolors, cpp, hot_x, hot_y);
  if(n < 8 || width < 1 || height < 1 || ncolors < 1 || cpp < 1)
    error("Illegal size, number of colors or characters per pixel\n");
  if(n == 12)
  {
    retopts->hot_x = hot_x;
    retopts->hot_y = hot_y;
  }
  if(sizeof(data) < 1+ncolors+height ||
     sizeof(data[1+ncolors]) < width*cpp)
    error("Too little data in XPM image\n");
  array(string) colors = data[1..ncolors];
  TD("Creating images");
  object i = Image.Image( width, height );
  object a = Image.Image( width, height,255,255,255 );
  TD("Decoding image");

  _xpm_write_rows( i,a,cpp,colors,data );

  TD("Done");

  retopts->image = i;
  retopts->alpha = a;
  return retopts;
}
#else
mapping _decode( string what, void|mapping opts )
{
  array data;
  mapping retopts = ([ ]);
  retopts->format = "image/xpm";
  if(!opts)
    opts = ([]);
  TI("Scan for header");
  if(sscanf(what, "%*s/*%*[ \t]XPM%*[ \t]*/%*s{%s", what)  != 5)
    error("This is not a XPM image (1)\n");

  if(sizeof(what)<100000)
  {
    TD("Extra scan for small images");
    sscanf(what, "%s\n/* XPM */", what ) ||
      sscanf(what, "%s\n/*\tXPM\t*/", what ) ||
      sscanf(what, "%s\n/*\tXPM */", what )||
      sscanf(what, "%s\n/* XPM */", what );

    /* This is just a sanity check... */
    what = reverse(what);
    if(sscanf(what, "%*s}%s", what) != 2)
      error("This is not a XPM image (3)\n");
    what = reverse(what);
  }

  TD("Explode");
  data = what/"\n";
  what = 0;
  int len = sizeof(data);

  TD("Trim");
  _xpm_trim_rows( data );

  array values = (array(int))(replace(data[0], "\t", " ")/" "-({""}));
  int width = values[0];
  int height = values[1];
  if(!width || !height)
    error("Width or height == 0\n");

  int ncolors = values[2];
  int cpp = values[3];
  if(sizeof(values)>5)
  {
    retopts->hot_x = values[4];
    retopts->hot_y = values[5];
  }
  TD("Colors");
  if(sizeof(data) < ncolors+2)
    error("Too few elements in array to decode color values\n");
  array colors;

  colors = sort(data[1..ncolors]);
  TD("Creating images");
  object i = Image.Image( width, height );
  object a = Image.Image( width, height,255,255,255 );
  TD("Decoding image");

  _xpm_write_rows( i,a,cpp,colors,data );

  TD("Done");

  retopts->image = i;
  retopts->alpha = a;
  return retopts;
}
#endif


constant ok = ({
  "`",  ".",  "+",  "@",  "#",  "$",  "%",  "*",  "=",  "-",  ";",  ">",  ",",
  "'",  ")",  "!",  "~",  "{",  "]",  "^",  "/",  "(",  "_",  ":",  "<",  "[",
  "}",  "|",  "1",  "2",  "3",  "4",  "5",  "6",  "7",  "8",  "9",  "0",  "a",
  "b",  "c",  "d",  "e",  "f",  "g",  "h",  "i",  "j",  "k",  "l",  "m",  "n",
  "o",  "p",  "q",  "r",  "s",  "t",  "u",  "v",  "w",  "x",  "y",  "z",  "A",
  "B",  "C",  "D",  "E",  "F",  "G",  "H",  "I",  "J",  "K",  "L",  "M",  "N",
  "O",  "P",  "Q",  "R",  "S",  "T",  "U",  "V",  "W",  "X",  "Y",  "Z",  " ",
});

private array cmap_t;

//! @decl string encode(Image.Image image, mapping|void options)
//! @belongs Image.XPM
//!
//! Encode the given image as a XPM image.
//!
//! This will, at least currently, always produce a
//! 2-characters-per-pixel XPM.
//!
//! The supported options are:
//! @mapping
//!   @member string(1..128) "name"
//!     The name of the C variable. The default is @expr{"image"@}.
//!   @member Image.Colortable "colortable"
//!     The colors to use. There can be at most 8100, including the
//!     transparent one. By default they are selected from the image.
//!   @member Image.Image "alpha"
//!     Pixels that are closer to black than to white in this image, which
//!     must have the same size, become transparent.
//!   @member string(1..128) "comment"
//! @endmapping

string encode( object what, mapping|void options )
{
  int x,y,q;
  TI("Encode init");
  if(!cmap_t)
  {
    cmap_t = allocate( 8100 );
    for(x=0; x<90; x++)
      for(y=0; y<90; y++)
        cmap_t[q++] = ok[x]+ok[y];
  }
  options = options ? options + ([]) : ([]);
  TD("Encode CT");
  if(!options->colortable)
  {
    options->colortable = Image.Colortable( what, 8089 );
    options->colortable->rigid( 25, 25, 25 );
    options->colortable->floyd_steinberg();
  }
  if(!options->name)
    options->name = "image";
  TD("Encode map");
  array rows=options->colortable->index(what)/what->xsize();

  TD("Encode colors");
  int ncolors;
  array colors = ({});
  int n;
  if(sizeof(options->colortable) > sizeof(cmap_t))
    error("Too many colors.\n");
  foreach(((string)options->colortable)/3, mixed c)
  {
    colors += ({sprintf("%s c #%02x%02x%02x",cmap_t[n++],c[0],c[1],c[2])});
    ncolors++;
  }

  TD("Encode alpha");
  if(options->alpha)
  {
    if(options->alpha->xsize() != what->xsize() ||
       options->alpha->ysize() != what->ysize())
      error("The alpha image must have the same size as the image.\n");
    object ac = Image.Colortable( ({ Image.Color.white, Image.Color.black }) );
    array q = ac->index( options->alpha )/what->xsize();
    int alpha_used;
    foreach(q; int y; string transparent)
      if(has_value(transparent, 1))
      {
        array(int) row = (array(int))rows[y];
        foreach(transparent; int x; int c)
          if(c) row[x] = ncolors;
        rows[y] = (string)row;
        alpha_used = 1;
      }
    if(alpha_used)
    {
      if(ncolors >= sizeof(cmap_t))
        error("Too many colors.\n");
      colors += ({cmap_t[ncolors]+" c None"});
      ncolors++;
    }
  }

  TD("Encode color output");
  string res =
    "/* XPM */\n"+
    (options->comment?
     "/* "+replace(options->comment, ({"/*", "*/"}), ({"/", "/"}))+" */\n":"")+
    "static char *"+options->name+"[] = {\n"
    "\""+what->xsize()+" "+what->ysize()+" "+ncolors+" 2\",\n";
  foreach(colors, string c)
    res += "\""+c+"\",\n";
  TD(sprintf("Encode %d rows", sizeof(rows)));

  q = sizeof(rows);
  foreach(rows, string row)
  {
    string r = "";
    int i;
    r += "\"";
    for(i=0; i<sizeof(row); i++)
      r += cmap_t[row[i]];
    res += r+"\",\n";
  }

  TD(sprintf("Encoded %d rows", sizeof(rows)));
  res = res+"};\n";
  TE("Done");
  return res;
}

//! @decl Image.Image decode(string bytes)
//! @belongs Image.XPM

object decode( string what )
{
  return _decode(what)->image;
}
