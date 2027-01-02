// Not finished - Fredrik Hubinette

#pike __REAL_VERSION__

//! NNTP - The Network News Transfer Protocol.
//!
//! An implementation of @rfc{977@} and @rfc{2980@}.

//! helper class for protocol implementations.
//! @seealso
//! 	@[protocol]
class protocolhelper
{
  //! gets the result message supplied by the server for the last response
  string get_response_message()
  {
    return this->rest;
  }

  //! The longest reply line accepted from the server, in bytes, or
  //! @expr{0@} for no limit. A longer line is an error.
  int max_line_length = 4096;

  //! The most lines accepted in one reply from the server, or
  //! @expr{0@} for no limit. More lines are an error.
  int max_reply_lines = 1000;

  //! Throws an error if @[cmd] contains CR, LF or NUL, which would
  //! end the command line early or let the server cut it.
  protected void check_command(string cmd)
  {
    if (has_value(cmd, "\r") || has_value(cmd, "\n") || has_value(cmd, "\0"))
      error("NNTP command contains CR, LF or NUL: %O.\n", cmd);
  }
}

//! Synchronous NNTP protocol
class protocol
{
  inherit Stdio.FILE : sock;
  inherit protocolhelper;

  string rest;

  // Auth
  string user;
  string pass;

  // Reads a line, without its LF, of at most max_line_length bytes.
  // Returns what there is at the end of the input, and 0 if there
  // is nothing.
  protected string|zero read_reply_line()
  {
    String.Buffer line = String.Buffer();
    while (1) {
      string c = sock::read(1);
      if (!c || !sizeof(c))
        return sizeof(line) ? (string)line : 0;
      if (c == "\n")
        return (string)line;
      if (max_line_length && (sizeof(line) >= max_line_length))
        error("Server reply line longer than %d bytes.\n", max_line_length);
      line->add(c);
    }
  }

  //! reads the server result code for last request
  //!  used internally by command().
  //! @throws
  //!   Throws an error for a reply line longer than
  //!   @[max_line_length] or a reply of more than @[max_reply_lines]
  //!   lines.
  int readreturncode()
  {
    int space, code;
    string r;
    int lines;
    rest=0;

    do {
      space=' ';
      if (max_reply_lines && (++lines > max_reply_lines))
        error("Server reply longer than %d lines.\n", max_reply_lines);
      string tmp=read_reply_line();
      if(!tmp) return 0;
      sscanf(tmp,"%d%c%s",code,space,r);
      rest+=r;
    } while(space == '-');
    return code;
  }

  //! reads the message from the server as an array of lines
  array(string) read_body_lines()
  {
    array(string) ret=({});
    string s;
    while(s = sock::gets())
    {
      if(s=="." || s==".\r") return ret;
      sscanf(s,".%s",s);
      ret+=({s});
    }
    error("Connection closed by server.\n");
  }

  //! reads the message from the server
  string readreturnbody()
  {
    array(string) tmp=read_body_lines();
    return tmp*"\n"+"\n";
  }

  //! send the body of a message to the server.
  void writebody(string s)
  {
    s=replace(s,"\r","");
    foreach(s/"\n",string line)
      {
	if(sizeof(line) && line[0]=='.')
	  line="."+line+"\r\n";
	else
	  line=line+"\r\n";
	if(sock::write(line) != sizeof(line))
	  error("Failed to write body.\n");
      }
    sock::write(".\r\n");
  }

  //! send a command to the server
  //! @returns
  //!   the result code sent by the server
  //! @throws
  //!   Throws an error if @[cmd] contains CR, LF or NUL.
  int command(string cmd)
  {
    check_command(cmd);
    return send_command(cmd);
  }

  // Like command(), but for data that may contain several lines.
  protected int send_command(string data)
  {
    sock::write(data+"\r\n");
    return readreturncode();
  }

  //! send a command and require an ok response (200 series).
  //!
  //! If the command failed with code 480 (Authentication required)
  //! and there is athentication information available, an attempt
  //! to authenticate will be performed, and the command retried.
  //!
  //! Throws an error if the command result was not success (200-series).
  //!
  //! @returns
  //!   Returns the result code.
  int failsafe_command(string cmd)
  {
    int code = command(cmd);
    if (code/100 == 2) return code;
    if ((code == 480) && user) {
      // RFC 2980 3.1.1 (NNTP V1 auth) or
      // RFC 2980 3.1.3 (AUTHINFO GENERIC auth, not supported).
      code = command("AUTHINFO USER " + user);
      if ((code == 381) && pass) {
        code = command("AUTHINFO PASS " + pass);
      }
      if (code == 281) {
        code = command(cmd);
      }
    } else if ((code == 450) && user && pass) {
      // RFC 2980 3.1.2 (NNTP V2 auth).
      code = command("AUTHINFO SIMPLE");
      if (code == 350) {
        code = command(user + " " + pass);
        if (code == 250) {
          code = command(cmd);
        }
      }
    }
    if(code/100 != 2)
      error(cmd+" failed.\n");
    return code;
  }

  //! Send a command that should return a message body.
  //!
  //! @returns
  //!  the message body
  string do_cmd_with_body(string cmd)
  {
    int code = failsafe_command(cmd);
    return (< 215, 220, 221, 222, 230, 231 >)[code]? readreturnbody(): "";
  }
}

//! Asynchronous NNTP protocol
class asyncprotocol
{
  inherit Stdio.File : sock;
  inherit protocolhelper;

  string rest;
  string|zero inbuf, outbuf = "";
  array next_cbs = ({ });

  // Where the unread part of inbuf starts.
  protected int inpos;
  // Lines read of the reply in progress.
  protected int reply_lines;

  //! Throw a protocol I/O error using the given format and arguments.
  void io_error(string fmt, mixed ... args) {
    error(fmt, @args);
  }

  int(0..1) is_ip(string iporhost)
  {
     int i1, i2, i3, i4;

     if(sscanf(iporhost, "%d.%d.%d.%d", i1, i2, i3, i4) == 4)
	if(max(i1, i2, i3, i4) <= 255 && min(i1, i2, i3, i4) >= 0)
	   return 1;

     return arrayp(Protocols.IPv6.parse_addr(iporhost));
  }

  int async_connect(string to, int port, function cb, mixed ... extra)
  {
    return ::async_connect(to, port, lambda(int succ) {
			     if(succ)
			     {
			       set_nonblocking(read_cb, write_cb, close_cb);
			       return cb(succ, @extra);
			     } else
			     {
			       io_error("Failed to connect.\n");
			     }
			   });
  }

  // Returns the next line in inbuf without its LF, or 0 if there is
  // no complete line. The part of inbuf that has been read is only
  // cut off now and then, so that each line costs its own length.
  protected string|zero take_line()
  {
     if (!inbuf)
       return 0;
     int pos = search(inbuf, "\n", inpos);
     if (pos < 0)
     {
        if (max_line_length && (sizeof(inbuf) - inpos > max_line_length))
           io_error("Server reply line longer than %d bytes.\n",
                    max_line_length);
        return 0;
     }
     string line = inbuf[inpos..pos - 1];
     inpos = pos + 1;
     if (inpos == sizeof(inbuf))
     {
        inbuf = 0;
        inpos = 0;
     }
     else if (inpos > sizeof(inbuf) / 2)
     {
        inbuf = inbuf[inpos..];
        inpos = 0;
     }
     return line;
  }

  int read_cb(mixed id, string data)
  {
     if(sizeof(data))
        if(!inbuf)
           inbuf = data;
        else
	   inbuf += data;

     if(sizeof(next_cbs))
     {
        if (string line = take_line())
	{
          call_out(next_cbs[0], 0, line, @next_cbs[1]);
          next_cbs = next_cbs[2..];
	}
     }

     return 0;
  }

  void get_next_line(function cb, mixed ... extra)
  {
     if(sizeof(next_cbs))
        next_cbs += ({ cb, extra });
     else
     {
        if (string line = take_line())
           call_out(cb, 0, line, @extra);
	else
           next_cbs = ({ cb, extra });
     }
  }

  int write_cb(mixed id)
  {
     if (outbuf)
     {
	int written = sock::write(outbuf);

	if (written == sizeof(outbuf))
	{
           outbuf = 0;
	} else
	{
	   outbuf = outbuf[written..];
	}

     }

     return 0;
  }

  int close_cb(mixed id)
  {
     io_error("Connection was closed.\n");

     return 0;
  }

  int write(string s, mixed ... args) {
    string tmp;

    tmp = s;
    if(sizeof(args)) tmp = sprintf(s, @args);

    if(outbuf)
      outbuf += tmp;
    else
    {
      int written;

      outbuf = tmp;
      written = sock::write(outbuf);

      if(written == sizeof(outbuf))
	 outbuf = 0;
      else
	 outbuf = outbuf[written..];
    }

    return sizeof(tmp);
  }

  //! reads the server result code for last request
  //!  used internally by command().
  //! @throws
  //!   Throws an error (see @[io_error()]) for a reply line longer
  //!   than @[max_line_length] or a reply of more than
  //!   @[max_reply_lines] lines.
  void readreturncode(function cb, mixed ... extra)
  {
     reply_lines = 0;
     get_next_line(iteratereturncode, cb, extra);
     rest=0;
  }

  void iteratereturncode(string tmp, function cb, array extra)
  {
    int space, code;
    string r;

    //Stdio.stdout->write("::: %O\n", tmp);

    space=' ';

    if(!sizeof(tmp))
    {
      if(cb) cb(0,@extra);
      return;
    }

    sscanf(tmp,"%d%c%s",code,space,r);
    rest+=r;

    if(space != '-')
    {
      if(cb) cb(code,@extra);
      return;
    }

    if (max_reply_lines && (++reply_lines >= max_reply_lines))
      io_error("Server reply longer than %d lines.\n", max_reply_lines);

    get_next_line(iteratereturncode, cb, extra);
  }

  //! send a command to the server
  //! @returns
  //!   the result code sent by the server
  //! @throws
  //!   Throws an error if @[cmd] contains CR, LF or NUL.
  void command(string cmd, function|void cb)
  {
    check_command(cmd);
    send_command(cmd, cb);
  }

  // Like command(), but for data that may contain several lines.
  protected void send_command(string data, function|void cb)
  {
    write(data+"\r\n");
    readreturncode(cb);
  }
}

//! An NNTP client
class client
{
  inherit protocol;

  //! News group.
  class Group
  {
    string group;
    int min;
    int max;
  }

  //! Returns a list of all active groups.
  array(Group) list_groups()
  {
    array(Group) ret=({});
    failsafe_command("list active");
    foreach(read_body_lines(),string line)
    {
      Group o=Group();
      if(sscanf(line,"%s %d %d",o->group,o->max,o->min)==3)
	ret+=({o});
    }

    return ret;
  }

  //! The current news group.
  Group current_group;

  //! Sets the current news group to @[o].
  void set_group(Group o)
  {
    if(current_group==o)
      return;
    failsafe_command("group "+o->group);
    current_group=o;
  }

  //! Sets the current group to @[group].
  Group go_to_group(string group)
  {
    failsafe_command("group "+group);
    Group o=Group();
    o->group=group;
    sscanf(rest,"%d %d %d",int num,o->min,o->max);
    current_group=o;
    return o;
  }

  //!
  string head(void|int|string x)
  {
    return do_cmd_with_body("head"+(x?" "+x:""));
  }

  //!
  string body(void|int|string x)
  {
    return do_cmd_with_body("body"+(x?" "+x:""));
  }

  //!
  string article(void|int|string x)
  {
    return do_cmd_with_body("article"+(x?" "+x:""));
  }

  //! @param server
  //!   NNTP server to connect to.
  //!   Defaults to the server specified by
  //!   the environment variable @expr{NNTPSERVER@}.
  protected void create(string|void server, string|void user, string|void pass)
  {
    protocol::user = user;
    protocol::pass = pass;

    if(!server)
    {
      server=getenv("NNTPSERVER");

      if(!server)
      {
	// FIXME: Check /etc/nntpserver here
      }
    }

    if(!connect(server,119))
      error("Failed to connect to news server.\n");

    if(readreturncode()/100 != 2)
      error("Connection refused by NNTP server.\n");

    failsafe_command("mode reader");
  }
}
