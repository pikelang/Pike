#pike __REAL_VERSION__

//! Terminal-aware line-based input.
//!
//! @example
//!   // Get a Readline object connected to Stdio.stdin/Stdio.stdout.
//!   Stdio.Readline readline = Stdio.Readline();
//!
//!   // Enable history.
//!   string|zero history_dump = Stdio.read_file(history_file);
//!   if (history_dump) {
//!     readline->enable_history(history_dump/"\n");
//!   } else {
//!     readline->enable_history(512);	// 512 lines of history.
//!   }
//!
//!   // Add a completion handler.
//!   readline->get_input_controller()->bind("\t", handle_completions);
//!
//!   // Output some message.
//!   readline->message("Welcome to some application.\n");
//!
//!   // Set a prompt.
//!   readline->set_prompt("> ");
//!
//!   // Read some input.
//!   string|zero command = readline->read();
//!
//!   // Save the history.
//!   Stdio.write_file(history_file, readline->get_history()->encode());
//!
//! If the input isn't a terminal, e.g. if it's a file or a pipe, lines are
//! read without any editing.
//!
//! @note
//!   The object isn't freed until the program exits, even if there are no
//!   other references to it. Use @[destruct()] to restore the settings of the
//!   terminal earlier.
//!
//! @seealso
//!   @[enable_history()], @[get_history()], @[get_input_controller()],
//!   @[message()], @[read()], @[set_prompt()]

//! Handles output to the terminal: text, attributes and cursor movement.
//!
//! Text is converted to the charset of the terminal if the output file
//! supports it, like @[Stdio.FILE] does. The charset is then detected from
//! the environment, see @[Stdio.FILE()->set_charset()]. Other files are
//! given the text as it is.
//!
//! @note
//!   All characters are assumed to be one column wide.
//!
//! @seealso
//!   @[get_output_controller()], @[InputController]
class OutputController
{
  private .File outfd;
  private .Terminfo.TermMachine term;
  private int xpos = 0, columns = 0;
  private mapping oldattrs = 0;

#define BLINK     1
#define BOLD      2
#define DIM       4
#define REVERSE   8
#define ITALIC    16
#define STANDOUT  32
#define UNDERLINE 64

  private int selected_attributes = 0, needed_attributes = 0;
  private int active_attributes = 0;

  protected int low_attribute_mask(array(string) atts)
  {
    return `|(0, @rows(([
      "blink":BLINK,
      "bold":BOLD,
      "dim":DIM,
      "reverse":REVERSE,
      "italic":ITALIC,
      "standout":STANDOUT,
      "underline":UNDERLINE
    ]), atts));
  }

  protected void low_set_attributes(int mask, int val, int|void temp)
  {
    int remv = mask & selected_attributes & ~val;
    string s = "";

    if(remv & 15) {
      s += term->put("me")||"";
      needed_attributes |= selected_attributes;
      active_attributes = 0;
    }
    if(temp) {
      needed_attributes |= remv;
    } else {
      selected_attributes &= ~remv;
      needed_attributes &= ~remv;
    }
    active_attributes &= ~remv;
    for(int i=0; remv; i++)
      if(remv & (1<<i)) {
	string cap = ({0,0,0,0,"ZR","se","ue"})[i];
	if(cap && (cap = term->put(cap)))
	  s += cap;
	remv &= ~(1<<i);
      }
    if(sizeof(s))
      outfd->write(s);
    int add = mask & val & ~selected_attributes;
    selected_attributes |= add;
    needed_attributes |= add;
  }

  protected void low_disable_attributes()
  {
    low_set_attributes(active_attributes, 0, 1);
  }

  protected void low_enable_attributes()
  {
    int i, add = needed_attributes;
    string s = "";

    needed_attributes &= ~add;
    for(i=0; add; i++)
      if(add & (1<<i)) {
	string cap = ({"mb","md","mh","mr","ZH","so","us"})[i];
	if(cap && (cap = term->put(cap))) {
	  s += cap;
          active_attributes |= 1<<i;
	}
	add &= ~(1<<i);
      }
    if(sizeof(s))
      outfd->write(s);
  }

  //! Set the provided attributes to on for text written after this.
  //!
  //! @param atts
  //!   One or more of @expr{"blink"@}, @expr{"bold"@}, @expr{"dim"@},
  //!   @expr{"reverse"@}, @expr{"italic"@}, @expr{"standout"@} and
  //!   @expr{"underline"@}. Others are ignored, as are those that the
  //!   terminal doesn't support.
  void turn_on(string ... atts)
  {
    low_set_attributes(low_attribute_mask(atts), ~0);
  }

  //! Set the provided attributes to off for text written after this.
  //!
  //! @param atts
  //!   One or more of @expr{"blink"@}, @expr{"bold"@}, @expr{"dim"@},
  //!   @expr{"reverse"@}, @expr{"italic"@}, @expr{"standout"@} and
  //!   @expr{"underline"@}. Others are ignored, as are those that the
  //!   terminal doesn't support.
  void turn_off(string ... atts)
  {
    low_set_attributes(low_attribute_mask(atts), 0);
  }

  //! Restore the terminal settings for output that @[enable()] changed.
  void disable()
  {
    catch{
      if(oldattrs)
	outfd->tcsetattr((["OPOST":0,"ONLCR":0,"OCRNL":0,
			   "OLCUC":0,"OFILL":0,"OFDEL":0,
			   "ONLRET":0,"ONOCR":0])&oldattrs);
      else
	outfd->tcsetattr((["OPOST":1]));
    };
  }

  //! Prepare the terminal for output from this class, by turning off its own
  //! processing of the output if possible. Other output will then need
  //! @expr{"\r\n"@} instead of @expr{"\n"@}.
  //!
  //! @seealso
  //!   @[disable()]
  void enable()
  {
    if(term->put("cr") && term->put("do"))
      catch { outfd->tcsetattr((["OPOST":0])); };
    else
      catch { outfd->tcsetattr((["OPOST":1,"ONLCR":1,"OCRNL":0,"OLCUC":0,
				 "OFILL":1,"OFDEL":0,"ONLRET":0,"ONOCR":0]));};
  }

  protected void _destruct()
  {
    disable();
  }

  //! Check and return the terminal width.
  //!
  //! @note
  //!   In Pike 7.4 and earlier this function returned @expr{void@}.
  //!
  //! @seealso
  //!   @[get_number_of_columns]
  int check_columns()
  {
    catch {
      int c = outfd->tcgetattr()->columns;
      if(c)
	columns = c;
    };
    if(!columns)
      columns = term->tgetnum("co") || 80;
    return columns;
  }

  //! Returns the width of the terminal.
  //! @note
  //!   Does not check the width of the terminal.
  //! @seealso
  //!   @[check_columns]
  int get_number_of_columns()
  {
    return columns;
  }

  protected string escapify(string s, void|int hide)
  {
#if 1
    s=replace(s,
	      ({
		"\000","\001","\002","\003","\004","\005","\006","\007",
		  "\010","\011","\012","\013","\014","\015","\016","\017",
		  "\020","\021","\022","\023","\024","\025","\026","\027",
		  "\030","\031","\032","\033","\034","\035","\036","\037",
		  "\177",
		  "\200","\201","\202","\203","\204","\205","\206","\207",
		  "\210","\211","\212","\213","\214","\215","\216","\217",
		  "\220","\221","\222","\223","\224","\225","\226","\227",
		  "\230","\231","\232","\233","\234","\235","\236","\237",
		  }),
	      ({
		"^@","^A","^B","^C","^D","^E","^F","^G",
		  "^H","^I","^J","^K","^L","^M","^N","^O",
		  "^P","^Q","^R","^S","^T","^U","^V","^W",
		  "^X","^Y","^Z","^[","^\\","^]","^^","^_",
		  "^?",
		  "~@","~A","~B","~C","~D","~E","~F","~G",
		  "~H","~I","~J","~K","~L","~M","~N","~O",
		  "~P","~Q","~R","~S","~T","~U","~V","~W",
		  "~X","~Y","~Z","~[","~\\","~]","~^","~_",
		  }));
    return hide ? "*"*sizeof(s) : s;
#else

  for(int i=0; i<sizeof(s); i++)
      if(s[i]<' ')
	s = s[..i-1]+sprintf("^%c", s[i]+'@')+s[i+1..];
      else if(s[i]==127)
	s = s[..i-1]+"^?"+s[i+1..];
      else if(s[i]>=128 && s[i]<160)
	s = s[..i-1]+sprintf("~%c", s[i]-128+'@')+s[i+1..];
    return s;
#endif
  }


  protected int width(string s)
  {
    return sizeof(s);
  }

  protected int escapified_width(string s)
  {
    return width(escapify(s));
  }

  // FIXME: Ought to buffer output.
  // FIXME: Ought to support nonblocking output.

  //! Write a string that has no control characters. Long strings continue on
  //! the next line.
  //!
  //! @param s
  //!   The string to write.
  //! @param word_break
  //!   If this is @expr{1@}, lines are broken at spaces when possible.
  //!
  //! @seealso
  //!   @[write()]
  void low_write(string s, void|int word_break)
  {
    int n = width(s);
    if(!n)
      return;

    if(needed_attributes)
      low_enable_attributes();

//    werror("low_write(%O)\n",s);

    if(word_break)
    {
      while(xpos+n>=columns)
      {
	int l = columns-xpos;
	string line=s[..l-1];
	int spos=search(reverse(line)," ");
	if(spos==-1)
	{
	  outfd->write(line);
	  xpos+=l;
	}else{
	  l=sizeof(line)-spos;
	  outfd->write(line[..l-2]);
	  xpos+=l-1;
	}
	s=s[l..];
	n-=l;
	if(xpos<columns || !term->tgetflag("am"))
	  outfd->write((term->put("cr")||"")+(term->put("do")||"\n"));
	xpos = 0;
      }
    }else{
      while(xpos+n>=columns)
      {
	int l = columns-xpos;
	outfd->write(s[..l-1]);
	s=s[l..];
	n-=l;
	xpos = 0;
	if(!term->tgetflag("am"))
	  outfd->write((term->put("cr")||"")+(term->put("do")||"\n"));
      }
    }
    string le;
    if(n>0) {
      outfd->write(s);
      xpos += n;
    } else if(xpos==0 && term->tgetflag("am") && (le=term->put("le")))
      outfd->write(" "+le);
  }

  //! Write a string. Control characters are shown in a readable form, e.g.
  //! @expr{"^A"@} for @expr{"\1"@}. Use @[newline()] to start a new line.
  //!
  //! @param s
  //!   The string to write.
  //! @param word_break
  //!   If this is @expr{1@}, lines are broken at spaces when possible.
  //! @param hide
  //!   If this is @expr{1@}, a @expr{"*"@} is written for each character.
  void write(string s,void|int word_break,void|int hide)
  {
    low_write(escapify(s,hide),word_break);
  }

  //! Move the cursor down @[n] lines.
  void low_move_downward(int n)
  {
    if(n<=0)
      return;
    if(active_attributes && !term->tgetflag("ms"))
      low_disable_attributes();
    outfd->write(term->put("DO", n) || (term->put("do")||"")*n);
  }

  //! Move the cursor up @[n] lines.
  void low_move_upward(int n)
  {
    if(n<=0)
      return;
    if(active_attributes && !term->tgetflag("ms"))
      low_disable_attributes();
    outfd->write(term->put("UP", n) || (term->put("up")||"")*n);
  }

  //! Move the cursor forward @[n] columns, continuing on the next line if
  //! needed.
  void low_move_forward(int n)
  {
    if(n<=0)
      return;
    if(active_attributes && !term->tgetflag("ms"))
      low_disable_attributes();
    if(xpos+n<columns) {
      outfd->write(term->put("RI", n) ||
		   (term->put("nd")||term->put("ri")||"")*n);
      xpos += n;
    } else {
      int l = (xpos+n)/columns;
      low_move_downward(l);
      n -= l*columns;
      if(n<0)
	low_move_backward(-n);
      else if(n>0)
	low_move_forward(n);
    }
  }

  //! Move the cursor backward @[n] columns, continuing on the previous line
  //! if needed.
  void low_move_backward(int n)
  {
    if(n<=0)
      return;
    if(active_attributes && !term->tgetflag("ms"))
      low_disable_attributes();
    if(xpos-n>=0) {
      outfd->write(term->put("LE", n) || (term->put("le")||term->put("kb")||"\10")*n);
      xpos -= n;
    } else {
      int l = 1+(n-xpos-1)/columns;
      low_move_upward(l);
      n -= l*columns;
      if(n<0)
	low_move_forward(-n);
      else if(n>0)
	low_move_backward(n);
    }
  }

  //! Erase @[n] characters from the cursor and forward, without moving the
  //! cursor.
  void low_erase(int n)
  {
    string e = term->put("ec", n);
    if(active_attributes && !term->tgetflag("ms"))
      low_disable_attributes();
    if (e)
      outfd->write(e);
    else
    {
      low_write(" "*n);
      low_move_backward(n);
    }
  }

  //! Move the cursor forward past the string @[s], which has been written
  //! there with @[write()].
  void move_forward(string s)
  {
    low_move_forward(escapified_width(s));
  }

  //! Move the cursor backward to the start of the string @[s], which has been
  //! written before it with @[write()].
  void move_backward(string s)
  {
    low_move_backward(escapified_width(s));
  }

  //! Erase the string @[s], which has been written after the cursor with
  //! @[write()].
  void erase(string s)
  {
    low_erase(escapified_width(s));
  }

  //! Move the cursor to the start of the next line.
  void newline()
  {
    string cr = term->put("cr");
    // NOTE: Use "sf" in preference to "do" since "do" for "xterm" on HPUX
    //       is "\33[B", which doesn't scroll when at the last line.
    string down = term->put("sf") || term->put("do");
    if(active_attributes && !term->tgetflag("ms"))
      low_disable_attributes();
    if(cr && down)
      outfd->write(cr+down);
    else
      // In this case we have ONLCR (hopefully)
      outfd->write("\n");
    xpos = 0;
  }

  //! Move the cursor to the beginning of the line on the screen.
  void bol()
  {
    if(active_attributes && !term->tgetflag("ms"))
      low_disable_attributes();
    outfd->write(term->put("cr")||"");
    xpos = 0;
  }

  //! Clear the screen, and move the cursor to the top left corner.
  //!
  //! @param partial
  //!   If this is @expr{1@}, only what is after the cursor is cleared, and the
  //!   cursor isn't moved.
  void clear(int|void partial)
  {
    string s;
    if(active_attributes)
      low_disable_attributes();
    if(!partial && (s = term->put("cl"))) {
      outfd->write(s);
      xpos = 0;
      return;
    }
    if(!partial) {
      outfd->write(term->put("ho")||term->put("cm", 0, 0)||"");
      xpos = 0;
    }
    outfd->write(term->put("cd")||"");
  }

  //! Sound the bell of the terminal, if it has one.
  void beep()
  {
    outfd->write(term->put("bl")||"");
  }

  //! Returns the name of the charset that the output is converted to, e.g.
  //! @expr{"utf8"@}, or @expr{0@} if the output file doesn't handle charsets.
  //!
  //! @seealso
  //!   @[Stdio.FILE()->get_charset()]
  string|zero get_charset()
  {
    return outfd->get_charset && outfd->get_charset();
  }

  //! @param _outfd
  //!   The file to write to. Defaults to standard output. If it can convert
  //!   charsets, its charset is set from the environment.
  //! @param _term
  //!   The type of the terminal, as a name or an object. Defaults to the
  //!   result of @[Stdio.Terminfo.getTerm()].
  protected void create(.File|void _outfd,
                        .Terminfo.TermMachine|string|void _term)
  {
    outfd = _outfd || Stdio.FILE( "stdout", "w" );
    if( outfd->set_charset )
       outfd->set_charset( 0 ); // autodetect

    term = objectp(_term)? _term : .Terminfo.getTerm(_term);
    catch { oldattrs = outfd->tcgetattr(); };
    check_columns();
  }
}

//! Reads keys from the terminal, and calls the functions that are bound to
//! them.
//!
//! The default input file converts the input from the charset of the
//! terminal, which is detected from the environment, see
//! @[Stdio.FILE()->set_charset()]. If another input file is used, its
//! charset has to be set by the caller.
//!
//! @note
//!   Characters that aren't bound to a function are ignored.
//!   Those above 255 can be handled with @[set_wide_binding()].
//!
//! @seealso
//!   @[get_input_controller()], @[OutputController]
class InputController
{
  private object infd, term;
  private int enabled = -1;
  private function(:int)|zero close_callback = 0;
  private string prefix="";
  private mapping(int:function|mapping(string:function)) bindings=([]);
  private function|zero grab_binding = 0;
  private mapping|zero oldattrs = 0;

  private function|zero wide_binding = 0;
  private object|zero decoder;
  private string|zero decoder_charset;

  //! Set to @expr{1@} if the terminal can't be controlled, e.g. because the
  //! input is a file or a pipe. No editing is then possible.
  int dumb=0;

  protected void _destruct()
  {
    catch{ infd->set_blocking(); };
    if(dumb)
      return;
    catch{ infd->tcsetattr((["ECHO":1,"ICANON":1])); };
    catch{ if(oldattrs) infd->tcsetattr((["ECHO":0,"ICANON":0,"VEOF":0,
					  "VEOL":0,"VLNEXT":0])&oldattrs); };
  }

  private string process_input(string s)
  {
    int i;

    for (i=0; i<sizeof(s); i++)
    {
      if (!enabled)
	return s[i..];
      function|mapping(string:function) b = grab_binding || bindings[s[i]];
      if (!b && s[i] > 255)
        b = wide_binding;
      grab_binding = 0;
      if (!b)
	/* do nothing */;
      else if(mappingp(b)) {
	int ml = 0, l = sizeof(s)-i;
	string m;
	foreach (indices(b), string k)
	{
	  if (sizeof(k)>l && k[..l-1]==s[i..])
	    /* Valid prefix, need more data */
	    return s[i..];
	  else if (sizeof(k) > ml && s[i..i+sizeof(k)-1] == k)
	  {
	    /* New longest match found */
	    ml = sizeof(m = k);
	  }
	}
	if (ml)
	{
	  i += ml-1;
	  b[m](m);
	}
      } else
	([function]b)(s[i..i]);
    }
    return "";
  }

  // Stdio.FILE only decodes the charset in read(), and not in callbacks.
  private string decode(string s)
  {
    string|zero charset = infd->get_charset && infd->get_charset();
    if (!charset || (< "iso88591", "iso-8859-1", "ascii" >)[charset])
      return s;
    if (charset != decoder_charset)
    {
      decoder = Pike.Lazy.Charset.decoder(charset);
      decoder_charset = charset;
    }
    return decoder->feed(s)->drain();
  }

  private void read_cb(mixed _, string s)
  {
    if (!s || s=="")
      return;
    s = decode(s);
    if (sizeof(prefix))
    {
      s = prefix+s;
      prefix = "";
    }
    prefix = process_input(s);
  }

  private void close_cb()
  {
    if (close_callback && close_callback())
      return;
    destruct(this);
  }

  private int set_enabled(int e)
  {
    if (e != enabled)
    {
      enabled = e;
      if (enabled)
      {
	string oldprefix = prefix;
	prefix = "";
	prefix = process_input(oldprefix);
	if ((!infd->set_read_callback || !infd->set_close_callback) &&
	    infd->set_nonblocking)
	  infd->set_nonblocking( read_cb, 0, close_cb );
	else {
	  // Avoid messing with the write callback if possible.
	  infd->set_read_callback( read_cb );
	  infd->set_close_callback( close_cb );
	}
      }
      else if ((!infd->set_read_callback || !infd->set_close_callback) &&
	       infd->set_blocking)
	infd->set_blocking();
      else {
	// Avoid messing with the write callback if possible.
	infd->set_read_callback(0);
	infd->set_close_callback(0);
      }
      return !enabled;
    }
    else
      return enabled;
  }

  //! Returns @expr{1@} if input is being handled, and otherwise @expr{0@}.
  int isenabled()
  {
    return enabled;
  }

  //! Start handling input with callbacks from the backend.
  //!
  //! @param e
  //!   If this is @expr{0@}, input is stopped instead, like with @[disable()].
  //!
  //! @returns
  //!   Returns @expr{1@} if input was already enabled, and otherwise @expr{0@}.
  //!
  //! @seealso
  //!   @[disable()], @[run_blocking()]
  int enable(int ... e)
  {
    if (sizeof(e))
      return set_enabled(!!e[0]);
    else
      return set_enabled(1);
  }

  //! Stop handling input. This also makes @[run_blocking()] return. Input
  //! that has already been read is kept until input is enabled again.
  //!
  //! @returns
  //!   Returns @expr{1@} if input was enabled before, and otherwise @expr{0@}.
  //!
  //! @seealso
  //!   @[enable()]
  int disable()
  {
    return set_enabled(0);
  }

  //! Read and handle input until @[disable()] is called, which has to be done
  //! by a function that is bound to a key.
  //!
  //! @returns
  //!   Returns @expr{0@} after a call to @[disable()], and @expr{-1@} at the
  //!   end of the input or after a read error.
  int run_blocking()
  {
    disable();
    string data = prefix;
    prefix = "";
    enabled = 1;
    for (;;)
    {
      prefix = process_input(data);
      if (!enabled)
	return 0;
      string|zero new_data = infd->read(1024, 1);
      if(!new_data || !sizeof(new_data)) {
        // End of file or error. Forget any incomplete key sequence.
        prefix = "";
        disable();
	return -1;
      }
      data = prefix+new_data;
      prefix = "";
    }
  }

  //! Set a function to call when the input is closed while input is handled by
  //! the backend, i.e. after @[enable()].
  //!
  //! @param ccb
  //!   This object is destructed if the function returns @expr{0@}, or if there
  //!   is no function.
  void set_close_callback(function (:int) ccb)
  {
    close_callback = ccb;
  }

  //! Removes all bindings.
  void nullbindings()
  {
    bindings = ([]);
    wide_binding = 0;
  }

  //! Set the function to call for characters above 255 that aren't bound.
  //!
  //! @param f
  //!   The function, which gets the character as a string, or @expr{0@} to
  //!   ignore such characters.
  void set_wide_binding(function|zero f)
  {
    wide_binding = f;
  }

  //! Call @[g] for the next character, instead of the function that it is
  //! bound to. The argument is the character as a string.
  void grabnextkey(function g)
  {
    if(functionp(g))
      grab_binding = g;
  }

  //! Bind a function to a key.
  //!
  //! @param str
  //!   The characters that the key sends. Use @[bind()] for keys written in a
  //!   readable form.
  //! @param f
  //!   The function to call when the key is pressed. It gets @[str] as its
  //!   argument. Use @expr{0@} to remove the binding.
  //!
  //! @returns
  //!   Returns the function that the key was bound to before, if any.
  //!
  //! @note
  //!   If some binding starts with the characters of another one, nothing is
  //!   called for the shorter one until the next character is received.
  //!
  //! @seealso
  //!   @[unbindstr()], @[getbindingstr()], @[bind()], @[bindtc()]
  function|zero bindstr(string str, function|zero f)
  {
    function|zero oldf = 0;
    if (mappingp(f))
      f = 0; // Paranoia
    switch (sizeof(str||""))
    {
    case 0:
      break;
    case 1:
      if (mappingp(bindings[str[0]]))
      {
	oldf = m_delete(bindings[str[0]], str);
	if (f)
	  bindings[str[0]][str] = f;
      } else {
	oldf = m_delete(bindings, str[0]);
	if (f)
	  bindings[str[0]] = f;
      }
      break;
    default:
      if (mappingp(bindings[str[0]]))
	oldf = bindings[str[0]][str];
      else
	bindings[str[0]] =
	  bindings[str[0]]? ([str[0..0]:bindings[str[0]]]) : ([]);
      if (f)
	bindings[str[0]][str] = f;
      else {
	m_delete(bindings[str[0]], str);
	if (!sizeof(bindings[str[0]]))
	  m_delete(bindings, str[0]);
	else if(sizeof(bindings[str[0]])==1 && bindings[str[0]][str[0..0]])
	  bindings[str[0]] = bindings[str[0]][str[0..0]];
      }
      break;
    }
    return oldf;
  }

  //! Remove the binding for a key.
  //!
  //! @returns
  //!   Returns the function that it was bound to, if any.
  //!
  //! @seealso
  //!   @[bindstr()]
  function|zero unbindstr(string str)
  {
    return bindstr(str, 0);
  }

  //! Returns the function that a key is bound to, or @expr{0@}.
  //!
  //! @seealso
  //!   @[bindstr()]
  function|zero getbindingstr(string str)
  {
    switch (sizeof(str||""))
    {
    case 0:
      return 0;
    case 1:
      return mappingp(bindings[str[0]])?
	bindings[str[0]][str] : bindings[str[0]];
    default:
      return mappingp(bindings[str[0]]) && bindings[str[0]][str];
    }
  }

  //! Bind a function to a key given by its termcap or terminfo name.
  //!
  //! @param cap
  //!   The name, e.g. @expr{"ku"@} or @expr{"kcuu1"@} for the up arrow. Nothing
  //!   happens if the terminal doesn't have the key.
  //! @param f
  //!   The function to call when the key is pressed.
  //!
  //! @returns
  //!   Returns the function that the key was bound to before, if any.
  //!
  //! @seealso
  //!   @[unbindtc()], @[getbindingtc()], @[bindstr()]
  function|zero bindtc(string cap, function f)
  {
    return bindstr(term->tgetstr(cap), f);
  }

  //! Remove the binding for a key given by its termcap or terminfo name.
  //!
  //! @returns
  //!   Returns the function that it was bound to, if any.
  //!
  //! @seealso
  //!   @[bindtc()]
  function|zero unbindtc(string cap)
  {
    return unbindstr(term->tgetstr(cap));
  }

  //! Returns the function that a key given by its termcap or terminfo name is
  //! bound to, or @expr{0@}.
  //!
  //! @seealso
  //!   @[bindtc()]
  function|zero getbindingtc(string cap)
  {
    return getbindingstr(term->tgetstr(cap));
  }

  //! Convert a key from a readable form to the characters that it sends.
  //!
  //! @param k
  //!   A string where the following have a special meaning:
  //!   @dl
  //!     @item @expr{^@}@i{c@}
  //!       A control character, e.g. @expr{^A@} for Ctrl-A. Only upper case
  //!       letters can be used. @expr{^[@} is escape and @expr{^?@} is delete.
  //!     @item @expr{\e@}, @expr{\E@}
  //!       Escape.
  //!     @item @expr{\n@}, @expr{\r@}, @expr{\t@}, @expr{\b@}, @expr{\f@}
  //!       The same as in Pike strings.
  //!     @item @expr{\@}@i{digits@}
  //!       The character with this octal number.
  //!     @item @expr{\@}@i{c@}
  //!       The character @i{c@} itself, for other characters.
  //!     @item @expr{\!@}@i{name@}
  //!       The key with this termcap or terminfo name, e.g. @expr{\!ku@} for
  //!       the up arrow. Nothing else can be in the string, except @expr{^[@}
  //!       first.
  //!   @enddl
  //!   Note that each backslash has to be doubled in a Pike string literal.
  //!
  //! @returns
  //!   Returns the characters, or @expr{0@} if the terminal doesn't have the
  //!   key.
  string parsekey(string k)
  {
    if (k[..1]=="\\!")
      k = term->tgetstr(k[2..]);
    else if (k[..3]=="^[\\!") {
      // Kludge for symbolic meta in bind table.
      if (k = term->tgetstr(k[4..]))
	k = "\033" + k;
    } else for(int i=0; i<sizeof(k); i++)
      switch(k[i])
      {
      case '\\':
	if(i<sizeof(k)-1)
	  switch(k[i+1]) {
	  case '0':
	  case '1':
	  case '2':
	  case '3':
	  case '4':
	  case '5':
	  case '6':
	  case '7':
	    int n, l;
	    if (2<sscanf(k[i+1..], "%o%n", n, l))
	    {
	      n = k[i+1]-'0';
	      l = 1;
	    }
	    k = k[..i-1]+sprintf("%c", n)+k[i+1+l..];
	    break;
	  case 'e':
	  case 'E':
	    k = k[..i-1]+"\033"+k[i+2..];
	    break;
	  case 'n':
	    k = k[..i-1]+"\n"+k[i+2..];
	    break;
	  case 'r':
	    k = k[..i-1]+"\r"+k[i+2..];
	    break;
	  case 't':
	    k = k[..i-1]+"\t"+k[i+2..];
	    break;
	  case 'b':
	    k = k[..i-1]+"\b"+k[i+2..];
	    break;
	  case 'f':
	    k = k[..i-1]+"\f"+k[i+2..];
	    break;
	  default:
	    k = k[..i-1]+k[i+1..];
	    break;
	  }
	break;
      case '^':
	if(i<sizeof(k)-1 && k[i+1]>='?' && k[i+1]<='_')
	  k = k[..i-1]+(k[i+1]=='?'? "\177":sprintf("%c",k[i+1]-'@'))+k[i+2..];
	break;
      }
    return k;
  }

  //! Bind a function to a key.
  //!
  //! @param k
  //!   The key, e.g. @expr{"^A"@} for Ctrl-A or @expr{"^[x"@} for escape
  //!   followed by x. See @[parsekey()] for the format.
  //! @param f
  //!   The function to call when the key is pressed. It gets the characters of
  //!   the key as its argument.
  //!
  //! @returns
  //!   Returns the function that the key was bound to before, if any.
  //!
  //! @seealso
  //!   @[unbind()], @[getbinding()], @[parsekey()], @[bindstr()]
  function|zero bind(string k, function f)
  {
    return bindstr(parsekey(k), f);
  }

  //! Remove the binding for a key. See @[parsekey()] for the format of @[k].
  //!
  //! @returns
  //!   Returns the function that it was bound to, if any.
  //!
  //! @seealso
  //!   @[bind()]
  function|zero unbind(string k)
  {
    return unbindstr(parsekey(k));
  }

  //! Returns the function that a key is bound to, or @expr{0@}.
  //!
  //! @param k
  //!   The key. See @[parsekey()] for the format.
  //! @param cap
  //!   Not used.
  //!
  //! @seealso
  //!   @[bind()]
  function|zero getbinding(string k, string|void cap)
  {
    return getbindingstr(parsekey(k));
  }

  //! Returns all bindings, with the characters of the keys as indices.
  mapping(string:function) getbindings()
  {
    mapping(int:function) bb = bindings-Array.filter(bindings, mappingp);
    return `|(mkmapping(Array.map(indices(bb), lambda(int n) {
						 return sprintf("%c", n);
					       }), values(bb)),
	      @Array.filter(values(bindings), mappingp));
  }

  //! @param _infd
  //!   The file to read from. Defaults to standard input.
  //! @param _term
  //!   The type of the terminal, as a name or an object. Defaults to the
  //!   result of @[Stdio.Terminfo.getTerm()].
  protected void create(object|void _infd, object|string|void _term)
  {
    infd = _infd;
    if( !_infd )
    {
      infd = Stdio.FILE( "stdin", "r" );
      if( infd->set_charset )
        infd->set_charset( 0 ); // autodetect
    }
    term = objectp(_term)? _term : .Terminfo.getTerm(_term);
    disable();
    if(search(term->aliases, "dumb")>=0) {
      // Dumb terminal.  Don't try anything fancy.
      dumb = 1;
      return;
    }
    catch { oldattrs = infd->tcgetattr(); };
    if(catch { infd->tcsetattr((["ECHO":0])); }) {
      // If echo can't be disabled, Readline won't work very well.
      // Go to dumb mode.
      dumb = 1;
      return;
    }
    catch { infd->tcsetattr((["ECHO":0,"ICANON":0,"VMIN":1,"VTIME":0,
			      "VLNEXT":0])); };
  }

}

//! The default key bindings, and the functions that they call. The keys are
//! similar to those in Emacs.
//!
//! Creating an object of this class replaces all bindings in the input
//! controller of a @[Readline] object with the default ones. This is done
//! for all new @[Readline] objects. Use @[InputController()->bind()] to
//! change them.
//!
//! Killed text is text that has been deleted and added to the kill ring, see
//! @[kill()]. A word is a sequence of characters other than whitespace and
//! most punctuation.
class DefaultEditKeys
{
  private multiset word_break_chars =
    mkmultiset("\t \n\r/*?_-.[]~&;!#$%^(){}<>\"'`"/"");
  protected object _readline;

  //! Insert @[str] at the cursor. Bound to all printable characters.
  void self_insert_command(string str)
  {
    _readline->insert(str, _readline->getcursorpos());
  }

  //! Insert the next character as it is, also if it's bound to something else.
  //! Bound to Ctrl-V.
  void quoted_insert()
  {
    _readline->get_input_controller()->grabnextkey(self_insert_command);
  }

  //! Finish the line. Bound to return.
  void newline()
  {
    _readline->newline();
  }

  //! Go to the previous line in the history. Bound to the up arrow and Ctrl-P.
  void up_history()
  {
    _readline->delta_history(-1);
  }

  //! Go to the next line in the history. Bound to the down arrow and Ctrl-N.
  void down_history()
  {
    _readline->delta_history(1);
  }

  //! Delete the character before the cursor. Bound to backspace.
  void backward_delete_char()
  {
    int p = _readline->getcursorpos();
    _readline->delete(p-1,p);
  }

  //! Delete the character at the cursor. Bound to the delete key.
  void delete_char()
  {
    int p = _readline->getcursorpos();
    if (p<sizeof(_readline->gettext()))
      _readline->delete(p,p+1);
  }

  //! Delete the character at the cursor, or end the input if the line is
  //! empty. Bound to Ctrl-D.
  void delete_char_or_eof()
  {
    int p = _readline->getcursorpos();
    if (p<sizeof(_readline->gettext()))
      _readline->delete(p,p+1);
    else if(!sizeof(_readline->gettext()))
      _readline->eof();
  }

  //! Move the cursor one character forward. Bound to the right arrow and
  //! Ctrl-F.
  void forward_char()
  {
    _readline->setcursorpos(_readline->getcursorpos()+1);
  }

  //! Move the cursor one character backward. Bound to the left arrow and
  //! Ctrl-B.
  void backward_char()
  {
    _readline->setcursorpos(_readline->getcursorpos()-1);
  }

  //! Move the cursor to the beginning of the line. Bound to Home and Ctrl-A.
  void beginning_of_line()
  {
    _readline->setcursorpos(0);
  }

  //! Move the cursor to the end of the line. Bound to End and Ctrl-E.
  void end_of_line()
  {
    _readline->setcursorpos(sizeof(_readline->gettext()));
  }

  //! Swap the characters before and at the cursor, and move the cursor past
  //! them. Bound to Ctrl-T.
  void transpose_chars()
  {
    int p = _readline->getcursorpos();
    if (p<0 || p>=sizeof(_readline->gettext()))
      return;
    string c = _readline->gettext()[p-1..p];
    _readline->delete(p-1, p+1);
    _readline->insert(reverse(c), p-1);
  }

  protected array find_word_to_manipulate()
  {
    int p = _readline->getcursorpos();
    int ep;
    string line = _readline->gettext();
    while(word_break_chars[ line[p..p] ] && p < sizeof(line))
      p++;
    if(p >= sizeof(line)) {
      _readline->setcursorpos(p);
      return ({ 0, 0 });
    }
    ep = forward_find_word();
    _readline->delete(p, ep);
    return ({ line[p..ep-1], p });
  }

  //! Change the word from the cursor and forward to have a capital first
  //! letter and the rest in lower case. Bound to escape c.
  //!
  //! If the cursor isn't in a word, the next one is used.
  void capitalize_word()
  {
    [string word, int pos] = find_word_to_manipulate();
    if(word)
      _readline->insert(String.capitalize(lower_case(word)), pos);
  }

  //! Change the word from the cursor and forward to upper case. Bound to
  //! escape u.
  //!
  //! If the cursor isn't in a word, the next one is used.
  void upcase_word()
  {
    [string word, int pos] = find_word_to_manipulate();
    if(word)
      _readline->insert(upper_case(word), pos);
  }

  //! Change the word from the cursor and forward to lower case. Bound to
  //! escape l.
  //!
  //! If the cursor isn't in a word, the next one is used.
  void downcase_word()
  {
    [string word, int pos] = find_word_to_manipulate();
    if(word)
      _readline->insert(lower_case(word), pos);
  }

  protected int forward_find_word()
  {
    int p, n;
    string line = _readline->gettext();
    for(p = _readline->getcursorpos(); p < sizeof(line); p++) {
      if(word_break_chars[ line[p..p] ]) {
	if(n) break;
      } else n = 1;
    }
    return p;
  }

  protected int backward_find_word()
  {
    int p = _readline->getcursorpos()-1;
    string line = _readline->gettext();
    if(p >= sizeof(line)) p = sizeof(line) - 1;
    while(word_break_chars[ line[p..p] ] && p >= 0)
      // find first "non break char"
      p--;
    for(;p >= 0; p--)
      if(word_break_chars[ line[p..p] ]) {
	p++; // We want to be one char before the break char.
	break;
      }
    return p;
  }

  //! Move the cursor to the end of the word. Bound to escape f and escape
  //! followed by the right arrow.
  void forward_word()
  {
    _readline->setcursorpos(forward_find_word());
  }

  //! Move the cursor to the beginning of the word. Bound to escape b and
  //! escape followed by the left arrow.
  void backward_word()
  {
    _readline->setcursorpos(backward_find_word());
  }

  //! Kill the text from the cursor to the end of the word. Bound to escape d
  //! and escape followed by delete.
  void kill_word()
  {
    _readline->kill(_readline->getcursorpos(), forward_find_word());
  }

  //! Kill the text from the beginning of the word to the cursor. Bound to
  //! escape followed by backspace.
  void backward_kill_word()
  {
    int sp = backward_find_word();
    int ep = _readline->getcursorpos();
    if((ep - sp) == 0)
      sp--;
    _readline->kill(sp, ep);
  }

  //! Kill the text from the cursor to the end of the line. Bound to Ctrl-K.
  void kill_line()
  {
    _readline->kill(_readline->getcursorpos(), sizeof(_readline->gettext()));
  }

  //! Kill the whole line. Bound to Ctrl-U.
  void kill_whole_line()
  {
    _readline->kill(0, sizeof(_readline->gettext()));
  }

  //! Insert the text that was last killed, and set the mark at its start.
  //! Bound to Ctrl-Y.
  void yank()
  {
    _readline->setmark(_readline->getcursorpos());
    _readline->insert(_readline->kill_ring_yank(),_readline->getcursorpos());
  }

  //! Add the text between the cursor and the mark to the kill ring, without
  //! deleting it. Bound to escape w.
  void kill_ring_save()
  {
    _readline->add_to_kill_ring(_readline->region());
  }

  //! Kill the text between the cursor and the mark. Bound to Ctrl-W.
  void kill_region()
  {
    _readline->kill(@_readline->pointmark());
  }

  //! Set the mark at the cursor. Bound to Ctrl-@@, which many terminals send
  //! for Ctrl-space.
  void set_mark()
  {
    _readline->setmark(_readline->getcursorpos());
  }

  //! Swap the positions of the cursor and the mark. Bound to Ctrl-X Ctrl-X.
  void swap_mark_and_point()
  {
    int p=_readline->getcursorpos();
    _readline->setcursorpos(_readline->getmark());
    _readline->setmark(p);
  }

  //! Draw the line again. Bound to Ctrl-R.
  void redisplay()
  {
    _readline->redisplay(0);
  }

  //! Clear the screen and draw the line again. Bound to Ctrl-L.
  void clear_screen()
  {
    _readline->redisplay(1);
  }

  protected array(array(string|function)) default_bindings = ({
    ({ "^[[A", up_history }),
    ({ "^[[B", down_history }),
    ({ "^[[C", forward_char }),
    ({ "^[[D", backward_char }),
    ({ "^[^[[C", forward_word }),
    ({ "^[^[[D", backward_word }),
    ({ "^[C", capitalize_word }),
    ({ "^[c", capitalize_word }),
    ({ "^[U", upcase_word }),
    ({ "^[u", upcase_word }),
    ({ "^[L", downcase_word }),
    ({ "^[l", downcase_word }),
    ({ "^[D", kill_word }),
    ({ "^[^H", backward_kill_word }),
    ({ "^[^?", backward_kill_word }),
    ({ "^[d", kill_word }),
    ({ "^[F", forward_word }),
    ({ "^[B", backward_word }),
    ({ "^[f", forward_word }),
    ({ "^[b", backward_word }),
    ({ "^[w", kill_ring_save }),
    ({ "^[W", kill_ring_save }),
    ({ "^@", set_mark }),
    ({ "^A", beginning_of_line }),
    ({ "^B", backward_char }),
    ({ "^D", delete_char_or_eof }),
    ({ "^E", end_of_line }),
    ({ "^F", forward_char }),
    ({ "^H", backward_delete_char }),
    ({ "^J", newline }),
    ({ "^K", kill_line }),
    ({ "^L", clear_screen }),
    ({ "^M", newline }),
    ({ "^N", down_history }),
    ({ "^P", up_history }),
    ({ "^R", redisplay }),
    ({ "^T", transpose_chars }),
    ({ "^U", kill_whole_line }),
    ({ "^V", quoted_insert }),
    ({ "^W", kill_region }),
    ({ "^Y", yank }),
    ({ "^?", backward_delete_char }),
    ({ "^X^X", swap_mark_and_point }),
    // Termcap-style
    ({ "\\!ku", up_history }),
    ({ "\\!kd", down_history }),
    ({ "\\!kr", forward_char }),
    ({ "\\!kl", backward_char }),
    ({ "^[\\!kr", forward_word }),
    ({ "^[\\!kl", backward_word }),
    ({ "\\!kD", delete_char }),
    ({ "\\!kb", backward_delete_char }),
    ({ "^[\\!kD", kill_word }),
    ({ "^[\\!kb", backward_kill_word }),
    ({ "\\!kh", beginning_of_line }),
    ({ "\\!@7", end_of_line }),
    ({ "\\!@8", newline }),
    ({ "\\!ho", beginning_of_line }),
    // Terminfo-style
    ({ "\\!kcuu1", up_history }),
    ({ "\\!kcud1", down_history }),
    ({ "\\!kcuf1", forward_char }),
    ({ "\\!kcub1", backward_char }),
    ({ "^[\\!kcuf1", forward_word }),
    ({ "^[\\!kcub1", backward_word }),
    ({ "\\!kdch1", delete_char }),
    ({ "\\!kbs", backward_delete_char }),
    ({ "^[\\!kdch1", kill_word }),
    ({ "^[\\!kbs", backward_kill_word }),
    ({ "\\!khome", beginning_of_line }),
    ({ "\\!kend", end_of_line }),
    ({ "\\!kent", newline }),
    ({ "\\!home", beginning_of_line }),
  });

  //! Remove all bindings and add the default ones. If the terminal can't be
  //! controlled, only printable characters and newline are bound.
  protected void set_default_bindings()
  {
    object ic = _readline->get_input_controller();
    ic->nullbindings();
    for(int i=' '; i<'\177'; i++)
      ic->bindstr(sprintf("%c", i), self_insert_command);
    for(int i='\240'; i<='\377'; i++)
      ic->bindstr(sprintf("%c", i), self_insert_command);
    ic->set_wide_binding(self_insert_command);

    if(ic->dumb) {
      ic->bind("^J", newline);
      return;
    }

    foreach(default_bindings, array(string|function) b)
      ic->bind(@b);
  }

  //! Bind the default keys in the input controller of @[readline].
  protected void create(object readline)
  {
    _readline = readline;
    set_default_bindings();
  }

}

//! The lines that have been entered.
//!
//! The last line is the one that is being edited.
//!
//! @seealso
//!   @[enable_history()], @[get_history()]
class History
{
  private array(string) historylist;
  private mapping(int:string) historykeep=([]);
  private int minhistory, maxhistory, historynum;

  //! Returns all lines separated by newlines, e.g. to save them in a file.
  //! Split the string at the newlines to get an array for
  //! @[enable_history()].
  //!
  //! @note
  //!   The last line is the one being edited, which is empty between lines.
  string encode()
  {
    return historylist*"\n";
  }

  //! Returns the number of the current line. Lines are numbered from
  //! @expr{0@}, and keep their numbers when older lines are discarded.
  int get_history_num()
  {
    return historynum;
  }

  //! Go to another line.
  //!
  //! @param n
  //!   The number of the line to go to. The closest one is used if there is no
  //!   line with this number.
  //! @param text
  //!   The text of the current line, which is stored so that it's possible to
  //!   go back to it. If it's an older line, it's restored by @[finishline()].
  //!
  //! @returns
  //!   Returns the text of line @[n].
  string history(int n, string text)
  {
    if (n<minhistory)
      n = minhistory;
    else if (n-minhistory>=sizeof(historylist))
      n = sizeof(historylist)+minhistory-1;
    if(text != historylist[historynum-minhistory]) {
      if(!historykeep[historynum])
	historykeep[historynum] = historylist[historynum-minhistory];
      historylist[historynum-minhistory]=text;
    }
    return historylist[(historynum=n)-minhistory];
  }

  //! Start a new, empty line at the end of the history, and make it the
  //! current one. The oldest lines are discarded if there are too many.
  void initline()
  {
    if (sizeof(historylist)==0 || historylist[-1]!="") {
      historylist += ({ "" });
      if (maxhistory && sizeof(historylist)>maxhistory)
      {
	int n = sizeof(historylist)-maxhistory;
	historylist = historylist[n..];
	minhistory += n;
      }
    }
    historynum = sizeof(historylist)-1+minhistory;
    historykeep = ([]);
  }

  //! Finish the current line and store @[text] as the last line, unless it's
  //! the same as the line before. Changes to older lines are undone.
  void finishline(string text)
  {
    foreach(indices(historykeep), int n)
      historylist[n-minhistory]=historykeep[n];
    historykeep = ([]);
    historylist[-1] = text;
    if(sizeof(historylist)>1 && historylist[-2]==historylist[-1])
      historylist = historylist[..<1];
  }

  //! Set the maximum number of lines, or @expr{0@} for no limit. This includes
  //! the line being edited, so one finished line less is kept. Lines aren't
  //! discarded until the next line is started.
  void set_max_history(int maxhist)
  {
    maxhistory = maxhist;
  }

  //! Pop the last string off the history, discarding it.
  //! If text is provided, will only pop that string.
  //! Returns 1 if a string was removed, 0 if not.
  int(0..1) pop(string|void text)
  {
    if (sizeof(historylist) < 2) return 0; //Not enough to pop
    if (text && historylist[-2] != text) return 0; //Wrong string
    historylist = historylist[..<2] + ({historylist[-1]});
    return 1;
  }

  //! @param maxhist
  //!   The maximum number of lines, see @[set_max_history()].
  //! @param hist
  //!   Lines to start with, oldest first.
  protected void create(int maxhist, void|array(string) hist)
  {
    historylist = hist ? copy_value(hist) : ({});
    minhistory = 0;
    maxhistory = maxhist;
    // The last entry is the line that is being edited.
    initline();
  }
}


private OutputController output_controller;
private InputController input_controller;
private string prompt="";
private array(string)|zero prompt_attrs=0;
private string text="", readtext;
private function(string|zero:void) newline_func;
private int cursorpos = 0;
private int mark = 0;
/* private */ object(History)|zero historyobj = 0;
private int hide = 0;

private array(string) kill_ring=({});
private int kill_ring_size=30;

//!  get current output control object
//!  @returns
//!    Terminal output controller object
OutputController get_output_controller()
{
  return output_controller;
}

//!  get current input control object
//!  @returns
//!    Terminal input controller object
InputController get_input_controller()
{
  return input_controller;
}

//!   Return the current prompt string.
string get_prompt()
{
  return prompt;
}

//! Set the prompt string.
//!
//! @param newp
//!   New prompt string
//! @param newattrs
//!   Terminal attributes, see @[OutputController()->turn_on()].
//!
//! @returns
//!   Returns the old prompt string.
string set_prompt(string newp, array(string)|void newattrs)
{
//  werror("READLINE: Set prompt: %O\n",newp);
  string oldp = prompt;
  if(newp!=prompt || !equal(prompt_attrs, newattrs))
  {
    prompt = newp;
    prompt_attrs = newattrs && copy_value(newattrs);
    if(newline_func) redisplay(0);

  }
  return oldp;
}

//! Set text echo on or off.
//!
//! @param onoff
//!   @expr{1@} to show the text, or @expr{0@} to show a @expr{"*"@} for each
//!   character, e.g. for passwords. The text is then not added to the history
//!   or the kill ring, and the history can't be used.
void set_echo(int onoff)
{
  hide=!onoff;
}

//! Returns the text of the line that is being edited, without the prompt.
//!
//! @seealso
//!   @[getcursorpos()], @[insert()], @[delete()]
string gettext()
{
  return text;
}

//! Returns the position of the cursor in the text, where @expr{0@} is
//! before the first character.
//!
//! @seealso
//!   @[setcursorpos()], @[gettext()]
int getcursorpos()
{
  return cursorpos;
}

//! Move the cursor.
//!
//! @param p
//!   The new position in the text. It's limited to the start and the end of
//!   the text.
//!
//! @returns
//!   Returns the new position.
//!
//! @seealso
//!   @[getcursorpos()]
int setcursorpos(int p)
{
  if (p<0)
    p = 0;
  if (p>sizeof(text))
    p = sizeof(text);
  if (p<cursorpos)
  {
    if(!input_controller->dumb)
      output_controller->move_backward(text[p..cursorpos-1]);
    cursorpos = p;
  }
  else if (p>cursorpos)
  {
    if(!input_controller->dumb)
      output_controller->move_forward(text[cursorpos..p-1]);
    cursorpos = p;
  }
  return cursorpos;
}

//! Set the mark, which together with the cursor selects a region of the
//! text. The mark is moved when text is inserted or deleted before it.
//!
//! @param p
//!   The new position in the text. It's limited to the start and the end of
//!   the text.
//!
//! @seealso
//!   @[getmark()], @[pointmark()], @[region()]
void setmark(int p)
{
  if (p<0)
    p = 0;
  if (p>sizeof(text))
    p = sizeof(text);
  mark=p;
}

//! Returns the position of the mark.
//!
//! @seealso
//!   @[setmark()], @[pointmark()]
int getmark()
{
  return mark;
}

//! Insert text in the line. The cursor is moved to the end of the inserted
//! text.
//!
//! @param s
//!   The text to insert.
//! @param p
//!   The position to insert it at. It's limited to the start and the end of
//!   the text.
//!
//! @seealso
//!   @[delete()], @[gettext()]
void insert(string s, int p)
{
  if (p<0)
    p = 0;
  if (p>sizeof(text))
    p = sizeof(text);
  setcursorpos(p);
  if(!input_controller->dumb)
    output_controller->write(s,0,hide);
  cursorpos += sizeof(s);
  string rest = text[p..];
  if (sizeof(rest) && !input_controller->dumb)
  {
    output_controller->write(rest,0,hide);
    output_controller->move_backward(rest);
  }
  text = text[..p-1]+s+rest;

  if (mark>p) mark+=sizeof(s);
}

//! Delete the text from position @[p1] up to, but not including, position
//! @[p2]. The cursor is moved to @[p1].
//!
//! @seealso
//!   @[insert()], @[kill()]
void delete(int p1, int p2)
{
  if (p1<0)
    p1 = 0;
  if (p2>sizeof(text))
    p2 = sizeof(text);
  setcursorpos(p1);
  if (p1>=p2)
    return;
  if(!input_controller->dumb) {
    output_controller->write(text[p2..],0,hide);
    output_controller->erase(text[p1..p2-1]);
  }
  text = text[..p1-1]+text[p2..];

  if (mark>p2) mark-=(p2-p1);
  else if (mark>p1) mark=p1;

  cursorpos = sizeof(text);
  setcursorpos(p1);
}

//! Returns the positions of the cursor (the point) and the mark, with the
//! smallest one first.
//!
//! @seealso
//!   @[getcursorpos()], @[getmark()], @[region()]
array(int) pointmark() // returns point and mark in numeric order
{
   int p1,p2;
   p1=getcursorpos(),p2=getmark();
   if (p1>p2) return ({p2,p1});
   return ({p1,p2});
}

//! Returns a part of the text.
//!
//! @param args
//!   The start and end positions. The character at the end position isn't
//!   included. If they are left out, the text between the cursor and the
//!   mark is returned.
//!
//! @seealso
//!   @[pointmark()], @[gettext()]
string region(int ... args) /* p1, p2 or point-mark */
{
   int p1,p2;
   if (sizeof(args)) [p1,p2]=args;
   else [p1,p2]=pointmark();
   return text[p1..p2-1];
}

//! Delete the text from position @[p1] up to, but not including, position
//! @[p2], and add it to the kill ring, unless echo is off.
//!
//! @seealso
//!   @[delete()], @[add_to_kill_ring()], @[kill_ring_yank()]
void kill(int p1, int p2)
{
  if (p1<0)
    p1 = 0;
  if (p2>sizeof(text))
    p2 = sizeof(text);
  if (p1>=p2)
    return;
  add_to_kill_ring(text[p1..p2-1]);
  delete(p1,p2);
}

//! Add a string to the kill ring, which holds the last 30 strings that have
//! been killed. It's kept between lines. Nothing is added while echo is
//! off, see @[set_echo()].
//!
//! @seealso
//!   @[kill()], @[kill_ring_yank()]
void add_to_kill_ring(string s)
{
   if (hide) return;
   kill_ring+=({s});
   if (sizeof(kill_ring)>kill_ring_size) kill_ring=kill_ring[1..];
}

//! Returns the string that was last added to the kill ring, or @expr{""@} if
//! it's empty. The string isn't removed, nor inserted in the line.
//!
//! @seealso
//!   @[add_to_kill_ring()], @[insert()]
string kill_ring_yank()
{
   if (!sizeof(kill_ring)) return "";
   return kill_ring[-1];
}

//! Replace the line with line number @[n] in the history. The cursor is
//! moved to the end of the line.
//!
//! @param n
//!   The number of the line. Lines are numbered from @expr{0@}, and keep
//!   their numbers when older lines are discarded. The closest line is used
//!   if there is no line with this number.
//!
//! @note
//!   Only effective if you have a history object, and echo is on.
//!
//! @note
//!   Changes to the current line are remembered until the line is finished,
//!   so it's possible to go back to it.
//!
//! @seealso
//!   @[delta_history()], @[enable_history()], @[History()->history()]
void history(int n)
{
  if(historyobj && !hide) {
    string h = historyobj->history(n, text);
    delete(0, sizeof(text)+sizeof(prompt));
    insert(h, 0);
  }
}

//! Changes the line to a line from the history @[d] steps from the
//! current entry (0 being the current line, negative values older,
//! and positive values newer).
//! @note
//!   Only effective if you have a history object.
void delta_history(int d)
{
  if(historyobj)
    history(historyobj->get_history_num()+d);
}

//! Draw the prompt and the text again.
//!
//! @param clear
//!   If this is @expr{1@} the whole screen is cleared first. Otherwise only
//!   the current line and everything below it is.
//! @param nobackup
//!   If this is @expr{1@}, nothing is cleared, and the line is drawn where
//!   the cursor is. This is used after something else has been written. It's
//!   ignored if @[clear] is set.
//!
//! @note
//!   The prompt is only drawn while a line is being read.
//!
//! @seealso
//!   @[message()], @[write()]
void redisplay(int clear, int|void nobackup)
{
  int p = cursorpos;
  if(clear)
    output_controller->clear();
  else if(!nobackup) {
    setcursorpos(0);
    output_controller->bol();
    output_controller->clear(1);
  }
  output_controller->check_columns();

  if(!input_controller->dumb) {
    if(newline_func) {
      if(prompt_attrs)
	output_controller->turn_on(@prompt_attrs);
      output_controller->write(prompt);
      if(prompt_attrs)
	output_controller->turn_off(@prompt_attrs);
    }
    output_controller->write(text,0,hide);
  }
  cursorpos = sizeof(text);
  setcursorpos(p);
}

private void initline()
{
  text = "";
  cursorpos = 0;
  if (historyobj)
    historyobj->initline();
}

//! Finish the line, as when the user presses return. The text is added to the
//! history, unless echo is off, and given to the callback from
//! @[set_nonblocking()], or returned from @[read()] or @[edit()].
//!
//! @seealso
//!   @[eof()], @[set_echo()]
void newline()
{
  setcursorpos(sizeof(text));
  if(!input_controller->dumb)
    output_controller->newline();
  else
    output_controller->bol();
  string data = text;
  if (historyobj && !hide)
    historyobj->finishline(text);
  initline();
  if(newline_func)
    newline_func(data);
}

//! End the input, as when the user presses Ctrl-D on an empty line. The
//! callback from @[set_nonblocking()] is called with @expr{0@}, or @[read()]
//! or @[edit()] returns @expr{0@}. Any text in the line is lost, except that
//! it's added to the history, unless echo is off.
//!
//! @seealso
//!   @[newline()]
void eof()
{
  if (historyobj && !hide)
    historyobj->finishline(text);
  initline();
  if(newline_func)
    newline_func(0);
}

//! Print a message to the output device, on lines of its own after the line
//! that is being edited. The prompt and the text are then drawn again.
//!
//! @seealso
//!   @[write()]
void message(string msg)
{
  int p = cursorpos;
  setcursorpos(sizeof(text));
  output_controller->newline();
  foreach(msg/"\n", string l) {
    output_controller->write(l);
    output_controller->newline();
  }
  redisplay(0, 1);
  setcursorpos(p);
}

//! Print a message to the output device with optional word wrap. The prompt
//! and the text are then drawn again.
//!
//! It's written where the cursor is, and no newline is added after it. Use
//! @[message()] if a line may be being edited.
//!
//! @param msg
//!   The message to print.
//! @param word_wrap
//!   If this is @expr{1@}, lines are broken at spaces when possible.
//!
//! @seealso
//!   @[message()]
void write(string msg,void|int word_wrap)
{
  int p = cursorpos;
  array(string) tmp=msg/"\n";
  foreach(tmp[..<1],string l)
  {
    output_controller->write(l,word_wrap);
    output_controller->newline();
  }
  output_controller->write(tmp[-1],word_wrap);

  cursorpos=sizeof(text);
  redisplay(0, 1);
  setcursorpos(p);
}

//! Show a list of strings in columns from top to bottom, and then draw the
//! prompt and the text again. It's meant for functions that complete what the
//! user has written, see @[InputController()->bind()].
//!
//! @param c
//!   The strings, which are shown in the given order.
//!
//! @seealso
//!   @[message()]
void list_completions(array(string) c)
{
  message(sprintf("%-*#s",output_controller->get_number_of_columns(),
		  c*"\n"));
}

private void read_newline(string s)
{
  input_controller->disable();
  readtext = s;
}

//! Set a function to be called every time a line is completed.
//!
//! @param f
//!   Function to call when a line is completed, or @expr{0@} (zero) to
//!   disable. It will be called with a string when a line is completed,
//!   and @expr{0@} (zero) when @[eof()] is called.
//!
//! @note
//!   The function isn't called when the input is closed. Use
//!   @[InputController()->set_close_callback()] for that.
//!
//! @seealso
//!   @[set_blocking()], @[read()]
void set_nonblocking(function(string|zero:void)|zero f)
{
  int p=cursorpos;
  if (newline_func = f) {
    output_controller->enable();
    input_controller->enable();

    output_controller->bol();
    output_controller->clear(1);
    cursorpos=p;
    redisplay(0,1);
  } else {
    setcursorpos(0);
    output_controller->bol();
    output_controller->clear(1);
    cursorpos=p;

    input_controller->disable();
    output_controller->disable();
  }
}

//! Disable nonblocking mode.
//!
//! This is equivalent to calling @expr{set_nonblocking(0)@}.
//!
//! @seealso
//!   @[set_nonblocking()]
void set_blocking()
{
  set_nonblocking(0);
}

//! Read a line of data from the input.
//!
//! @param data
//!   Initial/default value that the user may edit.
//!
//! @param local_prompt
//!   Alternative prompt. Defaults to the prompt set by @[set_prompt()].
//!
//! @param attrs
//!   Alternative prompt attributes. Defaults to the attributes set
//!   by @[set_prompt()].
//!
//! @returns
//!   Returns the line without the newline, or @expr{0@} at the end of the
//!   input or if another call to @[read()] or @[edit()] is in progress.
//!
//! @note
//!   If the input isn't a terminal, @[data] can't be edited. It's shown in
//!   brackets, and is returned if the line is empty.
//!
//! @seealso
//!   @[read()]
string|zero edit(string data, string|void local_prompt,
                 array(string)|void attrs)
{
  if(data && sizeof(data) && input_controller->dumb)
  {
    string ret=edit("", (local_prompt || get_prompt()) +"["+data+"] ", attrs);
    return (!ret || !sizeof(ret))?data:ret;
  }
  if(newline_func == read_newline)
    return 0;

  string old_prompt = prompt;
  array(string)|zero old_attrs = prompt_attrs;

  if(local_prompt || attrs)
    set_prompt(local_prompt || prompt, attrs || prompt_attrs);

  function oldnl = newline_func;
  if(prompt_attrs)
    output_controller->turn_on(@prompt_attrs);
  output_controller->write(prompt);
  if(prompt_attrs)
    output_controller->turn_off(@prompt_attrs);
  initline();
  newline_func = read_newline;
  readtext = "";
  output_controller->enable();
  insert(data, 0);
  int res = input_controller->run_blocking();

  // The last line of a file may lack a newline.
  if(res < 0 && input_controller->dumb && sizeof(text))
    newline();


  set_nonblocking(oldnl);

  if(local_prompt || attrs)
    set_prompt(old_prompt, old_attrs);

  return (res>=0 || sizeof(readtext)) && readtext;
}

//! Read a line of data from the input.
//!
//! @param prompt
//!   Alternative prompt. Defaults to the prompt set by @[set_prompt()].
//!
//! @param attrs
//!   Alternative prompt attributes. Defaults to the attributes set
//!   by @[set_prompt()].
//!
//! @returns
//!   Returns the line without the newline, or @expr{0@} at the end of the
//!   input or if another call to @[read()] or @[edit()] is in progress.
//!
//! @note
//!   This function is essentially a short hand for
//!   @expr{edit("", prompt, attrs)@}.
//!
//! @seealso
//!   @[edit()]
string|zero read(string|void prompt, array(string)|void attrs)
{
  return edit("", prompt, attrs);
}

//! Enable/disable history.
//!
//! @param hist
//!   @mixed
//!     @type zero
//!       Disable history.
//!     @type int(1..)
//!       Enable history of max @[hist] lines, including the one that is
//!       being edited. If history is already enabled it is kept and the
//!       maximum number of lines adjusted.
//!     @type array(string)
//!       Set the history to this array of lines, with the oldest one first.
//!       The array isn't changed. The maximum number of lines
//!       is set to 512.
//!     @type History
//!       Use this @[History] object.
//!   @endmixed
void enable_history(array(string)|History|int hist)
{
  if (objectp(hist))
    historyobj = hist;
  else if(arrayp(hist))
    historyobj = History(512,hist);
  else if(!hist)
    historyobj = 0;
  else if(historyobj)
    historyobj->set_max_history(hist);
  else
    historyobj = History(hist);
}

//! Get the currently active @[History] object (if any).
History|zero get_history()
{
  return historyobj;
}

protected void _destruct()
{
  if(input_controller)
    destruct(input_controller);
  if(output_controller)
    destruct(output_controller);
}

//! Creates a Readline object, that takes input from @[infd] and has output
//! on @[outfd].
//!
//! @param infd
//!   Defaults to @[Stdio.stdin].
//!
//! @param interm
//!   Defaults to @[Stdio.Terminfo.getTerm()].
//!
//! @param outfd
//!   Defaults to @[infd], unless @[infd] is 0, in which case
//!   @[outfd] defaults to @[Stdio.stdout].
//!
//! @param outterm
//!   Defaults to @[interm].
protected void create(object|void infd, object|string|void interm,
		      object|void outfd, object|string|void outterm)
{
  atexit(_destruct);
  output_controller = OutputController(outfd || infd, outterm || interm);
  input_controller = InputController(infd, interm);
  DefaultEditKeys(this);
}
