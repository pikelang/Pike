#pike 9.1

//! In Pike 9.0 and earlier the proxy had no restrictions on what hosts
//! it could connect to, and thus no argument for it.

//! @ignore
inherit Protocols.HTTP.Server.Proxy;
//! @endignore

protected void create(void|int portno, void|string interface)
{
  ::create("*", portno, interface);
}

//! Allows all addresses.
bool is_allowed_ip(string ip)
{
  return true;
}
