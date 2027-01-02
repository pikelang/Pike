/*
 * Implements the generic result module of the SQL-interface
 *
 * Henrik Grubbström 1996-01-09
 */

#pike __REAL_VERSION__

//! Base class for results for the SQL-interface.
//!
//! Used for return results from Sql.Connection->big_query().

//! This is the number of the current row. The actual semantics
//! differs between different databases.
int index;

//! Increment the @[index].
//!
//! @param val
//!   Value to increment the @[index] with. Defaults to @expr{1@}.
//!
//! @returns
//!   Returns the new value of the @[index].
//!
//! This is a helper function for implementations to update the @[index].
//!
//! It is typically called from @[fetch_row()].
protected int increment_index(int val = 1)
{
  index += val;
  return index;
}

//! Create a new Sql.Result object
//!
//! @param res
//!   Result to use as base.
protected void create(mixed res);

protected string _sprintf(int type, mapping|void flags)
{
  int f = num_fields();
  catch( int r = num_rows() );
  int e = eof();
  return type=='O' &&
    sprintf("%O(/* row %d/%s, %d field%s */)",
	    this_program, index,
	    (!r || index==r && !e)?"?":(string)num_rows(),
	    f = num_fields(), f!=1?"s":"");
}

//! Getter for the actual result object.
//!
//! @returns
//!   Returns the current object.
//!
//! @note
//!   Obsoleted in Pike 8.1 due to the wrapper class no longer
//!   existing, and this symbol thus essentially being a noop..
//!
//! @deprecated __builtin.Sql.Result.
local __deprecated__ array|this_program `master_res()
{
  return this;
}

//! @returns
//!  The number of affected rows by this query.
//!
//! @seealso
//!  @[status_command_complete()], @[num_rows()]
int affected_rows() {
  return 0;
}

//! @returns
//!  The command-complete status for this query.
//!
//! @seealso
//!  @[affected_rows()]
string status_command_complete() {
  return "";
}

//! @returns
//!  The number of rows in the result.
//!
//! @note
//!  Depending on the database implementation, this number
//!  can still increase between subsequent calls if the results from
//!  the query are not complete yet.  This function is only guaranteed to
//!  return the correct count after EOF has been reached.
//!
//! @seealso
//!  @[affected_rows()], @[eof()]
int num_rows();

//! @returns
//!  The number of fields in the result.
int num_fields();

//! @returns
//!  Non-zero if there are no more rows.
//!
//! @note
//!  Not reliable! Some drivers have no support for checking
//!  whether there are more rows without also fetching them.
int eof()
{
  return 0;
}

//! @returns
//!  Information about the available fields.
array(mapping(string:mixed)) fetch_fields();

//! Skip past a number of rows.
//!
//! @param skip
//!   Number of rows to skip.
void seek(int skip) {
  if(skip<0)
    error("Cannot seek to negative result indices\n");
  while(skip--)
    fetch_row();
}

//! Fetch the next row from the result.
//!
//! @returns
//!   Returns an array with one element per field in the same order as
//!   reported by @[fetch_fields()]. See the @[Sql.Connection] class
//!   documentation for more details on how different data types are
//!   represented.
//!
//!   On EOF it returns @expr{0@}.
//!
//! @note
//!   Implementations that return zero for SQL @tt{NULL@} should use
//!   @[UNDEFINED], so that @[fetch_json_result()] can tell it from the
//!   number 0.
//!
//! @seealso
//!  @[fetch_row_array()],
//!  @[set_result_callback()], @[set_result_array_callback()]
array(mixed) fetch_row();

//! @returns
//!   Multiple result rows at a time (at least one).
//!   Every result row with one element per field in the same order as
//!   reported by @[fetch_fields()]. See the @[Sql.Connection] class
//!   documentation for more details on how different data types are
//!   represented.
//!
//!   On EOF it returns @expr{0@}.
//!
//! @seealso
//!  @[fetch_row()],
//!  @[set_result_callback()], @[set_result_array_callback()]
array(array(mixed)) fetch_row_array() {
  array row, ret = ({});
  while (row = fetch_row())
    ret += ({row});
  return sizeof(ret) && ret;
}

//! Sets up a callback for every row returned from the database.
//! First argument passed is the resultobject itself, second argument
//! is the result row (zero on EOF).
//!
//! @seealso
//!  @[fetch_row()], @[set_result_array_callback()]
void set_result_callback(
 function(this_program, array(mixed), __unknown__ ... :void) callback,
 mixed ... args) {
  if (callback) {
    array row;
    do {
      row = fetch_row();
      callback(this, row, @args);
    } while (row);
  }
}

//! Sets up a callback for sets of rows returned from the database.
//! First argument passed is the resultobject itself, second argument
//! is the array of result rows (zero on EOF).
//!
//! @seealso
//!  @[fetch_row_array()], @[set_result_callback()]
void set_result_array_callback(
 function(this_program, array(array(mixed)), __unknown__ ... :void) callback,
 mixed ... args) {
  if (callback) {
    array rows;
    do {
      rows = fetch_row_array();
      callback(this, rows, @args);
    } while (rows);
  }
}

//! Switch to the next set of results.
//!
//! Some databases support returning more than one set of results.
//! This function terminates the current result and switches to
//! the next (if any).
//!
//! @returns
//!   Returns the @[Result] object if there were more results,
//!   and @expr{0@} (zero) otherwise.
//!
//! @throws
//!   May throw the same errors as @[Sql.Connection()->big_query()] et al.
this_program next_result();

// --- Iterator API

class _get_iterator
{
  protected int|array(string|int) row = UNDEFINED;

  protected int _iterator_index()
  {
    if (!row) return UNDEFINED;
    return index;
  }

  protected int|array(string|int) _iterator_value()
  {
    if (!row) return UNDEFINED;
    return row;
  }

  protected int(0..1) _iterator_next()
  {
    if (row = fetch_row()) {
      return 1;
    }
    row = UNDEFINED;
    return UNDEFINED;
  }

  protected this_program `+=(int steps)
  {
    if(!steps) return this;
    if(steps<0) error("Iterator must advance a positive numbe of steps.\n");
    seek(steps);
    return this;
  }
}

// Encode an object that doesn't have an encode_json() function.
protected string encode_json_object(object val)
{
  string s;
  if (object_program(val) == Gmp.mpq) {
    s = (string)val;
    // Values like 1/3 don't have any exact decimal representation.
    return has_value(s, "/") ? Standards.JSON.encode((float)val) : s;
  }
  if (val->format_ymd) {
    // Calendar objects can't be cast to string.
    s = val->is_day ? val->format_ymd() :
      val->is_fraction ? val->format_xtime() : val->format_time();
  } else {
    s = (string)val;
  }
  return Standards.JSON.encode(s);
}

//! Add a value to @[res] as @tt{JSON@}.
//!
//! This is a helper function for @[fetch_json_result()].
//!
//! @param res
//!   Buffer to add the value to. The characters in it are not UTF-8
//!   encoded.
//!
//! @param msg
//!   Value to add, or an array of values. @[UNDEFINED] is taken as SQL
//!   @tt{NULL@}, while other zeros are numbers.
protected void encode_json(String.Buffer res, mixed msg)
{
  if (undefinedp(msg)) {
    res->add("null");
  } else if (arrayp(msg)) {
    res->putchar('[');
    foreach(msg; int i; mixed val) {
      if (i) res->putchar(',');
      encode_json(res, val);
    }
    res->putchar(']');
  } else {
    res->add(Standards.JSON.encode(msg, 0, encode_json_object));
  }
}

//! Fetch all remaining rows and return them as @tt{JSON@}.
//!
//! @returns
//!   Returns an UTF-8 encoded string with a @tt{JSON@} array of rows,
//!   that are arrays of values in the same order as in @[fetch_row()]:
//!   @ul
//!     @item
//!       SQL @tt{NULL@} is the @tt{JSON@} literal @tt{null@}, which
//!       @[Standards.JSON.decode_utf8()] returns as @[Val.null].
//!     @item
//!       Integers, floats and @[Gmp.mpq] objects are numbers, except for
//!       infinity and NaN, which are @tt{null@}.
//!     @item
//!       Strings are strings, and so are dates and most other values that
//!       are represented by objects in typed mode.
//!   @endul
//!
//!   If there are no rows left, the array is empty.
//!
//! @note
//!   @tt{JSON@} has no type for binary data. The bytes of binary values
//!   are returned as the characters U+0000 to U+00FF.
//!
//! @note
//!   Some databases have their own implementation that differs from this
//!   one, see e.g. @[Mysql.mysql.Result()->fetch_json_result()].
//!
//! @seealso
//!   @[fetch_row()], @[Standards.JSON.decode_utf8()]
string fetch_json_result()
{
  String.Buffer res = String.Buffer();
  res->putchar('[');
  array row;
  for (int i = 0; row = fetch_row(); i++) {
    if(i) res->putchar(',');
    encode_json(res, row);
  }
  res->putchar(']');
  return string_to_utf8(res->get());
}
