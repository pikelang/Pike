#pike __REAL_VERSION__

//! A simple HTTP proxy. It handles requests for @tt{http@} URLs, and
//! transparent requests with a @tt{Host@} header.
//!
//! Which hosts it connects to is limited both by name, with the first
//! argument to @[create()], and by address, with @[is_allowed_ip()].

inherit Protocols.HTTP.Server.Port;

Filesystem.Base fs;

string serverid=version()+": HTTP Proxy";

string ourvia="Via: "+serverid+" ["+random(1<<128)->digits(16)+"]";


protected string|array(string)|function(Standards.URI:int(0..1))|zero allowed;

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

      int stillheader=1;

      // Remove addresses that aren't allowed. NB: This is done here to ensure that the
      // addresses that are checked are the ones that are connected to.
      void async_got_host(array(string) server,int port)
      {
         if (server && sizeof(server))
         {
            server=map(server,lambda(string ip)
                              { return NetUtils.normalize_address(ip)||ip; });
            server=filter(server,is_allowed_ip);
            if (!sizeof(server))
            {
               remove_async_timeout();
               respond(403,"403 Forbidden (Proxy) address not allowed");
               return;
            }
         }
         ::async_got_host(server,port);
      }

      void write_more()
      {
	 int i=rid->my_fd->write(buf);
// 	 werror("%s: wrote %d\n",rid->full_query,i);
	 buf=buf[i..];
	 if (!strlen(buf))
	    rid->my_fd->set_nonblocking(0,0,client_close);
      }

      void addmyvia()
      {
	 int i=search(buf,"\r\n\r\n");
	 if (i!=-1)
	 {
	    buf=buf[..i+1]+ourvia+"\r\n"+buf[i+2..];
	    stillheader=0;
	 }
      }

      void send_to_client(string s)
      {
	 if (!strlen(buf))
	 {
	    rid->my_fd->set_nonblocking(0,write_more,client_close);
	    buf=s;

	    stillheader && addmyvia();

	    write_more();
	 }
	 else buf+=s;
	 stillheader && addmyvia();
      }

      void client_close()
      {
// 	 werror("%s: client close\n",rid->full_query);
	 destruct(con);
	 destruct(this);
      }

      void async_close()
      {
// 	 werror("%s: server close\n",rid->full_query);
	 rid->finish(0);
      }

      void async_read(mixed dummy,string data)
      {
// 	 werror("%s: read %d\n",rid->full_query,strlen(data));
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
// normal Proxy URL
        if (rid->not_query[..6]=="http://")
           url=Standards.URI(rid->not_query);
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
      String.Buffer out=String.Buffer();
      out->add("Host: ",host,"\r\n");
      foreach (headers; string name; string|array(string) values)
         if (!drop_headers[name])
            foreach (Array.arrayify(values), string value)
               out->add(name,": ",replace(value,({"\r","\n"})," "),"\r\n");
      out->add(ourvia,"\r\n");

      q->async_request(url->host,url->port,
		       rid->request_type+" "+path+
		       ((rid->query!="")?("?"+rid->query):"")+" "+
		       "HTTP/1.0",
                       out->get(),rid->body_raw);
   }
}
