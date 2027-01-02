/*
 * Glue for the Oracle-module
 */

#pike __REAL_VERSION__
#require constant(Oracle.oracle)

//! Sql interface class to connect to Oracle databases.
//!
//! It is used for URLs with the protocol @expr{"oracle"@}, like
//! @expr{"oracle://user:password@@host"@}. The host is the name of the
//! database in the configuration of the client library, e.g. in
//! @tt{tnsnames.ora@}. A database at the end of the URL is ignored.
//!
//! @seealso
//!   @[Oracle.oracle], @[Sql.Sql()]

// Cannot dump this since the #require check may depend on the
// presence of system libs at runtime.
optional constant dont_dump_program = 1;

inherit Oracle.oracle;

//! Returns @expr{"Oracle"@}.
string server_info()
{
  return "Oracle";
}
