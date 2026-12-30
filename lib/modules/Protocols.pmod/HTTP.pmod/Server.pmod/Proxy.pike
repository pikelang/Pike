#pike __REAL_VERSION__

// example HTTP proxy implementation

inherit Protocols.HTTP.Server.Port;

Filesystem.Base fs;

string serverid=version()+": HTTP Proxy";

string ourvia="Via: "+serverid+" ["+random(1<<128)->digits(16)+"]";


protected void create(void|int portno,
		      void|string interface)
{
   ::create(Proxify,portno,interface);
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
           url=Standards.URI("http://"+
                             rid->request_headers->host+"/"+rid->not_query);
        }
        else
        {
           rid->response_and_finish( (["error":500,
                                       "type":"text/html",
                                       "data":"500 Internal error (Proxy) "
                                       "can't understand URL (not http?)"]) );
           return;
        }
      };
      if (err) {
         rid->response_and_finish( (["error":400,
                                     "type":"text/html",
                                     "data":"400 Bad Request"]) );
         return;
      }

      // RFC 9112 5.1: A header name is a token, with no white space
      // before the colon. A server could read such a name differently.
      foreach (rid->request_headers; string name;)
         if (name=="" ||
             sizeof(array_sscanf(name,"%*[-!#$%&'*+.^_`|~0-9a-zA-Z]%s")[0]))
         {
            rid->response_and_finish( (["error":400,
                                        "type":"text/html",
                                        "data":"400 Bad Request"]) );
            return;
         }

      string path=url->path;
      if(path=="") path="/";

      mapping(string:string|array(string)) headers=rid->request_headers;
      string via=ourvia[sizeof("Via: ")..];
      if (headers->via && has_value(Array.arrayify(headers->via)*",",via))
      {
         rid->response_and_finish( (["error":500,
				     "type":"text/html",
				     "data":"500 Internal error (Proxy) "
				     "proxy is recursing"]) );
	 return;
      }

      // NB: The Host header must match the URL that is used, and not
      //     what the client sent.
      string host=has_value(url->host,":")?"["+url->host+"]":url->host;
      if (url->port!=80)
        host+=":"+url->port;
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

      q->async_request(url->host,url->port,
		       rid->request_type+" "+path+
		       ((rid->query!="")?("?"+rid->query):"")+" "+
		       "HTTP/1.0",
                       out->get(),rid->body_raw);
   }
}
