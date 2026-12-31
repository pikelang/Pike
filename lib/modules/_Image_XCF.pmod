#pike __REAL_VERSION__

//! @appears Image.XCF
//! eXperimental Computing Facility (aka GIMP native) format.
//!
//! Files from all versions of GIMP can be decoded. The colors are
//! converted to 8 bits per channel. ICC profiles aren't used, and
//! neither are the layer effects and vector layers in GIMP 3.
//!
//! Use @[decode] or @[_decode] to get the image as it looks in GIMP,
//! @[decode_layers] to get the layers, and @[__decode] to get everything
//! that is stored in the file. Encoding isn't supported.
//!
//! @example
//!   mapping res = Image.XCF._decode(Stdio.read_file("image.xcf"));
//!   string png = Image.PNG.encode(res->image, ([ "alpha":res->alpha ]));

//! The low level parts of the decoder.
inherit Image._XCF;

//! @decl constant RGB
//! @decl constant GRAY
//! @decl constant INDEXED
//!
//! The image types in @[GimpImage.type].

//! @decl constant RGB_GIMAGE
//! @decl constant RGBA_GIMAGE
//! @decl constant GRAY_GIMAGE
//! @decl constant GRAYA_GIMAGE
//! @decl constant INDEXED_GIMAGE
//! @decl constant INDEXEDA_GIMAGE
//!
//! The layer types in @[Layer.type]. The ones with an @tt{A@} have an
//! alpha channel.

//! @decl constant COMPRESS_NONE
//! @decl constant COMPRESS_RLE
//! @decl constant COMPRESS_ZLIB
//! @decl constant COMPRESS_FRACTAL
//!
//! The compression methods in @[GimpImage.compression].
//! @[COMPRESS_FRACTAL] was never used by GIMP, and isn't supported.

//! @decl constant NORMAL_MODE;
//! @decl constant DISSOLVE_MODE;
//! @decl constant BEHIND_MODE;
//! @decl constant MULTIPLY_MODE;
//! @decl constant SCREEN_MODE;
//! @decl constant OVERLAY_MODE;
//! @decl constant DIFFERENCE_MODE;
//! @decl constant ADDITION_MODE;
//! @decl constant SUBTRACT_MODE;
//! @decl constant DARKEN_ONLY_MODE;
//! @decl constant LIGHTEN_ONLY_MODE;
//! @decl constant HUE_MODE;
//! @decl constant SATURATION_MODE;
//! @decl constant COLOR_MODE;
//! @decl constant VALUE_MODE;
//! @decl constant DIVIDE_MODE;
//! @decl constant DODGE_MODE;
//! @decl constant BURN_MODE;
//! @decl constant HARDLIGHT_MODE;
//! @decl constant SOFTLIGHT_MODE;
//! @decl constant GRAIN_EXTRACT_MODE;
//! @decl constant GRAIN_MERGE_MODE;
//! @decl constant COLOR_ERASE_MODE;
//! @decl constant NEW_OVERLAY_MODE;
//! @decl constant LCH_HUE_MODE;
//! @decl constant LCH_CHROMA_MODE;
//! @decl constant LCH_COLOR_MODE;
//! @decl constant LCH_LIGHTNESS_MODE;
//! @decl constant NEW_NORMAL_MODE;
//! @decl constant NEW_BEHIND_MODE;
//! @decl constant NEW_MULTIPLY_MODE;
//! @decl constant NEW_SCREEN_MODE;
//! @decl constant NEW_DIFFERENCE_MODE;
//! @decl constant NEW_ADDITION_MODE;
//! @decl constant NEW_SUBTRACT_MODE;
//! @decl constant NEW_DARKEN_ONLY_MODE;
//! @decl constant NEW_LIGHTEN_ONLY_MODE;
//! @decl constant NEW_HUE_MODE;
//! @decl constant NEW_SATURATION_MODE;
//! @decl constant NEW_COLOR_MODE;
//! @decl constant NEW_VALUE_MODE;
//! @decl constant NEW_DIVIDE_MODE;
//! @decl constant NEW_DODGE_MODE;
//! @decl constant NEW_BURN_MODE;
//! @decl constant NEW_HARDLIGHT_MODE;
//! @decl constant NEW_SOFTLIGHT_MODE;
//! @decl constant NEW_GRAIN_EXTRACT_MODE;
//! @decl constant NEW_GRAIN_MERGE_MODE;
//! @decl constant VIVID_LIGHT_MODE;
//! @decl constant PIN_LIGHT_MODE;
//! @decl constant LINEAR_LIGHT_MODE;
//! @decl constant HARD_MIX_MODE;
//! @decl constant EXCLUSION_MODE;
//! @decl constant LINEAR_BURN_MODE;
//! @decl constant LUMA_DARKEN_ONLY_MODE;
//! @decl constant LUMA_LIGHTEN_ONLY_MODE;
//! @decl constant LUMINANCE_MODE;
//! @decl constant NEW_COLOR_ERASE_MODE;
//! @decl constant ERASE_MODE;
//! @decl constant MERGE_MODE;
//! @decl constant SPLIT_MODE;
//! @decl constant PASS_THROUGH_MODE;
//! @decl constant REPLACE_MODE;
//!
//! The GIMP image layer modes. The first ones, up to
//! @[COLOR_ERASE_MODE], are called legacy modes since GIMP 2.10. Note
//! that the normal mode is @[NEW_NORMAL_MODE] in files from newer
//! versions.

//! @decl constant Red;
//! @decl constant Green;
//! @decl constant Blue;
//! @decl constant Gray;
//! @decl constant Indexed;
//! @decl constant Auxillary;
//!
//! The GIMP channel types. They aren't used in the decoded images.

//! A point on a path.
class PathPoint
{
  //! @expr{0@} for an anchor point and @expr{1@} for a control point of a
  //! Bezier curve.
  int type;

  //! The position in pixels.
  float x;
  float y;
}

//! A path.
class Path
{
  //! The name of the path.
  string name;

  //! The type of the strokes. Always @expr{1@}, for Bezier curves, in
  //! files from GIMP.
  int ptype;

  //! A number that identifies the path, or @expr{0@}.
  int tattoo;

  //! @expr{1@} if the last point is connected to the first one. This is
  //! the value for the last stroke if there are several.
  int closed;

  //! @expr{4@} if the path is closed and otherwise @expr{2@}, for
  //! compatibility with GIMP 1.2. Only set for paths in the older format,
  //! which GIMP uses when all paths have a single stroke.
  int state;

  //! @expr{1@} if the path is linked, i.e. moved together with the other
  //! linked items.
  int locked;

  //! @expr{1@} if the path is visible. Not set for paths in the older
  //! format, see @[state].
  int visible;

  //! Additional data from GIMP and its plugins.
  array(Parasite) parasites = ({});

  //! All points in the path.
  array(PathPoint) points = ({});

  //! The points again, with one array for every stroke.
  array(array(PathPoint)) strokes = ({});
}

//! A guide line.
class Guide
{
  //! The position in pixels, from the left edge for vertical guides and
  //! from the top edge for horizontal ones.
  int pos;

  //! @expr{1@} for vertical guides and @expr{0@} for horizontal ones.
  int vertical;

  protected void create(string data)
  {
    sscanf(data, "%+4c%c", pos,vertical);vertical--;
  }
}

//! Additional data that GIMP or a plugin has stored for an image, layer,
//! channel or path, e.g. the comment in @expr{"gimp-comment"@} and the ICC
//! profile in @expr{"icc-profile"@}.
class Parasite
{
  //! The name, that tells what kind of data it is.
  string name;

  //! Bit 0 is set if the data should be kept when the file is saved.
  int flags;

  //! The raw data. Texts usually end with a NUL character.
  string(8bit) data;

  //!
  protected void create( string name, int flags, string(8bit) data )
  {
    this::name = name;
    this::flags = flags;
    this::data = data;
  }
}

// Names are stored as UTF-8. Keep them as they are if they are damaged.
protected string decode_name( string name )
{
  catch {
    return utf8_to_string( name );
  };
  return name;
}

protected string read_string( Stdio.Buffer b )
{
  // The length includes the ending NUL.
  int len = b->read_int32();
  if( !len ) return "";
  return decode_name( b->read(len)[..<1] );
}

protected Parasite read_parasite( Stdio.Buffer b )
{
  string name = read_string( b );
  int flags = b->read_int32();
  return Parasite( name, flags, b->read_hstring(4) );
}

protected array(Parasite) decode_parasites( mixed data )
{
  array res = ({});
  Stdio.Buffer b = Stdio.Buffer( (string)data );
  b->set_error_mode(1);
  // Ignore what's left if the data is damaged.
  catch {
    while( sizeof( b ) )
      res += ({ read_parasite( b ) });
  };
  return res;
}

#define FLAG(X,Y) case PROP_##X: flags->Y=p->data->get_int(0); break;
#define INT(X,Y) case PROP_##X:  Y = p->data->get_uint( 0 ); break;
#define SINT(X,Y) case PROP_##X: Y = p->data->get_int( 0 ); break;

// Tiles can't be decompressed by the C code.
protected string(8bit) inflate( object|string(8bit) tile )
{
#if constant(Gz.inflate)
  string(8bit) res;
  if( catch( res = Gz.inflate()->inflate( (string)tile ) ) )
    return ""; // Damaged. The tile becomes transparent.
  return res;
#else
  error("ZLIB compression requires the Gz module.\n");
#endif
}

//! The pixels of a layer or channel. They aren't unpacked until
//! @[get_layer] is called.
class Hierarchy
{
  //! The size in pixels.
  int width;
  int height;

  //! Bytes per pixel.
  int bpp;

  //! The tiles of 64x64 pixels that the image is stored in, as strings or
  //! objects that can be cast to strings.
  array tiles;

  //! How the tiles are compressed. One of @[COMPRESS_NONE],
  //! @[COMPRESS_RLE] and @[COMPRESS_ZLIB].
  int compression;

  //! The palette, if the image is indexed.
  Image.Colortable|zero ct;

  //! How the values are stored. See @[GimpImage.precision].
  int precision;

  //! The version of the file format. See @[GimpImage.version].
  int version;

  protected void create( int width, int height, int bpp, array tiles,
                         int compression, Image.Colortable|zero ct,
                         int|void precision, int|void version )
  {
    this::width = width;
    this::height = height;
    this::bpp = bpp;
    this::tiles = tiles;
    this::compression = compression;
    this::ct = ct;
    this::precision = precision;
    this::version = version;
  }

  //! Unpack the pixels.
  //!
  //! @param shrink
  //!   Scale down the image with this factor.
  //!
  //! @returns
  //!   A layer with the image, and the alpha channel if there is one. The
  //!   position, opacity and mode aren't set.
  Image.Layer get_layer( int(0..)|void shrink )
  {
    Image.Image img, alpha;
    if(!shrink)
      shrink = 1;
    int w = max( width/shrink, 1 ), h = max( height/shrink, 1 );
    img = Image.Image( w, h );

    int type = precision || 150;
    int size = ([ 2:2, 3:4, 5:2, 6:4, 7:8 ])[type/100] || 1;
    if( !(bpp/size & 1) )
      alpha = Image.Image( w, h );

    array data = tiles;
    int method = compression;
    if( method == COMPRESS_ZLIB )
    {
      data = map( tiles, inflate );
      method = COMPRESS_NONE;
    }
    _decode_tiles( img, alpha, data, method, bpp, ct, shrink, width, height,
                   type, version );
    return Image.Layer( img, alpha );
  }
}

protected Hierarchy decode_image_data( mapping what, object i, int|void is_mask )
{
  int precision = i->precision;
  // Masks and channels have no gamma, and no palette.
  if( is_mask && precision && !(precision % 100) )
    precision += 50;
  return Hierarchy( what->width, what->height, what->bpp,
                    what->tiles, i->compression,
                    !is_mask && i->colormap, precision, i->version );
}

//! A channel, i.e. a saved selection.
class Channel
{
  //! The name of the channel.
  string name;

  //! The size in pixels.
  int width;
  int height;

  //! The opacity that the channel is shown with, between 0 and 255.
  int opacity = 255;

  //! The color that the channel is shown with.
  int r, g, b;

  //! A number that identifies the channel, or @expr{0@}.
  int tattoo;

  //! The pixels. They are gray, and white where everything is selected.
  Hierarchy image_data;

  //! The image that the channel is in.
  GimpImage parent;

  //! Settings for the channel. Only the ones that are in the file are
  //! included. The value is @expr{1@} if they are set.
  //! @mapping
  //!   @member int "visible"
  //!     The channel is shown.
  //!   @member int "linked"
  //!     The channel is moved together with the other linked items.
  //!   @member int "preserve_transparency"
  //!     The alpha channel is locked.
  //!   @member int "edit_mask"
  //!   @member int "show_masked"
  //!     How the channel is edited and shown in GIMP.
  //! @endmapping
  mapping(string:int) flags = ([]);

  //! Additional data from GIMP and its plugins, or @expr{0@}.
  array(Parasite)|zero parasites;

  protected void decode_properties( array properties )
  {
    foreach(properties, mapping p)
    {
      switch(p->type)
      {
       case PROP_ACTIVE_CHANNEL:
         parent->active_channel = this;
         break;
       case PROP_SELECTION:
         parent->selection = this;
         break;
         INT(OPACITY,opacity);
         FLAG(VISIBLE,visible);
         FLAG(LINKED,linked);
         FLAG(PRESERVE_TRANSPARENCY,preserve_transparency);
         FLAG(EDIT_MASK,edit_mask);
         FLAG(SHOW_MASKED,show_masked);
         INT(TATTOO,tattoo);
       case PROP_COLOR:
         sscanf( (string)p->data, "%c%c%c", r, g, b);
         break;

       case PROP_PARASITES:
         parasites = decode_parasites( (string)p->data );
         break;
      }
    }
  }


  protected void create( mapping d, object p )
  {

    parent = p;
    name = decode_name( (string)d->name );
    width = d->width;
    height = d->height;
    image_data = decode_image_data( d->image_data, parent, 1 );
    if(d->properties) decode_properties( d->properties );
  }
}


//! The mask of a layer. The layer is transparent where it's black.
class LayerMask
{
  inherit Channel;
}

//! A layer or a group of layers.
class Layer
{
  //! The name of the layer.
  string name;

  //! Opacity between 0 and 255.
  int opacity = 255;

  //! Opacity between 0.0 and 1.0. More exact than @[opacity] in files
  //! from GIMP 2.10 and later.
  float float_opacity = 1.0;

  //! The type of the layer. One of @[RGB_GIMAGE], @[RGBA_GIMAGE],
  //! @[GRAY_GIMAGE], @[GRAYA_GIMAGE], @[INDEXED_GIMAGE] and
  //! @[INDEXEDA_GIMAGE].
  int type;

  //! One of the layer modes, e.g. @[NORMAL_MODE].
  //!
  //! @seealso
  //!   @[translate_mode]
  int mode;

  //! Which parts of the layer and the ones below that are kept. The values
  //! are 1 for both, 2 where there is something below, 3 where the layer
  //! is, and 4 where both are. The value is negative if it's the default
  //! for the mode, and zero in old files.
  int composite_mode;

  //! The color spaces for combining the alpha channels and for the layer
  //! mode. The values are 1 for linear RGB, 2 for RGB with a gamma and 3
  //! for Lab. The value is negative if it's the default for the mode, and
  //! zero in old files.
  int composite_space;
  int blend_space;

  //! Set if the layer is a group.
  int is_group;

  //! Position in the groups that the layer is in, or zero if it isn't in
  //! a group.
  array(int)|zero path;

  //! The layers in the group, bottom to top.
  array(Layer) layers = ({});

  //! The group that the layer is in.
  Layer|zero group;

  //! A number that identifies the layer, or @expr{0@}.
  int tattoo;

  //! Settings for the layer. The value is @expr{1@} if they are set.
  //! @mapping
  //!   @member int "visible"
  //!     The layer is shown. Always included. See also @[is_visible].
  //!   @member int "apply_mask"
  //!     The mask is used. Always included.
  //!   @member int "linked"
  //!     The layer is moved together with the other linked items.
  //!   @member int "preserve_transparency"
  //!     The alpha channel is locked.
  //!   @member int "edit_mask"
  //!     The mask is being edited instead of the layer.
  //!   @member int "show_mask"
  //!     The mask is shown instead of the layer in GIMP. It's ignored by
  //!     the decoder.
  //! @endmapping
  mapping(string:int) flags = ([ "visible":1, "apply_mask":1 ]);

  //! The size in pixels.
  int width, height;

  //! The position of the top left corner in the image. The layer may be
  //! partly or completely outside of the image.
  int xoffset, yoffset;

  //! Additional data from GIMP and its plugins, e.g. the text and the font
  //! of a text layer in @expr{"gimp-text-layer"@}, or @expr{0@}.
  array(Parasite)|zero parasites;

  //! The layer mask, if there is one.
  LayerMask|zero mask;

  //! The pixels.
  Hierarchy image;

  //! The image that the layer is in.
  GimpImage parent;

  //! Returns 1 if the layer and all groups that it's in are visible.
  int(0..1) is_visible()
  {
    return flags->visible && (!group || group->is_visible());
  }

  protected void decode_properties( array properties )
  {
    int has_float;
    foreach( properties, mapping p)
    {
      switch(p->type)
      {
       case PROP_ACTIVE_LAYER:
         parent->active_layer = this;
         break;
       case PROP_SELECTION:
         parent->selection = this;
         break;
       case PROP_OFFSETS:
         xoffset = p->data->get_int( 0 );
         yoffset = p->data->get_int( 1 );
         break;
       case PROP_FLOAT_OPACITY:
         if( sscanf( (string)p->data, "%4F", float f ) && f >= 0.0 )
         {
           float_opacity = min( f, 1.0 );
           has_float = 1;
         }
         break;
       case PROP_GROUP_ITEM:
         is_group = 1;
         break;
       case PROP_ITEM_PATH:
         path = array_sscanf( (string)p->data, "%{%4c%}" )[0]*({});
         break;
       SINT(COMPOSITE_MODE,composite_mode);
       SINT(COMPOSITE_SPACE,composite_space);
       SINT(BLEND_SPACE,blend_space);
       INT(OPACITY,opacity);
       FLAG(VISIBLE,visible);
       FLAG(LINKED,linked);
       FLAG(PRESERVE_TRANSPARENCY,preserve_transparency);
       FLAG(APPLY_MASK,apply_mask);
       FLAG(EDIT_MASK,edit_mask);
       FLAG(SHOW_MASK,show_mask);
       INT(MODE,mode);
       INT(TATTOO,tattoo);
       case PROP_PARASITES:
         parasites = decode_parasites( (string)p->data );
         break;
      }
    }
    opacity = limit( 0, opacity, 255 );
    if( !has_float )
      float_opacity = opacity/255.0;
  }

  protected void create( mapping data, object pa )
  {
    parent = pa;
    name = decode_name( (string)data->name );
    type = data->type;
    width = data->width;
    height = data->height;
    decode_properties( data->properties );
    image = decode_image_data( data->image_data, pa );
    if(data->mask)
      mask = LayerMask( data->mask, pa );
  }
}

//! Everything in an XCF file. Use @[__decode] to create it.
class GimpImage
{
  //! The size in pixels.
  int width;
  int height;

  //! How the pixels are compressed. One of @[COMPRESS_NONE],
  //! @[COMPRESS_RLE] and @[COMPRESS_ZLIB].
  int compression;

  //! The type of the image. One of @[RGB], @[GRAY] and @[INDEXED].
  int type;

  //! Version of the file format. 0 is the first version.
  int version;

  //! How the values are stored. The type and the number of bits is the
  //! value divided by 100: 1 is 8 bits, 2 is 16 bits, 3 is 32 bits, 5 is
  //! 16 bit floats, 6 is 32 bit floats and 7 is 64 bit floats. The rest is
  //! 0 if the values are linear and 50 if they have a gamma.
  int precision;

  //! The highest tattoo that is used in the image, or a higher value.
  int tattoo_state;

  //! The resolution in pixels per inch.
  float xres = 72.0;
  float yres = 72.0;

  //! The unit that GIMP shows the resolution in: 1 is inches, 2 is
  //! millimeters, 3 is points and 4 is picas. 0 if it isn't in the file.
  //! @[xres] and @[yres] are always per inch.
  int res_unit;

  //! The palette, if the image is indexed.
  Image.Colortable|zero colormap;

  //! The palette in the file, if there is one. It's the same as
  //! @[colormap] for indexed images, but may exist in other images too.
  Image.Colortable|zero meta_colormap;

  //! All layers, bottom to top. The layers in a group are before the
  //! group.
  array(Layer) layers = ({});

  //! The layers that aren't in a group, bottom to top.
  array(Layer) top_layers = ({});

  //! The saved selections, in the same order as in the file.
  array(Channel) channels = ({});

  //! The guide lines.
  array(Guide) guides = ({});

  //! Additional data from GIMP and its plugins.
  array(Parasite) parasites = ({});

  //! The paths.
  array(Path) paths = ({});

  //! The layer that was being edited when the file was saved.
  Layer|zero active_layer;

  //! The channel that was being edited when the file was saved.
  Channel|zero active_channel;

  //! The current selection, if there is one.
  Channel|zero selection;

  protected Path read_path( Stdio.Buffer b )
  {
    Path path = Path();
    path->name = read_string( b );
    path->locked = b->read_int32();
    path->state = b->read_int8();
    path->closed = b->read_int32();
    int num_points = b->read_int32();
    int version = b->read_int32();
    if( version < 1 || version > 3 )
      error( "Unknown path version.\n" );
    if( version > 1 )
      path->ptype = b->read_int32();
    if( version > 2 )
      path->tattoo = b->read_int32();
    path->points = read_points( b, num_points, 2, version == 1 );
    path->strokes = ({ path->points });
    return path;
  }

  protected array(PathPoint) read_points( Stdio.Buffer b, int num, int values,
                                          int|void integers )
  {
    int size = 4 + values*4;
    if( num*size > sizeof( b ) )
      error( "Too few points.\n" );
    array(PathPoint) res = allocate( num );
    for( int i; i<num; i++ )
    {
      PathPoint p = res[i] = PathPoint();
      string data = b->read( size );
      if( integers )
      {
        sscanf( data, "%4c%+4c%+4c", p->type, int x, int y );
        p->x = (float)x;
        p->y = (float)y;
      }
      else
        sscanf( data, "%4c%4F%4F", p->type, p->x, p->y );
    }
    return res;
  }

  protected array(Path) decode_paths( string data )
  {
    array res = ({});
    if( !stringp( data ) )
      return res;
    Stdio.Buffer b = Stdio.Buffer( data );
    b->set_error_mode(1);
    // Ignore what's left if the data is damaged.
    catch {
      b->read_int32(); // Last selected row
      int num_paths = b->read_int32();
      while( num_paths-- )
        res += ({ read_path( b ) });
    };
    return res;
  }

  // Newer than the above, and used if any path has several strokes.
  protected array(Path) decode_vectors( string data )
  {
    array res = ({});
    Stdio.Buffer b = Stdio.Buffer( data );
    b->set_error_mode(1);
    catch {
      if( b->read_int32() != 1 ) // Version
        return res;
      b->read_int32(); // Active path
      int num_paths = b->read_int32();
      while( num_paths-- )
      {
        Path path = Path();
        path->name = read_string( b );
        path->tattoo = b->read_int32();
        path->visible = b->read_int32();
        path->locked = b->read_int32();
        int num_parasites = b->read_int32();
        int num_strokes = b->read_int32();
        while( num_parasites-- )
          path->parasites += ({ read_parasite( b ) });
        while( num_strokes-- )
        {
          path->ptype = b->read_int32();
          path->closed = b->read_int32();
          int values = b->read_int32();
          int num_points = b->read_int32();
          if( values < 2 || values > 6 )
            error( "Bad path.\n" );
          path->strokes += ({ read_points( b, num_points, values ) });
        }
        path->points = path->strokes * ({});
        res += ({ path });
      }
    };
    return res;
  }

  protected void decode_properties(array props)
  {
    foreach( props, mapping p)
    {
      switch(p->type)
      {
       case PROP_COLORMAP:
         if(sizeof((string)p->data) < 3)
           break;
         if(type == INDEXED)
           meta_colormap = colormap = Image.Colortable( (string)p->data );
         else
           meta_colormap = Image.Colortable( (string)p->data );
         break;
       case PROP_COMPRESSION:
         compression = ((string)p->data)[0];
         break;
       case PROP_GUIDES:
         guides = Array.map(((string)p->data)/5,Guide);
         break;
       case PROP_RESOLUTION:
         sscanf( (string)p->data, "%4F%4F", xres,yres);
         if (xres < 1e-5 || xres> 1e+5 || yres<1e-5 || yres>1e+5)
           xres = yres = 72.0;
         break;
       case PROP_TATTOO:
         tattoo_state = p->data->get_int( 0 );
         break;
       case PROP_PARASITES:
         parasites = decode_parasites( (string)p->data );
         break;
       case PROP_UNIT:
         res_unit = p->data->get_int( 0 );
         break;
       case PROP_PATHS:
         paths = decode_paths( (string)p->data );
         break;
       case PROP_VECTORS:
         paths = decode_vectors( (string)p->data );
         break;
       case PROP_USER_UNIT:
         /* NYI */
         break;
      }
    }
  }

  // Find out which layers there are in the groups. Every group is
  // followed by its layers in the file, which begins with the topmost.
  protected void decode_groups()
  {
    array(Layer) groups = ({});
    foreach( reverse( layers ), Layer l )
    {
      int depth = l->path? sizeof( l->path )-1 : 0;
      groups = groups[..min( depth, sizeof( groups ) )-1];
      if( sizeof( groups ) )
      {
        l->group = groups[-1];
        l->group->layers = ({ l }) + l->group->layers;
      }
      else
        top_layers = ({ l }) + top_layers;
      if( l->is_group )
        groups += ({ l });
    }
  }

  protected void create( mapping data )
  {
    type = data->type;
    version = data->version;
    precision = data->precision;
    decode_properties( data->properties );
    width = data->width;
    height = data->height;
    foreach(data->layers, mapping l )
      layers += ({ Layer( l, this ) });
    decode_groups();
    foreach(data->channels, mapping c )
      channels += ({ Channel( c, this ) });
  }
}


//! Decode the structure of an XCF file, without unpacking the pixels.
//!
//! @param what
//!   The contents of an XCF file, or the result from @[___decode].
//!
//! @throws
//!   An error is thrown if the data isn't a complete XCF file.
//!
//! @seealso
//!   @[_decode], @[decode_layers]
GimpImage __decode( string|mapping what )
{
  if(stringp(what)) what = ___decode( what );
  return GimpImage(what);
}

//! Get the size of an image. The pixels aren't unpacked, but the complete
//! file is needed.
//!
//! @param data
//!   The contents of an XCF file, or the result from @[___decode] or
//!   @[__decode].
//!
//! @returns
//!   @mapping
//!     @member string "type"
//!       The MIME type, @expr{"image/x-gimp-image"@}.
//!     @member int "xsize"
//!     @member int "ysize"
//!       The size in pixels.
//!   @endmapping
//!
//! @throws
//!   An error is thrown if the data isn't a complete XCF file.
mapping(string:string|int) decode_header( string|mapping|GimpImage data )
{
  if( !objectp(data) )
  {
    if( stringp( data ) ) data = ___decode( data );
    data = GimpImage( data );
  }
  return ([
    "type":"image/x-gimp-image",
    "xsize":data->width,
    "ysize":data->height,
  ]);
}

//! Convert a GIMP layer mode to an @[Image.Layer] layer mode. The modes
//! without a counterpart become @expr{"normal"@}, and a warning is
//! written to stderr.
string translate_mode( int mode )
{
  switch( mode )
  {
   case NORMAL_MODE:
   case NEW_NORMAL_MODE:
   case PASS_THROUGH_MODE:       return "normal";
   case MULTIPLY_MODE:
   case NEW_MULTIPLY_MODE:       return "multiply";
   case ADDITION_MODE:
   case NEW_ADDITION_MODE:       return "add";
   case DIFFERENCE_MODE:
   case NEW_DIFFERENCE_MODE:     return "difference";
   case SUBTRACT_MODE:
   case NEW_SUBTRACT_MODE:       return "subtract";
   case DIVIDE_MODE:
   case NEW_DIVIDE_MODE:         return "divide";
   case DISSOLVE_MODE:           return "dissolve";
   case BEHIND_MODE:
   case NEW_BEHIND_MODE:         return "behind";
   case ERASE_MODE:              return "erase";
   case DARKEN_ONLY_MODE:
   case NEW_DARKEN_ONLY_MODE:    return "min";
   case LIGHTEN_ONLY_MODE:
   case NEW_LIGHTEN_ONLY_MODE:   return "max";
   case HUE_MODE:
   case NEW_HUE_MODE:            return "hue";
   case SATURATION_MODE:
   case NEW_SATURATION_MODE:     return "saturation";
   case COLOR_MODE:
   case NEW_COLOR_MODE:          return "color";
   case VALUE_MODE:
   case NEW_VALUE_MODE:          return "value";
   case SCREEN_MODE:
   case NEW_SCREEN_MODE:         return "screen";
   case HARDLIGHT_MODE:
   case NEW_HARDLIGHT_MODE:      return "hardlight";
   case OVERLAY_MODE:
   case NEW_OVERLAY_MODE:        return "overlay";

   default:
     werror("WARNING: XCF: Unsupported mode: "+mode+"\n");
     return "normal";
  }
}

// The mask of a layer in the same size as its image, or zero.
protected Image.Image|zero get_mask( Layer l, Image.Image img, int shrink )
{
  if( !l->mask || !l->flags->apply_mask )
    return 0;
  Image.Image mask = l->mask->image_data->get_layer( shrink )->image();
  if( mask->xsize() != img->xsize() || mask->ysize() != img->ysize() )
    mask = mask->copy( 0, 0, img->xsize()-1, img->ysize()-1, 255, 255, 255 );
  return mask;
}

// Draws layers on an image. Returns 1 if anything was drawn.
protected int(0..1) compose_layers( GimpImage data, array(Layer) layers,
                                    Image.Image img, Image.Image alpha,
                                    int shrink, int all, int not_empty )
{
  foreach( layers, Layer l )
  {
    if( !l->flags->visible && !all )
      continue;

    int mode = l->mode;
    // Indexed images have no modes.
    if( data->type == INDEXED && mode != PASS_THROUGH_MODE )
      mode = NORMAL_MODE;

    int x = l->xoffset/shrink, y = l->yoffset/shrink;
    int xsize = img->xsize(), ysize = img->ysize();
    if( l->is_group )
    {
      Image.Image mask;
      if( l->mask && l->flags->apply_mask )
        mask = l->mask->image_data->get_layer( shrink )->image()
          ->copy( -x, -y, xsize-1-x, ysize-1-y, 255, 255, 255 );

      if( mode == PASS_THROUGH_MODE )
      {
        // The layers are drawn directly on what is below the group.
        if( !mask && l->float_opacity >= 1.0 )
        {
          not_empty |= compose_layers( data, l->layers, img, alpha, shrink,
                                       all, not_empty );
          continue;
        }
        Image.Image gimg = img->clone(), galpha = alpha->clone();
        if( compose_layers( data, l->layers, gimg, galpha, shrink, all,
                            not_empty ) )
        {
          _compose( img, alpha, gimg, galpha, mask, 0, 0, REPLACE_MODE,
                    l->float_opacity );
          not_empty = 1;
        }
        continue;
      }

      Image.Image gimg = Image.Image( xsize, ysize );
      Image.Image galpha = Image.Image( xsize, ysize );
      if( !compose_layers( data, l->layers, gimg, galpha, shrink, all, 0 ) )
        continue;
      _compose( img, alpha, gimg, galpha, mask, 0, 0,
                not_empty? mode : NORMAL_MODE, l->float_opacity,
                not_empty && l->composite_mode, l->blend_space,
                l->composite_space );
      not_empty = 1;
      continue;
    }

    // The lowest layer has no mode, except dissolve.
    if( !not_empty && mode != DISSOLVE_MODE )
      mode = NORMAL_MODE;
    Image.Layer lay = l->image->get_layer( shrink );
    _compose( img, alpha, lay->image(), lay->alpha(),
              get_mask( l, lay->image(), shrink ), x, y, mode,
              l->float_opacity, not_empty && l->composite_mode,
              l->blend_space, l->composite_space );
    not_empty = 1;
  }
  return not_empty;
}

//! Decode the layers of an image, bottom to top.
//!
//! There are no layers for the groups in the result, only for the
//! layers in them. A layer in a hidden group is hidden. The opacity,
//! mask and mode of the groups aren't used.
//!
//! @param what
//!   The contents of an XCF file, or the result from @[___decode] or
//!   @[__decode].
//!
//! @param opts
//!   @mapping
//!     @member bool "draw_all_layers"
//!       If true, the layers that aren't visible are included too.
//!     @member Image.Color.Color "background"
//!       If included, there is a solid layer with this color below the
//!       other ones.
//!     @member int(1..) "shrink_fact"
//!       Scale down the layers with this factor. Useful for previews.
//!   @endmapping
//!
//! @param concat
//!   If true, the values below aren't set in the layers.
//!
//! @returns
//!   The mask and the opacity of each layer are included in its alpha
//!   channel. These values are set in the layers from the file, and can be
//!   read with @[Image.Layer.get_misc_value]:
//!   @mapping
//!     @member float "image_xres"
//!     @member float "image_yres"
//!       The resolution in pixels per inch, divided by
//!       @expr{"shrink_fact"@}. The same for all layers.
//!     @member Image.Colortable|zero "image_colormap"
//!     @member array(Guide) "image_guides"
//!     @member array(Parasite) "image_parasites"
//!       Values from the @[GimpImage]. The same for all layers.
//!     @member string "name"
//!       The name of the layer.
//!     @member bool "visible"
//!       Whether the layer is visible. See @[Layer.is_visible].
//!     @member bool "active"
//!       @expr{1@} for the layer that was being edited when the file was
//!       saved. Not set for the other ones.
//!     @member int "tattoo"
//!       A number that identifies the layer.
//!     @member array(Parasite)|zero "parasites"
//!       See @[Layer.parasites].
//!   @endmapping
//!
//! @throws
//!   An error is thrown if the data isn't a complete XCF file, or if the
//!   image can't be decoded.
//!
//! @note
//!   Combining the layers with @[Image.lay] doesn't always give the same
//!   image as in GIMP. Use @[decode] or @[_decode] for that.
//!
//! @seealso
//!   @[translate_mode]
array(Image.Layer) decode_layers( string|mapping|GimpImage what,
                                  mapping(string:mixed)|void opts,
                                  int|void concat )
{
  if(!opts) opts = ([]);
  int shrink = (opts->shrink_fact||1);

  if(!objectp( what ) )
    what = __decode( what );

  array layers = ({});
  if( opts->background )
  {
    mapping lopts = ([ "tiled":1, ]);
    lopts->image = Image.Image( 32, 32, opts->background );
    lopts->alpha = Image.Image( 32, 32, Image.Color.white );
    lopts->alpha_value = 1.0;
    layers = ({ Image.Layer( lopts ) });
  }

  foreach(what->layers, object l)
    if(!l->is_group &&
       ((l->is_visible() && l->opacity > 0) || opts->draw_all_layers))
    {
      Image.Layer lay = l->image->get_layer( shrink );
      lay->set_mode( what->type == INDEXED? "normal" :
                     translate_mode( l->mode ) );

      Image.Image alpha = lay->alpha();
      if( Image.Image mask = get_mask( l, lay->image(), shrink ) )
        alpha = alpha? alpha*mask : mask;
      if( l->float_opacity < 1.0 )
      {
        if( !alpha )
          alpha = Image.Image( lay->xsize(), lay->ysize(), 255, 255, 255 );
        alpha *= l->float_opacity;
      }
      lay->set_image( lay->image(), alpha );
      lay->set_offset( l->xoffset/shrink, l->yoffset/shrink );

      layers += ({ lay });


      if(!concat) /* No reason to set these flags if they are just
                     going to be ignored. */
      {
        /* Not really layer related */
        lay->set_misc_value( "image_xres", l->parent->xres/shrink );
        lay->set_misc_value( "image_yres", l->parent->yres/shrink );
        lay->set_misc_value( "image_colormap", l->parent->colormap );
        lay->set_misc_value( "image_guides", l->parent->guides );
        lay->set_misc_value( "image_parasites", l->parent->parasites );

        /* But these are. :) */
        lay->set_misc_value( "name", l->name );
        lay->set_misc_value( "tattoo", l->tattoo );
        lay->set_misc_value( "parasites", l->parasites );
        lay->set_misc_value( "visible", l->is_visible() );
        if( l == l->parent->active_layer )
          lay->set_misc_value( "active", 1 );
      }
    }

  return layers;
}

//! Decode an image as it looks in GIMP, i.e. with all visible layers
//! combined.
//!
//! @param what
//!   The contents of an XCF file, or the result from @[___decode] or
//!   @[__decode].
//!
//! @param opts
//!   @mapping
//!     @member bool "draw_all_layers"
//!       If true, the layers that aren't visible are drawn too.
//!     @member Image.Color.Color "background"
//!       If included, the image is drawn on a background with this color.
//!     @member int(1..) "shrink_fact"
//!       Scale down the image with this factor. The size is rounded down,
//!       but never to zero. Useful for previews.
//!     @member bool "draw_guides"
//!       If true, draw the guide lines, in green.
//!     @member bool "mark_layers"
//!       If true, draw blue boxes around the layers.
//!     @member Image.Fonts.Font "mark_layer_names"
//!       If included, write the names of the layers in the image with this
//!       font. Any object with a @expr{write()@} function that returns an
//!       image can be used.
//!     @member bool "mark_active_layer"
//!       If true, draw a red box around the layer that was being edited
//!       when the file was saved.
//!   @endmapping
//!
//! @returns
//!   @mapping
//!     @member string "type"
//!       The MIME type, @expr{"image/x-gimp-image"@}.
//!     @member Image.Image "image"
//!       The image. Parts without any layers are black.
//!     @member Image.Image "alpha"
//!       The alpha channel. It's always included.
//!   @endmapping
//!
//! @throws
//!   An error is thrown if the data isn't a complete XCF file, or if the
//!   image can't be decoded.
//!
//! @seealso
//!   @[decode], @[decode_layers]
mapping(string:string|Image.Image) _decode( string|mapping|GimpImage what,
                                            mapping(string:mixed)|void opts )
{
  if(!opts) opts = ([]);
  GimpImage data;
  if( objectp( what ) )
    data = what;
  else
    data = __decode( what );
  what = "";

  int shrink = (opts->shrink_fact||1);
  int xsize = max( data->width/shrink, 1 );
  int ysize = max( data->height/shrink, 1 );
  Image.Image img, alpha;
  if( opts->background )
  {
    img = Image.Image( xsize, ysize, opts->background );
    alpha = Image.Image( xsize, ysize, 255, 255, 255 );
  }
  else
  {
    img = Image.Image( xsize, ysize );
    alpha = Image.Image( xsize, ysize );
  }
  compose_layers( data, data->top_layers, img, alpha, shrink,
                  opts->draw_all_layers, !!opts->background );

  if(opts->draw_guides)
    foreach( data->guides, Guide g )
      if(g->vertical)
      {
        img->line( g->pos/shrink, 0, g->pos/shrink, img->ysize(), 0,155,0 );
        if( alpha )
          alpha->line( g->pos/shrink,0,g->pos/shrink,img->ysize(), 255,255,255 );
      }
      else
      {
        img->line( 0,g->pos/shrink,  img->xsize(), g->pos/shrink, 0,155,0 );
        if( alpha )
          alpha->line(  0,g->pos/shrink, img->xsize(),g->pos/shrink, 255,255,255 );
      }

//   if(opts->draw_selection)
//     if(data->selection)
//       img->paste_alpha_color( data->selection->image_data->img*0.25,
//                               data->selection->r, data->selection->g,
//                               data->selection->b );

  if(opts->mark_layers)
  {
    foreach(data->layers, Layer l)
    {
      if(l->is_visible() || opts->draw_all_layers)
      {
        int x1 = l->xoffset/shrink;
        int x2 = (l->xoffset+l->width)/shrink;
        int y1 = (l->yoffset)/shrink;
        int y2 = (l->yoffset+l->height)/shrink;
        img->setcolor(0,0,255);
        img->line( x1,y1,x2,y1 );
        img->line( x2,y1,x2,y2 );
        img->line( x2,y2,x1,y2 );
        img->line( x1,y2,x1,y1 );
        if(alpha)
        {
          alpha->setcolor(255,255,255);
          alpha->line( x1,y1,x2,y1 );
          alpha->line( x2,y1,x2,y2 );
          alpha->line( x2,y2,x1,y2 );
          alpha->line( x1,y2,x1,y1 );
        }
      }
    }
  }

  if(opts->mark_layer_names)
  {
    foreach(data->layers, Layer l)
    {
      if(l->is_visible() || opts->draw_all_layers)
      {
        int x, y;
        int x1 = l->xoffset/shrink;
        int y1 = (l->yoffset+3)/shrink;
        object a = opts->mark_layer_names->write( l->name );
        for( x=-1; x<2; x++ )
          for( y=-1; y<2; y++ )
          {
            img->paste_alpha_color( a, 0,0,0, x1+x, y1+y );
            if(alpha)
              alpha->paste_alpha_color(a,255,255,255, x1+x,y1+y );
          }
        img->paste_alpha_color( a, 255,255,255, x1, y1 );
      }
    }
  }

  if(opts->mark_active_layer)
  {
    if(data->active_layer)
    {
      int x1 = data->active_layer->xoffset/shrink;
      int x2 = (data->active_layer->xoffset+data->active_layer->width)/shrink;
      int y1 = data->active_layer->yoffset/shrink;
      int y2 = (data->active_layer->yoffset+data->active_layer->height)/shrink;
      img->setcolor(255,0,0);
      img->line( x1,y1,x2,y1 );
      img->line( x2,y1,x2,y2 );
      img->line( x2,y2,x1,y2 );
      img->line( x1,y2,x1,y1 );
      if(alpha)
      {
        alpha->setcolor(255,255,255);
        alpha->line( x1,y1,x2,y1 );
        alpha->line( x2,y1,x2,y2 );
        alpha->line( x2,y2,x1,y2 );
        alpha->line( x1,y2,x1,y1 );
      }
    }
  }
//   Array.map( data->layers, lambda(object o) { destruct(o); } );
//   destruct( data );
  return
  ([
    "type":"image/x-gimp-image",
    "image":img,
    "alpha":alpha,
  ]);
}

//! Decode an image as it looks in GIMP. The arguments are the same as for
//! @[_decode].
//!
//! @returns
//!   The image without its alpha channel. Use @[_decode] to get that too.
//!
//! @throws
//!   An error is thrown if the data isn't a complete XCF file, or if the
//!   image can't be decoded.
//!
//! @seealso
//!   @[_decode]
Image.Image decode( string|mapping|GimpImage what,
                    mapping(string:mixed)|void opts )
{
  return _decode( what,opts )->image;
}

// --- Encoding

#if 0

#define PROP(X,Y) sprintf("%4c%4c%s", PROP_##X, sizeof(Y), (Y))
#define UINT(X)   sprintf("%4c", (X))
#define STRING(X) sprintf("%4c%s\0", sizeof(X)+1, (X))

protected string make_hiearchy(Image.Image img) {
  string data = "";
  data += UINT(img->xsize());
  data += UINT(img->ysize());
  data += UINT(3); // rgb

  // Make just one tile
  string i = (string)img;
  string tile = "";
  tile += UINT(img->xsize());
  tile += UINT(img->ysize());
  tile += UINT(sizeof(i));
  tile += i;

  data += UINT(sizeof(tile));
  data += tile;
  return data;
}

protected int make_mode(string mode) {
  switch(mode) {
  case "normal": return NORMAL_MODE;
  }
  werror("Mode %O not supported in XCF.\n", mode);
  return NORMAL_MODE;
}

protected string make_layer(Image.Image|Image.Layer img) {
  string data = "";
  data += UINT(img->xsize());
  data += UINT(img->ysize());
  data += UINT(1); // FIXME: layer type
  if(img->get_misc_value)
    data += STRING(img->get_misc_value("name"));
  else
    data += STRING(" ");

  // Layer properties
  {
    // ACTIVE_LAYER
    // SELECTION

    if(img->xoffset && img->yoffset)
      data += PROP(OFFSETS, UINT(img->xoffset()) + UINT(img->yoffset()));

    if(img->alpha_value)
      data += PROP(OPACITY, UINT(255*img->alpha_value()));
    else
      data += PROP(OPACITY, UINT(255));

    data += PROP(VISIBLE, UINT(1));

    // LINKED
    // PRESERVE_TRANSPARENCY
    // APPLY_MASK
    // EDIT_MASK
    // SHOW_MASK

    if(img->mode)
      data += PROP(MODE, UINT(make_mode(img->mode)));
    else
      data += PROP(MODE, UINT(NORMAL_MODE));

    // TATTOO
    // PARASITES

    data += PROP(END, "");
  }

  string h;
  if(img->image)
    h = make_hiearchy(img->image());
  else
    h = make_hiearchy(img);
  string lm = ""; // make_layer_mask

  data += UINT(sizeof(h)); // hiearchy size
  data += UINT(sizeof(lm)); // layer mask size

  data += lm;
  data += h;

  return data;
}

string encode(Image.Image img) {
  String.Buffer buf = String.Buffer();
  buf->add("gimp xcf file\0");

  // width, height, type
  buf->sprintf("%4c%4c%4c", img->xsize(), img->ysize(), 0);

  // Properties

  // PROP_COLORMAP
  // PROP_GUIDES
  // PROP_RESOLUTION
  // PROP_TATTOO
  // PROP_PARASITES
  // PROP_UNIT
  // PROP_PATHS
  // PROP_USER_UNIT

  buf->add( PROP(COMPRESSION, UINT(0)) );
  buf->add( PROP(END,"") );

  // Layers
  if(objectp(img)) {
    string lay = make_layer(img);
    buf->add( UINT(sizeof(lay)) );
    buf->add(lay);
  }
  //  foreach(indices(layers), Image.Layer layer) {
  //  }
  buf->add( UINT(0) );

  // Channels
  buf->add( UINT(0) );

  return (string)buf;
}

#endif
