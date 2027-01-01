/* -*- mode: Pike; c-basic-offset: 3; -*- */

#charset utf-8
#pike __REAL_VERSION__

protected string flat(string s)
{
   return replace(lower_case(s),
		  "àáâãäåæçèéêëìíîïðñòóôõöøùúûüýþÿ'- "/1,
		  "aaaaaaeceeeeiiiidnoooooouuuuyty"/1+({""})*3);
}

protected class _language_base
{
   inherit Calendar.Rule.Language;

   protected mapping events_translate=0;

   string translate_event(string name)
   {
      if (events_translate) return events_translate[name]||name;
      return name;
   }
}

protected class _ymd_base
{
   inherit _language_base;

   protected mapping(int:string) month_n2s;
   protected mapping(int:string) month_n2ss;
   protected mapping(string:int) month_s2n;
   protected mapping(int:string) week_day_n2s;
   protected mapping(int:string) week_day_n2ss;
   protected mapping(string:int) week_day_s2n;

   string|zero name()
   {
     //  Perform the inverse operation to the `[] method below. We don't
     //  care about normalizing the name among several aliases.
     string cls = function_name(object_program(this));
     if (has_prefix(cls, "c"))
       return lower_case(cls[1..]);
     return 0;
   }

   string month_name_from_number(int n)
   {
      return month_n2s[n];
   }

   string month_shortname_from_number(int n)
   {
      return month_n2ss[n];
   }

   int month_number_from_name(string name)
   {
      int j=(month_s2n[name])
	 || (month_s2n[flat(name)]);
      if (!j) error("no such month of year: %O\n",name);
      return j;
   }

   string week_day_name_from_number(int n)
   {
      return week_day_n2s[n];
   }

   string week_day_shortname_from_number(int n)
   {
      return week_day_n2ss[n];
   }

   int week_day_number_from_name(string name)
   {
      int j=(week_day_s2n[name])
	 || (week_day_s2n[flat(name)]);
      if (!j) error("no such day of week: %O\n",name);
      return j;
   }

   string week_name_from_number(int n)
   {
      return sprintf("w%d",n);
   }

   int week_number_from_name(string s)
   {
      int w;
      if (sscanf(s,"w%d",w)) return w;
      if (sscanf(s,"%d",w)) return w;
      return 0;
   }

   string year_name_from_number(int y)
   {
      if (y<1) return sprintf("%d BC",1-y);
      return (string)y;
   }

   int year_number_from_name(string name)
   {
      int y;
      string x;
      if (sscanf(name,"%d%s",y,x)==1 ||
	  x=="")
	 return y>=0?y:y+1; // "-1" == integer year 0
      switch (x)
      {
	 case "AD": case " AD": return y;
	 case "BC": case " BC": return -y+1;
	 default:
	    error("Can't understand year.\n");
      }
   }

   string month_day_name_from_number(int d,int mnd)
   {
      return (string)d;
   }

// gregorian defaults

   string gregorian_week_day_name_from_number(int n)
   {
      return week_day_n2s[(n+5)%7+1];
   }

   string gregorian_week_day_shortname_from_number(int n)
   {
      return week_day_n2ss[(n+5)%7+1];
   }

   int gregorian_week_day_number_from_name(string name)
   {
      int j=(week_day_s2n[flat(name)]);
      if (!j) error("no such day of week: %O\n",name);
      return j%7+1;
   }

   string gregorian_year_name_from_number(int y)
   {
      if (y<1) return sprintf("%d BC",1-y);
      return sprintf("%d AD",y);
   }


// discordian defaults

   string discordian_month_name_from_number(int n)
   {
      return ({0,"Chaos","Discord","Confusion","Bureaucracy","The Aftermath"})[n];
   }

   string discordian_month_shortname_from_number(int n)
   {
      return ({0,"Chs","Dsc","Cfn","Bcy","Afm"})[n];
   }

   int discordian_month_number_from_name(string name)
   {
      return (["chaos":1,"discord":2,"confusion":3,
	       "bureaucracy":4,"the aftermath":5,
	       "chs":1,"dsc":2,"cfn":3,"bcy":4,"afm":5])
	 [flat(name)];
   }

   string discordian_week_day_shortname_from_number(int n)
   {
      return ({0,"SM","BT","PD","PP","SO","ST"})[n];
   }

   string discordian_week_day_name_from_number(int n)
   {
      return ({0,"Sweetmorn","Boomtime","Pungenday","Prickle-Prickle",
	       "Setting Orange","St. Tib's day"})[n];
   }

   int discordian_week_day_number_from_name(string name)
   {
      return (["sweetmorn":1,"boomtime":2,"pungenday":3,"prickle-prickle":4,
	       "setting orange":5,"st. tib's day":6,
	       "prickleprickle":4,"setting":5,"orange":5,"tib":6,"tibs":6,
	       "sttib":6,"sttibs":6,"saint tib's day":6,
	       "sm":1,"bt":2,"pd":3,"pp":4,"so":5,"st":6])
	 [flat(name)];
   }

   string discordian_week_name_from_number(int n)
   {
      return "w"+n;
   }

   string discordian_year_name_from_number(int y)
   {
      return (string)y;
   }

// coptic defaults

   string coptic_month_name_from_number(int n)
   {
      return ({0,"Tout","Baba","Hator","Kiahk","Toba",
	       "Amshir","Baramhat","Baramouda","Pakho",
	       "Paona","Epep","Mesra","Nasie"})[n];
   }

   string coptic_month_shortname_from_number(int n)
   {
      return ({0,"Tou","Bab","Hat","Kia","Tob",
	       "Ams","Bar","Bar","Pak",
	       "Pao","Epe","Mes","Nas"})[n];
   }

   int coptic_month_number_from_name(string name)
   {
      return (["tout":1,"baba":2,"hator":3,"kiahk":4,"toba":5,
	       "amshir":6,"baramhat":7,"baramouda":8,"pakho":9,
	       "paona":10,"epep":11,"mesra":12,"nasie":13,
	       "tou":1,"bab":2,"hat":3,"kia":4,"tob":5,
	       "ams":6,"bar":7,"bar":8,"pak":9,
	       "pao":10,"epe":11,"mes":12,"nas":13])
	 [flat(name)];
   }

   string coptic_year_name_from_number(int y)
   {
      return (string)y;
   }

   int x;

// islamic defaults

   array(string) islamic_months=
   ",Muharram,Safar,Rebîu'l-awwal,Rebîul-âchir,"
   "Djumâda'l-ûla,Djumâda'l-âchira,Redjeb,Shaabân,Ramadân,"
   "Schawwâl,Dhu'l-káada,Dhu'l-Hiddja"/",";
   array(string) islamic_shortmonths= // help! :)
   ",Muharram,Safar,Rebîu'l-awwal,Rebîul-âchir,"
   "Djumâda'l-ûla,Djumâda'l-âchira,Redjeb,Shaabân,Ramadân,"
   "Schawwâl,Dhu'l-káada,Dhu'l-Hiddja"/",";
   mapping islamic_backmonth=0;
   array(string) islamic_shortweekdays=
   ",aha,ith,thu,arb,kha,dsc,sab"/",";
   array(string) islamic_weekdays=
   ",ahad,ithnain,thulâthâ,arbiâ,khamîs,dschuma,sabt"/",";
   mapping islamic_backweekday=0;

   string islamic_month_name_from_number(int n)
   {
      return islamic_months[n];
   }

   string islamic_month_shortname_from_number(int n)
   {
      return islamic_shortmonths[n];
   }

   int islamic_month_number_from_name(string name)
   {
      if (!islamic_backmonth)
      {
	 islamic_backmonth=
	    mkmapping(map(islamic_months[1..],flat),
		      enumerate(12,1,1))|
	    mkmapping(map(islamic_months[1..],flat),
		      enumerate(12,1,1))|
	 (["rabi1":2,
	   "rabi2":3,
	   "djumada1":4,
	   "djumada2":5]);
      }

      return islamic_backmonth[`-(flat(name),"-","'"," ")];
   }

   string islamic_week_day_name_from_number(int n)
   {
      return "jaum el "+islamic_weekdays[n];
   }

   string islamic_week_day_shortname_from_number(int n)
   {
      return islamic_shortweekdays[n];
   }

   int islamic_week_day_number_from_name(string name)
   {
      if (!islamic_backweekday)
      {
	 islamic_backweekday=
	    mkmapping(map(map(islamic_weekdays[1..],flat),`-,"'","-"),
		      enumerate(7,1,1))|
	    mkmapping(map(map(islamic_weekdays[1..],flat),`-,"'","-"),
		      enumerate(7,1,1));
      }

      sscanf(name,"jaum el %s",name);
      return islamic_backweekday[`-(flat(name),"-","'")];
   }


   string islamic_week_name_from_number(int n)
   {
      return "w"+n;
   }

   string islamic_year_name_from_number(int y)
   {
      if (y<1) return sprintf("%d BH",1-y);
      return sprintf("%d AH",y);
   }

//badi defaults (baha'i calendar)

   string badi_month_name_from_number(int n)
   {
     // Ayyám-i-Há is not a month but the period of 4-5 days before the last
     // month. it is here at 0 to distinguish it from regular months.
     return ({ "Ayyám-i-Há", "Bahá", "Jalál", "Jamál", "'Azamat", "Núr",
               "Rahmat", "Kalimát", "Kamál", "Asmá", "'Izzat", "Mashíyyat",
               "'Ilm", "Qudrat", "Qawl", "Masá'il", "Sharaf", "Sultán", "Mulk",
               "'Alá" })[n];
   }

   string badi_month_shortname_from_number(int n)
   {
     // i have no idea how to abbreviate these, am just guessing here
     return ({ "Ah", "Bh", "Jl", "Jm", "Az", "Nr", "Rh", "Kl", "Km", "Am", "Iz",
                  "Msh", "Ilm", "Qd", "Qw", "Ms", "Shr", "Sl", "Ml", "Al"})[n];
   }

   int badi_month_number_from_name(string n)
   {
     return ([ "Bahá":1,       "Baha":1,       "Bh":1,      "Bh":1,
               "Jalál":2,      "Jalal":2,      "Jll":2,     "Jl":2,
               "Jamál":3,      "Jamal":3,      "Jml":3,     "Jm":3,
               "'Azamat":4,    "Azamat":4,     "Azmt":4,    "Az":4,
               "Núr":5,        "Nur":5,        "Nr":5,      "Nr":5,
               "Rahmat":6,     "Rahmat":6,     "Rhmt":6,    "Rh":6,
               "Kalimát":7,    "Kalimat":7,    "Klmt":7,    "Kl":7,
               "Kamál":8,      "Kamal":8,      "Kml":8,     "Km":8,
               "Asmá":9,       "Asma":9,       "Am":9,      "Am":9,
               "'Izzat":10,    "Izzat":10,     "Izzt":10,   "Iz":10,
               "Mashíyyat":11, "Mashiyyat":11, "Mshyyt":11, "Msh":11,
               "'Ilm":12,      "Ilm":12,       "Ilm":12,    "Ilm":12,
               "Qudrat":13,    "Qudrat":13,    "Qdrt":13,   "Qd":13,
               "Qawl":14,      "Qawl":14,      "Qwl":14,    "Qw":14,
               "Masá'il":15,   "Masail":15,    "Msl":15,    "Ms":15,
               "Sharaf":16,    "Sharaf":16,    "Shrf":16,   "Shr":16,
               "Sultán":17,    "Sultan":17,    "Sltn":17,   "Sl":17,
               "Mulk":18,      "Mulk":18,      "Mlk":18,    "Ml":18,
               "'Alá":19,      "Ala":19,       "Al":19,     "Al":19,
             ])[n];
   }

   string badi_month_day_name_from_number(int n)
   {
     return sprintf("%d", (n>19?n-19:n));
   }

   string badi_month_day_longname_from_number(int n)
   {
     // month day names are the same as month names
     array names= ({ "Bahá", "Jalál", "Jamál", "'Azamat", "Núr", "Rahmat",
                     "Kalimát", "Kamál", "Asmá", "'Izzat", "Mashíyyat", "'Ilm",
                     "Qudrat", "Qawl", "Masá'il", "Sharaf", "Sultán", "Mulk",
                     "'Alá", "", "", "", "", "" });
     // not sure if the number should be included here
     return sprintf("%d (%s)", (n>19?n-19:n), names[n-1]);
   }

   string badi_week_day_shortname_from_number(int n)
   {
     // i have no idea how to abbreviate these, am just guessing here
     // see badi_week_day_number_from_name for more guesses
     return ({ 0,  "Jl", "Jm", "Km", "Fd", "Id",
                   "Ij", "Iq" })[n];
   }

   int badi_week_day_number_from_name(string n)
   {
     return([ "Jalál":1,    "Jalal":1,    "Jal":1, "Jl":1, "Jll":1,
              "Jamál":2,    "Jamal":2,    "Jam":2, "Jm":2, "Jml":2,
              "Kamál":3,    "Kamal":3,    "Kam":3, "Km":3, "Kml":3,
              "Fidál":4,    "Fidal":4,    "Fid":4, "Fd":4, "Fdl":4,
              "'Idál":5,    "Idal":5,     "'Id":5, "Id":5, "'Idl":5,
              "Istijlál":6, "Istijlal":6, "Itj":6, "Ij":6, "Istjll":6,
              "Istiqlál":7, "Istiqlal":7, "Itq":7, "Iq":7, "Istqll":7,
            ])[n];
   }

   string badi_week_day_name_from_number(int n)
   {
     return({ 0,  "Jalál", "Jamál", "Kamál", "Fidál", "'Idál",
                  "Istijlál", "Istiqlál" })[n];
   }

   string badi_year_name_from_number(int y)
   {
     array vahid=({ "Alif", "Bá", "Ab", "Dál", "Báb", "Váv", "Abad", "Jád",
                    "Bahá", "Hubb", "Bahháj", "Javáb", "Ahad", "Vahháb",
                    "Vidád", "Badí", "Bahí", "Abhá", "Váhid" });
     if (y<1)
       return sprintf("%d BB",1-y);                // ? before Baha'i?
     return sprintf("%d BE (%s)", y, vahid[y%19-1]); // Baha'i Era
     // Váhid is a cycle of 19years with each year having a name.
     // there is also the period of Kull-i-Shay which is 19 cycles of Váhid
   }

   int badi_year_number_from_name(string name)
   {
      mapping vahid=([ "Alif":1,    "Alif":1,
                       "Bá":2,      "Ba":2,
                       "Ab":3,      "Ab":3,
                       "Dál":4,     "Dal":4,
                       "Báb":5,     "Bab":5,
                       "Váv":6,     "Vav":6,
                       "Abad":7,    "Abad":7,
                       "Jád":8,     "Jad":8,
                       "Bahá":9,    "Baha":9,
                       "Hubb":10,   "Hubb":10,
                       "Bahháj":11, "Bahhaj":11,
                       "Javáb":12,  "Javab":12,
                       "Ahad":13,   "Ahad":13,
                       "Vahháb":14, "Vahhab":14,
                       "Vidád":15,  "Vidad":15,
                       "Badí":16,   "Badi":16,
                       "Bahí":17,   "Bahi":17,
                       "Abhá":18,   "Abha":18,
                       "Váhid":19,  "Vahid":19,
                    ]);

      if(vahid[name])
        return vahid[name];

      int y;
      string x;
      if (sscanf(name,"%*s%d%*[ ]B%[BE]%*s",y,x)==1 || x=="")
	 return y>=0?y:y+1; // "-1" == integer year 0
      if(stringp(x))
        x-=" ";
      switch (x)
      {
	 case "E": return y;
	 case "B": return -y+1;
	 default:
	    error("Can't understand year.\n");
      }
   }
}

// ----------------------------------------------------------------

#include "language.h"

// ========================================================================



// now the real classes:

// this should probably be called UK_en or something:

class cISO
{
   inherit _ymd_base;

   constant month_names=
   ({"January","February","March","April","May","June","July","August",
     "September","October","November","December"});

   constant week_day_names=
   ({"Monday","Tuesday","Wednesday","Thursday","Friday","Saturday","Sunday"});

   protected void create()
   {
      SETUPSTUFF;
   }

   string week_name_from_number(int n)
   {
      return sprintf("w%d",n);
   }

   int week_number_from_name(string s)
   {
      int w;
      if (sscanf(s,"w%d",w)) return w;
      if (sscanf(s,"%d",w)) return w;
      return 0;
   }

   string year_name_from_number(int y)
   {
      if (y<1) return sprintf("%d BC",1-y);
      return (string)y;
   }
};
constant cENGLISH=cISO;
constant cENG=cISO;
constant cEN=cISO;

// ----------------------------------------------------------------

// find & compile language

protected mapping _cache=([]);

// The languages other than ISO are in Languages.pmod. Use -> to get
// the class from there, as [] gives a language object.
protected program|zero find_language(string lang)
{
   return ::`[]("c"+lang) ||
      predef::`->(master()->resolv("Calendar")["Languages"], "c"+lang);
}

protected Calendar.Rule.Language `[](string lang)
{
   lang=upper_case(lang);
   Calendar.Rule.Language l=_cache[lang];
   if (l) return l;
   program cl=find_language(lang);

// if unicode doesn't exist, try without
   if (!cl && sscanf(lang,"%s_UNICODE",lang))
       cl=find_language(lang);

   if (!cl) { return UNDEFINED; }

   l=_cache[lang]=cl();

   return l;
}
