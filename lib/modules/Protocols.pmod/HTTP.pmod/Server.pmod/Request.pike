#pike __REAL_VERSION__

//! This class represents a connection from a client to the server.
//!
//! There are three different read callbacks that may be active, which
//! have the following call graphs. @[read_cb] is the default read
//! callback, installed by @[attach_fd()].
//!
//! @code
//!     | (Incoming data)
//!     v
//!   @[read_cb]
//!     | When complete headers are read
//!     v
//!   @[parse_request]
//!     v
//!   @[parse_variables]
//!     | Depending on the request headers, the callback may get
//!     | changed to @[read_cb_chunked] or @[read_cb_post]. If
//!     | the callback does not get changed, control will propagate
//!     | to @[finalize()]
//!     v
//!   @[finalize]
//! @endcode
//!
//! @code
//!     | (Incoming data)
//!     v
//!   @[read_cb_post]
//!     | When enough data has been received
//!     v
//!   @[finalize]
//! @endcode
//!
//! @code
//!     | (Incoming data)
//!     v
//!   @[read_cb_chunked]
//!     | If all data chunked transfer-encoding needs
//!     v
//!   @[finalize]
//! @endcode

#define BLOCKSIZE	2048
#define MAX_HEADER_SIZE	16384
// The longest chunk-size line, extensions included, in a chunked body.
#define MAX_CHUNK_LINE	4096
// Stop reading pipelined requests when this much has been buffered.
#define MAX_PIPELINE_SIZE 32768

//! Current maximum request size set via @[set_max_request_size()].
int max_request_size = 0;

protected int _mode = 0;

//! Adjust the maximum request size limit.
//!
//! @param size
//!   Limit in bytes. A limit of @expr{0@} (zero) means unlimited.
void set_max_request_size(int size)
{
  max_request_size = size;
}

// Internal prototype for Protocols.Server.Port.
protected class Port {
  optional Stdio.Port port;
  optional int portno;
  optional string|int(0..0) interface;
  optional function(.Request:void) callback;

  // NB: The only field we're actually using is request_program.
  //
  // Note also that the testsuite has a Port class with only this field.
  program request_program=.Request;

  optional void create(function(.Request:void) _callback,
		       void|int _portno,
		       void|string _interface);
  optional void close();
}

//! The socket that this request came in on.
Stdio.NonblockingStream my_fd;

object(Port)|zero server_port;
.HeaderParser headerparser;

protected Stdio.Buffer content_buffer = Stdio.Buffer();

//! Content buffer.
string `buf()
{
  return (string)content_buffer;    // content buffer
}
void `buf=(string(8bit) val)
{
  content_buffer = Stdio.Buffer(val);
}

protected Stdio.Buffer raw_buffer = Stdio.Buffer();

//! Raw unparsed full request (headers and body)
string `raw()
{
  return (string)raw_buffer;
}
void `raw=(string(8bit) val)
{
  raw_buffer = Stdio.Buffer(val);
}

//! raw unparsed body of the request (@[raw] minus request line and headers)
string body_raw="";

//! full request line (@[request_type] + @[full_query] + @[protocol])
string request_raw;

//! HTTP request method, eg. POST, GET, etc.
string request_type;

//! full resource requested, including attached GET query
string full_query;

//! resource requested minus any attached query
string not_query;

//! query portion of requested resource, starting after the first "?"
string query;

//! request protocol and version, eg. HTTP/1.0
string protocol;

int started = time();

//! all headers included as part of the HTTP request, ie content-type.
mapping(string:string|array(string)) request_headers=([]);

//! all variables included as part of a GET or POST request.
mapping(string:string|array(string)) variables=([]);

//! cookies set by client
mapping(string:string) cookies=([]);

//! external use only
mapping misc=([]);

//! the response sent to the client (for use in the log_cb)
mapping response;

//! send timeout (no activity for this period with data in send buffer)
//! in seconds, default is 180
int send_timeout_delay=180;

//! connection timeout, delay until connection is closed while
//! waiting for the correct headers:
int connection_timeout_delay=180;

//! Callback functions set via @[attach_fd()].
function(this_program:void) request_callback;
function(this_program,array:void) error_callback;

System.Timer startt = System.Timer();

//! Main entry point for the class.
//!
//! @param _fd
//!   Newly accepted connection.
//!
//! @param server
//!   @[Protocols.HTTP.Server.Port] that accepted the connection.
//!
//! @param _request_callback
//!   Callback function registered with @[Protocols.HTTP.Server.Port()].
//!
//! @param already_data
//!   Data that has already been received from @[_fd].
//!
//! @param _error_callback
//!   Callback function called when an error is detected.
//!
//! Typically called from @[Protocols.HTTP.Server.Port()->new_connection()].
void attach_fd(Stdio.NonblockingStream _fd, object(Port)|zero server,
	       function(this_program:void) _request_callback,
	       void|string already_data,
	       void|function(this_program,array:void) _error_callback)
{
   my_fd=_fd;
   server_port=server;
   headerparser = .HeaderParser();
   request_callback=_request_callback;
   error_callback = _error_callback;
   my_fd->set_nonblocking(read_cb,0,close_cb);
   if (my_fd) {
      my_fd->set_nodelay(1);
      call_out(connection_timeout,connection_timeout_delay);
   }
   // NB: This must be done last, as it may replace the callbacks and
   //     remove the timeout set above, e.g. if already_data contains
   //     a complete request.
   if (my_fd && already_data && strlen(already_data))
      read_cb(0,already_data);
}

//! Flag for @[set_mode()] to enable @[Shuffler] mode.
//! @seealso
//!   @[set_mode()]
constant SHUFFLER = 1;

// Some (wap-gateways, specifically) servers send multiple
// content-length, as an example..
constant singular_headers = ({
    "content-length",
    "content-type",
    "transfer-encoding",
    "if-modified-since",
    "date",
    "pragma",
    "range",
});

// We use these as if we only got one, regardless of the number of
// headers received.
constant singular_use_headers = ({
    "cookie",
    "cookie2",
});

constant has_protected_send_buf = 1;
protected int sent;
protected OutputBuffer send_buf = OutputBuffer(BLOCKSIZE);
protected object(Stdio.File)|zero send_fd = 0;
protected int send_stop;
protected int keep_alive=0;
// The request was framed in a way that makes it unsafe to read another
// request on the connection.
protected int(0..1) close_after_response;

protected int flatten_headers()
{
  int bad;

  array|string|zero ct = request_headers["content-length"];
  if ( arrayp(ct) && sizeof(ct) > 1 )
  {
    string value = ct[0];
    foreach(ct, string v)
      if( v != value )
        bad = 1;
  }

  // Several Transfer-Encoding headers make one list of codings.
  if( arrayp(request_headers["transfer-encoding"]) )
    request_headers["transfer-encoding"] *= ", ";

  // RFC 9110 8.3: The body has one media type.
  ct = request_headers["content-type"];
  if ( arrayp(ct) && sizeof(Array.uniq(ct)) > 1 )
    bad = 1;

  // RFC 9112 3.2: A request has at most one Host header.
  if ( arrayp(request_headers->host) )
    bad = 1;

  foreach( singular_headers, string x )
    if( arrayp(request_headers[x]) )
      request_headers[x] = request_headers[x][-1];

  foreach( singular_use_headers, string x )
    if( arrayp(request_headers[x]) )
      request_headers[x] = request_headers[x]*";";

  // A list of tokens, that may be split over several headers.
  if( arrayp(request_headers->connection) )
    request_headers->connection *= ", ";

  // RFC 9112 6.2: Content-Length = 1*DIGIT
  ct = request_headers["content-length"];
  if( !bad && ct ) {
    string digits, rest;
    sscanf(String.trim(ct), "%[0-9]%s", digits, rest);
    if( digits == "" || rest != "" )
      return 1;
  }

  return bad;
}

// Returns 1 if the request line and headers in head can't be framed
// safely: a bare CR, a NUL in a header (RFC 9110 5.5), a line folded
// onto the previous one (obs-fold, RFC 9112 5.2), or headers with
// lines ended by CR LF that don't end with an empty line ended by
// CR LF. The header parser takes a bare CR as the end of a line, joins
// folded lines and ends the headers at two LFs with only CRs between
// them, where other parsers may see something else.
protected int(0..1) bad_header_lines(string head)
{
  int eol = search(head, "\n");
  return has_value(head[eol + 1..], "\0") ||
    has_value(head - "\r\n", "\r") ||
    has_value(head, "\n ") || has_value(head, "\n\t") ||
    (eol < sizeof(head) - 1 && has_value(head, "\r\n") &&
     !has_suffix(head, "\r\n\r\n"));
}

//! Called when the client is attempting opportunistic TLS on this
//! HTTP port. Overload to handle, i.e. send the data to a TLS
//! port. By default the connection is simply closed.
void opportunistic_tls(string s)
{
  close_cb();
}

//! Appends data to raw and feeds the header parse with data. Once the
//! header parser has enough data @[parse_request()] and @[parse_variables()]
//! are called. If @[parse_variables()] deems the request to be finished
//! @[finalize()] is called. If not @[parse_variables()] has replaced the
//! read callback.
protected void read_cb(mixed dummy,string s)
{
   if( !sizeof( raw_buffer ) )
   {
     // Opportunistic TLS.
     if( has_prefix(s, "\x16\x03\x01") )
     {
       opportunistic_tls(s);
       return;
     }

      // Strip initial whitespace (and whitespace between requests).
      sscanf(s,"%*[ \t\n\r]%s", s );
      if( !strlen( s ) )
         return;
   }
   raw_buffer->add(s);
   remove_call_out(connection_timeout);
   array v=headerparser->feed(s);
   if (v)
   {
      destruct(headerparser);
      headerparser=0;
      buf=v[0];
      request_headers=v[2];

      request_raw=v[1];
      parse_request();

      if (bad_header_lines(raw[..<sizeof(v[0])]))
      {
        my_fd->write(protocol + " 400 Bad Request\r\n\r\n");
        finish(0);
        return;
      }

      if (parse_variables())
         finalize();
   }
   else
   {
     if (sizeof(raw_buffer) > MAX_HEADER_SIZE)
     {
       // protocol is not known yet, since the request line was not read.
       my_fd->write((protocol || "HTTP/1.1") +
                    " 431 Request Header Fields Too Large\r\n\r\n");
       finish(0);
       return;
     }
     call_out(connection_timeout,connection_timeout_delay);
   }
}

protected void connection_timeout()
{
   finish(0);
}

//! Parses the request and populates @[request_type], @[protocol],
//! @[full_query], @[query] and @[not_query].
protected void parse_request()
{
   array v=request_raw/" ";
   switch (sizeof(v))
   {
      case 0:
	 request_type="GET";
	 protocol="HTTP/0.9";
	 full_query="";
	 break;
      case 1:
	 request_type="GET";
	 protocol="HTTP/0.9";
	 full_query=v[0];
	 break;
      default:
	 if (v[-1][..3]=="HTTP")
	 {
	    request_type=v[0];
	    protocol=v[-1];
            if(!(< "HTTP/1.0", "HTTP/1.1" >)[protocol])
            {
              int maj, min;
              if(sscanf(protocol, "HTTP/%d.%d", maj, min)==2)
                protocol = sprintf("HTTP/%d.%d", maj, min);
            }
            // FIXME: This is explicitly against RFC7230. Instead a
            // 400 Bad Request response should be given, or if we want
            // to fix the request-target, a 301 Moved Permanently to
            // the fixed location.
	    full_query=v[1..<1]*" ";
	    break;
	 }
         // Fallthrough
      case 2:
	 request_type=v[0];
	 protocol="HTTP/0.9";
	 full_query=v[1..]*" ";
	 break;
   }

   query = "";
   not_query = full_query;
   sscanf(full_query, "%s?%s", not_query, query);
}

enum ChunkedState {
    READ_SIZE = 1,
    READ_CHUNK,
    READ_POSTNL,
    READ_TRAILER,
    FINISHED,
};

private ChunkedState chunked_state = READ_SIZE;
private int chunk_size;
private string current_chunk = "";
private Stdio.Buffer actual_data = Stdio.Buffer();
private string trailers = "";

private void bad_chunked_body()
{
  my_fd->write(protocol + " 400 Bad Request\r\n\r\n");
  finish(0);
}

//! Appends data to @[raw] and @[buf]. Parses the data with the clunky-
//! chunky-algorithm and, when all data has been received, updates
//! @[body_raw] and @[request_headers] and calls @[finalize()].
private void read_cb_chunked( mixed dummy, string data )
{
  raw_buffer->add(data);
  content_buffer->add(data);
  remove_call_out(connection_timeout);
  call_out(connection_timeout,connection_timeout_delay);
  while( chunked_state == FINISHED || sizeof( content_buffer ) )
  {
    switch( chunked_state )
    {
      case READ_SIZE:
      {
        // RFC 9112 7.1: chunk-size [ chunk-ext ] CRLF
        int e = search( content_buffer, "\r\n" );
        if( e < 0 )
        {
          if( sizeof( content_buffer ) > MAX_CHUNK_LINE )
            bad_chunked_body();
          return;
        }
        string line = content_buffer->read( e + 2 )[..<2];
        string size, ext;
        sscanf( line, "%[0-9a-fA-F]%s", size, ext );
        if( e > MAX_CHUNK_LINE || size == "" || has_value( ext, "\r" ) ||
            has_value( ext, "\n" ) ||
            ( ext != "" && !has_prefix( String.trim( ext ), ";" ) ) )
        {
          bad_chunked_body();
          return;
        }
        sscanf( size, "%x", chunk_size );
      }

        if( max_request_size && chunk_size > max_request_size )
        {
          my_fd->write(protocol + " 413 Request Entity Too Large\r\n\r\n");
          finish(0);
          return;
        }
	if( chunk_size == 0 )
	  chunked_state = READ_TRAILER;
	else
	  chunked_state = READ_CHUNK;
	break;

      case READ_CHUNK:
	int l = min( sizeof(content_buffer), chunk_size );
	chunk_size -= l;
	actual_data->add(content_buffer->read(l));
        if( max_request_size && sizeof(actual_data) > max_request_size )
        {
          my_fd->write(protocol + " 413 Request Entity Too Large\r\n\r\n");
          finish(0);
          return;
        }
	if( !chunk_size )
	  chunked_state = READ_POSTNL;
	break;

      case READ_POSTNL:
	if( sizeof( content_buffer ) < 2 )
	  return;
        if( content_buffer->read( 2 ) != "\r\n" )
        {
          bad_chunked_body();
          return;
        }
	chunked_state = READ_SIZE;
	break;

      case READ_TRAILER:
      {
        // RFC 9112 7.1.2: trailer-section = *( field-line CRLF ) CRLF
        // Anything after it is the next request.
        int e = search( content_buffer, "\r\n" );
        if( e < 0 )
        {
          if( sizeof( trailers ) + sizeof( content_buffer ) > MAX_HEADER_SIZE )
            bad_chunked_body();
          return;
        }
        string line = content_buffer->read( e + 2 )[..<2];
        if( line == "" )
        {
          chunked_state = FINISHED;
          break;
        }
        string name, value;
        if( sizeof( trailers ) + e > MAX_HEADER_SIZE ||
            sscanf( line, "%[!#$%&'*+.^_`|~0-9A-Za-z-]:%s",
                    name, value ) != 2 || name == "" ||
            has_value( value, "\r" ) || has_value( value, "\n" ) ||
            has_value( value, "\0" ) )
        {
          bad_chunked_body();
          return;
        }
        trailers += line + "\r\n";
      }
	break;

      case FINISHED:
	foreach( trailers/"\r\n"-({""}), string header )
	{
	  string hk, hv;
	  if( sscanf( header, "%s:%s", hk, hv ) == 2 )
	  {
	    hk = String.trim_whites(lower_case(hk));
            hv = String.trim_whites(hv);

            // RFC 7230 4.1.2: Ignore framing, routing, modifiers,
            // authentication, response control and payload processing
            // headers. Also the connection options.
            if( (< "transfer-encoding", "content-length",
                   "host", "cache-control", "expect",
                   "max-forwards", "pragma", "range", "te",
                   "if-match", "if-none-match", "if-modified-since",
                   "if-unmodified-since", "if-range",
                   "age", "expires", "date", "location",
                   "retry-after", "vary", "warning",
                   "authorization", "proxy-authenticate",
                   "proxy-authorization", "www-authenticate",
                   "cookie", "cookie2", "set-cookie",
                   "content-encoding", "content-type",
                   "content-range", "trailer",
                   "connection", "keep-alive", "proxy-connection",
                   "upgrade" >)[ hk ] )
              continue;

	    if( request_headers[hk] )
	    {
	      if( !arrayp( request_headers[hk] ) )
		request_headers[hk] = ({request_headers[hk]});
	      request_headers[hk]+=({hv});
	    }
	    else
              request_headers[hk] = hv;
	  }
	}


	// And FINALLY we are done..
        remove_call_out(connection_timeout);
	body_raw = actual_data->read();
	request_headers["content-length"] = ""+strlen(body_raw);
	finalize();
	return;
    }
  }
}

//! Parse @[query] into @[variables].
protected int parse_variables()
{
  if (query!="" && catch(.http_decode_urlencoded_query(query,variables)))
  {
    // A malformed %-escape.
    my_fd->write(protocol + " 400 Bad Request\r\n\r\n");
    finish(0);
    return 0;
  }

  if (flatten_headers())
  {
    // RFC 9110 §8.6: multiple Content-Length headers, and differing
    // Content-Type headers or several Host headers.
    my_fd->write(protocol + " 400 Bad Request\r\n\r\n");
    finish(0);
    return 0;
  }

  // RFC 9110 10.1.1: Expect must be ignored in HTTP/1.0 requests.
  if ( request_headers->expect && protocol == "HTTP/1.1" )
  {
    if ( lower_case(request_headers->expect) == "100-continue" )
      my_fd->write("HTTP/1.1 100 Continue\r\n\r\n");
  }

  if( request_headers["transfer-encoding"] )
  {
    // RFC 9112 6.1 and 6.3: chunked must be the final coding, and it is
    // the only one supported.
    array(string) codings =
      map(lower_case(request_headers["transfer-encoding"])/",",
          String.trim_whites);
    if( codings[-1] != "chunked" )
    {
      my_fd->write(protocol + " 400 Bad Request\r\n\r\n");
      finish(0);
      return 0;
    }
    if( sizeof(codings) > 1 )
    {
      my_fd->write(protocol + " 501 Not Implemented\r\n\r\n");
      finish(0);
      return 0;
    }
    // RFC 9112 6.1: With Content-Length too, close the connection after
    // the response.
    if( m_delete(request_headers, "content-length") )
      close_after_response = 1;
    my_fd->set_read_callback(read_cb_chunked);
    read_cb_chunked(0,"");
    return 0;
  }

  int l = (int)request_headers["content-length"];
  if (l < 0)
  {
    my_fd->write(protocol + " 400 Bad Request\r\n\r\n");
    finish(0);
    return 0;
  }
  if (max_request_size && l > max_request_size)
  {
    my_fd->write(protocol + " 413 Request Entity Too Large\r\n\r\n");
    finish(0);
    return 0;
  }
  if (l <= sizeof(content_buffer))                 // Completely received yet?
  {
    body_raw = content_buffer->read(l);            // Body only
    raw_buffer->truncate(sizeof(raw_buffer) -
			 sizeof(content_buffer));  // Strip of next request
    return 1;
  }

  my_fd->set_read_callback(read_cb_post);
  call_out(connection_timeout,connection_timeout_delay);
  return 0; // delay
}

protected void update_mime_var(string name, string new)
{
  string|array val = variables[name];
  if( !val )
  {
    variables[name] = new;
    return;
  }
  if( !arrayp(val) )
    variables[name] = ({ val });
  variables[name] += ({ new });
}

//! Parse any POST data into @[variables].
protected void parse_post()
{
  // The media type, without parameters (RFC 9110 8.3.1).
  string type = request_headers["content-type"];
  if ( type )
    type = lower_case(String.trim((type/";")[0]));

  if ( type == "multipart/form-data" )
  {
    MIME.Message messg = MIME.Message(body_raw, request_headers, 0, 1);
    if(!messg->body_parts) return;

    foreach(messg->body_parts, object part)
    {
      string name = part->disp_params->name;
      if(!name) continue;
      if(part->disp_params->filename) {
        update_mime_var(name, part->getdata());
        update_mime_var(name+".filename", part->disp_params->filename);
        update_mime_var(name+".mimetype", part->type + "/" + part->subtype);
      }
      else
	variables[name] = part->getdata();
    }
  }
  else if ( type == "application/x-www-form-urlencoded" )
  {
    .http_decode_urlencoded_query(body_raw,variables);
  }
}

//! Parse a Cookie header into @[cookies]: name=value pairs separated
//! by ";" (RFC 6265 4.2.1). The name ends at the first "=", and
//! surrounding white space and double quotes around the value are
//! removed. Pairs without a "=" or with an empty name are ignored.
protected void parse_cookies(string header)
{
  foreach (header/";", string pair)
  {
    string name, value;
    if (sscanf(pair, "%s=%s", name, value) != 2)
      continue;
    name = String.trim(name);
    if (name == "")
      continue;
    value = String.trim(value);
    if (sizeof(value) > 1 && value[0] == '"' && value[-1] == '"')
      value = value[1..<1];
    cookies[name] = value;
  }
}

//! Parse the remainder of the request and call the
//! @[request_callback], or the @[error_callback] (if set) if the body
//! can't be parsed. Without an @[error_callback] such requests are
//! answered with 400 Bad Request.
protected void finalize()
{
  my_fd->set_blocking();
  flatten_headers();
  if (array err = catch {parse_post();})
  {
    if (error_callback) error_callback(this, err);
    else
    {
      my_fd->write(protocol + " 400 Bad Request\r\n\r\n");
      finish(0);
    }
  }
  else
  {
    if (request_headers->cookie)
      parse_cookies(request_headers->cookie);
    request_callback(this);
  }
}

//! Adds incoming data to raw and buf. Once @tt{content-length@} data
//! has been received, @[finalize()] is called.
protected void read_cb_post(mixed dummy,string s)
{
  raw_buffer->add(s);
  content_buffer->add(s);
  remove_call_out(connection_timeout);

  int l = (int)request_headers["content-length"];
  if (sizeof(content_buffer)>=l)
  {
    body_raw = content_buffer->read(l);            // Body only
    raw_buffer->truncate(sizeof(raw_buffer) -
			 sizeof(content_buffer));  // Strip off next request
    finalize();
  } else
    call_out(connection_timeout,connection_timeout_delay);
}

protected void close_cb()
{
// closed by peer before request read
   remove_call_out(connection_timeout);
   if (my_fd) {
     if (!my_fd->query_version)
       my_fd->set_blocking();
     my_fd->close();
     my_fd = 0;
   }
}

protected string _sprintf(int t)
{
  return t=='O' && sprintf("%O(%O %O)",this_program,request_type,full_query);
}

// ----------------------------------------------------------------
function log_cb;

// Returns 1 if the connection can be kept open after this request,
// according to RFC 9112 9.3. Not after CONNECT: what the client sends
// after a 2xx response is for the tunnel and is not HTTP.
protected int(0..1) client_keep_alive()
{
  if (close_after_response)
    return 0;
  // A malformed value such as "close foo" is split at the space too,
  // so that a close in it isn't missed.
  array(string) tokens =
    replace(lower_case(request_headers->connection||""),
            ({ " ", "\t" }), ({ ",", "," }))/",";
  return request_type != "CONNECT" && !has_value(tokens, "close") &&
    (protocol == "HTTP/1.1" || has_value(tokens, "keep-alive"));
}

//! Make an HTTP response header block from a response mapping.
//!
//! @param m
//!   Contains elements for generating a response to the client.
//!   @mapping m
//!     @member string "data"
//!       Data to be returned to the client.
//!     @member object "file"
//!       File object, the contents of which will be returned to the client.
//!     @member int "error"
//!       HTTP error code
//!     @member int "size"
//!       Length of content to be returned. If @i{file@} is provided, @i{size@}
//!       bytes will be returned to client.
//!     @member string "modified"
//!       Contains optional modification date.
//!     @member string "type"
//!       Contains optional content-type
//!     @member mapping "extra_heads"
//!       Contains a mapping of additional headers to be returned to client.
//!     @member string "server"
//!       Contains the server identification header.
//!   @endmapping
//!
//! @seealso
//!   @[response_and_finish()]
string make_response_header(mapping m)
{
   return (string)low_make_response_header(m,Stdio.Buffer());
}

Stdio.Buffer low_make_response_header(mapping m, Stdio.Buffer res)
{
   void radd( mixed ... args )
   {
      foreach(args; int i; mixed m) {
        args[i] = (string)m-"\n"-"\r";
      }
      res->add(@args,"\r\n");
   };

   if (protocol!="HTTP/1.0")
   {
      if (protocol=="HTTP/1.1")
      {
   // check for fire and forget here and go back to 1.0 then
      }
      else
         protocol="HTTP/1.0";
   }

   if (!m->file && !m->data)
      m->data="";
   else if (!m->stat && m->file)
      m->stat=m->file->stat();

   if (undefinedp(m->size))
   {
      if (m->data)
         m->size=sizeof(m->data);
      else if (m->stat)
      {
         m->size=m->stat->size;
         if( m->file )
            m->size -= m->file->tell();
      }
      else
         m->size=-1;
   }

   if (m->size!=-1)
   {
      if (undefinedp(m->start) && m->error==206)
      {
         if (m->stop==-1) m->stop=m->size-1;
         if (m->start>=m->size ||
             m->stop>=m->size ||
             m->stop<m->start ||
             m->size<0)
            m->error = 416;
      }
   }

   switch (m->error)
   {
      case 0:
      case 200:
         if (undefinedp(m->start))
            radd(protocol," 200 OK"); // HTTP/1.1 when supported
         else
         {
            radd(protocol," 206 Partial content");
            m->error=206;
         }
         break;
      default:
         if(Protocols.HTTP.response_codes[(int)m->error])
            radd(protocol," ", Protocols.HTTP.response_codes[(int)m->error]);
         else
            radd(protocol," ",m->error," ERROR");
         break;
   }

   if (!m->type)
      m->type = .filename_to_type(not_query);

   if( m->error == 206 )
     radd("Content-Range: bytes ", m->start,"-", m->stop==-1 ? m->size-1 : m->stop,"/",m->size);

   radd("Content-Type: ",m->type);
   if( m->transfer_encoding )
     radd("Transfer-Encoding: ", m->transfer_encoding);

   if( m->size >= 0 )
      radd("Content-Length: ",(string)m->size);

   radd("Server: ", m->server || .http_serverid);

   string http_now = .http_date(time(1));
   radd("Date: ",http_now);

   if (m->modified)
      radd("Last-Modified: ", .http_date(m->modified));
   else if (m->stat)
      radd("Last-Modified: ", .http_date(m->stat->mtime));
   else
      radd("Last-Modified: ", http_now);

   if (m->extra_heads)
      foreach (m->extra_heads;string name;array|string arr)
         foreach (Array.arrayify(arr);;string value)
            radd(String.capitalize(name),": ",value);

// FIXME: insert cookies here?
   if( client_keep_alive() )
   {
       radd("Connection: keep-alive");
       keep_alive=1;
   }
   else
   {
       radd("Connection: close");
   }

   res->add("\r\n");
   return res;
}


//! Return the IP address that originated the request, or @expr{0@} if
//! the IP address could not be determined. In the event of an
//! error, @[my_fd]@tt{->errno()@} will be set.
string|zero get_ip()
{
   if (!my_fd) return 0;
   string addr = my_fd->query_address();
   if (!addr) return 0;
   sscanf(addr,"%s ",addr);
   return addr;
}

private mixed gotstat(mapping m) {
  return m->stat || m->file && (m->stat = m->file->stat());
}

private array(string(8bit)) chunker(Shuffler.Shuffle sf, int amount) {
  sent += amount;
  return ({sprintf("%X\r\n", amount), "\r\n"});
}

//! @param mode
//!  A number of integer flags bitwise ored together to determine
//!  the mode of operation.
//!   @[SHUFFLER]: Use the @[Shuffler] to send out the data.
//!
void set_mode(int mode) {
  _mode = mode;
}

//! Return a properly formatted response to the HTTP client
//! @param m
//!   Contains elements for generating a response to the client.
//!   @mapping m
//!     @member string|array(string|object) "data"
//!       Data to be returned to the client.  Can be an array of objects
//!       which are concatenated and sent to the client.
//!     @member object "file"
//!       File object, the contents of which will be returned to the client.
//!     @member int "error"
//!       HTTP error code
//!     @member int "size"
//!       Length of content to be returned. If @i{file@} is provided, @i{size@}
//!       bytes will be returned to client.
//!     @member string "modified"
//!       Contains optional modification date.
//!     @member string "type"
//!       Contains optional content-type
//!     @member mapping "extra_heads"
//!       Contains a mapping of additional headers to be returned to client.
//!     @member string "server"
//!       Contains the server identification header.
//!   @endmapping
void response_and_finish(mapping m, function|void _log_cb)
{
   string tmp;
   int stop;                    // Last byte to send, if range is set.
   int(0..1) range;             // Respond with the range m->start..stop.
   int dochunked;
   send_buf->clear();
   response = m += ([ ]);
   log_cb = _log_cb;

   if( !my_fd )
       return;

   if (request_headers["if-modified-since"]) {
     int t = .http_decode_date(request_headers["if-modified-since"]);
     if (t && gotstat(m) && m->stat->mtime <= t) {
       m_delete(m, "file");
       m_delete(m, "data");
       m->error = 304;
     }
   }

   if (request_headers["if-none-match"] && m->extra_heads ) {
     string et;
     if (et = m->extra_heads->ETag || m->extra_heads->etag) {
       if (et == request_headers["if-none-match"]) {
         m_delete(m, "file");
         m_delete(m, "data");
         m->error = 304;
       }
     }
   }

   // NB: This is done after the conditional headers above, as they take
   //     precedence (and set m->error).
   if ((tmp = request_headers->range) && !m->start && undefinedp(m->error))
   {
       // The instance-size is the full size of the resource, while the
      //  content-length of a range response is the length of the actual
     //   data returned.

     if (undefinedp(m->instance_size))
        m->instance_size = gotstat(m) && !undefinedp(m->stat->size)
                           ? m->stat->size : stringp(m->data)
                           ? sizeof(m->data) : m->size;

     int(0..1) known_size = !undefinedp(m->instance_size);
     int(0..1) unsatisfiable;
     int a,b;

     // Invalid ranges are ignored.
     if (sscanf(tmp,"bytes%*[ =]%d-%d", a, b) == 3) {
       if (a >= 0 && a <= b) {
         range = 1;
         stop = b;
       }
     }
     else if (sscanf(tmp,"bytes%*[ =]-%d", b) == 2) {
       if (known_size) {
         range = 1;
         a = max(0, m->instance_size - b);
         stop = m->instance_size - 1;
       } else
         unsatisfiable = 1;
     } else if (sscanf(tmp,"bytes%*[ =]%d-",a) == 2) {
       // The end of the range must be known to be able to describe it
       // in the response.
       if (known_size) {
         range = 1;
         stop = m->instance_size - 1;
       }
     } else if (has_value(tmp, ",")) {
       // Multiple ranges
       unsatisfiable = 1;
     }

     if (range && known_size) {
       if (!m->instance_size)
         range = 0;     // No range is valid. Send the empty resource.
       else if (a >= m->instance_size)
         unsatisfiable = 1;
       else
         stop = min(stop, m->instance_size - 1);
     }

     if (unsatisfiable) {
       range = 0;
       m_delete(m, "file");
       m->data = "";
       m->size = 0;
       m->error = 416;
     } else if (range) {
       m->start = a;
       m->size = 1 + stop - a;
     }
   }

   void radd(sprintf_format fmt, mixed ... rest) {
     send_buf->add(sprintf(fmt, @rest)-"\n"-"\r", "\r\n");
   };

   if (protocol!="HTTP/1.0") {
     if (protocol=="HTTP/1.1") {
       // FIXME check for fire and forget here and go back to 1.0 then
     } else
       protocol="HTTP/1.0";
   }

   if (undefinedp(m->size)) {
     if (stringp(m->data))
       m->size = sizeof(m->data);
     else if (!arrayp(m->data)
           && gotstat(m) && m->stat->isreg && !undefinedp(m->stat->size)) {
       m->size = m->stat->size;
       if (m->file && m->file->tell)
         m->size -= m->file->tell();
     }
   }

   if (!undefinedp(m->size) && undefinedp(m->start) && m->error==206) {
     if (stop < 0)
       stop = m->size - 1;
     if (m->start >= m->size ||
             stop >= m->size ||
             stop < m->start)
       m->error = 416;
   }

   switch (m->error) {
     case 0:
     case 200:
       if (undefinedp(m->start))
         radd("%s 200 OK", protocol); // HTTP/1.1 when supported
       else {
         radd("%s 206 Partial content", protocol);
         m->error=206;
       }
       break;
     default:
       if (intp(m->error) && Protocols.HTTP.response_codes[m->error])
         radd("%s %s", protocol,
              Protocols.HTTP.response_codes[m->error]);
       else
         radd("%s %s", protocol, m->error);
       break;
   }

   // RFC 9110 6.4.1: Responses to HEAD and 1xx, 204 and 304 responses
   // have no content, and 1xx and 204 responses no Content-Length.
   int(0..1) no_length =
     intp(m->error) && (m->error >= 100 && m->error < 200 || m->error == 204);
   int(0..1) no_body = no_length || request_type == "HEAD" ||
     m->error == 304;

   multiset extra = (<>);
   if (m->extra_heads)
     foreach (m->extra_heads; string name; array|string arr) {
       extra[lower_case(name)] = 1;
       if (name == "connection" && has_value(arr, "keep-alive"))
         keep_alive = 1;
       foreach (Array.arrayify(arr);; string value)
         radd("%s: %s", name, value);
     }

   if (!extra["content-type"]) {
     if (!m->type)
       m->type = .filename_to_type(not_query);
     radd("Content-Type: %s", m->type);
   }

   if (!extra->connection) {
     if (client_keep_alive())
     {
       radd("Connection: keep-alive");
       keep_alive=1;
     }
     else
       radd("Connection: close");
   }

   if (range)
     radd("Content-Range: bytes %d-%d/%s", m->start,stop,
          undefinedp(m->instance_size) ? "*" : (string)m->instance_size);
   else if (m->error == 416 && !undefinedp(m->instance_size))
     radd("Content-Range: bytes */%d", m->instance_size);

   if (no_length) {
     // Neither Content-Length nor Transfer-Encoding.
   } else if (!undefinedp(m->size)) {
     if (!extra["content-length"])
       radd("Content-Length: %d", m->size);
   } else if (arrayp(m->data) || m->file) {
     if (m->file) {
       m->data = ({ m->file });
       m_delete(m, "file");
     }
     if (keep_alive && protocol == "HTTP/1.1") {
       dochunked = 1;
       radd("Transfer-Encoding: chunked");
     } else
       keep_alive = 0;
   }

   if (!extra->server)
     radd("Server: %s", m->server || .http_serverid);

   {
     string http_now = .http_date(time(1));
     if (!extra->date)
       radd("Date: %s", http_now);

     if (!extra["last-modified"]) {
       if (m->modified)
         radd("Last-Modified: %s", .http_date(m->modified));
       else if (gotstat(m))
         radd("Last-Modified: %s", .http_date(m->stat->mtime));
       else
         radd("Last-Modified: %s", http_now);
     }
   }

   radd("");

   if (_mode & SHUFFLER) {
     Shuffler.Shuffler sfr = Shuffler.Shuffler();
     //sfr->set_backend (backend);   // FIXME to spread CPU over more cores
     // Send a limited amount only if there is no offset
     int sendsize = !no_body && !m->start && m->size > 0 ?
       m->size + sizeof(send_buf) : -1;
     Shuffler.Shuffle sf = sfr->shuffle(my_fd, 0, sendsize);
     sent += sendsize > 0 ? sendsize : sizeof(send_buf);
     sf->add_source(send_buf, extend_timeout);

     if (!no_body && (m->file || m->data)) {
       if (arrayp(m->data)) {
         void addrest() {
           if (dochunked) {
             sf->add_source(m->data, chunker);
             sf->add_source("0\r\n\r\n");   // Trailing headers could be added
             sent += 5;
           } else
             sf->add_source(m->data);
         }
         if (m->start) {
           sf->set_done_callback(lambda(mixed ...) {
              // Special offset handling, the header has been sent already
             // using the previous shuffle
             sf = sfr->shuffle(my_fd, m->start, m->size);
             sent += m->size;
             addrest();
             sf->set_done_callback(send_close);
             sf->start();
           });
         } else
           addrest();
       } else {
         sf->add_source(m->file || m->data, m->start, m->size);
         sent += m->size;
       }
     }

     sf->set_done_callback(send_close);
     sf->start();
   } else {
     if (m->file) {
       if (m->start)
         m->file->seek(m->start, Stdio.SEEK_CUR);
     } else if (m->data) {
       if (range)
         m->data = ((string)m->data)[m->start..stop];
       else if (m->start)
         m->data = ((string)m->data)[m->start..];
     }

     send_stop = sizeof(send_buf);

     if (no_body) {
       m->file=0;
       m->data=0;
       m->size=0;
     }
     else if (m->data) {
       if (!stringp(m->data))
         error("Composite data types not supported, use Shuffler mode instead.\n");
       send_buf->add(m->data);
     }

     if (m->size > 0)
       send_stop += m->size;

     if (m->file) {
       send_fd = m->file;
       send_buf->range_error(0);
     }

     // Don't buffer an unlimited number of pipelined requests. The rest
     // is read when the ones in the buffer have been handled.
     my_fd->set_nonblocking(sizeof(content_buffer) < MAX_PIPELINE_SIZE &&
                            send_read, send_write, send_close);
   }
}

//! Finishes this request, as in removing timeouts, calling the
//! logging callback etc. If @[clean] is given, then the processing of
//! this request went fine and all data was sent properly, in which
//! case the connection will be reused if keep-alive was
//! negotiated. Otherwise the connection will be closed and
//! destructed.
void finish(int clean)
{
   if( log_cb )
     log_cb(this);
   response = 0;

   remove_call_out(send_timeout);
   remove_call_out(connection_timeout);

   if (my_fd) {
     if (clean && keep_alive) {
       // create new request

       this_program r =
	 server_port ? server_port->request_program() : this_program();
       r->attach_fd(my_fd,server_port,request_callback,buf,error_callback);
     } else {
       if (my_fd->query_version)
         // close() sends close_notify and drives shutdown(); set_blocking()
         // alone leaves stream callbacks that form a GC cycle, stalling the
         // peer ~30 s until cycle-collecting GC finally frees the object.
         my_fd->close();
       else
         my_fd->set_blocking();
     }

     my_fd = 0; // and drop this object
   }
}

class OutputBuffer
{
   inherit Stdio.Buffer;
   int range_error( int n )
   {
      if( send_fd )
      {
         int n = input_from( send_fd, min(128*1024,send_stop-sent-sizeof(this)) );
         if( n < 128*1024 )
         {
            send_fd = 0;
         }
         return !!n;
      }
   }
}

private void extend_timeout(mixed ... ignored) {
  remove_call_out(send_timeout);
  call_out(send_timeout, send_timeout_delay);
}

//! Returns the amount of data sent.
int sent_data()
{
   return sent;
}

void send_write()
{
   extend_timeout();
   int n = send_buf->output_to(my_fd);

   // SSL.File->write() does not guarantee that all data has been
   // written upon return; this can cause premature disconnects.
   // By waiting for any buffers to empty before calling finish, we
   // help ensure the full result has been transmitted.
   if(my_fd->query_version) {
     if( n == 0 && send_stop == sent)
        finish(1);
     else if(n == 0 && my_fd->errno() == System.EAGAIN)
        ;  // SSL renegotiation stall; write callback re-fires after handshake.
     else if(n <= 0)
        finish(sent == send_stop);
     else
        sent += n;
   } else {
     if ( n <= 0 || (send_stop==(sent+=n)) )
        finish(sent==send_stop);
   }
}

void send_timeout()
{
   finish(0);
}

void send_close(mixed ... dummy)
{
/* socket closed by peer */
   finish(0);
}

void send_read(mixed dummy,string s)
{
  content_buffer->add(s); // for HTTP/1.1
  if( sizeof(content_buffer) >= MAX_PIPELINE_SIZE )
    my_fd->set_read_callback(0);
}
