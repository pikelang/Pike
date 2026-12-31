#pike __REAL_VERSION__

//! @appears Image.Fonts
//! Abstracted Font-handling support. Should be used instead of
//! accessing @[Image.FreeType], @[Image.TTF] and @[Image.Font] directly.

constant ITALIC = 1;
//! The font is/should be italic.

constant BOLD   = 2;
//! The font is/should be bold.

constant BLACK  = 6;
//! The font is/should be black.
//!
//! @note
//!   This also implies @[BOLD].

constant NO_FAKE  = 256;
//! Used in @[open_font]() to specify that no fake bold or italic
//! should be attempted.

#if constant(Image.FreeType.Face)
//! FreeType 2.x font.
class FTFont
{
  constant driver = "FreeType 2";

  Thread.Mutex lock = Thread.Mutex();
  Image.FreeType.Face face;
  protected int size;
  protected int xspacing;
  protected int line_height;

  mapping(string:mixed) info()
  {
    mapping inf = face->info();
    // The upper bits are the number of named styles in a variable font.
    inf->style = m_delete( inf, "style_flags" ) & 0xffff;
    return inf;
  }

  void set_xspacing( int x )
  {
    xspacing = x;
  }

  array text_extents( string ... what )
  {
    Image.Image o = write( @what );
    return ({ o->xsize(), o->ysize() });
  }

  int height( )
  {
    if( !line_height )
    {
      object key = lock->lock();
      catch( face->set_size( 0, size ) );
      write_row( "fx1!" );
    }
    return line_height;
  }

  protected mixed do_write_char( int c )
  {
    catch{
      return face->write_char( c );
    };
    return 0;
  }

  protected Image.Image write_row( string text )
  {
    Image.Image res;
    int xp, ys;
    if( !sizeof( text ) )
      text = " ";
    array(int) tx = (array(int))text;
    array chars = map( tx, do_write_char );
    int i;

    for( i = 0; i<sizeof( chars ); i++ )
      if( !chars[i] )
	tx[ i ] = 0;
      else if( !tx[i] )
	tx[ i ] = 20;

    tx  -= ({ 0 });
    chars  -= ({ 0 });

    if( !sizeof( chars ) )
      return Image.Image(1,1);

    int oc;
    array kerning = ({});
    foreach( tx, int c  )
    {
      if( oc )
        kerning += ({ face->get_kerning( oc, c )>>6 });
      else
        kerning += ({ 0 });
      oc = c;
    }
    kerning += ({ 0 });

    int w;
    for(int i = 0; i<sizeof(chars)-1; i++ )
      w += (int)(chars[i]->advance + kerning[i+1])+xspacing;

    w += (int)(chars[-1]->img->xsize()+chars[-1]->x);
    ys = chars[0]->ascender-chars[0]->descender;
    line_height = (int)chars[0]->height;

    res = Image.Image( w, ys );

    for( int i = 0; i<sizeof( chars); i++ )
    {
      mapping c = chars[i];
      res->paste_alpha_color( c->img, ({255,255,255}),
                              xp+c->x, ys+c->descender-c->y );
      xp += (int)c->advance + kerning[i+1] + xspacing;
    }
    return res;
  }

  int advance( int character )
  {
    object key = lock->lock();
    catch( face->set_size( 0, size ) );
    mapping m = do_write_char( character );
    if( m )
      return m->advance;
  }

  Image.Image write( string ... text )
  {
    if( !sizeof( text ) )
      return Image.Image( 1,height() );

    object key = lock->lock();
    face->set_size( 0, size );

    text = map( (array(string))text, replace, "\240", "" );

    array(Image.Image) res = map( text, write_row );

    Image.Image rr = Image.Image( max(0,@res->xsize()),
				  (int)(res[0]->ysize()+
					line_height*(sizeof(res)-1)));

    int start;
    foreach( res, object r )
    {
      rr->paste_alpha_color( r, 255,255,255, 0, start );
      start += line_height;
    }
    return rr;
  }

  protected void create( Image.FreeType.Face _f, int _s, string fn )
  {
    face = _f;
    size = _s;

    // Type 1 fonts have the kerning in a separate file.
    string ext = lower_case( (fn/".")[-1] );
    if( (< "pfa", "pfb", "t1" >)[ ext ] )
      foreach( ({ "afm", "AFM", "pfm", "PFM" }), string kern_ext )
      {
        string fn2 = fn[..<sizeof(ext)] + kern_ext;
        if( file_stat( fn2 ) && !catch( face->attach_file( fn2 ) ) )
          break;
      }
  }
}
#endif

#if constant(Image.TTF)
//! FreeType 1.x font.
class TTFont
{
  constant driver = "FreeType 1";

  protected object real;
  protected int size;

  protected int translate_ttf_style( string style )
  {
    switch( lower_case( (style-"-")-" " ) )
    {
      case "roman":
      case "normal": case "regular":        return 0;
      case "italic":                        return ITALIC;
      case "oblique":                       return ITALIC;
      case "bold":                          return BOLD;
      case "bolditalic":case "italicbold":  return ITALIC|BOLD;
      case "black":                         return BLACK;
      case "blackitalic":case "italicblack":return BLACK|ITALIC;
      case "light":                         return 0;
      case "lightitalic":case "italiclight":return ITALIC;
    }
    if(has_value(lower_case(style), "oblique"))
      return ITALIC; // for now.
    return 0;
  }

  mapping(string:mixed) info()
  {
    mapping in = real->face()->names();
    in->style = translate_ttf_style( in->style );
    return in;
  }

  int height() { return size; }

  void set_xspacing( int x ) { }

  array text_extents( string ... what )
  {
    Image.Image o = write( @what );
    return ({ o->xsize(), o->ysize() });
  }

  Image.Image write( string ... what )
  {
    if( !sizeof( what ) )
      return Image.Image( 1,height() );

    what = map( (array(string))what, replace, "\240", "" );

    // cannot write "" with Image.TTF.
    what = replace( what, "", " " );

    array(Image.Image) res = map( what, real->write );

    Image.Image rr = Image.Image( max(0,@res->xsize()),
                                  abs(`+(0,@res->ysize())));

    int start = 0;
    foreach( res, object r )
    {
      rr->paste_alpha_color( r, 255,255,255, 0, (int)start );
      start += r->ysize();
    }
    return rr;
  }

  protected void create( object _r, int _s )
  {
    real = _r;
    size = _s;
    real->set_height( size );
  }
}
#endif


class Font( protected string file,
	    protected int size )
//! The abstract Font class. The @[file] is a valid font-file, or
//! @expr{"fixed"@} for the builtin font. The @[size] is in pixels, but
//! is the size of the characters to be rendered, not the height of the
//! finished image (the image is generally speaking bigger than the size
//! of the characters). Bitmap fonts, like the builtin one, have a fixed
//! size and ignore @[size].
//!
//! The file isn't opened until the font is used, so that is when an
//! error is thrown if it doesn't exist, or isn't a font.
{
  object font;
  protected object codec;

  protected int fake_bold;
  protected int fake_italic;

  protected string _sprintf(int t)
  {
    return t=='O' && sprintf("%O(%O, %d)", this_program, file, size);
  }

  protected void open_font( )
  {
    switch( file )
    {
      case "fixed":
	font = Image.Font();
	break;

      default:
	if(file_stat(file+".properties"))
	  Parser.HTML()
	    ->add_container( "encoding",
			     lambda(Parser.HTML p,
				    mapping m, string enc) {
			       codec=Charset.encoder(enc,"");
			     } )
	    ->feed( Stdio.read_file( file+".properties" ) )
	    ->read();

	if( !file_stat( file ) )
	  error("%s does not exist\n", file );

#if constant(Image.FreeType.Face)
	if(!font)
	  catch(font=FTFont(Image.FreeType.Face( file ),size,file));
#endif

#if constant(Image.TTF)
	if(!font) catch( font = TTFont( Image.TTF( file )(), size ) );
#endif
	if( !font )
        {
          // NB: Image.Font( file ) doesn't fail for other files.
          object bitmap = Image.Font();
          if( bitmap->load( file ) )
            font = bitmap;
        }

	if( !font )
	  error("%s is not a font-file in any known format\n", file );
    }
  }

  // Converts the text to the encoding in the .properties file, if any.
  protected array(string) encode( array(string) lines )
  {
    if( !codec ) return lines;
    return map( lines, lambda(string s) {
                         return codec->clear()->feed(s)->drain();
                       } );
  }

  protected Image.Image post_process( Image.Image rr )
  {
    if( fake_bold > 0 )
    {
      object r2 = Image.Image( rr->xsize()+fake_bold+2, rr->ysize() );
      object r3 = rr*0.5;
      for( int i = 0; i<=fake_bold; i++ )
	for( int j = 0; j<=fake_bold; j++ )
	  r2->paste_alpha_color( r3,  255, 255, 255, i, j-2 );
        rr = r2->paste_alpha_color( rr, 255,255,255, 1, -1 );
    }

    // FIXME: Should skewx line-by-line.
    // Easily fixed in write().
    if( fake_italic )
      rr = rr->skewx( -(rr->ysize()/3), Image.Color.black );

    return rr;
  }


  void set_fake_bold( int fb )
  //! The amount of 'boldness' that should be added to the font when
  //! text is rendered. @expr{0@} (zero) turns it off.
  {
    fake_bold = fb;
  }

  void set_fake_italic( int(0..1) fi )
  //! If true, make the font italic by slanting the rendered text.
  {
    fake_italic = fi;
  }

  array(int) text_extents( string ... lines )
  //! Returns @expr{({ xsize, ysize })@} of the image that will result if
  //! @[lines] is sent as the argument to @[write].
  {
    if(!font) open_font();
    if( fake_bold || fake_italic )
    {
      Image.Image i = write( @lines );
      return ({ i->xsize(), i->ysize() });
    }
    return font->text_extents( @encode( lines ) );
  }

  mapping info()
  //! Returns some information about the font.
  //!
  //! @returns
  //!   @mapping
  //!     @member string "file"
  //!       Filename specified when the font was opened.
  //!     @member int "size"
  //!       Size specified when the font was opened.
  //!     @member string "driver"
  //!       What renders the font: @expr{"FreeType 2"@},
  //!       @expr{"FreeType 1"@} or @expr{"bitmap"@}.
  //!     @member string "family"
  //!       Family name. This is the filename for bitmap fonts.
  //!     @member int "line-height"
  //!       The height of a line in pixels.
  //!     @member int "style"
  //!       Bitwise or of the style flags, i.e. @[ITALIC] and @[BOLD].
  //!       Not included for bitmap fonts.
  //!   @endmapping
  //!
  //!   There may be more members, depending on the driver. See
  //!   @[Image.FreeType.Face.info] and @[Image.TTF].
  {
    if( !font) open_font();
    return ([
      "file":file,
      "size":size,
      "driver":(font->driver||"bitmap"),
      "family":file,
      "line-height":font->height(),
    ]) | (font->info ? font->info() : ([]));
  }


  Image.Image write( string ... line )
  //! Render the text strings sent as @[line] as an alpha-channel image,
  //! i.e. white text on black background. Each string becomes a line of
  //! its own.
  {
    if(!font) open_font();
    return post_process( font->write( @encode( line ) ) );
  }
}

protected mapping fontlist = ([]);
protected array font_dirs = ({});

protected void rescan_fontlist()
{
  fontlist = ([]);
  foreach( font_dirs, string f )
  {
    catch {
    // Do not recurse.
      foreach( get_dir( f ), string fn )
	catch
	{
	  Font f = Font( f+"/"+fn, 10 );
	  if( mapping n = f->info() )
	  {
	    if( !fontlist[ n->family ] )
	      fontlist[ n->family ]  = ({});

	    fontlist[ n->family ] += ({
	      ([ "style":n->style,
		 "file":n->file,
		 "info":n
	      ]),
	    });
	  }
	};
    };
  }
}

// How different a font style is from the wanted one. Zero is no
// difference. The slant is more important than the weight, and a too
// heavy font is better than a too light one.
protected int style_difference( int style, int wanted )
{
  int weight( int s ) { return (s & BLACK) == BLACK ? 2 : !!(s & BOLD); };
  int diff = weight( style ) - weight( wanted );
  return ((style ^ wanted) & ITALIC ? 4 : 0) +
    (diff < 0 ? 1 - 2*diff : 2*diff);
}

Font|zero open_font( string fontname, int size, int flags, int|void force )
//! Find a suitable font in the directories specified with
//! @[set_font_dirs].
//!
//! @param fontname
//!   The human-readable name of the font, i.e. the font family. Case and
//!   spaces are ignored. If there is no such family, one that starts
//!   with @[fontname] is used.
//!
//! @param size
//!   The size in pixels. See @[Font].
//!
//! @param flags
//!   A bitwise or of 0 or more of @[ITALIC], @[BOLD], @[BLACK] and
//!   @[NO_FAKE]. If the family doesn't have the style, the closest one
//!   is used, e.g. bold instead of black. It is then made bold or
//!   italic when the text is rendered, if needed, unless @[NO_FAKE] is
//!   given.
//!
//! @param force
//!   If true, a font is always returned (defaulting to arial or the pike
//!   builtin font), even if no suitable font is found.
//!
//! @returns
//!   The font, or @expr{0@} (zero) if no font is found and @[force]
//!   isn't true.
//!
//! @seealso
//!   @[list_fonts], @[set_font_dirs]
{
  mapping res;
  int best;     // Zero is a perfect match.
  fontname = lower_case( fontname )-" ";

  foreach( ({ equal, has_prefix }), function cmpf )
  {
    if( res )
      break;
    foreach( indices( fontlist ), string fl )
      if( cmpf( lower_case( fl-" " ), fontname ) ) // match.
	foreach( fontlist[fl], mapping m )
	{
          int diff = style_difference( m->style, flags );
          if( !diff )
            return Font( m->file, size );
          if( !res || diff < best )
          {
            best = diff;
            res = m;
          }
        }
  }

  if( res )
  {
    Font f = Font( res->file, size );
    if( !(flags & NO_FAKE) )
    {
      if( (flags & BLACK) && !(res->style&BLACK) )
	f->set_fake_bold( (flags & BLACK) - 1 );
      if( (flags&ITALIC) && !(res->style&ITALIC) )
	f->set_fake_italic( 1 );
    }
    return f;
  }

  if( !force )
    return 0;

  if( !(< "arial", "fixed" >)[fontname] )
    return open_font( "arial", size, flags, 1 );

  return Font( "fixed", size );
}

mapping(string:array(mapping(string:mixed))) list_fonts( )
//! Returns a list of all the fonts found in the font directories.
//!
//! @returns
//!   A mapping from font family to an array with a mapping for each font
//!   in it:
//!   @mapping
//!     @member int "style"
//!       Bitwise or of the style flags, i.e. @[ITALIC] and @[BOLD].
//!       Zero for bitmap fonts.
//!     @member string "file"
//!       The font file.
//!     @member mapping "info"
//!       The result from @[Font.info] for the font.
//!   @endmapping
//!
//! @seealso
//!   @[set_font_dirs], @[open_font]
{
  return copy_value( fontlist );
}

void set_font_dirs( array(string) directories )
//! Set the directories where fonts can be found, and scan them for
//! fonts. They replace the previous ones, including the default
//! directories, which depend on the system. Subdirectories aren't
//! searched.
//!
//! @seealso
//!   @[list_fonts], @[open_font]
{
  font_dirs = directories;
  rescan_fontlist();
}


protected void create()
{
#ifdef __NT__
  string root = getenv("SystemRoot");
  if(root)
    root = replace(root, "\\", "/");
  else if(file_stat("C:/WINDOWS/"))
    root = "C:/WINDOWS/";
  else if(file_stat("C:/WINNT/"))
    root = "C:/WINNT/";

  if(root)
    set_font_dirs( ({ combine_path(root, "fonts/")}) );
#else
  array dirs = ({});
  foreach( ({"/usr/openwin/lib/X11/fonts/TrueType/",
	     "/c/windows/fonts","/c/winnt/fonts",
	     "/usr/X11R6/lib/X11/fonts/truetype" }), string d )
    if( file_stat( d ) )
      dirs += ({d});
  if( sizeof( dirs ) )
    set_font_dirs( dirs );
#endif
}
