/*
 * Glue for the pgsql-module, for postgres:// URLs.
 */

//! Implements SQL-urls for
//!   @tt{postgres://[user[:password]@@][hostname][:port][/database]@}
//!
//! This is the same as @[Sql.pgsql], except that the environment variables
//! below are used for what is left out.
//!
//! @string
//!   @value "PGHOST"
//!     The name or IPv4 address of the host. Defaults to
//!     @expr{"localhost"@}.
//!   @value "PGPORT"
//!     The port, if it isn't given together with the host. Defaults to
//!     @expr{5432@}.
//!   @value "PGDATABASE"
//!     The database. Defaults to the name of the user.
//!   @value "PGUSER"
//!     The name of the user. There is no other default.
//!   @value "PGPASSWORD"
//!     The password. Note that other users may be able to see the
//!     environment of a process in some operating systems.
//! @endstring
//!
//! @note
//!   This used to be a separate driver that used the library libpq.
//!
//! @seealso
//!   @[Sql.pgsql], @[Sql.Sql]

#pike __REAL_VERSION__
#require constant(Sql.pgsql)

inherit Sql.pgsql;

private string|zero default_to(string|zero value, string variable) {
  if (value && value != "")
    return value;
  value = getenv(variable);
  return value != "" && value;
}

//! @param host
//!   The name of the host, or @expr{"host:port"@}.
//!
//! Arguments that are left out, zero or @expr{""@} are taken from the
//! environment.
//!
//! @seealso
//!   @[Sql.pgsql()->create()]
protected void create(void|string host, void|string database,
                      void|string user, void|string pass,
                      void|mapping(string:mixed) options) {
  host = default_to(host, "PGHOST") || "localhost";
  if (!has_value(host, ":"))
    if (string port = default_to(0, "PGPORT"))
      host += ":" + port;
  ::create(host, default_to(database, "PGDATABASE"),
           default_to(user, "PGUSER"), default_to(pass, "PGPASSWORD"),
           options);
}
