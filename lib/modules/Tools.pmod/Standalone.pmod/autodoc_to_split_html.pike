#pike __REAL_VERSION__

inherit .autodoc_to_html;

constant description = "AutoDoc XML to splitted HTML converter.";

//! AutoDoc XML to splitted HTML converter.

/* Todo:
 *
 *   * List of classes (and modules?) that inherit the class (or module?).
 *
 *   * Inherited enums, variables and constants.
 *
 *   * Inherited functions and classes.
 */

mapping (string:Node) refs   = ([ ]);
string default_namespace;

string extra_prefix = "";
string low_image_prefix()
{
  return ::image_prefix();
}
string image_prefix()
{
  return extra_prefix + ::image_prefix();
}

int unresolved;
mapping profiling = ([]);
#define PROFILE int profilet=gethrtime
#define ENDPROFILE(X) profiling[(X)] += gethrtime()-profilet;

constant navigation_js = #"
/* Functions for rendering the navigation has been moved to a script */";

string encode_json(mixed val)
{
  return Standards.JSON.encode(val,Standards.JSON.PIKE_CANONICAL);
}

string cquote(string n)
{
  string ret="";
  // n = replace(n, ([ "&gt;":">", "&lt;":"<", "&amp;":"&" ]));
  while(sscanf((string)n,"%[._a-zA-Z0-9]%c%s",string safe, int c, n)==3) {
    switch(c) {
    default:  ret += sprintf("%s_%02X",safe,c); break;
    case '+': ret += sprintf("%s_add",safe); break;
    case '`': ret += sprintf("%s_backtick",safe);  break;
    case '=': ret += sprintf("%s_eq",safe); break;
    }
  }
  ret += n;
  // Make sure "index.html" is free...
  if (has_suffix(ret, "index")) ret = "_" + ret;
  return ret;
}

// This splits references, but leaves "..+" intact (mainly for refs to `[..]).
array(string) split_reference(string what) {
    array(string) r = what/".";

    for (int i = 1; i < sizeof(r) - 1; i++) {
        if (r[i] == "") {
            int j = i+1;

            while (j < sizeof(r) - 1 && r[j] == "") j++;

            r[i-1] = sprintf("%s.%s%s", r[i-1], "."*(j-i), r[j]);
            r = r[..i-1] + r[j+1..];
            i--;
        }
    }

    return r;
}

string create_reference(string from, string to, string text,
                        string xlink_namespace_prefix = "") {
  array a = (to/"::");
  switch(sizeof(a)) {
  case 2:
    if (sizeof(a[1])) {
      // Split trailing module path.
      a = a[0..0] + split_reference(a[1]);
    } else {
      // Get rid of trailing "".
      a = a[0..0];
    }
    a[0] += "::";
    break;
  case 1:
    a = split_reference(a[0]);
    break;
  default:
    error("Bad reference: %O\n", to);
  }
  Node n = refs[to];
  string name;
  if (!n) {
    werror("Referenced node not found for reference from %O to %O\n",
           from, to);
  } else {
    name = n->name;
    if ((< "variable", "constant", "typedef" >)[n->type]) {
      a = a[..sizeof(a)-2];
    }
  }
  return "<a class='ms reference' " +
    xlink_namespace_prefix +
    "href='" +
    "../"*max(sizeof(from/"/") - 2, 0) + map(a, cquote)*"/" + ".html" +
    (name?"#" + cquote(name):"") +
    "'>" +
    String.trim(text) + "</a>";
}

multiset missing = (< "foreach", "catch", "throw", "sscanf", "gauge", "typeof" >);

ADT.Stack pending_inherits;

//! Documentation node.
class Node
{
  string type;
  string name;
  string data;
  array(Node) class_children  = ({ });
  array(Node) module_children = ({ });
  array(Node) enum_children = ({ });
  array(Node) directive_children = ({ });
  array(Node) method_children = ({ });
  array(Node) member_children = ({ });
  array(Node) operator_children = ({ });
  array(array(string|Node)) inherits = ({});
  array(Node) children = ({});
  array(string) modifiers = ({});

  Node parent;

  protected string _sprintf(int t) {
    return sprintf("Node(%O,%O,%d)", type, name, data?sizeof(data):0);
  }

  protected void create(string _type, string _name, string _data,
			void|Node _parent)
  {
    //if (_type == "class" && search(_data, "<modifiers>") > -1) {
    //  werror("\n\n\n----\n%s\n-------\n\n\n", _data);
    //}
    if ((< "method", "enum", "variable", "constant", "typedef" >)[_type]  &&
        search(_data, "<modifiers>") > -1)
    {
      //werror("%s:%s: %s\n", _type, _name, _data);
      Parser.HTML pp = Parser.HTML();
      function cb_modifier = lambda (Parser.HTML p, mapping m, string cc) {
        modifiers += ({ p->tag_name() });
        return ({ "" });
      };

      pp->add_containers(([
        "modifiers": lambda (Parser.HTML p, mapping a, string cc) {
          pp->clear_containers();
          pp->add_tags(([
            "protected" : cb_modifier,
            "private"   : cb_modifier,
            "static"    : cb_modifier
          ]));
          return cc;
        }
      ]));
      pp->finish(_data);
    }

    if(!_type || !_name) throw( ({ "No type or name\n", backtrace() }) );
    type = _type;
    name = _name;
    parent = _parent;

    data = get_parser()->finish( _data )->read();

    string path = raw_class_path();
    refs[path] = this;

    sort(map(class_children->name, lower_case), class_children);
    sort(map(module_children->name, lower_case), module_children);
    sort(map(enum_children->name, lower_case), enum_children);
    sort(map(directive_children->name, lower_case), directive_children);
    sort(map(method_children->name, lower_case), method_children);
    sort(map(member_children->name, lower_case), member_children);

    method_children = check_uniq(method_children);

    foreach(method_children;int i; Node m)
    {
      if( Tools.AutoDoc.PikeObjects.lfuns[m->name] )
      {
        method_children[i] = 0;
        operator_children += ({ m });
      }
      else if( (<"create","_destruct">)[m->name] )
      {
        /*if( m->name == "create" )
          _children -= ({ m });*/
        string d;
        sscanf(m->data, "%*s<docgroup%s/docgroup>", d);
        if(d)
          data += "<docgroup" + d + "/docgroup>";
      }
    }
    method_children -= ({0});

    data = make_faked_wrapper(data);
  }

  protected mapping(string:Node)|zero lookup_tab;

  //! Lookup a single symbol in the current node.
  object(Node)|zero low_lookup(string sym)
  {
    if (has_suffix(sym, "()") && (sym != "`()")) {
      sym = sym[..<2];
    }
    if ((sym == "") || (sym == "this")) return this;
    if (!lookup_tab) {
      lookup_tab = ([]);
      foreach(({ class_children, module_children, enum_children,
                 directive_children, method_children, member_children,
              }), array(Node)|zero children) {
        if (children && sizeof(children)) {
          lookup_tab += mkmapping(children->name, children);
        }
      }
    }
    return lookup_tab[sym];
  }

  //! Perform a lexical lookup rooted in the current node.
  object(Node)|zero lookup(string reference)
  {
    // Split the reference on any combination of '.' and '->',
    // but not on the operators '`[..]' or '`->'.
    array(string) a =
      replace(reference,
              ({ "`->", "->", "`[..]", ".", }),
              ({ "`->", "\0", "`[..]", "\0", }))/"\0";
    object(Node)|zero orig = this;
    while(orig) {
      object(Node)|zero n = orig;
      foreach(a, string sym) {
        n = n->low_lookup(sym);
        if (!n) break;
      }
      if (n) return n;
      orig = orig->parent;
    }
    return UNDEFINED;
  }

  array(Node) check_uniq(array children) {
    array names = children->name;
    foreach(Array.uniq(names), string n)
      if(sizeof(filter(names, lambda(string in) { return in==n; }))!=1) {
        string|zero d="";
        Parser.HTML parser = Parser.HTML();
        parser->case_insensitive_tag(1);
        parser->xml_tag_syntax(3);
        parser->add_container("docgroup",
          lambda(Parser.HTML p, mapping m, string c) {
            d += sprintf("%s%s</docgroup>", render_tag("docgroup", m), c);
            return "";
          });

        foreach(children, Node c)
          if(c->name==n) parser->feed(c->data);
        parser->finish();
        d = make_faked_wrapper(d);

        foreach(children; int i; Node c)
          if(c->name==n) {
            if(d) {
              c->data = d;
              d = 0;
            }
            else children[i] = 0;
          }
        children -= ({ 0 });
      }
    return children;
  }

  protected string parse_node(Parser.HTML p, mapping m, string c) {
    if(!m->name) error("Unnamed %O %O\n", p->tag_name(), m);

    this[p->tag_name()+"_children"] +=
      ({ Node( p->tag_name(), m->name, c, this ) });
    return "";
  }

  protected Node add_ref(string path, string type, string name,
                         string data, Node n, string c)
  {
    refs[path + name] = Node(type, name, data, n);
    if (type == "inherit") {
      Parser.HTML()->
        add_containers(([ "classname":
                          lambda(Parser.HTML p, mapping m, string c) {
                            string resolved;
                            if (resolved = m->resolved) {
                              resolved = Parser.parse_html_entities(resolved);
                              Node nn = refs[resolved];
                              if (nn) {
                                nn->children += ({ n });
                              } else {
                                pending_inherits->push(({ resolved, n }));
                              }
                            }
                            n->inherits += ({
                              ({
                                name, c, resolved,
                              })
                            });
                          },
                       ]) )->finish(c);
    }
    return refs[path + name];
  }

  array(string)|zero my_parse_docgroup(Parser.HTML p, mapping m, string c)
  {
    foreach(({"homogen-name", "belongs"}), string attr) {
      if (m[attr]) m[attr] = Parser.parse_html_entities(m[attr]);
    }
    if(m["homogen-type"]) {
      switch( m["homogen-type"] ) {

      case "method":
        if( m["homogen-name"] ) {
          string name = m["homogen-name"];
          if(m->belongs) {
            if(m->belongs[-1]==':') name = m->belongs + name;
            else name = m->belongs + "." + name;
          }
          method_children +=
            ({ Node( "method", name, c, this ) });
          return ({ "" });
        }

        // Several different methods documented with the same blurb.
        array names = ({});
        Parser.HTML parser = Parser.HTML();
        parser->case_insensitive_tag(1);
        parser->xml_tag_syntax(3);
        parser->add_tag("method",
                        lambda(Parser.HTML p, mapping m) {
                          names += ({ Parser.parse_html_entities(m->name) });
                        } );
        parser->finish(c);
        foreach(Array.uniq(names) - ({ 0, "" }), string name) {
          method_children +=
            ({ Node( "method", name, c, this ) });
        }
        return ({ "" });
        break;

      case "directive":
        if( m["homogen-name"] ) {
          string name = m["homogen-name"];
          directive_children +=
            ({ Node( "directive", name, c, this ) });
          return ({ "" });
        }

        // Several different directives documented with the same blurb.
        array directives = ({});
        Parser.HTML dirparser = Parser.HTML();
        dirparser->case_insensitive_tag(1);
        dirparser->xml_tag_syntax(3);
        dirparser->add_tag("directive",
                           lambda(Parser.HTML p, mapping m) {
                             directives += ({
                               Parser.parse_html_entities(m->name)
                             });
                           } );
        dirparser->finish(c);
        foreach(Array.uniq(directives) - ({ 0, "" }), string name) {
          directive_children +=
            ({ Node( "directive", name, c, this ) });
        }
        return ({ "" });
        break;

      case "constant":
      case "variable":
      case "typedef":
      case "inherit":
        string path = raw_class_path();
        if(sizeof(path) && (path[-1] != ':')) path += ".";

        if(!m["homogen-name"]) {
          Parser.HTML()->add_tags
            ( ([ "constant":
                 lambda(Parser.HTML p, mapping m, string c) {
                   string name = Parser.parse_html_entities(m->name);
                   member_children +=
                     ({ add_ref(path, "constant", name, "", this, c) });
                 },
                 "variable":
                 lambda(Parser.HTML p, mapping m, string c) {
                   string name = Parser.parse_html_entities(m->name);
                   member_children +=
                     ({ add_ref(path, "variable", name, c || "", this, "") });
                 },
                 "typedef":
                 lambda(Parser.HTML p, mapping m, string c) {
                   string name = Parser.parse_html_entities(m->name);
                   member_children +=
                     ({ add_ref(path, "typedef", name, c || "", this, "") });
                 },
                 "inherit":
                 lambda(Parser.HTML p, mapping m, string c) {
                   if (m->name) {
                     string name = Parser.parse_html_entities(m->name);
                     add_ref(path, "inherit", name, "", this, c);
                   }
                 }
            ]) )->finish(c);
        }
        else {
          if (m["homogen-type"] == "inherit") {
            add_ref(path, m["homogen-type"], m["homogen-name"],
                    "", this, c);
          } else {
            member_children +=
              ({ add_ref(path, m["homogen-type"], m["homogen-name"],
                         "", this, c || "") });
          }
        }
        break;

      }
    }

    return 0;
  }

  protected Parser.HTML get_parser() {
    Parser.HTML parser = Parser.HTML();

    parser->case_insensitive_tag(1);
    parser->xml_tag_syntax(3);

    parser->add_container("docgroup", my_parse_docgroup);
    parser->add_container("module", parse_node);
    parser->add_container("class",  parse_node);
    parser->add_container("enum",  parse_node);

    return parser;
  }

  string make_faked_wrapper(string s)
  {
    if (type=="appendix")
      return "<appendix name='" + Parser.encode_html_entities(name) + "'>" +
        s + "</appendix>";

    if((type == "method") || (type == "directive"))
      s = sprintf("<docgroup homogen-type='%s' homogen-name='%s'>\n"
                  "%s\n</docgroup>\n",
                  type,
                  Parser.encode_html_entities(name), s);
    else
      s = sprintf("<%s name='%s'>\n%s\n</%s>\n",
                  type, Parser.encode_html_entities(name), s, type);
    if(parent)
      return parent->make_faked_wrapper(s);
    else
      return s;
  }

  string _make_filename_low;
  string make_filename_low()
  {
    if(_make_filename_low) return _make_filename_low;
    if (type == "namespace") {
      _make_filename_low = parent->make_filename_low()+"/"+cquote(name+"::");
    } else {
      _make_filename_low = parent->make_filename_low()+"/"+cquote(name);
    }
    return _make_filename_low;
  }

  string make_filename()
  {
    return make_filename_low()+".html";
  }

  string make_index_filename()
  {
    if((type == "method") || (type == "directive") || (type == "enum")) {
      return parent->make_index_filename();
    }
    // NB: We need the full path for the benefit of the exporter.
    return make_filename_low() + "/index";
  }

  string make_load_index_filename()
  {
    if((type == "method") || (type == "directive") || (type == "enum")) {
      return parent->make_load_index_filename();
    }
    // NB: We need the full path for the benefit of the exporter.
    return make_filename_low() + "/load_index.js";
  }

  string make_parent_index_filename()
  {
    if (parent) return parent->make_index_filename();
    return make_index_filename();
  }

  string low_make_link(string to, int|void extra_levels)
  {
    // FIXME: Optimize the length of relative links
    if (extra_levels < 0) return to;
    int num_segments = sizeof(make_filename()/"/") + extra_levels - 1;
    return ("../"*num_segments)+to;
  }

  string make_link(Node to, int|void extra_levels)
  {
    string fn = to->make_filename() + "#" + cquote(to->name);
    if ((< "variable", "constant", "typedef" >)[to->type]) {
      fn = to->parent->make_filename() + "#" + cquote(to->name);
    }
    return low_make_link(fn, extra_levels);
  }

  array(Node) get_ancestors()
  {
    PROFILE();
    array tmp = ({ this }) + parent->get_ancestors();
    ENDPROFILE("get_ancestors");
    return tmp;
  }

  string my_resolve_reference(string _reference, mapping vars)
  {
    array(string)|zero resolved = vars->resolved && vars->resolved/"\0";
    if(default_namespace && has_prefix(_reference, default_namespace+"::") &&
       resolved) {
      string short_ref = _reference[sizeof(default_namespace)+2..];
      object(Node)|zero other = lookup(short_ref);
      if (!other || (other == refs[resolved[0]])) {
        // The shortened name is valid
        _reference = short_ref;
      }
    }

    if(vars->param)
      return "<code class='reference param'>" + _reference + "</code>";

    if (resolved) {
      foreach (resolved, string resolution) {
        Node res_obj;

        if(res_obj = refs[resolution]) {
          // FIXME: Assert that the reference is correct?
          return create_reference(make_filename(),
                                  res_obj->raw_class_path(),
                                  _reference);
        }

        // Might be a reference to a parameter.
        // Try cutting of the last section, and retry.
        array(string) tmp = resolution/".";
        if ((sizeof(tmp) > 1) && (res_obj = refs[tmp[..sizeof(tmp)-2]*"."])) {
          if (res_obj == this) {
            return "<code class='reference paramref'>" + _reference +
                   "</code>";
          }
          return create_reference(make_filename(),
                                  res_obj->raw_class_path(),
                                  _reference);
        }

        if (has_index(refs, resolution) &&
            (verbosity >= Tools.AutoDoc.FLAG_VERBOSE)) {
          werror("Reference %O (%O) is %O!\n",
                 _reference, resolution, refs[resolution]);
        }
      }
      if (!missing[vars->resolved] && !has_prefix(_reference, "lfun::") &&
          verbosity) {
        werror("Missed reference %O (%{%O, %}) in %s\n",
               _reference, resolved||({}), make_class_path());
#if 0
        werror("Potential refs:%O\n",
               sort(map(resolved,
                        lambda (string resolution) {
                          return filter(indices(refs),
                                        glob(resolution[..sizeof(resolution)/2]+
                                             "*", indices(refs)[*]));
                        }) * ({})));
#endif /* 0 */
      }
      unresolved++;
    }
    return "<code class='reference unresolved'>" + _reference +
           "</code>";
  }

  string _make_class_path;
  string _raw_class_path;
  string make_class_path(void|int(0..1) header)
  {
    if(_make_class_path) return _make_class_path;
    array a = reverse(parent->get_ancestors());
    if (parent->type == "enum") a = a[..<1];

    _make_class_path = "";
    _raw_class_path = "";
    foreach(a, Node n)
    {
      // Hide most namepaces from the class path.
      if (n->type == "namespace") {
        _raw_class_path += n->name + "::";
        if ((<"","lfun">)[n->name]) {
          _make_class_path += n->name + "::";
        }
      } else {
        _raw_class_path += n->name + ".";
        _make_class_path += n->name;
        if(n->type=="class")
          _make_class_path += "()->";
        else if(n->type=="module")
          _make_class_path += ".";
      }
    }
    _make_class_path += name;
    _raw_class_path += name;

    if(type=="method") {
      _make_class_path += "()";
    } else if (type == "namespace") {
      _make_class_path += "::";
      _raw_class_path += "::";
    }

    return _make_class_path;
  }
  string raw_class_path(void|int(0..1) header)
  {
    if(_raw_class_path) return _raw_class_path;
    make_class_path(header);
    return _raw_class_path;
  }

  string low_make_classic_navbar(array(Node) children, string what,
                                 int|void extra_levels)
  {
    if(!sizeof(children)) return "";

    String.Buffer res = String.Buffer(3000);
    res->add("<b class='head'>", what, "</b>\n"
             "<div class='sidebar'>"
             "<div style='margin-left:0.5em;'>\n");

    foreach(children, Node node)
    {
      string my_name = Parser.encode_html_entities(node->name);
      if(node->type=="method") {
        my_name+="()";
        if (node == this) {
          my_name="<b class='head'>"+my_name+"</b>";
        }
      } else if (node->type == "namespace") {
        my_name="<b>"+my_name+"::</b>";
      }
      else
        my_name="<b>"+my_name+"</b>";

      if(node==this)
        res->add(my_name);
      else
        res->add( "<a href='", make_link(node, extra_levels), "'>",
                  my_name, "</a>\n" );
    }
    res->add("</div></div>\n");
    return (string)res;
  }

  string make_hier_list(Node node, int|void extra_levels)
  {
    string res="";

    if(node)
    {
      if(node->type=="namespace" && node->name==default_namespace)
        node = node->parent;
      res += make_hier_list(node->parent, extra_levels);

      string my_class_path =
        (node->is_TopNode)?"Top":node->make_class_path();

      string eclass = node->is_TopNode ? "top" : "";

//werror("my_class_path: %s\n", my_class_path);

      if(node == this) {
        if (eclass == "")
          eclass = "selected";

        res += sprintf("<b class='%s head'>%s</b>\n", eclass,
                       Parser.encode_html_entities(my_class_path));
      }
      else {
        if (eclass != "")
          eclass = " class='" + eclass + " head'";
        else
          eclass = " class='head'";
        res += sprintf("<a href='%s'><b%s>%s</b></a>\n",
                       make_link(node, extra_levels), eclass,
                       Parser.encode_html_entities(my_class_path));
      }
    }
    return res;
  }

  string make_classic_navbar(int|void extra_levels)
  {
    string res="";

    res += make_hier_list(this, extra_levels);

    res += low_make_classic_navbar(module_children, "Modules", extra_levels);
    res += low_make_classic_navbar(class_children, "Classes", extra_levels);

    return res;
  }

  string make_navbar_low(Node root)
  {
    string res="";

    res += make_hier_list(root);

    return res +
      "<script></script>\n"
      "<noscript>\n"
      "<div class='sidebar'>\n"
      "<a href='" + low_make_link(make_index_filename() + ".html") + "'>"
      "<b>Symbol index</b></a><br />\n"
      "</div>\n"
      "</noscript>\n";
  }

  string make_navbar()
  {
    if((type == "method") || (type == "directive"))
      return make_navbar_low(parent);
    else
      return make_navbar_low(this);
  }

  string low_make_index_js(string name, array(Node) nodes)
  {
    if (!sizeof(nodes)) return "";
    array(mapping(string:string)) a =
      map(nodes,
          lambda(Node n) {
            return ([ "name":n->name,
                      "link":n->make_filename() ]);
          });
    sort(map(a->name, lower_case), a);
    return sprintf("add_%s(%s);\n", name, encode_json(a));
  }

  string low_make_index_js2(string name, array(Node) nodes)
  {
    if (!sizeof(nodes)) return "";
    array(mapping(string:string)) a =
      map(nodes,
          lambda(Node n) {
            return ([ "name":n->name,
                      "link":make_link(n, -1),
                      "modifiers":sizeof(n->modifiers) && n->modifiers || Val.null ]);
          });
    sort(map(a->name, lower_case), a);
    return sprintf(".addChildren('%s', %s)\n", name, encode_json(a));
  }

  string make_index_js()
  {
    array(Node) member_children = this::member_children;

    if (sizeof(enum_children)) {
      // Make enum constants visible in the same context
      // as the enum name.
      foreach(enum_children->member_children, array(Node) children) {
        member_children += children;
      }
      sort(map(member_children->name, lower_case), member_children);
    }
#if 1
    string cp = make_class_path();
    string res = "// Class path " + cp + "\n";


    res += "PikeDoc.registerSymbol('" + cp + "', PikeDoc.isInline)\n";

#define LOW_MAKE_INDEX_JS(CHILDREN) do {                         \
      res += low_make_index_js2(((#CHILDREN)/"_")[0], CHILDREN); \
    } while (0)

    LOW_MAKE_INDEX_JS(module_children);
    LOW_MAKE_INDEX_JS(class_children);
    LOW_MAKE_INDEX_JS(enum_children);
    LOW_MAKE_INDEX_JS(directive_children);
    LOW_MAKE_INDEX_JS(method_children);
    LOW_MAKE_INDEX_JS(operator_children);
    LOW_MAKE_INDEX_JS(member_children);

#undef LOW_MAKE_INDEX_JS

    res += ".finish();\n";

    return res;

#else
    string res = "// Direct symbols for " + make_class_path() + ".\n\n";

#define LOW_MAKE_INDEX_JS(CHILDREN) do {                                \
      res += low_make_index_js(#CHILDREN, CHILDREN);                    \
    } while (0)

    LOW_MAKE_INDEX_JS(module_children);
    LOW_MAKE_INDEX_JS(class_children);
    LOW_MAKE_INDEX_JS(enum_children);
    LOW_MAKE_INDEX_JS(directive_children);
    LOW_MAKE_INDEX_JS(method_children);
    LOW_MAKE_INDEX_JS(operator_children);
    LOW_MAKE_INDEX_JS(member_children);

#undef LOW_MAKE_INDEX_JS

    return res +
      "children = module_children.concat(class_children,\n"
      "                                  enum_children,\n"
      "                                  directive_children,\n"
      "                                  method_children,\n"
      "                                  operator_children,\n"
      "                                  member_children);\n";
#endif
  }

  string make_load_index_js()
  {
    string res = "";
    array(string) js_inherits;

    if (sizeof(inherits)) {
      string self_filename = make_load_index_filename();

      js_inherits = ({});
      foreach(inherits, array(string|Node) inh) {
        Node n = objectp(inh[2])?inh[2]:refs[inh[2]];
        if (!n) continue;
        string filename = n->make_load_index_filename();
        if (filename == self_filename) continue;	// Avoid recursion.

        string cls_path = n->make_class_path();
        js_inherits += ({ cls_path });

        res += sprintf("// Inherit %s.\n"
                       "PikeDoc.loadScript(%q, %[0]q);\n"
                       "\n",
                       cls_path,
                       filename);
      }
      if (sizeof(res)) {
        #if 0
        res = sprintf("// Load the symbols from our inherits.\n"
                      "\n"
                      "%s"
                      "emit_end_inherit();\n"
                      "\n",
                      res);

        res += sprintf("// New \n"
                       "PikeDoc.end_inherit('%s');\n\n",
                       make_class_path());
        #endif
      }
    }
    res = sprintf("// Indirect loader of the symbol index for %s.\n"
                  "\n"
                  "%s"
                  "PikeDoc.loadScript(%q, %s, %s);\n",
                  make_class_path(),
                  res,
                  make_index_filename() + ".js",
                  sizeof(res) ? "false" : "true",
                  js_inherits &&
                  sizeof(js_inherits) ? encode_json(js_inherits) : "null");
    return res;
  }

  array(Node) find_siblings()
  {
    return parent->find_children();
  }

  array(Node) find_children()
  {
    return
      class_children+
      module_children+
      enum_children+
      directive_children+
      method_children+
      operator_children+
      member_children;
  }

  Node find_prev_node()
  {
    Node me = this;
    if (parent->type == "enum") {
      me = parent;
    }
    array(Node) siblings = me->find_siblings();
    int index = search( siblings, me );

    Node tmp;

    if(index==0 || index == -1)
      return me->parent;

    tmp = siblings[index-1];

    while (sizeof(tmp->find_children()) && (tmp->type != "enum"))
      tmp = tmp->find_children()[-1];

    return tmp;
  }

  Node find_next_node(void|int dont_descend)
  {
    Node me = this;
    if (parent->type == "enum") {
      me = parent;
    }
    if (me->type == "enum") {
      dont_descend = 1;
    }
    if(!dont_descend && sizeof(me->find_children()))
      return me->find_children()[0];

    array(Node) siblings = me->find_siblings();
    int index = search( siblings, me );

    Node tmp;
    if(index==sizeof(siblings)-1)
      tmp = me->parent->find_next_node(1);
    else
      tmp = siblings[index+1];
    return tmp;
  }

  protected void make_inherit_graph(String.Buffer contents)
  {
    contents->add(lay->dochead, "Inheritance graph", lay->_dochead);

    string this_ref = raw_class_path();

    mapping(string:string) names = ([
      this_ref:this_ref,
    ]);

    // The number of non-graphed dependencies.
    mapping(string:multiset(string)) forward_deps = ([]);
    mapping(string:multiset(string)) backward_deps = ([]);

    // First find all the inherits and assign the appropriate weights.
    mapping(string:int) closure = ([]);
    ADT.Queue q = ADT.Queue();
    q->put(({ 1, (<>), "", this_ref, this_ref }));
    while(sizeof(q)) {
      [int weight, multiset(string) seen,
       string name, string text, string ref] = q->get();
      if (!ref) ref = text;
      if (!names[ref]) names[ref] = text;
      if (closure[ref] >= weight) continue; // Already handled.
      if (seen[ref]) {
        // Circular dependency.
        if (verbosity && (ref == this_ref)) {
          werror("Circular inherit of %s.\n", ref);
        }
        continue;   // Infinite loop averted.
      }
      seen += (< ref >);

      closure[ref] = weight;
      Node n = refs[ref];
      if (!n) {
        forward_deps[ref] = (<>);
        continue;
      }
      names[ref] = n->raw_class_path();
      multiset(string) inhs = (<>);
      if (sizeof(n->inherits)) {
        foreach(n->inherits, array(string) entry) {
          q->put(({ weight + 1, seen }) + entry);
          inhs[entry[2]||entry[1]] = 1;
        }
        foreach(inhs; string inh_ref;) {
          if (!backward_deps[inh_ref]) {
            backward_deps[inh_ref] = (<>);
          }
          backward_deps[inh_ref][ref] = 1;
        }
      }
      forward_deps[ref] = inhs;
    }

    foreach(children, Node n) {
      string ref = n->raw_class_path();
      names[ref] = ref;
    }

    // Adjust, quote and link the names.
    int no_predef_strip;
    foreach(values(names), string name) {
      if ((!has_prefix(name, "predef::") && has_value(name, "::")) ||
          name == "predef::") {
        no_predef_strip = 1;
      }
    }
    foreach(names; string ref; string name) {
      if (!no_predef_strip && has_prefix(name, "predef::")) {
        name = name[sizeof("predef::")..];
      }
      name = Parser.encode_html_entities(name);
#ifdef NO_SVG
      if (ref == this_ref) {
        name = "<b style='font-family:monospace;'>" + name + "</b>";
      } else if (refs[ref]) {
        name = create_reference(make_filename(), ref, name);
      } else {
        name = "<span style='font-family:monospace;'>" + name + "</span>";
      }
#else
      if (ref == this_ref) {
        name = "<tspan style='font-family:monospace; font-weight:bold;'>" +
          name + "</tspan>";
      } else if (refs[ref]) {
        name = create_reference(make_filename(), ref, name, "xlink:");
      } else {
        name = "<tspan style='font-family:monospace;'>" + name + "</tspan>";
      }
#endif
      names[ref] = name;
    }

    // Next, sort the references.
    array(string) references = indices(closure);
    array(int) weights = values(closure);
    // Secondary sorting order is according to the reference string.
    sort(map(references, lower_case), references, weights);
    // Primary sorting order is according to the weights.
    sort(weights, references);

    // The approach here is to select the node with the lowest
    // priority, that has all dependencies satisfied.

    mapping(string:int) priorities =
      mkmapping(references, indices(references));

    ADT.Priority_queue pq = ADT.Priority_queue();

    foreach(forward_deps; string ref; multiset(string) deps) {
      if (!sizeof(deps)) {
        pq->push(priorities[ref], ref);
      }
    }

    // NB: No lay->docbody! Neither <pre> nor <svg> may be inside a <dd>.
    //     We simulate the <dd> with a style attribute instead.
#ifdef NO_SVG
    contents->add("<pre style='margin-left:40px;'>\n");
#else
    // FIXME: Why isn't height=100% good enough for Firefox?
    contents->add(sprintf("<div class='inheritance-graph'><svg"
                          " xmlns='http://www.w3.org/2000/svg'"
                          " version='1.1'"
                          " xmlns:xlink='http://www.w3.org/1999/xlink'"
                          " xml:space='preserve'"
                          " width='100%%' height='%dpx'>\n",
                          (sizeof(references) + sizeof(children))*20 + 5));
#endif

    int pos;
    mapping(string:int) positions = ([]);
    array(string) rev_positions = allocate(sizeof(references));
    array(int) ystart = allocate(sizeof(references));
    while (sizeof(pq)) {
      string ref = pq->pop();
      Node n = refs[ref];
      positions[ref] = pos;
      rev_positions[pos] = ref;
      ystart[pos] = pos * 20 + 25;
      multiset(int) inherit_positions = (<>);
      if (n) {
        foreach(n->inherits, array(string) entry) {
          inherit_positions[positions[entry[2]||entry[1]]] = 1;
        }
      }

#ifdef NO_SVG
      if (pos) {
        for(int i = 0; i < pos; i++) {
          if (sizeof(backward_deps[rev_positions[i]])) {
            contents->add("&nbsp;|&nbsp;&nbsp;");
          } else {
            contents->add("&nbsp;&nbsp;&nbsp;&nbsp;");
          }
        }
        contents->add("\n");
        int got;
        for(int i = 0; i < pos; i++) {
          if (got) {
            contents->add("-");
          } else {
            contents->add("&nbsp;");
          }
          if (inherit_positions[i]) {
            contents->add("+--");
            got++;
            backward_deps[rev_positions[i]][ref] = 0;
          } else if (got) {
            contents->add("---");
          } else if (sizeof(backward_deps[rev_positions[i]])) {
            contents->add("|&nbsp;&nbsp;");
          } else {
            contents->add("&nbsp;&nbsp;&nbsp;");
          }
        }
      }
      contents->add(names[ref], "\n");
#else
      if (pos) {
        int got;
        for(int i = 0; i < pos; i++) {
          if (inherit_positions[i]) {
            if (!got) {
              // Draw the horizontal line.
              contents->
                add(sprintf("<line x1='%d' y1='%d' x2='%d' y2='%d' />\n",
                            i*40 + 4, pos*20 + 15,
                            pos*40 - 5, pos*20 + 15));
            }
            got++;
            backward_deps[rev_positions[i]][ref] = 0;
            if (!sizeof(backward_deps[rev_positions[i]])) {
              // Draw the inherit line.
              contents->
                add(sprintf("<line x1='%d' y1='%d' x2='%d' y2='%d' />\n",
                            i*40 + 5, ystart[i],
                            i*40 + 5, pos*20 + 16));
            }
          } else if (got && sizeof(backward_deps[rev_positions[i]])) {
            // We have to jump over the line!
            contents->
              add(sprintf("<line x1='%d' y1='%d' x2='%d' y2='%d' />\n",
                          i*40 + 5, ystart[i],
                          i*40 + 5, pos*20 + 12));
            ystart[i] = pos*20 + 18;
          }
        }
      }
      contents->add(sprintf("<text x='%d' y='%d'>%s</text>\n",
                            pos*40, pos*20 + 20,
                            names[ref]));
#endif
      pos++;

      foreach(backward_deps[ref] || (<>); string dep_ref;) {
        multiset(string) refs = forward_deps[dep_ref];
        refs[ref] = 0;
        if (!sizeof(refs)) {
          // All dependencies satisfied.
          pq->push(priorities[dep_ref], dep_ref);
        }
      }
    }

    // Add the classes that we are a direct parent to.
    if (sizeof(children)) {
      int ppos = sizeof(closure) - 1;
#ifdef NO_SVG
      foreach(sort(children->raw_class_path()), string ref) {
        contents->add("&nbsp;&nbsp;&nbsp;&nbsp;"*ppos,
                      "&nbsp;|&nbsp;&nbsp;&nbsp;\n");
        contents->add("&nbsp;&nbsp;&nbsp;&nbsp;"*ppos,
                      "&nbsp;+--",
                      names[ref], "\n");
      }
#else
      contents->add(sprintf("<line x1='%d' y1='%d' x2='%d' y2='%d' />\n",
                            ppos*40 + 5, ystart[ppos],
                            ppos*40 + 5, (ppos + sizeof(children))*20 + 16));
      foreach(sort(children->raw_class_path()); int i; string ref) {
        contents->add(sprintf("<line x1='%d' y1='%d' x2='%d' y2='%d' />\n",
                              ppos*40 + 4, (ppos + i)*20 + 35,
                              ppos*40 + 35, (ppos + i)*20 + 35,));
        contents->add(sprintf("<text x='%d' y='%d'>%s</text>\n",
                              ppos*40 + 40, (ppos + i)*20 + 40,
                              names[ref]));
      }
#endif
    }

#ifdef NO_SVG
    contents->add("</pre>\n");
#else
    contents->add("</svg></div>\n");
#endif
  }

  protected string make_content(Parser.XML.Tree.Node n)
  {
    resolve_reference = my_resolve_reference;

    if(type=="appendix")
      return parse_appendix(n, 1);

    String.Buffer contents = String.Buffer(100000);
    resolve_class_paths(n);

    if (sizeof(inherits) || sizeof(children)) {
      make_inherit_graph(contents);
      contents->add("<hr/>\n");
    }
    contents->add( parse_children(n, "docgroup", parse_docgroup, 1) );
    contents->add( parse_children(n, "namespace", parse_namespace, 1) );
    contents->add( parse_children(n, "module", parse_module, 1) );
    contents->add( parse_children(n, "class", parse_class, 1) );
    contents->add( parse_children(n, "enum", parse_enum, 1) );

    n->zap_tree();

    return (string)contents;
  }

  string node_type_suffix(Node node)
  {
    return ([
      "method":"()",
    ])[node->type] || "";
  }

  string make_link_list(array(Node) children, int|void extra_levels)
  {
    String.Buffer res = String.Buffer(3500);
    foreach(children, Node node)
      res->add("<li><a href='", make_link(node, extra_levels), "'>",
               Parser.encode_html_entities(node->name),
               node_type_suffix(node),
               "</a></li>\n");
    return (string)res;
  }

  string low_make_index_page(int|void extra_levels)
  {
    resolve_reference = my_resolve_reference;

    array(Node) children = member_children + enum_children +
      directive_children + method_children + operator_children;

    sort(map(children->name, lower_case), children);

    return make_link_list(children, extra_levels);
  }

  string make_index_page(int|void extra_levels)
  {
    string contents = low_make_index_page(extra_levels);
    if (sizeof(contents)) {
      contents =
        "<nav><ul class='multicol'>\n" +
        contents +
        "</ul></nav>";
    }
    return contents;
  }

  void make_html(string template, string path, Git.Export|void exporter)
  {
    if ((type != "method") && (type != "directive") && (type != "enum")) {
      string index_js = make_index_js();
      string index = make_index_filename() + ".js";
      if (exporter) {
        exporter->filemodify(Git.MODE_FILE, path + "/" + index);
        exporter->data(string_to_utf8(index_js));
      } else {
        Stdio.mkdirhier(combine_path(path + "/" + index, "../"));
        Stdio.write_file(path + "/" + index, string_to_utf8(index_js));
      }

      string load_index_js = make_load_index_js();
      string load_index = make_load_index_filename();
      if (exporter) {
        exporter->filemodify(Git.MODE_FILE, path + "/" + load_index);
        exporter->data(string_to_utf8(load_index_js));
      } else {
        Stdio.mkdirhier(combine_path(path + "/" + load_index, "../"));
        Stdio.write_file(path + "/" + load_index, string_to_utf8(load_index_js));
      }

      string index_html = make_index_page(1);
      index = make_index_filename() + ".html";

      int num_segments = sizeof(index/"/")-1;
      string extra_prefix = "../"*num_segments;
      string style = low_make_link("style.css", 1);
      string script = low_make_link("site.js", 1);
      string imagedir = low_make_link(low_image_prefix(), 1);

      index_html =
        replace(template,
                (["$navbar$": make_classic_navbar(1),
                  "$contents$": index_html,
                  "$prev_url$": "",
                  "$prev_title$": "",
                  "$next_url$": "",
                  "$next_title$": "",
                  "$type$": String.capitalize("Index of " + type),
                  "$title$": _Roxen.html_encode_string(make_class_path(1)),
                  "$style$": style,
                  "$script$": script,
                  "$dotdot$": extra_prefix,
                  "$imagedir$":imagedir,
                  "$filename$": _Roxen.html_encode_string(index),
                  "$extra_headers$": "",
                  "$extra_footer$": ""
                ]));

      if (exporter) {
        exporter->filemodify(Git.MODE_FILE, path + "/" + index);
        exporter->data(string_to_utf8(index_html));
      } else {
          Stdio.write_file(path + "/" + index, string_to_utf8(index_html));
      }
    }

    class_children->make_html(template, path, exporter);
    module_children->make_html(template, path, exporter);
    enum_children->make_html(template, path, exporter);
    directive_children->make_html(template, path, exporter);
    method_children->make_html(template, path, exporter);
    operator_children->make_html(template, path, exporter);
    member_children->make_html(template, path, exporter);

    int num_segments = sizeof(make_filename()/"/")-1;
    string style = ("../"*num_segments)+"style.css";
    string script = ("../"*num_segments)+"site.js";
    extra_prefix = "../"*num_segments;

    Node prev = find_prev_node();
    Node next = find_next_node();
    string next_url="", next_title="", prev_url="", prev_title="";
    if(next) {
      next_title = next->make_class_path();
      next_url   = make_link(next);
    }
    if(prev) {
      prev_title = prev->make_class_path();
      prev_url   = make_link(prev);
    }

    string extra_headers =
      sprintf("<style type='text/css'>\n"
              "svg line { stroke:#343434; stroke-width:2; }\n"
              "svg text { fill:#343434; }\n"
              "svg a { fill:#0768b2; text-decoration: underline; }\n"
              "</style>\n");

    string extra_footer =
      sprintf("<script>"
              "PikeDoc.current = %s;"
              "</script>\n",
              replace(encode_json(([ "name":name,
                                     "link":make_filename()
                                  ])),
                      ({ "&", "<", ">" }), ({ "&amp;", "&lt;", "&gt;" }))) +
      sprintf("<script src='%s'>"
              "</script>\n",
              low_make_link(make_parent_index_filename() + ".js")) +
      sprintf("<script src='%s'>"
              "</script>",
              low_make_link(make_load_index_filename()));

    PROFILE();
    string err;
    Parser.XML.Tree.Node n;
    if(err = catch( n = Parser.XML.Tree.parse_input(data)[0] )) {
      werror(err + "\n" + data);
      exit(1);
    }
    ENDPROFILE("XML.Tree");

    string title_suffix = "";
    if (type == "class") {
      Parser.XML.Tree.Node nn = n;
      while (nn && (< "autodoc", "namespace", "module" >)[nn->get_any_name()]) {
        nn = nn->get_first_element();
      }
      if (nn) {
        array(Parser.XML.Tree.Node) generics =
          nn->get_elements("docgroup")->get_first_element("generic") -
          ({ 0 });
        string generics_decl = "";
        if (sizeof(generics)) {
          array(mapping(string:string)) attrs = generics->get_attributes();
          sort((array(int))attrs->index, attrs);
          title_suffix =
            _Roxen.html_encode_string(" (< " + attrs->name * ", " + " >)");
        }
      }
    }

    string res = replace(template,
      (["$navbar$": make_navbar(),
        "$contents$": make_content(n),
        "$prev_url$": prev_url,
        "$prev_title$": _Roxen.html_encode_string(prev_title),
        "$next_url$": next_url,
        "$next_title$": _Roxen.html_encode_string(next_title),
        "$type$": String.capitalize(type),
        "$title$": _Roxen.html_encode_string(make_class_path(1)) + title_suffix,
        "$style$": style,
        "$script$": script,
        "$dotdot$": extra_prefix,
        "$imagedir$":image_prefix(),
        "$filename$": _Roxen.html_encode_string(make_filename()),
        "$extra_headers$": extra_headers,
        "$extra_footer$": extra_footer
      ]));

    if (exporter) {
      exporter->filemodify(Git.MODE_FILE, path + "/" + make_filename());
      exporter->data(string_to_utf8(res));
    } else {
      Stdio.mkdirhier(combine_path(path+"/"+make_filename(), "../"));
      Stdio.write_file(path+"/"+make_filename(), string_to_utf8(res));
    }
  }
}

class TopNode {
  inherit Node;

  constant is_TopNode = 1;
  array(Node) namespace_children = ({ });
  array(Node) appendix_children = ({ });

  string pike_version = version();
  string timestamp;

  string make_index_js()
  {
    string res = ::make_index_js();
    res -= "\n.finish();";

#define LOW_MAKE_INDEX_JS(CHILDREN) do {                         \
      res += low_make_index_js2(((#CHILDREN)/"_")[0], CHILDREN); \
    } while (0)

    LOW_MAKE_INDEX_JS(namespace_children);
    LOW_MAKE_INDEX_JS(appendix_children);

#undef LOW_MAKE_INDEX_JS

    res += ".finish();";

    return res;
  }

  protected void create(string _data) {
    PROFILE();
    mapping m = localtime(time());
    timestamp = sprintf("%4d-%02d-%02d", m->year+1900, m->mon+1, m->mday);
    pending_inherits = ADT.Stack();
    pending_inherits->push(0);  // End sentinel.
    Parser.HTML parser = Parser.HTML();
    parser->case_insensitive_tag(1);
    parser->xml_tag_syntax(3);
    parser->add_container("manual",
                          lambda(Parser.HTML p, mapping args, string c) {
                            if (args->version)
                              pike_version = args->version;
                            if (args["time-stamp"])
                              timestamp = args["time-stamp"];
                            return UNDEFINED;
                          });
    parser->add_container("autodoc",
                          lambda(Parser.HTML p, mapping args, string c) {
                            return ({ c });
                          });

    _data = parser->finish(_data)->read();
    if (has_prefix(_data, "<?xml")) {
      // Strip <?xml?>-header.
      _data = (_data/"?>")[1..] * "?>";
    }
    ::create("autodoc", "", _data);
    sort(map(namespace_children->name, lower_case), namespace_children);
    sort(map(appendix_children->name, lower_case), appendix_children);
    foreach(namespace_children, Node x)
      if(x->type=="namespace" && x->name==default_namespace) {
        //      namespace_children -= ({ x });
        class_children += x->class_children;
        module_children += x->module_children;
        enum_children += x->enum_children;
        directive_children += x->directive_children;
        method_children += x->method_children;
        operator_children += x->operator_children;
        member_children += x->member_children;
      }

    array(string|Node) inh;
    while (inh = pending_inherits->pop()) {
      [string ref, Node child] = inh;
      Node parent = refs[ref];
      if (parent) {
        parent->children += ({ child });
      }
    }
    type = "autodoc";
    ENDPROFILE("top_create");
  }

  Parser.HTML get_parser() {
    Parser.HTML parser = ::get_parser();
    parser->add_container("appendix", parse_node);
    parser->add_container("namespace", parse_node);
    return parser;
  }

  string make_filename_low() { return "ex"; }
  string make_filename() { return "index.html"; }
  array(Node) get_ancestors() { return ({ }); }
  int(0..0) find_prev_node() { return 0; }
  int(0..0) find_next_node() { return 0; }
  string make_class_path(void|int(0..1) header) {
    if(header && (sizeof(method_children) + sizeof(directive_children) + sizeof(operator_children))) {
      if(default_namespace)
        return "namespace "+default_namespace;
      else
        return "Namespaces";
    }
    return "";
  }
  string raw_class_path(void|int(0..1) header) {
    return "";
  }

  string make_classic_navbar(int|void extra_levels)
  {
    string res = ::make_classic_navbar(extra_levels);

    res += low_make_classic_navbar(namespace_children, "Namespaces",
                                   extra_levels);
    res += low_make_classic_navbar(appendix_children, "Appendices",
                                   extra_levels);

    return res;
  }

  string make_navbar()
  {
    return make_classic_navbar();
  }

  string low_make_index_page(int|void extra_levels)
  {
    string contents = ::low_make_index_page(extra_levels);
    string doc = parse_children(Parser.XML.Tree.parse_input(data),
                                "docgroup", parse_docgroup, 1);

    if (sizeof(doc)) {
      doc = "<tr><td colspan='4' nowrap='nowrap'>" + doc + "</td></tr>\n";
      if (sizeof(contents)) {
        contents += "<tr><td colspan='4'><hr /></td></tr>\n";
      }
    }
    return contents + doc;
  }

  string make_content(Parser.XML.Tree.Node n) {
    resolve_reference = my_resolve_reference;

    return make_index_page();
  }

  void make_html(string template, string path, Git.Export|void exporter) {
    PROFILE();
    appendix_children->make_html(template, path, exporter);
    namespace_children->make_html(template, path, exporter);
    ::make_html(template, path, exporter);
    ENDPROFILE("top_make_html");
  }
}

int low_main(string doc_file, string template_file, string outdir,
             Git.Export|void exporter, int|void generated)
{
  PROFILE();
  if (verbosity >= Tools.AutoDoc.FLAG_VERBOSE)
    werror("Reading refdoc blob %s...\n", doc_file);
  string doc = Stdio.read_file(doc_file);
  if(!doc) {
    werror("Failed to load refdoc blob %s.\n", doc_file);
    return 1;
  }

  if (verbosity >= Tools.AutoDoc.FLAG_VERBOSE)
    werror("Reading template file %s...\n", template_file);
  string template = Stdio.read_file(template_file);
  if(!template) {
    werror("Failed to load template %s.\n", template_file);
    return 1;
  }

  if (verbosity >= Tools.AutoDoc.FLAG_VERBOSE)
    werror("Splitting to destination directory %s...\n", outdir);

  TopNode top = TopNode(doc);
  if (undefinedp(generated)) generated = time();

  string js_constants = sprintf(
    "PikeDoc.VERSION = '%s';\n"
    "PikeDoc.PUBDATE = '%s';\n"
    "PikeDoc.GENERATED = %d;\n",
    top->pike_version,
    top->timestamp,
    generated);

  if (exporter) {
    exporter->filemodify(Git.MODE_FILE, outdir + "/constants.js");
    exporter->data(js_constants);
  } else {
    Stdio.mkdirhier(outdir);
    Stdio.write_file(outdir + "/constants.js", js_constants);
  }

  if (flags & Tools.AutoDoc.FLAG_NO_DYNAMIC) {
    // Attempt to keep down the number of changed files by
    // using a client-side include for the version and date.
    template = replace(template,
                       ([ "$constants$":"<script src='$dotdot$constants.js'></script>",
                          "$version$":"",
                          "$date$":"",
                          "$generated$":"",
                          "$nodynamic$":"<script>PikeDoc.NO_DYNAMIC = true;</script>"
                       ]) );
  } else {
    template = replace(template,
                       ([ "$constants$":"<script src='$dotdot$constants.js'></script>",
                          "$version$":top->pike_version,
                          "$date$":top->timestamp,
                          "$generated$":(string)generated,
                          "$nodynamic$":"<script>PikeDoc.NO_DYNAMIC = false;</script>"
                       ]) );
  }

  if (flags & Tools.AutoDoc.FLAG_COMPAT) {
    // Fix markup bugs affecting the images path.

    // The canonic Pike site has moved from
    // pike.roxen.com to pike.ida.liu.se to pike.lysator.liu.se.
    template = replace(template,
                       ({ "pike.roxen.com", "pike.ida.liu.se" }),
                       ({ "pike.lysator.liu.se", "pike.lysator.liu.se" }));

    // These first two affect commits prior to and including 7.3.11.
    template = replace(template,
                       "<img src=\"images/",
                       "<img src=\"$imagedir$");
    template = replace(template,
                       "<td background=\"images/",
                       "<td background=\"$imagedir$");

    // This one however affects quite a few more.
    template = replace(template,
                       ({ "$dotdot$/images/" }),
                       ({ "$imagedir$" }));

    if (!has_value(template, "$extra_headers$")) {
      template = replace(template,
                         ({ "<head>" }),
                         ({ "<head>\n"
                            "$extra_headers$" }));
    }
    if (!has_value(template, "$extra_footer$")) {
      template = replace(template,
                         ({ "</html>" }),
                         ({ "$extra_footer$\n"
                            "</html>" }));
    }
  }

  top->make_html(template, outdir, exporter);
  ENDPROFILE("main");

  if (verbosity >= Tools.AutoDoc.FLAG_VERBOSE)
    foreach(sort(indices(profiling)), string f)
      werror("%s: %.1f\n", f, profiling[f]/1000000.0);
  if (verbosity >= Tools.AutoDoc.FLAG_NORMAL) {
    werror("%d unresolved references.\n", unresolved);
    werror("%d documented constants/variables/functions/classes/modules.\n",
           sizeof(refs));
  }
  return 0;
}

int main(int argc, array(string) argv)
{
  foreach(Getopt.find_all_options(argv, ({
    ({ "verbose", Getopt.NO_ARG,  "-v,--verbose"/"," }),
    ({ "quiet",   Getopt.NO_ARG,  "-q,--quiet"/"," }),
    ({ "help",    Getopt.NO_ARG,  "--help"/"," }),
    ({ "compat",  Getopt.NO_ARG,  "--compat"/"," }),
  })), array opt)
    switch(opt[0]) {
    case "verbose":
      if (verbosity < Tools.AutoDoc.FLAG_DEBUG) {
        verbosity += 1;
        flags = (flags & ~Tools.AutoDoc.FLAG_VERB_MASK) | verbosity;
      }
      break;
    case "quiet":
      flags &= ~Tools.AutoDoc.FLAG_VERB_MASK;
      verbosity = Tools.AutoDoc.FLAG_QUIET;
      break;
    case "help":
      write("pike -x autodoc_to_split_html [-v|--verbose] [-q|--quiet]\n"
            "\t[--help] <input-file> <template-file> <output-dir>"
            " [<namespace>]\n");
      return 0;
    case "compat":
      flags |= Tools.AutoDoc.FLAG_COMPAT;
      break;
    }
  argv = Getopt.get_args(argv)[1..];
  if(sizeof(argv)<4) {
    werror("Too few arguments.\n"
           "pike -x autodoc_to_split_html [-v|--verbose] [-q|--quiet]\n"
           "\t[--help] <input-file> <template-file> <output-dir>"
           " [<namespace>]\n");
    return 1;
  }
  if(sizeof(argv)>3) default_namespace=argv[3];

  return low_main(argv[0], argv[1], argv[2]);
}
