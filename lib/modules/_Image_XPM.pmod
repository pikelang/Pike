#pike __REAL_VERSION__

//! @appears Image.XPM
//! X PixMap image format, used for icons in the X Window System. The
//! images are stored as C source code, with one or more characters for
//! each pixel.
//!
//! Only XPM3 is supported, which has been the standard since 1991, and
//! not XPM1 and XPM2.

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

// Parse the strings and the header. Returns the strings and, except for
// the images, the result of _decode().
private array(array(string)|mapping(string:mixed)) parse_header(string what)
{
  array(string)|zero data = _xpm_strings(what);
  if(!data || !sizeof(data))
    error("This is not a XPM image\n");

  int width, height, ncolors, cpp, hot_x, hot_y;
  int n = sscanf(data[0], "%*[ \t]%d%*[ \t]%d%*[ \t]%d%*[ \t]%d"
                 "%*[ \t]%d%*[ \t]%d",
                 width, height, ncolors, cpp, hot_x, hot_y);
  // NB: The ignored whitespace is counted too.
  if(n < 8 || width < 1 || height < 1 || ncolors < 1 || cpp < 1)
    error("Illegal size, number of colors or characters per pixel\n");

  mapping(string:mixed) res = ([
    "type": "image/xpm",
    "format": "image/xpm",
    "xsize": width,
    "ysize": height,
    "ncolors": ncolors,
    "cpp": cpp,
  ]);
  if(n == 12)
  {
    res->hot_x = hot_x;
    res->hot_y = hot_y;
  }
  return ({ data, res });
}

//! @decl mapping(string:string|int) decode_header(string(8bit) data)
//! @belongs Image.XPM
//!
//! Get information about an XPM image without decoding it. Only the start
//! of the file is needed, up to and including the first string in the
//! array.
//!
//! @returns
//!   @mapping
//!     @member string "type"
//!     @member string "format"
//!       The MIME type, @expr{"image/xpm"@}.
//!     @member int(1..) "xsize"
//!     @member int(1..) "ysize"
//!       The size of the image.
//!     @member int(1..) "ncolors"
//!       The number of colors in the file.
//!     @member int(1..) "cpp"
//!       The number of characters for each pixel.
//!     @member int "hot_x"
//!     @member int "hot_y"
//!       The position of the hotspot. Only present if the image has one.
//!   @endmapping
//!
//! @throws
//!   An error is thrown if the data isn't an XPM image.
//!
//! @seealso
//!   @[_decode]
mapping(string:string|int) decode_header( string what )
{
  return parse_header(what)[1];
}

//! @decl mapping(string:string|int|Image.Image) _decode(string(8bit) data, @
//!                                                    mapping|void options)
//! @belongs Image.XPM
//!
//! Decode an XPM image.
//!
//! The colors can be given as X11 color names, e.g.
//! @expr{"light sea green"@} and @expr{"gray50"@}, or as @tt{#rgb@} with
//! the same number of hexadecimal digits for each channel. If a color has
//! different values for different kinds of displays, the one for color
//! displays is used if there is one, and otherwise the one for grayscale
//! or black and white. Colors that can't be recognized become black.
//!
//! @param data
//!   The contents of the file. There must be an @tt{/* XPM *@}@tt{/@}
//!   comment before the image.
//!
//! @param options
//!   No options are currently supported.
//!
//! @returns
//!   The same values as from @[decode_header], and in addition:
//!   @mapping
//!     @member Image.Image "image"
//!       The image. Transparent pixels are black.
//!     @member Image.Image "alpha"
//!       Black for transparent pixels and white for the other ones. It's
//!       included also if there are no transparent pixels.
//!   @endmapping
//!
//! @throws
//!   An error is thrown if the data isn't a complete XPM image.
//!
//! @note
//!   Extensions (@tt{XPMEXT@}) in the file are ignored.
//!
//! @seealso
//!   @[decode], @[decode_header]
mapping(string:string|int|Image.Image) _decode( string what,
                                                mapping|void opts )
{
  TI("Find strings");
  [array(string) data, mapping(string:mixed) retopts] = parse_header(what);
  int width = retopts->xsize, height = retopts->ysize;
  int ncolors = retopts->ncolors, cpp = retopts->cpp;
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


// The characters that are used for the pixels by encode().
protected constant ok = ({
  "`",  ".",  "+",  "@",  "#",  "$",  "%",  "*",  "=",  "-",  ";",  ">",  ",",
  "'",  ")",  "!",  "~",  "{",  "]",  "^",  "/",  "(",  "_",  ":",  "<",  "[",
  "}",  "|",  "1",  "2",  "3",  "4",  "5",  "6",  "7",  "8",  "9",  "0",  "a",
  "b",  "c",  "d",  "e",  "f",  "g",  "h",  "i",  "j",  "k",  "l",  "m",  "n",
  "o",  "p",  "q",  "r",  "s",  "t",  "u",  "v",  "w",  "x",  "y",  "z",  "A",
  "B",  "C",  "D",  "E",  "F",  "G",  "H",  "I",  "J",  "K",  "L",  "M",  "N",
  "O",  "P",  "Q",  "R",  "S",  "T",  "U",  "V",  "W",  "X",  "Y",  "Z",  " ",
});

private array|zero cmap_t;

// The most colors that can be stored, with one left for transparency.
private constant max_colors = 8099;

// Returns a sorted array with the colors in the image as binary strings, or
// zero if there are too many of them.
private array(string)|zero get_colors( string pixels, int row_size )
{
  mapping(string:int) colors = ([]);
  for(int pos = 0; pos < sizeof(pixels); pos += row_size)
  {
    foreach(pixels[pos..pos+row_size-1]/3, string c)
      colors[c] = 1;
    if(sizeof(colors) > max_colors) return 0;
  }
  return sort(indices(colors));
}

//! @decl string(8bit) encode(Image.Image image, mapping(string:mixed)|void options)
//! @belongs Image.XPM
//!
//! Encode an image as XPM, with two characters for each pixel.
//!
//! Images with at most 8099 colors are stored exactly. If there are more,
//! the number of colors is reduced and the image is dithered, unless
//! @expr{"colortable"@} is given.
//!
//! @param options
//!   @mapping
//!     @member string(7bit) "name"
//!       The name of the C variable. The default is @expr{"image"@}.
//!       Characters that can't be used in C are replaced with @tt{_@}.
//!     @member string(8bit) "comment"
//!       A comment to add to the start of the file.
//!     @member Image.Colortable "colortable"
//!       The colors to use. All of them are stored, also if they aren't
//!       used in the image. There can be at most 8100, including the
//!       transparent one. The lookup and dithering methods that are set in
//!       the colortable are used.
//!     @member Image.Image "alpha"
//!       Pixels that are closer to black than to white in this image, which
//!       must have the same size, become transparent. The colors of those
//!       pixels are lost.
//!   @endmapping
//!
//! @throws
//!   An error is thrown if the image is empty, if the alpha image has
//!   another size, if there are too many colors in the colortable, or if
//!   the comment has characters over 255.
//!
//! @seealso
//!   @[decode], @[Image.Colortable]
string(8bit) encode( Image.Image what, mapping(string:mixed)|void options )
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
  options = options || ([]);
  int width = what->xsize();
  if(!width || !what->ysize())
    error("The image is empty.\n");

  // Make sure that the result is valid C.
  string name = options->name || "image";
  name = map(name, lambda(int c) {
      return (c < 128 && (Unicode.is_wordchar(c) || c == '_')) ? c : '_';
    });
  if(name == "" || (name[0] >= '0' && name[0] <= '9'))
    name = "_" + name;
  string comment = "";
  if(options->comment)
  {
    if(String.width(options->comment) > 8)
      error("The comment has characters over 255.\n");
    // NB: One at a time, since a new "/*" may appear in the first step.
    comment = replace(replace(options->comment, "*/", "* /"), "/*", "/ *");
    comment = "/* " + comment + " */\n";
  }

  TD("Encode CT");
  object|zero ct = options->colortable;
  array(string) rows, rgb;
  if(!ct)
  {
    string pixels = (string)what;
    if(rgb = get_colors(pixels, width*3))
    {
      // All the colors fit.
      mapping(string:int) index = mkmapping(rgb, indices(rgb));
      rows = allocate(what->ysize());
      foreach(rows; int row;)
        rows[row] = (string)predef::rows(index,
                                         pixels[row*width*3..
                                                (row+1)*width*3-1]/3);
    }
    else
    {
      // The faster lookup is good enough together with the dithering.
      ct = Image.Colortable( what, 8089 );
      ct->rigid( 25, 25, 25 );
      ct->floyd_steinberg();
    }
  }
  TD("Encode map");
  if(ct)
  {
    if(sizeof(ct) > sizeof(cmap_t))
      error("Too many colors.\n");
    rows = ct->index(what)/width;
    rgb = ((string)ct)/3;
  }

  TD("Encode colors");
  int ncolors;
  array colors = ({});
  foreach(rgb, string c)
    colors += ({sprintf("%s c #%02x%02x%02x",
                        cmap_t[ncolors++], c[0], c[1], c[2])});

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
    comment+
    "static char *"+name+"[] = {\n"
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

//! @decl Image.Image decode(string(8bit) data)
//! @belongs Image.XPM
//!
//! Decode an XPM image. Transparent pixels become black. Use @[_decode] to
//! find out which ones they are.
//!
//! @throws
//!   An error is thrown if the data isn't a complete XPM image.
//!
//! @seealso
//!   @[_decode], @[encode]
Image.Image decode( string what )
{
  return _decode(what)->image;
}
