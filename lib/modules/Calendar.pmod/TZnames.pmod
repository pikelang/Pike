// ----------------------------------------------------------------
// Timezone names
//
// this file is created half-manually
// ----------------------------------------------------------------

//! module Calendar
//! submodule TZnames
//!	This module contains listnings of available timezones,
//!	in some different ways

#pike __REAL_VERSION__

//! method string _zone_tab()
//! method array(array) zone_tab()
//!	This returns the raw respectively parsed zone tab file
//!	from the timezone data files.
//!
//!	The parsed format is an array of zone tab line arrays,
//!	<pre>
//!	({ string country_code,
//!	   string position,
//!	   string zone_name,
//!	   string comment })
//!	</pre>
//!
//!	To convert the position to a Geography.Position, simply
//!	feed it to the constructor.

protected string raw_zone_tab=0;
string _zone_tab()
{
   return raw_zone_tab ||
      (raw_zone_tab = ( master()->master_read_file(
         master()->combine_path_with_cwd(__FILE__,"..","tzdata/zone.tab")) - "\r"));
}

protected array(array(string)) parsed_zone_tab=0;
array(array(string)) zone_tab()
{
   return parsed_zone_tab ||
      (parsed_zone_tab=
       map(_zone_tab()/"\n",
	   lambda(string s)
	   {
	      if (s=="" || s[0]=='#')
		 return 0;
	      else
	      {
		 array v=s/"\t";
		 if (sizeof(v)==3) return v+=({""});
		 else return v;
	      }
	   })
	   -({0}));
}

//! method array(string) zonenames()
//!	This reads the zone.tab file and returns name of all
//!	standard timezones, like "Europe/Belgrade".

protected array(string) zone_names=0;
array(string) zonenames()
{
   return zone_names || (zone_names=column(zone_tab(),2));
}

//! constant mapping(string:array(string)) zones
//!	This constant is a mapping that can be
//!	used to loop over to get all the region-based
//!	timezones.
//!
//!	It looks like this:
//!	<pre>
//!	([ "America": ({ "Los_Angeles", "Chicago", <i>[...]</i> }),
//!	   "Europe":  ({ "Stockholm", <i>[...]</i> }),
//!        <i>[...]</i> }),
//!	</pre>
//!
//!	Please note that loading all the timezones can take some
//!	time, since they are generated and compiled on the fly.

mapping zones =
([
   "America":   ({"Danmarkshavn", "Scoresbysund", "Nuuk", "Thule", "New_York",
                  "Chicago", "North_Dakota/Center", "North_Dakota/New_Salem",
                  "North_Dakota/Beulah", "Denver", "Los_Angeles", "Juneau",
                  "Sitka", "Metlakatla", "Yakutat", "Anchorage", "Nome",
                  "Adak", "Phoenix", "Boise", "Indiana/Indianapolis",
                  "Indiana/Marengo", "Indiana/Vincennes", "Indiana/Tell_City",
                  "Indiana/Petersburg", "Indiana/Knox", "Indiana/Winamac",
                  "Indiana/Vevay", "Kentucky/Louisville",
                  "Kentucky/Monticello", "Detroit", "Menominee", "St_Johns",
                  "Goose_Bay", "Halifax", "Glace_Bay", "Moncton", "Toronto",
                  "Winnipeg", "Regina", "Swift_Current", "Edmonton",
                  "Vancouver", "Dawson_Creek", "Fort_Nelson", "Iqaluit",
                  "Resolute", "Rankin_Inlet", "Cambridge_Bay", "Inuvik",
                  "Whitehorse", "Dawson", "Cancun", "Merida", "Matamoros",
                  "Monterrey", "Mexico_City", "Ciudad_Juarez", "Ojinaga",
                  "Chihuahua", "Hermosillo", "Mazatlan", "Bahia_Banderas",
                  "Tijuana", "Barbados", "Belize", "Costa_Rica", "Havana",
                  "Santo_Domingo", "El_Salvador", "Guatemala",
                  "Port-au-Prince", "Tegucigalpa", "Jamaica", "Martinique",
                  "Managua", "Panama", "Puerto_Rico", "Miquelon",
                  "Grand_Turk", "Argentina/Buenos_Aires", "Argentina/Cordoba",
                  "Argentina/Salta", "Argentina/Tucuman",
                  "Argentina/La_Rioja", "Argentina/San_Juan",
                  "Argentina/Jujuy", "Argentina/Catamarca",
                  "Argentina/Mendoza", "Argentina/San_Luis",
                  "Argentina/Rio_Gallegos", "Argentina/Ushuaia", "La_Paz",
                  "Noronha", "Belem", "Santarem", "Fortaleza", "Recife",
                  "Araguaina", "Maceio", "Bahia", "Sao_Paulo", "Campo_Grande",
                  "Cuiaba", "Porto_Velho", "Boa_Vista", "Manaus", "Eirunepe",
                  "Rio_Branco", "Santiago", "Coyhaique", "Punta_Arenas",
                  "Bogota", "Guayaquil", "Cayenne", "Guyana", "Asuncion",
                  "Lima", "Paramaribo", "Montevideo", "Caracas", "Anguilla",
                  "Antigua", "Argentina/ComodRivadavia", "Aruba", "Atikokan",
                  "Blanc-Sablon", "Cayman", "Coral_Harbour", "Creston",
                  "Curacao", "Dominica", "Ensenada", "Grenada", "Guadeloupe",
                  "Montreal", "Montserrat", "Nassau", "Nipigon",
                  "Pangnirtung", "Port_of_Spain", "Rainy_River", "Rosario",
                  "St_Kitts", "St_Lucia", "St_Thomas", "St_Vincent",
                  "Thunder_Bay", "Tortola"}),
   "Pacific":   ({"Fiji", "Gambier", "Marquesas", "Tahiti", "Guam", "Tarawa",
                  "Kanton", "Kiritimati", "Kwajalein", "Kosrae", "Nauru",
                  "Noumea", "Auckland", "Chatham", "Rarotonga", "Niue",
                  "Norfolk", "Palau", "Port_Moresby", "Bougainville",
                  "Pitcairn", "Pago_Pago", "Apia", "Guadalcanal", "Fakaofo",
                  "Tongatapu", "Efate", "Honolulu", "Easter", "Galapagos",
                  "Chuuk", "Enderbury", "Funafuti", "Johnston", "Majuro",
                  "Midway", "Pohnpei", "Saipan", "Wake", "Wallis"}),
   "Antarctica":({"Casey", "Davis", "Mawson", "Troll", "Vostok", "Rothera",
                  "Macquarie", "Palmer", "DumontDUrville", "McMurdo",
                  "Syowa"}),
   "Atlantic":  ({"Cape_Verde", "Faroe", "Azores", "Madeira", "Canary",
                  "Bermuda", "Stanley", "South_Georgia", "Jan_Mayen",
                  "Reykjavik", "St_Helena"}),
   "Indian":    ({"Mauritius", "Chagos", "Maldives", "Antananarivo",
                  "Christmas", "Cocos", "Comoro", "Kerguelen", "Mahe",
                  "Mayotte", "Reunion"}),
   "Europe":    ({"London", "Dublin", "Tirane", "Andorra", "Vienna", "Minsk",
                  "Brussels", "Sofia", "Prague", "Tallinn", "Helsinki",
                  "Paris", "Berlin", "Gibraltar", "Athens", "Budapest",
                  "Rome", "Riga", "Vilnius", "Malta", "Chisinau", "Warsaw",
                  "Lisbon", "Bucharest", "Kaliningrad", "Moscow",
                  "Simferopol", "Astrakhan", "Volgograd", "Saratov", "Kirov",
                  "Samara", "Ulyanovsk", "Belgrade", "Madrid", "Zurich",
                  "Istanbul", "Kyiv", "Amsterdam", "Belfast", "Copenhagen",
                  "Guernsey", "Isle_of_Man", "Jersey", "Ljubljana",
                  "Luxembourg", "Monaco", "Oslo", "Sarajevo", "Skopje",
                  "Stockholm", "Tiraspol", "Uzhgorod", "Vaduz", "Zagreb",
                  "Zaporozhye"}),
   "Africa":    ({"Algiers", "Ndjamena", "Abidjan", "Cairo", "Bissau",
                  "Nairobi", "Monrovia", "Tripoli", "Casablanca", "El_Aaiun",
                  "Maputo", "Windhoek", "Lagos", "Sao_Tome", "Johannesburg",
                  "Khartoum", "Juba", "Tunis", "Ceuta", "Accra",
                  "Addis_Ababa", "Asmara", "Bamako", "Bangui", "Banjul",
                  "Blantyre", "Brazzaville", "Bujumbura", "Conakry", "Dakar",
                  "Dar_es_Salaam", "Djibouti", "Douala", "Freetown",
                  "Gaborone", "Harare", "Kampala", "Kigali", "Kinshasa",
                  "Libreville", "Lome", "Luanda", "Lubumbashi", "Lusaka",
                  "Malabo", "Maseru", "Mbabane", "Mogadishu", "Niamey",
                  "Nouakchott", "Ouagadougou", "Porto-Novo", "Timbuktu"}),
   "Asia":      ({"Kabul", "Yerevan", "Baku", "Dhaka", "Thimphu", "Yangon",
                  "Shanghai", "Urumqi", "Hong_Kong", "Taipei", "Macau",
                  "Nicosia", "Famagusta", "Tbilisi", "Dili", "Kolkata",
                  "Jakarta", "Pontianak", "Makassar", "Jayapura", "Tehran",
                  "Baghdad", "Jerusalem", "Tokyo", "Amman", "Almaty",
                  "Qyzylorda", "Qostanay", "Aqtobe", "Aqtau", "Atyrau",
                  "Oral", "Bishkek", "Seoul", "Pyongyang", "Beirut",
                  "Kuching", "Hovd", "Ulaanbaatar", "Kathmandu", "Karachi",
                  "Gaza", "Hebron", "Manila", "Qatar", "Riyadh", "Singapore",
                  "Colombo", "Damascus", "Dushanbe", "Bangkok", "Ashgabat",
                  "Dubai", "Samarkand", "Tashkent", "Ho_Chi_Minh",
                  "Yekaterinburg", "Omsk", "Barnaul", "Novosibirsk", "Tomsk",
                  "Novokuznetsk", "Krasnoyarsk", "Irkutsk", "Chita",
                  "Yakutsk", "Vladivostok", "Khandyga", "Sakhalin", "Magadan",
                  "Srednekolymsk", "Ust-Nera", "Kamchatka", "Anadyr", "Aden",
                  "Bahrain", "Brunei", "Chongqing", "Hanoi", "Harbin",
                  "Kashgar", "Kuala_Lumpur", "Kuwait", "Muscat", "Phnom_Penh",
                  "Tel_Aviv", "Vientiane"}),
   "Australia": ({"Darwin", "Perth", "Eucla", "Brisbane", "Lindeman",
                  "Adelaide", "Hobart", "Melbourne", "Sydney", "Broken_Hill",
                  "Lord_Howe", "Currie"}),
]);

// this is used to dwim timezone

//! constant mapping(string:array(string)) abbr2zones
//!	This mapping is used to look up abbreviation
//!	to the possible regional zones.
//!
//!	It looks like this:
//!	<pre>
//!	([ "CET": ({ "Europe/Stockholm", <i>[...]</i> }),
//!	   "CST": ({ "America/Chicago", "Australia/Adelaide", <i>[...]</i> }),
//!        <i>[...]</i> }),
//!	</pre>
//!
//!	Note this: Just because it's noted "CST" doesn't mean it's a
//!	unique timezone. There is about 7 *different* timezones that
//!	uses "CST" as abbreviation; not at the same time,
//!	though, so the DWIM routines checks this before
//!	it's satisfied. Same with some other timezones.
//!
//!     For most timezones, there is a number of region timezones that for the
//!     given time are equal. This is because region timezones include rules
//!     about local summer time shifts and possible historic shifts.
//!
//!	The <ref>YMD.parse</ref> functions can handle timezone abbreviations
//!	by guessing.

mapping abbr2zones =
([
   "+00": ({"Africa/Casablanca", "Africa/El_Aaiun", "Antarctica/Troll",
       "Atlantic/Azores", "America/Scoresbysund", "Atlantic/Reykjavik",
       "Atlantic/Madeira"}),
   "+0020": ({"Africa/Accra", "Europe/Amsterdam"}),
   "+0030": ({"Africa/Accra", "Africa/Lagos"}),
   "+01": ({"Etc/GMT-1", "Africa/Casablanca", "Africa/El_Aaiun",
       "Atlantic/Azores", "Atlantic/Madeira"}),
   "+0120": ({"Europe/Amsterdam"}),
   "+0130": ({"Africa/Windhoek"}),
   "+02": ({"Antarctica/Troll", "Etc/GMT-2", "Africa/Casablanca",
       "Africa/El_Aaiun", "Europe/Ulyanovsk", "Europe/Samara"}),
   "+0220": ({"Europe/Zaporozhye"}),
   "+0230": ({"Africa/Mogadishu", "Africa/Kampala", "Africa/Nairobi"}),
   "+0245": ({"Africa/Dar_es_Salaam", "Africa/Kampala", "Africa/Nairobi"}),
   "+03": ({"Antarctica/Syowa", "Asia/Aden", "Asia/Amman", "Asia/Baghdad",
       "Asia/Bahrain", "Asia/Damascus", "Asia/Kuwait", "Asia/Qatar",
       "Asia/Riyadh", "Etc/GMT-3", "Europe/Istanbul", "Europe/Minsk",
       "Asia/Famagusta", "Europe/Saratov", "Europe/Astrakhan",
       "Europe/Ulyanovsk", "Europe/Kaliningrad", "Europe/Samara",
       "Asia/Tbilisi", "Asia/Yerevan", "Asia/Baku", "Asia/Atyrau",
       "Asia/Oral", "Europe/Kirov", "Europe/Volgograd"}),
   "+0330": ({"Asia/Tehran", "Asia/Bahrain"}),
   "+04": ({"Asia/Baghdad", "Asia/Baku", "Asia/Dubai", "Asia/Muscat",
       "Asia/Tbilisi", "Asia/Yerevan", "Etc/GMT-4", "Europe/Astrakhan",
       "Europe/Samara", "Europe/Saratov", "Europe/Ulyanovsk", "Indian/Mahe",
       "Indian/Mauritius", "Indian/Reunion", "Europe/Volgograd",
       "Asia/Aqtau", "Asia/Atyrau", "Asia/Oral", "Europe/Kirov",
       "Asia/Aqtobe", "Asia/Ashgabat", "Asia/Qostanay", "Asia/Yekaterinburg",
       "Asia/Qyzylorda", "Europe/Istanbul", "Asia/Tehran", "Asia/Bahrain",
       "Asia/Qatar", "Asia/Kabul", "Asia/Samarkand"}),
   "+0430": ({"Asia/Kabul", "Asia/Tehran"}),
   "+05": ({"Antarctica/Mawson", "Antarctica/Vostok", "Asia/Almaty",
       "Asia/Aqtau", "Asia/Aqtobe", "Asia/Ashgabat", "Asia/Atyrau",
       "Asia/Baku", "Asia/Dushanbe", "Asia/Oral", "Asia/Qostanay",
       "Asia/Qyzylorda", "Asia/Samarkand", "Asia/Tashkent",
       "Asia/Yekaterinburg", "Asia/Yerevan", "Etc/GMT-5", "Indian/Kerguelen",
       "Indian/Maldives", "Indian/Mauritius", "Antarctica/Davis",
       "Europe/Astrakhan", "Europe/Samara", "Europe/Saratov",
       "Europe/Ulyanovsk", "Asia/Bishkek", "Asia/Tbilisi", "Indian/Chagos",
       "Asia/Omsk", "Europe/Kirov", "Europe/Volgograd", "Asia/Kashgar",
       "Asia/Tehran", "Asia/Karachi", "Europe/Moscow"}),
   "+0530": ({"Asia/Colombo", "Asia/Thimphu", "Asia/Kathmandu",
       "Asia/Karachi", "Asia/Dhaka", "Asia/Kashgar"}),
   "+0545": ({"Asia/Kathmandu"}),
   "+06": ({"Asia/Bishkek", "Asia/Dhaka", "Asia/Omsk", "Asia/Thimphu",
       "Asia/Urumqi", "Etc/GMT-6", "Indian/Chagos", "Asia/Almaty",
       "Asia/Qostanay", "Asia/Qyzylorda", "Asia/Novosibirsk", "Asia/Tomsk",
       "Asia/Barnaul", "Asia/Yekaterinburg", "Asia/Novokuznetsk",
       "Europe/Samara", "Antarctica/Mawson", "Asia/Colombo", "Asia/Aqtobe",
       "Asia/Atyrau", "Asia/Aqtau", "Asia/Oral", "Asia/Krasnoyarsk",
       "Asia/Samarkand", "Asia/Tashkent", "Asia/Dushanbe", "Asia/Ashgabat",
       "Europe/Astrakhan", "Europe/Kirov", "Europe/Ulyanovsk",
       "Europe/Saratov", "Europe/Volgograd", "Asia/Hovd"}),
   "+0630": ({"Asia/Yangon", "Indian/Cocos", "Asia/Colombo", "Asia/Dhaka",
       "Asia/Karachi", "Asia/Kolkata"}),
   "+07": ({"Antarctica/Davis", "Asia/Bangkok", "Asia/Barnaul", "Asia/Dhaka",
       "Asia/Hanoi", "Asia/Ho_Chi_Minh", "Asia/Hovd", "Asia/Krasnoyarsk",
       "Asia/Novokuznetsk", "Asia/Novosibirsk", "Asia/Phnom_Penh",
       "Asia/Tomsk", "Asia/Vientiane", "Etc/GMT-7", "Indian/Christmas",
       "Antarctica/Vostok", "Asia/Omsk", "Asia/Yekaterinburg", "Asia/Almaty",
       "Asia/Qyzylorda", "Asia/Irkutsk", "Asia/Bishkek", "Asia/Dushanbe",
       "Asia/Tashkent", "Asia/Chongqing", "Asia/Ulaanbaatar",
       "Asia/Kuala_Lumpur", "Asia/Singapore"}),
   "+0720": ({"Asia/Kuala_Lumpur", "Asia/Singapore", "Asia/Jakarta"}),
   "+0730": ({"Asia/Kuala_Lumpur", "Asia/Singapore", "Asia/Jakarta",
       "Asia/Pontianak", "Asia/Brunei", "Asia/Kuching"}),
   "+08": ({"Antarctica/Casey", "Asia/Brunei", "Asia/Hovd", "Asia/Irkutsk",
       "Asia/Kuala_Lumpur", "Asia/Kuching", "Asia/Singapore",
       "Asia/Ulaanbaatar", "Etc/GMT-8", "Asia/Chita", "Asia/Krasnoyarsk",
       "Asia/Barnaul", "Asia/Novokuznetsk", "Asia/Novosibirsk", "Asia/Omsk",
       "Asia/Tomsk", "Asia/Dili", "Asia/Khandyga", "Asia/Yakutsk",
       "Asia/Ho_Chi_Minh", "Asia/Vientiane", "Asia/Hanoi", "Asia/Jakarta",
       "Asia/Pontianak", "Asia/Phnom_Penh", "Asia/Makassar", "Asia/Ust-Nera"}),
   "+0820": ({"Asia/Kuching"}),
   "+0830": ({"Asia/Harbin"}),
   "+0845": ({"Australia/Eucla"}),
   "+09": ({"Asia/Chita", "Asia/Dili", "Asia/Khandyga", "Asia/Ulaanbaatar",
       "Asia/Yakutsk", "Etc/GMT-9", "Pacific/Palau", "Asia/Irkutsk",
       "Asia/Krasnoyarsk", "Asia/Novokuznetsk", "Asia/Tomsk", "Asia/Barnaul",
       "Asia/Novosibirsk", "Asia/Vladivostok", "Asia/Ust-Nera",
       "Asia/Harbin", "Asia/Macau", "Asia/Jakarta", "Asia/Makassar",
       "Asia/Pontianak", "Asia/Kuala_Lumpur", "Asia/Kuching",
       "Asia/Singapore", "Pacific/Nauru", "Asia/Hanoi", "Asia/Ho_Chi_Minh",
       "Asia/Phnom_Penh", "Asia/Vientiane", "Asia/Sakhalin",
       "Pacific/Bougainville", "Pacific/Chuuk", "Pacific/Kosrae",
       "Pacific/Pohnpei", "Asia/Yangon", "Asia/Jayapura", "Pacific/Guam",
       "Pacific/Saipan", "Pacific/Kwajalein", "Pacific/Majuro"}),
   "+0930": ({"Asia/Jayapura"}),
   "+0945": ({"Australia/Eucla"}),
   "+10": ({"Antarctica/DumontDUrville", "Asia/Ust-Nera", "Asia/Vladivostok",
       "Etc/GMT-10", "Pacific/Chuuk", "Pacific/Port_Moresby", "Asia/Magadan",
       "Asia/Sakhalin", "Pacific/Bougainville", "Asia/Chita",
       "Asia/Khandyga", "Asia/Yakutsk", "Asia/Irkutsk", "Asia/Srednekolymsk",
       "Asia/Macau", "Pacific/Kosrae", "Pacific/Kwajalein", "Pacific/Majuro",
       "Pacific/Pohnpei"}),
   "+1030": ({"Australia/Lord_Howe"}),
   "+11": ({"Asia/Magadan", "Asia/Sakhalin", "Asia/Srednekolymsk",
       "Australia/Lord_Howe", "Etc/GMT-11", "Pacific/Bougainville",
       "Pacific/Efate", "Pacific/Guadalcanal", "Pacific/Kosrae",
       "Pacific/Norfolk", "Pacific/Noumea", "Pacific/Pohnpei",
       "Antarctica/Casey", "Asia/Ust-Nera", "Asia/Vladivostok",
       "Asia/Khandyga", "Asia/Chita", "Asia/Yakutsk", "Asia/Anadyr",
       "Asia/Kamchatka", "Pacific/Kwajalein", "Pacific/Majuro"}),
   "+1112": ({"Pacific/Norfolk"}),
   "+1130": ({"Australia/Lord_Howe", "Pacific/Norfolk", "Pacific/Nauru"}),
   "+12": ({"Asia/Anadyr", "Asia/Kamchatka", "Etc/GMT-12", "Pacific/Efate",
       "Pacific/Fiji", "Pacific/Funafuti", "Pacific/Kwajalein",
       "Pacific/Majuro", "Pacific/Nauru", "Pacific/Norfolk",
       "Pacific/Noumea", "Pacific/Tarawa", "Pacific/Wake", "Pacific/Wallis",
       "Asia/Magadan", "Asia/Srednekolymsk", "Asia/Ust-Nera",
       "Asia/Khandyga", "Asia/Sakhalin", "Asia/Vladivostok",
       "Pacific/Kosrae"}),
   "+1215": ({"Pacific/Chatham"}),
   "+1220": ({"Pacific/Tongatapu"}),
   "+1230": ({"Pacific/Norfolk"}),
   "+1245": ({"Pacific/Chatham"}),
   "+13": ({"Etc/GMT-13", "Pacific/Apia", "Pacific/Fakaofo", "Pacific/Fiji",
       "Pacific/Kanton", "Pacific/Tongatapu", "Asia/Anadyr",
       "Asia/Kamchatka", "Asia/Magadan", "Asia/Srednekolymsk",
       "Asia/Ust-Nera", "Asia/Sakhalin"}),
   "+1345": ({"Pacific/Chatham"}),
   "+14": ({"Etc/GMT-14", "Pacific/Apia", "Pacific/Kiritimati",
       "Pacific/Tongatapu", "Asia/Anadyr", "Asia/Kamchatka"}),
   "+15": ({"Asia/Anadyr"}),
   "-00": ({"Factory", "Pacific/Enderbury", "Antarctica/Troll",
       "Antarctica/Vostok", "Antarctica/Rothera", "Antarctica/Davis",
       "Antarctica/Casey", "Antarctica/Palmer", "Antarctica/Syowa",
       "America/Rankin_Inlet", "Antarctica/DumontDUrville",
       "Antarctica/McMurdo", "Antarctica/Mawson", "America/Inuvik",
       "Indian/Kerguelen", "Antarctica/Macquarie", "America/Resolute",
       "America/Iqaluit", "Pacific/Kanton", "America/Pangnirtung",
       "America/Cambridge_Bay"}),
   "-0040": ({"Africa/Freetown"}),
   "-01": ({"America/Nuuk", "America/Scoresbysund", "Atlantic/Azores",
       "Atlantic/Cape_Verde", "Atlantic/Jan_Mayen", "Etc/GMT+1",
       "Africa/Casablanca", "Africa/El_Aaiun", "America/Noronha",
       "Africa/Bissau", "Atlantic/Reykjavik", "Atlantic/Madeira",
       "Africa/Nouakchott", "Africa/Bamako", "Africa/Conakry",
       "Atlantic/Canary", "Africa/Banjul", "Africa/Freetown", "Africa/Dakar",
       "Africa/Niamey"}),
   "-0130": ({"America/Montevideo"}),
   "-02": ({"America/Argentina/Buenos_Aires", "America/Argentina/Cordoba",
       "America/Argentina/Tucuman", "America/Miquelon", "America/Montevideo",
       "America/Noronha", "America/Nuuk", "America/Sao_Paulo",
       "America/Scoresbysund", "Atlantic/South_Georgia", "Etc/GMT+2",
       "America/Araguaina", "America/Bahia", "America/Argentina/Catamarca",
       "America/Argentina/Jujuy", "America/Argentina/La_Rioja",
       "America/Argentina/Mendoza", "America/Argentina/Rio_Gallegos",
       "America/Argentina/Salta", "America/Argentina/San_Juan",
       "America/Argentina/Ushuaia", "America/Argentina/San_Luis",
       "America/Fortaleza", "America/Maceio", "America/Recife",
       "America/Argentina/ComodRivadavia", "America/Danmarkshavn",
       "America/Rosario", "America/Belem", "Atlantic/Stanley",
       "Antarctica/Palmer", "Atlantic/Cape_Verde", "Atlantic/Azores"}),
   "-0230": ({"America/Montevideo"}),
   "-03": ({"America/Araguaina", "America/Argentina/Buenos_Aires",
       "America/Argentina/Catamarca", "America/Argentina/ComodRivadavia",
       "America/Argentina/Cordoba", "America/Argentina/Jujuy",
       "America/Argentina/La_Rioja", "America/Argentina/Mendoza",
       "America/Argentina/Rio_Gallegos", "America/Argentina/Salta",
       "America/Argentina/San_Juan", "America/Argentina/San_Luis",
       "America/Argentina/Tucuman", "America/Argentina/Ushuaia",
       "America/Asuncion", "America/Bahia", "America/Belem",
       "America/Campo_Grande", "America/Cayenne", "America/Coyhaique",
       "America/Cuiaba", "America/Fortaleza", "America/Maceio",
       "America/Miquelon", "America/Montevideo", "America/Paramaribo",
       "America/Punta_Arenas", "America/Recife", "America/Rosario",
       "America/Santarem", "America/Santiago", "America/Sao_Paulo",
       "Antarctica/Palmer", "Antarctica/Rothera", "Atlantic/Stanley",
       "Etc/GMT+3", "America/Nuuk", "America/Boa_Vista",
       "America/Danmarkshavn", "America/Manaus", "America/Guyana",
       "America/Porto_Velho"}),
   "-0330": ({"America/Paramaribo", "America/Barbados", "America/Montevideo"}),
   "-0345": ({"America/Guyana"}),
   "-04": ({"America/Boa_Vista", "America/Bogota", "America/Campo_Grande",
       "America/Caracas", "America/Cuiaba", "America/Guayaquil",
       "America/Guyana", "America/La_Paz", "America/Lima", "America/Manaus",
       "America/Porto_Velho", "America/Santiago", "Etc/GMT+4",
       "America/Coyhaique", "America/Asuncion", "America/Punta_Arenas",
       "Antarctica/Palmer", "America/Eirunepe", "America/Rio_Branco",
       "Atlantic/Stanley", "America/Argentina/San_Luis", "America/Santarem",
       "America/Argentina/Mendoza", "America/Argentina/San_Juan",
       "America/Argentina/Catamarca", "America/Argentina/ComodRivadavia",
       "America/Argentina/La_Rioja", "America/Argentina/Rio_Gallegos",
       "America/Argentina/Ushuaia", "America/Argentina/Tucuman",
       "America/Argentina/Buenos_Aires", "America/Argentina/Cordoba",
       "America/Argentina/Jujuy", "America/Argentina/Salta",
       "America/Rosario", "America/Cayenne", "America/Montevideo"}),
   "-0430": ({"America/Caracas", "America/Santo_Domingo", "America/Aruba",
       "America/Curacao"}),
   "-05": ({"America/Bogota", "America/Eirunepe", "America/Guayaquil",
       "America/Lima", "America/Rio_Branco", "Etc/GMT+5", "Pacific/Easter",
       "Pacific/Galapagos", "America/Coyhaique", "America/Punta_Arenas",
       "America/Santiago"}),
   "-0530": ({"America/Belize"}),
   "-06": ({"Etc/GMT+6", "Pacific/Easter", "Pacific/Galapagos"}),
   "-07": ({"Etc/GMT+7", "Pacific/Easter"}),
   "-08": ({"Etc/GMT+8", "Pacific/Pitcairn"}),
   "-0830": ({"Pacific/Pitcairn"}),
   "-09": ({"Etc/GMT+9", "Pacific/Gambier"}),
   "-0930": ({"Pacific/Marquesas", "Pacific/Rarotonga"}),
   "-10": ({"Etc/GMT+10", "Pacific/Rarotonga", "Pacific/Tahiti",
       "Pacific/Apia", "Pacific/Kiritimati", "Pacific/Midway"}),
   "-1030": ({"Pacific/Rarotonga"}),
   "-1040": ({"Pacific/Kiritimati"}),
   "-11": ({"Etc/GMT+11", "Pacific/Niue", "Pacific/Fakaofo", "Pacific/Apia",
       "Pacific/Kanton", "Pacific/Midway"}),
   "-1120": ({"Pacific/Niue"}),
   "-1130": ({"Pacific/Apia"}),
   "-12": ({"Etc/GMT+12", "Pacific/Kwajalein", "Pacific/Kanton",
       "Pacific/Enderbury"}),
   "ACDT": ({"Australia/Adelaide", "Australia/Broken_Hill",
       "Australia/Darwin"}),
   "ACST": ({"Australia/Adelaide", "Australia/Broken_Hill",
       "Australia/Darwin"}),
   "ADDT": ({"America/Goose_Bay"}),
   "ADMT": ({"Africa/Addis_Ababa", "Africa/Asmara"}),
   "ADT": ({"America/Barbados", "America/Glace_Bay", "America/Goose_Bay",
       "America/Halifax", "America/Moncton", "America/Thule",
       "Atlantic/Bermuda", "America/Martinique", "America/Blanc-Sablon",
       "America/Anchorage", "America/Puerto_Rico"}),
   "AEDT": ({"Antarctica/Macquarie", "Australia/Brisbane",
       "Australia/Currie", "Australia/Hobart", "Australia/Lindeman",
       "Australia/Melbourne", "Australia/Sydney"}),
   "AEST": ({"Antarctica/Macquarie", "Australia/Brisbane",
       "Australia/Currie", "Australia/Hobart", "Australia/Lindeman",
       "Australia/Melbourne", "Australia/Sydney", "Australia/Lord_Howe",
       "Australia/Broken_Hill"}),
   "AHDT": ({"America/Adak", "America/Anchorage"}),
   "AHPT": ({"America/Adak", "America/Anchorage"}),
   "AHST": ({"America/Adak", "America/Anchorage"}),
   "AHWT": ({"America/Adak", "America/Anchorage"}),
   "AKDT": ({"America/Anchorage", "America/Juneau", "America/Metlakatla",
       "America/Nome", "America/Sitka", "America/Yakutat"}),
   "AKPT": ({"America/Anchorage", "America/Juneau", "America/Metlakatla",
       "America/Nome", "America/Sitka", "America/Yakutat"}),
   "AKST": ({"America/Anchorage", "America/Juneau", "America/Metlakatla",
       "America/Nome", "America/Sitka", "America/Yakutat"}),
   "AKWT": ({"America/Anchorage", "America/Juneau", "America/Metlakatla",
       "America/Nome", "America/Sitka", "America/Yakutat"}),
   "AMT": ({"Europe/Amsterdam", "America/Asuncion", "Europe/Athens",
       "Africa/Asmara"}),
   "APT": ({"America/Glace_Bay", "America/Goose_Bay", "America/Halifax",
       "America/Moncton", "Atlantic/Bermuda", "America/Blanc-Sablon",
       "America/Anchorage", "America/Puerto_Rico"}),
   "AST": ({"America/Anguilla", "America/Antigua", "America/Aruba",
       "America/Barbados", "America/Blanc-Sablon", "America/Curacao",
       "America/Dominica", "America/Glace_Bay", "America/Goose_Bay",
       "America/Grenada", "America/Guadeloupe", "America/Halifax",
       "America/Martinique", "America/Moncton", "America/Montserrat",
       "America/Port_of_Spain", "America/Puerto_Rico",
       "America/Santo_Domingo", "America/St_Kitts", "America/St_Lucia",
       "America/St_Thomas", "America/St_Vincent", "America/Thule",
       "America/Tortola", "Atlantic/Bermuda", "America/Grand_Turk",
       "America/Miquelon", "America/Anchorage"}),
   "AT": ({"America/Barbados", "Atlantic/Bermuda"}),
   "AWDT": ({"Australia/Perth"}),
   "AWST": ({"Australia/Perth"}),
   "AWT": ({"America/Glace_Bay", "America/Goose_Bay", "America/Halifax",
       "America/Moncton", "Atlantic/Bermuda", "America/Blanc-Sablon",
       "America/Anchorage", "America/Puerto_Rico"}),
   "BDST": ({"Europe/Belfast", "Europe/Guernsey", "Europe/Isle_of_Man",
       "Europe/Jersey", "Europe/London", "Europe/Gibraltar", "Europe/Dublin"}),
   "BDT": ({"America/Adak", "America/Nome"}),
   "BMT": ({"Africa/Banjul", "Europe/Bucharest", "Europe/Chisinau",
       "Europe/Tiraspol", "Atlantic/Bermuda", "Asia/Jakarta", "Asia/Bangkok",
       "Asia/Baghdad", "America/Bogota", "Europe/Zurich", "Europe/Brussels"}),
   "BPT": ({"America/Adak", "America/Nome"}),
   "BST": ({"Europe/Belfast", "Europe/Guernsey", "Europe/Isle_of_Man",
       "Europe/Jersey", "Europe/London", "America/Adak", "America/Nome",
       "Europe/Gibraltar", "America/La_Paz", "Atlantic/Bermuda",
       "Europe/Dublin"}),
   "BWT": ({"America/Adak", "America/Nome"}),
   "CAST": ({"Africa/Juba", "Africa/Khartoum", "Africa/Gaborone"}),
   "CAT": ({"Africa/Blantyre", "Africa/Bujumbura", "Africa/Gaborone",
       "Africa/Harare", "Africa/Juba", "Africa/Khartoum", "Africa/Kigali",
       "Africa/Lubumbashi", "Africa/Lusaka", "Africa/Maputo",
       "Africa/Windhoek"}),
   "CDT": ({"America/Bahia_Banderas", "America/Belize", "America/Chicago",
       "America/Costa_Rica", "America/El_Salvador", "America/Guatemala",
       "America/Havana", "America/Indiana/Knox", "America/Indiana/Tell_City",
       "America/Managua", "America/Matamoros", "America/Menominee",
       "America/Merida", "America/Mexico_City", "America/Monterrey",
       "America/North_Dakota/Beulah", "America/North_Dakota/Center",
       "America/North_Dakota/New_Salem", "America/Ojinaga",
       "America/Rainy_River", "America/Rankin_Inlet", "America/Resolute",
       "America/Tegucigalpa", "Asia/Chongqing", "Asia/Harbin",
       "Asia/Kashgar", "Asia/Macau", "Asia/Shanghai", "Asia/Taipei",
       "CST6CDT", "America/Winnipeg", "America/Cancun",
       "America/Indiana/Petersburg", "America/Indiana/Vincennes",
       "America/Indiana/Winamac", "America/Cambridge_Bay", "America/Iqaluit",
       "America/Kentucky/Monticello", "America/Pangnirtung",
       "America/Chihuahua", "America/Ciudad_Juarez",
       "America/Indiana/Marengo", "America/Kentucky/Louisville",
       "America/Indiana/Indianapolis", "America/Indiana/Vevay",
       "America/Atikokan"}),
   "CEMT": ({"Europe/Berlin", "Europe/Madrid", "Europe/Monaco",
       "Europe/Paris"}),
   "CEST": ({"Africa/Ceuta", "Africa/Tunis", "CET", "Europe/Amsterdam",
       "Europe/Andorra", "Europe/Belgrade", "Europe/Berlin",
       "Europe/Brussels", "Europe/Budapest", "Europe/Copenhagen",
       "Europe/Gibraltar", "Europe/Ljubljana", "Europe/Luxembourg",
       "Europe/Madrid", "Europe/Malta", "Europe/Monaco", "Europe/Oslo",
       "Europe/Paris", "Europe/Prague", "Europe/Rome", "Europe/Sarajevo",
       "Europe/Skopje", "Europe/Stockholm", "Europe/Tirane", "Europe/Vaduz",
       "Europe/Vienna", "Europe/Warsaw", "Europe/Zagreb", "Europe/Zurich",
       "Africa/Tripoli", "Europe/Vilnius", "Europe/Lisbon", "Africa/Algiers",
       "Europe/Guernsey", "Europe/Jersey", "Europe/Kaliningrad",
       "Europe/Sofia", "Europe/Uzhgorod", "Europe/Riga", "Europe/Tallinn",
       "Europe/Chisinau", "Europe/Tiraspol", "Europe/Minsk",
       "Europe/Simferopol", "Europe/Athens", "Europe/Kyiv",
       "Europe/Zaporozhye"}),
   "CET": ({"Africa/Algiers", "Africa/Ceuta", "Africa/Tunis", "CET",
       "Europe/Amsterdam", "Europe/Andorra", "Europe/Belgrade",
       "Europe/Berlin", "Europe/Brussels", "Europe/Budapest",
       "Europe/Copenhagen", "Europe/Gibraltar", "Europe/Ljubljana",
       "Europe/Luxembourg", "Europe/Madrid", "Europe/Malta", "Europe/Monaco",
       "Europe/Oslo", "Europe/Paris", "Europe/Prague", "Europe/Rome",
       "Europe/Sarajevo", "Europe/Skopje", "Europe/Stockholm",
       "Europe/Tirane", "Europe/Vaduz", "Europe/Vienna", "Europe/Warsaw",
       "Europe/Zagreb", "Europe/Zurich", "Africa/Tripoli", "Europe/Vilnius",
       "Europe/Lisbon", "Europe/Uzhgorod", "Europe/Guernsey",
       "Europe/Jersey", "Europe/Kaliningrad", "Europe/Sofia", "Europe/Riga",
       "Europe/Tallinn", "Europe/Chisinau", "Europe/Tiraspol",
       "Europe/Minsk", "Europe/Simferopol", "Europe/Athens", "Europe/Kyiv",
       "Europe/Zaporozhye"}),
   "CMT": ({"America/La_Paz", "America/Argentina/Buenos_Aires",
       "America/Argentina/Catamarca", "America/Argentina/ComodRivadavia",
       "America/Argentina/Cordoba", "America/Argentina/Jujuy",
       "America/Argentina/La_Rioja", "America/Argentina/Mendoza",
       "America/Argentina/Rio_Gallegos", "America/Argentina/Salta",
       "America/Argentina/San_Juan", "America/Argentina/San_Luis",
       "America/Argentina/Tucuman", "America/Argentina/Ushuaia",
       "America/Rosario", "Europe/Chisinau", "Europe/Tiraspol",
       "America/Caracas", "America/St_Lucia", "America/Panama",
       "Europe/Copenhagen"}),
   "CPT": ({"America/Belize", "America/Chicago", "America/Indiana/Knox",
       "America/Indiana/Tell_City", "America/Matamoros", "America/Menominee",
       "America/North_Dakota/Beulah", "America/North_Dakota/Center",
       "America/North_Dakota/New_Salem", "America/Ojinaga",
       "America/Rainy_River", "America/Rankin_Inlet", "America/Resolute",
       "America/Winnipeg", "America/Indiana/Petersburg",
       "America/Indiana/Vincennes", "America/Indiana/Winamac",
       "America/Cambridge_Bay", "America/Iqaluit",
       "America/Kentucky/Monticello", "America/Pangnirtung",
       "America/Monterrey", "America/Indiana/Vevay",
       "America/Indiana/Marengo", "America/Indiana/Indianapolis",
       "America/Kentucky/Louisville", "America/Atikokan"}),
   "CST": ({"America/Bahia_Banderas", "America/Belize", "America/Chicago",
       "America/Chihuahua", "America/Costa_Rica", "America/Edmonton",
       "America/El_Salvador", "America/Guatemala", "America/Havana",
       "America/Indiana/Knox", "America/Indiana/Tell_City", "America/Inuvik",
       "America/Managua", "America/Matamoros", "America/Menominee",
       "America/Merida", "America/Mexico_City", "America/Monterrey",
       "America/North_Dakota/Beulah", "America/North_Dakota/Center",
       "America/North_Dakota/New_Salem", "America/Ojinaga",
       "America/Rainy_River", "America/Rankin_Inlet", "America/Regina",
       "America/Resolute", "America/Swift_Current", "America/Tegucigalpa",
       "Asia/Chongqing", "Asia/Harbin", "Asia/Kashgar", "Asia/Macau",
       "Asia/Shanghai", "Asia/Taipei", "CST6CDT", "America/Winnipeg",
       "America/Ciudad_Juarez", "America/Cancun",
       "America/Indiana/Petersburg", "America/Indiana/Vincennes",
       "America/Indiana/Winamac", "America/Cambridge_Bay", "America/Iqaluit",
       "America/Kentucky/Monticello", "America/Pangnirtung",
       "America/Kentucky/Louisville", "America/Indiana/Marengo",
       "America/Indiana/Indianapolis", "America/Indiana/Vevay",
       "America/Atikokan", "America/Hermosillo", "America/Mazatlan",
       "America/Detroit", "America/Thunder_Bay"}),
   "CT": ({"Asia/Macau"}),
   "CWT": ({"America/Bahia_Banderas", "America/Belize", "America/Chicago",
       "America/Indiana/Knox", "America/Indiana/Tell_City",
       "America/Matamoros", "America/Menominee", "America/Merida",
       "America/Mexico_City", "America/Monterrey",
       "America/North_Dakota/Beulah", "America/North_Dakota/Center",
       "America/North_Dakota/New_Salem", "America/Ojinaga",
       "America/Rainy_River", "America/Rankin_Inlet", "America/Resolute",
       "America/Winnipeg", "America/Cancun", "America/Indiana/Petersburg",
       "America/Indiana/Vincennes", "America/Indiana/Winamac",
       "America/Cambridge_Bay", "America/Iqaluit",
       "America/Kentucky/Monticello", "America/Pangnirtung",
       "America/Chihuahua", "America/Ciudad_Juarez", "America/Indiana/Vevay",
       "America/Indiana/Marengo", "America/Indiana/Indianapolis",
       "America/Kentucky/Louisville", "America/Atikokan"}),
   "ChST": ({"Pacific/Guam", "Pacific/Saipan"}),
   "DFT": ({"Europe/Oslo", "Europe/Paris"}),
   "DMT": ({"Europe/Belfast", "Europe/Dublin"}),
   "EAST": ({"Indian/Antananarivo"}),
   "EAT": ({"Africa/Addis_Ababa", "Africa/Asmara", "Africa/Dar_es_Salaam",
       "Africa/Djibouti", "Africa/Kampala", "Africa/Mogadishu",
       "Africa/Nairobi", "Indian/Antananarivo", "Indian/Comoro",
       "Indian/Mayotte", "Africa/Juba", "Africa/Khartoum"}),
   "EDT": ({"America/Detroit", "America/Grand_Turk",
       "America/Indiana/Indianapolis", "America/Indiana/Marengo",
       "America/Indiana/Petersburg", "America/Indiana/Vevay",
       "America/Indiana/Vincennes", "America/Indiana/Winamac",
       "America/Iqaluit", "America/Kentucky/Louisville",
       "America/Kentucky/Monticello", "America/Montreal", "America/Nassau",
       "America/New_York", "America/Nipigon", "America/Pangnirtung",
       "America/Port-au-Prince", "America/Thunder_Bay", "America/Toronto",
       "EST5EDT", "America/Santo_Domingo", "America/Cancun",
       "America/Jamaica", "America/Indiana/Tell_City",
       "America/Coral_Harbour"}),
   "EEST": ({"Africa/Cairo", "Asia/Beirut", "Asia/Famagusta", "Asia/Gaza",
       "Asia/Hebron", "Asia/Nicosia", "EET", "Europe/Athens",
       "Europe/Bucharest", "Europe/Chisinau", "Europe/Helsinki",
       "Europe/Kyiv", "Europe/Riga", "Europe/Sofia", "Europe/Tallinn",
       "Europe/Uzhgorod", "Europe/Vilnius", "Europe/Zaporozhye",
       "Asia/Amman", "Asia/Damascus", "Europe/Istanbul", "Europe/Simferopol",
       "Europe/Kaliningrad", "Europe/Minsk", "Europe/Moscow",
       "Europe/Tiraspol", "Europe/Warsaw"}),
   "EET": ({"Africa/Cairo", "Africa/Tripoli", "Asia/Beirut",
       "Asia/Famagusta", "Asia/Gaza", "Asia/Hebron", "Asia/Nicosia", "EET",
       "Europe/Athens", "Europe/Bucharest", "Europe/Chisinau",
       "Europe/Helsinki", "Europe/Kaliningrad", "Europe/Kyiv", "Europe/Riga",
       "Europe/Sofia", "Europe/Tallinn", "Europe/Uzhgorod", "Europe/Vilnius",
       "Europe/Zaporozhye", "Asia/Amman", "Asia/Damascus", "Europe/Istanbul",
       "Europe/Simferopol", "Europe/Minsk", "Europe/Moscow",
       "Europe/Tiraspol", "Europe/Warsaw"}),
   "EMT": ({"Pacific/Easter"}),
   "EPT": ({"America/Detroit", "America/Grand_Turk",
       "America/Indiana/Indianapolis", "America/Indiana/Marengo",
       "America/Indiana/Petersburg", "America/Indiana/Vevay",
       "America/Indiana/Vincennes", "America/Indiana/Winamac",
       "America/Iqaluit", "America/Kentucky/Louisville",
       "America/Kentucky/Monticello", "America/Montreal", "America/Nassau",
       "America/New_York", "America/Nipigon", "America/Pangnirtung",
       "America/Thunder_Bay", "America/Toronto", "America/Santo_Domingo",
       "America/Jamaica", "America/Indiana/Tell_City",
       "America/Coral_Harbour"}),
   "EST": ({"America/Atikokan", "America/Cancun", "America/Cayman",
       "America/Coral_Harbour", "America/Detroit", "America/Grand_Turk",
       "America/Indiana/Indianapolis", "America/Indiana/Marengo",
       "America/Indiana/Petersburg", "America/Indiana/Vevay",
       "America/Indiana/Vincennes", "America/Indiana/Winamac",
       "America/Iqaluit", "America/Jamaica", "America/Kentucky/Louisville",
       "America/Kentucky/Monticello", "America/Montreal", "America/Nassau",
       "America/New_York", "America/Nipigon", "America/Panama",
       "America/Pangnirtung", "America/Port-au-Prince",
       "America/Thunder_Bay", "America/Toronto", "America/Winnipeg", "EST",
       "EST5EDT", "America/Resolute", "America/Indiana/Knox",
       "America/Indiana/Tell_City", "America/Rankin_Inlet",
       "America/Santo_Domingo", "America/Cambridge_Bay", "America/Managua",
       "America/Merida", "America/Menominee", "America/Antigua",
       "America/Chicago", "America/Moncton"}),
   "EWT": ({"America/Detroit", "America/Grand_Turk",
       "America/Indiana/Indianapolis", "America/Indiana/Marengo",
       "America/Indiana/Petersburg", "America/Indiana/Vevay",
       "America/Indiana/Vincennes", "America/Indiana/Winamac",
       "America/Iqaluit", "America/Kentucky/Louisville",
       "America/Kentucky/Monticello", "America/Montreal", "America/Nassau",
       "America/New_York", "America/Nipigon", "America/Pangnirtung",
       "America/Thunder_Bay", "America/Toronto", "America/Santo_Domingo",
       "America/Cancun", "America/Jamaica", "America/Indiana/Tell_City",
       "America/Coral_Harbour"}),
   "FFMT": ({"America/Martinique"}),
   "FMT": ({"Africa/Freetown", "Atlantic/Madeira"}),
   "GDT": ({"Pacific/Guam", "Pacific/Saipan"}),
   "GMT": ({"Africa/Abidjan", "Africa/Accra", "Africa/Bamako",
       "Africa/Banjul", "Africa/Bissau", "Africa/Conakry", "Africa/Dakar",
       "Africa/Freetown", "Africa/Lome", "Africa/Monrovia",
       "Africa/Nouakchott", "Africa/Ouagadougou", "Africa/Sao_Tome",
       "Africa/Timbuktu", "America/Danmarkshavn", "Atlantic/Reykjavik",
       "Atlantic/St_Helena", "Etc/GMT", "Europe/Belfast", "Europe/Dublin",
       "Europe/Guernsey", "Europe/Isle_of_Man", "Europe/Jersey",
       "Europe/London", "Africa/Malabo", "Africa/Niamey", "Europe/Gibraltar",
       "Europe/Prague", "Africa/Porto-Novo", "Africa/Lagos"}),
   "GST": ({"Pacific/Guam", "Pacific/Saipan"}),
   "HDT": ({"America/Adak", "Pacific/Honolulu"}),
   "HKST": ({"Asia/Hong_Kong"}),
   "HKT": ({"Asia/Hong_Kong"}),
   "HKWT": ({"Asia/Hong_Kong"}),
   "HMT": ({"Asia/Dhaka", "America/Havana", "Europe/Helsinki",
       "Atlantic/Azores", "Asia/Kolkata"}),
   "HPT": ({"America/Adak", "Pacific/Honolulu"}),
   "HST": ({"America/Adak", "HST", "Pacific/Honolulu", "Pacific/Johnston"}),
   "HWT": ({"America/Adak", "Pacific/Honolulu"}),
   "IDDT": ({"Asia/Jerusalem", "Asia/Tel_Aviv", "Asia/Gaza", "Asia/Hebron"}),
   "IDT": ({"Asia/Jerusalem", "Asia/Tel_Aviv", "Asia/Gaza", "Asia/Hebron"}),
   "IMT": ({"Asia/Irkutsk", "Europe/Istanbul", "Europe/Sofia"}),
   "IST": ({"Asia/Jerusalem", "Asia/Kolkata", "Asia/Tel_Aviv",
       "Europe/Dublin", "Asia/Gaza", "Asia/Hebron", "Europe/Belfast"}),
   "JDT": ({"Asia/Tokyo"}),
   "JMT": ({"Atlantic/St_Helena", "Asia/Jerusalem", "Asia/Tel_Aviv"}),
   "JST": ({"Asia/Tokyo", "Asia/Hong_Kong", "Asia/Taipei", "Asia/Seoul",
       "Asia/Pyongyang", "Asia/Manila"}),
   "KDT": ({"Asia/Seoul"}),
   "KMT": ({"Europe/Kyiv", "Europe/Vilnius", "America/Cayman",
       "America/Grand_Turk", "America/Jamaica", "America/St_Vincent"}),
   "KST": ({"Asia/Pyongyang", "Asia/Seoul"}),
   "LMT": ({"Pacific/Niue", "Pacific/Rarotonga", "Asia/Aden", "Asia/Kuwait",
       "Asia/Thimphu", "Asia/Riyadh", "Pacific/Tongatapu", "Asia/Bahrain",
       "Africa/Kigali", "Africa/El_Aaiun", "Asia/Jayapura",
       "Pacific/Galapagos", "Africa/Juba", "Africa/Khartoum", "Asia/Amman",
       "Africa/Dar_es_Salaam", "Africa/Kampala", "Asia/Kashgar",
       "Asia/Urumqi", "Asia/Chongqing", "Asia/Harbin", "Asia/Kuching",
       "Asia/Brunei", "Asia/Yerevan", "Asia/Baku", "Asia/Aqtau", "Asia/Oral",
       "Asia/Atyrau", "Asia/Aqtobe", "Asia/Ashgabat", "Asia/Qostanay",
       "Asia/Qyzylorda", "Asia/Samarkand", "Asia/Dushanbe", "Asia/Tashkent",
       "Asia/Bishkek", "Asia/Almaty", "Asia/Magadan", "Asia/Srednekolymsk",
       "Asia/Anadyr", "Europe/Astrakhan", "Asia/Novokuznetsk",
       "Asia/Vladivostok", "Asia/Kamchatka", "Atlantic/Canary",
       "America/Ensenada", "America/Bahia_Banderas", "America/Chihuahua",
       "America/Ciudad_Juarez", "America/Hermosillo", "America/Mazatlan",
       "America/Mexico_City", "America/Ojinaga", "America/Tijuana",
       "America/Cancun", "America/Matamoros", "America/Merida",
       "America/Monterrey", "Asia/Nicosia", "Asia/Famagusta",
       "America/Tegucigalpa", "Pacific/Nauru", "America/El_Salvador",
       "Asia/Krasnoyarsk", "Europe/Volgograd", "Africa/Tripoli",
       "Asia/Damascus", "Asia/Qatar", "Asia/Dubai", "Asia/Muscat",
       "Asia/Kathmandu", "Asia/Makassar", "Asia/Tomsk", "Asia/Chita",
       "Asia/Yakutsk", "Asia/Khandyga", "Asia/Ust-Nera", "Asia/Novosibirsk",
       "Asia/Barnaul", "Asia/Omsk", "Europe/Kirov", "Europe/Samara",
       "Europe/Saratov", "Europe/Ulyanovsk", "America/Guatemala",
       "America/Thule", "America/Nuuk", "America/Scoresbysund",
       "America/Danmarkshavn", "Asia/Yekaterinburg", "Asia/Tehran",
       "Africa/Accra", "Pacific/Fiji", "America/Eirunepe",
       "America/Rio_Branco", "America/Porto_Velho", "America/Boa_Vista",
       "America/Manaus", "America/Cuiaba", "America/Santarem",
       "America/Campo_Grande", "America/Belem", "America/Araguaina",
       "America/Sao_Paulo", "America/Bahia", "America/Fortaleza",
       "America/Maceio", "America/Recife", "America/Noronha", "Africa/Lagos",
       "Europe/Tirane", "Africa/Casablanca", "Europe/Guernsey",
       "Pacific/Tahiti", "Pacific/Marquesas", "Pacific/Gambier",
       "Pacific/Guadalcanal", "America/Belize", "America/Nassau",
       "America/Anguilla", "America/St_Kitts", "America/Antigua",
       "America/Port_of_Spain", "America/Aruba", "America/Curacao",
       "Pacific/Noumea", "Pacific/Efate", "Atlantic/Cape_Verde",
       "Africa/Dakar", "Africa/Banjul", "Africa/Nouakchott", "Africa/Bissau",
       "Africa/Conakry", "Africa/Bamako", "Africa/Abidjan",
       "Africa/Timbuktu", "Africa/Ouagadougou", "Africa/Sao_Tome",
       "Europe/Lisbon", "Africa/Niamey", "Africa/Porto-Novo",
       "Africa/Malabo", "Africa/Libreville", "Africa/Douala",
       "Africa/Luanda", "Africa/Ndjamena", "Africa/Brazzaville",
       "Africa/Bangui", "Asia/Dili", "America/Barbados", "America/Guyana",
       "Africa/Blantyre", "America/St_Thomas", "America/Tortola",
       "America/Montserrat", "America/Grenada", "America/Dominica",
       "America/Cayenne", "Africa/Djibouti", "Indian/Comoro",
       "Indian/Mayotte", "Indian/Antananarivo", "America/Miquelon",
       "America/Guadeloupe", "Indian/Reunion", "Pacific/Apia",
       "Pacific/Pago_Pago", "America/Paramaribo", "Africa/Maputo",
       "America/Lima", "America/Montevideo", "Africa/Nairobi",
       "Asia/Pontianak", "Asia/Pyongyang", "Asia/Seoul", "Atlantic/Faroe",
       "Atlantic/Reykjavik", "Indian/Mahe", "Indian/Mauritius",
       "Asia/Karachi", "Indian/Chagos", "America/Edmonton", "Asia/Vientiane",
       "Asia/Phnom_Penh", "Asia/Hanoi", "Asia/Ho_Chi_Minh",
       "America/Swift_Current", "America/Regina", "Asia/Sakhalin",
       "Asia/Hovd", "Asia/Ulaanbaatar", "America/Detroit", "Asia/Hong_Kong",
       "Asia/Macau", "Europe/Luxembourg", "Africa/Maseru", "Africa/Lusaka",
       "Africa/Harare", "Africa/Mbabane", "America/Halifax",
       "America/Glace_Bay", "Pacific/Midway", "Pacific/Fakaofo",
       "Pacific/Kiritimati", "Pacific/Pitcairn", "Africa/Ceuta",
       "Europe/Madrid", "Europe/Andorra", "Asia/Kuala_Lumpur",
       "Asia/Singapore", "Asia/Shanghai", "Pacific/Palau", "Pacific/Guam",
       "Pacific/Saipan", "Pacific/Chuuk", "Pacific/Pohnpei",
       "Pacific/Kosrae", "Pacific/Wake", "Pacific/Kwajalein",
       "Pacific/Norfolk", "Pacific/Majuro", "Pacific/Tarawa",
       "Pacific/Funafuti", "Pacific/Wallis", "Africa/Cairo", "Asia/Gaza",
       "Asia/Hebron", "America/Adak", "America/Nome", "America/Anchorage",
       "America/Yakutat", "America/Sitka", "America/Juneau",
       "America/Metlakatla", "America/Dawson", "America/Whitehorse",
       "Indian/Cocos", "Asia/Manila", "America/Puerto_Rico", "Europe/Jersey",
       "Africa/Kinshasa", "Africa/Lubumbashi", "Pacific/Honolulu",
       "Asia/Taipei", "Australia/Perth", "Australia/Eucla", "Europe/Athens",
       "Australia/Currie", "Australia/Hobart", "Indian/Christmas",
       "Australia/Darwin", "Australia/Adelaide", "Australia/Broken_Hill",
       "Australia/Melbourne", "Australia/Sydney", "Australia/Lord_Howe",
       "America/Rainy_River", "America/Atikokan", "America/Thunder_Bay",
       "America/Nipigon", "America/Toronto", "Europe/Oslo",
       "Australia/Lindeman", "Australia/Brisbane", "America/Rosario",
       "America/Argentina/Rio_Gallegos", "America/Argentina/Mendoza",
       "America/Argentina/San_Juan", "America/Argentina/Ushuaia",
       "America/Argentina/ComodRivadavia", "America/Argentina/La_Rioja",
       "America/Argentina/San_Luis", "America/Argentina/Catamarca",
       "America/Argentina/Salta", "America/Argentina/Jujuy",
       "America/Argentina/Tucuman", "America/Argentina/Cordoba",
       "America/Argentina/Buenos_Aires", "Europe/Vaduz", "Europe/Malta",
       "Africa/Mogadishu", "Europe/Berlin", "Europe/Vienna",
       "Europe/Kaliningrad", "Africa/Lome", "Europe/Monaco",
       "Africa/Windhoek", "Africa/Johannesburg", "Europe/Bucharest",
       "Europe/Paris", "Africa/Algiers", "Europe/Budapest",
       "Europe/Uzhgorod", "Pacific/Easter", "America/Managua",
       "America/Costa_Rica", "America/Havana", "America/Cayman",
       "America/Guayaquil", "America/Panama", "America/Jamaica",
       "America/Port-au-Prince", "America/Coyhaique", "America/Grand_Turk",
       "America/Punta_Arenas", "America/Santiago", "America/Santo_Domingo",
       "America/La_Paz", "America/Caracas", "Atlantic/Bermuda",
       "America/St_Vincent", "America/Martinique", "America/St_Lucia",
       "Atlantic/Stanley", "America/Asuncion", "Atlantic/South_Georgia",
       "Atlantic/St_Helena", "Europe/Copenhagen", "Africa/Bujumbura",
       "Asia/Baghdad", "Asia/Kabul", "Asia/Dhaka", "Asia/Tokyo",
       "America/Winnipeg", "America/Menominee", "Pacific/Enderbury",
       "Africa/Gaborone", "America/Bogota", "America/Vancouver",
       "America/Fort_Nelson", "America/Dawson_Creek", "America/Creston",
       "America/Coral_Harbour", "America/Montreal", "America/Goose_Bay",
       "America/Blanc-Sablon", "America/St_Johns", "Atlantic/Azores",
       "Atlantic/Madeira", "Europe/Ljubljana", "Europe/Zagreb",
       "Europe/Sarajevo", "Europe/Belgrade", "Europe/Skopje",
       "America/Moncton", "America/Boise", "America/Los_Angeles",
       "America/Denver", "America/North_Dakota/Beulah",
       "America/North_Dakota/Center", "America/North_Dakota/New_Salem",
       "America/Phoenix", "America/Chicago", "America/Indiana/Indianapolis",
       "America/Indiana/Knox", "America/Indiana/Marengo",
       "America/Indiana/Petersburg", "America/Indiana/Tell_City",
       "America/Indiana/Vevay", "America/Indiana/Vincennes",
       "America/Indiana/Winamac", "America/Kentucky/Louisville",
       "America/Kentucky/Monticello", "America/New_York",
       "Europe/Isle_of_Man", "Africa/Freetown", "Africa/Monrovia",
       "Africa/Tunis", "Europe/Dublin", "Europe/Belfast", "Europe/Gibraltar",
       "Europe/Brussels", "Europe/Warsaw", "Europe/Sofia", "Europe/Riga",
       "Europe/Tallinn", "Europe/Vilnius", "Europe/Minsk", "Europe/Chisinau",
       "Europe/Istanbul", "Europe/Tiraspol", "Europe/Kyiv",
       "Europe/Simferopol", "Asia/Tel_Aviv", "Europe/Zaporozhye",
       "Asia/Jerusalem", "Asia/Beirut", "Europe/Moscow", "Asia/Tbilisi",
       "Indian/Maldives", "Asia/Colombo", "Asia/Yangon", "Asia/Bangkok",
       "Asia/Irkutsk", "Pacific/Port_Moresby", "Pacific/Bougainville",
       "Europe/Stockholm", "Europe/Helsinki", "Africa/Addis_Ababa",
       "Africa/Asmara", "Pacific/Auckland", "Pacific/Chatham",
       "Asia/Jakarta", "Europe/Rome", "Asia/Kolkata", "Europe/Zurich",
       "Europe/Prague", "Europe/London", "Europe/Amsterdam"}),
   "LST": ({"Europe/Riga"}),
   "MDST": ({"Europe/Moscow"}),
   "MDT": ({"America/Boise", "America/Cambridge_Bay",
       "America/Ciudad_Juarez", "America/Denver", "America/Mazatlan",
       "MST7MDT", "America/Edmonton", "America/Inuvik", "America/Chihuahua",
       "America/Ojinaga", "America/North_Dakota/Beulah",
       "America/Bahia_Banderas", "America/North_Dakota/New_Salem",
       "America/Hermosillo", "America/North_Dakota/Center",
       "America/Swift_Current", "America/Phoenix", "America/Regina",
       "America/Mexico_City", "America/Monterrey"}),
   "MEST": ({"MET"}),
   "MET": ({"MET"}),
   "MMT": ({"Africa/Monrovia", "Indian/Maldives", "America/Managua",
       "Asia/Makassar", "Europe/Minsk", "Europe/Moscow",
       "America/Montevideo", "Asia/Colombo", "Asia/Kolkata"}),
   "MPT": ({"America/Boise", "America/Cambridge_Bay",
       "America/Ciudad_Juarez", "America/Denver", "America/Inuvik",
       "America/Edmonton", "America/Ojinaga", "America/North_Dakota/Beulah",
       "America/North_Dakota/New_Salem", "America/North_Dakota/Center",
       "America/Phoenix", "America/Regina", "America/Swift_Current"}),
   "MSD": ({"Europe/Tiraspol", "Europe/Kirov", "Europe/Moscow",
       "Europe/Volgograd", "Europe/Simferopol", "Europe/Zaporozhye",
       "Europe/Kyiv", "Europe/Chisinau", "Europe/Minsk", "Europe/Uzhgorod",
       "Europe/Kaliningrad", "Europe/Riga", "Europe/Tallinn",
       "Europe/Vilnius"}),
   "MSK": ({"Europe/Kirov", "Europe/Moscow", "Europe/Simferopol",
       "Europe/Tiraspol", "Europe/Volgograd", "Europe/Minsk",
       "Europe/Zaporozhye", "Europe/Uzhgorod", "Europe/Kyiv",
       "Europe/Chisinau", "Europe/Kaliningrad", "Europe/Riga",
       "Europe/Tallinn", "Europe/Vilnius"}),
   "MST": ({"America/Boise", "America/Cambridge_Bay",
       "America/Ciudad_Juarez", "America/Creston", "America/Dawson",
       "America/Dawson_Creek", "America/Denver", "America/Fort_Nelson",
       "America/Hermosillo", "America/Mazatlan", "America/Phoenix",
       "America/Vancouver", "America/Whitehorse", "MST", "MST7MDT",
       "America/Inuvik", "America/Edmonton", "America/Chihuahua",
       "America/Ojinaga", "America/North_Dakota/Beulah",
       "America/Bahia_Banderas", "America/North_Dakota/New_Salem",
       "America/North_Dakota/Center", "America/Swift_Current",
       "America/Regina", "America/Ensenada", "America/Mexico_City",
       "America/Monterrey", "America/Tijuana", "Europe/Moscow"}),
   "MWT": ({"America/Boise", "America/Cambridge_Bay",
       "America/Ciudad_Juarez", "America/Denver", "America/Mazatlan",
       "America/Inuvik", "America/Edmonton", "America/Chihuahua",
       "America/Ojinaga", "America/North_Dakota/Beulah",
       "America/Bahia_Banderas", "America/North_Dakota/New_Salem",
       "America/Hermosillo", "America/North_Dakota/Center",
       "America/Phoenix", "America/Regina", "America/Swift_Current",
       "America/Mexico_City", "America/Monterrey"}),
   "NDDT": ({"America/St_Johns", "America/Goose_Bay"}),
   "NDT": ({"America/St_Johns", "America/Goose_Bay", "America/Adak",
       "America/Nome"}),
   "NFT": ({"Europe/Oslo", "Europe/Paris"}),
   "NPT": ({"America/St_Johns", "America/Adak", "America/Nome",
       "America/Goose_Bay"}),
   "NST": ({"America/St_Johns", "America/Adak", "America/Nome",
       "America/Goose_Bay", "Europe/Amsterdam"}),
   "NWT": ({"America/St_Johns", "America/Adak", "America/Nome",
       "America/Goose_Bay"}),
   "NZDT": ({"Antarctica/McMurdo", "Pacific/Auckland"}),
   "NZMT": ({"Antarctica/McMurdo", "Pacific/Auckland"}),
   "NZST": ({"Antarctica/McMurdo", "Pacific/Auckland"}),
   "PDT": ({"America/Ensenada", "America/Los_Angeles", "America/Tijuana",
       "Asia/Manila", "PST8PDT", "America/Vancouver", "America/Dawson",
       "America/Whitehorse", "America/Fort_Nelson", "America/Juneau",
       "America/Metlakatla", "America/Sitka", "America/Inuvik",
       "America/Dawson_Creek", "America/Boise"}),
   "PKST": ({"Asia/Karachi"}),
   "PKT": ({"Asia/Karachi"}),
   "PLMT": ({"Asia/Hanoi", "Asia/Ho_Chi_Minh", "Asia/Phnom_Penh",
       "Asia/Vientiane"}),
   "PMMT": ({"Pacific/Bougainville", "Pacific/Port_Moresby"}),
   "PMT": ({"America/Paramaribo", "Asia/Pontianak", "Asia/Yekaterinburg",
       "Europe/Monaco", "Africa/Algiers", "Africa/Tunis", "Europe/Paris",
       "Europe/Prague"}),
   "PPMT": ({"America/Port-au-Prince"}),
   "PPT": ({"America/Los_Angeles", "America/Tijuana", "America/Vancouver",
       "America/Dawson", "America/Whitehorse", "America/Fort_Nelson",
       "America/Juneau", "America/Metlakatla", "America/Sitka",
       "America/Inuvik", "America/Dawson_Creek", "America/Boise"}),
   "PST": ({"America/Ensenada", "America/Los_Angeles", "America/Tijuana",
       "Asia/Manila", "PST8PDT", "America/Vancouver", "America/Dawson",
       "America/Whitehorse", "America/Metlakatla", "America/Fort_Nelson",
       "America/Juneau", "America/Sitka", "America/Inuvik",
       "America/Dawson_Creek", "America/Boise", "America/Creston"}),
   "PWT": ({"America/Ensenada", "America/Los_Angeles", "America/Tijuana",
       "America/Vancouver", "America/Dawson", "America/Whitehorse",
       "America/Fort_Nelson", "America/Juneau", "America/Metlakatla",
       "America/Sitka", "America/Inuvik", "America/Dawson_Creek",
       "America/Boise"}),
   "QMT": ({"America/Guayaquil"}),
   "RMT": ({"Europe/Riga", "Asia/Yangon", "Europe/Rome"}),
   "SAST": ({"Africa/Johannesburg", "Africa/Maseru", "Africa/Mbabane",
       "Africa/Windhoek", "Africa/Gaborone"}),
   "SDMT": ({"America/Santo_Domingo"}),
   "SET": ({"Europe/Stockholm"}),
   "SJMT": ({"America/Costa_Rica"}),
   "SMT": ({"America/Coyhaique", "America/Punta_Arenas", "America/Santiago",
       "Europe/Simferopol", "Atlantic/Stanley", "Asia/Kuala_Lumpur",
       "Asia/Singapore"}),
   "SST": ({"Pacific/Midway", "Pacific/Pago_Pago"}),
   "TBMT": ({"Asia/Tbilisi"}),
   "TMT": ({"Asia/Tehran", "Europe/Tallinn"}),
   "UTC": ({"Etc/UTC"}),
   "WAST": ({"Africa/Ndjamena"}),
   "WAT": ({"Africa/Bangui", "Africa/Brazzaville", "Africa/Douala",
       "Africa/Kinshasa", "Africa/Lagos", "Africa/Libreville",
       "Africa/Luanda", "Africa/Malabo", "Africa/Ndjamena", "Africa/Niamey",
       "Africa/Porto-Novo", "Africa/Windhoek", "Africa/Sao_Tome",
       "Africa/Lubumbashi"}),
   "WEMT": ({"Atlantic/Madeira", "Europe/Lisbon", "Europe/Monaco",
       "Europe/Paris", "Europe/Madrid", "Africa/Ceuta"}),
   "WEST": ({"Atlantic/Canary", "Atlantic/Faroe", "Atlantic/Madeira",
       "Europe/Lisbon", "WET", "Atlantic/Azores", "Africa/Ceuta",
       "Africa/Algiers", "Europe/Monaco", "Europe/Paris",
       "Europe/Luxembourg", "Europe/Brussels", "Europe/Madrid"}),
   "WET": ({"Atlantic/Canary", "Atlantic/Faroe", "Atlantic/Madeira",
       "Europe/Lisbon", "WET", "Atlantic/Azores", "Africa/Ceuta",
       "Africa/Algiers", "Europe/Andorra", "Europe/Monaco", "Europe/Paris",
       "Europe/Luxembourg", "Europe/Brussels", "Europe/Madrid"}),
   "WIB": ({"Asia/Jakarta", "Asia/Pontianak"}),
   "WIT": ({"Asia/Jayapura"}),
   "WITA": ({"Asia/Makassar", "Asia/Pontianak"}),
   "WMT": ({"Europe/Vilnius", "Europe/Warsaw"}),
   "YDDT": ({"America/Dawson", "America/Whitehorse"}),
   "YDT": ({"America/Anchorage", "America/Juneau", "America/Nome",
       "America/Sitka", "America/Yakutat", "America/Dawson",
       "America/Whitehorse"}),
   "YPT": ({"America/Anchorage", "America/Juneau", "America/Nome",
       "America/Sitka", "America/Yakutat", "America/Dawson",
       "America/Whitehorse"}),
   "YST": ({"America/Anchorage", "America/Juneau", "America/Nome",
       "America/Sitka", "America/Yakutat", "America/Dawson",
       "America/Whitehorse"}),
   "YWT": ({"America/Anchorage", "America/Juneau", "America/Nome",
       "America/Sitka", "America/Yakutat", "America/Dawson",
       "America/Whitehorse"}),
   "ZMT": ({"Africa/Blantyre"}),
]);

// this is used by the timezone expert system,
// that uses localtime (or whatever) to figure out the *correct* timezone

// note that at least Red Hat 6.2 has an error in the time database,
// so a lot of Europeean (Paris, Brussels) times get to be Luxembourg /Mirar

mapping timezone_expert_tree =
([ "test":60404400, // 1971-12-01 03:00:00
   -46800:
      ([ "test":-525615576, // 1953-05-06 11:40:24
         -46800:"Asia/Anadyr",
         -44400:"Pacific/Tongatapu",
      ]),
   -45900:"Pacific/Chatham",
   -43200:
      ([ "test":1285425000, // 2010-09-25 14:30:00
         -46800:
            ([ "test":-599637600, // 1950-12-31 18:00:00
               -43200:"Pacific/Auckland",
               0:"Antarctica/McMurdo",
            ]),
         -43200:
            ([ "test":-413028000, // 1956-11-29 14:00:00
               -43200:
                  ([ "test":-1943739066, // 1908-05-29 00:28:54
                     -43200:
                        ([ "test":-2177496366, // 1900-12-31 11:53:54
                           -43200:"Pacific/Wallis",
                           -43012:"Pacific/Funafuti",
                           -41524:"Pacific/Tarawa",
                           -39988:"Pacific/Wake",
                        ]),
                     -42944:"Pacific/Fiji",
                     -38076:"Asia/Kamchatka",
                  ]),
               -39600:"Pacific/Majuro",
            ]),
         -39600:"Pacific/Kosrae",
      ]),
   -41400:
      ([ "test":157473000, // 1974-12-28 14:30:00
         -45000:"Pacific/Norfolk",
         -41400:"Pacific/Nauru",
      ]),
   -39600:
      ([ "test":1278032400, // 2010-07-02 01:00:00
         -43200:
            ([ "test":1437836400, // 2015-07-25 15:00:00
               -39600:"Asia/Srednekolymsk",
               -36000:"Asia/Magadan",
            ]),
         -39600:
            ([ "test":777699000, // 1994-08-24 03:30:00
               -43200:"Asia/Sakhalin",
               -39600:
                  ([ "test":-2003439184, // 1906-07-08 01:06:56
                     -40396:"Pacific/Efate",
                     -39948:"Pacific/Noumea",
                     -39600:"Pacific/Pohnpei",
                     -38388:"Pacific/Guadalcanal",
                  ]),
               -36000:"Antarctica/Macquarie",
            ]),
         -36000:
            ([ "test":725691600, // 1992-12-30 05:00:00
               -39600:
                  ([ "test":-3405600, // 1969-11-22 14:00:00
                     -39600:
                        ([ "test":-66520800, // 1967-11-23 02:00:00
                           -39600:"Australia/Hobart",
                           -36000:"Australia/Currie",
                        ]),
                     -36000:
                        ([ "test":-2365452024, // 1895-01-16 01:59:36
                           -36292:"Australia/Sydney",
                           -36000:"Australia/Lindeman",
                           -34792:"Australia/Melbourne",
                        ]),
                  ]),
               -36000:"Australia/Brisbane",
            ]),
      ]),
   -37800:
      ([ "test":-2339530630, // 1895-11-12 02:22:50
         -36000:"Australia/Broken_Hill",
         -32400:"Australia/Adelaide",
      ]),
   -36000:
      ([ "test":420601500, // 1983-05-01 01:45:00
         -39600:"Asia/Vladivostok",
         -37800:"Australia/Lord_Howe",
         -36000:
            ([ "test":1435474800, // 2015-06-28 07:00:00
               -39600:"Pacific/Bougainville",
               -36000:
                  ([ "test":-803206800, // 1944-07-19 15:00:00
                     -36000:
                        ([ "test":-1490822490, // 1922-10-05 02:38:30
                           -36000:"Pacific/Port_Moresby",
                           -32400:"Pacific/Saipan",
                        ]),
                     -32400:
                        ([ "test":-786445200, // 1945-01-29 15:00:00
                           -36000:"Pacific/Guam",
                           -32400:"Pacific/Chuuk",
                        ]),
                     0:"Antarctica/DumontDUrville",
                  ]),
            ]),
      ]),
   -34200:"Australia/Darwin",
   -32400:
      ([ "test":512622000, // 1986-03-31 03:00:00
         -43200:"Asia/Ust-Nera",
         -36000:
            ([ "test":1187019000, // 2007-08-13 15:30:00
               -39600:"Asia/Khandyga",
               -36000:
                  ([ "test":1436634000, // 2015-07-11 17:00:00
                     -32400:"Asia/Yakutsk",
                     -28800:"Asia/Chita",
                  ]),
            ]),
         -32400:
            ([ "test":1482505200, // 2016-12-23 15:00:00
               -32400:
                  ([ "test":-381530700, // 1957-11-29 03:15:00
                     -34200:"Asia/Jayapura",
                     -32400:
                        ([ "test":-2382598738, // 1894-07-01 15:01:02
                           -32400:"Asia/Tokyo",
                           -32276:"Pacific/Palau",
                        ]),
                     -30600:"Asia/Seoul",
                  ]),
               -30600:"Asia/Pyongyang",
            ]),
         -28800:"Asia/Dili",
      ]),
   -31500:"Australia/Eucla",
   -30600:"Asia/Harbin",
   -28800:
      ([ "test":1324791000, // 2011-12-25 05:30:00
         -39600:"Antarctica/Casey",
         -32400:"Asia/Irkutsk",
         -28800:
            ([ "test":-2117087397, // 1902-11-30 16:10:03
               -28800:
                  ([ "test":-708121800, // 1947-07-25 03:30:00
                     -32400:
                        ([ "test":-1597651372, // 1919-05-17 15:57:08
                           -32400:"Asia/Shanghai",
                           -28800:"Asia/Taipei",
                        ]),
                     -28800:
                        ([ "test":-767815200, // 1945-09-02 06:00:00
                           -32400:"Asia/Manila",
                           -28800:"Australia/Perth",
                        ]),
                  ]),
               -28656:"Asia/Makassar",
               -27580:"Asia/Brunei",
               -27402:"Asia/Hong_Kong",
               -27250:"Asia/Macau",
               -26480:"Asia/Kuching",
            ]),
         -25200:
            ([ "test":369892800, // 1981-09-21 04:00:00
               -28800:"Asia/Pontianak",
               -25200:"Asia/Ho_Chi_Minh",
            ]),
      ]),
   -27000:
      ([ "test":-2177477466, // 1900-12-31 17:08:54
         -24925:"Asia/Singapore",
         -24406:"Asia/Kuala_Lumpur",
      ]),
   -25200:
      ([ "test":771841800, // 1994-06-17 08:30:00
         -32400:"Asia/Ulaanbaatar",
         -28800:
            ([ "test":1436643000, // 2015-07-11 19:30:00
               -28800:"Asia/Chongqing",
               -25200:
                  ([ "test":1285441200, // 2010-09-25 19:00:00
                     -28800:"Asia/Krasnoyarsk",
                     -25200:"Asia/Novokuznetsk",
                  ]),
               -21600:
                  ([ "test":910891800, // 1998-11-12 17:30:00
                     -25200:"Asia/Tomsk",
                     -21600:"Asia/Barnaul",
                  ]),
            ]),
         -25200:
            ([ "test":1262028600, // 2009-12-28 19:30:00
               -25200:
                  ([ "test":-2004073292, // 1906-06-30 16:58:28
                     -25632:"Asia/Jakarta",
                     -25590:"Asia/Hanoi",
                     -25200:"Indian/Christmas",
                     -25180:"Asia/Phnom_Penh",
                     -24624:"Asia/Vientiane",
                     -24124:"Asia/Bangkok",
                  ]),
               -21600:"Asia/Novosibirsk",
               -18000:"Antarctica/Davis",
            ]),
         0:"Antarctica/Vostok",
      ]),
   -23400:
      ([ "test":-825839100, // 1943-10-31 16:15:00
         -32400:"Asia/Yangon",
         -23400:"Indian/Cocos",
      ]),
   -21600:
      ([ "test":897467400, // 1998-06-10 08:30:00
         -28800:"Asia/Hovd",
         -25200:
            ([ "test":1357716600, // 2013-01-09 07:30:00
               -25200:"Asia/Omsk",
               -21600:"Asia/Almaty",
            ]),
         -21600:
            ([ "test":-538672500, // 1952-12-06 08:45:00
               -21600:
                  ([ "test":-719388000, // 1947-03-16 18:00:00
                     -23400:"Asia/Dhaka",
                     -21600:
                        ([ "test":-1286515510, // 1929-03-26 18:34:50
                           -21600:"Asia/Urumqi",
                           -18000:"Asia/Bishkek",
                        ]),
                  ]),
               0:"Antarctica/Mawson",
            ]),
         -18000:
            ([ "test":-1441168572, // 1924-05-01 19:23:48
               -18000:"Asia/Tashkent",
               -16512:"Asia/Dushanbe",
            ]),
      ]),
   -19800:
      ([ "test":839614500, // 1996-08-09 18:15:00
         -23400:"Asia/Colombo",
         -21600:"Asia/Thimphu",
         -20700:"Asia/Kathmandu",
         -19800:"Asia/Kolkata",
      ]),
   -18000:
      ([ "test":695770200, // 1992-01-18 21:30:00
         -28800:"Asia/Kashgar",
         -21600:"Asia/Qyzylorda",
         -18000:
            ([ "test":362817000, // 1981-07-01 06:30:00
               -21600:"Asia/Samarkand",
               -18000:
                  ([ "test":836215200, // 1996-07-01 10:00:00
                     -21600:"Indian/Chagos",
                     -18000:
                        ([ "test":-603643500, // 1950-11-15 09:15:00
                           -19800:"Asia/Karachi",
                           -18000:"Indian/Kerguelen",
                           -17640:"Indian/Maldives",
                        ]),
                  ]),
            ]),
         -14400:
            ([ "test":370722600, // 1981-09-30 18:30:00
               -21600:
                  ([ "test":638614800, // 1990-03-28 09:00:00
                     -21600:
                        ([ "test":1404199800, // 2014-07-01 07:30:00
                           -21600:"Asia/Qostanay",
                           -18000:"Asia/Aqtobe",
                        ]),
                     -18000:"Asia/Oral",
                  ]),
               -18000:
                  ([ "test":378585000, // 1981-12-30 18:30:00
                     -21600:
                        ([ "test":851504400, // 1996-12-25 09:00:00
                           -18000:"Asia/Atyrau",
                           -14400:"Asia/Aqtau",
                        ]),
                     -18000:
                        ([ "test":998472600, // 2001-08-22 09:30:00
                           -21600:"Asia/Yekaterinburg",
                           -18000:"Asia/Ashgabat",
                        ]),
                  ]),
            ]),
      ]),
   -16200:"Asia/Kabul",
   -14400:
      ([ "test":796167000, // 1995-03-25 21:30:00
         -18000:"Asia/Tbilisi",
         -14400:
            ([ "test":670372200, // 1991-03-30 22:30:00
               -14400:
                  ([ "test":-1988163954, // 1906-12-31 20:14:06
                     -14400:"Indian/Mauritius",
                     -14064:"Asia/Muscat",
                     -13312:"Indian/Reunion",
                     -13308:"Indian/Mahe",
                     -13272:"Asia/Dubai",
                  ]),
               -10800:
                  ([ "test":638618400, // 1990-03-28 10:00:00
                     -18000:"Asia/Baku",
                     -14400:"Europe/Samara",
                  ]),
            ]),
         -10800:
            ([ "test":638618400, // 1990-03-28 10:00:00
               -18000:"Asia/Yerevan",
               -14400:
                  ([ "test":1469919600, // 2016-07-30 23:00:00
                     -14400:
                        ([ "test":683076600, // 1991-08-24 23:30:00
                           -14400:"Europe/Astrakhan",
                           -10800:"Europe/Ulyanovsk",
                        ]),
                     -10800:
                        ([ "test":1510743600, // 2017-11-15 11:00:00
                           -14400:"Europe/Saratov",
                           -10800:
                              ([ "test":1574850600, // 2019-11-27 10:30:00
                                 -14400:"Europe/Volgograd",
                                 -10800:"Europe/Kirov",
                              ]),
                        ]),
                  ]),
               -10800:
                  ([ "test":-859217170, // 1942-10-10 08:33:50
                     -14400:"Asia/Qatar",
                     -12600:"Asia/Bahrain",
                  ]),
            ]),
      ]),
   -12600:"Asia/Tehran",
   -10800:
      ([ "test":1301182200, // 2011-03-26 23:30:00
         -14400:"Europe/Moscow",
         -10800:
            ([ "test":711558000, // 1992-07-19 15:00:00
               -14400:
                  ([ "test":683076600, // 1991-08-24 23:30:00
                     -14400:"Asia/Baghdad",
                     -10800:"Europe/Tiraspol",
                  ]),
               -10800:
                  ([ "test":-1896230920, // 1909-11-29 21:11:20
                     -11516:"Asia/Kuwait",
                     -11404:"Indian/Antananarivo",
                     -11212:"Asia/Riyadh",
                     -10856:"Indian/Mayotte",
                     -10800:"Africa/Mogadishu",
                     -10794:"Asia/Aden",
                     -10384:"Indian/Comoro",
                     -10356:"Africa/Djibouti",
                     -9428:"Africa/Dar_es_Salaam",
                     -9320:
                        ([ "test":-2840106910, // 1880-01-01 09:24:50
                           -9332:"Africa/Asmara",
                           -9320:"Africa/Addis_Ababa",
                        ]),
                     -9000:"Africa/Nairobi",
                     -7780:"Africa/Kampala",
                     0:"Antarctica/Syowa",
                  ]),
            ]),
         -7200:
            ([ "test":658580400, // 1990-11-14 11:00:00
               -10800:
                  ([ "test":638962200, // 1990-04-01 09:30:00
                     -14400:
                        ([ "test":-825901200, // 1943-10-30 23:00:00
                           -10800:"Europe/Zaporozhye",
                           -3600:"Europe/Kyiv",
                        ]),
                     -10800:"Europe/Minsk",
                  ]),
               -7200:
                  ([ "test":965080800, // 2000-07-31 22:00:00
                     -10800:
                        ([ "test":619005600, // 1989-08-13 10:00:00
                           -14400:
                              ([ "test":670501800, // 1991-04-01 10:30:00
                                 -10800:"Europe/Chisinau",
                                 -7200:"Europe/Simferopol",
                              ]),
                           -10800:"Europe/Kaliningrad",
                        ]),
                     -7200:
                        ([ "test":898772400, // 1998-06-25 11:00:00
                           -10800:
                              ([ "test":996314400, // 2001-07-28 10:00:00
                                 -10800:"Europe/Riga",
                                 -7200:"Europe/Tallinn",
                              ]),
                           -7200:"Europe/Vilnius",
                        ]),
                  ]),
               -3600:"Europe/Uzhgorod",
            ]),
      ]),
   -7200:
      ([ "test":832240800, // 1996-05-16 10:00:00
         -10800:
            ([ "test":1301230800, // 2011-03-27 13:00:00
               -10800:
                  ([ "test":-2015372062, // 1906-02-19 22:25:38
                     -8148:"Asia/Famagusta",
                     -8008:"Asia/Nicosia",
                     -7200:
                        ([ "test":-784985400, // 1945-02-15 12:30:00
                           -7200:"Asia/Beirut",
                           -3600:"Europe/Sofia",
                        ]),
                     -6264:"Europe/Bucharest",
                     -5989:"Europe/Helsinki",
                     -5692:"Europe/Athens",
                  ]),
               -7200:
                  ([ "test":1285414230, // 2010-09-25 11:30:30
                     -10800:
                        ([ "test":368013600, // 1981-08-30 10:00:00
                           -10800:
                              ([ "test":1348707600, // 2012-09-27 01:00:00
                                 -10800:"Europe/Istanbul",
                                 -7200:"Africa/Cairo",
                              ]),
                           -7200:
                              ([ "test":-1404354268, // 1925-07-01 21:35:32
                                 -8624:"Asia/Amman",
                                 -7200:"Asia/Damascus",
                              ]),
                        ]),
                     -7200:
                        ([ "test":1220088600, // 2008-08-30 09:30:00
                           -10800:
                              ([ "test":-1913206842, // 1909-05-17 09:39:18
                                 -8460:"Asia/Tel_Aviv",
                                 -8440:"Asia/Jerusalem",
                                 -7200:"Asia/Hebron",
                              ]),
                           -7200:"Asia/Gaza",
                        ]),
                  ]),
            ]),
         -7200:
            ([ "test":15762600, // 1970-07-02 10:30:00
               -10800:
                  ([ "test":1560805200, // 2019-06-17 21:00:00
                     -10800:"Africa/Juba",
                     -7200:"Africa/Khartoum",
                  ]),
               -7200:
                  ([ "test":-580482000, // 1951-08-10 11:00:00
                     -7200:
                        ([ "test":-2109290658, // 1903-02-28 21:55:42
                           -8400:"Africa/Blantyre",
                           -7818:"Africa/Maputo",
                           -7452:"Africa/Harare",
                           -7216:"Africa/Kigali",
                           -7200:
                              ([ "test":-2316909656, // 1896-07-30 21:59:04
                                 -7464:"Africa/Mbabane",
                                 -7200:"Africa/Bujumbura",
                              ]),
                           -6788:"Africa/Lusaka",
                           -6600:"Africa/Maseru",
                           -5400:
                              ([ "test":-2570233670, // 1888-07-20 22:12:10
                                 -6720:"Africa/Johannesburg",
                                 -5400:"Africa/Gaborone",
                              ]),
                           -3600:"Africa/Lubumbashi",
                        ]),
                     -3600:"Africa/Tripoli",
                  ]),
            ]),
         -3600:"Africa/Windhoek",
      ]),
   -3600:
      ([ "test":312116400, // 1979-11-22 11:00:00
         -7200:"Africa/Ndjamena",
         -3600:
            ([ "test":362919600, // 1981-07-02 11:00:00
               -7200:
                  ([ "test":299761200, // 1979-07-02 11:00:00
                     -7200:
                        ([ "test":402316200, // 1982-10-01 10:30:00
                           -7200:"Europe/Tirane",
                           -3600:
                              ([ "test":-2123583138, // 1902-09-16 11:47:42
                                 -5040:"Europe/Warsaw",
                                 -3600:
                                    ([ "test":-724888800, // 1947-01-12 02:00:00
                                       -3600:
                                          ([ "test":-2403521942, // 1893-11-01 11:00:58
                                             -3600:"Europe/Rome",
                                             -3484:"Europe/Malta",
                                          ]),
                                       0:"Europe/Prague",
                                    ]),
                                 -1476:"Europe/Luxembourg",
                                 -1172:"Europe/Amsterdam",
                                 -561:
                                    ([ "test":-1855181361, // 1911-03-19 23:50:39
                                       -561:"Europe/Monaco",
                                       0:"Europe/Paris",
                                    ]),
                                 0:
                                    ([ "test":-1653764400, // 1917-08-06 05:00:00
                                       -7200:"Europe/Brussels",
                                       0:"Europe/Madrid",
                                    ]),
                              ]),
                        ]),
                     -3600:
                        ([ "test":331340400, // 1980-07-01 23:00:00
                           -7200:
                              ([ "test":-766974600, // 1945-09-11 23:30:00
                                 -10800:"Europe/Berlin",
                                 -7200:
                                    ([ "test":-232761600, // 1962-08-17 00:00:00
                                       -7200:"Europe/Oslo",
                                       -3600:"Europe/Budapest",
                                    ]),
                                 -3600:
                                    ([ "test":-780620400, // 1945-04-07 01:00:00
                                       -7200:
                                          ([ "test":-2410174671, // 1893-08-16 11:02:09
                                             -3600:"Europe/Vienna",
                                             -3020:"Europe/Copenhagen",
                                          ]),
                                       -3600:"Europe/Stockholm",
                                    ]),
                              ]),
                           -3600:
                              ([ "test":-2385246835, // 1894-05-31 23:26:05
                                 -3600:"Europe/Vaduz",
                                 -1786:"Europe/Zurich",
                              ]),
                        ]),
                  ]),
               -3600:
                  ([ "test":-253238400, // 1961-12-23 00:00:00
                     -3600:
                        ([ "test":-358470000, // 1958-08-23 01:00:00
                           -3600:
                              ([ "test":392943600, // 1982-06-14 23:00:00
                                 -7200:"Europe/Gibraltar",
                                 -3600:
                                    ([ "test":-1898424281, // 1909-11-04 11:55:19
                                       -4460:"Africa/Bangui",
                                       -3668:"Africa/Brazzaville",
                                       -3600:
                                          ([ "test":422978400, // 1983-05-28 14:00:00
                                             -7200:
                                                ([ "test":-2713915432, // 1883-12-31 22:36:08
                                                   -4920:"Europe/Belgrade",
                                                   -4420:"Europe/Sarajevo",
                                                   -3832:"Europe/Zagreb",
                                                   -3600:"Europe/Skopje",
                                                   -3484:"Europe/Ljubljana",
                                                ]),
                                             -3600:"Africa/Kinshasa",
                                          ]),
                                       -3124:"Africa/Luanda",
                                       -2328:"Africa/Douala",
                                       -2268:"Africa/Libreville",
                                       -815:"Africa/Lagos",
                                       -628:"Africa/Porto-Novo",
                                       -561:"Africa/Tunis",
                                       0:"Europe/Andorra",
                                    ]),
                              ]),
                           0:"Africa/Niamey",
                        ]),
                     0:"Africa/Malabo",
                  ]),
            ]),
         0:"Europe/Lisbon",
      ]),
   0:
      ([ "test":1311467400, // 2011-07-24 00:30:00
         -7200:
            ([ "test":476580600, // 1985-02-06 23:30:00
               -3600:"Africa/Ceuta",
               0:"Antarctica/Troll",
            ]),
         -3600:
            ([ "test":-69894000, // 1967-10-15 01:00:00
               -3600:
                  ([ "test":-2021169296, // 1905-12-14 20:05:04
                     0:
                        ([ "test":-3295252225, // 1865-07-30 12:09:35
                           0:"Europe/London",
                           506:"Europe/Jersey",
                           1075:"Europe/Isle_of_Man",
                        ]),
                     609:"Europe/Guernsey",
                     1521:
                        ([ "test":-709466400, // 1947-07-09 14:00:00
                           -7200:"Europe/Belfast",
                           -3600:"Europe/Dublin",
                        ]),
                  ]),
               0:
                  ([ "test":331389000, // 1980-07-02 12:30:00
                     -3600:
                        ([ "test":277988400, // 1978-10-23 11:00:00
                           -3600:"Africa/Algiers",
                           0:"Atlantic/Canary",
                        ]),
                     0:
                        ([ "test":-937779290, // 1940-04-14 01:45:10
                           -3600:"Africa/Casablanca",
                           0:
                              ([ "test":366940800, // 1981-08-18 00:00:00
                                 -3600:"Atlantic/Faroe",
                                 0:"Atlantic/Madeira",
                              ]),
                        ]),
                  ]),
            ]),
         0:
            ([ "test":1530536400, // 2018-07-02 13:00:00
               -3600:"Africa/Sao_Tome",
               0:
                  ([ "test":-1893496378, // 1909-12-31 12:47:02
                     0:
                        ([ "test":-942256800, // 1940-02-22 06:00:00
                           0:"Africa/Lome",
                           43200:"Pacific/Enderbury",
                        ]),
                     52:"Africa/Accra",
                     364:"Africa/Ouagadougou",
                     724:"Africa/Timbuktu",
                     968:"Africa/Abidjan",
                     1368:"Atlantic/St_Helena",
                     1920:"Africa/Bamako",
                     3180:"Africa/Freetown",
                     3292:"Africa/Conakry",
                     3600:"Atlantic/Reykjavik",
                     3828:"Africa/Nouakchott",
                     3996:"Africa/Banjul",
                     4184:"Africa/Dakar",
                  ]),
            ]),
         10800:"Antarctica/Rothera",
      ]),
   2670:"Africa/Monrovia",
   3600:
      ([ "test":178030800, // 1975-08-23 13:00:00
         0:"Africa/Bissau",
         3600:
            ([ "test":292208400, // 1979-04-06 01:00:00
               0:"Africa/El_Aaiun",
               3600:"Atlantic/Azores",
            ]),
      ]),
   7200:
      ([ "test":955114200, // 2000-04-07 13:30:00
         0:"America/Scoresbysund",
         3600:"Atlantic/Cape_Verde",
         7200:
            ([ "test":-2145865326, // 1902-01-01 14:17:54
               7200:"Atlantic/South_Georgia",
               7780:"America/Noronha",
            ]),
      ]),
   10800:
      ([ "test":1086579000, // 2004-06-07 03:30:00
         0:"America/Danmarkshavn",
         7200:"America/Nuuk",
         10800:
            ([ "test":129176100, // 1974-02-04 02:15:00
               5400:"America/Montevideo",
               7200:
                  ([ "test":687326400, // 1991-10-13 04:00:00
                     7200:"America/Argentina/Jujuy",
                     10800:
                        ([ "test":-1567453394, // 1920-05-01 04:16:46
                           14400:"America/Rosario",
                           15408:"America/Argentina/Buenos_Aires",
                        ]),
                     14400:
                        ([ "test":-2372096446, // 1894-10-31 04:19:14
                           15408:"America/Argentina/Cordoba",
                           15700:"America/Argentina/Salta",
                        ]),
                  ]),
               10800:
                  ([ "test":971877600, // 2000-10-18 14:00:00
                     7200:
                        ([ "test":-192403800, // 1963-11-27 02:30:00
                           7200:"America/Sao_Paulo",
                           10800:
                              ([ "test":-1767216694, // 1914-01-01 02:28:26
                                 9240:"America/Fortaleza",
                                 9244:"America/Bahia",
                                 10800:"America/Maceio",
                                 11568:"America/Araguaina",
                              ]),
                        ]),
                     10800:
                        ([ "test":-919153382, // 1940-11-15 15:36:58
                           10800:
                              ([ "test":-1767215594, // 1914-01-01 02:46:46
                                 10800:"America/Recife",
                                 11636:"America/Belem",
                              ]),
                           14400:"America/Cayenne",
                        ]),
                  ]),
            ]),
         14400:
            ([ "test":667881000, // 1991-03-02 02:30:00
               7200:
                  ([ "test":677948400, // 1991-06-26 15:00:00
                     10800:
                        ([ "test":1085972400, // 2004-05-31 03:00:00
                           10800:"America/Argentina/Rio_Gallegos",
                           14400:"America/Argentina/Ushuaia",
                        ]),
                     14400:
                        ([ "test":1087401600, // 2004-06-16 16:00:00
                           10800:"America/Argentina/Tucuman",
                           14400:
                              ([ "test":-2372096006, // 1894-10-31 04:26:34
                                 15408:"America/Argentina/Catamarca",
                                 16200:"America/Argentina/ComodRivadavia",
                              ]),
                        ]),
                  ]),
               10800:
                  ([ "test":-738577800, // 1946-08-06 15:30:00
                     0:"Antarctica/Palmer",
                     10800:"America/Santiago",
                     14400:
                        ([ "test":-2524504442, // 1890-01-01 04:45:58
                           16965:"America/Punta_Arenas",
                           17296:"America/Coyhaique",
                        ]),
                  ]),
               14400:
                  ([ "test":636948000, // 1990-03-09 02:00:00
                     7200:"America/Argentina/San_Luis",
                     10800:
                        ([ "test":1086015600, // 2004-05-31 15:00:00
                           10800:"America/Argentina/La_Rioja",
                           14400:"America/Argentina/San_Juan",
                        ]),
                     14400:"America/Argentina/Mendoza",
                  ]),
            ]),
      ]),
   12600:
      ([ "test":892782000, // 1998-04-17 03:00:00
         9000:"America/St_Johns",
         10800:"America/Paramaribo",
      ]),
   13500:"America/Guyana",
   14400:
      ([ "test":1301891400, // 2011-04-04 04:30:00
         7200:"America/Miquelon",
         10800:
            ([ "test":74923200, // 1972-05-17 04:00:00
               10800:
                  ([ "test":110476800, // 1973-07-02 16:00:00
                     10800:
                        ([ "test":-646905600, // 1949-07-02 16:00:00
                           9000:"America/Goose_Bay",
                           10800:"America/Halifax",
                           14400:"America/Glace_Bay",
                        ]),
                     14400:"America/Moncton",
                  ]),
               14400:
                  ([ "test":458105400, // 1984-07-08 03:30:00
                     10800:
                        ([ "test":304963200, // 1979-08-31 16:00:00
                           10800:"Atlantic/Bermuda",
                           14400:"Atlantic/Stanley",
                        ]),
                     14400:
                        ([ "test":110388600, // 1973-07-01 15:30:00
                           10800:"America/Asuncion",
                           14400:
                              ([ "test":902160000, // 1998-08-03 16:00:00
                                 10800:"America/Thule",
                                 14400:"America/Santarem",
                              ]),
                        ]),
                  ]),
            ]),
         14400:
            ([ "test":331399800, // 1980-07-02 15:30:00
               10800:
                  ([ "test":-804715200, // 1944-07-02 04:00:00
                     12600:"America/Barbados",
                     14400:"America/Martinique",
                  ]),
               14400:
                  ([ "test":-2040644684, // 1905-05-03 10:15:16
                     13108:"America/Campo_Grande",
                     13460:"America/Cuiaba",
                     14400:
                        ([ "test":-2473466014, // 1891-08-14 22:06:26
                           14400:"America/Blanc-Sablon",
                           15865:"America/Puerto_Rico",
                        ]),
                     14404:"America/Manaus",
                     14560:"America/Boa_Vista",
                     14640:"America/St_Lucia",
                     14696:"America/St_Vincent",
                     14736:"America/Dominica",
                     14764:"America/Port_of_Spain",
                     14768:"America/Guadeloupe",
                     14820:"America/Grenada",
                     14832:"America/Antigua",
                     14932:"America/Montserrat",
                     15052:"America/St_Kitts",
                     15136:"America/Anguilla",
                     15336:"America/Porto_Velho",
                     15508:"America/Tortola",
                     15584:"America/St_Thomas",
                     16356:"America/La_Paz",
                     16547:"America/Curacao",
                     16824:"America/Aruba",
                  ]),
            ]),
         16200:"America/Caracas",
      ]),
   16200:"America/Santo_Domingo",
   18000:
      ([ "test":1158780600, // 2006-09-20 19:30:00
         14400:
            ([ "test":-15750000, // 1969-07-02 17:00:00
               14400:
                  ([ "test":139388400, // 1974-06-02 07:00:00
                     14400:
                        ([ "test":-1593673200, // 1919-07-02 17:00:00
                           14400:
                              ([ "test":-881906400, // 1942-01-20 18:00:00
                                 14400:
                                    ([ "test":-2540314446, // 1889-07-02 05:05:54
                                       18000:"America/Montreal",
                                       19052:"America/Toronto",
                                    ]),
                                 18000:"America/New_York",
                              ]),
                           18000:"America/Nassau",
                           19776:"America/Havana",
                        ]),
                     18000:
                        ([ "test":110700000, // 1973-07-05 06:00:00
                           14400:
                              ([ "test":-47329200, // 1968-07-02 05:00:00
                                 14400:"America/Kentucky/Louisville",
                                 18000:"America/Indiana/Marengo",
                              ]),
                           18000:
                              ([ "test":-377713800, // 1958-01-12 07:30:00
                                 18000:"America/Indiana/Vevay",
                                 21600:"America/Indiana/Indianapolis",
                              ]),
                        ]),
                  ]),
               18000:
                  ([ "test":110480400, // 1973-07-02 17:00:00
                     14400:
                        ([ "test":957076200, // 2000-04-30 06:30:00
                           14400:
                              ([ "test":47365200, // 1971-07-03 05:00:00
                                 14400:"America/Thunder_Bay",
                                 18000:"America/Detroit",
                              ]),
                           18000:
                              ([ "test":-1205798400, // 1931-10-17 00:00:00
                                 0:"America/Iqaluit",
                                 18000:"America/Pangnirtung",
                              ]),
                        ]),
                     18000:
                        ([ "test":1473274800, // 2016-09-07 19:00:00
                           14400:
                              ([ "test":-901735200, // 1941-06-05 06:00:00
                                 14400:"America/Nipigon",
                                 18000:"America/Grand_Turk",
                              ]),
                           18000:"America/Port-au-Prince",
                        ]),
                  ]),
            ]),
         18000:
            ([ "test":1299169800, // 2011-03-03 16:30:00
               14400:
                  ([ "test":-1767209080, // 1914-01-01 04:35:20
                     16768:"America/Eirunepe",
                     18000:"America/Rio_Branco",
                  ]),
               18000:
                  ([ "test":1209938400, // 2008-05-04 22:00:00
                     14400:
                        ([ "test":1183879800, // 2007-07-08 07:30:00
                           14400:"America/Indiana/Winamac",
                           18000:"America/Indiana/Vincennes",
                        ]),
                     18000:
                        ([ "test":-1942728354, // 1908-06-09 17:14:06
                           17776:"America/Bogota",
                           18000:
                              ([ "test":-2235710468, // 1899-02-25 17:18:52
                                 18000:"America/Coral_Harbour",
                                 19176:"America/Panama",
                              ]),
                           18430:
                              ([ "test":-2524502619, // 1890-01-01 05:16:21
                                 18430:"America/Jamaica",
                                 19532:"America/Cayman",
                              ]),
                           18516:"America/Lima",
                           18840:"America/Guayaquil",
                           21600:"America/Atikokan",
                        ]),
                  ]),
               21600:
                  ([ "test":-45073800, // 1968-07-28 07:30:00
                     18000:"America/Indiana/Tell_City",
                     21600:"America/Menominee",
                  ]),
            ]),
         21600:"Pacific/Galapagos",
      ]),
   21600:
      ([ "test":1342553400, // 2012-07-17 19:30:00
         14400:
            ([ "test":1058382000, // 2003-07-16 19:00:00
               14400:"America/Kentucky/Monticello",
               18000:"America/Indiana/Petersburg",
            ]),
         18000:
            ([ "test":141764400, // 1974-06-29 19:00:00
               18000:
                  ([ "test":979457400, // 2001-01-14 07:30:00
                     18000:
                        ([ "test":1167852600, // 2007-01-03 19:30:00
                           18000:"America/Resolute",
                           21600:
                              ([ "test":-218651400, // 1963-01-27 07:30:00
                                 18000:"America/Indiana/Knox",
                                 21600:"America/Rankin_Inlet",
                              ]),
                        ]),
                     21600:
                        ([ "test":-426016800, // 1956-07-02 06:00:00
                           18000:
                              ([ "test":-964503000, // 1939-06-09 18:30:00
                                 18000:"America/Chicago",
                                 21600:"America/Winnipeg",
                              ]),
                           21600:"America/Rainy_River",
                        ]),
                  ]),
               21600:
                  ([ "test":391635000, // 1982-05-30 19:30:00
                     18000:
                        ([ "test":407786400, // 1982-12-03 18:00:00
                           18000:"America/Cancun",
                           21600:"America/Merida",
                        ]),
                     21600:
                        ([ "test":583826400, // 1988-07-02 06:00:00
                           18000:
                              ([ "test":-1428946200, // 1924-09-20 06:30:00
                                 21600:"America/Matamoros",
                                 25200:"America/Monterrey",
                              ]),
                           21600:"America/Mexico_City",
                        ]),
                  ]),
            ]),
         21600:
            ([ "test":1077048000, // 2004-02-17 20:00:00
               18000:"Pacific/Easter",
               21600:
                  ([ "test":133421400, // 1974-03-25 05:30:00
                     18000:"America/Managua",
                     21600:
                        ([ "test":-289958400, // 1960-10-24 00:00:00
                           19800:"America/Belize",
                           21600:
                              ([ "test":-1581660034, // 1919-11-18 17:59:26
                                 20173:"America/Costa_Rica",
                                 20932:"America/Tegucigalpa",
                                 21408:"America/El_Salvador",
                                 21600:"America/Guatemala",
                                 25200:"America/Regina",
                              ]),
                        ]),
                  ]),
               25200:
                  ([ "test":1685566800, // 2023-05-31 21:00:00
                     18000:"America/Ojinaga",
                     21600:
                        ([ "test":-1530518400, // 1921-07-02 16:00:00
                           25460:"America/Chihuahua",
                           25556:"America/Ciudad_Juarez",
                        ]),
                  ]),
            ]),
      ]),
   25200:
      ([ "test":1535439600, // 2018-08-28 07:00:00
         18000:
            ([ "test":1168763400, // 2007-01-14 08:30:00
               21600:
                  ([ "test":893577600, // 1998-04-26 08:00:00
                     18000:"America/North_Dakota/Center",
                     21600:"America/North_Dakota/New_Salem",
                  ]),
               25200:
                  ([ "test":1279744200, // 2010-07-21 20:30:00
                     18000:"America/Bahia_Banderas",
                     21600:"America/North_Dakota/Beulah",
                  ]),
            ]),
         21600:
            ([ "test":973101600, // 2000-11-01 18:00:00
               18000:"America/Cambridge_Bay",
               21600:"America/Swift_Current",
               25200:
                  ([ "test":127684800, // 1974-01-17 20:00:00
                     21600:"America/Denver",
                     25200:
                        ([ "test":332798400, // 1980-07-18 20:00:00
                           21600:
                              ([ "test":-1735225984, // 1915-01-06 08:46:56
                                 25200:"America/Edmonton",
                                 28800:"America/Boise",
                              ]),
                           25200:"America/Mazatlan",
                        ]),
                  ]),
            ]),
         25200:
            ([ "test":867826800, // 1997-07-02 07:00:00
               21600:"America/Hermosillo",
               25200:
                  ([ "test":-75445200, // 1967-08-11 19:00:00
                     21600:"America/Phoenix",
                     25200:"America/Creston",
                  ]),
            ]),
      ]),
   28800:
      ([ "test":1576096200, // 2019-12-11 20:30:00
         25200:
            ([ "test":189120600, // 1975-12-29 21:30:00
               25200:"America/Dawson_Creek",
               28800:
                  ([ "test":304893000, // 1979-08-30 20:30:00
                     21600:"America/Inuvik",
                     25200:"America/Fort_Nelson",
                  ]),
            ]),
         28800:
            ([ "test":110448000, // 1973-07-02 08:00:00
               25200:
                  ([ "test":-641147400, // 1949-09-07 07:30:00
                     25200:"America/Vancouver",
                     28800:
                        ([ "test":-1215102600, // 1931-07-01 07:30:00
                           25200:"America/Tijuana",
                           28800:"America/Los_Angeles",
                        ]),
                  ]),
               28800:
                  ([ "test":-139503600, // 1965-07-31 09:00:00
                     25200:"America/Whitehorse",
                     28800:"America/Ensenada",
                  ]),
            ]),
         32400:
            ([ "test":333540000, // 1980-07-27 10:00:00
               25200:
                  ([ "test":437691600, // 1983-11-14 21:00:00
                     28800:"America/Metlakatla",
                     32400:"America/Sitka",
                  ]),
               28800:"America/Juneau",
            ]),
      ]),
   30600:"Pacific/Pitcairn",
   32400:
      ([ "test":1021622400, // 2002-05-17 08:00:00
         25200:"America/Dawson",
         28800:"America/Yakutat",
         32400:"Pacific/Gambier",
      ]),
   34200:"Pacific/Marquesas",
   36000:
      ([ "test":202429800, // 1976-05-31 22:30:00
         32400:"America/Anchorage",
         36000:
            ([ "test":-933793200, // 1940-05-30 05:00:00
               36000:"Pacific/Tahiti",
               37800:"Pacific/Honolulu",
            ]),
      ]),
   37800:"Pacific/Rarotonga",
   38400:"Pacific/Kiritimati",
   39600:
      ([ "test":1341021600, // 2012-06-30 02:00:00
         -46800:
            ([ "test":1325241000, // 2011-12-30 10:30:00
               -50400:"Pacific/Apia",
               39600:"Pacific/Fakaofo",
            ]),
         28800:"America/Nome",
         32400:"America/Adak",
         39600:
            ([ "test":-424575000, // 1956-07-18 22:30:00
               36000:"Pacific/Midway",
               39600:"Pacific/Pago_Pago",
               40800:"Pacific/Niue",
            ]),
      ]),
   43200:
      ([ "test":526780800, // 1986-09-11 00:00:00
         39600:"Pacific/Kanton",
         43200:"Pacific/Kwajalein",
      ]),
]);
