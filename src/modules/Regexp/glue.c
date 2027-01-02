/*
|| This file is part of Pike. For copyright information see COPYRIGHT.
|| Pike is distributed under GPL, LGPL and MPL. See the file COPYING
|| for more information.
*/

#include "config.h"
#include "global.h"

#include "interpret.h"
#include "svalue.h"
#include "stralloc.h"
#include "array.h"
#include "object.h"
#include "program.h"
#include "pike_macros.h"
#include "pike_threads.h"
#include "module_support.h"
#include "builtin_functions.h"

#include "pike_regexp.h"

struct regexp_glue
{
  struct regexp *regexp;
};

#ifdef THIS
#undef THIS
#endif

#define THIS ((struct regexp_glue *)(Pike_fp->current_storage))

/*! @module Regexp
 *!
 *! Regular expressions.
 *!
 *! There are two kinds of regexps in Pike:
 *!
 *! @ul
 *!   @item
 *!     @[SimpleRegexp] is a small engine that is always available. It is
 *!     what calling the module, @expr{Regexp("a+")@}, creates. It only
 *!     handles 8-bit strings without NUL characters, and a limited syntax.
 *!   @item
 *!     @[PCRE] uses the PCRE library, and has the syntax of Perl and
 *!     support for wide strings. It is only available if Pike was compiled
 *!     with the library.
 *! @endul
 *!
 *! @note
 *!   The functions @[match()], @[split()], @[split2()] and @[replace()] in
 *!   this module use PCRE, and not @[SimpleRegexp].
 *!
 *! @example
 *!   if (Regexp("^[0-9]+$")->match(input))
 *!     write("%s is a number.\n", input);
 */

/*! @class SimpleRegexp
 *!
 *! A simple regexp engine, with the following syntax:
 *!
 *! @xml{<matrix>
 *! <r><c>.</c>     <c>Matches any character, also newline.</c></r>
 *! <r><c>[abc]</c> <c>Matches a, b or c.</c></r>
 *! <r><c>[a-z]</c> <c>Matches any character a to z inclusive.</c></r>
 *! <r><c>[^ac]</c> <c>Matches any character except a and c.</c></r>
 *! <r><c>(x)</c>   <c>Matches the regexp x, and makes it a subregexp. The
 *!                    string it matched is returned by split().</c></r>
 *! <r><c>x*</c>    <c>Matches zero or more occurrences of x.</c></r>
 *! <r><c>x+</c>    <c>Matches one or more occurrences of x.</c></r>
 *! <r><c>x|y</c>   <c>Matches the regexp x or the regexp y.</c></r>
 *! <r><c>xy</c>    <c>Matches x followed by y.</c></r>
 *! <r><c>^</c>     <c>Matches the beginning of the string (but no
 *!                    characters).</c></r>
 *! <r><c>$</c>     <c>Matches the end of the string (but no
 *!                    characters).</c></r>
 *! <r><c>\&lt;</c> <c>Matches the beginning of a word (but no
 *!                    characters).</c></r>
 *! <r><c>\&gt;</c> <c>Matches the end of a word (but no characters).</c></r>
 *! </matrix>@}
 *!
 *! The x in @expr{x*@} and @expr{x+@} is a single character, a set or a
 *! regexp in parentheses. It must not be able to match the empty string,
 *! so @expr{(a*)*@} is an error. They match as many occurrences as
 *! possible. When there are several alternatives, the first one that
 *! makes the whole regexp match is used.
 *!
 *! @expr{^@} and @expr{$@} don't match at newlines inside the string, and
 *! @expr{$@} doesn't match before a newline at the end of it.
 *!
 *! Words consist of letters, digits and @expr{_@}. @expr{\<@} always
 *! matches at the beginning of the string and @expr{\>@} always matches
 *! at the end of it, even when there is no word there.
 *!
 *! @expr{\@} before any of the special characters @expr{.[]()*+|^$\@}
 *! makes it match itself. The backslash must be written as @expr{\\@} in
 *! a Pike string literal. @expr{\t@}, @expr{\r@} and @expr{\b@} match tab,
 *! carriage return and backspace, and @expr{\{@} and @expr{\}@} are
 *! errors. Before any other character @expr{\@} has no effect, so
 *! @expr{\n@} matches @expr{n@} and @expr{\d@} matches @expr{d@}.
 *!
 *! In a set, @expr{\@} can be used in front of @expr{]@}, @expr{^@} and
 *! @expr{\@}, but not @expr{-@}, which has to be first or last in the set
 *! to match itself.
 *!
 *! @note
 *!   @expr{?@}, @expr{{2}@} and other syntax that isn't listed above isn't
 *!   supported. It doesn't cause an error, but matches the characters
 *!   themselves: @expr{a?@} matches @expr{"a?"@}. Use @expr{(a|)@} for an
 *!   optional @expr{a@}. Character classes, such as @expr{[:alpha:]@},
 *!   aren't supported either.
 *!
 *! @note
 *!   The strings to match can't contain NUL or wide characters. Anything
 *!   after a NUL character is ignored, and wide strings cause an error.
 *!
 *! @note
 *!   A repeated subregexp, such as @expr{(a|b)*@}, uses stack space for
 *!   every repetition, and throws an error if a very long string is
 *!   matched. @expr{[ab]*@} doesn't have that problem.
 *!
 *! @note
 *!   The time needed can grow exponentially with the length of the string
 *!   for regexps with nested repetitions, such as @expr{(a+)+b@}. Don't
 *!   use regexps from untrusted sources.
 *!
 *! @seealso
 *!   @[PCRE], @[array_sscanf()], @[glob()]
 */

static void do_free(void)
{
  if(THIS->regexp)
  {
    free(THIS->regexp);
    THIS->regexp=0;
  }
}

/*! @decl void create(string(1..255)|void re)
 *!
 *! Compile a regexp.
 *!
 *! @param re
 *!   The regexp to use in @[match()], @[split()] and @[replace()]. They
 *!   throw an error if there is no regexp.
 *!
 *! @throws
 *!   Throws an error if @[re] isn't a valid regexp, if it has more than 39
 *!   subregexps, or if it is too big. The limit is about 32000 characters.
 */
static void regexp_create(INT32 args)
{
  do_free();
  if(args)
  {
    const char *str;
    get_all_args(NULL, args, "%c", &str);
    THIS->regexp=pike_regcomp(Pike_sp[-args].u.string->str);
  }
}

/*! @decl int(0..1) match(string(8bit) str)
 *! @decl array(string(8bit)) match(array(string(8bit)) strs)
 *!
 *! Match strings against the regexp. The regexp can match anywhere in the
 *! string, unless it contains @expr{^@} or @expr{$@}.
 *!
 *! @returns
 *!   For a string, returns @expr{1@} if it matches the regexp, and
 *!   @expr{0@} (zero) otherwise. For an array, returns an array with the
 *!   strings that match.
 *!
 *! @note
 *!   Anything after a NUL character in a string is ignored.
 *!
 *! @example
 *!   Regexp("^a+$")->match("aaa");                  // 1
 *!   Regexp("an")->match(({ "banana", "apple" }));  // ({ "banana" })
 *!
 *! @seealso
 *!   @[split()], @[replace()]
 */
static void regexp_match(INT32 args)
{
  int i;
  struct regexp *regexp = THIS->regexp;

  if(args != 1)
    SIMPLE_WRONG_NUM_ARGS_ERROR ("match", 1);

  if(TYPEOF(Pike_sp[-args]) == T_STRING)
  {
    if(Pike_sp[-args].u.string->size_shift)
      SIMPLE_ARG_TYPE_ERROR("match", 1, "string(8bit)");

    i = pike_regexec(regexp, (char *)STR0(Pike_sp[-args].u.string), 0);
    pop_n_elems(args);
    push_int(i);
    return;
  }
  else if(TYPEOF(Pike_sp[-args]) == T_ARRAY)
  {
    struct array *arr;
    int i;

    arr = Pike_sp[-args].u.array;

    for(i = 0; i < arr->size; i++)
    {
      struct svalue *sv = ITEM(arr) + i;

      if(TYPEOF(*sv) != T_STRING || sv->u.string->size_shift)
	SIMPLE_ARG_TYPE_ERROR("match", 1, "string(8bit)");
    }

    BEGIN_AGGREGATE_ARRAY(16) {
    for(i = 0; i < arr->size; i++)
    {
      struct svalue *sv = ITEM(arr) + i;

      if(pike_regexec(regexp, (char *)STR0(sv->u.string), 0))
      {
	ref_push_string(sv->u.string);
        DO_AGGREGATE_ARRAY(120);
      }
    }
    } END_AGGREGATE_ARRAY;

    stack_pop_n_elems_keep_top(args);
    return;
  }
  else
    SIMPLE_ARG_TYPE_ERROR("match", 1, "string|array(string)");
}

/*! @decl array(string(8bit)|zero)|zero split(string(8bit) s)
 *!
 *! Match a string against the regexp, and return what the subregexps
 *! matched. Subregexps are the parts of the regexp in parentheses.
 *!
 *! @returns
 *!   Returns @expr{0@} (zero) if the regexp doesn't match. Otherwise
 *!   returns an array with the strings that the subregexps matched, in the
 *!   order of their left parentheses. A subregexp that is repeated gives
 *!   the last string it matched.
 *!
 *!   Subregexps that weren't used in the match are @expr{0@} (zero), but
 *!   those after the last one that was used are left out. The array always
 *!   has at least one element, so the result is @expr{({ 0 })@} if no
 *!   subregexp was used, or if there are none.
 *!
 *! @note
 *!   Anything after a NUL character in the string is ignored.
 *!
 *! @example
 *!   Regexp("^(.*)=(.*)$")->split("a=b");  // ({ "a", "b" })
 *!   Regexp("(a)|(b)|(c)")->split("b");    // ({ 0, "b" })
 *!   Regexp("a")->split("a");              // ({ 0 })
 *!   Regexp("a")->split("b");              // 0
 *!
 *! @seealso
 *!   @[match()], @[replace()]
 */
static void regexp_split(INT32 args)
{
  struct pike_string *s;
  struct regexp *r;

  get_all_args(NULL, args, "%n", &s);

  if(pike_regexec(r=THIS->regexp, s->str, 0))
  {
    int i,j;
    add_ref(s);
    pop_n_elems(args);
    for(j=i=1;i<NSUBEXP;i++)
    {
      if(!r->startp[i] || !r->endp[i])
      {
	push_int(0);
      }else{
	push_string(make_shared_binary_string(r->startp[i],
					      r->endp[i]-r->startp[i]));
	j=i;
      }
    }
    if(j<i-1) pop_n_elems(i-j-1);
    push_array(aggregate_array(j));
    free_string(s);
  }else{
    pop_n_elems(args);
    push_int(0);
  }
}

/* Used by replace(). Returns the start and end of the first match that
 * begins at pos or later, or zero. */
static void regexp_find_match(INT32 args)
{
  struct pike_string *s;
  struct regexp *r = THIS->regexp;
  INT_TYPE pos;

  get_all_args("replace", args, "%n%i", &s, &pos);
  if(pos < 0 || pos > s->len)
    SIMPLE_ARG_TYPE_ERROR("_find_match", 2, "int(0..)");

  if(pike_regexec(r, s->str, pos))
  {
    ptrdiff_t start = r->startp[0] - s->str;
    ptrdiff_t end = r->endp[0] - s->str;
    pop_n_elems(args);
    push_int(start);
    push_int(end);
    f_aggregate(2);
  }else{
    pop_n_elems(args);
    push_int(0);
  }
}

static void exit_regexp_glue(struct object *UNUSED(o))
{
  do_free();
}

/*! @endclass
 */

/*! @endmodule
 */

PIKE_MODULE_EXIT {}

PIKE_MODULE_INIT
{
  start_new_program();
  ADD_STORAGE(struct regexp_glue);

  /* function(void|string:void) */
  ADD_FUNCTION("create",regexp_create,tFunc(tOr(tVoid,tStr),tVoid),
               ID_PROTECTED);

  /* function(string:int(0..1)) */
  ADD_FUNCTION("match",regexp_match,
               tOr(tFunc(tStr, tInt01),
		   tFunc(tArr(tStr), tArr(tStr))), 0);
  /* function(string:array(string|zero)|zero) */
  ADD_FUNCTION("split",regexp_split,
               tFunc(tStr,tOr(tArr(tOr(tStr,tZero)),tZero)),0);

  ADD_FUNCTION("_find_match",regexp_find_match,
               tFunc(tStr tInt,tOr(tArr(tInt),tZero)),ID_PROTECTED);

  set_exit_callback(exit_regexp_glue);
  end_class("_SimpleRegexp", 0);
}
