#pike __REAL_VERSION__


//! @appears Image.PSD
//! Adobe Photoshop image format. Both PSD files and the PSB variant
//! for large documents can be decoded. There is no encoder.
//!
//! Photoshop normally saves a merged image in the file, i.e. what all
//! of the layers look like together. @[decode] and @[_decode] use it if
//! they can. Use @[decode_layers] to get the layers.
//!
//! All images are converted to 8 bits per channel. ICC profiles are
//! ignored, so CMYK images in particular can differ from how Photoshop
//! shows them.

inherit Image._PSD;

//! A layer in the result of @[__decode].
class Layer
{

  string mode;
  //! The blend mode, as four characters. See @[translate_mode].

  string name;
  //! The name of the layer. If the file only has the old kind of name,
  //! it's a string of bytes in the character set of the system that the
  //! file was written on.

  int(0..255) opacity;
  //! 0 is transparent and 255 is opaque.

  Image.Image|zero image;
  //! The colors, or zero if the layer has no pixels. Groups and
  //! adjustment layers don't have any.

  Image.Image|zero alpha;
  //! The transparency combined with the layer mask, or zero if all
  //! pixels are opaque. @[opacity] isn't included.

  int flags;
  //! A bit field with these values, and others that are undocumented.
  //! @int
  //!   @value 1
  //!     The transparency is protected.
  //!   @value 2
  //!     The layer is hidden.
  //!   @value 16
  //!     The pixels don't matter for how the image looks.
  //! @endint

  int xoffset;
  int yoffset;
  //! The position of the layer in the image. It can be negative.

  int width;
  int height;
  //! The size of the layer. It can be larger than the image.

  int mask_flags;
  //! A bit field with these values, and others that aren't used here.
  //! @int
  //!   @value 1
  //!     The position of the mask in the file is relative to the layer.
  //!     @[mask_xoffset] and @[mask_yoffset] have been adjusted for it.
  //!   @value 2
  //!     The mask is disabled, and isn't included in @[alpha].
  //!   @value 4
  //!     The mask is inverted. It has been inverted back in @[alpha].
  //! @endint

  int mask_xoffset;
  int mask_yoffset;
  //! The position of the layer mask in the image.

  int mask_width;
  int mask_height;
  //! The size of the layer mask.

  int mask_default_color;
  //! The value of the mask outside of its area, 0 or 255.

  int section;
  //! The type of group.
  //! @int
  //!   @value 0
  //!     An ordinary layer.
  //!   @value 1
  //!     An open group. The layers in the group come after it.
  //!   @value 2
  //!     A closed group.
  //!   @value 3
  //!     The end of a group.
  //! @endint
}

// Inflates ZIP compressed data (types 2 and 3). The C code handles the
// rest.
protected string(8bit) inflate(int compression, string(8bit) data)
{
  if( !(<2, 3>)[compression] )
    return data;
#if constant(Gz.inflate)
  return Gz.inflate()->inflate(data);
#else
  error("ZIP compression requires the Gz module.\n");
#endif
}

protected string(8bit) inflate_channel(string(8bit) data)
{
  if( sizeof(data) > 2 && !data[0] && (<2, 3>)[data[1]] )
    return data[..1] + inflate(data[1], data[2..]);
  return data;
}

// Returns the Unicode name if there is one, and otherwise the old one.
protected string layer_name(mapping layer)
{
  string(8bit) raw = layer->unicode_name || "";
  if( sscanf( raw, "%4c%s", int len, raw ) == 2 && len > 0 &&
      sizeof( raw ) >= len*2 )
  {
    string name = unicode_to_string( raw[..len*2-1] );
    while( has_suffix( name, "\0" ) )
      name = name[..<1];
    return name;
  }
  return layer->name;
}

//! Decode one layer.
//!
//! @param layer
//!   One of the layers in the result of @[___decode].
//!
//! @param i
//!   The whole result of @[___decode].
//!
//! @seealso
//!   @[__decode]
Layer decode_layer(mapping(string:mixed) layer, mapping(string:mixed) i)
{
  Layer l = Layer();
  l->opacity = layer->opacity;
  l->width = layer->right-layer->left;
  l->height = layer->bottom-layer->top;
  l->xoffset = layer->left;
  l->yoffset = layer->top;
  l->mode = layer->mode;
  l->flags = layer->flags;
  l->name = layer_name( layer );
  l->mask_flags = layer->mask_flags;
  l->mask_default_color = layer->mask_default_color;
  l->section = layer->section;

  l->mask_width = layer->mask_right-layer->mask_left;
  l->mask_height = layer->mask_bottom-layer->mask_top;
  l->mask_xoffset = layer->mask_left;
  l->mask_yoffset = layer->mask_top;

  if(l->mask_flags & 1) // pos relative to layer
  {
    l->mask_xoffset += l->xoffset;
    l->mask_yoffset += l->yoffset;
  }

  // Groups, adjustment layers etc have no pixels.
  if( l->width <= 0 || l->height <= 0 )
    return l;

  int depth = i->depth || 8;
  int version = i->version || 1;
  int planes = ([ RGB:3, Lab:3, CMYK:4 ])[i->mode] || 1;
  if( i->mode == Multichannel && has_value( layer->channels->id, 2 ) )
    planes = 3;

  // The planes are put together in one string, as for the merged
  // image, which has the same limits.
  if( l->width > 300000 || l->height > 300000 ||
      l->width * l->height * planes > 0x7fffffff )
    error( "Too large layer in PSD file.\n" );

  array(string(8bit)) colors = allocate( planes );

  foreach(layer->channels, mapping c)
  {
    switch( c->id )
    {
     case 0..:
       if( c->id < planes )
         colors[c->id] = ___decode_plane( l->width, l->height,
                                          inflate_channel( c->data ),
                                          depth, version, 1 );
       break;
     case -1: /* alpha */
     {
       Image.Image tmp = ___decode_image_channel( l->width, l->height,
                                                  inflate_channel( c->data ),
                                                  depth, version );
       if(!l->alpha)
         l->alpha = tmp;
       else
         l->alpha *= tmp;
       break;
     }
     case -2: /* user mask, combined with the vector mask if there is one */
       if(!(l->mask_flags & 2)) /* layer mask disabled */
       {
         array pad_color = ({ l->mask_default_color }) * 3;
         Image.Image tmp;
         if( l->mask_width > 0 && l->mask_height > 0 )
         {
           int x0 = l->xoffset - l->mask_xoffset;
           int y0 = l->yoffset - l->mask_yoffset;
           tmp = ___decode_image_channel( l->mask_width, l->mask_height,
                                          inflate_channel( c->data ),
                                          depth, version );
           tmp = tmp->copy(x0, y0,
                           x0 + l->width - 1,
                           y0 + l->height - 1,
                           @pad_color);
         }
         else
           tmp = Image.Image( l->width, l->height, @pad_color );

         if(l->mask_flags & 4) /* invert mask */
           tmp = tmp->invert();

         if(!l->alpha)
           l->alpha = tmp;
         else
           l->alpha *= tmp;
       }
       break;
     /* -3 is the user mask without the vector mask. */
    }
  }

  foreach( colors; int n; string|zero plane )
    if( !plane )
      colors[n] = "\0" * (l->width * l->height);

  l->image = ___planes_to_image( l->width, l->height, i->mode, colors*"",
                                 i->color_data );
  return l;
}

//! @decl mapping(string:mixed) __decode(@
//!            string(8bit)|mapping(string:mixed) data)
//!
//! Decode the layers of a PSD image, and get all other information
//! about it.
//!
//! @param data
//!   The contents of the file, or the result of @[___decode].
//!
//! @returns
//! @mapping
//!   @member int(1..2) "version"
//!     1 for PSD files, 2 for PSB files.
//!   @member int(1..56) "channels"
//!     The number of channels in the image, including any alpha channels.
//!   @member int(0..1) "transparency"
//!     1 if the first channel after the colors is the alpha channel of
//!     the merged image. Otherwise it's a saved selection or a spot
//!     color.
//!   @member int(1..300000) "height"
//!   @member int(1..300000) "width"
//!     The image dimensions. At most 30000 in PSD files.
//!   @member int(0..3) "compression"
//!     Compression of the merged image.
//!     @int
//!       @value 0
//!         None
//!       @value 1
//!         RLE
//!       @value 2
//!         ZIP
//!       @value 3
//!         ZIP with prediction
//!     @endint
//!   @member int(1..1)|int(8..8)|int(16..16)|int(32..32) "depth"
//!     The number of bits per channel.
//!   @member int(0..4)|int(7..9) "mode"
//!     The color mode of the file.
//!     @int
//!       @value 0
//!         Bitmap
//!       @value 1
//!         Greyscale
//!       @value 2
//!         Indexed
//!       @value 3
//!         RGB
//!       @value 4
//!         CMYK
//!       @value 7
//!         Multichannel
//!       @value 8
//!         Duotone
//!       @value 9
//!         Lab
//!     @endint
//!   @member string "color_data"
//!     The palette for indexed images: 256 red, 256 green and 256 blue
//!     values. Information about the inks for duotone images. Normally
//!     empty for other images.
//!   @member string "image_data"
//!     Raw data of the merged image. Use @[decode_background] to decode it.
//!   @member mapping(string|int:mixed) "resources"
//!     Additional image data. See the mapping below.
//!   @member array(Layer) "layers"
//!     The layers of the image, with the topmost layer first.
//! @endmapping
//!
//! The resources mapping has these members, if they are in the file.
//! Most other resources are included as raw data, with their ID number
//! as an integer index.
//! @mapping
//!   @member string "caption"
//!     Image caption.
//!   @member string "url"
//!     Image associated URL.
//!   @member int "active_layer"
//!     The layer that was selected. It's counted from the bottom, so 0 is
//!     the last one in @expr{"layers"@}.
//!   @member array(mapping(string:int)) "guides"
//!     An array with all guides stored in the image file.
//!     @mapping
//!       @member int "pos"
//!         The position of the guide in pixels, from the left or the top.
//!       @member int(0..1) "vertical"
//!         1 if the guide is vertical, 0 if it is horizontal.
//!     @endmapping
//!   @member mapping(string:int) "resinfo"
//!     The resolution for printing.
//!     @mapping
//!       @member int "hres"
//!       @member int "vres"
//!         The horizontal and vertical resolution in pixels per inch,
//!         multiplied by 65536.
//!       @member int "hres_unit"
//!       @member int "vres_unit"
//!         The unit that Photoshop shows the resolution in. 1 is pixels
//!         per inch and 2 is pixels per cm.
//!       @member int "width_unit"
//!       @member int "height_unit"
//!         The unit that Photoshop shows the size in. 1 is inches, 2 is
//!         cm, 3 is points, 4 is picas and 5 is columns.
//!     @endmapping
//! @endmapping
//!
//! @throws
//!   An error is thrown if the data is invalid or can't be decoded.
//!
//! @seealso
//!   @[decode_layers], @[decode_background]
mapping(string:mixed) __decode( mapping(string:mixed)|string what,
                                mapping|void options )
{
  if( mappingp( what ) )
    return decode_all_layers( what );
  return decode_all_layers( ___decode( what ), 1 );
}

// Replaces the raw layers with Layer objects, in a copy of the mapping.
// The raw data is freed along the way if the caller has no use for it.
protected mapping(string:mixed) decode_all_layers( mapping(string:mixed) data,
                                                   int(0..1)|void destructive )
{
  array(Layer) layers = ({});
  foreach( data->layers || ({}), mapping(string:mixed)|Layer l )
  {
    if( !mappingp( l ) )
    {
      layers += ({ l });
      continue;
    }
    layers += ({ decode_layer( l, data ) });
    if( destructive )
      l->channels = l->extra_data = 0;
  }
  return data + ([ "layers":layers ]);
}

//! Decodes the merged image, i.e. the image that the program that wrote
//! the file made of the layers. It may be blank if the file was saved
//! without the option "Maximize Compatibility" in Photoshop.
//!
//! @param data
//!   The result of @[__decode] or @[___decode].
//!
//! @returns
//!   @array
//!     @elem Image.Image|zero 0
//!       The image, or zero if @[data] has no merged image.
//!     @elem Image.Image|zero 1
//!       The alpha channel, or zero if there is none.
//!   @endarray
array(Image.Image|zero) decode_background( mapping(string:mixed) data )
{
  if( !data->image_data )
    return ({ 0, 0 });

  int depth = data->depth || 8;
  int version = data->version || 1;
  string(8bit) image_data = inflate( data->compression, data->image_data );
  Image.Image img, alpha;

  img = ___decode_image_data(data->width,       data->height,
                             data->channels,    data->mode,
                             data->compression, image_data,
                             data->color_data,  depth, version);
  if( data->transparency )
    alpha = ___decode_image_alpha(data->width,       data->height,
                                  data->channels,    data->mode,
                                  data->compression, image_data,
                                  depth, version);
  if( alpha )
    ___remove_matte( img, alpha );
  return ({ img, alpha });
}

// Returns the merged image and its alpha, or zero if there is no usable
// merged image.
protected array(Image.Image)|zero decode_merged( mapping data )
{
  if( !sizeof( data->image_data || "" ) )
    return 0;

  // Version info. The fifth byte tells if the merged image is real.
  // It's blank if the file was saved without "maximize compatibility".
  mixed info = data->resources[1057];
  if( stringp( info ) && sizeof( info ) > 4 && !info[4] &&
      sizeof( data->layers || ({}) ) )
    return 0;

  array res;
  mixed err = catch( res = decode_background( data ) );
  if( err && !sizeof( data->layers || ({}) ) )
    throw( err );
  return res;
}

// Returns the image and the alpha.
protected array(Image.Image) low_decode( string|mapping what, mapping opts )
{
  // The layers aren't decoded unless they are needed.
  mapping data = mappingp( what )? what : ___decode( what );
  int(0..1) destructive = !mappingp( what );
  what = "";

  if( !sizeof( opts ) )
    if( array res = decode_merged( data ) )
      return res;

  array(Image.Layer) layers =
    decode_layers( decode_all_layers( data, destructive ), opts );
  if( sizeof( layers ) )
  {
    Image.Layer res = Image.lay( layers, 0, 0, data->width, data->height );
    if( res->image() )
      return ({ res->image(), res->alpha() });
  }

  // Nothing is visible.
  return ({ Image.Image( data->width, data->height, 0, 0, 0 ),
            Image.Image( data->width, data->height, 0, 0, 0 ) });
}

//! Convert the name of a blend mode in Photoshop to the one that
//! @[Image.lay] uses.
//!
//! @param mode
//!   @string
//!     @value "norm"
//!       Normal
//!     @value "dark"
//!       Darken
//!     @value "lite"
//!       Lighten
//!     @value "mul "
//!       Multiply
//!     @value "scrn"
//!       Screen
//!     @value "diss"
//!       Dissolve
//!     @value "over"
//!       Overlay
//!     @value "hLit"
//!       Hard light
//!     @value "diff"
//!       Difference
//!     @value "hue "
//!       Hue
//!     @value "add "
//!     @value "sub "
//!     @value "div "
//!       Add, subtract and divide. Photoshop uses other names for these.
//!     @value "sat "
//!       Saturation. Not quite the same as in Photoshop.
//!     @value "colr"
//!       Color. Not quite the same as in Photoshop.
//!     @value "lum "
//!       Luminosity. Not quite the same as in Photoshop.
//!     @value "sLit"
//!       Soft light. Hard light is used instead. @[decode_layers] also
//!       reduces the opacity to a third.
//!     @value "idiv"
//!       Color burn. Multiply is used instead.
//!     @value "smud"
//!       Exclusion. Difference is used instead.
//!   @endstring
//!
//! @returns
//!   Returns zero for other modes, and writes a warning to stderr.
string|zero translate_mode( string mode )
{
  switch( mode )
  {
   case "norm":      return "normal";
   case "mul ":      return "multiply";
   case "add ":      return "add";
   case "diff":      return "difference";
   case "sub ":      return "subtract";
   case "diss":      return "dissolve";
   case "scrn":      return "screen";
   case "over":      return "overlay";
   case "dark":      return "min";
   case "lite":      return "max";
   case "hue ":      return "hue";
   case "div ":      return "idivide";
   case "hLit":      return "hardlight";

   case "colr":      return "color"; // Not 100% like photoshop.
   case "lum ":      return "value"; // Not 100% like photoshop.
   case "sat ":      return "saturation";// Not 100% like photoshop.

      // Colorburn, not really multiply, but the best aproximation soo far.
    case "idiv":
     return "multiply";

     // Exclusion. Not really difference, but very close.
    case "smud":
     return "difference";

     // Soft light. Not really supported yet. For now, use hardlight with lower
     // opacity. Gives a rather good aproximation.
    case "sLit":
     return "hardlight";

   default:
     werror("WARNING: PSD: Unsupported mode: "+mode+". Skipping layer\n");
     return 0;
  }
}

//! @decl array(Image.Layer) decode_layers(@
//!            string(8bit)|mapping(string:mixed) data, @
//!            mapping(string:mixed)|void options)
//!
//! Decodes a PSD image to an array of @[Image.Layer] objects, with the
//! bottom layer first, as @[Image.lay] wants them.
//!
//! Only layers with pixels are returned, so there are no layers for
//! groups and adjustment layers. A layer in a hidden group is hidden.
//! Layers with a blend mode that isn't supported are skipped, see
//! @[translate_mode]. If the file has no layers, the merged image is
//! returned as a layer.
//!
//! @param data
//!   The contents of the file, or the result of @[__decode] or
//!   @[___decode].
//!
//! @param options
//!   @mapping
//!     @member bool "draw_all_layers"
//!       Include the hidden layers.
//!     @member bool "crop_to_bounds"
//!       Make all layers the same size as the image. Parts outside of the
//!       image are removed, and layers that don't cover it get
//!       transparent areas.
//!     @member Image.Color|array(int) "background"
//!       Add a solid layer with this color at the bottom. Arrays should
//!       have the format @expr{({ r, g, b })@}. Not used if the file has no
//!       layers.
//!   @endmapping
//!
//! @returns
//!   The layers have these extra values, that can be read with
//!   @[Image.Layer()->get_misc_value]:
//!   @string
//!     @value "name"
//!       The name of the layer. The background color and the merged image
//!       are named @expr{"Background"@}.
//!     @value "visible"
//!       1 if the layer is visible and 0 if it's hidden.
//!     @value "image_guides"
//!       An array with the guides, see @expr{"guides"@} in @[__decode], or
//!       zero if there are none.
//!     @value "size"
//!       The size of the whole image, as @expr{({ width, height })@}.
//!   @endstring
//!
//! @note
//!   Effects, adjustment layers, clipping, and the opacity, mask and
//!   blend mode of groups aren't supported.
//!
//! @seealso
//!   @[Image.lay], @[_decode]
array(Image.Layer) decode_layers( string|mapping(string:mixed) what,
                                  mapping(string:mixed)|void opts )
{
  if(!opts) opts = ([]);

  what = __decode( what );

  mapping lopts = ([ "tiled":1, ]);

  if( opts->background )
  {
    lopts->image = Image.Image( 32, 32, opts->background );
    lopts->alpha = Image.Image( 32, 32, Image.Color.white );
    lopts->alpha_value = 1.0;
  }

  object img, alpha;
  if( !what->layers || !sizeof(what->layers))
  {
    [ img, alpha ] = decode_background( what );
    if( img )
    {
      lopts->image = img;
      if( alpha )
        lopts->alpha = alpha;
      else
        lopts->alpha = 0;
      lopts->alpha_value = 1.0;
    }
  }
  array layers;
  Image.Layer lay;
  if( lopts->image )
  {
    layers = ({ (lay=Image.Layer( lopts )) });
    lay->set_misc_value( "visible", 1 );
    lay->set_misc_value( "name",    "Background" );
    lay->set_misc_value( "image_guides", what->resources->guides );
  }
  else
    layers = ({});

  // The first layer is the topmost. A group is above its layers.
  array(int) hidden_groups = ({ 0 });
  multiset(object) hidden = (<>);
  foreach(what->layers, object l)
  {
    int is_hidden = hidden_groups[-1] || (l->flags & LAYER_FLAG_INVISIBLE);
    if( is_hidden )
      hidden[l] = 1;
    if( (<1, 2>)[l->section] )
      hidden_groups += ({ is_hidden });
    else if( l->section == 3 && sizeof( hidden_groups ) > 1 )
      hidden_groups = hidden_groups[..<1];
  }

  foreach(reverse(what->layers), object l)
  {
    if( !l->image || l->section )
      continue;
    if( !hidden[l] || opts->draw_all_layers )
    {
      if( string m = translate_mode( l->mode ) )
      {
        lay = Image.Layer( l->image, l->alpha, m );

        lay->set_misc_value( "visible", !hidden[l] );
        lay->set_misc_value( "name",      l->name );
        lay->set_misc_value( "image_guides", what->resources->guides );

        int opacity = l->opacity;
        if( l->mode == "sLit" )
          opacity /= 3;

        if( opacity != 255 )
        {
          float lo = opacity / 255.0;
          if( lay->alpha() )
            lay->set_image( lay->image(), lay->alpha()*lo );
          else
            lay->set_image( lay->image(), Image.Image( lay->xsize(),
                                                       lay->ysize(),
                                                       (int)(255*lo),
                                                       (int)(255*lo),
                                                       (int)(255*lo)));
        }

        if (opts->crop_to_bounds && lay->image()) {
          //  Crop/expand this layer so it matches the image bounds.
          //  This will lose data which extends beyond the image bounds
          //  but keeps the image dimensions consistent.
          int x0 = -l->xoffset, y0 = -l->yoffset;
          int x1 = x0 + what->width - 1, y1 = y0 + what->height - 1;
          Image.Image new_img =
            lay->image()->copy(x0, y0, x1, y1);
          Image.Image new_alpha = lay->alpha();
          if( !new_alpha && ( x0 < 0 || y0 < 0 ||
                              x1 >= l->width || y1 >= l->height ) )
            new_alpha = Image.Image(l->width, l->height, 255, 255, 255);
          if( new_alpha )
            new_alpha = new_alpha->copy(x0, y0, x1, y1, 0, 0, 0);
          lay->set_image(new_img, new_alpha);
        } else
          lay->set_offset( l->xoffset, l->yoffset );

        layers += ({ lay });
      }
    }
  }
  layers->set_misc_value( "size", ({ what->width, what->height }) );
  return layers;
}

//! @decl mapping(string:string|Image.Image) _decode(@
//!            string(8bit)|mapping(string:mixed) data, @
//!            mapping(string:mixed)|void options)
//!
//! Decodes a PSD image to a single image with an alpha channel.
//!
//! The merged image is used if there is one, and no options are given.
//! It includes everything that Photoshop can do. Otherwise the image is
//! made of the visible layers, which doesn't always look the same, see
//! @[decode_layers].
//!
//! @param data
//!   The contents of the file, or the result of @[__decode] or
//!   @[___decode].
//!
//! @param options
//!   The same options as for @[decode_layers]. If the mapping isn't
//!   empty, the layers are used instead of the merged image, whatever
//!   the options are.
//!
//! @returns
//!   @mapping
//!     @member string "type"
//!       The MIME type, @expr{"application/x-photoshop"@}.
//!     @member Image.Image "image"
//!       The image.
//!     @member Image.Image|zero "alpha"
//!       The alpha channel, or zero if there is none.
//!   @endmapping
//!
//! @throws
//!   An error is thrown if the data is invalid or can't be decoded.
//!
//! @seealso
//!   @[decode], @[decode_layers], @[__decode]
mapping(string:string|Image.Image|zero)
  _decode( string|mapping(string:mixed) what, mapping(string:mixed)|void opts )
{
  [Image.Image img, Image.Image alpha] = low_decode( what, opts || ([]) );

  return
  ([
    "image":img,
    "alpha":alpha,
    "type":"application/x-photoshop",
  ]);
}

//! @decl Image.Image decode(string(8bit)|mapping(string:mixed) data, @
//!                          mapping(string:mixed)|void options)
//!
//! Decodes a PSD image to a single image. This is the image from
//! @[_decode], which takes the same arguments.
//!
//! @seealso
//!   @[_decode], @[decode_layers]
Image.Image decode( string|mapping(string:mixed) what,
                    mapping(string:mixed)|void opts )
{
  return low_decode( what, opts || ([]) )[0];
}

//! @decl mapping(string:string|int) decode_header(string(8bit) data)
//!
//! Decodes the header of a PSD image. Only the first 26 bytes of the
//! file are needed.
//!
//! @returns
//!   @mapping
//!     @member string "type"
//!       The MIME type, @expr{"application/x-photoshop"@}.
//!     @member int "xsize"
//!     @member int "ysize"
//!       The size of the image.
//!     @member int "version"
//!     @member int "channels"
//!     @member int "depth"
//!     @member int "mode"
//!       The same as in @[__decode].
//!   @endmapping
//!
//! @throws
//!   An error is thrown if the data isn't a PSD image.
mapping(string:string|int) decode_header( string data )
{
  int version, channels, ysize, xsize, depth, mode;
  if( sscanf( data, "8BPS%2c%*6s%2c%4c%4c%2c%2c",
              version, channels, ysize, xsize, depth, mode ) != 7 ||
      !(<1, 2>)[version] )
    error( "This is not a Photoshop PSD file.\n" );
  return ([ "type":"application/x-photoshop",
            "xsize":xsize,
            "ysize":ysize,
            "version":version,
            "channels":channels,
            "depth":depth,
            "mode":mode ]);
}
