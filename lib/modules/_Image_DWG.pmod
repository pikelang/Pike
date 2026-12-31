#pike __REAL_VERSION__

//! @appears Image.DWG
//! Decodes the preview images in AutoCAD DWG files. The drawing itself
//! can't be decoded, so the result is a small image, often about 200
//! pixels wide.
//!
//! Files from AutoCAD R13 and later can have previews. They are normally
//! BMP images, and PNG images from AutoCAD 2013. Previews in the vector
//! format WMF can be extracted, but not decoded.

// The mark before the previews.
protected constant sentinel =
  "\x1F\x25\x6D\x07\xD4\x36\x28\x28\x9D\x57\xCA\x3F\x9D\x44\x10\x2B";

// The BMP previews are stored without the first 14 bytes of the file.
protected string(8bit) add_bmp_header(string(8bit) dib)
{
  int header_size, colors, bpp, compression, palette;
  if (sscanf(dib, "%-4c%*10s%-2c%-4c%*12s%-4c",
             header_size, bpp, compression, colors) == 6) {
    if (header_size == 12) {
      // The old OS/2 header, with three bytes per color.
      sscanf(dib, "%*10s%-2c", bpp);
      palette = bpp <= 8 && 3 << bpp;
    }
    else {
      palette = 4 * (colors || (bpp <= 8 && 1 << bpp));
      if (header_size == 40 && compression == 3) // Bit masks
        palette += 12;
    }
  }
  int offset = 14 + header_size + palette;
  if (offset > sizeof(dib) + 14)
    offset = 0; // Broken, but the decoder might make something of it.
  return sprintf("BM%-4c\0\0\0\0%-4c%s", sizeof(dib) + 14, offset, dib);
}

//! @decl mapping(string:int|array(string(8bit))) __decode(string(8bit) data)
//!
//! Extracts the previews from a DWG file, without decoding them.
//!
//! @returns
//!   The arrays are empty if there are no previews of that type.
//!   @mapping
//!     @member int "version"
//!       The version of the file format.
//!       @int
//!         @value 12
//!           AutoCAD R13
//!         @value 14
//!           AutoCAD R14
//!         @value 15
//!           AutoCAD 2000
//!         @value 18
//!           AutoCAD 2004
//!         @value 21
//!           AutoCAD 2007
//!         @value 24
//!           AutoCAD 2010
//!         @value 27
//!           AutoCAD 2013
//!         @value 32
//!           AutoCAD 2018
//!       @endint
//!     @member array(string(8bit)) "bmp"
//!       BMP files, that can be decoded with @[Image.BMP.decode].
//!     @member array(string(8bit)) "png"
//!       PNG files, that can be decoded with @[Image.PNG.decode].
//!     @member array(string(8bit)) "wmf"
//!       WMF data.
//!   @endmapping
//!
//! @throws
//!   An error is thrown if the data isn't a DWG file, if it's from before
//!   AutoCAD R13, or if the list of previews is damaged.
//!
//! @seealso
//!   @[_decode]
mapping(string:int|array(string(8bit))) __decode(string(8bit) data)
{
  int version, pos;
  if (sscanf(data, "AC10%2d%*7s%-4c", version, pos) != 3)
    error("This is not a DWG file.\n");
  if (version < 12)
    error("DWG files from before AutoCAD R13 have no previews. "
          "(File version %d)\n", version);

  array(string(8bit)) bmp = ({}), png = ({}), wmf = ({});
  mapping(string:int|array(string(8bit))) res() {
    return ([ "version":version, "bmp":bmp, "png":png, "wmf":wmf ]);
  };

  if (!pos)
    return res();

  // The sentinel, the total size, the number of entries, and the entries.
  if (data[pos..pos+15] != sentinel)
    error("Error while decoding DWG preview. (Corrupt sentinel)\n");
  pos += 20;
  if (pos >= sizeof(data) || pos + 1 + data[pos]*9 > sizeof(data))
    error("Error while decoding DWG preview. (Truncated list)\n");

  // The previews are parts of the file, so unless they overlap they
  // can't together be larger than it.
  int copied;

  foreach (data[pos+1..pos+data[pos]*9]/9, string(8bit) entry) {
    sscanf(entry, "%c%-4c%-4c", int code, int start, int size);
    // Type 1 is information about the file, and not a preview.
    if (!(< 2, 3, 6 >)[code] || !size)
      continue;

    string(8bit) preview = "";
    if (start < sizeof(data)) {
      copied += min(size, sizeof(data) - start);
      if (copied > sizeof(data))
        error("Error while decoding DWG preview. (Overlapping previews)\n");
      preview = data[start..start+size-1];
    }

    switch (code) {
    case 2:
      bmp += ({ add_bmp_header(preview) });
      break;
    case 3:
      wmf += ({ preview });
      break;
    case 6:
      png += ({ preview });
      break;
    }
  }

  return res();
}

protected Image.Image get_first_image(mapping data)
{
  if (!sizeof(data->bmp) && !sizeof(data->png))
    error("The DWG file has no bitmap previews.\n");
  foreach (data->bmp, string(8bit) bmp)
    catch {
      return Image.BMP.decode(bmp);
    };
#if constant(Image.PNG.decode)
  foreach (data->png, string(8bit) png)
    catch {
      return Image.PNG.decode(png);
    };
#endif
  error("Failed to decode any of the previews in the DWG file.\n");
}

//! @decl mapping(string:mixed) _decode(string(8bit) data)
//!
//! Decodes the preview in a DWG file.
//!
//! @returns
//!   The mapping from @[__decode], with these members added:
//!   @mapping
//!     @member string "type"
//!       The MIME type, @expr{"image/vnd.dwg"@}.
//!     @member Image.Image "image"
//!       The first BMP or PNG preview that could be decoded. BMP is
//!       tried first.
//!   @endmapping
//!
//! @throws
//!   An error is thrown in the same cases as in @[__decode], and if there
//!   is no BMP or PNG preview that can be decoded.
//!
//! @seealso
//!   @[decode], @[__decode]
mapping(string:mixed) _decode(string(8bit) data)
{
  mapping(string:mixed) res = __decode(data);
  res->type = "image/vnd.dwg";
  res->image = get_first_image(res);
  return res;
}

//! @decl Image.Image decode(string(8bit) data)
//!
//! Decodes the preview in a DWG file. This is the image from @[_decode].
//!
//! @throws
//!   An error is thrown in the same cases as in @[_decode].
//!
//! @seealso
//!   @[_decode]
Image.Image decode(string(8bit) data)
{
  return get_first_image(__decode(data));
}
