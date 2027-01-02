/*
 * AutoDoc mk II extraction script.
 *
 * Henrik Grubbström 2001-01-08
 */

#pike __REAL_VERSION__

constant description = "Extracts autodoc from Pike or C code.";

//! Standalone program for extracting autodoc from Pike or C code.
//!
//! Run @tt{pike -x extract_autodoc --help@} for the options.
//!
//! @note
//!   When a source directory is extracted, files from earlier runs in the
//!   build directory are deleted if their source file is gone. Only files
//!   with a @tt{.stamp@} file next to them, which is created together with
//!   the extracted file, are deleted.

string imgsrc;
string imgdir;

Tools.AutoDoc.Flags flags = Tools.AutoDoc.FLAG_NORMAL;

int verbosity = Tools.AutoDoc.FLAG_NORMAL;

int source_timestamp;

int num_updated_files;

// See the BMML rewriter further below about these values.
// Not that there is both a start and an end sentinel.
constant bmml_invalidation_times = ({
  0, 855275859, 855644314, 855648534, 855725630, 857038037, 0x7fffffff,
});

int bmml_invalidate_before;
int bmml_invalidate_after;

int main(int n, array(string) args)
{
  string srcdir, builddir;
  array(string) root = ({"predef::"});

  int return_count;

  array(array) opts;
  mixed opt_err = catch {
    opts = Getopt.find_all_options(args, ({
    ({ "srcdir",     Getopt.HAS_ARG,      "--srcdir" }),
    ({ "imgsrc",     Getopt.HAS_ARG,      "--imgsrc" }),
    ({ "builddir",   Getopt.HAS_ARG,      "--builddir" }),
    ({ "imgdir",     Getopt.HAS_ARG,      "--imgdir" }),
    ({ "root",       Getopt.HAS_ARG,      "--root" }),
    ({ "compat",     Getopt.NO_ARG,       "--compat" }),
    ({ "count",      Getopt.NO_ARG,       "--count" }),
    ({ "timestamp",  Getopt.HAS_ARG,      "--source-timestamp" }),
    ({ "no-dynamic", Getopt.NO_ARG,       "--no-dynamic" }),
    ({ "keep-going", Getopt.NO_ARG,       "--keep-going" }),
    ({ "verbose",    Getopt.NO_ARG,       "-v,--verbose"/"," }),
    ({ "quiet",      Getopt.NO_ARG,       "-q,--quiet"/"," }),
    ({ "help",       Getopt.NO_ARG,       "-h,--help"/"," }) }), 0, 1);
    // Fails if there are any unknown options.
    args = Getopt.get_args(args, 0, 1)[1..];
  };
  if (opt_err) {
    werror(describe_error(opt_err));
    return 1;
  }

  foreach(opts, array opt)
    switch(opt[0])
    {
    case "srcdir":
      srcdir = combine_path(getcwd(), opt[1]);
      if(srcdir[-1]!='/') srcdir += "/";
      break;
    case "imgsrc":
      imgsrc = combine_path(getcwd(), opt[1]);
      break;
    case "builddir":
      builddir = combine_path(getcwd(), opt[1]);
      if(builddir[-1]!='/') builddir += "/";
      break;
    case "imgdir":
      imgdir = combine_path(getcwd(), opt[1]);
      if(imgdir[-1]!='/') imgdir += "/";
      break;
    case "compat":
      flags |= Tools.AutoDoc.FLAG_COMPAT;
      break;
    case "count":
      return_count = 1;
      break;
    case "no-dynamic":
      flags |= Tools.AutoDoc.FLAG_NO_DYNAMIC;
      break;
    case "keep-going":
      flags |= Tools.AutoDoc.FLAG_KEEP_GOING;
      break;
    case "root":
      root = opt[1]/".";
      break;
    case "quiet":
      flags = (flags & ~Tools.AutoDoc.FLAG_VERB_MASK)|Tools.AutoDoc.FLAG_QUIET;
      break;
    case "verbose":
      verbosity = flags & Tools.AutoDoc.FLAG_VERB_MASK;
      if (verbosity < Tools.AutoDoc.FLAG_DEBUG) verbosity++;
      flags = (flags & ~Tools.AutoDoc.FLAG_VERB_MASK)|verbosity;
      break;
    case "timestamp":
      // This is currently only used by the BMML handler.
      // It's used to convert /precompiled/foo module-references
      // to their corresponding module name as of this timestamp.
      source_timestamp = (int)opt[1];

      for (int i = sizeof(bmml_invalidation_times); i--;) {
	if (bmml_invalidation_times[i] < source_timestamp) {
	  bmml_invalidate_before = bmml_invalidation_times[i];
	  bmml_invalidate_after = bmml_invalidation_times[i+1];
	  break;
	}
      }
      break;
    case "help":
      write(#"Usage:
  pike -x extract_autodoc [options] --srcdir=<dir> --builddir=<dir>
  pike -x extract_autodoc [options] [--builddir=<dir>] <file> ...

Extracts the documentation in a source tree, or in some files, to XML.

  --srcdir=<dir>     Extract everything in the directory and the directories
                     below it. .cmod files there are precompiled to .c.
  --builddir=<dir>   Where to put the result. With --srcdir, extracted files
                     there whose source file is gone are deleted. With a list
                     of files, the default is the current directory.
  --imgsrc=<dir>     Where to find images that are used by the documentation.
  --imgdir=<dir>     Where to put images.
  --root=<module>    The module that the source is in.
  --source-timestamp=<time>
                     The time of the source, as seconds since 1970.
  --compat           Accept documentation in old versions of Pike.
  --no-dynamic       Leave out line numbers, versions and times.
  --count            Exit with the number of updated files.
  --keep-going       Continue after errors.
  -v, --verbose      Print more. Can be repeated.
  -q, --quiet        Only print errors.
  -h, --help         Print this help.
");
      return 0;
    }

  verbosity = flags & Tools.AutoDoc.FLAG_VERB_MASK;

  if(srcdir) {
    if (!builddir) {
      werror("--srcdir requires --builddir.\n");
      return 1;
    }
    if (sizeof(args)) {
      werror("--srcdir can't be combined with files.\n");
      return 1;
    }
    // The directories vary between the versions in a compat extraction.
    if (!Stdio.is_dir(srcdir) && !(flags & Tools.AutoDoc.FLAG_COMPAT)) {
      werror("Could not find directory %O.\n", srcdir);
      return 1;
    }
    if (!Stdio.mkdirhier(builddir)) {
      werror("Could not create directory %O.\n", builddir);
      return 1;
    }
    recurse(srcdir, builddir, 0, root);
  } else if(sizeof(args)) {
    if (!builddir) builddir = "./";
    foreach(args, string fn)
    {
      Stdio.Stat stat = file_stat(fn);
      Stdio.Stat dstat = file_stat(builddir+fn+".xml");

      // Build the xml file if it doesn't exist, if it is older than the
      // source file, or if the root has changed since the previous build.
      if(!dstat || dstat->mtime <= stat->mtime) {
        string res = extract(fn, imgdir, builddir, root);

        if(!res) {
	  if (flags & Tools.AutoDoc.FLAG_KEEP_GOING) continue;
	  exit(1);
	}

	num_updated_files++;

	if (sizeof(res) && (res != "\n")) {
	  // Validate the extracted XML.
	  mixed err = catch {
	      Parser.XML.Tree.simple_parse_input(res);
	    };
	  if (err) {
	    werror("Extractor generated broken XML for file %s:\n"
		   "%s",
		   builddir + fn + ".xml", describe_error(err));
	    rm(builddir+fn+".xml");
	    Stdio.write_file(builddir+fn+".brokenxml", res);
	    Stdio.write_file(builddir+fn+".xml.stamp",
			     (string)source_timestamp);
	    werror("Result saved as %s.\n", builddir + fn + ".brokenxml");
	    if (flags & Tools.AutoDoc.FLAG_KEEP_GOING) continue;
	    exit(1);
	  }
	}

        Stdio.write_file(builddir+fn+".xml", res);
	Stdio.write_file(builddir+fn+".xml.stamp", (string)source_timestamp);
      }
    }
  }
  else {
    werror("No source directory or input files given.\n");
    return 1;
  }

  if (return_count) return num_updated_files;
  return 0;
}

// Was this file created by an earlier run?
protected int(0..1) is_extracted(string xml_file)
{
  return Stdio.exist(xml_file + ".stamp");
}

// Remove the files that were created by earlier runs in a directory that
// is no longer in the source. Returns 1 if there were any.
protected int(0..1) remove_obsolete(string builddir)
{
  int(0..1) found = Stdio.exist(builddir + ".cache.xml.stamp");

  foreach(get_dir(builddir) || ({}), string fn) {
    Stdio.Stat st = file_stat(builddir + fn, 1);
    if (!st) continue;
    if (st->isdir) {
      if (remove_obsolete(builddir + fn + "/")) found = 1;
    } else if ((fn != ".cache.xml") && has_suffix(fn, ".xml") &&
               is_extracted(builddir + fn)) {
      if (verbosity > 0)
        werror("The source of %O is no more.\n", builddir + fn);
      num_updated_files++;
      rm(builddir + fn);
      rm(builddir + fn[..<4] + ".brokenxml");
      rm(builddir + fn + ".stamp");
      found = 1;
    }
  }

  if (found) {
    // These are created by join_autodoc.
    rm(builddir + ".cache.xml.stamp");
    rm(builddir + ".cache.xml");
    // This fails if there is anything else in the directory.
    rm(builddir);
  }
  return found;
}

void recurse(string srcdir, string builddir, int root_ts, array(string) root)
{
  if (verbosity > 1)
    werror("Extracting from %s\n", srcdir);

  Stdio.Stat st;
  if(file_stat(srcdir+"/.noautodoc"))
    return;

  if(st = file_stat(srcdir+"/.autodoc")) {
    // Note .autodoc files are space-separated to allow for namespaces like
    //      "7.0::".
    root = (Stdio.read_file(srcdir+"/.autodoc")/"\n")[0]/" " - ({""});
    if (!sizeof(root) || !has_suffix(root[0], "::")) {
      if (sizeof(root) && has_value(root[0], "::")) {
	// Broken .autodoc file
	werror("Invalid syntax in %s.\n"
	       ":: Must be last in the token.\n",
	       srcdir + "/.autodoc");
	if (!flags & Tools.AutoDoc.FLAG_COMPAT) {
	  error("Invalid syntax in .autodoc file.\n");
	}
	array(string) a = root[0]/"::";
	root = ({ a[0] + "::" }) + a[1..] + root[1..];
      } else {
	// The default namespace is predef::
	root = ({ "predef::" }) + root;
      }
    }
    root_ts = st->mtime;
  } else if (st = file_stat(srcdir+"/.bmmlrc")) {
    if (Stdio.read_file(srcdir+"/.bmmlrc") == "prefix internal\n") {
      root = ({ "c::" });
    }
    root_ts = st->mtime;
  }

  foreach(get_dir(builddir), string fn) {
    if ((fn != ".cache.xml") && has_suffix(fn, ".xml")) {
      string src_fn = fn[..<4];
      if (has_suffix(fn, ".autodoc.xml")) src_fn = fn;
      if (!Stdio.is_file(srcdir + src_fn)) {
        if (!is_extracted(builddir + fn)) continue;
	if (verbosity > 0)
          werror("The file %O is no more.\n", srcdir + src_fn);

	num_updated_files++;
	rm(builddir + fn);
        rm(builddir + src_fn + ".brokenxml");
	rm(builddir + fn + ".stamp");
	rm(builddir + ".cache.xml.stamp");
      } else if (source_timestamp && (source_timestamp < 950000000) &&
		 (sizeof(fn/".") == 2)) {
	// BMML.
	int old_ts = (int)Stdio.read_bytes(builddir + fn + ".stamp");
	if ((old_ts < bmml_invalidate_before) ||
	    (old_ts >= bmml_invalidate_after)) {
	  // BMML file that may have changed at this time.
	  if (verbosity > 1)
            werror("Forcing reextraction of %s.\n", srcdir + src_fn);
	  rm(builddir + fn + ".stamp");
	}
      }
    } else if (Stdio.is_dir(builddir + fn) && !Stdio.is_dir(srcdir + fn)) {
      // Clean away old obsolete files.
      if (remove_obsolete(builddir + fn + "/"))
        rm(builddir + ".cache.xml.stamp");
    }
  }

  if(!file_stat(srcdir))
    return;

  // do not recurse into the build dir directory to avoid infinite loop
  // by building the autodoc of the autodoc and so on
  if(search(builddir, srcdir) == -1) {
    array(string) files = get_dir(srcdir);
    array(string) precompile_args = ({ "--api=max", "-w" });

    // Derive the module name.
    if (!has_value(files, "interpret.c")) {
      // We are not in the root source directory.
      string module_name = "";

      // Default to the source directory name.
      // NB: srcdir always ends with a "/".
      module_name = basename(srcdir[..<1]);

      // Check whether the configure script sets a module name.
      if (has_value(files, "configure.in")) {
        string data = Stdio.read_file(srcdir + "configure.in");
        string tmp = "";
        sscanf(data, "%*sAC_MODULE_INIT(%s)", tmp);
        if (sizeof(tmp)) {
          module_name = (tmp/".")[-1];
        }
      }

      // Check whether the Makefile overrides the module name.
      if (has_value(files, "Makefile.in")) {
        string data = Stdio.read_file(srcdir + "Makefile.in");
        sscanf(data, "%*sMODNAME=%s\n", module_name);
      }

      // Inform the precompiler of what the module name is.
      precompile_args += ({ "--base=" + module_name });
    }
    foreach(filter(files, has_suffix, ".cmod"), string fn) {
      Stdio.Stat stat = file_stat(srcdir + fn);
      if (!stat || !stat->isreg) continue;
      int mtime = stat->mtime;

      // Check for #cmod_include.
      multiset(string) checked = (<>);
      string data = Stdio.read_bytes(srcdir + fn);
      foreach(filter(data/"\n", has_prefix, "#"), string line) {
	if (sscanf(line, "#%*[ \t]cmod_include%*[ \t]\"%s\"", string inc) > 2) {
	  if (!checked[inc]) {
	    checked[inc] = 1;
	    stat = file_stat(combine_path(srcdir, inc));
	    if (stat && stat->isreg && stat->mtime > mtime) {
	      mtime = stat->mtime;
	    }
	  }
	}
      }

      string target = fn[..<5] + ".c";
      stat = file_stat(srcdir + target);
      if (!stat || stat->mtime <= mtime) {
	// Regenerate the target.
	mixed err;
	if (err = catch {
	    Tools.Standalone.precompile()->
              main(6, ({ "precompile.pike" }) + precompile_args +
                   ({ "-o", srcdir+target, srcdir+fn }));
	  }) {
	  // Something failed.
	  werror("Precompilation of %s to %s failed:\n"
		 "%s",
		 srcdir+fn, srcdir+target, describe_error(err));
	  rm(srcdir+target);
	  rm(builddir+target+".xml");
	  rm(builddir+target+".xml.stamp");
	}
      }
    }
    foreach(get_dir(srcdir), string fn) {
      if(fn=="CVS") continue;
      if(fn[0]=='.') continue;
      if(fn[-1]=='~') continue;
      if(fn[0]=='#' && fn[-1]=='#') continue;

      Stdio.Stat stat = file_stat(srcdir+fn);

      if (!stat) continue;

      if(stat->isdir) {
	if(!file_stat(builddir+fn)) mkdir(builddir+fn);
	string mod_name = fn;
	sscanf(mod_name, "%s.pmod", mod_name);
        recurse(srcdir+fn+"/", builddir+fn+"/", root_ts, root + mod_name/".");
	continue;
      }

      if(stat->size<1) continue;

      if (has_suffix(fn, ".c") && file_stat(srcdir + fn[..<2] + ".yacc")) {
        rm(builddir + fn + ".xml");
        rm(builddir + fn + ".xml.stamp");
        continue;
      }

      if (has_suffix(fn, ".autodoc.xml")) {
        // Raw Autodoc XML.
        // This may be useful for documentation extracted from other sources.
        Stdio.cp(srcdir + fn, builddir + fn);
        Stdio.write_file(builddir + fn + ".stamp", (string)source_timestamp);
        continue;
      }

      if(!has_suffix(fn, ".pike") && !has_suffix(fn, ".pike.in") &&
	 !has_suffix(fn, ".pmod") && !has_suffix(fn, ".pmod.in") &&
	 //       !has_suffix(fn, ".cmod") && !has_suffix(fn, ".cmod.in") &&
	 !has_suffix(fn, ".c") && !has_suffix(fn, ".cc") &&
         !has_suffix(fn, ".m") && !has_suffix(fn, ".bmml") &&
         !has_suffix(fn, ".yacc") &&
	 has_value(fn, ".")) continue;

      Stdio.Stat dstat = file_stat(builddir+fn+".xml") &&
	file_stat(builddir+fn+".xml.stamp");

      // Build the xml file if it doesn't exist, if it is older than the
      // source file, or if the root has changed since the previous build.
      if(!dstat || dstat->mtime <= stat->mtime || dstat->mtime <= root_ts) {
	string res = extract(srcdir+fn, imgdir, builddir, root);
	if(!res) {
	  if (!(flags & Tools.AutoDoc.FLAG_KEEP_GOING))
	    exit(1);
	  res = "";
	}

	if (sizeof(res) && (res != "\n")) {
	  // Validate the extracted XML.
	  mixed err = catch {
	      Parser.XML.Tree.SimpleRootNode root =
		Parser.XML.Tree.simple_parse_input(res);
	      Parser.XML.Tree.Node n = root->get_children()[0];
	      if ((n->get_node_type() == Parser.XML.Tree.XML_HEADER) &&
		  (lower_case(n->get_attributes()->encoding||"") == "utf-8")) {
		// Validate UTF-8 encoding.
		string dec = utf8_to_string(res);
	      }
	    };
	  if (err) {
	    werror("Extractor generated broken XML for file %s:\n"
		   "%s",
		   builddir + fn + ".xml", describe_error(err));
	    Stdio.write_file(builddir+fn+".brokenxml", res);
	    if (Stdio.exist(builddir+fn+".xml")) {
	      num_updated_files++;
	      rm(builddir+fn+".xml");
	    }
	    Stdio.write_file(builddir+fn+".xml.stamp",
			     (string)source_timestamp);
	    werror("Result saved as %s.\n", builddir + fn + ".brokenxml");
	    if (flags & Tools.AutoDoc.FLAG_KEEP_GOING) continue;
	    exit(1);
	  }
	}

	string orig = Stdio.read_bytes(builddir + fn + ".xml");
	if (res != orig) {
	  num_updated_files++;
          Stdio.mkdirhier( builddir );
	  Stdio.write_file(builddir+fn+".xml", res);
	  rm(builddir + fn + ".brokenxml");
	}
	Stdio.write_file(builddir+fn+".xml.stamp", (string)source_timestamp);
      }
    }
  }
}

string|zero extract(string filename, string imgdest,
                    string builddir, array(string) root)
{
  if (verbosity > 1)
    werror("Extracting file %O...\n", filename);
  string file = Stdio.read_file(filename);

  if (!file) {
    werror("WARNING: Failed to read file %O!\n", filename);
    return "\n";
  }

  if (has_suffix(filename, ".bmml") || !has_value(basename(filename), ".")) {
    if (has_suffix(filename, "/control_structures") ||
	has_suffix(filename, "/reserved")) {
      // These two have a unique "markup" that is not yet supported
      // by the BMML parser.
      return "";
    }
    if(flags & Tools.AutoDoc.FLAG_COMPAT &&
       (source_timestamp >= 855275859) &&
       has_value(file, "/precompiled/")) {
      // After new module system was implemented.
      // Convert the old module names according to the timestamp
      if (source_timestamp < 855644314) {
	// Before the modules were capitalized.
	file = replace(file,
		       ({ "/precompiled/FILE",
			  "/precompiled/file",
			  "/precompiled/port",
			  "/precompiled/stack",
			  "/precompiled/string_buffer",
		       }),
		       ({ "stdio.FILE",
			  "stdio.File",
			  "stdio.Port",
			  "stack",
			  "string_functions.String_buffer",
		       }));
      } else {
	file = replace(file,
		       ({ "/precompiled/FILE",
			  "/precompiled/file",
			  "/precompiled/port",
			  "/precompiled/stack",
			  "/precompiled/string_buffer",
		       }),
		       ({ "Stdio.FILE",
			  "Stdio.File",
			  "Stdio.Port",
			  "Stack",
			  "String.String_buffer",
		       }));
      }
      if (source_timestamp < 855648534) {
	// Before the modules were renamed and capitalized.
	file = replace(file,
		       ({ "/precompiled/gdbm",
			  "/precompiled/mpz",
			  "/precompiled/regexp",
			  "/precompiled/sql",
			  "/precompiled/sql_result",
			  "/precompiled/sql/*",
			  "/precompiled/sql/mysql",
			  "/precompiled/sql/mysql_result",
		       }),
		       ({ "gdbmmod.gdbm",
			  "gmpmod.mpz",
			  "regexp.regexp",
			  "sql.sql",
			  "sql.sql_result",
			  "sql.*",
			  "sql.mysql",
			  "sql.mysql_result",
		       }));
      } else {
	file = replace(file,
		       ({ "/precompiled/gdbm",
			  "/precompiled/mpz",
			  "/precompiled/regexp",
			  "/precompiled/sql",
			  "/precompiled/sql_result",
			  "/precompiled/sql/*",
			  "/precompiled/sql/mysql",
			  "/precompiled/sql/mysql_result",
		       }),
		       ({ "Gdbm.gdbm",
			  "Gmp.mpz",
			  "Regexp",
			  "sql.sql",
			  "sql.sql_result",
			  "sql.*",
			  "sql.mysql",
			  "sql.mysql_result",
		       }));
      }
      if (source_timestamp < 855725630) {
	// Before the builtin was capitalized.
	file = replace(file,
		       ({ "/precompiled/condition",
			  "/precompiled/mutex",
			  "builtin/",
		       }),
		       ({ "builtin.condition",
			  "builtin.mutex",
			  "builtin.",
		       }));
      } else if (source_timestamp < 857038037) {
	// Before the Thread module.
	file = replace(file,
		       ({ "/precompiled/condition",
			  "/precompiled/mutex",
			  "builtin/",
		       }),
		       ({ "Builtin.condition",
			  "Builtin.mutex",
			  "Builtin.",
		       }));
      } else {
	file = replace(file,
		       ({ "/precompiled/condition",
			  "/precompiled/mutex",
			  "builtin/",
		       }),
		       ({ "Thread.Condition",
			  "Thread.Mutex",
			  "Builtin.",
		       }));
      }
      if (source_timestamp < 855644314) {
	// Before the modules were capitalized.
	file = replace(file,
		       ({ "/precompiled/fifo",
			  "/precompiled/queue",
		       }),
		       ({ "fifo.Fifo",
			  "fifo.Queue",
		       }));
      } else if (source_timestamp < 857038037) {
	// Before the Thread module.
	file = replace(file,
		       ({ "/precompiled/fifo",
			  "/precompiled/queue",
		       }),
		       ({ "Fifo.Fifo",
			  "Fifo.Queue",
		       }));
      } else {
	file = replace(file,
		       ({ "/precompiled/fifo",
			  "/precompiled/queue",
		       }),
		       ({ "Thread.Fifo",
			  "Thread.Queue",
		       }));
      }
    }
    file = replace(file, "Myslq", "Mysql");
    Tools.AutoDoc.BMMLParser bmml_parser = Tools.AutoDoc.BMMLParser();
    return bmml_parser->convert_page(filename, basename(filename), file,
				     flags, root);
  }

  string name_sans_suffix, suffix;
  if (has_suffix(filename, ".in")) {
    name_sans_suffix = filename[..sizeof(filename)-4];
  }
  else
    name_sans_suffix = filename;
  if(!has_value(name_sans_suffix, "."))
    error("No suffix in file %O.\n", name_sans_suffix);
  suffix = ((name_sans_suffix/"/")[-1]/".")[-1];
  if( !(< "c", "cc", "cpp", "m", /* "cmod", */ "pike", "pmod", "yacc", >)[suffix] )
    error("Unknown filetype %O.\n", suffix);
  name_sans_suffix =
    name_sans_suffix[..sizeof(name_sans_suffix)-(sizeof(suffix)+2)];

  string result;
  mixed err = catch {
    if( suffix == "c" || suffix == "cc" || suffix == "cpp" || suffix == "yacc"
	/* || suffix == "cmod" */)
      result =
        Tools.AutoDoc.ProcessXML.extractXML(filename, 0, 0, 0, root, flags |
                                            Tools.AutoDoc.FLAG_KEEP_EMPTY);
    else {
      string type = ([ "pike":"class", "pmod":"module", ])[suffix];
      string name = (name_sans_suffix/"/")[-1];
#if 0
      werror("root: %{%O, %}\n"
	     "type: %O\n"
	     "name: %O\n", root, type, name);
#endif /* 0 */
      // Support filenames with embedded dots.
      // cf GTK2:refdoc/GTK2.pmod/G.Object.pike
      root += name/".";
      name = root[-1];
      root = root[..sizeof(root)-2];
      if(name == "module" && type != "class") {
        if(sizeof(root)<1)
          error("Unknown module parent name for file %q.\n", filename);
	name = root[-1];
	root = root[..sizeof(root)-2];
      } else if ((name == "__default") && (sizeof(root) == 1)) {
	// Pike backward compatibility module.
	name = root[0];
	if (has_suffix(name, "::")) name = name[..sizeof(name)-3];
	root = ({});
	type = "namespace";
      }

      result = Tools.AutoDoc.ProcessXML.extractXML(filename, 1, type,
						   name, root, flags);
    }
  };

  if (err) {
    if (!verbosity)
      ;
    werror("\nERROR: %s\n", describe_backtrace(err));

    return 0;
  }

  if(!result) result="";

  if(sizeof(result) && imgdest)
    result = Tools.AutoDoc.ProcessXML.moveImages(result,
						 combine_path(filename, ".."),
                                                 imgdest, !verbosity, imgsrc);
  return result+"\n";
}
