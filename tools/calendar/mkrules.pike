/* -*- mode: Pike; c-basic-offset: 3; -*- */

// This is a script to generate timezones.txt, and to update the tables
// in TZnames.pmod, from the IANA time zone database,
// https://www.iana.org/time-zones
//
// source datafile are usually found somewhere around zic(8),
// if they exist in the system.
//
// Most systems only have compiled files, just like pike,
// and zic(8) is the usual compiler.

// bin/pike tools/calendar/mkrules.pike [<tzdata files>]
//
// Without arguments the files in lib/modules/Calendar.pmod/tzdata are used.

// This script alters the zones and abbr2zones tables in TZnames.pmod,
// and generates the file timezones.txt, which Timezone.pmod reads the
// timezones from. Both are in lib/modules/Calendar.pmod.

#charset utf-8
#pike __REAL_VERSION__

#if !constant(zero)
typedef int(0..0) zero;
#endif

// The module directory in the same source tree as this script.
constant calendar_dir = combine_path(__DIR__, "../../lib/modules/Calendar.pmod");

object cal=Calendar.ISO->set_timezone("UTC");
function Year=cal->Year;

mapping rules=([]);
mapping zones=([]);
mapping links=([]);
mapping links_backward=([]);
array arules=({});
array azones=({});

mapping(string:array(string)) abbr2zones = ([
  "DFT":({ "Europe/Oslo", "Europe/Paris" }),
  "NFT":({ "Europe/Oslo", "Europe/Paris" }),
]);

void add_abbr(string abbr, string zone)
{
   abbr2zones[abbr] += ({ zone });
}

#include "../../lib/modules/Calendar.pmod/tzparse.h"

class MyRule (string id)
{
   array(string) lines = ({});

   multiset(string) symbols = (<>);
   multiset(int) saves = (< 0 >);

   protected void check_year(string year, string ... others)
   {
      if (!(int)year && !has_value(others, year))
         complain("unknown year %O\n", year);
   }

   protected void check_day(string month, string day)
   {
      constant weekdays = (< "Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun" >);
      string weekday;
      int n;

      if (!has_value(({ "Jan", "Feb", "Mar", "Apr", "May", "Jun",
                        "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" }), month))
         complain("unknown month %O\n", month);
      if (day == (string)(int)day) return;
      if (sscanf(day, "last%s", weekday) != 1 &&
          sscanf(day, "%s>=%d", weekday, n) != 2 &&
          sscanf(day, "%s<=%d", weekday, n) != 2)
         complain("unknown rule method %O\n", day);
      if (!weekdays[weekday])
         complain("unknown weekday %O (%s)\n", weekday, day);
   }

   void add(string line)
   {
      array(string) a = line / " ";
      if (sizeof(a) != 8) complain("illegal rule line format\n");

      check_year(a[0], "min");
      check_year(a[1], "max", "only");
      if (!(< "-", "odd", "even" >)[a[2]])
         complain("unknown year type %O\n", a[2]);
      check_day(a[3], a[4]);
      parse_tod(a[5]);
      saves[parse_offset(a[6])] = 1;
      symbols[a[7] == "-" ? "" : a[7]] = 1;

      lines += ({ line });
   }

   string dump()
   {
      return sprintf("Rule %s\n%s\n\n", id, lines * "\n");
   }
}

class Zone (string id)
{
   array(string) lines = ({});
   array(array) rules = ({});

   void add(string line)
   {
      array(string) a = line / " ";
      if (sizeof(a) < 3)
         complain("parse error\n");

      parse_until(a[3..] * " ");
      rules += ({ ({ parse_offset(a[0]), // offset
                     a[1], // rule or added offset
                     a[2], // string
                  }) });
      lines += ({ line });
   }

   void collect_abbreviations()
   {
      foreach (rules, array a) {
         int save = fixed_save(a[1]);
         MyRule rule = global::rules[a[1]];
         if (undefinedp(save) && !rule)
            complain("Missing rule %O for zone %O.\n", a[1], id);
         if (has_value(a[2], "%z")) {
            foreach (rule ? indices(rule->saves) : ({ save }), int delta)
               add_abbr(replace(a[2], "%z", format_tz_offset(a[0] + delta)), id);
            continue;
         }
         foreach(a[2]/"/", string fmt) {
            multiset(string) symbols = rule && rule->symbols;
            if (has_value(fmt, "%s")) {
               if (!symbols) {
                  werror("Warning: Rule %O not found (yet).\n", a[1]);
                  symbols = (< "" >);
               }
               foreach(indices(symbols), string sym) {
                  if (fmt == "%s") {
                     // Heuristic: sym should be a full abbreviation.
                     if (sizeof(sym) < 3) continue;
                  } else {
                     // Heuristic: sym should be a DST or similar abbreviation.
                     if (sizeof(sym) > 2) continue;
                  }
                  add_abbr(sprintf(fmt, sym), id);
	       }
            } else {
               add_abbr(fmt, id);
            }
	 }
      }
   }

   string dump()
   {
      // The links to zones that have their own definition aren't used.
      array(string) aliases =
         filter(links[id] || ({}), lambda(string s) { return !zones[s]; });
      return sprintf("Zone %s\n%s\n\n", ({ id }) * " " +
                     map(sort(aliases), lambda(string s) { return " " + s; }) *
                     "", lines * "\n");
   }
}

void complain(string fmt,mixed ... args)
{
   throw( sprintf(fmt,@args) );
}

void collect_rules(string file)
{
   int n=0;
   werror("Reading %O...\n",file);
   string s=Stdio.read_bytes(file),t;
   if (!s)
   {
      // NB: This file is often used with the system Pike, so
      //     it can't use %m yet.
      error("%s: Failed to open file: %s.\n", file, strerror(errno()));
   }

   // Current (2017) tzdata files are in UTF-8.
   catch {
     s =  utf8_to_string(s);
   };

   Zone lastz;

   foreach (s/"\n",string line)
   {
      n++;
      mixed err=catch
      {
         line = String.normalize_space((line / "#")[0]);
         if (!sizeof(line)) continue;
         if (sscanf(line, "Zone %s %s", s, t) == 2)
         {
            if (!(lastz = zones[s])) {
               lastz = zones[s] = Zone(s);
               azones += ({ lastz });
            }
            lastz->add(t);
         }
         else if (sscanf(line, "Rule %s %s", s, t) == 2)
         {
            if (!rules[s]) {
               rules[s] = MyRule(s);
               arules += ({ rules[s] });
            }
            rules[s]->add(t);
            lastz = 0;
         }
         else if (sscanf(line, "Link %s %s", s, t) == 2)
         {
            // link t to s
            if (links_backward[t]) {
               // Remove old link.
               links[links_backward[t]] -= ({ t });
            }
            links[s] += ({ t });
            links_backward[t] = s;
         }
         else if ((<'-', '+'>)[line[0]] || (line[0] >= '0' && line[0] <= '9'))
         {
            if (!lastz) complain("implicit zone line w/o zone\n");
            lastz->add(line);
         }
         else
            complain("unknown keyword %O...\n", line[..10]);
      };
      if (err)
         error("%s:%d: %s", file, n,
               stringp(err) ? err : describe_error(err));
   }
}

protected void write_generated(string filename, string source)
{
   string data = string_to_utf8(source);
   werror("Writing %s (%d bytes)...\n", filename, sizeof(data));
   filename = combine_path(calendar_dir, filename);
   mv(filename, filename + "~");
   if (Stdio.write_file(filename, data) != sizeof(data))
      error("Failed to write %s.\n", filename);
}

int main(int ac,array(string) am)
{
   array(string) files = am[1..];
   if (!sizeof(files))
   {
      werror("Defaulting to reading zonefiles from %s...\n",
             combine_path(calendar_dir, "tzdata"));
      files = get_dir(combine_path(calendar_dir, "tzdata"));
      if (!files) error("Failed to list the bundled tzdata directory.\n");
      files = filter(files,
                     lambda(string fname) {
                        if ((< ".gitignore", "Makefile", "Theory", "calendars",
                               "leapseconds", "version", >)[fname] ||
                            (upper_case(fname) == fname) ||
                            has_value(fname, ".") ||
                            has_prefix(fname, "solar")) {
                           return 0;
                        }
                        return 1;
                     });
      // Sort and move backzone to last as it references
      // rules defined in the other files. It also contains
      // overrides for rules and aliases in the other files.
      files = sort(files);
      if (has_value(files, "backzone")) {
         files = (files - ({ "backzone" })) + ({ "backzone" });
      }
      files = map(files, lambda(string fname) {
         return combine_path(calendar_dir, "tzdata", fname);
      });
   }
   map(files, collect_rules);
   if (!sizeof(azones)) error("No timezone definitions found.\n");
   foreach (azones, Zone z) z->collect_abbreviations();

   string version = Stdio.read_bytes(combine_path(files[0], "../version"));

   string timezones =
      "# Timezones and daylight saving rules, read by Timezone.pmod.\n"
      "#\n"
      "# NOTE: This file is generated by tools/calendar/mkrules.pike from the\n"
      "#       files in tzdata; please do not edit manually.\n"
      "#\n"
      "# Version: " + String.trim(version || "unknown") + "\n\n";

   foreach (links; string id; array(string) aliases)
      if (!zones[id] && sizeof(aliases))
         error("Link to the unknown zone %O from %{%O %}\n", id, aliases);

   sort(azones->id, azones);
   timezones += azones->dump() * "";
   sort(arules->id, arules);
   timezones += arules->dump() * "";

   mapping zs=([]);
   foreach (azones,Zone z)
      if (sscanf(z->id,"%s/%s",string s,string t)==2)
	 zs[s]=(zs[s]||({}))+({t});

   // Read and parse the original TZnames.pmod file.
   string orig_names =
      Stdio.read_bytes(combine_path(calendar_dir, "TZnames.pmod"));
   if (!orig_names) error("Failed to read TZnames.pmod.\n");
   catch {
     orig_names = utf8_to_string(orig_names);
   };
   array(string) fragments = orig_names/" zones=";
   if (sizeof(fragments) == 1) fragments = orig_names/" zones =";
   if (sizeof(fragments) > 2)
     fragments = ({ fragments[0], fragments[1..] * " zones =" });
   fragments[1] = (fragments[1]/"]);\n\n")[1..]*"]);\n\n";

   string t = fragments[0] + " zones =\n"
     "([\n";

   multiset(string) zone_names = (multiset)indices(zs);

   zone_names->SystemV = 0;
   zone_names->Etc = 0;

   // Historical ordering...
   foreach (({"America", "Pacific", "Antarctica", "Atlantic", "Indian",
	      "Europe", "Africa", "Asia", "Australia" }), string co) {
      t +=
	 sprintf("   %-13s({%-=60s\n",
		 sprintf("%O:",co),
                 map(sort(zs[co] || ({})),lambda(string s) { return sprintf("%O",s); })
		 *", "+"}),");
      zone_names[co] = 0;
   }
   // Take care of any remaining zones (probably none).
   foreach (sort(indices(zone_names)),string co) {
      t +=
	 sprintf("   %-13s({%-=60s\n",
		 sprintf("%O:",co),
		 map(sort(zs[co]),lambda(string s) { return sprintf("%O",s); })
		 *", "+"}),");
   }
   t += "]);\n\n" +
      fragments[1];

   // Update the abbreviation table as well.
   fragments = t/" abbr2zones=";
   if (sizeof(fragments) == 1) fragments = t/" abbr2zones =";
   if (sizeof(fragments) > 2)
      fragments = ({ fragments[0], fragments[1..] * " abbr2zones =" });
   fragments[1] = (fragments[1]/"]);\n\n")[1..]*"]);\n\n";

   t = fragments[0] + " abbr2zones =\n"
      "([\n";

   foreach(sort(indices(abbr2zones)), string abbr) {
      t += sprintf("   %q: ({\n", abbr);
      array(string) zones = abbr2zones[abbr];
      foreach(Array.uniq(sort(zones)); int i; string zone)
        t += sprintf("%*s%q,\n", 5, "", zone);
      t += "   }),\n";
   }

   t += "]);\n\n" +
      fragments[1];

   // Cleanup white-space at end of line.
   string t2 = t;
   while ((t = replace(t2,
		       ({ "                        \n",
			  "                    \n",
			  "                \n",
			  "            \n",
			  "        \n",
			  "    \n",
			  "  \n",
			  " \n", }), ({ "\n" })*8)) != t2) {
     t2 = t;
   }

   write_generated("timezones.txt", timezones);
   write_generated("TZnames.pmod", t);

   return 0;
}
