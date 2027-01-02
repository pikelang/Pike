/*
 * Glue for the ODBC-module
 *
 * Carl Grubbström 2005-01-26
 */

#pike __REAL_VERSION__
#require constant(Odbc.odbc)

//! Connection to an ODBC data source with an ODBC connection string.
//!
//! This is the class that is used for URLs on the form
//! @expr{"dsn://[user[:password]@@]dsn[/database]"@} in @[Sql.Sql()].
//!
//! It works like @[Sql.odbc], except for how the connection is made:
//! The data source can also be a @tt{.dsn@} file, and options can be
//! given to the driver.
//!
//! @seealso
//!   @[Sql.odbc], @[Odbc.odbc()->create_dsn()], @[Sql.Sql()]

// Cannot dump this since the #require check above depends on the
// presence of system libs at runtime.
optional constant dont_dump_program = 1;

inherit .odbc;

// Checks that a value can be put in an ODBC connection string as it
// is: either without ";" and not starting with "{", or enclosed in
// braces, with any "}" in it doubled.
protected string check_value(string what, string val)
{
  if (has_prefix(val, "{")) {
    if (has_suffix(val, "}") && (sizeof(val) > 1) &&
        !has_value(replace(val[1..<1], "}}", ""), "}")) {
      return val;
    }
  } else if (!has_value(val, ";")) {
    return val;
  }
  // The value may be the password. Don't leave it in the backtrace.
  val = "CENSORED";
  predef::error("Unsupported characters in the %s "
                "for the connection string.\n", what);
}

//! Connect to a data source.
//!
//! @param host
//!   Name of the data source, which is configured in the driver manager.
//!   It can be left out if @[db] is a @tt{.dsn@} file, or if there is a
//!   @expr{"driver"@} in @[options].
//!
//! @param db
//!   If this ends with @expr{".dsn"@}, it is the name of a file with
//!   connection attributes. Otherwise it's sent to the driver as the
//!   attribute @expr{"dbq"@}, which e.g. the Access driver uses for the
//!   name of the database file. Many drivers ignore it. Use e.g.
//!   @expr{"database"@} in @[options] for them.
//!
//! @param user
//!   User name.
//!
//! @param _password
//!   Password.
//!
//! @param options
//!   Other attributes for the connection string. Which ones there are
//!   depends on the driver.
//!
//! Values that have a semicolon or start with an opening brace must be
//! enclosed in braces, with any closing brace in them doubled.
//!
//! @throws
//!   Throws an error if the connection fails, or if some value can't be
//!   put in a connection string.
//!
//! @example
//!   // Use a driver without configuring any data source.
//!   object db = Sql.dsn("", "", 0, 0, ([ "driver": "SQLite3",
//!                                        "database": "/tmp/test.db" ]));
protected void create(string|void host, string|void db, string|void user,
                      string|void _password,
                      mapping(string:int|string)|void options)
{
  string password = _password;
  _password = "CENSORED";

  string connectstring="";
  if(user)
    connectstring+="uid="+check_value("user name", user)+";";
  if(password)
    connectstring+="pwd="+check_value("password", password)+";";
  if(host)
    if(sizeof(host)>0)
      connectstring+="dsn="+check_value("data source name", host)+";";
  if(db)
    if(sizeof(db)>0)
    {
      if (has_suffix(lower_case(db), ".dsn")) // check if file is a dsn file
        connectstring+="filedsn="+check_value("database", db)+";";
      else
        connectstring+="dbq="+check_value("database", db)+";";
    }
  if(mappingp(options))
  {
    foreach(indices(options),string ind)
    {
      if ((ind == "") || has_value(ind, ";") || has_value(ind, "=") ||
          has_value(ind, "{") || has_value(ind, "}")) {
        predef::error("Unsupported option name %O "
                      "for the connection string.\n", ind);
      }
      connectstring+=ind+"="+check_value("option "+ind,
                                         (string)options[ind])+";";
    }
  }
  mixed err = catch { ::create_dsn(connectstring); };
  if (err) {
    // The connection string has the password in it. Don't leave it in
    // the backtrace.
    if (objectp(err) && arrayp(err->error_backtrace)) {
      err->error_backtrace = backtrace();
    } else if (arrayp(err) && (sizeof(err) > 1)) {
      err[1] = backtrace();
    }
    throw(err);
  }
}
