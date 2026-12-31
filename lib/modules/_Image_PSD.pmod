#pike __REAL_VERSION__


//! @appears Image.PSD
//! PhotoShop Document image format. Both PSD files and the PSB variant
//! for large documents can be decoded.

inherit Image._PSD;

//!
class Layer
{

  string mode, name;
  //!

  int opacity;
  //!

  object image;
  //!

  object alpha;
  //!

  int flags;
  //!

  int xoffset, yoffset;
  //!

  int width, height;
  //!

  int mask_flags;
  //!

  int mask_xoffset, mask_yoffset;
  //!

  int mask_width, mask_height;
  //!

  int mask_default_color;
  //!

  int section;
  //! @int
  //!   @value 0
  //!     An ordinary layer.
  //!   @value 1
  //!     An open group. The layers in the group are below it.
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

Layer decode_layer(mapping layer, mapping i)
{
//   int stt = gethrtime();
  Layer l = Layer();
  l->opacity = layer->opacity;
  l->width = layer->right-layer->left;
  l->height = layer->bottom-layer->top;
  l->xoffset = layer->left;
  l->yoffset = layer->top;
  l->mode = layer->mode;
  l->flags = layer->flags;
  l->name = layer->name;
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
  {
    foreach( layer->channels, mapping c )
      c->data = 0;
    return l;
  }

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
    c->data = 0;
  }

  foreach( colors; int n; string|zero plane )
    if( !plane )
      colors[n] = "\0" * (l->width * l->height);

  l->image = ___planes_to_image( l->width, l->height, i->mode, colors*"",
                                 i->color_data );
  return l;
}

//! @decl mapping __decode(string|mapping data)
//!
//! Decodes a PSD image to a mapping, defined as follows.
//!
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
//!     Raw color data.
//!   @member string "image_data"
//!     Raw data of the merged image.
//!   @member  mapping(string|int:mixed) "resources"
//!     Additional image data. See mappping below.
//!   @member array(Layer) "layers"
//!     An array with the layers of the image. See mapping below.
//! @endmapping
//!
//! The resources mapping. Unknown resources will be identified
//! by their ID number (as an int).
//! @mapping
//!   @member string "caption"
//!     Image caption.
//!   @member string "url"
//!     Image associated URL.
//!   @member int "active_layer"
//!     Which layer is active.
//!   @member array(mapping(string:int)) "guides"
//!     An array with all guides stored in the image file.
//!     @mapping
//!       @member int "pos"
//!         The position of the guide.
//!       @member int(0..1) "vertical"
//!         1 if the guide is vertical, 0 if it is horizontal.
//!     @endmapping
//!   @member mapping(string:int) "resinfo"
//!     Resolution information
//!     @mapping
//!       @member int "hres"
//!       @member int "hres_unit"
//!       @member int "width_unit"
//!       @member int "vres"
//!       @member int "vres_unit"
//!       @member int "height_unit"
//!         FIXME: Document these.
//!     @endmapping
//! @endmapping
//!
//! The layer members:
//! @mapping
//!   @member int "top"
//!   @member int "left"
//!   @member int "right"
//!   @member int "bottom"
//!     The rectangle containing the contents of the layer.
//!   @member int "mask_top"
//!   @member int "mask_left"
//!   @member int "mask_right"
//!   @member int "mask_bottom"
//!   @member int "mask_flags"
//!     FIXME: Document these
//!   @member int(0..255) "opacity"
//!     0=transparent, 255=opaque.
//!   @member int "clipping"
//!     0=base, 1=non-base.
//!   @member int "flags"
//!     bit 0=transparency protected
//!     bit 1=hidden
//!   @member string "mode"
//!     Blend mode.
//!     @string
//!       @value "norm"
//!         Normal
//!       @value "dark"
//!         Darken
//!       @value "lite"
//!         Lighten
//!       @value "hue "
//!         Hue
//!       @value "sat "
//!         Saturation
//!       @value "colr"
//!         Color
//!       @value "lum "
//!         Luminosity
//!       @value "mul "
//!         Multiply
//!       @value "scrn"
//!         Screen
//!       @value "diss"
//!         Dissolve
//!       @value "over"
//!         Overlay
//!       @value "hLit"
//!         Hard light
//!       @value "sLit"
//!         Soft light
//!       @value "diff"
//!         Difference
//!     @endstring
//!   @member string "extra_data"
//!     Raw extra data.
//!   @member string "name"
//!     The name of the layer
//!   @member int(0..3) "section"
//!     Group type, see @[Layer.section].
//!   @member array(mapping(string:int|string)) "channels"
//!     The channels of the layer. Each array element is a
//!     mapping as follows
//!     @mapping
//!       @member int "id"
//!         The ID of the channel
//!         @int
//!           @value -3
//!             User supplied layer mask, if there is a vector mask too
//!           @value -2
//!             User supplied layer mask, combined with the vector mask
//!           @value -1
//!             Transparency mask
//!           @value 0
//!             Red, or the first color in other color modes
//!           @value 1
//!             Green
//!           @value 2
//!             Blue
//!         @endint
//!       @member string "data"
//!         The image data
//!     @endmapping
//! @endmapping
mapping __decode( mapping|string what, mapping|void options )
{
  mapping data = ([]);
  if(mappingp(what))
    data = what;
  else
    data = ___decode( what );
  what = "";
  array rl = ({});
  foreach( data->layers, mapping l )
    rl += ({ decode_layer( l, data ) });

  data->layers = rl;
  return data;
}

//! Decodes the merged image, ie the image that the program that wrote
//! the file made of the layers.
//!
//! @returns
//!   @array
//!     @elem Image.Image 0
//!       The image.
//!     @elem Image.Image|zero 1
//!       The alpha channel, or zero if there is none.
//!   @endarray
array(object) decode_background( mapping data )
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
  int decoded = mappingp( what );
  what = "";

  if( !sizeof( opts ) )
    if( array res = decode_merged( data ) )
      return res;

  if( !decoded )
    data = __decode( data );

  array(Image.Layer) layers = decode_layers( data, opts );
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

//! Convert a photoshop mode name to pike @[Image.lay] mode names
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

//! @decl array(Image.Layer) decode_layers( string data, mapping|void options )
//!
//! Decodes a PSD image to an array of Image.Layer objects
//!
//! Only layers with pixels are returned, so there are no layers for
//! groups and adjustment layers. A layer in a hidden group is hidden.
//! If the file has no layers, the merged image is returned as a layer.
//!
//! @note
//!   Effects, adjustment layers, clipping, and the opacity, mask and
//!   blend mode of groups aren't supported.
//!
//! The layer object have the following extra variables (to be queried
//! using @[Image.Layer()->get_misc_value]):
//!
//! @string
//!   @value "image_guides"
//!     Returns array containing guide definitions.
//!   @value "name"
//!     Returns string containing the name of the layer.
//!   @value "visible"
//!     Is 1 of the layer is visible and 0 if it is hidden.
//! @endstring
//!
//! Accepts these options:
//! @mapping
//! @member bool "draw_all_layers"
//!   If included, all layers will be decoded, even the non-visible ones.
//! @member bool "crop_to_bounds"
//!   Remove areas that are outside the image boundaries in all layers
//! @member Image.Color "background"
//!   If included, include a solid background layer with the given color
//! @endmapping
array decode_layers( string|mapping what, mapping|void opts )
{
  if(!opts) opts = ([]);

  if(!mappingp( what ) )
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
	if( l->mode == "sLit" )
	  l->opacity /= 3;

	l->image = 0; l->alpha = 0;

	if( l->opacity != 255 )
        {
	  float lo =  l->opacity / 255.0;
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
	  Image.Image new_alpha =
	    lay->alpha() &&
	    lay->alpha()->copy(x0, y0, x1, y1);
	  lay->set_image(new_img, new_alpha);
	} else
	  lay->set_offset( l->xoffset, l->yoffset );

	layers += ({ lay });
      }
    }
  }
//   werror("%O\n", layers );
  layers->set_misc_value( "size", ({ what->width, what->height }) );
  return layers;
}

//! @decl mapping _decode(string|mapping data, mapping|void options)
//!
//! Decodes a PSD image to a mapping, with at least an
//! 'image' and possibly an 'alpha' object. Data is either a PSD image, or
//! a mapping (as received from @[__decode])
//!
//! If there are no options, and the file has a merged image, it is
//! used. It includes everything that Photoshop can do. Otherwise the
//! image is made of the layers, see @[decode_layers].
//!
//! @param options
//! @mapping
//!   @member array(int)|Image.Color "background"
//!     Sets the background to the given color. Arrays should be in
//!     the format ({r,g,b}).
//!
//!   @member bool "draw_all_layers"
//!     Draw invisible layers as well.
//!
//!   @member bool "draw_guides"
//!     Draw the guides.
//!
//!   @member bool "draw_selection"
//!     Mark the selection using an overlay.
//!
//!   @member bool "ignore_unknown_layer_modes"
//!     Do not asume 'Normal' for unknown layer modes.
//!
//!   @member bool "mark_layers"
//!     Draw an outline around all (drawn) layers.
//!
//!   @member Image.Font "mark_layer_names"
//!     Write the name of all layers using the font object,
//!
//!   @member bool "mark_active_layer"
//!     Draw an outline around the active layer
//! @endmapping
//!
//! @returns
//! @mapping
//!   @member Image.Image "image"
//!     The image object.
//!   @member Image.Image "alpha"
//!     The alpha channel image object, or zero if there is none.
//! @endmapping
//!
//! @note
//!   Throws upon error in data. For more information, see @[__decode]
mapping _decode( string|mapping what, mapping|void opts )
{
  [Image.Image img, Image.Image alpha] = low_decode( what, opts || ([]) );

  return
  ([
    "image":img,
    "alpha":alpha,
    "type":"application/x-photoshop",
  ]);
}

//! @decl Image.Image decode(string data)
//!   Decodes a PSD image to a single image object. See @[_decode] for
//!   when the merged image is used.
//!
//! @note
//!   Throws upon error in data. To get access to more information like
//!   alpha channels and layer names, see @[_decode] and @[__decode].
Image.Image decode( string|mapping what, mapping|void opts )
{
  return low_decode( what, opts || ([]) )[0];
}
