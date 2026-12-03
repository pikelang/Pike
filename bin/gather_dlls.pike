/* Check which DLLs are imported by the pike binary and any dynamic modules,
   and copy them to the current directory if found on $PATH */

#if defined(__NT__)
#define PATH_SEPARATOR ";"
#else
#define PATH_SEPARATOR ":"
#endif

constant exclude_dlls = (<
  "pike.exe",

  "kernel32.dll",
  "shell32.dll",
  "ws2_32.dll",
  "advapi32.dll",
  "ole32.dll",
  "oleaut32.dll",
  "opengl32.dll",
  "bcrypt.dll",
  "crypt32.dll",
  "dnsapi.dll",
  "dwrite.dll",
  "gdi32.dll",
  "iphlpapi.dll",
  "kernelbase.dll",
  "msimg32.dll",
  "msvcrt.dll",
  "ntdll.dll",
  "odbc32.dll",
  "rpcrt4.dll",
  "secur32.dll",
  "shlwapi.dll",
  "ucrtbase.dll",
  "user32.dll",
  "usp10.dll",
  "win32u.dll",
  "wldap32.dll"
>);

protected string load_rva(Stdio.File f, array(array(int)) sections,
                          int rva, int len)
{
  if (!len)
    return "";
  if (len < 0)
    len = 0;
  foreach(sections;; [int vsize, int vaddr, int size, int offs])
    if (rva >= vaddr && (rva-vaddr)+len <= vsize && (rva-vaddr)+len <= size) {
      f->seek(offs+(rva-vaddr));
      if (len)
        return f->read(len);
      if (vsize < size)
        size = vsize;
      size -= (rva-vaddr);
      string r = "";
      while (size > 0 && search(r, "\0") < 0) {
        string chunk = f->read((size > 256? 256 : size));
        if (!sizeof(chunk))
          break;
        r += chunk;
        size -= sizeof(chunk);
      }
      return (r/"\0")[0];
    }
  return "";
}

protected string|zero read_pe_header(Stdio.File f)
{
  string(8bit) dos_header = f->read(64);
  if (sizeof(dos_header) < 64 || dos_header[..1] != "MZ")
    return 0;
  int pe_offs;
  sscanf(dos_header[60..], "%-4c", pe_offs);
  f->seek(pe_offs);
  string(8bit) nt_header = f->read(24);
  if (sizeof(nt_header) < 24 || nt_header[..3] != "PE\0\0")
    return 0;
  return nt_header;
}

protected int pe_machine(string path)
{
  Stdio.File f = Stdio.File();
  if (!f->open(path, "r")) return 0;
  string header = read_pe_header(f);
  if (!header) return 0;

  // A Wine system DLL is not a redistributable Windows dependency.
  f->seek(64);
  string marker = f->read(16);
  if (marker == "Wine builtin DLL" || has_prefix(marker, "Wine placeholder"))
    return 0;
  int machine;
  sscanf(header[4..5], "%-2c", machine);
  return machine;
}

protected multiset(string) scan_pe_for_dll_imports(string filename)
{
  Stdio.File f = Stdio.File(filename, "r");
  string nt_header = read_pe_header(f);
  if (!nt_header) return (<>);
  int machine, num_sections, size_of_optional_headers;
  sscanf(nt_header[4..7], "%-2c%-2c", machine, num_sections);
  sscanf(nt_header[20..21], "%-2c", size_of_optional_headers);
  write("Scanning %s\n", filename);
  if (size_of_optional_headers < 2)
    return (<>);
  string optional_headers = f->read(size_of_optional_headers);
  if (sizeof(optional_headers) < size_of_optional_headers)
    return (<>);
  int magic, offs = size_of_optional_headers;
  sscanf(optional_headers[..1], "%-2c", magic);
  if (magic == 0x10b)
    offs = 92;
  else if (magic == 0x20b)
    offs = 108;
  if (offs + 4 > size_of_optional_headers)
    return (<>);
  array(array(int)) sections = allocate(num_sections);
  for (int i=0; i<num_sections; i++) {
    string(8bit) section_header = f->read(40);
    if (sizeof(section_header) < 40)
      break;
    string name = section_header[..7]-"\0";
    sections[i] = array_sscanf(section_header[8..], "%-4c%-4c%-4c%-4c");
  }
  int number_of_rva_and_sizes;
  sscanf(optional_headers[offs..offs+3], "%-4c", number_of_rva_and_sizes);
  array(array(int)) data_directories =
    map(optional_headers[offs+4..offs+3+8*number_of_rva_and_sizes]/8,
        lambda(string s) { return array_sscanf(s, "%-4c%-4c"); });
  if (sizeof(data_directories) < 2 || !data_directories[1][1])
    return (<>);
  string(8bit) import_directory = load_rva(f, sections, @data_directories[1]);
  multiset(string) dlls = (<>);
  foreach(import_directory/20;; string s) {
    if (s == "\0"*20)
      break;
    int othunk, stamp, chain, name, thunk;
    sscanf(s, "%-4c%-4c%-4c%-4c%-4c", othunk, stamp, chain, name, thunk);
    if (name) {
      string n = load_rva(f, sections, name, -1);
      string lower = lower_case(n);
      if (sizeof(n) && !exclude_dlls[lower] &&
          !has_prefix(lower, "api-ms-win-") &&
          !has_prefix(lower, "ext-ms-win-"))
        dlls[n] = 1;
    }
  }
  return dlls;
}

int main(int argc, array(string) argv)
{
  if (argc == 3 && argv[1] == "--check-standalone") {
    multiset(string) imports = scan_pe_for_dll_imports(argv[2]);
    if (sizeof(imports)) {
      werror("%s imports non-system DLLs: %s.\n"
             "Link the installer launcher with static zlib and CRT.\n",
             argv[2], sort(indices(imports)) * ", ");
      return 1;
    }
    return 0;
  }

  string manifest;
  int machine;
  if (argc >= 4 && argv[1] == "--wix-list") {
    manifest = argv[2];
    argv = argv[..0] + argv[3..];
    machine = pe_machine(argv[1]);
    if (!machine) error("Cannot read the architecture of %O.\n", argv[1]);
  }

  multiset(string) dlls = (<>);
  foreach(argv[1..];; string filename)
    if (Stdio.is_dir(filename)) {
      foreach(Filesystem.Traversion(filename); string dir; string file)
        if(has_suffix(lower_case(file), ".so"))
          dlls |= scan_pe_for_dll_imports(dir + file);
    } else
      dlls |= scan_pe_for_dll_imports(filename);

  array(string) path = ({ getcwd() }) + ((getenv("PATH") || "") /
                                         PATH_SEPARATOR - ({ "" }));
  multiset(string) processed = (<>);
  array(string) missing = ({});
  array(string) sources = ({});
  while(sizeof(dlls-processed)) {
    write("Needed dlls: %s\n", indices(dlls-processed)*", ");
    foreach(indices(dlls-processed), string dll) {
      processed[dll] = 1;
      string source;
      foreach(path, string directory) {
        string candidate = combine_path(getcwd(), directory, dll);
        if (!Stdio.is_file(candidate) ||
            (machine && pe_machine(candidate) != machine)) continue;
        if (!manifest && candidate != combine_path(getcwd(), dll) &&
            !Stdio.cp(candidate, dll)) continue;

        write("Found %s as %s\n", dll, candidate);
        source = candidate;
        break;
      }
      if (!source) {
        missing += ({ dll });
      } else {
        sources += ({ source });
        dlls |= scan_pe_for_dll_imports(source);
      }
    }
  }

  if (sizeof(missing)) {
    werror("Required DLLs not found: %s.\n", sort(missing) * ", ");
    if (manifest) return 1;
  }
  if (manifest && !Stdio.write_file(manifest, sort(sources) * "\n" + "\n"))
    error("Could not write %O.\n", manifest);
  return 0;
}
