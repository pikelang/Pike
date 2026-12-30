#pike __REAL_VERSION__

// The longest chunk-size line, extensions included, in a chunked body.
#define MAX_CHUNK_LINE	4096
// The longest trailer section of a chunked body.
#define MAX_TRAILER_SIZE	16384

// There are three different read callbacks that can be active, which
// have the following call graphs. read_cb is the default read
// callback, installed by attach_fd.
//
//   | (Incoming data)
//   v
// read_cb
//   | When complete headers are read
//   v
// parse_request
//   v
// parse_variables
//   | If callback isn't changed to read_cb_chunked or read_cb_post
//   v
// finalize
//
//   | (Incoming data)
//   v
// read_cb_post
//   | When enough data has been received
//   v
// finalize
//
//   | (Incoming data)
//   v
// read_cb_chunked
//   | If all data chunked transfer-encoding needs
//   v
// finalize


int max_request_size = 0;

void set_max_request_size(int size)
{
  max_request_size = size;
}

protected class Port {
  Stdio.Port port;
  int portno;
  string|int(0..0) interface;
  function(.Request:void) callback;
  program request_program=.Request;
  void create(function(.Request:void) _callback,
	      void|int _portno,
	      void|string _interface);
  void close();
  void destroy();
}

//! The socket that this request came in on.
Stdio.NonblockingStream my_fd;

Port server_port;
.HeaderParser headerparser;

protected Stdio.Buffer content_buffer = Stdio.Buffer();
string `buf()
{
  return (string)content_buffer;    // content buffer
}
void `buf=(string(8bit) val)
{
  content_buffer = Stdio.Buffer(val);
}

protected Stdio.Buffer raw_buffer = Stdio.Buffer();

//! raw unparsed full request (headers and body)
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

//! send timeout (no activity for this period with data in send buffer)
//! in seconds, default is 180
int send_timeout_delay=180;

//! connection timeout, delay until connection is closed while
//! waiting for the correct headers:
int connection_timeout_delay=180;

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
void attach_fd(Stdio.NonblockingStream _fd, Port server,
	       function(this_program:void) _request_callback,
	       void|string already_data,
	       void|function(this_program,array:void) _error_callback)
{
   my_fd=_fd;
   server_port=server;
   headerparser = .HeaderParser();
   request_callback=_request_callback;
   error_callback = _error_callback;
   if (already_data && strlen(already_data)) {
      read_cb(0,already_data);
      // The request may have been refused and the connection closed.
      if (!my_fd)
        return;
   }
   my_fd->set_nonblocking(read_cb,0,close_cb);
   call_out(connection_timeout,connection_timeout_delay);
}


// Some (wap-gateways, specifically) servers send multiple
// content-length, as an example..
constant singular_headers = ({
    "content-length",
    "content-type",
    "connection",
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
protected OutputBuffer send_buf = OutputBuffer();
protected Stdio.File send_fd=0;
protected int send_stop;
protected int keep_alive=0;
// The request was framed in a way that makes it unsafe to read another
// request on the connection.
protected int(0..1) close_after_response;
protected int(0..1) body_unread;

protected int flatten_headers()
{
  int bad;

  array|string ct = request_headers["content-length"];
  if ( arrayp(ct) && sizeof(ct) > 1 )
  {
    string value = ct[0];
    foreach(ct, string v)
      if( v != value )
        bad = 1;
  }

  // Join list-valued headers before flattening single-value headers.
  foreach( ({ "transfer-encoding", "connection" }), string name )
    if( arrayp(request_headers[name]) )
      request_headers[name] *= ", ";

  foreach( singular_headers, string x )
    if( arrayp(request_headers[x]) )
      request_headers[x] = request_headers[x][-1];

  foreach( singular_use_headers, string x )
    if( arrayp(request_headers[x]) )
      request_headers[x] = request_headers[x]*";";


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

// Appends data to raw and feeds the header parse with data. Once the
// header parser has enough data parse_request() and parse_variables()
// are called. If parse_variables() deems the request to be finished
// finalize() is called. If not parse_variables() has replaced the
// read callback.
protected void read_cb(mixed dummy,string s)
{
   if( !sizeof( raw_buffer ) )
   {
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
      call_out(connection_timeout,connection_timeout_delay);
}

protected void connection_timeout()
{
   finish(0);
}

// Parses the request and populates request_type, protocol,
// full_query, query and not_query.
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

// The position of the first CR LF in content_buffer, or -1.
private int search_crlf()
{
  if (content_buffer->truncate)
    // Recent Pike 8.0.
    return search( content_buffer, "\r\n" );
  // Old Pike 8.0.
  return search( buf, "\r\n" );
}

// Appends data to raw and buf. Parses the data with the clunky-
// chunky-algorithm and, when all data has been received, updates
// body_raw and request_headers and calls finalize.
private void read_cb_chunked( mixed dummy, string data )
{
  raw_buffer->add(data);
  content_buffer->add(data);
  remove_call_out(connection_timeout);
  while( chunked_state == FINISHED || sizeof( content_buffer ) )
  {
    switch( chunked_state )
    {
      case READ_SIZE:
      {
        // RFC 9112 7.1: chunk-size [ chunk-ext ] CRLF
        int e = search_crlf();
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
            ( ext != "" && !has_prefix( String.trim_whites( ext ), ";" ) ) )
        {
          bad_chunked_body();
          return;
        }
        sscanf( size, "%x", chunk_size );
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
        int e = search_crlf();
        if( e < 0 )
        {
          if( sizeof( trailers ) + sizeof( content_buffer ) > MAX_TRAILER_SIZE )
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
        if( sizeof( trailers ) + e > MAX_TRAILER_SIZE ||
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
	body_raw = actual_data->read();
	request_headers["content-length"] = ""+strlen(body_raw);
	finalize();
	return;
    }
  }
  call_out(connection_timeout,connection_timeout_delay);
}

protected int parse_variables()
{
  if (query!="")
    .http_decode_urlencoded_query(query,variables);

  if (flatten_headers())
  {
    // RFC 9110 §8.6: multiple Content-Length headers
    my_fd->write(protocol + " 400 Bad Request\r\n\r\n");
    finish(0);
    return 0;
  }

  if ( request_headers->expect )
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
  if (max_request_size && l > max_request_size)
  {
    my_fd->write(protocol + " 413 Request Entity Too Large\r\n\r\n");
    finish(0);
    return 0;
  }
  if (l <= sizeof(content_buffer))
  {
    if (content_buffer->truncate) {
      // Recent Pike 8.0.
      int zap = content_buffer->truncate(l);
      raw_buffer->truncate(sizeof(raw_buffer) - zap);
    } else {
      // Old Pike 8.0.
      int zap = sizeof(content_buffer) - l;
      raw_buffer = Stdio.Buffer(raw_buffer->read(sizeof(raw_buffer) - zap));
    }
    body_raw = content_buffer->read(l);
    return 1;
  }
  else if (request_type == "PUT" )
  {
    body_raw = buf;
    body_unread = 1;
    return 1; // do not read body when method is PUT
  }

  my_fd->set_read_callback(read_cb_post);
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

protected void parse_post()
{
  if ( request_headers["content-type"] && 
       has_prefix(request_headers["content-type"], "multipart/form-data") )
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
  else if( request_headers["content-type"] &&
	   ( has_value(request_headers["content-type"], "url-encoded") ||
             has_value(request_headers["content-type"], "urlencoded") ))

  {
    .http_decode_urlencoded_query(body_raw,variables);
  }
}

protected void finalize()
{
  my_fd->set_blocking();
  flatten_headers();
  if (array err = catch {parse_post();})
  {
    if (error_callback) error_callback(this, err);
    else throw(err);
  }
  else
  {
    if (request_headers->cookie)
      foreach (request_headers->cookie/";";;string cookie)
        if (sscanf(String.trim_whites(cookie),"%s=%s",string a,string b)==2)
          cookies[a]=b;
    request_callback(this);
  }
}

// Adds incoming data to raw and buf. Once content-length data has
// been received, finalize is called.
protected void read_cb_post(mixed dummy,string s)
{
  raw_buffer->add(s);
  content_buffer->add(s);
  remove_call_out(connection_timeout);

  int l = (int)request_headers["content-length"];
  if (sizeof(content_buffer)>=l)
  {
    if (content_buffer->truncate) {
      // Recent Pike 8.0.
      raw_buffer->truncate(sizeof(raw_buffer) + l - sizeof(content_buffer));
    } else {
      // Old Pike 8.0.
      raw_buffer = Stdio.Buffer(raw_buffer->read(sizeof(raw_buffer) + l -
						 sizeof(content_buffer)));
    }
    body_raw = content_buffer->read(l);
    finalize();
  }
  else
    call_out(connection_timeout,connection_timeout_delay);
}

protected void close_cb()
{
// closed by peer before request read
   if (my_fd) { my_fd->close(); destruct(my_fd); my_fd=0; }
}

protected string _sprintf(int t)
{
  return t=='O' && sprintf("%O(%O %O)",this_program,request_type,full_query);
}

// ----------------------------------------------------------------
function log_cb;

string make_response_header(mapping m)
{
   return (string)low_make_response_header(m,Stdio.Buffer());
}

Stdio.Buffer low_make_response_header(mapping m, Stdio.Buffer res)
{
   void radd( mixed ... args )
   {
      res->add(@(array(string))args,"\r\n");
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

   // RFC 9110 6.4.1: 1xx and 204 responses have no content, and
   // neither Content-Length nor Transfer-Encoding.
   int(0..1) no_length = intp(m->error) &&
     (m->error >= 100 && m->error < 200 || m->error == 204);

   if( m->transfer_encoding && !no_length )
     radd("Transfer-Encoding: ", m->transfer_encoding);

   if( m->size >= 0 && !no_length )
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
   string cc = lower_case(request_headers["connection"]||"");

   // Not after CONNECT: what the client sends after a 2xx response is
   // for the tunnel and is not HTTP. Not when the rest of a PUT body
   // hasn't been read either.
   if( !close_after_response && request_type != "CONNECT" && !body_unread &&
       ((protocol=="HTTP/1.1" && !has_value(cc,"close")) || cc=="keep-alive") )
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

//! Return the IP address that originated the request, or 0 if
//! the IP address could not be determined. In the event of an
//! error, @[my_fd]@tt{->errno()@} will be set.
string get_ip()
{
   if (!my_fd) return 0;
   string addr = my_fd->query_address();
   if (!addr) return 0;
   sscanf(addr,"%s ",addr);
   return addr;
}

//! Return a properly formatted response to the HTTP client
//! @param m
//! Contains elements for generating a response to the client.
//! @mapping m
//! @member string "data"
//!   Data to be returned to the client.
//! @member object "file"
//!   File object, the contents of which will be returned to the client.
//! @member int "error"
//!   HTTP error code
//! @member int "size"
//!   Length of content to be returned. If @i{file@} is provided, @i{size@}
//!   bytes will be returned to client.
//! @member string "modified"
//!   Contains optional modification date.
//! @member string "type"
//!   Contains optional content-type
//! @member mapping "extra_heads"
//!   Contains a mapping of additional headers to be returned to client.
//! @member string "server"
//!   Contains the server identification header.
//! @endmapping
void response_and_finish(mapping m, function|void _log_cb)
{
   m += ([ ]);
   log_cb = _log_cb;

   if( !my_fd )
       return;

   if (request_headers->range && !m->start && undefinedp(m->error))
   {
      int a,b;
      if (sscanf(request_headers->range,"bytes%*[ =]%d-%d",a,b)==3)
	 m->start=a,m->stop=b;
      else if (sscanf(request_headers->range,"bytes%*[ =]-%d",b)==2)
      {
         if( m->size==-1 || m->size < b )
         {
	    m_delete(m,"file");
	    m->data="";
	    m->error=416;
         }
         else
         {
            m->start=m->size-b;
            m->stop=-1;
         }
      }
      else if (sscanf(request_headers->range,"bytes%*[ =]%d-",a)==2)
	 m->start=a,m->stop=-1;
      else if (has_value(request_headers->range, ","))
      {
         // Multiple ranges
         m_delete(m,"file");
         m->data="";
         m->error=416;
      }
   }

   if (request_headers["if-modified-since"])
   {
      int t = .http_decode_date(request_headers["if-modified-since"]);
      if (t)
      {
	 if (!m->stat && m->file)
	    m->stat=m->file->stat();
	 if (m->stat && m->stat->mtime<=t)
	 {
	    m_delete(m,"file");
	    m->data="";
	    m->error=304;
	 }
      }
   }

   if (request_headers["if-none-match"] && m->extra_heads )
   {
      string et;
      if((et = m->extra_heads->ETag) || (et =m->extra_heads->etag))
      {
         if( string key = request_headers["if-none-match"] )
         {
            if (key == et)
            {
               m_delete(m,"file");
               m->data="";
               m->error=304;
            }
         }
      }
   }

   low_make_response_header(m,send_buf);

   if (m->stop>0) m->size=1+m->stop-m->start;
   if (m->start) {
      if( m->file )
         m->file->seek(m->start, Stdio.SEEK_CUR);
      else if( m->data )
         m->data = ((string)m->data)[m->start..];
   }

   send_stop = sizeof(send_buf);

   // RFC 9110 6.4.1: Responses to HEAD and 1xx, 204 and 304 responses
   // have no content.
   if (request_type=="HEAD" ||
       (intp(m->error) &&
        (m->error >= 100 && m->error < 200 ||
         m->error == 204 || m->error == 304)))
   {
      m->file=0;
      m->data=0;
      m->size=0;
   }
   else if (m->data)
   {
      send_buf->add(m->data);
   }
   if( m->size > 0 )
      send_stop+=m->size;

   if (m->file)
   {
      send_fd=m->file;
      send_buf->range_error(0);
   }
   my_fd->set_nonblocking(send_read,send_write,send_close);
}

void finish(int clean)
{
   if( log_cb )
     log_cb(this);

   remove_call_out(send_timeout);
   remove_call_out(connection_timeout);

   send_buf = 0;

   if (!clean
       || !my_fd
       || !keep_alive)
   {
      if (my_fd) { catch(my_fd->close()); destruct(my_fd); my_fd=0; }
      return;
   }

   // create new request

   this_program r=server_port->request_program();
   r->attach_fd(my_fd,server_port,request_callback,buf,error_callback);

   my_fd=0; // and drop this object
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

//! Returns the amount of data sent.
int sent_data()
{
   return sent;
}

void send_write()
{
   remove_call_out(send_timeout);
   call_out(send_timeout,send_timeout_delay);

   int n = send_buf->output_to(my_fd);

   // SSL.File->write() does not guarantee that all data has been
   // written upon return; this can cause premature disconnects.
   // By waiting for any buffers to empty before calling finish, we 
   // help ensure the full result has been transmitted.
   if(my_fd->query_version) {
     if( n == 0 && send_stop == sent)
        finish(1);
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

void send_close()
{
/* socket closed by peer */
   finish(0);
}

void send_read(mixed dummy,string s)
{
  content_buffer->add(s); // for HTTP/1.1
}
