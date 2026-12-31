#pike __REAL_VERSION__

//! @appears Image.PS
//! Codec for the Adobe page description language PostScript.
//!
//! Some EPS files, mainly from Adobe Photoshop, can be decoded with the
//! built-in support: the ones that begin with
//! @tt{%!PS-Adobe-3.0 EPSF-3.0@} and have uncompressed 8-bit data
//! described by an @tt{%ImageData@} comment. The program Ghostscript is
//! needed for everything else.

protected string find_in_path( string file )
{
  string path=getenv("PATH");
  foreach(path ? path/":" : ({}) , path)
    if(file_stat(path=combine_path(path,file)))
      return path;
}

// The width and height in the PNM header at the start of data, or 0
// if the header isn't complete.
protected array(int)|zero pnm_size(string data)
{
  array(int) size = ({});
  int i = 2;
  if (sizeof(data) < 2 || data[0] != 'P') return 0;
  while (sizeof(size) < 2) {
    // Whitespace and comments.
    while (i < sizeof(data) && (< ' ', '\t', '\r', '\n', '#' >)[data[i]]) {
      if (data[i] == '#') {
        i = search(data, "\n", i);
        if (i < 0) return 0;
      }
      i++;
    }
    int j = i;
    while (j < sizeof(data) && data[j] >= '0' && data[j] <= '9') j++;
    if (j == sizeof(data)) return 0;
    size += ({ (int)data[i..j-1] });
    i = j;
  }
  return size;
}

// Split a DOS EPS binary file into the PostScript and the TIFF preview.
// The preview is 0 if there is none. Returns 0 for other files.
protected array(string|zero)|zero split_dos_eps(string data)
{
  if (!has_prefix(data, "\xc5\xd0\xd3\xc6")) return 0;
  int ps_start, ps_len, tiff_start, tiff_len;
  // NB: There's a WMF preview and a checksum too.
  sscanf(data, "%*4c%-4c%-4c%*8s%-4c%-4c",
         ps_start, ps_len, tiff_start, tiff_len);
  return ({ data[ps_start..ps_start+ps_len-1],
            tiff_start && tiff_len &&
            data[tiff_start..tiff_start+tiff_len-1] });
}

// Parse the %ImageData comment in an EPS file. Returns 0 if there is none
// that the built-in decoder can handle, and otherwise the width, height,
// color mode, number of extra channels, encoding, and the line before the
// image data.
protected array(int|string)|zero parse_image_data(string data)
{
  if (!has_prefix(data, "%!PS-Adobe-3.0 EPSF-3.0")) return 0;
  int width, height, bits, ncols, nbws, width2, encoding;
  string init_tag;
  if ((sscanf(data,
              "%*s%%ImageData:%*[ ]%d%*[ ]%d%*[ ]%d%*[ ]%d%"
              "*[ ]%d%*[ ]%d%*[ ]%d%*[ ]\"%s\"",
              width, height, bits, ncols,
              nbws, width2, encoding, init_tag) <= 7) ||
      (width != width2) || (width <= 0) || (height <= 0) || (bits != 8) ||
      !(< 1, 2 >)[encoding])
    return 0;
  return ({ width, height, ncols, nbws, encoding, init_tag });
}

// Decode an EPS file without Ghostscript. Returns 0 if it's not possible.
protected Image.Image|zero decode_image_data(string data)
{
  array(int|string)|zero info = parse_image_data(data);
  if (!info) return 0;
  [int width, int height, int ncols, int nbws, int encoding,
   string init_tag] = info;

  int len;
  string term, raw;
  if ((sscanf(data, "%*s%%%%BeginBinary:%*[ ]%d%[\r\n]%s",
              len, term, raw) != 5) ||
      (len <= 0) || !has_prefix(raw, init_tag + term))
    return 0;

  raw = raw[sizeof(init_tag+term)..len-1];
  if (encoding == 2)
    raw = String.hex2string(raw - term);
  if (sizeof(raw) != width*height*(ncols+nbws)) return 0;

  // The channels are interleaved row by row.
  array(string) rows = raw/width;
  array(string) channels =
    map(enumerate(ncols+nbws), lambda(int first) {
        string channel = "";
        for (int i = first; i < sizeof(rows); i += ncols+nbws)
          channel += rows[i];
        return channel;
      });
  if (ncols == 3)
    return Image.Image(width, height, "rgb", @channels[..2]);
  if (ncols == 4)
    return Image.Image(width, height, "adjusted_cmyk", @channels[..3]);
  // The first extra channel is a preview in black and white.
  string grey = channels[nbws && ncols];
  return Image.Image(width, height, "rgb", grey, grey, grey);
}

// Find the values in a bounding box comment. If the first one says that
// they are at the end of the file, the last one is used.
protected array(float)|zero find_box(string data, string comment)
{
  array(float)|zero box;
  int atend;
  for (int pos = 0; (pos = search(data, comment, pos)) >= 0;) {
    int start = pos;
    pos += sizeof(comment);
    if (start && data[start-1] != '\n' && data[start-1] != '\r')
      continue;
    string rest = data[pos..pos+255];
    float x0, y0, x1, y1;
    if (sscanf(rest, "%*[ \t]%f%*[ \t]%f%*[ \t]%f%*[ \t]%f",
               x0, y0, x1, y1) == 8) {
      box = ({ x0, y0, x1, y1 });
      if (!atend) return box;
    }
    else if (sscanf(rest, "%*[ \t](atend)%*s") == 2)
      atend = 1;
  }
  return box;
}

// The bounding box in points, or 0 if there is none that can be used.
protected array(float)|zero bounding_box(string data)
{
  array(float)|zero box = find_box(data, "%%BoundingBox:");
  if (!box || box[2] <= max(box[0], 0.0) || box[3] <= max(box[1], 0.0))
    return 0;
  // NB: It could belong to an EPS file that is included in this one.
  array(float)|zero exact = find_box(data, "%%HiResBoundingBox:");
  if (exact && exact[2] > exact[0] && exact[3] > exact[1] &&
      max(@map(Array.sum_arrays(`-, box, exact), abs)) <= 1.0)
    return exact;
  return box;
}

//! @decl Image.Image decode(string(8bit)|zero data, @
//!                          mapping(string:mixed)|void options)
//!
//! Decode the first page of a PostScript or EPS file.
//!
//! If the file has a bounding box, i.e. a @tt{%%BoundingBox@} comment,
//! the image is cropped to it. Otherwise it's the whole page.
//!
//! Ghostscript is run with @tt{-dSAFER@}, so the PostScript can't read or
//! write files other than the input.
//!
//! @param data
//!   The contents of the file. It may be @expr{0@} if the option
//!   @expr{"file"@} is used.
//!
//!   For DOS EPS binary files, the TIFF preview is returned if there is
//!   one, and if Pike has support for TIFF. It's often smaller than the
//!   real image. Use the option @expr{"force_gs"@} to avoid this.
//!
//! @param options
//!   All of the options except @expr{"force_gs"@} are only used when the
//!   file is decoded with Ghostscript.
//!   @mapping
//!     @member int "dpi"
//!       The resolution the image should be rendered in. Defaults to 100.
//!     @member int "max_pixels"
//!       The largest image, in pixels, that Ghostscript may render.
//!       Larger pages give an error. Defaults to 100000000.
//!     @member int|float "timeout"
//!       The number of seconds that Ghostscript may run. Defaults to 30.
//!     @member string "device"
//!       The Ghostscript device to use. It must generate images in a PNM
//!       format, e.g. @expr{"pgmraw"@} for grayscale. Defaults to
//!       @expr{"ppmraw"@}.
//!     @member string "binary"
//!       Path to the Ghostscript binary to be used. The default is
//!       @tt{gs@} in the path.
//!     @member bool "force_gs"
//!       Always use Ghostscript, instead of the built-in support or the
//!       TIFF preview.
//!     @member bool "eps_crop"
//!       Let Ghostscript crop EPS files to the bounding box, with the
//!       option @tt{-dEPSCrop@}. Unlike the normal cropping, this handles
//!       parts of the image that are below or to the left of the page. It
//!       only has an effect if the file begins with e.g.
//!       @tt{%!PS-Adobe-3.0 EPSF-3.0@}. Other files aren't cropped at all.
//!     @member bool "cie_color"
//!       Use the option @tt{-dUseCIEColor@} to Ghostscript, for mapping
//!       color values through a CIE color space.
//!     @member string "file"
//!       The name of a file that Ghostscript should read directly, instead
//!       of @[data]. If @[data] is given too, it's used to find the
//!       bounding box, so it should be the contents of the same file.
//!       Without it the image isn't cropped, except with
//!       @expr{"eps_crop"@}.
//!   @endmapping
//!
//! @throws
//!   An error is thrown if the data isn't PostScript, if Ghostscript is
//!   needed but isn't installed, if it fails or runs for too long, or if
//!   the image is too large.
//!
//! @note
//!   Some versions of @tt{gs@} on macOS have problems with reading files
//!   on stdin. If this occurs, try writing to a plain file and specifying
//!   the @expr{"file"@} option.
//!
//! @note
//!   If the option @expr{"file"@} is used, the file must have a
//!   @tt{showpage@} command or begin like an EPS file. Versions 7.x and
//!   earlier of @tt{gs@} don't support EPS files with this option.
Image.Image decode( string|zero data, mapping(string:mixed)|void options )
{
  if(!options) options = ([]);
  if (!data && !options->file)
    error("Either the data or the option \"file\" must be given.\n");
  if (data) {
    if (array(string|zero) parts = split_dos_eps(data)) {
#if constant(Image.TIFF.decode)
      if (parts[1] && !options->force_gs)
        return Image.TIFF.decode(parts[1]);
#endif
      data = parts[0];
    }
    if(data[0..3] != "%!PS")
      error("This is not a postscript file!\n");

    if(!options->force_gs)
      if (Image.Image img = decode_image_data(data))
        return img;
  }

  int max_pixels = options->max_pixels || 100000000;
  // The part of the page to return, in pixels from the lower left corner.
  array(int)|zero crop;
  array(string) page_size = ({});
  if (array(float)|zero box =
      data && !options->eps_crop && bounding_box(data)) {
    float scale = (options->dpi||100)/72.0;
    // NB: The margin is for rounding errors.
    crop = ({ (int)floor(box[0]*scale + 0.01),
              (int)floor(box[1]*scale + 0.01),
              (int)ceil(box[2]*scale - 0.01),
              (int)ceil(box[3]*scale - 0.01) });
    crop[2] = max(crop[2], crop[0]+1);
    crop[3] = max(crop[3], crop[1]+1);
    int width = crop[2]-crop[0], height = crop[3]-crop[1];
    if (width * height > max_pixels)
      error("The image is too large (%dx%d pixels).\n", width, height);
    // Use a larger page if the image doesn't fit on both A4 and Letter.
    if (box[2] > 595.0 || box[3] > 792.0)
      page_size = ({ "-dDEVICEWIDTHPOINTS=" + (int)ceil(max(box[2], 612.0)),
                     "-dDEVICEHEIGHTPOINTS=" + (int)ceil(max(box[3], 792.0)) });
  }

  Stdio.File fd = Stdio.File();
  object fd2 = fd->pipe();

  Stdio.File fd3 = Stdio.File();
  object fd4 = fd3->pipe();

  string binary = options->binary || find_in_path("gs");
  array(string) command =
    binary ? ({ binary }) : ({ "/bin/sh", "-c", "exec gs \"$@\"", "gs" });
  command += ({
    "-quiet",
    "-sDEVICE="+(options->device||"ppmraw"),
    "-r"+(options->dpi||100),
    "-dSAFER",
    "-dBATCH",
    "-dNOPAUSE" }) + page_size;

  if(options->eps_crop)
    command += ({"-dEPSCrop"});

  if(options->cie_color)
    command += ({"-dUseCIEColor"});

  command += ({
    "-sOutputFile=-",
    options->file || "-",
    "-c",
    "quit",
  });

  Process.Process pid = Process.create_process( command, ([
    "stdin":fd,
    "stdout":fd4,
    "stderr":fd4,
  ]));
  fd->close();
  fd4->close();

  // Backend to use.
  Pike.Backend be = Pike.Backend();

  // Kill the gs binary in case it hangs.
  int|float timeout = options->timeout || 30;
  int timed_out;
  mixed co =
    be->call_out(lambda() {
                   timed_out = 1;
                   pid->kill(9);
                   fd3->close();
                   destruct(fd3);
                 }, timeout);
  if(!options->file)
  {
    if(!has_value(data, "showpage"))
      data += "\nshowpage\n";
    be->add_file(fd2);
    Stdio.sendfile(({ data }), 0, 0, sizeof(data), 0, fd2,
                   lambda(int n) {
                     fd2->close();
                   });
  } else {
    fd2->close();
  }
  string output = "";
  array(int)|zero size;
  int too_large;
  be->add_file(fd3);
  fd3->set_nonblocking(lambda(mixed ignored, string s) {
                         output += s;
                         if (!size && (size = pnm_size(output)) &&
                             size[0] * size[1] > max_pixels) {
                           // Don't wait for the rest of the image.
                           too_large = 1;
                           pid->kill(9);
                           fd3->close();
                           destruct(fd3);
                         }
                       }, 0,
                       lambda() {
                         fd3->close();
                         destruct(fd3);
                       });
  mixed err = catch {
    while (fd3) {
      be(1.0);
    }
  };
#if 0
  if (err) {
    werror("Backend failed: %s\n", describe_backtrace(err));
  }
#endif
  be->remove_call_out(co);
  int ret_code = pid->wait();
  if (too_large)
    error("The page is too large (%dx%d pixels).\n", size[0], size[1]);
  if (timed_out)
    error("Ghostscript didn't finish in %O seconds.\n", timeout);
  if(ret_code)
    error("Ghostscript failed with exit code: %O:\n%O\n%s\n",
          ret_code, command, output);

  Image.Image i;
  if (catch(i = Image.PNM.decode( output )))
    error("Ghostscript didn't return a PNM image. The file may be without a "
          "showpage command, or the device uses another format.\n%O\n%s\n",
          command, output[..999]);

  if (crop)
    i = i->mirrory()->copy(crop[0], crop[1], crop[2]-1, crop[3]-1,
                           255, 255, 255)->mirrory();
  return i;
}

//! @decl mapping(string:string|Image.Image) _decode(@
//!         string(8bit)|zero data, mapping(string:mixed)|void options)
//!
//! Decode the first page of a PostScript or EPS file. The arguments are
//! the same as for @[decode].
//!
//! @returns
//!   @mapping
//!     @member string "type"
//!       The MIME type, @expr{"application/postscript"@}.
//!     @member Image.Image "image"
//!       The image.
//!   @endmapping
//!
//! @seealso
//!   @[decode]
mapping(string:string|Image.Image) _decode( string|zero data,
                                            mapping(string:mixed)|void options )
{
  return ([ "type":"application/postscript",
            "image":decode( data,options ) ]);
}

//! @decl string(8bit) encode(Image.Image img, @
//!                           mapping(string:int)|void options)
//!
//! Encode an image as PostScript level 2. The file contains binary data.
//!
//! The image is placed in the lower left corner of the page. The size of
//! the page isn't set, so large images may not fit when the file is
//! printed.
//!
//! @param options
//!   @mapping
//!     @member int "dpi"
//!       The resolution of the encoded image. Defaults to 100. Use the
//!       same value in @[decode] to get an image of the same size back.
//!     @member bool "eps"
//!       Create an EPS file, that can be included in other documents,
//!       instead of a page that can be printed.
//!   @endmapping
//!
//! @seealso
//!   @[decode]
string(8bit) encode( Image.Image img, mapping(string:int)|void options )
{
  int w = img->xsize(), h = img->ysize();
  string i = (string)img;
  float scl = 72.0 / ((options&&options->dpi)||100);
  int eps = options && options->eps;
  string res;
  res =("%!PS-Adobe-3.0"+(eps ? " EPSF-3.0" : "")+"\n"
        "%%DocumentData: Clean8Bit\n"
        "%%BoundingBox: 0 0 "+(int)ceil(w*scl-0.001)+" "+
        (int)ceil(h*scl-0.001)+"\n"+
        sprintf("%%%%HiResBoundingBox: 0 0 %f %f\n", w*scl, h*scl)+
        "%%EndComments\n"
        "%%BeginProlog\n"
        "30 dict begin\n"
        "/tmpstr 256 string def\n"
        "/dnl{currentfile tmpstr readline pop pop}bind def\n"
        "/di{dnl gsave scale 2 copy pop string/pxdat exch def\n"
        " 2 copy 8 [4 2 roll dup 0 0 4 2 roll neg 0 3 2 roll] {currentfile\n"
        " pxdat readstring pop}false 3 colorimage grestore}bind def\n"
        "%%EndProlog\n");

  res += sprintf("%d %d %f %f di\n", w, h, scl*w, scl*h);
  res +="%%BeginData "+sizeof(i)+" Binary Bytes\n" + i +"\n%%EndData\n";

  if( !eps )
    res += "showpage\n";
  res += "%%Trailer\n" "end\n" "%%EOF\n";
  return res;
}

//! An alias for @[encode].
function _encode = encode;

//! @decl mapping(string:string|int)|zero decode_header(string(8bit) data)
//!
//! Get information about the image in an EPS file, without using
//! Ghostscript.
//!
//! This is only possible for files that @[decode] has built-in support
//! for, and for DOS EPS binary files with a TIFF preview, if Pike has
//! support for TIFF.
//!
//! @returns
//!   Returns @expr{0@} for all other data. For files with a TIFF preview,
//!   the result is the one from @[Image.TIFF.decode_header] for the
//!   preview. Otherwise it's:
//!   @mapping
//!     @member int "xsize"
//!     @member int "ysize"
//!       The size of the image in pixels.
//!     @member string "type"
//!       The MIME type, @expr{"application/postscript"@}.
//!     @member string "color_space"
//!       The color space of the image. One of @expr{"GRAYSCALE"@},
//!       @expr{"LAB"@}, @expr{"RGB"@}, @expr{"CMYK"@} and
//!       @expr{"UNKNOWN"@}.
//!   @endmapping
mapping(string:mixed)|zero decode_header(string data)
{
  if (array(string|zero) parts = split_dos_eps(data)) {
#if constant(Image.TIFF.decode_header)
    if (parts[1])
      return Image.TIFF.decode_header(parts[1]);
#endif
    data = parts[0];
  }

  array(int|string)|zero info = parse_image_data(data);
  if (!info) return 0;
  return ([ "type": "application/postscript",
            "xsize": info[0],
            "ysize": info[1],
            "color_space": ([ 1: "GRAYSCALE", 2: "LAB", 3: "RGB",
                              4: "CMYK" ])[info[2]] || "UNKNOWN" ]);
}
