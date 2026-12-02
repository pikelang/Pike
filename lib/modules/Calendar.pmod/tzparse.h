/* -*- mode: Pike; c-basic-offset: 3; -*- */

#include "tzoffset.h"

protected int parse_offset(string text)
{
   int sign = has_prefix(text, "-") ? -1 : 1;
   string clock = text;
   if (has_prefix(clock, "-") || has_prefix(clock, "+")) clock = clock[1..];
   array(string) fields = clock / ":";
   if (sizeof(fields) > 3) complain("invalid offset %O\n", text);

   array(int) parts = ({});
   foreach (fields, string field) {
      string digits;
      if (!sizeof(field) || sscanf(field, "%[0-9]", digits) != 1 ||
          digits != field)
         complain("invalid offset %O\n", text);
      parts += ({ (int)digits });
   }
   parts += ({ 0, 0 });
   if (parts[1] >= 60 || parts[2] > 60) complain("invalid offset %O\n", text);
   return sign * (parts[0] * 3600 + parts[1] * 60 + parts[2]);
}

protected int fixed_save(string spec)
{
   if (spec == "-") return 0;
   if (sizeof(spec) && has_value("+-0123456789", spec[0]))
      return parse_offset(spec);
   return UNDEFINED;
}

protected array(int|string) parse_tod(string text)
{
   string suffix = "w";
   if (sizeof(text)) {
      string tail = text[<0..];
      if ((< "w", "s", "u", "g", "z" >)[tail]) {
         suffix = tail == "g" || tail == "z" ? "u" : tail;
         text = text[..<1];
      }
   }
   return ({ parse_offset(text), suffix });
}

protected array(int|string)|int(0..0) parse_until(string text)
{
   array(string) fields = replace((text / "#")[0], "\t", " ") / " " - ({ "" });
   if (sizeof(fields) && fields[0] == "until") fields = fields[1..];
   if (!sizeof(fields)) return 0;

   int year;
   string rest;
   if (sizeof(fields) > 4 || sscanf(fields[0], "%d%s", year, rest) != 2 || rest != "")
      complain("invalid UNTIL %O\n", text);

   object month = Year(year)->month(sizeof(fields) > 1 ? fields[1] : "Jan");
   object day = month->day(1);
   if (sizeof(fields) > 2) {
      string spec = fields[2];
      mapping(string:int) weekdays = ([
         "Mon":1, "Tue":2, "Wed":3, "Thu":4, "Fri":5, "Sat":6, "Sun":7,
      ]);
      string name;
      int n;
      if (sscanf(spec, "%d%s", n, rest) == 2 && !sizeof(rest)) {
         day = month->day(n);
      } else if (has_prefix(spec, "last") && weekdays[spec[4..]]) {
         day = month->day(-1);
         day = day->add(-((day->week_day() - weekdays[spec[4..]] + 7) % 7));
      } else if (sscanf(spec, "%s>=%d%s", name, n, rest) == 3 &&
                 !sizeof(rest) && weekdays[name]) {
         day = month->day(n);
         day = day->add((weekdays[name] - day->week_day() + 7) % 7);
      } else if (sscanf(spec, "%s<=%d%s", name, n, rest) == 3 &&
                 !sizeof(rest) && weekdays[name]) {
         day = month->day(n);
         day = day->add(-((day->week_day() - weekdays[name] + 7) % 7));
      } else {
         complain("invalid UNTIL day %O\n", spec);
      }
   }
   array(int|string) time = sizeof(fields) > 3 ? parse_tod(fields[3]) : ({ 0, "w" });
   return ({ day->unix_time() + [int]time[0], time[1] });
}
