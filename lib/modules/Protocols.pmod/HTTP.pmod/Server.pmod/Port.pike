#pike __REAL_VERSION__

Stdio.Port port;
int portno;
string|int(0..0) interface;
function(.Request:void) callback;

//!
object|function|program request_program=.Request;

//! The simplest server possible. Binds a port and calls
//! a callback with @[request_program] objects.

//!
protected void create(function(.Request:void)|zero callback,
		      void|int portno,
		      void|string interface,
		      void|int reuse_port)
{
  this::portno=portno || 80;

  this::callback=callback;
  this::interface=interface;
  port=Stdio.Port();
  if (!port->bind(portno,new_connection,interface,reuse_port))
    error("HTTP.Server.Port: failed to bind port %s%d: %s.\n",
          interface?interface+":":"",
          portno,strerror(port->errno()));
}

//! Closes the HTTP port.
void close()
{
   destruct(port);
   port=0;
}

protected void _destruct() { close(); }

// the port accept callback

//! Internal accept-callback that will create a new clone of
//! @[request_program] and call @[.Request()->attach_fd()] in it.
//!
//! @seealso
//!   @[.Request()->attach_fd()]
protected void new_connection()
{
    while( Stdio.File fd=port->accept() )
      request_program()->attach_fd(fd,this,callback);

    // When the process or the system is out of descriptors, accept()
    // fails while the port stays readable. Wait a while before trying
    // again, instead of being called again at once.
    if( port && (< System.EMFILE, System.ENFILE >)[port->errno()] )
    {
      port->set_accept_callback(0);
      call_out(resume_accept, 0.1);
    }
}

protected void resume_accept()
{
  if( port ) {
    port->set_accept_callback(new_connection);
    // The connection that triggered the pause may still be pending.
    new_connection();
  }
}
