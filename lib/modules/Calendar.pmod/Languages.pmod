/* -*- mode: Pike; c-basic-offset: 3; -*- */

#charset utf-8
#pike __REAL_VERSION__

// All languages except the default, ISO. They are in a file of their own
// so that it's only loaded when one of them is needed. Use them through
// Calendar.Language.

inherit .Language;

#include "language.h"

protected string roman_number(int m)
{
  if      (m<0)      return "["+m+"]";
  if      (m==0)     return "O";
  if      (m>100000) return "["+m+"]";
  return String.int2roman(m);
}

// swedish (note: all name as cLANG where LANG is in caps)

class cSWEDISH
{
   inherit _ymd_base;

   protected private constant month_names=
   ({"januari","februari","mars","april","maj","juni","juli","augusti",
     "september","oktober","november","december"});

   protected private constant week_day_names=
   ({"måndag","tisdag","onsdag","torsdag",
     "fredag","lördag","söndag"});

   protected mapping events_translate=
   ([
      "New Year's Day":         "Nyårsdagen",
      "Epiphany":               "Trettondag jul",
      "King's Nameday":         "H K M Konungens namnsdag",
      "Candlemas":              "Kyndelsmässodagen",
      "St. Valentine":          "Alla hjärtans dag",
      "Int. Women's Day":       "Internationella kvinnodagen",
      "Crown Princess' Nameday":"H K M Kronprinsessans namnsdag",
      "Waffle Day":             "Våffeldagen",
      "Annunciation":           "Marie bebådelsedag",
      "Labor Day":              "Första maj",
      "Sweden's Flag Day":      "Svenska flaggans dag",
      "National Day":           "Nationaldagen",
      "St. John the Baptist":   "Johannes Döpares dag",
      "Crown Princess' Birthday":"H K M Kronprinsessans födelsedag",
      "Queen's Nameday":        "H K M Drottningens namnsdag",
      "UN Day":                 "FN-dagen",
      "All saints Day":         "Allhelgonadagen",
      "King's Nameday":         "H K M Konungens namnsdag",
      "King's Birthday":        "H K M Konungens födelsedag",
      "St. Lucy":               "Luciadagen",
      "Queen's Birthday":       "H K M Drottningens födelsedag",
      "Christmas Eve":          "Julafton",
      "Christmas Day":          "Juldagen",
      "St. Stephen":            "Annandagen",
      "New Year's Eve":         "Nyårsafton",
      "Midsummer's Eve":        "Midsommarafton",
      "Midsummer's Day":        "Midsommardagen",
      "All Saints Day":         "Allhelgonadagen",

      "Fat Tuesday":            "Fettisdagen",
      "Palm Sunday":            "Palmsöndagen",
      "Good Friday":            "Långfredagen",
      "Easter Eve":             "Påskafton",
      "Easter":                 "Påskdagen",
      "Easter Monday":          "Annandag påsk",
      "Ascension":              "Kristi himmelsfärd",
      "Pentecost Eve":          "Pingstafton",
      "Pentecost":              "Pingst",
      "Pentecost Monday":       "Annandag pingst",
      "Advent 1":               "Första advent",
      "Advent 2":               "Andra advent",
      "Advent 3":               "Tredje advent",
      "Advent 4":               "Fjärde advent",
      "Mother's Day":           "Mors dag",
      "Father's Day":           "Fars dag",

      "Summer Solstice":        "Sommarsolstånd",
      "Winter Solstice":        "Vintersolstånd",
      "Spring Equinox":         "Vårdagjämning",
      "Autumn Equinox":         "Höstdagjämning",

// not translated:
//      "Halloween"
//      "Alla helgons dag"
//      "Valborgsmässoafton"
   ]);

   protected void create()
   {
      SETUPSTUFF;
   }

   string week_name_from_number(int n)
   {
      return sprintf("v%d",n);
   }

   int week_number_from_name(string s)
   {
      if (sscanf(s,"v%d",int w)) return w;
      return ::week_number_from_name(s);
   }

   string year_name_from_number(int y)
   {
      if (y<1) return sprintf("%d fk",1-y);
      return (string)y;
   }
}
constant cSE_SV=cSWEDISH;
constant cSV=cSWEDISH;
constant cSWE=cSWEDISH;

// austrian
// source: Martin Baehr <mbaehr@email.archlab.tuwien.ac.at>

class cAUSTRIAN
{
   inherit _ymd_base;

   protected private constant month_names=
      ({"jänner","feber","märz","april","mai","juni","juli","august",
        "september","oktober","november","dezember"});

   protected private constant week_day_names=
      ({"montag","dienstag","mittwoch","donnerstag",
        "freitag","samstag","sonntag"});

   protected void create()
   {
      SETUPSTUFF;
   }
}
constant cDE_AT=cAUSTRIAN; // this is a german dialect, appearantly

// Welsh
// source: book

class cWELSH
{
   inherit _ymd_base;

   protected private constant month_names=
   ({"ionawr","chwefror","mawrth","ebrill","mai","mehefin",
     "gorffenaf","awst","medi","hydref","tachwedd","rhagfyr"});

   protected private constant week_day_names=
   ({"Llun","Mawrth","Mercher","Iau","Gwener","Sadwrn","Sul"});

   string week_day_name_from_number(int n)
   {
      return "dydd "+::week_day_name_from_number(n);
   }

   int week_day_number_from_name(string name)
   {
      sscanf(name,"dydd %s",name);
      return ::week_day_number_from_name(name);
   }

   protected void create()
   {
      SETUPSTUFF;
   }
}
constant cCY=cWELSH;
constant cCYM=cWELSH;

// Spanish
// Julio César Gázquez <jgazquez@dld.net>

class cSPANISH
{
   inherit _ymd_base;

   protected private constant month_names=
   ({"enero","febrero","marzo","abril","mayo","junio",
     "julio","agosto","septiembre","octubre","noviembre","diciembre"});

   protected private constant week_day_names=
   ({"lunes","martes","miércoles","jueves",
     "viernes","sábado","domingo"});

// contains argentina for now
   protected mapping events_translate=
   ([
      "Epiphany":"Día de Reyes", // Epifania
      "Malvinas Day":"Día de las Malvinas",
      "Labor Day":"Aniversario de la Revolución",
      "Soberany's Day":"Día de la soberania",
      "Flag's Day":"Día de la bandera",
      "Independence Day":"Día de la independencia",
      "Assumption Day":"Día de la asunción", // ?
      "Gral San Martín decease":
      "Aniversario del fallecimiento del Gral. San Martin",
      "Race's Day":"Día de la Raza",
      "All Saints Day":"Día de todos los santos",
      "Immaculate Conception":"Inmaculada Concepción",
      "Christmas Day":"Natividad del Señor",
      "New Year's Day":"Año Nuevo",
      "Holy Thursday":"Jueves Santo",
      "Good Friday":"Viernes Santo",
      "Holy Saturday":"Sãbado de gloria",
      "Easter":"Domingo de resurrección",
      "Corpus Christi":"Corpus Christi"
   ]);

   protected void create()
   {
      SETUPSTUFF;
   }
}
constant cES=cSPANISH;
constant cSPA=cSPANISH;

// portugese
// source: Sérgio Araújo <sergio@projecto-oasis.cx>

class cPORTUGESE
{
   inherit _ymd_base;

   protected private constant month_names=
   ({
      "Janeiro",
      "Fevereiro",
      "Março",
      "Abril",
      "Maio",
      "Junho",
      "Julho",
      "Agosto",
      "Setembro",
      "Outubro",
      "Novembro",
      "Dezembro",
   });

   protected private constant week_day_names=
   ({
      "Segunda-feira", // -feira is removed for the short version
      "Terça-feira",   // don't know how it's used
      "Quarta-feira",
      "Quinta-feira",
      "Sexta-feira",
      "Sábado",
      "Domingo",
   });

// contains argentina for now
   protected mapping events_translate=
   ([
      "New Year's Day":"Ano Novo",
      "Good Friday":"Sexta-Feira Santa",
      "Liberty Day":"Dia da Liberdade",
      "Labor Day":"Dia do Trabalhador",
      "Portugal Day":"Dia de Portugal",
      "Corpus Christi":"Corpo de Deus",
      "Assumption Day":"Assunção",
      "Republic Day":"Implantação da República",
      "All Saints Day":"Todos-os-Santos",
      "Restoration of the Independence":"Restauração da Independência",
      "Immaculate Conception":"Imaculada Conceição",
      "Christmas":"Natal"
   ]);

   protected void create()
   {
      SETUPSTUFF;
   }
}
constant cPT=cPORTUGESE; // Portugese (Brasil)
constant cPOR=cPORTUGESE;

// Hungarian
// Csongor Fagyal <concept@conceptonline.hu>

constant cHU=cHUNGARIAN;
constant cHUN=cHUNGARIAN;
class cHUNGARIAN
{
   inherit _ymd_base;

   protected private constant month_names=
   ({"Január","Február","Március","Április","Május","Június",
     "Július","August","September","October","November","December"});

   protected private constant week_day_names=
   ({"Hétfo","Kedd","Szerda","Csütörtkök","Péntek","Szombat","Vasárnap"});

// contains argentina for now
   protected mapping events_translate=
   ([
      "New Year's Day":"Úb év ünnepe",
      "1848 Revolution Day":"Az 'Az 1848-as Forradalom Napja",
      "Holiday of Labor":"A munka ünnepe",
      "Constitution Day":"Az alkotmány ünnepe",
      "'56 Revolution Day":"Az '56-os Forradalom ünnepe",
      "Easter":"Húsvét",
      "Easter monday":"Húsvét",
      "Whitsunday":"Pünkösd",
      "Whitmonday":"Pünkösd",
      "Christmas":"Christmas",
   ]);

   protected void create()
   {
      SETUPSTUFF;
   }
}

// Modern Latin
// source: book

constant cLA=cLATIN;
constant cLAT=cLATIN;
class cLATIN
{
   inherit _ymd_base;

   protected array(string) month_names=
   ({"Ianuarius", "Februarius", "Martius", "Aprilis", "Maius", "Iunius",
     "Iulius", "Augustus", "September", "October", "November", "December" });

   protected private constant week_day_names=
   ({"lunae","Martis","Mercurii","Jovis","Veneris","Saturni","solis"});

   string week_day_name_from_number(int n)
   {
      return ::week_day_name_from_number(n)+" dies";
   }

   int week_day_number_from_name(string name)
   {
      sscanf(name,"%s dies",name);
      return ::week_day_number_from_name(name);
   }

   string gregorian_year_name_from_number(int y)
   {
      return year_name_from_number(y);
   }

   string year_name_from_number(int y)
   {
      if (y<1) return sprintf("%d BC",1-y); // ?
      return sprintf("anno ab Incarnatione Domini %s",roman_number(y));
   }

   protected void create()
   {
      SETUPSTUFF;
   }
}

// Roman latin
// source: calendar FAQ + book

class cROMAN
{
   inherit cLATIN;

   protected array(string) month_names=
   ({"Ianuarius", "Februarius", "Martius", "Aprilis", "Maius", "Iunius",
     "Quintilis", // Iulius
     "Sextilis",  // Augustus
     "September", "October", "November", "December"
   });

   string year_name_from_number(int y)
   {
      return sprintf("%s ab urbe condita",roman_number(y+752));
   }

   int year_number_from_name(string name)
   {
      int y;
      sscanf(name,"%d",y);
      return y-752;
   }

   string month_day_name_from_number(int d,int mnd)
   {
// this is not really correct, I've seen but
// i can't find it - they did something like 4 from the start of the
// months, 19 from the end of the month.
      return roman_number(d);
   }
}


// source: anonymous unix locale file

constant cKL=cGREENLANDIC; // Greenlandic
constant cKAL=cGREENLANDIC;
class cGREENLANDIC
{
   inherit _ymd_base;

   protected private constant month_names=
   ({
      "januari",
      "februari",
      "martsi",
      "aprili",
      "maji",
      "juni",
      "juli",
      "augustusi",
      "septemberi",
      "oktoberi",
      "novemberi",
      "decemberi",
   });

   protected private constant week_day_names=
   ({
      "ataasinngorneq",
      "marlunngorneq",
      "pingasunngorneq",
      "sisamanngorneq",
      "tallimanngorneq",
      "arfininngorneq",
      "sabaat",
   });

   protected void create() { SETUPSTUFF; }
}


// source: anonymous unix locale file

constant cIS=cICELANDIC; // Icelandic
constant cISL=cICELANDIC;
class cICELANDIC
{
   inherit _ymd_base;

   protected private constant month_names=
   ({
      "Januar",
      "Februar",
      "Mars",
      "April",
      "Mai",
      "Juni",
      "Juli",
      "Agust",
      "September",
      "Oktober",
      "November",
      "Desember",
   });

   protected private constant week_day_names=
   ({
      "Manudagur",
      "Tridjudagur",
      "Midvikudagur",
      "Fimmtudagur",
      "Föstudagur",
      "Laugardagur",
      "Sunnudagur",
   });

   protected void create() { SETUPSTUFF; }
}


// source: anonymous unix locale file

constant cFA=cPERSIAN; // Persian (Iran)
constant cFAS=cPERSIAN;
class cPERSIAN
{
   inherit _ymd_base;

   protected private constant month_names=
   ({
      "zanwyh",            // <zj><a+><n+><w+><yf><h+>
      "fwrwyh",            // <f+><w+><r+><w+><yf><h+>
      "mars",
      "awryl",
      "mh",
      "zwyn",              // <zj><w+><yH><n+>
      "zwyyh",
      "awt",
      "sptambr",
      "aktbr",
      "nwambr",
      "dsambr",
   });

   protected private constant week_day_names=
   ({
      "dwsnbh",
      "shzsnbh",
      "tharsnbh",
      "pngzsnbh",
      "gmeh",
      "snbh",
      "ykzsnbh",           // <yf><kf><zwnj><sn><n+><b+><h+>
   });

   protected void create() { SETUPSTUFF; }
}


// source: anonymous unix locale file

constant cAF=cAFRIKAANS; // Afrikaans (South Africa)
constant cAFR=cAFRIKAANS;
class cAFRIKAANS
{
   inherit _ymd_base;

   protected private constant month_names=
   ({
      "Januarie",
      "Februarie",
      "Maart",
      "April",
      "Mei",
      "Junie",
      "Julie",
      "Augustus",
      "September",
      "Oktober",
      "November",
      "Desember",
   });

   protected private constant week_day_names=
   ({
      "Maandag",
      "Dinsdag",
      "Woensdag",
      "Donderdag",
      "Vrydag",
      "Saterdag",
      "Sondag",
   });

   protected void create() { SETUPSTUFF; }
}


// source: anonymous unix locale file

constant cGA=cIRISH; // Irish Gaelic
constant cGLE=cIRISH;
class cIRISH
{
   inherit _ymd_base;

   protected private constant month_names=
   ({
      "Eanáir",
      "Feabhra",
      "Márta",
      "Aibreán",
      "Mí na Bealtaine",
      "Meith",
      "Iúil",
      "Lúnasa",
      "Meán Fómhair",
      "Deireadh Fómhair",
      "Mí na Samhna",
      "Mí na Nollag",
   });

   protected private constant short_month_names=
   ({
      "Ean","Fea","Már","Aib","Bea","Mei","Iúi","Lún","MFó","DFó","Sam","Nol"
   });

   protected private constant week_day_names=
   ({
      "Dé Luain",
      "Dé Máirt",
      "Dé Céadaoin",
      "Déardaoin",
      "Dé hAoine",
      "Dé Sathairn",
      "Dé Domhnaigh",
   });

   protected private constant short_week_day_names=
   ({
      "Lua","Mai","Céa","Déa","Aoi","Sat", "Dom",
   });

   protected void create() { SETUPSTUFF2; }
}


// source: anonymous unix locale file

constant cEU=cBASQUE; // Basque (Spain)
constant cEUS=cBASQUE;
class cBASQUE
{
   inherit _ymd_base;

   protected private constant month_names=
   ({
      "urtarrila",
      "otsaila",
      "martxoa",
      "apirila",
      "maiatza",
      "ekaina",
      "uztaila",
      "abuztua",
      "iraila",
      "urria",
      "azaroa",
      "abendua",
   });

   protected private constant week_day_names=
   ({
      "astelehena",
      "asteartea",
      "asteazkena",
      "osteguna",
      "ostirala",
      "larunbata",
      "igandea",
   });

   protected void create() { SETUPSTUFF; }
}


// source: anonymous unix locale file

constant cNO=cNORWEGIAN; // Norwegian
constant cNOR=cNORWEGIAN;
class cNORWEGIAN
{
   inherit _ymd_base;

   protected private constant month_names=
   ({
      "januar",
      "februar",
      "mars",
      "april",
      "mai",
      "juni",
      "juli",
      "august",
      "september",
      "oktober",
      "november",
      "desember",
   });

   protected private constant week_day_names=
   ({
      "mandag",
      "tirsdag",
      "onsdag",
      "torsdag",
      "fredag",
      "lørdag",
      "søndag",
   });

   protected void create() { SETUPSTUFF; }
}


// source: anonymous unix locale file



constant cNL=cDUTCH; // Dutch
constant cNLD=cDUTCH;
class cDUTCH
{
   inherit _ymd_base;

   protected private constant month_names=
   ({
      "januari",
      "februari",
      "maart",
      "april",
      "mei",
      "juni",
      "juli",
      "augustus",
      "september",
      "oktober",
      "november",
      "december",
   });

   protected private constant week_day_names=
   ({
      "maandag",
      "dinsdag",
      "woensdag",
      "donderdag",
      "vrijdag",
      "zaterdag",
      "zondag",
   });

   protected void create() { SETUPSTUFF; }
}


// source: anonymous unix locale file

constant cPL=cPOLISH; // Polish
constant cPOL=cPOLISH;
class cPOLISH
{
   inherit _ymd_base;

   protected private constant month_names=
   ({
      "styczen",           // <s><t><y><c><z><e><n'>
      "luty",
      "marzec",
      "kwiecien",
      "maj",
      "czerwiec",
      "lipiec",
      "sierpien",
      "wrzesien",
      "pazdziernik",
      "listopad",
      "grudzien",
   });

   protected private constant week_day_names=
   ({
      "poniedzialek",      // <p><o><n><i><e><d><z><i><a><l/><e><k>
      "wtorek",
      "sroda",
      "czwartek",
      "piatek",
      "sobota",
      "niedziela",
   });

   protected void create() { SETUPSTUFF; }
}

class cPOLISH_UNICODE
{
   inherit _ymd_base;

   protected private constant month_names=
   ({
      "stycze\x0143",           // <s><t><y><c><z><e><n'>
      "luty",
      "marzec",
      "kwiecien",
      "maj",
      "czerwiec",
      "lipiec",
      "sierpien",
      "wrzesien",
      "pazdziernik",
      "listopad",
      "grudzien",
   });

   protected private constant week_day_names=
   ({
      "poniedzia\x0142""ek",      // <p><o><n><i><e><d><z><i><a><l/><e><k>
      "wtorek",
      "sroda",
      "czwartek",
      "piatek",
      "sobota",
      "niedziela",
   });

   protected void create() { SETUPSTUFF; }
}


// source: Cile Ekici (@ Roxen IS)

constant cTR=cTURKISH; // Turkish
constant cTUR=cTURKISH; // Turkish
class cTURKISH
{
   inherit _ymd_base;

   protected private constant month_names=
   ({
      "Ocak",
      "Subat",
      "Mart",
      "Nisan",
      "Mayis",
      "Haziran",
      "Temmuz",
      "Agustos",
      "Eylül",
      "Ekim",
      "Kasim",
      "Aralik",
   });

   protected private constant week_day_names=
   ({
      "Pazartesi",
      "Sali",              // <S><a><l><i.>
      "Çarsamba",
      "Persembe",
      "Cuma",
      "Cumartesi",
      "Pazar",
   });

   protected void create() { SETUPSTUFF; }
}

constant cTR_UNICODE=cTURKISH_UNICODE; // Turkish
constant cTUR_UNICODE=cTURKISH_UNICODE; // Turkish
class cTURKISH_UNICODE
{
   inherit _ymd_base;

   protected private constant month_names=
   ({
      "Ocak",
      "\015e""ubat",    // S-cedilla
      "Mart",
      "Nisan",
      "May\x0131""s",   // i-no-dot
      "Haziran",
      "Temmuz",
      "A\x01e5""ustos", // line over g
      "Eylül",
      "Ekim",
      "Kas\x0131""m",   // i-no-dot
      "Aral\x0131""k",  // i-no-dot
   });

   protected private constant week_day_names=
   ({
      "Pazartesi",
      "Sal\x0131",      // <S><a><l><i.> i without dot
      "Çarsamba",
      "Per\x015f""embe",// s-cedilla
      "Cuma",
      "Cumartesi",
      "Pazar",
   });

   protected void create() { SETUPSTUFF; }
}

// source: anonymous unix locale file



constant cDE=cGERMAN; // German
constant cDEU=cGERMAN;
class cGERMAN
{
   inherit _ymd_base;

   protected private constant month_names=
   ({
      "Januar",
      "Februar",
      "März",
      "April",
      "Mai",
      "Juni",
      "Juli",
      "August",
      "September",
      "Oktober",
      "November",
      "Dezember",
   });

   protected private constant week_day_names=
   ({
      "Montag",
      "Dienstag",
      "Mittwoch",
      "Donnerstag",
      "Freitag",
      "Samstag",
      "Sonntag",
   });

   protected void create() { SETUPSTUFF; }
}


// source: anonymous unix locale file

constant cLV=cLATVIAN; // Latvian
constant cLAV=cLATVIAN;
class cLATVIAN
{
   inherit _ymd_base;

   protected private constant month_names=
   ({
      "janvaris",          // <j><a><n><v><a-><r><i><s>
      "februaris",
      "marts",
      "aprilis",           // <a><p><r><i-><l><i><s>
      "maijs",
      "junijs",
      "julijs",
      "augusts",
      "septembris",
      "oktobris",
      "novembris",
      "decembris",
   });

   protected private constant week_day_names=
   ({
      "pirmdiena",
      "otrdiena",
      "tresdiena",
      "ceturtdiena",
      "piektdiena",
      "sestdiena",
      "svetdiena",         // <s><v><e-><t><d><i><e><n><a>
   });

   protected void create() { SETUPSTUFF; }
}

constant cLV_UNICODE=cLATVIAN_UNICODE;
constant cLAV_UNICODE=cLATVIAN_UNICODE;
class cLATVIAN_UNICODE
{
   inherit _ymd_base;

   protected private constant month_names=
   ({
      "janv\x0101""ris",          // <j><a><n><v><a-><r><i><s>
      "februaris",
      "marts",
      "apr\x012b""lis",           // <a><p><r><i-><l><i><s>
      "maijs",
      "junijs",
      "julijs",
      "augusts",
      "septembris",
      "oktobris",
      "novembris",
      "decembris",
   });

   protected private constant week_day_names=
   ({
      "pirmdiena",
      "otrdiena",
      "tresdiena",
      "ceturtdiena",
      "piektdiena",
      "sestdiena",
      "sv\x0113""tdiena",         // <s><v><e-><t><d><i><e><n><a>
   });

   protected void create() { SETUPSTUFF; }
}


// source: anonymous unix locale file

constant cFI=cFINNISH; // Finnish
constant cFIN=cFINNISH;
class cFINNISH
{
   inherit _ymd_base;

   protected private constant month_names=
   ({
      "tammikuu",
      "helmikuu",
      "maaliskuu",
      "huhtikuu",
      "toukokuu",
      "kesäkuu",
      "heinäkuu",
      "elokuu",
      "syyskuu",
      "lokakuu",
      "marraskuu",
      "joulukuu",
   });

   protected private constant week_day_names=
   ({
      "maanantai",
      "tiistai",
      "keskiviikko",
      "torstai",
      "perjantai",
      "lauantai",
      "sunnuntai",
   });

   protected void create() { SETUPSTUFF; }
}


// source: anonymous unix locale file

constant cLT=cLITHUANIAN; // Lithuanian
constant cLIT=cLITHUANIAN;
class cLITHUANIAN
{
   inherit _ymd_base;

   protected private constant month_names=
   ({
      "sausio",
      "vasario",
      "kovo",
      "balandzio",
      "geguzes",           // <g><e><g><u><z<><e.><s>
      "birzelio",
      "liepos",
      "rugpjucio",         // <r><u><g><p><j><u-><c<><i><o>
      "rugsejo",
      "spalio",
      "lapkricio",
      "gruodzio",
   });

   protected private constant week_day_names=
   ({
      "Pirmadienis",
      "Antradienis",
      "Treciadienis",
      "Ketvirtadienis",
      "Penktadienis",
      "Sestadienis",       // <S<><e><s<><t><a><d><i><e><n><i><s>
      "Sekmadienis",
   });

   protected void create() { SETUPSTUFF; }
}

class cLITHUANIAN_UNICODE
{
   inherit _ymd_base;

   protected private constant month_names=
   ({
      "sausio",
      "vasario",
      "kovo",
      "balandzio",
      "geguz\x0117""s",           // <g><e><g><u><z<><e.><s>
      "birzelio",
      "liepos",
      "rugpj\x016b\x010d""io",         // <r><u><g><p><j><u-><c<><i><o>
      "rugsejo",
      "spalio",
      "lapkricio",
      "gruodzio",
   });

   protected private constant week_day_names=
   ({
      "Pirmadienis",
      "Antradienis",
      "Treciadienis",
      "Ketvirtadienis",
      "Penktadienis",
      "\x0160""estadienis",       // <S<><e><s<><t><a><d><i><e><n><i><s>
      "Sekmadienis",
   });

   protected void create() { SETUPSTUFF; }
}


// source: anonymous unix locale file

constant cET=cESTONIAN; // Estonian
constant cEST=cESTONIAN;
class cESTONIAN
{
   inherit _ymd_base;

   protected constant month_names=
   ({
      "jaanuar",
      "veebruar",
      "märts",
      "aprill",
      "mai",
      "juuni",
      "juuli",
      "august",
      "september",
      "oktoober",
      "november",
      "detsember",
   });

   protected constant week_day_names=
   ({
      "esmaspäev",
      "teisipäev",
      "kolmapäev",
      "neljapäev",
      "reede",
      "laupäev",
      "pühapäev",          // <p><u:><h><a><p><a:><e><v>
   });

   protected void create() { SETUPSTUFF; }
}

constant cGL=cGALICIAN; // Galician (Spain)
constant cGLG=cGALICIAN;
class cGALICIAN
{
   inherit _ymd_base;

   protected private constant month_names=
   ({
      "Xaneiro",
      "Febreiro",
      "Marzo",
      "Abril",
      "Maio",
      "Xuño",
      "Xullo",
      "Agosto",
      "Setembro",
      "Outubro",
      "Novembro",
      "Decembro",
   });

   protected private constant week_day_names=
   ({
      "Luns",
      "Martes",
      "Mércores",
      "Xoves",
      "Venres",
      "Sabado",
      "Domingo",
   });

   protected void create() { SETUPSTUFF; }
}

constant cID=cINDONESIAN;
class cINDONESIAN
{
   inherit _ymd_base;

   protected private constant month_names=
   ({
      "Januari",
      "Pebruari",
      "Maret",
      "April",
      "Mei",
      "Juni",
      "Juli",
      "Agustus",
      "September",
      "Oktober",
      "November",
      "Desember",
   });

   protected private constant week_day_names=
   ({
      "Senin",
      "Selasa",
      "Rabu",
      "Kamis",
      "Jumat",
      "Sabtu",
      "Minggu",
   });

   protected void create() { SETUPSTUFF; }
}

constant cFR=cFRENCH; // French
constant cFRA=cFRENCH;
class cFRENCH
{
   inherit _ymd_base;

   protected private constant month_names=
   ({
      "janvier",
      "février",
      "mars",
      "avril",
      "mai",
      "juin",
      "juillet",
      "aoû",
      "septembre",
      "octobre",
      "novembre",
      "décembre",
   });

   protected private constant week_day_names=
   ({
      "lundi",
      "mardi",
      "mercredi",
      "jeudi",
      "vendredi",
      "samedi",
      "dimanche",
   });

   protected void create() { SETUPSTUFF; }
}

constant cIT=cITALIAN; // Italian
constant cITA=cITALIAN;
class cITALIAN
{
   inherit _ymd_base;

   protected private constant month_names=
   ({
      "gennaio",
      "febbraio",
      "marzo",
      "aprile",
      "maggio",
      "giugno",
      "luglio",
      "agosto",
      "settembre",
      "ottobre",
      "novembre",
      "dicembre",
   });

   protected private constant week_day_names=
   ({
      "lunedi",    // swizz italian: "lunedì" - should I care?
      "martedi",
      "mercoledi",
      "giovedi",
      "venerdi",
      "sabato",
      "domenica",
   });

   protected void create() { SETUPSTUFF; }
}

constant cCA=cCATALAN; // Catalan (Catalonia)
constant cCAT=cCATALAN;
class cCATALAN
{
   inherit _ymd_base;

   protected private constant month_names=
   ({
      "gener",
      "febrer",
      "març",
      "abril",
      "maig",
      "juny",
      "juliol",
      "agost",
      "setembre",
      "octubre",
      "novembre",
      "desembre",
   });

   protected private constant week_day_names=
   ({
      "dilluns",
      "dimarts",
      "dimecres",
      "dijous",
      "divendres",
      "dissabte",
      "diumenge",
   });

   protected void create() { SETUPSTUFF; }
}

constant cSL=cSLOVENIAN; // Slovenian
constant cSLV=cSLOVENIAN;
class cSLOVENIAN
{
   inherit _ymd_base;

   protected constant month_names=
   ({
      "januar",
      "februar",
      "marec",
      "april",
      "maj",
      "juni",
      "juli",
      "avgust",
      "september",
      "oktober",
      "november",
      "december",
   });

   protected constant week_day_names=
   ({
      "ponedeljek",
      "torek",
      "sreda",
      "cetrtek",    // <c<><e><t><r><t><e><k>
      "petek",
      "sobota",
      "nedelja",
   });

   protected void create() { SETUPSTUFF; }
}

class cSLOVENIAN_UNICODE
{
   inherit cSLOVENIAN;

   protected constant week_day_names=
   ({
      "ponedeljek",
      "torek",
      "sreda",
      "\x010d""etrtek",    // <c<><e><t><r><t><e><k>
      "petek",
      "sobota",
      "nedelja",
   });

   protected void create() { SETUPSTUFF; }
}

constant cFO=cFAROESE; // Faroese
constant cFAO=cFAROESE;
class cFAROESE
{
   inherit _ymd_base;

   protected private constant month_names=
   ({
      "januar",
      "februar",
      "mars",
      "april",
      "mai",
      "juni",
      "juli",
      "august",
      "september",
      "oktober",
      "november",
      "desember",
   });

   protected private constant week_day_names=
   ({
      "manadagur",
      "týsdagur",
      "mikudagur",
      "hosdagur",
      "friggjadagur",
      "leygardagur",
      "sunnudagur",
   });

   protected void create() { SETUPSTUFF; }
}

constant cRO=cROMANIAN; // Romanian
constant cRON=cROMANIAN;
class cROMANIAN
{
   inherit _ymd_base;

   protected constant month_names=
   ({
      "Ianuarie",
      "Februarie",
      "Martie",
      "Aprilie",
      "Mai",
      "Iunie",
      "Iulie",
      "August",
      "Septembrie",
      "Octombrie",
      "Noiembrie",
      "Decembrie",
   });

   protected constant week_day_names=
   ({
      "Luni",
      "Marti",             // <M><A><R><T,><I>
      "Miercuri",
      "Joi",
      "Vineri",
      "Simbata",                // <S><I/>><M><B><A(><T><A(>
      "Duminica",          // <D><U><M><I><N><I><C><A(>
   });

   protected void create() { SETUPSTUFF; }
}

class cROMANIAN_UNICODE
{
   inherit cROMANIAN;

   protected constant week_day_names=
   ({
      "Luni",
      "Mar\x0163""i",             // <M><A><R><T,><I>
      "Miercuri",
      "Joi",
      "Vineri",
      "Sîmb\x0103""t\x0103",                // <S><I/>><M><B><A(><T><A(>
      "Duminic\x0103",          // <D><U><M><I><N><I><C><A(>
   });

   protected void create() { SETUPSTUFF; }
}

constant cHR=cCROATIAN; // Croatian
constant cHRV=cCROATIAN; // Croatian
class cCROATIAN
{
   inherit _ymd_base;

   protected private constant month_names=
   ({
      "Sijecanj",          // <S><i><j><e><c<><a><n><j>
      "Veljaca",           // <V><e><l><j><a><c<><a>
      "Ozujak",            // <O><z<><u><j><a><k>
      "Travanj",
      "Svibanj",
      "Lipanj",
      "Srpanj",
      "Kolovoz",
      "Rujan",
      "Listopad",
      "Studeni",
      "Prosinac",
   });

   protected private constant week_day_names=
   ({
      "Ponedjeljak",
      "Utorak",
      "Srijeda",
      "Cetvrtak",          // <C<><e><t><v><r><t><a><k>
      "Petak",
      "Subota",
      "Nedjelja",
   });

   protected void create() { SETUPSTUFF; }
}

class cCROATIAN_UNICODE
{
   inherit _ymd_base;

   protected private constant month_names=
   ({
      "Sije\415anj",
      "Velja\415a",
      "O\576ujak",
      "Travanj",
      "Svibanj",
      "Lipanj",
      "Srpanj",
      "Kolovoz",
      "Rujan",
      "Listopad",
      "Studeni",
      "Prosinac",
   });

   protected private constant week_day_names=
   ({
      "Ponedjeljak",
      "Utorak",
      "Srijeda",
      "\414etvrtak",
      "Petak",
      "Subota",
      "Nedjelja",
   });

   protected void create() { SETUPSTUFF; }
}

constant cDA=cDANISH; // Danish
constant cDAN=cDANISH;
class cDANISH
{
   inherit _ymd_base;

   protected private constant month_names=
   ({
      "januar",
      "februar",
      "marts",
      "april",
      "maj",
      "juni",
      "juli",
      "august",
      "september",
      "oktober",
      "november",
      "december",
   });

   protected private constant week_day_names=
   ({
      "mandag",
      "tirsdag",
      "onsdag",
      "torsdag",
      "fredag",
      "lørdag",
      "søndag",
   });

   protected mapping events_translate=
   ([
      "2nd day of Christmas"                :"2. juledag",
      "Ascension"                           :"Kristi himmelfart",
      "Birthday of Queen Margrethe II"      :"Dronning Margrethes fødselsdag",
      "Carnival"                            :"Fastelavn",
      "Christmas Day"                       :"1. juledag",
      "Christmas Eve"                       :"Juleaften",
      "Constitution Day"                    :"Grundlovsdag",
      "Easter Monday"                       :"2. påskedag",
      "Easter"                              :"Påske",
      "Good Friday"                         :"Langfredag",
      "Great Prayer Day"                    :"Store bededag",
      "Holy Thursday"                       :"Skærtorsdag",
      "Labor Day"                           :"1. Maj",
      "New Year's Day"                      :"Nytårsdag",
      "New Year's Eve"                      :"Nytårsaften",
      "Palm Sunday"                         :"Palme søndag",
      "Pentecost Monday"                    :"2. Pinsedag",
      "Pentecost"                           :"Pinsedag",
      "Prince Fredrik's Birthday"           :"Kronprins Fredriks fødselsdag",
      "Epiphany"                            :"Hellig trekongers dag",
      "Epiphany Eve"                        :"Hellig trekongers aften",
   ]);

   protected void create() { SETUPSTUFF; }
}

constant cSR=cSERBIAN; // Serbian (Yugoslavia)
constant cSRP=cSERBIAN;
class cSERBIAN
{
   inherit _ymd_base;

   protected constant month_names=
   ({
      "januar",
      "februar",
      "mart",
      "april",
      "maj",
      "jun",
      "jul",
      "avgust",
      "septembar",
      "oktobar",
      "novembar",
      "decembar",
   });

   protected constant week_day_names=
   ({
      "ponedeljak",
      "utorak",
      "sreda",
      "cetvrtak",
      "petak",
      "subota",
      "nedelja",
   });

   protected void create() { SETUPSTUFF; }
}


class cSERBIAN_UNICODE
{
   inherit cSERBIAN;

   protected constant week_day_names=
   ({
      "ponedeljak",
      "utorak",
      "sreda",
      "\415etvrtak",
      "petak",
      "subota",
      "nedelja",
   });

   protected void create() { SETUPSTUFF; }
}


constant cEL=cGREEK_UNICODE; //Greek Ellinika
constant cGR=cGREEK_UNICODE;
class cGREEK_UNICODE
{
   inherit _ymd_base;

   private constant month_names=
   ({
     "\u0399\u03b1\u03bd\u03bf\u03c5\u03ac\u03c1\u03b9\u03bf\u03c2",
     "\u03a6\u03b5\u03b2\u03c1\u03bf\u03c5\u03ac\u03c1\u03b9\u03bf\u03c2",
     "\u039c\u03ac\u03c1\u03c4\u03b9\u03bf\u03c2",
     "\u0391\u03c0\u03c1\u03af\u03bb\u03b9\u03bf\u03c2",
     "\u039c\u03ac\u03b9\u03bf\u03c2",
     "\u0399\u03bf\u03cd\u03bd\u03b9\u03bf\u03c2",
     "\u0399\u03bf\u03cd\u03bb\u03b9\u03bf\u03c2",
     "\u0391\u03cd\u03b3\u03bf\u03c5\u03c3\u03c4\u03bf\u03c2",
     "\u03a3\u03b5\u03c0\u03c4\u03ad\u03bc\u03b2\u03c1\u03b9\u03bf\u03c2",
     "\u039f\u03ba\u03c4\u03ce\u03b2\u03c1\u03b9\u03bf\u03c2",
     "\u039d\u03bf\u03ad\u03bc\u03b2\u03c1\u03b9\u03bf\u03c2",
     "\u0394\u03b5\u03ba\u03ad\u03bc\u03b2\u03c1\u03b9\u03bf\u03c2",
   });

   private constant week_day_names=
   ({
     "\u0394\u03b5\u03c5\u03c4\u03ad\u03c1\u03b1",
     "\u03a4\u03c1\u03af\u03c4\u03b7",
     "\u03a4\u03b5\u03c4\u03ac\u03c1\u03c4\u03b7",
     "\u03a0\u03ad\u03bc\u03c0\u03c4\u03b7",
     "\u03a0\u03b1\u03c1\u03b1\u03c3\u03ba\u03b5\u03c5\u03ae",
     "\u03a3\u03ac\u03b2\u03b2\u03b1\u03c4\u03bf",
     "\u039a\u03c5\u03c1\u03b9\u03b1\u03ba\u03ae",
   });

   protected void create() { SETUPSTUFF; }
}
