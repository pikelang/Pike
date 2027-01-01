#charset utf-8

string|zero get_url_data(string url, void|int timeout_seconds)
{
  // The synchronous HTTP helper can wait indefinitely for response headers.
  if (!timeout_seconds) timeout_seconds = 60;
  string|zero data;
  string|zero failure;
  string target = url;
  int done, redirects;
  mixed timeout_id;
  Protocols.HTTP.Query query;
  function fetch;

  fetch = lambda() {
    query = Protocols.HTTP.Query();
    query->timeout = timeout_seconds;
    query->data_timeout = timeout_seconds;
    query->set_callbacks(lambda(Protocols.HTTP.Query response) {
      if (response->status / 100 == 3 && response->headers->location) {
        if (redirects++ >= 5) {
          failure = "too many redirects";
          done = 1;
          return;
        }
        target = (string)Standards.URI(response->headers->location, target);
        response->close();
        fetch();
      } else if (response->status / 100 == 2) {
        response->timed_async_fetch(lambda(Protocols.HTTP.Query completed) {
          data = completed->data();
          done = 1;
        }, lambda(Protocols.HTTP.Query failed) {
          failure = "response body timed out or failed";
          done = 1;
        });
      } else {
        failure = sprintf("HTTP status %d", response->status);
        done = 1;
      }
    }, lambda(Protocols.HTTP.Query failed) {
      failure = "connection timed out or failed";
      done = 1;
    });
    Protocols.HTTP.do_async_method("GET", target, UNDEFINED,
                                   (["User-Agent": "Pike-Release-Checks/1.0"]),
                                   query);
  };

  mixed err = catch {
    timeout_id = call_out(lambda() {
      failure = sprintf("timed out after %d seconds", timeout_seconds);
      done = 1;
    }, timeout_seconds);
    fetch();
    while (!done) Pike.DefaultBackend();
  };
  if (timeout_id) remove_call_out(timeout_id);
  if (query) query->close();
  if (err || failure || zero_type(data)) {
    write("Failed to get network data for %s: %s\n", url,
          err ? master()->describe_error(err) :
          failure || "empty response");
    return UNDEFINED;
  }
  return data;
}

// Ok, so this test is stupid
int test_constants() {
  int consts = sizeof(all_constants());
  int allocated;
  sscanf(Stdio.read_file("src/constants.c"), "%*sallocate_mapping(%d)",
			 allocated);
  // Add an extra margin of 5% when RTL-debug.
  int debug_margin = Pike.get_runtime_info()->rtl_debug * 5;
#if defined(__NT__) || defined(__amigaos__)
  // Add some extra margin for non-POSIX OSes.
  // These typically lack several efuns (like eg getpwnam() et al).
  debug_margin += 10;
#endif
  // Aim for 10% overallocation to allow for adding of a few extra constants
  // without penalty.
  if(allocated < consts*(105 - debug_margin)/100) {
    // Overallocating by less than 5%.
    write("Consider increasing the size of the builtin_constants mapping "
	  "to %d entries (currently %d/%d).\n", consts*110/100, allocated,
	  consts);
    return 1;
  } else if (allocated > consts*(115 + debug_margin)/100) {
    // Overallocating by more than 15% seems excessive.
    write("Consider decreasing the size of the builtin_constants mapping "
	  "to %d entries (currently %d).\n", consts*110/100, allocated);
    return 1;
  }
  return 0;
}

int test_copyright() {
  if(Stdio.read_file("COPYRIGHT") !=
     string_to_utf8(Tools.Legal.Copyright.get_text())) {
    write("COPYRIGHT needs to be updated.\n");
    return 1;
  }
  return 0;
}

int test_copying() {
  if(Stdio.read_file("COPYING")!=Tools.Legal.License.get_text()) {
    write("COPYING needs to be updated.\n");
    return 1;
  }
  return 0;
}

protected int test_year(string str, string match, string err)
{
  int y;
  sscanf(str, match, y);
  if(gmtime(time())->year+1900 != y) {
    write("The year in the copyright message in %s\nneeds an update.\n", err);
    return 1;
  }
  return 0;
}

int test_master_year() {
  return test_year( Stdio.read_file("lib/master.pike.in"),
                    "%*s 1994-%d Link\\u00f6ping", "master.pike.in");
}

int test_install_year() {
  return test_year( Stdio.read_file("bin/install.pike"),
                    "%*s 1994-%d IDA", "install.pike");
}

int test_legal_year() {
  return test_year( Tools.Legal.Copyright.get_latest_pike(),
                    "%*s 2002-%d,", "Tools.Legal.Copyright");
}

int test_charset_table(string t) {
  array names;
  foreach( Stdio.read_file("src/modules/_Charset/"+t)/"\n", string line ) {
    if( !names ) {
      if( has_value(line, "charset_map") )
        names = ({});
      continue;
    }
    if( sscanf(line, "  { \"%s\", ", string name) )
      names += ({ name });
  }

  constant path = "lib/modules/Charset.pmod/module.pmod";
  string code = Stdio.read_file(path);
  if(!code)
  {
    write("Can't load %O\n", path);
    return 1;
  }
  sscanf(code, "%*sstring|zero normalize(%s return out;\n}", code);
  code = "string normalize("+code+" return out;\n}\n";
  function normalize = compile_string(code)()->normalize;

  int status = 0;

  foreach(names, string name)
    if(name!=normalize(name)) {
      write("%O is not correctly normalized into %O in %s.\n",
	    name, normalize(name), t);
      status = 1;
    }

  if( !equal(names, sort(copy_value(names))) ) {
    write("Incorrect sorting order in %s.\n", t);
    foreach( sort(copy_value(names)); int i; string name)
      if( name != names[i] )
      {
        write("Problem begins at %O, should be %O\n", names[i], name);
        break;
      }
    status = 1;
  }

  return status;
}

int test_unicode() {
  string readme =
    get_url_data("https://www.unicode.org/Public/UNIDATA/ReadMe.txt");
  if (!readme) {
    write("Skipping UnicodeData.txt check due to missing info.\n");
    return 0;
  }
  int a,b,c;
  sscanf(lower_case(readme), "%*sversion %d.%d.%d", a,b,c);
  int x,y,z;
  sscanf(Stdio.read_file("src/UnicodeData-ReadMe.txt"),
         "%*sVersion %d.%d.%d", x,y,z);
  if( a!=x || b!=y || c!=z ) {
    write("Unicode database (%d.%d.%d) behind unicode.org (%d.%d.%d).\n", x,y,z,a,b,c);
    return 1;
  }
  return 0;
}

int test_tzdata() {
  string timezones_html = get_url_data("https://www.iana.org/time-zones");
  if (!timezones_html) {
    write("Skipping timezone check due to missing info.\n");
    return 0;
  }
  string|zero found_version;
  string|zero found_date;
  // The latest release links to a versioned page and has a machine-readable
  // date. Let the HTML parser handle quoted and unquoted attributes.
  string release_path = "/time-zones/releases/";
  Parser.HTML()->add_container("a",
    lambda(Parser.HTML parser, mapping(string:string) attr, string content) {
      string href = attr->href;
      if (!found_version && href && has_prefix(href, release_path) &&
          sizeof(href) > sizeof(release_path)) {
        Parser.HTML()->add_tag("time",
          lambda(Parser.HTML parser, mapping(string:string) attr) {
            if (attr->datetime && !found_date) {
              found_version = href[sizeof(release_path)..];
              found_date = attr->datetime;
            }
            return ({});
          })->finish(content);
      }
      return ({});
    })->finish(timezones_html);

  if (!found_version && !found_date) {
    string|zero found_div;
    // This worked when 2026b was the latest,
    foreach((timezones_html/"<div id=")[1..], string div_id) {
      if (has_prefix(div_id[1..], "timezone_version")) {
        found_div = ((div_id/"</div>")[0]/">")[1..] * ">";
      }
    }
    if (found_div) {
      foreach((found_div/"<span id=")[1..], string span_id) {
        if (has_prefix(span_id[1..], "version")) {
          found_version = ((span_id/"</span>")[0]/">")[1..] * ">";
        }
        if (has_prefix(span_id[1..], "date")) {
          found_date = ((span_id/"</span>")[0]/">")[1..] * ">";
        }
      }
    }
  }
  if (!found_version || !found_date) {
    write("Failed to find latest tzdata version and date.\n");
    return 1;
  }

  string pike_tzdata_version =
    String.trim(Stdio.read_file("lib/modules/Calendar.pmod/"
                                "tzdata/version"));
  if (pike_tzdata_version != found_version) {
    write("Calendar tzdata version %s is outdated. Latest: %s %s\n",
          pike_tzdata_version, found_version, found_date);
    write("Get new tzdata files from https://www.iana.org/time-zones\n");
    return 1;
  }
  return 0;
}

// Checks that don't need network access.
int test_timezones() {
  string dir = "lib/modules/Calendar.pmod/";
  int status = 0;

  string tzdata_version = String.trim(Stdio.read_file(dir + "tzdata/version"));
  sscanf(Stdio.read_file(dir + "timezones.txt") || "",
         "%*s\n# Version: %s\n", string version);
  if (version != tzdata_version) {
    write("Calendar timezones.txt is made from tzdata version %s, not %s.\n",
          version || "unknown", tzdata_version);
    write("Run tools/calendar/mkrules.pike and mkexpert.pike.\n");
    status = 1;
  }

  // Calendar uses the database in the system if it is newer.
  sscanf(Stdio.read_file(dir + "constants.h"),
         "%*s#define SYSTEM_TZDATA \"%s\"", string system_file);
  if (!system_file) {
    write("Failed to find SYSTEM_TZDATA in Calendar constants.h.\n");
    return 1;
  }
  sscanf(Stdio.read_file(system_file) || "", "# version %[0-9a-z]",
         string system_version);
  if (!system_version)
    write("Skipping system tzdata check, no version found in %s.\n",
          system_file);
  else if (system_version > (version || "")) {
    write("Calendar timezones.txt version %s is older than %s in %s.\n",
          version || "unknown", system_version, system_file);
    write("Get new tzdata files from https://www.iana.org/time-zones\n");
    status = 1;
  }
  return status;
}

int test_realpike() {
  int status = 0;

  // bin and tools shouldn't really be #pike-ified, since they
  // should run with the pike it is bundled with.
  foreach( ({ "lib", /* "bin", "tools" */ }), string dir)
    foreach(Filesystem.Traversion(dir); string path; string file)
      if(has_suffix(file, ".pike") || has_suffix(file, ".pmod"))
      {
        string f = Stdio.read_file(path+file);
        if(!f) { write("Unable to read %O\n", path+file); continue; }
        if(!has_value(f,"#pike")) {
	  write("%s%s is missing a #pike directive.\n", path,file);
          status = 1;
	}
      }
  foreach(Filesystem.Traversion("src"); string path; string file)
    if(file=="module.pmod.in" &&
       !has_value(Stdio.read_file(path+file),"#pike")) {
      write("%s%s is missing a #pike directive.\n", path,file);
      status = 1;
    }
  return status;
}

array(int) read_version() {
  array r = array_sscanf(Stdio.read_file("src/version.h"),
			 "%*sPIKE_MAJOR_VERSION %d%*s"
			 "PIKE_MINOR_VERSION %d%*s"
			 "PIKE_BUILD_VERSION %d");
  if(!r || sizeof(r)!=3)
    error("Couldn't parse version.h\n");
  return r;
}

void assert_version() {
  array v = read_version();
  if( v[0]!=__REAL_MAJOR__ || v[1]!=__REAL_MINOR__ || v[2]!=__REAL_BUILD__ ) {
    write("You must be running the Pike you want to test.\n");
    write("Checking Pike %d.%d.%d with runtime Pike %d.%d.%d.\n",
          v[0], v[1], v[2], __REAL_MAJOR__, __REAL_MINOR__, __REAL_BUILD__);
    exit(1);
  }

  write("\nRelease checks for "+version()+"\n\n");
}

int test_version() {
  int status=0;
  array v = read_version();
  array t = array_sscanf(Stdio.read_file("ANNOUNCE"),
			 "%*sPIKE %d.%d ANNOUNCEMENT");

  if(t[0]!=v[0] || t[1]!=v[1]) {
    write("Wrong Pike version in ANNOUNCE.\n");
    status = 1;
  }

  t = array_sscanf(Stdio.read_file("man/pike.1"),
		   "%*s.nr mj %d%*s.nr mn %d");
  if(t[0]!=v[0] || t[1]!=v[1]) {
    write("Wrong Pike version in man/pike.1.\n");
    status = 1;
  }
  return status;
}

int test_fncases(void|string dir) {
  int failures = 0;
  dir = dir||".";
  array d = sort(get_dir(dir));
  mapping(string:string) d2 = ([]);
  foreach(d, string fn) {
    if (string found = d2[lower_case(fn)] ) {
      write("%O with different case (%O) in %O.\n", fn, found, dir);
      failures++;
    }
    if( Stdio.is_dir(dir+"/"+fn) )
      failures += test_fncases(dir+"/"+fn);
    d2[lower_case(fn)] = fn;
  }
  return failures;
}

// Rationale: The DEBUG symbol should be reserved for user code.
int test_generic_debug(string dir)
{
  int failures = 0;
  foreach(get_dir(dir), string fn) {
    string p = dir + "/" + fn;
    if (Stdio.is_dir(p))
      test_generic_debug(p);
    else if (has_suffix(p, ".pike") || has_suffix(p, ".pmod")) {
      string data = Stdio.read_bytes(p);
      if (cpp("#define DEBUG\n" + data, p) !=
          cpp("#undef DEBUG\n" + data, p)) {
	write("%O has a dependency on the DEBUG symbol being defined.\n", p);
        failures++;
      }
    }
  }
  return failures;
}

int test_manifest()
{
  mapping entries = ([]);

  string section;
  array files = ({});
  string description = "";

  int failures = 0;

  void record()
  {
    if( sizeof(description) )
    {
      foreach(files, string file)
      {
        if( !has_value(file, "(autogenerated)") )
          entries[section][file] = description;
      }
      files = ({});
      description = "";
    }
  }

  foreach(Stdio.File("src/MANIFEST")->line_iterator(); int no; string line)
  {
    string pad;
    sscanf(line, "%[ ]%s", pad, line);
    switch(sizeof(pad))
    {
    case 0:
      if( line=="" ) break;

      record();

      section = line;
      if( entries[section] ) {
        write("Section %O repeated in MANIFEST line %d.\n", section, no);
        failures++;
      }
      entries[section] = ([]);
      break;
    case 2:
      string file = line;
      sscanf(file, "%s/", file);

      if( !section ) {
        write("File without section in MANIFEST line %d.\n", no);
        failures++;
        break;
      }
      if( entries[section][file] || has_value(files, file) ) {
        write("File %O repeated in MANIFEST line %d.\n", file, no);
        failures++;
      }
      record();
      files += ({ file });
      break;
    case 4:
      if( !section || !file ) {
        write("Description without file/section in MANIFEST line %d.\n", no);
        failures++;
        break;
      }
      description += line + "\n";
      break;
    default:
      write("Wrong indentation in MANIFEST line %d.\n", no);
      failures++;
      break;
    }
  }
  record();

  // NB: Dists do not contain .gitignore files.
  if (Stdio.exist("src/.gitignore")) {
    mapping all = ([
      ".gitignore" : "ignored",
    ]);
    foreach(Stdio.File("src/.gitignore")->line_iterator();; string line) {
      // FIXME: This does not handle globs.
      all[line[1..]] = "ignored";
    }
    foreach(entries;; mapping files)
    {
      all += files;
      foreach(files; string file; string desc)
      {
        if( !Stdio.exist(combine_path("src",file)) ) {
          write("Reference missing file %O.\n", file);
          failures++;
        }
      }
    }
    foreach(get_dir("src");; string file)
    {
      if( (< '~', '#' >)[file[-1]] ) continue;
      if( !all[file] )
      {
        write("File %O not described in MANIFEST.\n", file);
        failures++;
      }
    }
  } else {
    write("Skipping missing files in MANIFEST check.\n");
  }

  return failures;
}

int main(int args)
{
  if(args>1) {
    write("This program checks various aspects of the Pike tree\n"
	  "before a release.\n");
    exit(0);
  }
  cd(combine_path(__FILE__,"../.."));

  assert_version();

  int failures;
  failures += test_manifest();

  failures += test_constants();
  failures += test_copyright();
  failures += test_copying();
  failures += test_master_year();
  failures += test_install_year();
  failures += test_charset_table("tables.c");
  failures += test_charset_table("misc.c");
  failures += test_unicode();
  // FIXME: Test that the lower/upper_case() testsuite checks
  //        all the code points in case_info.h.
  failures += test_tzdata();
  failures += test_timezones();
  failures += test_realpike();
  failures += test_version();
  failures += test_generic_debug("lib/modules");

  failures += test_fncases("src");
  failures += test_fncases("lib");
  failures += test_fncases("bin");
  failures += test_fncases("man");
  failures += test_fncases("tools");
  failures += test_fncases("packaging");
  /* failures += */ test_fncases("refdoc");

  return failures;
}
