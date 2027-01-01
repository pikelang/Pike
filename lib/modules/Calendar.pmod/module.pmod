/* -*- mode: Pike; c-basic-offset: 3; -*- */

#pike __REAL_VERSION__

protected private int stage=0;
protected private int booted=0;
protected private object defcal;
protected private object iso_utc;
protected private object default_rules;
protected constant magic= // magic + indices(Calendar.ISO) without YMD
(<
   "ISO_UTC","II", "default_rules",
   "_sprintf", "set_timezone", "language", "Day", "Year", "Week",
   "Month", "Hour", "Minute", "datetime", "format_iso",
   "format_iso_short", "format_iso_tod", "YMD_Time", "parse", "dwim_day",
   "dwim_time", "datetime_name", "datetime_short_name", "format_day_iso",
   "format_day_iso_short", "SuperTimeRange",
   "calendar_name", "calendar_object", "TimeRange",
   "nulltimerange", "ruleset", "set_ruleset", "inano", "timezone",
   "set_language", "default_rules", "TimeofDay",
   "Second", "Fraction", "now", "Bahai" >);

protected array _indices()
{
  return (array)magic;
}

//! Time and day system.
//!
//! The Calendar module handles time periods, like years, days and
//! seconds, in a number of different calendars, timezones and
//! languages. A time period is a @[TimeRanges.TimeRange] object, which
//! can be used both as a fixed period in time and as an amount of time.
//!
//! Symbols that are looked up directly in @[Calendar], like
//! @expr{Calendar.Day@} or @expr{Calendar.now@}, are taken from
//! @[Calendar.ISO], with the local timezone.
//!
//! The examples below are made in the Europe/Stockholm timezone.
//!
//! @section How do I parse a date?
//! To parse a date in a non-strict format, like the one in the HTTP or
//! mail protocols, or from a user web form, use @[YMD.dwim_day] or
//! @[YMD.dwim_time]:
//!
//! @code
//!   > Calendar.dwim_day("1/2/3");
//!   Result: Day(Thu 2 Jan 2003)
//!   > Calendar.dwim_day("1 aug 2001");
//!   Result: Day(Wed 1 Aug 2001)
//!
//!   > Calendar.dwim_time("1 aug 2001 23:14 EDT");
//!   Result: Minute(Wed 1 Aug 2001 23:14 EDT)
//!   > Calendar.dwim_time("2001 2 3 23:14:23 UTC+9");
//!   Result: Second(Sat 3 Feb 2001 23:14:23 UTC+9)
//! @endcode
//!
//! Note that timezones are rather unpredictable. If the timezone isn't
//! recognized, the default (local) timezone is used.
//! @endsection
//!
//! @section The dwim functions are too slow
//! They are not written to be fast, but to do good guessing.
//!
//! If you know the format, use @[YMD.parse] instead:
//!
//! @code
//!   > Calendar.parse("%Y-%M-%D %h:%m","2040-11-08 2:46");
//!   Result: Minute(Thu 8 Nov 2040 2:46 CET)
//!   > Calendar.parse("%Y w%W %e %h:%m %p %z","1913 w4 monday 2:14 pm CET");
//!   Result: Minute(Mon 20 Jan 1913 14:14 CET)
//! @endcode
//!
//! The format characters are described in @[YMD.parse].
//!
//! If this is too slow, there is currently no faster solution in Pike,
//! except possibly @[sscanf] and manual calculations and creation of
//! time objects.
//! @endsection
//!
//! @section How do I get from unix time to a time period and back?
//! Create the time period with the unix time, and use the
//! @expr{unix_time()@} method of the time period to get it back:
//!
//! @code
//!   > Calendar.Day("unix",987654321);
//!   Result: Day(Thu 19 Apr 2001)
//!   > Calendar.Second("unix",987654321);
//!   Result: Second(Thu 19 Apr 2001 6:25:21 CEST)
//!
//!   > Calendar.Day("unix",987654321)->unix_time();
//!   Result: 987631200
//! @endcode
//!
//! Note that you will get the time for the start of the time period.
//! Unix time is timezone independent.
//!
//! The time of day units (seconds, hours, etc) use unix time as their
//! internal representation of time.
//! @endsection
//!
//! @section How do I do the same conversions with julian day numbers?
//! Julian day numbers are used as the internal representation for days,
//! and for most other bigger-than-time-of-day calculations.
//!
//! @code
//!   > Calendar.Day("julian",2454545);
//!   Result: Day(Wed 19 Mar 2008)
//!   > Calendar.Second("julian",2430122.0);
//!   Result: Second(Tue 6 May 1941 13:00:00 CET)
//! @endcode
//!
//! Julian day numbers of days and bigger units are integers, representing
//! the new julian number on that day. Julian day numbers of time of day
//! units are floats.
//!
//! @code
//!   > Calendar.Day("unix",987654321)->julian_day();
//!   Result: 2452019
//!   > Calendar.Second("unix",987654321)->julian_day();
//!   Result: 2452018.68427083
//! @endcode
//!
//! Watch out for the float precision, though. Since julian day numbers
//! are around 2500000, the precision on time of day is about
//! 50 microseconds.
//! @endsection
//!
//! @section How do I convert a time period to another timezone?
//! Use @expr{set_timezone()@}:
//!
//! @code
//!   > Calendar.dwim_time("2001 2 3 23:14:23 PST")
//!       ->set_timezone("Europe/Stockholm");
//!   Result: Second(Sun 4 Feb 2001 8:14:23 CET)
//! @endcode
//!
//! The timezone @expr{"locale"@} is the local timezone.
//! @endsection
//!
//! @section How do I print a time period?
//! Use one of the @expr{format_xxx()@} methods. You can either print it
//! depending on the type of time period,
//!
//! @code
//!   > Calendar.dwim_time("2001 2 3 23:14:23 PST")->format_nice();
//!   Result: "3 Feb 2001 23:14:23"
//!   > Calendar.Week(2001,2)->format_nice();
//!   Result: "w2 2001"
//! @endcode
//!
//! or in a format that doesn't depend on the type,
//!
//! @code
//!   > Calendar.Week(2001,2)->format_ymd();
//!   Result: "2001-01-08"
//!   > Calendar.Day(2001,1,10)->format_time();
//!   Result: "2001-01-10 00:00:00"
//! @endcode
//!
//! All the formats are listed in @[Time.TimeofDay.format_time] and
//! @[YMD.YMD.format_time].
//! @endsection
//!
//! @section How old am I?
//! First, you need to create the time period representing your age:
//!
//! @code
//!   > object t=Calendar.dwim_time("1638 dec 23 7:02 pm")
//!       ->distance(Calendar.dwim_time("2001-01-10 10:53:33"));
//!   > t;
//!   Result: Second(Thu 23 Dec 1638 19:02:00 LMT - Wed 10 Jan 2001 10:53:33 CET)
//! @endcode
//!
//! Now, you can ask for instance how many years this is,
//!
//! @code
//!   > t->how_many(Calendar.Year);
//!   Result: 362
//! @endcode
//!
//! or how many periods of 17 seconds it is:
//!
//! @code
//!   > t->how_many(Calendar.Second()*17);
//!   Result: 672068342
//! @endcode
//!
//! Use @expr{distance()@} and not @expr{range()@}, since the latter
//! includes the destination time period too:
//!
//! @code
//!   > Calendar.dwim_day("00-01-02")->range(Calendar.Week(2000,2))
//!       ->how_many(Calendar.Day());
//!   Result: 15
//!   > Calendar.dwim_day("00-01-02")->distance(Calendar.Week(2000,2))
//!       ->how_many(Calendar.Day());
//!   Result: 8
//! @endcode
//! @endsection
//!
//! @section In 983112378 days, what weekday will it be?
//! Take the day, add the number, and ask the object:
//!
//! @code
//!   > (Calendar.Day(2001,1,10)+983112378)->week_day_name();
//!   Result: "Saturday"
//! @endcode
//!
//! Adding an integer moves the time period that number of its own
//! size, so @expr{Calendar.Year()+2@} moves two years forward, but
//! @expr{Calendar.now()+2@} doesn't move at all, since now has zero
//! size.
//!
//! To add a number of another time unit, multiply that unit:
//!
//! @code
//!   > Calendar.Day(2001,1,10)+3*Calendar.Year();
//!   Result: Day(Sat 10 Jan 2004)
//!   > Calendar.Day(2001,1,10)+3*Calendar.Minute()*134;
//!   Result: Minute(Wed 10 Jan 2001 6:42 CET - Thu 11 Jan 2001 6:42 CET)
//! @endcode
//!
//! The last result is still as long as the day was.
//! @endsection
//!
//! @section Are there other calendars?
//! Yes. @expr{Calendar.Day@} is really a shortcut to
//! @expr{Calendar.ISO.Day@}. These calendars exist:
//!
//! @dl
//!   @item Gregorian
//!     This is the base module for Julian style calendars,
//!     despite the name. Most calendars of today are in sync
//!     with the Gregorian calendar. See @[Gregorian].
//!   @item ISO
//!     This inherits the Gregorian calendar to tweak it to
//!     conform to the ISO standards. Most affected are weeks,
//!     which start on Monday in the ISO calendar.
//!     This is also the default calendar. See @[ISO].
//!   @item Discordian
//!     The Discordian calendar as described in Principia Discordia
//!     is in sync with the Gregorian calendar. See @[Discordian].
//!   @item Coptic
//!     The Coptic calendar is in sync with the Gregorian calendar,
//!     so this module too inherits and tweaks the Gregorian module.
//!     It needs to be adjusted for historical use. See @[Coptic].
//!   @item Julian
//!     This is the Julian calendar, with the small changes
//!     to the Gregorian calendar (leap years). See @[Julian].
//!   @item Badi (Baha'i)
//!     The Badi calendar used by the Baha'i religion is based on the
//!     solar year. For the time being it is in sync with the Gregorian
//!     calendar. See @[Badi].
//!   @item Islamic
//!     This is the Islamic calendar, using the 'Calendrical
//!     Calculations' rules for new moon. It is based
//!     directly on the YMD module. See @[Islamic].
//!   @item Stardate
//!     This is the (TNG) Stardate calendar, which consists
//!     of one time unit only, the Tick (1000 Ticks is one earth year).
//!     It is based directly on TimeRanges. See @[Stardate].
//! @enddl
//! @endsection
//!
//! @section How do I convert between the calendars?
//! Give the time period to be converted to the constructor of the
//! time period you want:
//!
//! @code
//!   > Calendar.Coptic.Day(Calendar.dwim_day("14 feb 1983"));
//!   Result: Day(Mon 7 Ams 1699)
//!   > Calendar.Islamic.Day(Calendar.dwim_day("14 feb 1983"));
//!   Result: Day(ith 1 Djumâda'l-ûla 1403 AH)
//!   > Calendar.Day(Calendar.Stardate.Tick(4711));
//!   Result: Day(Sat 17 Sep 2327 0:00 CEST sharp)
//! @endcode
//! @endsection
//!
//! @section Isn't there a calendar for my country?
//! Your country probably uses the ISO calendar, with just different
//! names for the months. Language is a parameter to the time periods,
//! as well as the timezone.
//!
//! You set the language with @expr{set_language()@}:
//!
//! @code
//!   > Calendar.Day(2001,1,10)->set_language("pt")->format_ext_ymd();
//!   Result: "Quarta-feira, 10 Janeiro 2001"
//!   > Calendar.Day(2001,1,10)->set_language("roman")->format_ext_ymd();
//!   Result: "Mercurii dies, X Ianuarius MMDCCLIII ab urbe condita"
//! @endcode
//!
//! Not all languages are supported. If you miss your favourite language,
//! or find errors in one, the languages are in the file
//! @tt{Languages.pmod@}. These languages are supported, with the names
//! and codes that can be given to @expr{set_language()@}:
//!
//! @dl
//!   @item ISO
//!     @expr{"iso"@} (the default, English)
//!   @item Afrikaans
//!     @expr{"af"@}, @expr{"afr"@}
//!   @item Austrian
//!     @expr{"de_at"@}
//!   @item Basque
//!     @expr{"eu"@}, @expr{"eus"@}
//!   @item Catalan
//!     @expr{"ca"@}, @expr{"cat"@}
//!   @item Croatian
//!     @expr{"hr"@}, @expr{"hrv"@}
//!   @item Danish
//!     @expr{"da"@}, @expr{"dan"@}
//!   @item Dutch
//!     @expr{"nl"@}, @expr{"nld"@}
//!   @item English
//!     @expr{"en"@}, @expr{"eng"@}
//!   @item Estonian
//!     @expr{"et"@}, @expr{"est"@}
//!   @item Faroese
//!     @expr{"fo"@}, @expr{"fao"@}
//!   @item Finnish
//!     @expr{"fi"@}, @expr{"fin"@}
//!   @item French
//!     @expr{"fr"@}, @expr{"fra"@}
//!   @item Galician
//!     @expr{"gl"@}, @expr{"glg"@}
//!   @item German
//!     @expr{"de"@}, @expr{"deu"@}
//!   @item Greek
//!     @expr{"el"@}, @expr{"gr"@}
//!   @item Greenlandic
//!     @expr{"kl"@}, @expr{"kal"@}
//!   @item Hungarian
//!     @expr{"hu"@}, @expr{"hun"@}
//!   @item Icelandic
//!     @expr{"is"@}, @expr{"isl"@}
//!   @item Indonesian
//!     @expr{"id"@}
//!   @item Irish (Gaelic)
//!     @expr{"ga"@}, @expr{"gle"@}
//!   @item Italian
//!     @expr{"it"@}, @expr{"ita"@}
//!   @item Latin
//!     @expr{"la"@}, @expr{"lat"@}
//!   @item Latvian
//!     @expr{"lv"@}, @expr{"lav"@}
//!   @item Lithuanian
//!     @expr{"lt"@}, @expr{"lit"@}
//!   @item Norwegian
//!     @expr{"no"@}, @expr{"nor"@}
//!   @item Persian
//!     @expr{"fa"@}, @expr{"fas"@}
//!   @item Polish
//!     @expr{"pl"@}, @expr{"pol"@}
//!   @item Portuguese
//!     @expr{"pt"@}, @expr{"por"@}
//!   @item Roman (Roman Latin)
//!     @expr{"roman"@}
//!   @item Romanian
//!     @expr{"ro"@}, @expr{"ron"@}
//!   @item Serbian
//!     @expr{"sr"@}, @expr{"srp"@}
//!   @item Slovenian
//!     @expr{"sl"@}, @expr{"slv"@}
//!   @item Spanish
//!     @expr{"es"@}, @expr{"spa"@}
//!   @item Swedish
//!     @expr{"sv"@}, @expr{"swe"@}
//!   @item Turkish
//!     @expr{"tr"@}, @expr{"tur"@}
//!   @item Welsh
//!     @expr{"cy"@}, @expr{"cym"@}
//! @enddl
//! @endsection
//!
//! @section Isn't there a calendar I'm missing?
//! Not if it isn't listed above. These calendars are missing, among
//! others:
//!
//! @ul
//!   @item
//!     Chinese
//!   @item
//!     Jewish or Hebrew
//!   @item
//!     Maya
//! @endul
//!
//! The first two are based on astronomical events, but Maya is totally
//! numeric.
//! @endsection
//!
//! @section I don't like that weeks start on Mondays.
//! According to the ISO 8601 standard, weeks start on Mondays.
//!
//! If you want weeks to start on Sundays, use @expr{Calendar.Gregorian.Day@},
//! etc.
//! @endsection
//!
//! @section How do I find out which days are red in a specific region?
//! Use @expr{Calendar.Events.@i{region@}@}, see @[Events]. It contains the
//! events for the region, as a @[Event.SuperEvent]. You can ask this object
//! to filter out the holidays,
//!
//! @code
//!   Calendar.Events.se->holidays();
//! @endcode
//!
//! which is a superevent containing only holidays.
//!
//! To use this information, you can for instance use @expr{scan()@}, here
//! in an example to see what red days there were in Sweden in January
//! 2001:
//!
//! @code
//!   > sort(Calendar.Events.se->filter_flag("h")->scan(Calendar.Month(2001,1)));
//!   Result: ({ /* 6 elements */
//!               Day(Mon 1 Jan 2001),
//!               Day(Sat 6 Jan 2001),
//!               Day(Sun 7 Jan 2001),
//!               Day(Sun 14 Jan 2001),
//!               Day(Sun 21 Jan 2001),
//!               Day(Sun 28 Jan 2001)
//!           })
//! @endcode
//! @endsection
//!
//! @section How accurate is the events information?
//! For some regions, very. For most regions, not very.
//!
//! The first reason is lack of information of this kind on
//! the web, especially sorted into useful rules (like "the
//! third monday after 23 dec", not "8 jan").
//!
//! The second reason is lack of time and interest to do
//! research, which is a rather tedious job.
//!
//! If you want to help, check your region in the file
//! @tt{events/regional@}, and send a patch to the Pike project.
//! @endsection
//!
//! @section My timezone says it's DST. It's wrong.
//! Possibly the local timezone detector didn't find your timezone by
//! itself, or found the wrong timezone, or you use the wrong timezone.
//!
//! To make sure the right timezone is used, use the standard
//! timezone names. Those aren't "CET" or "PST", but
//! "Europe/Amsterdam" or "America/Dawson".
//!
//! Or the date may be in the future and the daylight saving rules have
//! changed since your Pike was released. Then you can either update Pike
//! or update the timezone data, which comes from the IANA time zone
//! database, see @[Timezone].
//! @endsection

//! @module ISO_UTC
//!   @[Calendar.ISO] with the timezone set to @expr{"UTC"@}.

//! @decl inherit ISO

//! @endmodule

//! @decl inherit ISO
//!
//! Symbol lookups directly in @[Calendar] default to
//! looking up the same symbol in @[Calendar.ISO], which uses
//! the local timezone.

//! @module Bahai
//!   This is an alias for @[Calendar.Badi].

//! @decl inherit Badi

//! @endmodule

constant II = 1;
//! Recognition constant for Calendar module API 2.

//! @module default_rules
//!   This is the default ruleset (which is ISO).

//! @decl inherit Ruleset

//! @endmodule

#if 1
protected mixed `[](string what)
{
   if (!booted)
   {
      if (what == "_module_value") return UNDEFINED;
      booted++;
      stage++;

// load ISO
// it can crash here if you're loading from compiled modules
// that is updated without all of the calendar module is updated
      iso_utc=master()->resolv("Calendar")["ISO"];
      iso_utc=iso_utc->set_timezone("UTC");
      object Time = master()->resolv("Calendar")["Time"];
      Time->Day = iso_utc->cDay;
      stage--;

      // Timezone dynamically loads ISO_UTC. It is however the only
      // part of Calendar that uses ISO_UTC.
      object tz=
         master()->resolv("Calendar")["Timezone"]["locale"];
      default_rules->timezone=tz; // destructive!
   }

   // If it isn't magic, use the master resolver.
   if ( !magic[what] || (stage && what!="default_rules")) return UNDEFINED;

   switch (what)
   {
      case "Bahai":
         return master()->resolv("Calendar")["Badi"];
      case "ISO_UTC":
         return iso_utc;
      case "II":
	 return 1;
      case "default_rules":
         if (!default_rules)
	 {
	    default_rules=master()->resolv("Calendar")["Ruleset"]();
            default_rules=default_rules->set_language("ISO");
	 }
         return default_rules;
   }
   if (!defcal)
   {
      stage++;
      defcal=master()->resolv("Calendar")["ISO"];
      stage--;
   }
   return defcal[what];
}

protected mixed `-> (string what)
{
  // This becomes an alias.
  return `[] (what);
}
#endif
