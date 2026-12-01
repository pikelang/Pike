/* -*- mode: Pike; c-basic-offset: 3; -*- */

#pike __REAL_VERSION__

//! This is the container class for rules.

Calendar.Rule.Timezone timezone;
Calendar.Rule.Language language;

mapping(string:string) abbr2zone=
([
   "AMT":"America/Manaus",
   "AST":"America/Curacao",
   "CDT":"America/Costa_Rica",
   "CST":"America/El_Salvador",
   "EST":"America/Panama",
   "GST":"Asia/Dubai",
   "IST":"Asia/Jerusalem",
   "WST":"Australia/Perth",

// written out names -> standard abbreviation
   "Pacific Daylight Time":"PDT",
   "Pacific Standard Time":"PST",
   "Central Daylight Time":"CDT",
   "Central Standard Time":"CST",
   "Eastern Daylight Time":"EDT",
   "Eastern Standard Time":"EST",

// local languages

   "MEZ":"CET",
   "MESZ":"CEST",
]);

//! Set the timezone to use.
this_program set_timezone(string|Calendar.Rule.Timezone t)
{
   if (stringp(t)) {
     string name = t;
      t=Calendar.Timezone[t];
      if (!t) error("No timezone %O\n",name);
   }

   if (!t->is_timezone)
      error("Not a timezone: %O\n",t);

   this_program r=clone();
   r->timezone=t;
   return r;
}

//! Set the language to use, either as a language object or by its
//! name or code, like @expr{"sv"@} or @expr{"swedish"@}. An unknown
//! language name gives the default (ISO) language.
this_program set_language(string|Calendar.Rule.Language lang)
{
   this_program r=clone();
   if (stringp(lang))
   {
      lang=master()->resolv("Calendar")["Language"][lang];
      if (!lang) lang=master()->resolv("Calendar")["Language"]["ISO"];
   }
   if (!lang->is_language)
      error("Not a language: %O\n",lang);
   r->language=lang;
   return r;
}

//! Sets the guess-mapping for timezones, used by @[YMD.parse] for
//! timezone abbreviations that are used by more than one region.
//! It maps an abbreviation or name to a timezone or to another
//! abbreviation. The default is:
//!
//! @mapping
//!   @member string "AMT"
//!     @expr{"America/Manaus"@} (UTC-4)
//!   @member string "AST"
//!     @expr{"America/Curacao"@} (UTC-4)
//!   @member string "CDT"
//!     @expr{"America/Costa_Rica"@} (UTC-6, but zones that
//!     use CDT at the time are preferred, see @[YMD.parse])
//!   @member string "CST"
//!     @expr{"America/El_Salvador"@} (UTC-6)
//!   @member string "EST"
//!     @expr{"America/Panama"@} (UTC-5)
//!   @member string "GST"
//!     @expr{"Asia/Dubai"@} (UTC+4)
//!   @member string "IST"
//!     @expr{"Asia/Jerusalem"@} (UTC+2)
//!   @member string "WST"
//!     @expr{"Australia/Perth"@} (UTC+8)
//!   @member string "Pacific Daylight Time"
//!   @member string "Pacific Standard Time"
//!   @member string "Central Daylight Time"
//!   @member string "Central Standard Time"
//!   @member string "Eastern Daylight Time"
//!   @member string "Eastern Standard Time"
//!     The abbreviations @expr{"PDT"@}, @expr{"PST"@},
//!     @expr{"CDT"@}, @expr{"CST"@}, @expr{"EDT"@} and
//!     @expr{"EST"@} respectively.
//!   @member string "MEZ"
//!   @member string "MESZ"
//!     The German abbreviations, @expr{"CET"@} and @expr{"CEST"@}
//!     respectively.
//! @endmapping
//!
//! @seealso
//!   @[YMD.parse]
this_program set_abbr2zone(mapping(string:string) abbr2zone)
{
   this_program r=clone();
   r->abbr2zone=abbr2zone;
   return r;
}

//! Set the language or timezone, depending on the type of @[rule].
this_program set_rule(Calendar.Rule.Language|Calendar.Rule.Timezone rule)
{
   this_program r=clone();
   if (rule->is_timezone) r->timezone=rule;
   if (rule->is_language) r->language=rule;
   return r;
}

//! Create a copy of this ruleset.
this_program clone()
{
   this_program r=this_program();
   r->timezone=timezone;
   r->language=language;
   r->abbr2zone=abbr2zone;
   return r;
}

//! Two rulesets are equal if they have the same timezone and
//! language.
protected int(0..1) `==(this_program other)
{
   if (!objectp(other)) return 0;
   return
      other->timezone==timezone &&
      other->language==language;
}

protected string _sprintf(int t)
{
  return t=='O' && sprintf("%O(%O,%O)", this_program, timezone, language);
}
