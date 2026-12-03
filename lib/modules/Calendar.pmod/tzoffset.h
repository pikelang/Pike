/* -*- mode: Pike; c-basic-offset: 3; -*- */

protected string format_tz_offset(int east)
{
   int seconds = abs(east);
   string sign = east < 0 ? "-" : "+";
   int hours = seconds / 3600;
   int minutes = seconds / 60 % 60;
   seconds %= 60;
   if (seconds) return sprintf("%s%02d%02d%02d", sign, hours, minutes, seconds);
   if (minutes) return sprintf("%s%02d%02d", sign, hours, minutes);
   return sprintf("%s%02d", sign, hours);
}

protected int wall_until(int wall, int offset_to_utc,
                         function(int:array(array(string|int))) periods)
{
   int jd = 2440588 + wall / 86400;
   array(array(string|int)) before = periods(jd - 1);
   array(array(string|int)) after = periods(jd + 1);
   int save = [int]before[0][2];

   // Use the SAVE in force immediately before UNTIL. A rule at the
   // same instant belongs to the next zone era.
   array(array(string|int)) shifts = before[1..];
   if (!equal(before, after)) shifts += after[1..];
   foreach (shifts, array(string|int) shift) {
      int until = wall + offset_to_utc - save;
      if (([int]shift[0] - 2440588) * 86400 + [int]shift[1] >= until)
         return until;
      save = [int]shift[2];
   }
   return wall + offset_to_utc - save;
}

protected array(string|int) utc_rule_period(int ux, int jd, int year_start,
                           int leap,
                           function(int:array(array(string|int))) periods)
{
   array(array(string|int)) shifts = periods(jd);
   // A local transition near New Year can fall in a different UTC year.
   if (jd < year_start + 2) shifts = periods(jd - 2) + shifts[1..];
   else if (jd >= year_start + 363 + leap) shifts += periods(jd + 2)[1..];

   array(string|int) active = shifts[0];
   foreach (shifts[1..], array(string|int) shift) {
      if (ux < ([int]shift[0] - 2440588) * 86400 + [int]shift[1]) break;
      active = shift;
   }
   return active;
}
