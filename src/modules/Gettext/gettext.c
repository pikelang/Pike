/*
|| This file is part of Pike. For copyright information see COPYRIGHT.
|| Pike is distributed under GPL, LGPL and MPL. See the file COPYING
|| for more information.
*/

#include "module.h"
#include "config.h"
#include "module_support.h"

#ifdef HAVE_GETTEXT

#ifdef HAVE_LIBINTL_H
#include <libintl.h>
#endif

#include <locale.h>

#include "pike_error.h"
#include "pike_macros.h"
#include "constants.h"
#include "interpret.h"


#define sp Pike_sp

/*! @module Locale
 */

/*! @module Gettext
 *!
 *! This module enables access to localization functions from within Pike.
 *!
 *! @example
 *!   // Use the locale from the environment.
 *!   Locale.Gettext.setlocale(Locale.Gettext.LC_ALL, "");
 *!
 *!   // Look for translations in
 *!   // /usr/share/locale/<locale>/LC_MESSAGES/myapp.mo.
 *!   Locale.Gettext.bindtextdomain("myapp", "/usr/share/locale");
 *!   Locale.Gettext.textdomain("myapp");
 *!
 *!   write(Locale.Gettext.gettext("Hello world!\n"));
 *!
 *! @note
 *!   The functions in this module do not handle Unicode strings. They
 *!   only provide thin wrappers to @tt{gettext(3)@} etc, which means
 *!   strings are assumed to be encoded according to the @tt{LC_*@} and
 *!   @tt{LANG@} variables. See the docs for @tt{gettext(3)@} for
 *!   details. An error is thrown for string arguments that are wide or
 *!   contain NUL characters.
 *!
 *! @note
 *!   When Pike starts, @[LC_CTYPE], @[LC_COLLATE] and @[LC_MESSAGES]
 *!   are set from the environment, while the other categories are those
 *!   of the @expr{"C"@} locale. Use @[setlocale()] to change them.
 */

/******************** PUBLIC FUNCTIONS BELOW THIS LINE */

/*! @decl string(1..255) gettext(string(1..255) msg)
 *! @decl string(1..255) gettext(string(1..255) msg, @
 *!                              string(1..255)|zero domain)
 *! @decl string(1..255) gettext(string(1..255) msg, @
 *!                              string(1..255)|zero domain, int category)
 *!
 *! Translate a message.
 *!
 *! @param msg
 *!   Message to be translated.
 *!
 *! @param domain
 *!   Domain within which the message should be translated.
 *!   Defaults to the current domain, which is also used if it is zero.
 *!
 *! @param category
 *!   Category from which the translation should be taken.
 *!   Defaults to @[LC_MESSAGES].
 *!
 *! @returns
 *!   Returns a translated version of @[msg] within the context
 *!   of the specified @[domain] and current locale. If there is no
 *!   translation available, @[msg] is returned.
 *!
 *! @throws
 *!   Throws an error if @[category] is @[LC_ALL].
 *!
 *! @note
 *!   The empty string is the key for the header entry of a message
 *!   catalog, so translating @expr{""@} returns that header if there
 *!   is a catalog for the current locale.
 *!
 *! @seealso
 *!   @[bindtextdomain], @[textdomain], @[setlocale], @[localeconv]
 */
void f_gettext(INT32 args)
{
  const char *domain = NULL, *msg;
  int cat = 0, has_cat;

  get_all_args(NULL, args, "%c.%C%D", &msg, &domain, &cat);

  /* NB: LC_ALL and other categories may be zero. */
  has_cat = (args > 2) && (SUBTYPEOF(Pike_sp[2-args]) == NUMBER_NUMBER);

  if (has_cat && (cat == LC_ALL)) {
    SIMPLE_ARG_ERROR("gettext", 3, "The category must not be LC_ALL.");
  }

  /* NB: A NULL domain is the current domain. */
  if (has_cat)
    push_text(dcgettext(domain, msg, cat));
  else
    push_text(dgettext(domain, msg));

  stack_pop_n_elems_keep_top(args);
}

/*! @decl string(1..255) dgettext(string(1..255) domain, string(1..255) msg)
 *!
 *! Return a translated version of @[msg] within the context
 *! of the specified @[domain] and current locale. If there is
 *! no translation available, @[msg] is returned.
 *!
 *! @deprecated gettext
 *!   Obsoleted by @[gettext()] in Pike 7.3.
 *!
 *! @seealso
 *!   @[bindtextdomain], @[textdomain], @[gettext], @[setlocale], @[localeconv]
*/
void f_dgettext(INT32 args)
{
  const char *domain, *msg;
  get_all_args(NULL, args, "%c%c", &domain, &msg);

  push_text(dgettext(domain, msg));

  stack_pop_n_elems_keep_top(args);
}

/*! @decl string(1..255) dcgettext(string(1..255) domain, string(1..255) msg, @
 *!                                int category)
 *!
 *! Return a translated version of @[msg] within the context of the
 *! specified @[domain] and current locale for the specified
 *! @[category]. Calling @[dcgettext()] with category @[LC_MESSAGES]
 *! gives the same result as @[dgettext()].
 *!
 *! If there is no translation available, @[msg] is returned.
 *!
 *! @throws
 *!   Throws an error if @[category] is @[LC_ALL].
 *!
 *! @deprecated gettext
 *!   Obsoleted by @[gettext()] in Pike 7.3.
 *!
 *! @seealso
 *!   @[bindtextdomain], @[textdomain], @[gettext], @[setlocale], @[localeconv]
 */
void f_dcgettext(INT32 args)
{
  const char *domain, *msg;
  int category;

  get_all_args(NULL, args, "%c%c%d", &domain, &msg, &category);

  if ((category == LC_ALL) && (args > 2)) {
    SIMPLE_ARG_ERROR("dcgettext", 3, "The category must not be LC_ALL.");
  }

  push_text(dcgettext(domain, msg, category));

  stack_pop_n_elems_keep_top(args);
}

/*! @decl string(1..255) textdomain(void|zero|string(1..255) domain)
 *!
 *! Sets or queries the current domain, i.e. the domain that
 *! @[gettext()] uses when it isn't given one.
 *!
 *! The current domain remains the same across subsequent calls to
 *! @[setlocale()] and @[gettext()]. Use @[bindtextdomain()] to select
 *! the directory where the message catalogs of a domain are found.
 *!
 *! @param domain
 *!   Name of the new current domain. It must be non-empty, and can
 *!   contain only the characters allowed in legal filenames. If it is
 *!   omitted or zero, the current domain is left unchanged.
 *!
 *! @returns
 *!   Returns the name of the current domain, after any change. If no
 *!   domain has been set, this is the default domain,
 *!   @expr{"messages"@}.
 *!
 *! @throws
 *!   Throws an error if @[domain] is the empty string.
 *!
 *! @seealso
 *!   @[bindtextdomain], @[gettext], @[setlocale], @[localeconv]
 */
void f_textdomain(INT32 args)
{
  const char *domain = NULL;
  char *returnstring;
  get_all_args (NULL, args, ".%C", &domain);
  if (domain != NULL && !*domain)
    Pike_error ("String argument to textdomain must be non-empty.\n");
  returnstring = textdomain(domain);
  pop_n_elems(args);
  push_text(returnstring);
}

/*! @decl string(1..255)|zero bindtextdomain( @
 *!           string(1..255)|void|zero domainname, @
 *!           string(1..255)|void|zero dirname)
 *!
 *! Sets or queries the directory where the message catalogs of a
 *! domain are found.
 *!
 *! @param domainname
 *!   Name of the domain. If it is omitted, zero or the empty string,
 *!   @[bindtextdomain()] takes no action and returns @expr{0@}.
 *!
 *! @param dirname
 *!   Directory to bind @[domainname] to, replacing any previous
 *!   binding. It can be an absolute or relative path; a relative path
 *!   is resolved when @[gettext()], @[dgettext()] or @[dcgettext()]
 *!   is called. If it is omitted or zero, the current binding is left
 *!   unchanged.
 *!
 *! @returns
 *!   Returns the directory that @[domainname] is bound to, after any
 *!   change. If it has not been bound, the default locale path is
 *!   returned.
 *!
 *! @throws
 *!   Some versions of libintl can't query the current binding. With
 *!   those, an error is thrown if @[dirname] is omitted or zero.
 *!
 *! @note
 *!   Some systems reserve domain names that begin with
 *!   @expr{"SYS_"@}, so avoid them in portable code.
 *!
 *! @seealso
 *!   @[textdomain], @[gettext], @[setlocale], @[localeconv]
 */
void f_bindtextdomain(INT32 args)
{
  char *returnstring;
  const char *domain = NULL, *dirname = NULL;
  get_all_args (NULL, args, ".%C%C", &domain, &dirname);

  if (!domain || !*domain)
    returnstring = NULL;
  else {
#ifdef BINDTEXTDOMAIN_HANDLES_NULL
    returnstring = bindtextdomain (domain, dirname);
#else
    if (dirname)
      returnstring = bindtextdomain (domain, dirname);
    else
      /* Awkward, but not much we can do. Still better than a
       * coredump.. */
      Pike_error ("Pike has been compiled with a version of libintl "
		  "that doesn't support NULL as directory name.\n");
#endif
  }

  pop_n_elems(args);
  if(returnstring == NULL)
    push_int(0);
  else
    push_text(returnstring);
}

/*! @decl int(0..1) setlocale(int category, string(1..255) locale)
 *!
 *! Sets the program's current locale.
 *!
 *! @param category
 *!   The part of the locale to set. One of @[LC_ALL], @[LC_COLLATE],
 *!   @[LC_CTYPE], @[LC_MESSAGES], @[LC_MONETARY], @[LC_NUMERIC] and
 *!   @[LC_TIME].
 *!
 *! @param locale
 *!   Name of the locale. @expr{"C"@} and @expr{"POSIX"@} are the
 *!   portable locale.
 *!
 *!   If it is @expr{""@}, the locale is selected from the environment.
 *!   For each category, the first of these variables that is set and
 *!   non-empty is used: @tt{LC_ALL@}, the variable with the same name
 *!   as the category (e.g. @tt{LC_MESSAGES@}), and @tt{LANG@}.
 *!
 *! @returns
 *!   Returns @expr{1@} if the locale setting succeeded, and @expr{0@}
 *!   on failure, in which case the locale is unchanged.
 *!
 *! @seealso
 *!   @[bindtextdomain], @[textdomain], @[gettext], @[dgettext], @[dcgettext], @[localeconv]
 */
void f_setlocale(INT32 args)
{
  char *returnstring;
  const char *locale;
  int category;
  get_all_args(NULL, args, "%d%c", &category, &locale);

  returnstring = setlocale(category, locale);
  pop_n_elems(args);
  if(returnstring == NULL)
    push_int(0);
  else
    push_int(1);
}

/*! @decl mapping(string:string(8bit)|int) localeconv()
 *!
 *! The localeconv() function returns a mapping with settings for
 *! the current locale. This mapping contains the values
 *! associated with the locale categories @[LC_NUMERIC] and
 *! @[LC_MONETARY], except for the digit grouping rules
 *! (@tt{grouping@} and @tt{mon_grouping@} in @tt{localeconv(3)@}).
 *!
 *! A value that isn't specified by the locale is the empty string, or
 *! for integers the C constant @tt{CHAR_MAX@} (usually @expr{127@},
 *! but @expr{255@} on platforms where @tt{char@} is unsigned). In the
 *! @expr{"C"@} locale this applies to everything except
 *! @expr{"decimal_point"@}.
 *!
 *! @mapping
 *!   @member string "decimal_point"
 *!     The decimal-point character used to format
 *!     non-monetary quantities.
 *!
 *!   @member string "thousands_sep"
 *!     The character used to separate groups of digits to
 *!     the left of the decimal-point character in
 *!     formatted non-monetary quantities.
 *!
 *!   @member string "int_curr_symbol"
 *!     The international currency symbol applicable to
 *!     the current locale, left-justified within a
 *!     four-character space-padded field. The character
 *!     sequences should match with those specified in ISO
 *!     4217 Codes for the Representation of Currency and
 *!     Funds.
 *!
 *!   @member string "currency_symbol"
 *!     The local currency symbol applicable to the
 *!     current locale.
 *!
 *!   @member string "mon_decimal_point"
 *!     The decimal point used to format monetary quantities.
 *!
 *!   @member string "mon_thousands_sep"
 *!     The separator for groups of digits to the left of
 *!     the decimal point in formatted monetary quantities.
 *!
 *!   @member string "positive_sign"
 *!     The string used to indicate a non-negative-valued
 *!     formatted monetary quantity.
 *!
 *!   @member string "negative_sign"
 *!     The string used to indicate a negative-valued
 *!     formatted monetary quantity.
 *!
 *!   @member int "int_frac_digits"
 *!     The number of fractional digits (those to the
 *!     right of the decimal point) to be displayed in an
 *!     internationally formatted monetary quantity.
 *!
 *!   @member int "frac_digits"
 *!     The number of fractional digits (those to the
 *!     right of the decimal point) to be displayed in a
 *!     formatted monetary quantity.
 *!
 *!   @member int "p_cs_precedes"
 *!     Set to 1 or 0 if the currency_symbol respectively
 *!     precedes or succeeds the value for a non-negative
 *!     formatted monetary quantity.
 *!
 *!   @member int "p_sep_by_space"
 *!     Set to 1 or 0 if the currency_symbol respectively
 *!     is or is not separated by a space from the value
 *!     for a non-negative formatted monetary quantity.
 *!     Set to 2 if a space instead separates the sign string
 *!     from the currency_symbol, if they are adjacent, or
 *!     otherwise from the value.
 *!
 *!   @member int "n_cs_precedes"
 *!     Set to 1 or 0 if the currency_symbol respectively
 *!     precedes or succeeds the value for a negative
 *!     formatted monetary quantity.
 *!
 *!   @member int "n_sep_by_space"
 *!     Set to 1 or 0 if the currency_symbol respectively
 *!     is or is not separated by a space from the value
 *!     for a negative formatted monetary quantity.
 *!     Set to 2 if a space instead separates the sign string
 *!     from the currency_symbol, if they are adjacent, or
 *!     otherwise from the value.
 *!
 *!   @member int "p_sign_posn"
 *!     Set to a value indicating the positioning of the
 *!     positive_sign for a non-negative formatted
 *!     monetary quantity. The value of p_sign_posn is
 *!     interpreted according to the following:
 *!
 *!     @int
 *!       @value 0
 *!         Parentheses surround the quantity and currency_symbol.
 *!       @value 1
 *!         The sign string precedes the quantity and currency_symbol.
 *!       @value 2
 *!         The sign string succeeds the quantity and currency_symbol.
 *!       @value 3
 *!         The sign string immediately precedes the currency_symbol.
 *!       @value 4
 *!         The sign string immediately succeeds the currency_symbol.
 *!     @endint
 *!
 *!   @member int "n_sign_posn"
 *!     Set to a value indicating the positioning of the
 *!     negative_sign for a negative formatted monetary
 *!     quantity. The value of n_sign_posn is interpreted
 *!     according to the rules described under p_sign_posn.
 *! @endmapping
 *!
 *! @seealso
 *!   @[bindtextdomain], @[textdomain], @[gettext], @[dgettext], @[dcgettext], @[setlocale]
 */
void f_localeconv(INT32 args)
{
  struct lconv *locale; /* Information about the current locale */
  struct svalue *save_sp = Pike_sp;

  locale = localeconv();

#define MAPSTR(key) do {		\
    push_text(TOSTR(key));	\
    push_text(locale->key);		\
  } while(0)
#define MAPINT(key) do {		\
    push_text(TOSTR(key));	\
    push_int(locale->key);		\
  } while(0)

  MAPSTR(decimal_point);
  MAPSTR(thousands_sep);
  MAPSTR(int_curr_symbol);
  MAPSTR(currency_symbol);
  MAPSTR(mon_decimal_point);
  MAPSTR(mon_thousands_sep);
  MAPSTR(positive_sign);
  MAPSTR(negative_sign);

  /*
   * MAPCHAR(grouping);
   * MAPCHAR(mon_grouping);
   */

  MAPINT(int_frac_digits);
  MAPINT(frac_digits);
  MAPINT(p_cs_precedes);
  MAPINT(p_sep_by_space);
  MAPINT(n_cs_precedes);
  MAPINT(n_sep_by_space);
  MAPINT(p_sign_posn);
  MAPINT(n_sign_posn);

  f_aggregate_mapping(Pike_sp - save_sp);

  stack_pop_n_elems_keep_top(args);
}

/*! @decl constant LC_ALL
 *!
 *! Locale category for all of the locale.
 *!
 *! Only supported as an argument to @[setlocale()].
 */

/*! @decl constant LC_COLLATE
 *!
 *! Locale category for string collation, i.e. the C functions
 *! @tt{strcoll(3)@} and @tt{strxfrm(3)@}. Pike doesn't use these, so
 *! it doesn't affect how Pike sorts strings.
 */

/*! @decl constant LC_CTYPE
 *!
 *! Locale category for the character classification and
 *! conversion routines.
 */

/*! @decl constant LC_MESSAGES
 *!
 *! Locale category for message translation. This is the default
 *! category for @[gettext()].
 */

/*! @decl constant LC_MONETARY
 *!
 *! Locale category for formatting of monetary quantities. See
 *! @[localeconv()].
 */

/*! @decl constant LC_NUMERIC
 *!
 *! Locale category for formatting of non-monetary quantities, such as
 *! the decimal-point character. See @[localeconv()].
 */

/*! @decl constant LC_TIME
 *!
 *! Locale category for formatting of dates and times. It doesn't
 *! affect @[predef::strftime()], which always uses English names.
 */

/*! @endmodule
 */

/*! @endmodule
 */

/* string(1..255) */
#define tStrNoNul       tNStr("\010\000\000\000\001\000\000\000\377")

PIKE_MODULE_INIT
{
  /* NB: The string arguments may not contain NUL, but are declared as
   *     string(8bit) since that is the type of most encoded strings.
   */
  ADD_FUNCTION("gettext", f_gettext,
               tFunc(tStr8 tOr3(tStr8, tVoid, tZero) tOr(tInt, tVoid),
                     tStrNoNul),
               OPT_EXTERNAL_DEPEND);
  ADD_FUNCTION("setlocale", f_setlocale, tFunc(tInt tStr8, tInt01),
               OPT_EXTERNAL_DEPEND);
  ADD_FUNCTION("dgettext", f_dgettext,
               tDeprecated(tFunc(tStr8 tStr8, tStrNoNul)),
               OPT_EXTERNAL_DEPEND);
  ADD_FUNCTION("dcgettext", f_dcgettext,
               tDeprecated(tFunc(tStr8 tStr8 tInt, tStrNoNul)),
               OPT_EXTERNAL_DEPEND);
  ADD_FUNCTION("bindtextdomain", f_bindtextdomain,
               tFunc(tOr3(tStr8, tVoid, tZero) tOr3(tStr8, tVoid, tZero),
                     tOr(tStrNoNul, tZero)),
               OPT_EXTERNAL_DEPEND);
  ADD_FUNCTION("textdomain", f_textdomain,
               tFunc(tOr3(tStr8, tVoid, tZero), tStrNoNul),
               OPT_EXTERNAL_DEPEND);
  ADD_FUNCTION("localeconv", f_localeconv,
               tFunc(tNone, tMap(tStr7, tOr(tStr8, tInt))),
               OPT_EXTERNAL_DEPEND);

  add_integer_constant("LC_ALL", LC_ALL, 0);
  add_integer_constant("LC_COLLATE", LC_COLLATE, 0);
  add_integer_constant("LC_CTYPE", LC_CTYPE, 0);
  add_integer_constant("LC_MESSAGES", LC_MESSAGES, 0);
  add_integer_constant("LC_MONETARY", LC_MONETARY, 0);
  add_integer_constant("LC_NUMERIC", LC_NUMERIC, 0);
  add_integer_constant("LC_TIME", LC_TIME, 0);
}

PIKE_MODULE_EXIT
{

}
#else

#include "program.h"

PIKE_MODULE_INIT {
  HIDE_MODULE();
}

PIKE_MODULE_EXIT {}

#endif
