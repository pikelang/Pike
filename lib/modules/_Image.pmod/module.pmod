#pike __REAL_VERSION__

//! @appears Image

protected constant fmts = ([
  "image/x-pnm" : "PNM",
  "image/x-webp" : "WebP",
  "image/jpeg" : "JPEG",
  "image/x-gimp-image" : "XCF",
  "image/png" : "PNG",
  "image/gif" : "GIF",
  "image/x-ilbm" : "ILBM",
  "image/x-MS-bmp" : "BMP",
  "image/x-sun-raster" : "RAS",
  "image/x-pvr" : "PVR",
  "image/x-tim" : "TIM",
  "image/x-xwd" : "XWD",
  "image/x-pcx" : "PCX",
  "image/x-neo" : "NEO",
  "application/x-photoshop" : "PSD",
]);

//! Attempts to decode @[data] as image data. The heuristics
//! have some limited ability to decode macbinary files as well.
//!
//! @returns
//!   The image, or @expr{0@} (zero) if the data couldn't be decoded.
//!
//! @throws
//!   Throws an error if the data looks like a JPEG file, but is broken.
//!
//! @seealso
//!   @[_decode], @[decode_layers], @[load]
Image.Image|zero decode( string data )
{
    mapping res = _decode( data );
    if( res && res->image )
        return res->image;
}

//! Attempts to decode @[data] as image data. The heuristics
//! have some limited ability to decode macbinary files as well.
//!
//! @param exif
//!   If true, the EXIF data in JPEG files is decoded, and the image is
//!   rotated according to it. See @[exif_decode].
//!
//! @returns
//!   Returns @expr{0@} (zero) if @[data] is zero, and otherwise a mapping:
//!   @mapping
//!     @member string|zero "format"
//!       The name of the format, normally the same as the name of the
//!       module in @[Image], e.g. @expr{"PNG"@}. It is @expr{"EPS"@}
//!       for PostScript in EPS files with a binary header.
//!     @member Image.Image|zero "image"
//!       The image, or zero if the data couldn't be decoded.
//!     @member Image.Image|zero "img"
//!       The same as @expr{"image"@}.
//!     @member Image.Image|zero "alpha"
//!       The alpha channel, or zero if there is none.
//!     @member mapping "exif"
//!       The EXIF data. Only included for JPEG files when @[exif] is
//!       true.
//!   @endmapping
//!
//! @throws
//!   Throws an error if the data looks like a JPEG file, but is broken.
//!
//! @seealso
//!   @[decode], @[exif_decode], @[_load]
mapping|zero _decode( string data, int(0..1)|void exif )
{
  Image.Image i, a;
  mapping e;
  string format;

  if(!data)
    return 0;

  // macbinary decoding
  if (data[102..105]=="mBIN" ||
      data[65..68]=="JPEG" ||    // weird standard, that
      data[69..72]=="8BIM")
  {
     int i;
     sscanf(data,"%2c",i);
     // sanity check

     if (i>0 && i<64 && !has_value(data[2..2+i-1],"\0"))
     {
	int p,l;
	sscanf(data[83..86],"%4c",l);    // data fork size
	sscanf(data[120..121],"%2c",p);  // extra header size
	p=128+((p+127)/128)*128;         // data fork position

	if (p<sizeof(data) && l) // extra sanity check
	   data=data[p..p+l-1];
     }
  }

  switch(data[..3]) {
  case "AC10":
    catch {
      i = Image.DWG.decode(data);
      format = "DWG";
    };
    break;
  case "%!PS":
    catch {
      i = Image.PS.decode(data);
      format = "PS";
    };
    break;
#if constant(_Image_WebP.decode)
  case "RIFF":
      if( has_prefix( data[8..], "WEBPVP8" ) )
      {
          catch {
              mapping res = Image.WebP._decode( data );
              i = res->image;
              a = res->alpha;
              format = "WebP";
          };
      }
      break;
#endif
  case "\xc5\xd0\xd3\xc6":	// DOS EPS Binary File Header.
    {
      int ps_start, ps_len, meta_start, meta_len, tiff_start, tiff_len, csum;
      sscanf(data, "%*4c%-4c%-4c%-4c%-4c%-4c%-4c%-2c",
	     ps_start, ps_len, meta_start, meta_len, tiff_start, tiff_len,
	     csum);
      if (csum != 65535) {
	// FIXME: Verify checksum.
      }
#if constant(_Image_TIFF.decode)
      if (tiff_start && tiff_len) {
	catch {
	  i = Image.TIFF.decode(data[tiff_start..tiff_start + tiff_len -1]);
	  format = "TIFF";
	};
	if (i) break;
      }
#endif
      if (ps_start && ps_len) {
	catch {
	  i = Image.PS.decode(data[ps_start..ps_start + ps_len - 1]);
	  format = "EPS";
	};
      }
    }
    break;
  }


  // Use the low-level decode function to get the alpha channel.
#if constant(_Image_GIF)
  if (!i) {
    catch
    {
      array chunks = Image.GIF->_decode( data );

      // If there is more than one render chunk, the image is probably
      // an animation. Handling animations is left as an exercise for
      // the reader. :-)
      foreach(chunks, mixed chunk)
	if(arrayp(chunk) && chunk[0] == Image.GIF.RENDER )
	  [i,a] = chunk[3..4];
      format = "GIF";
    };
  }
#endif

  // Use the low-level EXIF decode function if applicable
#if constant(_Image_JPEG)
  if (!i && data[..1] == "\xff\xd8") {
      mapping res = (exif? Image.JPEG.exif_decode( data ) : Image.JPEG._decode( data ));
      i = res->image;
      a = res->alpha;
      e = res->exif;
      format = "JPEG";
  }
#endif

#if constant(_Image_AVIF.decode)
  if (!i && data[4..7] == "ftyp" &&
      (data[8..11] == "avif" || data[8..11] == "avis")) {
    catch {
      mapping res = Image.AVIF._decode(data);
      i = res->image;
      a = res->alpha;
      format = "AVIF";
    };
  }
#endif

  if(!i) {
    catch {
      // PNM, (JPEG), XCF, PNG, (GIF), ILBM, BMP, RAS, PVR,
      // TIM, XWD, PCX, PSD
      mapping res = Image.ANY._decode( data );
      i = res->image;
      a = res->alpha;
      format = fmts[res->type];
    };
  }

  if(!i)
    foreach( ({ "TGA", "XBM", "XPM", "TIFF", "SVG", "NEO",
       /* Image formats low on headers below this mark */
                "DSI", "HRZ", "AVS", "WBF",
       /* "XFace" Always succeds*/
    }), string fmt )
    {
      catch {
        mixed q = Image[fmt]->_decode( data );
        format = fmt;
        i = q->image;
        a = q->alpha;
      };
      if( i )
        break;
    }

  return  ([
    "format":format,
    "alpha":a,
    "img":i,
    "image":i,
  ]) + (e? (["exif":e]) : ([]));
}

//! Like @[_decode()], but for JPEG files the EXIF data is decoded, and
//! the image is rotated according to it.
//!
//! @seealso
//!   @[Image.JPEG.exif_decode], @[Image.Dims.exif_get]
mapping|zero exif_decode( string data )
{
  return _decode( data, 1 );
}

//! Attempts to decode @[data] as image layer data. GIF, XCF and PSD
//! files can have several layers. Other images give a single layer.
//!
//! @param opt
//!   Options for @[Image.XCF.decode_layers] and
//!   @[Image.PSD.decode_layers]. Not used for other formats.
//!
//! @returns
//!   The layers, or @expr{0@} (zero) if the data couldn't be decoded.
//!
//! @seealso
//!   @[decode], @[load_layers]
array(Image.Layer)|zero decode_layers( string data, mapping|void opt )
{
  array i;
  function f;
  if(!data)
    return 0;

#if constant(_Image_GIF)
  catch( i = Image["GIF"]->decode_layers( data ) );
#endif

  if(!i)
    foreach( ({ "XCF", "PSD" }), string fmt )
      if( (f=Image[fmt]["decode_layers"]) &&
	  !catch(i = f( data, opt )) && i )
	break;

  if(!i) // No image could be decoded at all.
    catch
    {
      mapping q = _decode( data );
      if( !q->img )
	return 0;
      i = ({
        Image.Layer( ([
          "image":q->img,
          "alpha":q->alpha
        ]) )
      });
    };

  return i;
}

//! Reads the file @[file] and, if its name shows that it is
//! compressed with gzip (@expr{".gz"@} or @expr{".z"@}) or bzip2
//! (@expr{".bz"@} or @expr{".bz2"@}), attempts to decompress it by
//! calling @tt{gzip@} or @tt{bzip2@} in a @[Process.create_process]
//! call.
//!
//! @returns
//!   The data, or @expr{0@} (zero) if the file couldn't be read or
//!   decompressed.
//!
//! @throws
//!   Throws an error if @tt{gzip@} or @tt{bzip2@} can't be started.
string|zero read_file(string file)
{
  string ext="";
  sscanf(reverse(file),"%s.%*s",ext);
  string dcc;

  switch(lower_case(reverse(ext)))
  {
   case "gz":
   case "z":
     dcc="gzip";
     break;
   case "bz":
   case "bz2":
     dcc = "bzip2";
     break;
  }

  if( dcc )
  {
    object f = Stdio.File();
    object p=f->pipe(Stdio.PROP_IPC);
    object proc =
      Process.create_process(({dcc,"-c","-d",file}),(["stdout":p]));
    destruct( p );
    string data = f->read();
    if( proc->wait() && !sizeof( data||"" ) )
      return 0;
    return data;
  }
  return Stdio.read_file( file );
}

//! Loads in a file, which need not be an image file. If no
//! argument is given the data will be taken from stdin. If
//! a file object is given, it will be read to the end of the
//! file. If a string is given the function will first attempt
//! to load a file with that name using @[read_file]. If that fails,
//! or the file is empty, it tries to download data with the string
//! as URL. Zero will be returned upon failure.
local string|zero load_file( void|object|string file )
{
  string data;
  if (!file) file=Stdio.stdin;
  if (objectp(file))
    catch( data = file->read() );
  else
  {
    if( catch( data = read_file( file ) ) || !data || !sizeof(data) )
      catch( data = Protocols["HTTP"]["get_url_nice"]( file )[ 1 ] );
  }
  return data;
}

//! Loads a file with @[load_file] and decodes it with @[_decode].
//!
//! @returns
//!   The mapping from @[_decode]. Its @expr{"image"@} is zero if the
//!   file couldn't be decoded.
//!
//! @throws
//!   Throws an error if the file couldn't be loaded.
mapping _load(void|object|string file)
{
   string data = load_file( file );
   if( !data )
     error("Image._load: Can't open %O for input.\n",file);
   return _decode( data );
}

//! Helper function to load an image layer from a file.
//! If no filename is given, @[Stdio.stdin] is used.
//! The loaded file is decoded with @[_decode].
//!
//! @returns
//!   The layer. It has no image if the file couldn't be decoded.
//!
//! @throws
//!   Throws an error if the file couldn't be loaded.
//!
//! @seealso
//!   @[load], @[load_layers]
Image.Layer load_layer(void|object|string file)
{
   mapping m=_load(file);
   if (m->alpha)
      return Image.Layer( (["image":m->image,"alpha":m->alpha]) );
   else
      return Image.Layer( (["image":m->image]) );
}

//! Helper function to load all image layers from a file.
//! If no filename is given, @[Stdio.stdin] is used.
//! The loaded file is decoded with @[decode_layers]. Options for the
//! XCF and PSD layer decoders can be given in the @[opts] mapping.
//!
//! @returns
//!   The layers, or @expr{0@} (zero) if the file couldn't be loaded or
//!   decoded.
//!
//! @seealso
//!   @[load], @[load_layer]
array(Image.Layer)|zero load_layers(void|object|string file, mixed|void opts)
{
  return decode_layers( load_file( file ), opts );
}

//! Helper function to load an image from a file.
//! If no filename is given, @[Stdio.stdin] is used.
//! The loaded file is decoded with @[_decode].
//!
//! @returns
//!   The image, or @expr{0@} (zero) if the file couldn't be decoded.
//!
//! @throws
//!   Throws an error if the file couldn't be loaded.
//!
//! @seealso
//!   @[load_layer], @[load_layers], @[decode]
Image.Image|zero load(void|object|string file)
{
   return _load(file)->image;
}

//! @decl Image.Image filled_circle(int d)
//! @decl Image.Image filled_circle(int xd,int yd)
//! @decl Image.Layer filled_circle_layer(int d)
//! @decl Image.Layer filled_circle_layer(int xd,int yd)
//! @decl Image.Layer filled_circle_layer(int d,Image.Color.Color color)
//! @decl Image.Layer filled_circle_layer(int xd,int yd,Image.Color.Color color)
//! @decl Image.Layer filled_circle_layer(int d,int r,int g,int b)
//! @decl Image.Layer filled_circle_layer(int xd,int yd,int r,int g,int b)
//!
//! Generates a filled circle (or ellipse) with the dimensions
//! @[xd] x @[yd], or @[d] x @[d].
//!
//! The image is a white circle on black background. The layer has a
//! transparent background, and the circle is white unless a color is
//! given, as an object or as @[r], @[g] and @[b] (0 to 255).

Image.Image filled_circle(int xd, void|int yd)
{
   int n;
   if (!yd) yd=xd;

   if (xd<10) n=25;
   else if (xd<100) n=35;
   else n=101;

   array x=map(map(map(enumerate(n,2*Math.pi/n),sin),`*,xd/2.0),`+,xd/2.0);
   array y=map(map(map(enumerate(n,2*Math.pi/n),cos),`*,yd/2.0),`+,yd/2.0);

  return
     Image.Image(xd,yd,0,0,0)
     ->setcolor(255,255,255)
     ->polyfill( Array.splice( x,y ) );
}


Image.Layer filled_circle_layer(int xd,int|Image.Color.Color ...args)
{
   Image.Color.Color c;
   int yd=0;
   switch (sizeof(args))
   {
      case 4:
	 c=Image.Color(@args[1..]);
	 yd=args[0];
	 break;
      case 3:
	 c=Image.Color(@args);
	 break;
      case 2:
	 [yd,c]=args;
         break;
      case 1:
	 if (objectp(args[0])) c=args[0];
	 else yd=args[0],c=Image.Color.white;
         break;
      default:
	 c=Image.Color.white;
   }

   return Image.Layer(Image.Image(xd,yd||xd,c),
		      filled_circle(xd,yd));
}
