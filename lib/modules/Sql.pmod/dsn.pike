/*
 * Glue for the ODBC-module
 *
 * Carl Grubbström 2005-01-26
 */

#pike __REAL_VERSION__
#require constant(Odbc.odbc)

// Cannot dump this since the #require check below depend on the
// presence of system libs at runtime.
constant dont_dump_program = 1;

inherit Odbc.odbc;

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

void create(string|void host, string|void db, string|void user,
            string|void _password, mapping(string:int|string)|void options)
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

int|object big_query(object|string q, mapping(string|int:mixed)|void bindings)
{  
  if (!bindings)
    return ::big_query(q);
  return ::big_query(.sql_util.emulate_bindings(q, bindings, this));
}

constant list_dbs = Odbc.list_dbs;

//! Quote a string so that it can safely be put in a query.
//!
//! Single quotes are doubled, and for MySQL and MariaDB databases,
//! which treat backslashes in string literals as escape characters,
//! backslashes are doubled too.
string quote(string s)
{
  if (::_backslash_escapes())
    return replace(s, ({ "\\", "\'" }), ({ "\\\\", "\'\'" }));
  return replace(s, "\'", "\'\'");
}
