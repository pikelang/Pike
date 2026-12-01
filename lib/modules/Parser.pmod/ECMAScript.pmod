#pike __REAL_VERSION__

//! ECMAScript/JavaScript token parser based on ECMAScript 2017
//! (ECMA-262), chapter 11: Lexical Grammar.

protected constant keywords = (<
  "await", "break", "case", "catch", "class", "const", "continue",
  "debugger", "default", "delete", "do", "else", "export", "extends",
  "finally", "for", "function", "if", "import", "in", "instanceof",
  "new", "return", "super", "switch", "this", "throw", "try", "typeof",
  "var", "void", "while", "with", "yield",
>);

// Division can't follow these, so any slash starts a regexp.
protected constant punctuators = (<
  "{", /*"}",*/ "(", /*")",*/ "[", /*"]",*/ ".", "...", ";", ",", "<", ">",
  "<=", ">=", "==", "!=", "===", "!==", "+", "-", "*", "%", "**",
  "++", "--", "<<", ">>", ">>>", "&", "|", "^", "!", "~", "&&", "||",
  "?", ":", "=", "+=", "-=", "**=", "<<=", ">>=", ">>>=", "&=", "|=",
  "^=", "=>", "/", "/=",
>);

//! Return whether @[c] is a white-space or line terminator
//! character or not.
int(0..1) is_whitespace(int c) {
  return (< 0x9, 0xa, 0xb, 0xc, 0xd, 0x20, 0xa0, 0x1680, 0x2000, 0x2001, 0x2002,
            0x2003, 0x2004, 0x2005, 0x2006, 0x2007, 0x2008, 0x2009,
            0x200a, 0x2028, 0x2029, 0x202f, 0x205f, 0x3000, 0xfeff >)[c];
}

//! Splits the ECMAScript source @[data] in tokens.
array(string) split(string data)
{
  if( has_prefix(data, "\357\273\277") )
    data = utf8_to_string(data);

  int pos;
  array(string) ret = ({});
  // Unterminated strings, templates and comments extend to the end
  // of the input; their scanners stop at len.
  int len = sizeof(data);
  data += "\0\0\0";

  while(1)
  {
    int start = pos;

    switch(data[pos])
    {
    case 0:
      return ret;

    case '\r':
    case '\n':
    case 0xfeff:
    case 0x2028:
    case 0x2029:
      pos++;
      break;

    case '.':
      pos++;
      if( data[pos]=='.' && data[pos+1]=='.' ) {
        pos+=2;
        break;
      }
      if( data[pos]<'0' || data[pos]>'9' ) break;
      // .NNN literal: leading dot already consumed
      while( (< '0','1','2','3','4','5','6','7','8','9' >)[data[++pos]] );
      if( (< 'e', 'E' >)[data[pos]] ) {
        pos++;
        if( (< '+', '-' >)[data[pos]] ) pos++;
        while( (< '0','1','2','3','4','5','6','7','8','9' >)[data[++pos]] );
      }
      break;
    case '0'..'9':
      // Hexdigit
      if( data[pos]=='0' && (< 'x', 'X' >)[data[pos+1]] ) {
	pos += 2;
	while( (< '0','1','2','3','4','5','6','7','8','9',
		  'a','b','c','d','e','f','A','B','C','D',
                  'E','F' >)[data[++pos]] );
        break;
      }
      else if( data[pos]=='0' && (< 'b', 'B' >)[data[pos+1]] ) {
        pos += 2;
        while( (< '0', '1' >)[data[++pos]] );
        break;
      } else {

        // Octal marker
        if( data[pos]=='0' && (< 'o', 'O' >)[data[pos+1]] )
          pos += 2;

        // Decimal point handled separately to not consume 5.. as one token.
        while( (< '0','1','2','3','4','5','6','7','8','9' >)[data[++pos]] );
        if( data[pos]=='.' )
          while( (< '0','1','2','3','4','5','6','7','8','9' >)[data[++pos]] );
      }

      if( (< 'e', 'E' >)[data[pos]] ) {
	pos++;
	if( (< '+', '-' >)[data[pos]] ) pos++;
	while( (< '0','1','2','3','4','5','6','7','8','9' >)[data[++pos]] );
      }
      break;

    case '\'':
    case '"':
      // We don't need to parse \x12 \x1234 or \x{0} for splitting
      {
        int quote = data[pos];
        while( ++pos < len && data[pos]!=quote )
          if( data[pos]=='\\' ) pos++;
        pos = min(pos+1, len);
      }
      break;

    case '`':
      array stack = ({ "template" });
      // The stack tracks nesting: "template" for template text,
      // "expr" for a ${...} substitution and "brace" for a {...}
      // inside a substitution.
      while( ++pos < len ) {
        if( stack[-1] == "template" ) {
          switch( data[pos] ) {
          case '\\':
            // Skip the escaped character, so that \` and \${ are
            // literal and \\ does not escape what follows it.
            pos++;
            break;
          case '`':
            stack = stack[..<1];
            break;
          case '$':
            if( data[pos+1]=='{' ) {
              stack += ({ "expr" });
              pos++;
            }
            break;
          }
        } else {
          switch( data[pos] ) {
          case '`':
            stack += ({ "template" });
            break;
          case '{':
            stack += ({ "brace" });
            break;
          case '}':
            stack = stack[..<1];
            break;
          }
        }
        if( !sizeof(stack) )
          break;
      }
      pos = min(pos+1, len);
      break;

    case '/':
      pos++;
      switch(data[pos])
      {
      case '/':
        while( !((< '\n', '\r', 0x2028, 0x2029, 0 >)[data[pos++]]) );
        pos--;
        break;

      default:

        int regexp_context() {
          int p = 0;
          string t;
          while( ++p ) {
            if( sizeof(ret)<p ) return 1;
            t = ret[-p];
            if( is_whitespace(t[0]) ) continue;
            if( has_prefix(t, "//") || has_prefix(t, "/*") ) continue;
            break;
          };

          return keywords[t] || punctuators[t];
        };
        // Scan a RegularExpressionLiteral body starting at @[p] (ie
        // just after the leading slash). Returns the position just
        // after the literal and its flags, or 0 if it isn't
        // terminated before the end of the line.
        int scan_regexp(int p) {
          int in_range = 0;

        loop:while( 1 ) {
            switch( data[p] ) {
            case 0:
            case '\n': case '\r': case 0x2028: case 0x2029:
              return 0;
            case '\\':
              p++;
              if( (< 0, '\n', '\r', 0x2028, 0x2029 >)[data[p]] ) return 0;
              break;
            case '/':
              if(!in_range) {
                p++;
                break loop;
              }
              break;
            case '[':
              in_range=1;
              break;
            case ']':
              in_range=0;
              break;
            }
            p++;
          }

          // Really all of ID_Continue
          while( (< 'd', 'g', 'i', 'm', 's', 'u', 'v', 'y' >)[data[p]] ) p++;

          //          werror("%O\n", data[start..p-1]);
          return p;
        };

        int end;
        if( regexp_context() && (end = scan_regexp(pos)) )
          pos = end;
        else if( data[pos]=='=' )
          // DivideAssign (/=).
          pos++;
        break;

      case '*':
        // pos is at the '*' of the opening "/*", so start looking
        // for the terminator after it ("/*/" is not a comment).
        pos++;
        while( pos < len && !(data[pos]=='*' && data[pos+1]=='/') )
          pos++;
        pos = min(pos+2, len);
        break;
      }
      break;

      // FIXME: Leading character can be UnicodeEscapeSequence ( \u%x
      // or \u{%x} )
      // FIXME: Should include all UnicodeIDStart
    case '#':
      pos++;
      // fallthrough
    case 'a'..'z':
    case 'A'..'Z':
    case '_':
    case '$':
      while(1) {
	switch(data[pos]) {
          // FIXME: Character can be UnicodeEscapeSequence ( \u%x or
          // \u{%x} )
          // FIXME: Should include all UnicodeIDContinue
        case 0x200c: case 0x200d: // ZWNJ, ZWJ
	case 'a'..'z':
	case 'A'..'Z':
	case '0'..'9':
        case '_':
        case '$':
	  pos++;
	  continue;
	}
	break;
      }
      break;

    case '<': case '>':
      pos++;
      if( (< '<', '=', '>' >)[data[pos]]) pos++;
      if( data[pos]=='>' ) pos++;
      if( data[pos]=='=' ) pos++;
      break;

    case '*':
      if(data[pos+1]=='*') pos++;
      // fallthrough
    case '+': case '-':
    case '%':
    case '&': case '|': case '^':
      pos ++;
      if( (< '+', '-', '&', '|' >)[data[pos]] && data[pos]==data[pos-1])
        pos++;
      if( data[pos]=='=' ) pos++;
      break;

    case '=':
      if( data[pos+1]=='>' ) { pos+=2; break; }
      // Fallthrough
    case '!':
      pos++;
      if(data[pos]=='=') pos++;
      if(data[pos]=='=') pos++;
      break;

    case '(': case ')':
    case '[': case ']':
    case '{': case '}':
    case ':': case ';':
    case '~':
    case ',':
    case '@': // Not valid in Javascript, but used in eg JSONPath.
      pos++;
      break;

    case '?':
      pos++;
      if( data[pos]=='?' ) {
        pos++;
        if( data[pos]=='=' ) pos++;
      } else if( data[pos]=='.' ) {
        pos++;
      }
      break;

    default:

      // White spaces
      if( is_whitespace(data[pos]) )
      {
        while( is_whitespace(data[++pos]) );
        break;
      }

      error("%O\nParser error at %d (%O).\n", ret[<10..], pos, data[pos..pos+20]);
    }

    ret += ({ data[start..pos-1] });
  }
}
