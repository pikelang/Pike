#pike __REAL_VERSION__

//! A simple HTTP proxy. It handles requests for @tt{http@} URLs, and
//! transparent requests with a @tt{Host@} header. Other URLs, and the
//! @tt{CONNECT@} method that is used for @tt{https@}, give a 501
//! response.
//!
//! Which hosts it connects to is limited both by name, with the first
//! argument to @[create()], and by address, with @[is_allowed_ip()].

inherit Protocols.HTTP.Server.Port;

Filesystem.Base fs;

string serverid=version()+": HTTP Proxy";

string ourvia="Via: "+serverid+" ["+random(1<<128)->digits(16)+"]";


protected string|array(string)|function(Standards.URI:int(0..1))|zero allowed;

// The maximum size of the header of a response.
#define MAX_HEADER_SIZE 65536

//! The number of seconds without any activity before the proxy gives up
//! on a request. The client gets a 504 response, unless the response has
//! already been started. Defaults to @expr{120@}.
int timeout=120;

//! @param allowed
//!   The hosts that clients may connect to. Other hosts give a 403
//!   response.
//!   @mixed
//!     @type string|array(string)
//!       One or more @[glob()] patterns that are matched against the
//!       host name in lower case, without any trailing @expr{"."@}.
//!       @expr{"*"@} allows all hosts. All ports of a matching host are
//!       allowed.
//!     @type function(Standards.URI:int(0..1))
//!       Called with the requested URL. Returns @expr{1@} if it is
//!       allowed.
//!   @endmixed
//! @param portno
//!   The port to listen to. Defaults to 80.
//! @param interface
//!   The interface to listen to. Defaults to all interfaces.
//!
//! @example
//!   Protocols.HTTP.Server.Proxy(({ "example.com", "*.example.com" }), 8080);
//!
//! @note
//!   With @expr{"*"@} anyone who can connect to the proxy can use it to
//!   reach any public address.
//!
//! @seealso
//!   @[is_allowed_url()], @[is_allowed_ip()]
protected void create(string|array(string)|
                      function(Standards.URI:int(0..1)) allowed,
                      void|int portno,
                      void|string interface)
{
   // NB: The port used to be the first argument.
   if (!stringp(allowed) && !arrayp(allowed) && !callablep(allowed))
      error("The allowed hosts must be given as the first argument.\n");
   this::allowed=allowed;
   ::create(Proxify,portno,interface);
}

// Networks that aren't globally reachable, from the IANA special-purpose
// address registries. NB: IPv4-mapped IPv6 addresses are normalized to
// IPv4 addresses, and 0.0.0.0/8 includes :: and ::1.
protected array(NetUtils.NetMask) internal_networks =
   map(({ "0.0.0.0/8", "10.0.0.0/8", "100.64.0.0/10", "127.0.0.0/8",
          "169.254.0.0/16", "172.16.0.0/12", "192.0.0.0/24",
          "192.0.2.0/24", "192.168.0.0/16", "198.18.0.0/15",
          "198.51.100.0/24", "203.0.113.0/24", "224.0.0.0/4",
          "240.0.0.0/4",
          "64:ff9b:1::/48",     // Local-use NAT64.
          "100::/64",           // Discard-only.
          "2001::/32",          // Teredo.
          "2001:db8::/32",      // Documentation.
          "2002::/16",          // 6to4.
          "fc00::/7",           // Unique local.
          "fe80::/10",          // Link-local.
          "fec0::/10",          // Site-local.
          "ff00::/8",           // Multicast.
       }), NetUtils.NetMask);
protected NetUtils.NetMask nat64 = NetUtils.NetMask("64:ff9b::/96");

//! Called with every address the proxy is about to connect to, after
//! the host name has been resolved. Returns @expr{true@} if the proxy
//! may connect to the address.
//!
//! The default implementation doesn't allow loopback, private,
//! link-local, multicast and other addresses that are not globally
//! reachable. Note that public addresses of the computer itself are
//! allowed.
//!
//! Overload this function to use other rules, e.g. to allow one
//! internal network:
//!
//! @code
//! class MyProxy
//! {
//!   inherit Protocols.HTTP.Server.Proxy;
//!   bool is_allowed_ip(string ip)
//!   {
//!     return has_prefix(ip, "10.1.2.") || ::is_allowed_ip(ip);
//!   }
//! }
//! @endcode
//!
//! @param ip
//!   An IPv4 or IPv6 address, normalized with
//!   @[NetUtils.normalize_address()] if it is valid.
//!
//! @seealso
//!   @[is_allowed_url()]
bool is_allowed_ip(string ip)
{
   int raw=NetUtils.string_to_ip(ip);
   if (raw<0) return false;
   if (nat64->ip_in(raw)) raw&=0xffffffff; // The embedded IPv4 address.
   foreach (internal_networks, NetUtils.NetMask net)
      if (net->ip_in(raw)) return false;
   return true;
}

//! Called with the URL of every request, before the host name is
//! resolved. Returns @expr{true@} if it is allowed by the first argument
//! to @[create()].
//!
//! @seealso
//!   @[is_allowed_ip()]
bool is_allowed_url(Standards.URI url)
{
   if (!allowed) return false; // Overloaded create().
   if (stringp(allowed) || arrayp(allowed))
      return !!glob([string|array(string)]allowed,url->host);
   return !!([function(Standards.URI:int(0..1))]allowed)(url);
}

// Headers that only concern the connection to the proxy, or that are
// replaced by it.
protected constant drop_headers = (<
   "connection", "expect", "host", "keep-alive", "proxy-authorization",
   "proxy-connection", "te", "trailer", "transfer-encoding", "upgrade",
>);

class Proxify
{
   class Query
   {
      inherit Protocols.HTTP.Query;

      string header="";           // Response header received so far.
      int(0..1) started;          // Data has been sent to the client.
      int(0..1) upstream_closed;
      int(0..1) done;             // The request has been finished.

      // Remove addresses that aren't allowed. NB: This is done here to
      // ensure that the addresses that are checked are the ones that are
      // connected to.
      void async_got_host(array(string) server,int port)
      {
         // The answer may arrive after a timeout.
         if (done) return;

         if (server && sizeof(server))
         {
            server=map(server,lambda(string ip)
                              { return NetUtils.normalize_address(ip)||ip; });
            server=filter(server,is_allowed_ip);
            if (!sizeof(server))
            {
               fail(403,"403 Forbidden (Proxy) address not allowed");
               return;
            }
         }
         if (catch { ::async_got_host(server,port); })
            upstream_failed();
      }

      // Restart the timeout, see Protocols.HTTP.Query.async_timeout().
      void activity() { timeout_watchdog=time(1); }

      void finish()
      {
         done=1;
         remove_async_timeout();
         close_connection();
         rid->finish(0);
      }

      void fail(int code,string message)
      {
         done=1;
         remove_async_timeout();
         close_connection();
         respond(code,message);
      }

      // Called on connection failures and timeouts.
      void upstream_failed(mixed ... ignored)
      {
         if (done) return;
         if (started)
            finish(); // Too late for an error message.
         else if (status==504)
            fail(504,"504 Gateway Timeout (Proxy)");
         else
            fail(502,"502 Bad Gateway (Proxy)");
      }

      // Sends the request.
      protected void async_write()
      {
         int left=sizeof(send_buffer);
         ::async_write();
         if (sizeof(send_buffer)<left) activity();
      }

      void write_more()
      {
         int i=rid->my_fd->write(buf);
         if (i<0)
         {
            client_close();
            return;
         }
         if (i) activity();
         buf=buf[i..];
         if (strlen(buf)) return;
         if (upstream_closed)
            finish();
         else
            rid->my_fd->set_nonblocking(0,0,client_close);
      }

      void send_to_client(string s)
      {
         started=1;
         buf+=s;
         if (sizeof(buf)>sizeof(s)) return; // write_more() is active.
         rid->my_fd->set_nonblocking(0,write_more,client_close);
         write_more();
      }

      void client_close()
      {
         remove_async_timeout();
         if (con) destruct(con);
         rid->finish(0);
         destruct(this);
      }

      void async_close()
      {
         upstream_closed=1;
         close_connection();
         // Otherwise write_more() finishes when everything has been sent.
         if (started && strlen(buf)) return;
         if (started)
            finish();
         else
            upstream_failed();
      }

      void async_read(mixed dummy,string data)
      {
         activity();
         if (!started)
         {
            header+=data;
            if (!has_prefix(header,"HTTP/"[..sizeof(header)-1]))
            {
               upstream_failed();
               return;
            }
            // NB: Some servers only use "\n" as line separator.
            int end=min(@(({ search(header,"\n\r\n"),
                             search(header,"\n\n") })-({ -1 })),
                        Int.NATIVE_MAX);
            if (end==Int.NATIVE_MAX)
            {
               if (sizeof(header)>MAX_HEADER_SIZE) upstream_failed();
               return;
            }
            data=header[..end]+ourvia+"\r\n"+header[end+1..];
            header="";
         }
         send_to_client(data);
      }
   }

   Query q=Query();
   Protocols.HTTP.Server.Request rid;

   protected void respond(int code, string message)
   {
      rid->response_and_finish( (["error":code,
                                  "type":"text/html",
                                  "data":message]) );
   }

   protected void create(Protocols.HTTP.Server.Request _rid)
   {
      rid=_rid;
//       werror("%O\n",mkmapping(indices(rid),values(rid)));

      Standards.URI url;
      mixed err = catch {
        string scheme,rest;
        if (rid->request_type=="CONNECT" ||
            (sscanf(rid->not_query,"%[-+.a-zA-Z0-9]://%s",scheme,rest)==2 &&
             lower_case(scheme)!="http"))
        {
           respond(501,"501 Not Implemented (Proxy) only http is supported");
           return;
        }
// normal Proxy URL
        if (rest)
           url=Standards.URI("http://"+rest);
// if we're transparent, we at least get a host header (hopefully)
        else if (rid->request_headers->host)
        {
           url=Standards.URI("http://"+rid->request_headers->host+
                             (has_prefix(rid->not_query,"/")?"":"/")+
                             rid->not_query);
        }
        else
        {
           respond(500,"500 Internal error (Proxy) "
                   "can't understand URL (not http?)");
           return;
        }

        url->host=lower_case(url->host);
        if (has_suffix(url->host,".")) url->host=url->host[..<1];
        if (!sizeof(url->host) ||
            sizeof(array_sscanf(url->host,"%*[-a-z0-9._:]%s")[0]))
           error("Bad host.\n");
      };
      if (err) {
         respond(400,"400 Bad Request");
         return;
      }

      // RFC 9112 5.1: A header name is a token, with no white space
      // before the colon. A server could read such a name differently.
      foreach (rid->request_headers; string name;)
         if (name=="" ||
             sizeof(array_sscanf(name,"%*[-!#$%&'*+.^_`|~0-9a-zA-Z]%s")[0]))
         {
            respond(400,"400 Bad Request");
            return;
         }

      if (!is_allowed_url(url))
      {
         respond(403,"403 Forbidden (Proxy) host not allowed");
         return;
      }

      string path=url->path;
      if(path=="") path="/";

      mapping(string:string|array(string)) headers=rid->request_headers;
      string via=ourvia[sizeof("Via: ")..];
      if (headers->via && has_value(Array.arrayify(headers->via)*",",via))
      {
         respond(500,"500 Internal error (Proxy) proxy is recursing");
         return;
      }

      // NB: The Host header must match the URL that has been checked, and
      //     not what the client sent.
      string host=has_value(url->host,":")?"["+url->host+"]":url->host;
      if (url->port!=80) host+=":"+url->port;
      // The headers that Connection names are also for this connection
      // only (RFC 9110 7.6.1), so they aren't forwarded either. The
      // exception is Content-Length, which the body still needs.
      multiset(string) drop=drop_headers+(<>);
      foreach (Array.arrayify(headers->connection||({})), string list)
         foreach (list/",", string name)
            drop[lower_case(String.trim(name))]=1;
      drop["content-length"]=0;

      String.Buffer out=String.Buffer();
      out->add("Host: ",host,"\r\n");
      foreach (headers; string name; string|array(string) values)
         if (!drop[name])
            foreach (Array.arrayify(values), string value)
               out->add(name,": ",replace(value,({"\r","\n"})," "),"\r\n");
      out->add(ourvia,"\r\n");

      q->timeout=timeout;
      q->set_callbacks(0,q->upstream_failed);
      err=catch {
         q->async_request(url->host,url->port,
                          rid->request_type+" "+path+
                          ((rid->query!="")?("?"+rid->query):"")+" "+
                          "HTTP/1.0",
                          out->get(),rid->body_raw);
      };
      // E.g. a host name that can't be looked up.
      if (err) q->upstream_failed();
   }
}
