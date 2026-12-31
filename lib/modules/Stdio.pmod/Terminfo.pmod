#pike __REAL_VERSION__


//! Descriptions of terminals, from the terminfo and termcap databases of the
//! system. They contain the capabilities of a terminal, e.g. its size and
//! the strings that move the cursor.
//!
//! Use @[getTerm()] to get the description of a terminal. Capabilities are
//! identified by their two letter termcap names, for both kinds of
//! databases. They are listed in the manual pages @tt{terminfo(5)@} and
//! @tt{termcap(5)@}.
//!
//! @example
//!   object term = Stdio.Terminfo.getTerm();
//!   // Move the cursor to the third column on the sixth line.
//!   write(term->put("cm", 5, 2) || "");
//!   write("The terminal has %d columns.\n", term->tgetnum("co"));
//!
//! @seealso
//!   @[Stdio.Readline]

#if constant(thread_create)
#define LOCK object m_key = mutex->lock()
#define UNLOCK destruct(m_key)
#define MUTEX protected private object(Thread.Mutex) mutex = Thread.Mutex();
#else
#define LOCK
#define UNLOCK
#define MUTEX
#endif

//! Base class for terminal descriptions.
//!
//! @seealso
//!   @[Termcap], @[Terminfo], @[getTerm()]
class TermMachine {

  //! The capabilities, with their termcap names as indices. The values are
  //! strings, numbers, and @expr{1@} for flags that are set.
  mapping(string:string|int) map = ([]);

  //! The names of the terminal. The last one is usually a description.
  array(string) aliases;

  // Variables that are kept between calls to tparam().
  private mapping(int:int|string) static_vars = ([]);

  //! Returns @expr{1@} if the flag @[id] is set, and otherwise @expr{0@}.
  //!
  //! @seealso
  //!   @[tgetnum()], @[tgetstr()]
  int(0..1) tgetflag(string id)
  {
    return map[id]==1;
  }

  //! Returns the value of the numeric capability @[id], or @expr{0@} if the
  //! terminal doesn't have it.
  //!
  //! @seealso
  //!   @[tgetflag()], @[tgetstr()]
  int tgetnum(string id)
  {
    return intp(map[id]) && [int]map[id];
  }

  //! Returns the value of the string capability @[id], or @expr{0@} if the
  //! terminal doesn't have it.
  //!
  //! The string may contain codes for parameters and delays. Use @[put()] to
  //! get a string that can be written to the terminal.
  //!
  //! @seealso
  //!   @[put()], @[tgetflag()], @[tgetnum()]
  string|zero tgetstr(string id)
  {
    return stringp(map[id]) && [string]map[id];
  }

  // Skip to after the %e or %; that ends the part of a condition that
  // starts at pos.
  private int skip_condition(string f, int pos, int(0..1) stop_at_else)
  {
    int level = 0;
    while ((pos = search(f, "%", pos)) >= 0 && pos+1 < sizeof(f)) {
      int c = f[pos+1];
      pos += 2;
      switch (c) {
      case '\'': pos += 2; break;
      case '?': level++; break;
      case ';':
        if (!level--) return pos;
        break;
      case 'e':
        if (!level && stop_at_else) return pos;
        break;
      }
    }
    return sizeof(f);
  }

  private string format_param(string flags, int conv, int|string val)
  {
    if (conv == 's')
      return sprintf("%" + flags + "s", (string)val);
    if (!intp(val)) val = 0;
    if (sscanf(flags, "%s.%d", string width, int prec) == 2) {
      string digits = sprintf("%0*" + (string)({ conv }), prec, abs(val));
      if (val < 0) digits = "-" + digits;
      return sprintf("%" + (width - "0") + "s", digits);
    }
    return sprintf("%" + flags + (string)({ conv }), val);
  }

  //! Insert parameters in a string.
  //!
  //! @param f
  //!   A string with terminfo parameter codes, e.g. from @[tgetstr()]. See
  //!   the manual page @tt{terminfo(5)@} for a description of them.
  //! @param args
  //!   The parameters. Missing ones are treated as @expr{0@}.
  //!
  //! @throws
  //!   Throws an error if there are unknown codes in the string.
  //!
  //! @seealso
  //!   @[put()], @[tgoto()]
  string tparam(string f, mixed ... args)
  {
    String.Buffer res = String.Buffer();
    array stack = ({});
    mapping(int:int|string) var = ([]);
    // Codes that use the parameters in order don't have %p.
    int(0..1) in_order = !has_value(f, "%p");
    int next_arg = 0, pos = 0;

    int|string pop()
    {
      if (sizeof(stack)) {
        int|string val = stack[-1];
        stack = stack[..<1];
        return val;
      }
      if (in_order && next_arg < sizeof(args))
        return args[next_arg++];
      return 0;
    };
    int popi()
    {
      int|string val = pop();
      return intp(val) && val;
    };

    while (pos < sizeof(f)) {
      int i = search(f, "%", pos);
      if (i < 0) i = sizeof(f);
      res->add(f[pos..i-1]);
      if (i >= sizeof(f)) break;
      if (i+1 >= sizeof(f))
        error("Incomplete parameter code at the end of %O.\n", f);
      int c = f[i+1];
      pos = i+2;

      switch (c)
      {
      case '%': res->add("%"); break;
      case 'c': res->add(sprintf("%c", popi())); break;

      case ':': case '#': case ' ': case '.': case '0'..'9':
      case 'd': case 'o': case 'x': case 'X': case 's':
        {
          string flags;
          int conv;
          if (sscanf(f[(c == ':' ? pos : pos-1)..], "%[-+# 0-9.]%c",
                     flags, conv) != 2 ||
              !(< 'd', 'o', 'x', 'X', 's' >)[conv])
            error("Unknown format in %O.\n", f);
          pos += sizeof(flags) + (c == ':');
          res->add(format_param(flags, conv, pop()));
        }
        break;

      case '\'':
        {
          int chr, l;
          if (sscanf(f[pos..], "\\%o'%n", chr, l) == 2) {
            stack += ({ chr });
            pos += l;
          } else if (f[pos..pos] == "'" && f[pos+1..pos+1] != "'") {
            // NUL.
            stack += ({ 0 });
            pos++;
          } else if (f[pos+1..pos+1] == "'") {
            stack += ({ f[pos] });
            pos += 2;
          } else
            error("Unknown character constant in %O.\n", f);
        }
        break;
      case '{':
        {
          int val, l;
          if (sscanf(f[pos..], "%d}%n", val, l) != 2)
            error("Unknown number in %O.\n", f);
          stack += ({ val });
          pos += l;
        }
        break;

      case 'p': case 'P': case 'g':
        {
          if (pos >= sizeof(f))
            error("Incomplete parameter code at the end of %O.\n", f);
          int n = f[pos++];
          mapping(int:int|string) vars =
            (n >= 'A' && n <= 'Z') ? static_vars : var;
          if (c == 'P')
            vars[n] = pop();
          else if (c == 'g')
            stack += ({ vars[n] });
          else {
            n -= '1';
            stack += ({ n >= 0 && n < sizeof(args) && args[n] });
          }
        }
        break;

      case 'l':
        {
          int|string val = pop();
          stack += ({ stringp(val) && sizeof([string]val) });
        }
        break;
      case 'i':
        for (int n = 0; n < 2 && n < sizeof(args); n++)
          if (intp(args[n])) args[n] = args[n] + 1;
        break;

      case '+': case '-': case '*': case '/': case 'm':
      case '&': case '|': case '^':
      case '=': case '>': case '<': case 'A': case 'O':
        {
          // The last value is the second operand.
          int b = popi();
          int a = popi();
          int val;
          switch (c) {
          case '+': val = a + b; break;
          case '-': val = a - b; break;
          case '*': val = a * b; break;
          case '/': val = b && a / b; break;
          case 'm': val = b && a % b; break;
          case '&': val = a & b; break;
          case '|': val = a | b; break;
          case '^': val = a ^ b; break;
          case '=': val = a == b; break;
          case '>': val = a > b; break;
          case '<': val = a < b; break;
          case 'A': val = a && b && 1; break;
          case 'O': val = (a || b) && 1; break;
          }
          stack += ({ val });
        }
        break;
      case '!': stack += ({ !popi() }); break;
      case '~': stack += ({ ~popi() }); break;

      case '?': case ';': break;
      case 't':
        if (!popi()) pos = skip_condition(f, pos, 1);
        break;
      case 'e':
        pos = skip_condition(f, pos, 0);
        break;

      default:
        error("Unknown opcode: %%%c\n", c);
      }
    }
    return res->get();
  }

  //! Insert a position in the string @[cap], which is usually the value of
  //! the capability @expr{"cm"@}.
  //!
  //! @param col
  //!   The column, where the first one is @expr{0@}.
  //! @param row
  //!   The line, where the first one is @expr{0@}.
  //!
  //! @note
  //!   The order of the arguments is the same as in the C function with this
  //!   name, and is the opposite of the one for @[put()] and @[tparam()].
  //!   Prior to Pike 9.1 the column and the row were swapped in the result.
  string tgoto(string cap, int col, int row)
  {
    return tparam(cap, row, col);
  }

  //! Prepare a string for output. Codes for delays are removed.
  string tputs(string s)
  {
    return s;
  }

  //! Get a string to write to the terminal.
  //!
  //! @param cap
  //!   The name of a string capability, e.g. @expr{"cl"@} to clear the
  //!   screen.
  //! @param args
  //!   The parameters of the capability, if it has any. For @expr{"cm"@}
  //!   these are the line and the column to move the cursor to.
  //!
  //! @returns
  //!   Returns the string, with the parameters inserted and without delays,
  //!   or @expr{0@} if the terminal doesn't have the capability.
  //!
  //! @seealso
  //!   @[tgetstr()], @[tparam()], @[tputs()]
  string|zero put(string cap, mixed ... args)
  {
    string|zero str = tgetstr(cap);
    return str && tputs(tparam(str, @args));
  }

}

//! Terminal description from a termcap database, or from a string in the
//! same format.
//!
//! @seealso
//!   @[getTermcap()], @[TermcapDB]
class Termcap {

  inherit TermMachine;

  protected Termcap parent;

  //! Insert parameters in a string.
  //!
  //! @param f
  //!   A string with parameter codes. Both the codes of termcap and those of
  //!   terminfo are supported.
  //! @param args
  //!   The parameters.
  string tparam(string f, mixed ... args)
  {
    if (has_value(f, "%p")) return ::tparam(f, @args);

    array orig_args = args;
    String.Buffer res = String.Buffer();
    int next_arg = 0, pos = 0;
    args += ({ 0 }) * max(0, sizeof(f/"%") - sizeof(args));

    while (pos < sizeof(f)) {
      int i = search(f, "%", pos);
      if (i < 0) i = sizeof(f);
      res->add(f[pos..i-1]);
      if (i >= sizeof(f)) break;
      pos = i+2;
      switch (f[i+1..i+1])
      {
      case "%": res->add("%"); break;
      case "d": res->add(sprintf("%d", args[next_arg++])); break;
      case "2": case "3":
        if (f[pos..pos] == "d") {
          res->add(sprintf("%*d", f[i+1]-'0', args[next_arg++]));
          pos++;
        } else
          res->add(sprintf("%0*d", f[i+1]-'0', args[next_arg++]));
        break;
      case ".": res->add(sprintf("%c", args[next_arg++])); break;
      case "+":
        if (pos >= sizeof(f))
          error("Incomplete parameter code at the end of %O.\n", f);
        res->add(sprintf("%c", (args[next_arg++] + f[pos++]) & 0xff));
        break;
      case "s": res->add((string)args[next_arg++]); break;
      case "i":
        args[0]++;
        args[1]++;
        break;
      case "r": args = reverse(args[..1]) + args[2..]; break;
      case "n": args = predef::map(args, `^, 0140); break;
      case ">":
        if (pos+1 >= sizeof(f))
          error("Incomplete parameter code at the end of %O.\n", f);
        if (args[next_arg] > f[pos]) args[next_arg] += f[pos+1];
        pos += 2;
        break;
      case "B":
        args[next_arg] = 16*(args[next_arg]/10) + args[next_arg]%10;
        break;
      case "D":
        args[next_arg] -= 2*(args[next_arg]%16);
        break;
      default:
        // Probably a terminfo code.
        return ::tparam(f, @orig_args);
      }
    }
    return res->get();
  }

  //! Prepare a string for output. A delay first in the string is removed.
  string tputs(string s)
  {
    // Delay stuff completely ignored...
    if (sscanf(s, "%*[0-9.]%s", string rest) == 2 && sizeof(rest) < sizeof(s))
      sscanf(s = rest, "*%s", s);
    return s;
  }

  string|zero put(string cap, mixed ... args)
  {
    string|zero str = tgetstr(cap);
    // NB: The delay is removed first, since digits may be inserted.
    return str && tparam(tputs(str), @args);
  }

  // Split at a separator that isn't quoted.
  private array(string) split_fields(string s, int sep)
  {
    array(string) res = ({});
    int start = 0;
    for (int i = 0; i < sizeof(s); i++)
      if (s[i] == sep) {
        res += ({ s[start..i-1] });
        start = i+1;
      } else if (s[i] == '\\' ||
                 (s[i] == '^' && i+1 < sizeof(s) && s[i+1] != sep))
        i++;
    return res + ({ s[start..] });
  }

  private string decode_string(string s)
  {
    String.Buffer res = String.Buffer();
    for (int i = 0; i < sizeof(s); i++) {
      int c = s[i];
      int next = i+1 < sizeof(s) && s[i+1];
      if (c == '^' && next == '?') {
        res->putchar(0177);
        i++;
      } else if (c == '^' && next >= '@' && next < 0177) {
        res->putchar(next & 0x1f);
        i++;
      } else if (c == '\\' && next >= '0' && next <= '7') {
        int val, l;
        sscanf(s[i+1..i+3], "%o%n", val, l);
        res->putchar(val);
        i += l;
      } else if (c == '\\' && next) {
        int|zero val = ([ 'E':'\033', 'e':'\033', 'n':'\n', 'r':'\r', 't':'\t',
                          'b':'\b', 'f':'\f', '^':'^', '\\':'\\', ',':',',
                          ':':':' ])[next];
        if (val) {
          res->putchar(val);
          i++;
        } else
          res->putchar(c);
      } else
        res->putchar(c);
    }
    return res->get();
  }

  private protected multiset(string) load_cap(string en)
  {
    int br = ':';
    int i=search(en,":");
    int j=search(en,",");
    multiset(string) clears = (<>);

    if (i==-1 || (j!=-1 && j<i)) { i=j; br=','; }
    if (i<1)
      error("Termcap: Unparsable entry\n");
    aliases=en[..i-1]/"|";

    foreach (split_fields(en[i+1..], br), string field)
    {
      string name, data;
      sscanf(field, "%*[ \t\r\n]%s", field);
      if (sizeof(field) < 2) continue;
      sscanf(field, "%[a-zA-Z_0-9&]%s", name, data);
      if (sizeof(name) < 2) {
        // Names like "@7" and "k;".
        name = field[..1];
        data = field[2..];
      }

      if (data=="") // boolean
        map[name]=1;
      else if (data[0]=='@') // boolean off
        clears[name]=1;
      else if (data[0]=='#') // number
      {
        int z;
        sscanf(data,"#%d",z);
        map[name]=z;
      }
      else if (data[0]=='=') // string
        map[name] = decode_string(data[1..]);
      // else weird, ignore
    }

    return clears;
  }

  //! @param cap
  //!   A termcap entry, e.g. @expr{"mine|my terminal:am:co#80:cl=\\E[H\\E[J:"@}.
  //! @param tcdb
  //!   Database to look for other terminals in, if the entry refers to one
  //!   with @tt{tc@}. Defaults to @[defaultTermcapDB()].
  //! @param maxrecurse
  //!   The maximum number of entries that can refer to each other in this
  //!   way. Defaults to @expr{25@}.
  //!
  //! @throws
  //!   Throws an error if the entry can't be parsed, or if it refers to a
  //!   terminal that isn't found.
  protected void create(string cap, TermcapDB|void tcdb, int|void maxrecurse)
  {
    int i=0;
    while((i=search(cap, "\\\n", i))>=0) {
      string capr;
      if(2!=sscanf(cap[i..], "\\\n%*[ \t\r]%s", capr))
	break;
      cap = cap[..i-1]+capr;
    }
    multiset(string) clears = load_cap(cap);
    if(map->tc) {
      if(maxrecurse==1)
	error("Termcap: maximum inheritance depth exceeded (loop?)\n");
      object(TermcapDB)|zero db = tcdb || defaultTermcapDB();
      parent = db && db->load(map->tc, maxrecurse ? (maxrecurse-1) : 25);
      if(!parent)
	error("Termcap: can't find parent terminal \"%s\"\n", map->tc);
      map = parent->map | map;
    }
    map |= mkmapping(indices(clears), allocate(sizeof(clears)));
  }
}


//! Terminal description from a compiled terminfo file.
//!
//! @seealso
//!   @[getTerminfo()], @[TerminfoDB]
class Terminfo {

  inherit TermMachine;

  protected local constant MAGIC = 0432;	// SysV
  protected local constant MAGIC2 = 01036;	// Ncurses 6

  protected private constant boolnames =
  ({ "bw","am","xb","xs","xn","eo","gn","hc","km","hs","in","da","db","mi",
     "ms","os","es","xt","hz","ul","xo","nx","5i","HC","NR","NP","ND","cc",
     "ut","hl","YA","YB","YC","YD","YE","YF","YG" });
  protected private constant numnames =
  ({ "co","it","li","lm","sg","pb","vt","ws","Nl","lh","lw","ma","MW","Co",
     "pa","NC","Ya","Yb","Yc","Yd","Ye","Yf","Yg","Yh","Yi","Yj","Yk","Yl",
     "Ym","Yn","BT","Yo","Yp" });
  protected private constant strnames =
  ({ "bt","bl","cr","cs","ct","cl","ce","cd","ch","CC","cm","do","ho","vi",
     "le","CM","ve","nd","ll","up","vs","dc","dl","ds","hd","as","mb","md",
     "ti","dm","mh","im","mk","mp","mr","so","us","ec","ae","me","te","ed",
     "ei","se","ue","vb","ff","fs","i1","is","i3","if","ic","al","ip","kb",
     "ka","kC","kt","kD","kL","kd","kM","kE","kS","k0","k1","k;","k2","k3",
     "k4","k5","k6","k7","k8","k9","kh","kI","kA","kl","kH","kN","kP","kr",
     "kF","kR","kT","ku","ke","ks","l0","l1","la","l2","l3","l4","l5","l6",
     "l7","l8","l9","mo","mm","nw","pc","DC","DL","DO","IC","SF","AL","LE",
     "RI","SR","UP","pk","pl","px","ps","pf","po","rp","r1","r2","r3","rf",
     "rc","cv","sc","sf","sr","sa","st","wi","ta","ts","uc","hu","iP","K1",
     "K3","K2","K4","K5","pO","rP","ac","pn","kB","SX","RX","SA","RA","XN",
     "XF","eA","LO","LF","@1","@2","@3","@4","@5","@6","@7","@8","@9","@0",
     "%1","%2","%3","%4","%5","%6","%7","%8","%9","%0","&1","&2","&3","&4",
     "&5","&6","&7","&8","&9","&0","*1","*2","*3","*4","*5","*6","*7","*8",
     "*9","*0","#1","#2","#3","#4","%a","%b","%c","%d","%e","%f","%g","%h",
     "%i","%j","!1","!2","!3","RF","F1","F2","F3","F4","F5","F6","F7","F8",
     "F9","FA","FB","FC","FD","FE","FF","FG","FH","FI","FJ","FK","FL","FM",
     "FN","FO","FP","FQ","FR","FS","FT","FU","FV","FW","FX","FY","FZ","Fa",
     "Fb","Fc","Fd","Fe","Ff","Fg","Fh","Fi","Fj","Fk","Fl","Fm","Fn","Fo",
     "Fp","Fq","Fr","cb","MC","ML","MR","Lf","SC","DK","RC","CW","WG","HU",
     "DI","QD","TO","PU","fh","PA","WA","u0","u1","u2","u3","u4","u5","u6",
     "u7","u8","u9","op","oc","Ic","Ip","sp","Sf","Sb","ZA","ZB","ZC","ZD",
     "ZE","ZF","ZG","ZH","ZI","ZJ","ZK","ZL","ZM","ZN","ZO","ZP","ZQ","ZR",
     "ZS","ZT","ZU","ZV","ZW","ZX","ZY","ZZ","Za","Zb","Zc","Zd","Ze","Zf",
     "Zg","Zh","Zi","Zj","Zk","Zl","Zm","Zn","Zo","Zp","Zq","Zr","Zs","Zt",
     "Zu","Zv","Zw","Zx","Zy","Km","Mi","RQ","Gm","AF","AB","xl","dv","ci",
     "s0","s1","s2","s3","ML","MT","Xy","Zz","Yv","Yw","Yx","Yy","Yz","YZ",
     "S1","S2","S3","S4","S5","S6","S7","S8","Xh","Xl","Xo","Xr","Xt","Xv",
     "sA","sL" });

  //! Prepare a string for output. Codes for delays, e.g. @expr{"$<5>"@}, are
  //! removed. The delays aren't needed by modern terminals.
  string tputs(string s)
  {
    // Delay stuff completely ignored...
    array(string) parts = s/"$<";
    string res = parts[0];
    foreach (parts[1..], string part) {
      if (sscanf(part, "%[0-9.]%*[*/]>%s", string delay, string rest) == 3 &&
          sizeof(delay))
        res += rest;
      else
        res += "$<" + part;
    }
    return res;
  }

  protected private string swab(string s)
  {
    return predef::map(s/2, reverse)*"";
  }

  protected private int load_cap(.File f, int|void bug_compat)
  {
    int magic, sname, nbool, nnum, nstr, sstr;

    // terminfo(F):
    //
    // The header section begins the file. This section contains six
    // short integers in the format described below. These integers
    // are (1) the magic number (octal 0432); (2) the size, in bytes,
    // of the names section; (3) the number of bytes in the boolean
    // section; (4) the number of short integers in the numbers
    // section; (5) the number of offsets (short integers) in the
    // strings section; (6) the size, in bytes, of the string table.

    if (6!=sscanf(swab(f->read(12)), "%2c%2c%2c%2c%2c%2c",
		  magic, sname, nbool, nnum, nstr, sstr) ||
	(magic != MAGIC && magic != MAGIC2))
      return 0;
    aliases = (f->read(sname)-"\0")/"|";
    {
      int blen = nbool;
      if(((nbool+sname)&1) && !bug_compat)
	blen++;
      array(int) bools = values(f->read(blen)[..nbool-1]);
      if (sizeof(bools)>sizeof(boolnames))
	bools = bools[..sizeof(boolnames)-1];
      map = mkmapping(boolnames[..sizeof(bools)-1], bools);
    }
    {
      array(int) nums;
      if (magic == MAGIC2) {
	// 32-bit little-endian integers.
	nums = array_sscanf(f->read(nnum*4), "%-4c"*nnum);
      } else {
	nums = [array(int)]
	  array_sscanf(swab(f->read(nnum*2)), "%2c"*nnum);
      }
      if (sizeof(nums)>sizeof(numnames))
	nums = nums[..sizeof(numnames)-1];
      mapping(string:int) tmp = mkmapping(numnames[..sizeof(nums)-1], nums);
      foreach (numnames[..sizeof(nums)-1], string name) {
	if (tmp[name]>=0xfffe) {
	  if ((magic == MAGIC) || (tmp[name] >= 0xfffffffe))
	    m_delete(tmp, name);
	}
      }
      map += tmp;
    }
    {
      string stroffs = swab(f->read(nstr*2));
      string strbuf = f->read(sstr);
      if(sizeof(strbuf)==sstr-1 && !bug_compat && (nbool&1)) {
	// Ugh.  Someone didn't pad their bool array properly (one suspects).
	f->seek(0);
	return load_cap(f, 1);
      }
      if(sizeof(strbuf)!=sstr)
	return 0;
      array(string) strarr = predef::map(array_sscanf(stroffs, "%2c"*nstr),
                                         lambda(int offs, string buf) {
                                           return offs<0xfffe &&
                                             offs<sizeof(buf) &&
                                             buf[offs..
                                                 search(buf, "\0", offs)-1];
                                         }, strbuf+"\0");
      if (sizeof(strarr)>sizeof(strnames))
	strarr = strarr[..sizeof(strnames)-1];
      mapping(string:string) tmp = mkmapping(strnames[..sizeof(strarr)-1],
					     strarr);
      foreach (strnames[..sizeof(strarr)-1], string name)
	if (!tmp[name])
	  m_delete(tmp, name);
      map += tmp;
    }
    return 1;
  }

  //! @param filename
  //!   A compiled terminfo file.
  //!
  //! @throws
  //!   Throws an error if the file can't be read or isn't a terminfo file.
  protected void create(string filename)
  {
    .File f = .File();
    if (!f->open(filename, "r"))
	error("Terminfo: unable to open terminfo file \"%s\"\n", filename);
    int r = load_cap(f);
    f->close();
    if (!r)
      error("Terminfo: unparsable terminfo file \"%s\"\n", filename);
  }
}

//! Termcap database, i.e. a file with descriptions of several terminals.
//!
//! Index the object with the name of a terminal to get a @[Termcap] object,
//! or @expr{0@} if it isn't found. @[indices()] and @[values()] return all
//! names and terminals.
//!
//! @seealso
//!   @[defaultTermcapDB()], @[getTermcap()]
class TermcapDB {

  MUTEX

  protected private inherit .File;

  protected private string buf="";
  protected private mapping(string:int|Termcap) cache=([]);
  protected private int complete_index=0;

  //! @param filename
  //!   The file to use. Defaults to the one in the environment variable
  //!   @tt{TERMCAP@}, if it starts with @expr{"/"@}, and otherwise to the
  //!   one of the system, e.g. @tt{/etc/termcap@}.
  //!
  //! @throws
  //!   Throws an error if the file can't be opened.
  protected void create(string|void filename)
  {
    if (!filename) {
      string tce = getenv("TERMCAP");
      if (tce && sizeof(tce) && tce[0]=='/')
	filename = tce;
      else if ((getenv("OSTYPE") == "msys") &&
	       (filename = getenv("SHELL"))) {
	// MinGW
	// Usually something like "C:/msys/1.0/bin/sh"
	// Termcap is in "C:/msys/1.0/etc/termcap"
	filename = combine_path(filename, "../../etc/termcap");
      }
      else {
	filename = "/etc/termcap";	// Default.
	foreach(({ "/etc/termcap", "/usr/share/termcap",
		   "/usr/share/misc/termcap", }), string fname) {
	  .Stat s = file_stat(fname);
	  if (s && s->type == "reg") {
	    filename = fname;
	    break;
	  }
	}
      }
    }
    if (!::open(filename, "r")) {
      error("failed to open termcap file %O\n", filename);
    }
  }

  protected private void rewind(int|void pos)
  {
    ::seek(pos);
    buf="";
  }

  protected private int more_data()
  {
    string q;
    q=::read(8192);
    if (q=="" || !q) return 0;
    buf+=q;
    return 1;
  }

  protected private array(string) get_names(string cap)
  {
    sscanf(cap, "%s:", cap);
    sscanf(cap, "%s,", cap);
    return cap/"|";
  }

  protected private string|zero read()
  {
    int i, st;
    string res="";
    for (;;)
    {
      if (buf=="" && !more_data()) return 0; // eof

      sscanf(buf,"%*[ \t\r\n]%s",buf);
      if (buf=="") continue;

      if (buf[0]=='#') // comment, scan to newline
      {
	while ((i=search(buf,"\n"))<0)
	{
	  // The rest of the buffer is comment, toss it and read more
	  buf="";
	  if(!more_data()) return 0; // eof
	}
	buf=buf[i+1..];
	continue;
      }

      break;
    }

    st = ::tell()-sizeof(buf);

    while ((i=search(buf, "\n"))<0)
    {
      if (!more_data()) return 0; // eof
    }

    while (buf[i-1]=='\\')
    {
      res+=buf[..i-2];
      buf=buf[i+1..];
      while (sscanf(buf,"%*[ \t\r]%s",buf)<2 || !sizeof(buf))
	if (!more_data()) {
	  buf = "";
	  return res; // eof, or illegal... weird
	}
      while ((i=search(buf, "\n"))<0)
      {
	if (!more_data()) return 0; // eof
      }
    }

    res+=buf[..i-1];
    buf=buf[i+1..];

    foreach(get_names(res), string name)
      if(!objectp(cache[name]))
	cache[name]=st;

    return res;
  }

  protected private string readat(int pos)
  {
    rewind(pos);
    return read();
  }

  protected array(string) _indices()
  {
    LOCK;
    if(!complete_index) {
      rewind();
      while(read());
      complete_index = 1;
    }
    UNLOCK;
    return sort(indices(cache));
  }

  protected array(Termcap) _values()
  {
    array(object|int) res = ({});
    mapping(int:string) extra = ([]);
    LOCK;
    if (complete_index)
      res = predef::map(sort(indices(cache)),
                        [function(string,mapping(int:string):Termcap)]
                        lambda(string name, mapping(int:string) extra) {
                          if (!objectp(cache[name]) && !extra[cache[name]])
                            extra[cache[name]] = readat(cache[name]);
                          return cache[name];
                        }, extra);
    else {
      array(string) resi = ({});
      string cap;
      int i = 1;
      rewind();
      while ((cap = read())) {
	array(string) names = get_names(cap);
	object|int o = objectp(cache[names[0]]) && cache[names[0]];
	if (!o)
	{
	  o = i++;
	  extra[o] = cap;
	}
	res += ({ o }) * sizeof(names);
	resi += names;
      }
      sort(resi, res);
      complete_index = 1;
    }
    UNLOCK;
    return [array(Termcap)]
      predef::map(res,
                  lambda(int|Termcap x, mapping(int:Termcap) y) {
                    return objectp(x)? [object(Termcap)]x : y[x];
                  },
                  mkmapping(indices(extra),
                            predef::map(values(extra),
                                        Termcap, this)));
  }

  protected private string|zero read_next(string find) // quick search
  {
    for (;;)
    {
      int i, j;

      if (buf=="" && !more_data()) return 0; // eof

      i=search(buf,find);
      if (i!=-1)
      {
	int j=i;
	while (j>=0 && buf[j]!='\n') j--; // find backwards

	if (buf!="" && buf[j+1]!='#')  // skip comments
	{
	  buf=buf[j+1..];
	  return read();
	}

	while ((i=search(buf,"\n",j+1))<0)
	  if (!more_data()) return 0; // eof

	buf = buf[i+1..];

	continue;
      }
      for(j=-1; (i=search(buf,"\n",j+1))>=0; j=i);
      buf = buf[j+1..];
      if (!more_data()) return 0; // eof
    }
  }

  //! Get the description of a terminal.
  //!
  //! @param term
  //!   The name of the terminal.
  //! @param maxrecurse
  //!   See @[Termcap()].
  //!
  //! @returns
  //!   Returns @expr{0@} if the terminal isn't found.
  Termcap|zero load(string term, int|void maxrecurse)
  {
    int|string|Termcap cap;

    LOCK;
    if (!has_index(cache, term))
    {
      if (!complete_index)
      {
	rewind();
	do
	  cap = read_next(term);
	while(cap && search(get_names(cap), term)<0);
      }
    }
    else if (intp(cap=cache[term])) {
      rewind(cap);
      cap = read();
    }
    UNLOCK;
    if (stringp(cap))
    {
      array(string) names = get_names(cap);
      if ((cap = Termcap(cap, this, maxrecurse)))
      {
	LOCK;
	foreach(names, string name)
	  cache[name] = [object(Termcap)]cap;
	UNLOCK;
      }
    }
    return objectp(cap) && [object(Termcap)]cap;
  }

  protected Termcap|zero `[](string name)
  {
    return load(name);
  }
}

//! Terminfo database for a single directory.
//!
//! Index the object with the name of a terminal to get a @[Terminfo] object,
//! or @expr{0@} if it isn't found. @[indices()] and @[values()] return all
//! names and terminals.
//!
//! @seealso
//!   @[MetaTerminfoDB], @[getTerminfo()]
class TerminfoDB {

  MUTEX

  protected private string dir;
  protected private mapping(string:Terminfo) cache = ([]);
  protected private int complete_index=0;

  protected string _sprintf(int c)
  {
    return sprintf("Stdio.Terminfo.TerminfoDB(%O)", dir);
  }

  // Find the file for a terminal. The name may come from an untrusted
  // source, and must not be used to get files outside of the directory.
  private string|zero find_file(string term)
  {
    if (!sizeof(term) || term[0] == '.' || String.width(term) > 8 ||
        sizeof((array)term & ({ '/', '\\', 0 })))
      return 0;
    foreach (({
               // Traditional Terminfo layout.
               dir + term[..0] + "/" + term,
               // MacOS X Terminfo layout.
               sprintf("%s%02x/%s", dir, term[0], term),
             }), string file) {
      .Stat s = file_stat(file);
      if (s && s->isreg) return file;
    }
    return 0;
  }

  //! @param dirname
  //!   The directory to use. Defaults to the first existing one of a number
  //!   of common places. The object is destructed if there is none.
  //!
  //! @throws
  //!   Throws an error if the directory can't be read.
  protected void create(string|void dirname)
  {
    if (!dirname)
    {
      // This is retained for compat.
      // Typical initialization is now via MetaTerminfoDB.
      foreach (({"/usr/share/lib/terminfo", "/usr/share/terminfo",
		 "/usr/share/termcap",
		 "/usr/lib/terminfo", "/usr/share/misc/terminfo",
		 "/lib/terminfo", "/etc/terminfo" }), string dn)
      {
	.Stat s = file_stat(dn);
	if (s && s->type=="dir")
	{
	  dirname = dn;
	  break;
	}
      }
      if (!dirname) {
	destruct(this);
	return;
      }
    }

    if(sizeof(dirname)<1 || dirname[-1]!='/')
      dirname += "/";

    if (!get_dir(dir = dirname))
      error("failed to read terminfo dir %O\n", dirname);
  }

  protected array(string) _indices()
  {
    LOCK;
    if (!complete_index) {
      foreach (get_dir(dir) || ({}), string a)
        // The directories have the first character as their name, or its
        // hexadecimal value on MacOS X.
        if (sizeof(a) == 1 ||
            (sizeof(a) == 2 && sscanf(a, "%*[0-9a-fA-F]%s", string rest) == 2 &&
             rest == ""))
          foreach (get_dir(dir+a) || ({}), string b)
            if (!has_index(cache, b) && find_file(b))
              cache[b] = 0;
      complete_index = 1;
    }
    UNLOCK;
    return sort(indices(cache));
  }

  protected array(object) _values()
  {
    return predef::map(_indices(),
                       lambda(string name) {
                         return cache[name] || Terminfo(find_file(name));
                       });
  }

  protected object(Terminfo)|zero load(string term)
  {
    object(Terminfo)|zero ti;

    LOCK;
    if (!(ti = cache[term]))
    {
      if (string file = find_file(term))
        cache[term] = ti = Terminfo(file);
    }
    UNLOCK;
    return ti;
  }

  protected Terminfo|zero `[](string name)
  {
    return load(name);
  }
}

//! Terminfo database that combines several directories. It's used in the same
//! way as @[TerminfoDB].
//!
//! @seealso
//!   @[defaultTerminfoDB()]
class MetaTerminfoDB {
  protected array(TerminfoDB) dbs = ({});

  //! @param dbs
  //!   Array with elements in priority order. Defaults to the directories
  //!   where different systems have them. Elements may be either
  //!   @mixed
  //!     @type TerminfoDB
  //!       An active @[TerminfoDB].
  //!     @type string
  //!       A directory that may exist and contain a terminfo database.
  //!   @endmixed
  //!
  //! @note
  //!   The object is destructed if there are no databases.
  protected void create(array(TerminfoDB|string)|void dbs)
  {
    if (!dbs) {
      // Terminfo locations in priority order.
      dbs = ({
	// Local terminfo.
	"/etc/terminfo",
	// Operating System terminfo.
	"/lib/terminfo", "/usr/lib/terminfo",
        "/boot/system/data/terminfo",
	// Extra terminfo. These are often symlinks to the above.
	"/usr/share/lib/terminfo", "/usr/share/terminfo",
	"/usr/share/termcap", "/usr/share/misc/terminfo",
      });
    }
    foreach(dbs, string|TerminfoDB db) {
      if (stringp(db)) {
	.Stat st = file_stat(db);
	if (!st || !st->isdir) continue;
	db = TerminfoDB(db);
      }
      if (!db) continue;
      this::dbs += ({ db });
    }
    // werror("TerminfoDBs: %O\n", this::dbs);
    if (!sizeof(this::dbs)) {
      destruct(this);
    }
  }

  protected array(string) _indices()
  {
    return sort(Array.uniq(predef::map(dbs, indices) * ({})));
  }

  protected array(Terminfo) _values()
  {
    mapping(string:Terminfo) all = ([]);
    foreach(reverse(dbs), TerminfoDB db)
      all |= mkmapping(indices(db), values(db));
    return predef::map(_indices(), all);
  }

  protected object(Terminfo)|zero `[](string name)
  {
    foreach(dbs, TerminfoDB db) {
      Terminfo ti = db[name];
      if (ti) return ti;
    }
    return 0;
  }
}

MUTEX

protected private Termcap|Terminfo defterm;
protected private TermcapDB deftermcap;
protected private MetaTerminfoDB defterminfo;

//! Returns the termcap database of the system, see @[TermcapDB()], or
//! @expr{0@} if there is none. Many modern systems only have terminfo.
//!
//! @seealso
//!   @[defaultTerminfoDB()], @[getTermcap()]
TermcapDB|zero defaultTermcapDB()
{
  TermcapDB tcdb;
  LOCK;
  catch { tcdb = deftermcap || (deftermcap = TermcapDB()); };
  UNLOCK;
  return tcdb;
}

//! Returns the terminfo database of the system, or @expr{0@} if there is
//! none.
//!
//! @seealso
//!   @[defaultTermcapDB()], @[getTerminfo()]
MetaTerminfoDB|zero defaultTerminfoDB()
{
  MetaTerminfoDB tidb;
  LOCK;
  catch { tidb = defterminfo || (defterminfo = MetaTerminfoDB()); };
  UNLOCK;
  return tidb;
}

//! Returns the description of the terminal @[term] from the termcap database
//! of the system, or @expr{0@} if it isn't found.
//!
//! @seealso
//!   @[getTerm()], @[getTerminfo()]
Termcap|zero getTermcap(string term)
{
  TermcapDB tcdb = defaultTermcapDB();
  return tcdb && tcdb[term];
}

//! Returns the description of the terminal @[term] from the terminfo database
//! of the system, or @expr{0@} if it isn't found.
//!
//! @seealso
//!   @[getTerm()], @[getTermcap()]
Terminfo|zero getTerminfo(string term)
{
  object(MetaTerminfoDB)|zero tidb = defaultTerminfoDB();
  return tidb && tidb[term];
}

//! Returns the description of a terminal.
//!
//! @param term
//!   The name of the terminal. If it's left out, the terminal that the
//!   program runs in is used. It's given by the environment variable
//!   @tt{TERMCAP@}, if that contains a termcap entry, and otherwise by
//!   @tt{TERM@}. The result is remembered, so later changes of the variables
//!   have no effect.
//!
//! @returns
//!   The terminal is looked up in the terminfo database, and then in the
//!   termcap database. If it isn't found, or if no terminal is given, the
//!   description of the terminal @expr{"dumb"@} is returned. It has 80
//!   columns and hardly any other capabilities.
//!
//! @note
//!   Names that contain @expr{"/"@} are never found, so it's safe to use a
//!   name from an untrusted source.
//!
//! @seealso
//!   @[getTerminfo()], @[getTermcap()]
Termcap|Terminfo getTerm(string|void term)
{
  if (!term) {
    object(Termcap)|object(Terminfo)|zero t = defterm;
    if (!t)
    {
      string tc = getenv("TERMCAP");
      if (mixed err = catch {
	t = tc && sizeof(tc) && tc[0] != '/' && Termcap(tc);
        }) {
        master()->handle_error(err);
      }
      if (!t)
	t = getTerm(getenv("TERM") || "dumb");
      LOCK;
      if (!defterm)
	defterm = t;
      UNLOCK;
    }
    return t;
  }
  return getTerminfo(term) || getTermcap(term) || getFallbackTerm(term);
}

// The terminal to use when a terminal isn't found.
protected Termcap|Terminfo getFallbackTerm(string term)
{
  return (term=="dumb"? Termcap("dumb:\\\n\t:am:co#80:do=^J:") :
	  getTerm("dumb"));
}

protected int is_tty_cache;

//! Returns @expr{1@} if @[Stdio.stdin] is connected to an interactive
//! terminal that can handle backspacing, carriage return without
//! linefeed, and the like, and otherwise @expr{0@}.
//!
//! This is the case for all terminals except those where the environment
//! variable @tt{TERM@} is @expr{"dumb"@} or @expr{"emacs"@}. On Windows only
//! the variable is checked. The result is remembered.
int(0..1) is_tty()
{
  if(!is_tty_cache)
  {
#ifdef __NT__
    is_tty_cache=1;
#else
    is_tty_cache=!!.stdin->tcgetattr();
#endif
    if(!is_tty_cache)
    {
      is_tty_cache=-1;
    }else{
      switch(getenv("TERM"))
      {
        case "dumb":
        case "emacs":
          is_tty_cache=-1;
      }
    }
  }
  return is_tty_cache>0;
}
