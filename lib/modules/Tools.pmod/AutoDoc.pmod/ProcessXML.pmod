#pike __REAL_VERSION__

// This module is the most high-level.
// Some functions to apply to the XML tree after extraction, too, for
// reference resolving etc.

#include "./debug.h"

protected inherit Parser.XML.Tree;
protected inherit "module.pmod";

#define DEB werror("###%s:%d\n", __FILE__, __LINE__);
protected private void processError(string message, mixed ... args) {
  throw ( ({ sprintf("ProcessXML: "+message+"\n", @args),
	     backtrace() }) );
}

protected private void processWarning(string message, mixed ... args) {
  werror("ProcessXML: "+message+"\n", @args);
}

// XML format:
//
// <autodoc>
//   <namespace/>
//   <appendix/> <!-- Note: Only in compat mode! -->
//   <doc/>?
// </autodoc>
//
// <namespace>
//   <module/>
//   <class/>
//   <enum/>
//   <docgroup/>
//   <doc/>
// </namespace>
//
// <module>
//   <module/>
//   <class/>
//   <enum/>
//   <docgroup/>
//   <doc/>
// </module>
//
// <class>
//   <modifiers/>
//   <class/>
//   <enum/>
//   <docgroup/>
//   <doc/>
// </class>
//
// <enum>
//   <docgroup/>?
//   <doc/>
// </enum>
//
// <modifiers>
//   <local/>
//   <optional/>
//   <private/>
//   <static/>
// </modifiers>
//
// <docgroup>
//   <generic/>
//   <method/>
//   <variable/>
//   <constant/>
//   <typedef/>
//   <inherit/>
//   <directive/>
//   <doc/>
// </docgroup>
//
// <doc>
//   <group/>
//   <text/>
// </doc>
//
// <group>
//   <bugs/>
//   <deprecated/>
//   <elem/>
//   <example/>
//   <fixme/>
//   <index/>
//   <item/>
//   <member/>
//   <note/>
//   <param/>
//   <returns/>
//   <requires name="..."/>
//   <seealso/>
//   <text/>
//   <throws/>
//   <type/>
//   <value/>
// </group>
//
// <text>
//   <array/>
//   <br/>
//   <dl/>
//   <int/>
//   <mapping/>
//   <mixed/>
//   <multiset/>
//   <ol/>
//   <p/>
//   <ref/>
//   <section/>
//   <string/>
//   <ul/>
// </text>

//========================================================================
// From source file to XML
//========================================================================

//! This function extracts documentation from a file. The parameters
//! @[type], @[name], and @[parentModules] are used only when
//! @[pikeMode] != 0 and no C-style doc comments are present.
//!
//! @param filename
//!   The file to extract from.
//! @param pikeMode
//!   Non-zero if it is a Pike file. If the file contains
//!   style doc comments, C-mode is used despite pikeMode != 0.
//! @param type
//!   @expr{"class"@}, @expr{"module"@} or @expr{"namespace"@}.
//! @param name
//!   The name of the class/module/namespace.
//! @param parentModules
//!   The ancestors of the class/module/namespace.
//! @param flags
//!   Flags adjusting the extractor behaviour.
//!   Defaults to @[FLAG_NORMAL].
//!
//! @example
//!   // To extract doc for Foo.Bar.Ippa:
//!   string xml = extractXML("lib/modules/Foo.pmod/Bar.pmod/Ippa.pike", 1,
//!     "class", "Ippa", ({ "Foo", "Bar" }));
//!
string extractXML(string filename, int|void pikeMode, string|void type,
                  string|void name, array(string)|void parentModules,
		  void|.Flags flags)
{
  if (undefinedp(flags)) flags = .FLAG_NORMAL;

  // extract the file...
  // check if there are C style doc comments in it,
  // because if there are, the CExtractor should be
  // used instead of the PikeExtractor
  int styleC = !pikeMode;
  int stylePike = pikeMode;

  string contents = Stdio.File(filename)->read();

  //  if (pikeMode && has_value(contents, "/*!")) {
  //    array(string) a = Parser.Pike.split(contents);
  //    // check if it _really_ is a C-style doc comment ...
  //    foreach (a, string s)
  //      if (sizeof(s) >= sizeof("/*!*/") && s[0..2] == "/*!")
  //	styleC = 1;
  //      else if (isDocComment(s))
  //	stylePike = 1;
  //    if (stylePike && styleC)
  //      processError("both C and Pike style doc comments in file " + filename);
  //  }

  if (styleC && has_value(contents, "/*!")) {
    string namespace = ((parentModules||({})) + ({"predef::"}))[0];
    if (has_suffix(namespace, "::")) {
      namespace = namespace[..<2];
    }
    // FIXME: Ought to handle emacs-style encoding directives.
    catch { contents = utf8_to_string(contents); };
    object m = .CExtractor.extract(contents, filename, namespace, flags);
    return m->xml(flags);
  }
  else if(stylePike && has_value(contents, "//!")) {
    // FIXME: Ought to handle #charset.
    catch { contents = utf8_to_string(contents); };
    if(has_suffix(filename, ".pmod.in")) {
      contents = replace(contents, "@module@",
			 "\"___" + (parentModules[1..] + ({ name }))*"." +"\"");
    }

    // Generate empty nodes for the parentModules.
    object root = .PikeObjects.AutoDoc();
    object m = root;
    if (type != "namespace") {
      object child = .PikeObjects.NameSpace();
      m->addChild(child);
      m = child;
      m->name = "predef";
      foreach(parentModules||({}); int i; string n) {
	if (!i && has_suffix(n, "::")) {
	  // The parent module list starts with a namespace.
	  m->name = n[..<2];
	  continue;
	}
	child = .PikeObjects.Module();
	child->name = n;
	m->addChild(child);
	m = child;
      }
    }

    switch(type) {
    case "module":
      .PikeExtractor.extractModule(root, m, contents, filename, name, flags);
      break;
    default:
    case "class":
      .PikeExtractor.extractClass(root, m, contents, filename, name, flags);
      break;
    case "namespace":
      .PikeExtractor.extractNamespace(root, contents, filename, name, flags);
      break;
    }

    object child, prev, next;
    for (child = root; prev != m; prev = child, child = next) {
      if (child->documentation || sizeof(child->docGroups) ||
	  (sizeof(child->children) > 1)) {
	return root->xml(flags);
      }
      if (!sizeof(child->children)) break;
      next = child->children[0];
    }

    // child here is either an undocumented, empty m,
    // or the (only) child to m.
    if (child->documentation || sizeof(child->docGroups) ||
	sizeof(child->children)) {
      return root->xml(flags);
    }
  }
  return "";
}

//========================================================================
// ILLUSTRATIONS
//========================================================================

// The code of an @illustration{@} is compiled as the body of render()
// in this class. It provides the same environment as illustrations in
// MirarDoc, so that they can be moved to AutoDoc unchanged.
protected constant illustration_template = #"// Illustration.
"#"#pike __REAL_VERSION__
"#"#line " + sprintf("%d %q", __LINE__ + 1, __FILE__) + #"

  // The directory with the images used by illustrations.
  protected string image_dir;
  protected string source_dir;

  protected void create(string image_path, string source_path)
  {
    image_dir = image_path;
    source_dir = source_path;
  }

  string fix_source_path(string name)
  {
    return combine_path(source_dir, name);
  }

  string fix_image_path(string name)
  {
    return combine_path(image_dir, name);
  }

  Image.Image load(string name)
  {
    if (!Stdio.exist(name)) name = fix_image_path(name);
    return Image.load(name);
  }

  Image.Layer load_layer(string name)
  {
    if (!Stdio.exist(name)) name = fix_image_path(name);
    return Image.load_layer(name);
  }

  Image.Image lena()
  {
    return load(\"image_ill.pnm\");
  }

  // Image.Color is a module, so its order isn't stable.
  array indices(mixed x)
  {
    if (x == Image.Color) return sort(predef::indices(x));
    return predef::indices(x);
  }

  array values(mixed x)
  {
    if (x == Image.Color) {
      array res = predef::values(x);
      sort(predef::indices(x), res);
      return res;
    }
    return predef::values(x);
  }

  mixed render()
  {
";

protected class IllustrationHandler
{
  array(string) messages = ({});

  void compile_error(string file, int line, string msg)
  {
    messages += ({ sprintf("%s:%d: %s\n", file, line, msg) });
  }

  void compile_warning(string file, int line, string msg)
  {
    messages += ({ sprintf("%s:%d: Warning: %s\n", file, line, msg) });
  }
}

// Returns the encoded image and its file name extension.
protected array(string) encode_illustration(mixed res)
{
  if (stringp(res)) {
    // Already encoded.
    if (has_prefix(res, "GIF8")) return ({ res, "gif" });
    if (has_prefix(res, "\x89PNG")) return ({ res, "png" });
    if (has_prefix(res, "\xff\xd8\xff")) return ({ res, "jpeg" });
    error("Unknown image format in string returned by illustration.\n");
  }

  object(Image.Image)|zero img;
  object(Image.Image)|zero alpha;
  if (mappingp(res)) {
    img = res->image;
    alpha = res->alpha;
  } else if (objectp(res) &&
             Program.inherits(object_program(res), Image.Layer)) {
    img = res->image();
    alpha = res->alpha();
  } else {
    img = res;
  }
  if (!objectp(img) || !Program.inherits(object_program(img), Image.Image))
    error("Illustration returned %O, expected an image.\n", res);
  if (alpha)
    return ({ Image.PNG.encode(img, ([ "alpha":alpha ])), "png" });
  return ({ Image.PNG.encode(img), "png" });
}

//! Run the code of an illustration and return the generated image.
//!
//! @param code
//!   The body of a function that returns the image. It can return an
//!   @[Image.Image], an @[Image.Layer], a mapping with the indices
//!   @expr{"image"@} and optionally @expr{"alpha"@}, or a string with
//!   an encoded GIF, PNG or JPEG image. Images that aren't already
//!   encoded are encoded as PNG.
//!
//!   The code can use @expr{lena()@} to get a test image, and
//!   @expr{load()@}, @expr{load_layer()@} and
//!   @expr{fix_image_path()@} to access images in @[imageDir].
//!   Use @expr{fix_source_path()@} to find helper files beside the
//!   documented source file.
//!   @expr{indices()@} and @expr{values()@} of @[Image.Color] are
//!   sorted on the color name.
//!
//!   While the illustration is compiled and run, @[random()] and
//!   @[random_string()] are replaced with @[Random.Deterministic]
//!   seeded with 0, so that the same image is generated every time.
//!
//! @param imageDir
//!   The directory with the images that the illustration can load.
//!
//! @param where
//!   Name of the illustration, used in error messages.
//!
//! @param sourceDir
//!   The directory of the documented source file. Defaults to @[imageDir].
//!
//! @returns
//!   Returns an array with the encoded image and the file name
//!   extension for its format.
//!
//! @throws
//!   Throws an error with the compiler messages if the code can't be
//!   compiled, and if the code fails or doesn't return an image.
array(string) makeIllustration(string code, string imageDir,
                               string|void where, string|void sourceDir)
{
  where = where || "illustration";
  IllustrationHandler handler = IllustrationHandler();
  program|zero p;
  array(string) res;

  // Use the same pseudo random sequence every time, so that the
  // generated images don't change between builds. This has to replace
  // the global constants, since C code like the dithering in
  // Image.Colortable looks them up when it runs.
  Random.Interface rnd = Random.Deterministic(0);
  mapping(string:mixed) saved = ([]);
  foreach (({ "random", "random_string" }), string name) {
    saved[name] = all_constants()[name];
    add_constant(name, rnd[name]);
  }
  mixed err = catch {
      p = compile_string(illustration_template +
                         sprintf("#line 1 %q\n", where) +
                         code + "\n;\n  }\n", where, handler);
    };
  mixed run_err = !err && p && catch {
      res = encode_illustration(p(imageDir, sourceDir || imageDir)->render());
    };
  foreach (saved; string name; mixed val)
    add_constant(name, val);

  if (err || !p)
    error("Failed to compile %s:\n%s", where,
          sizeof(handler->messages) ? handler->messages * "" :
          describe_error(err));
  if (!run_err) return res;
  err = run_err;
  // Find the failing line in the illustration code.
  string line = "";
  if (arrayp(err) && sizeof(err) > 1 && arrayp(err[1])) {
    foreach (reverse(err[1]), mixed frame) {
      if (arrayp(frame) && sizeof(frame) > 1 && frame[0] == where) {
        line = sprintf(" near line %d", frame[1]);
        break;
      }
    }
  }
  error("Illustration %s failed%s: %s", where, line, describe_error(err));
}

//========================================================================
// IMAGES MOVED TO CANONICAL FILES
//========================================================================

#define CONCAT_CHAR "."

//!   Copy all images to canonical files in a flat directory, and
//!   generate the images of all illustrations there.
//! @param docXMLFile
//!   The contents of the XML file. The XML file is the result of extraction
//!   from a single C or Pike file, for example the result of calling
//!   @[extractXML].
//! @param imageSourceDir
//!   The directory that is the base of the relative paths to images. This
//!   should be the directory of the source file that was the input to
//!   extract the XML file.
//! @param imageDestDir
//!   The directory where the images should be copied.
//! @param quiet
//!   Quiet operation.
//! @param illustrationDir
//!   The directory with the images that illustrations can load, see
//!   @[makeIllustration()]. Defaults to @[imageSourceDir].
//! @returns
//!   The XML file contents (with decorated <image>-tags). Illustrations
//!   are replaced with <image>-tags for the generated images.
string moveImages(string docXMLFile,
                  string imageSourceDir,
                  string imageDestDir,
                  int|void quiet,
                  string|void illustrationDir)
{
  if(!has_value(docXMLFile, "<image") &&
     !has_value(docXMLFile, "<illustration")) return docXMLFile;

  array(string) parents = ({});
  int counter = 0;
  array(int) docgroupcounters = ({}); // docgroup on top level is impossible
  string cwd = getcwd();
  string position = "";
  string sourceDir = combine_path(cwd, imageSourceDir);
  illustrationDir = combine_path(cwd, illustrationDir || sourceDir);
  SimpleNode n;
  mixed err = catch {
      n = simple_parse_input(docXMLFile)->get_first_element();
    };
  if (err) {
    int offset;
    if (sscanf(err[0], "%*s[Offset: %d]", offset) == 2) {
      werror("XMLError: %O#%O\n",
	     docXMLFile[offset-20..offset-1],
	     docXMLFile[offset..offset+20]);
    }
    throw(err);
  }
  n->walk_preorder_2(
    lambda(SimpleNode n) {
      if (n->get_node_type() == XML_ELEMENT) {
        mapping(string : string) attr = n->get_attributes();
        switch (n->get_any_name()) {

          case "docgroup":
            ++docgroupcounters[-1];
            // The doc comes before the source-position of the documented
            // symbols, so look it up here for error messages.
            foreach (n->get_children(), SimpleNode c) {
              if (c->get_node_type() != XML_ELEMENT) continue;
              object(SimpleNode)|zero p = c->get_first_element("source-position");
              mapping(string:string) a = p && p->get_attributes();
              if (a && a->file) {
                position = a->file + ":" + (a["first-line"] || "?");
                break;
              }
            }
            if (attr["homogen-name"])
              parents += ({ attr["homogen-name"] });
            else {
              string|zero name = 0;
              foreach (n->get_children(), SimpleNode c) {
                if (c->get_node_type() == XML_ELEMENT)
                  if (name = c->get_attributes()["name"])
                    break;
              }
              parents += ({ name || (string) docgroupcounters[-1] });
            }
            counter = 0;
            break;

  	  case "appendix":
	    if(attr->name != "")
	      parents += ({ "APPENDIX" + hash(attr->name) });
	    break;

	  case "chapter":
	    if(attr->name != "")
	      parents += ({ "CHAPTER" + hash(attr->name) });

	  case "namespace":
          case "class":
          case "module":
            if (attr["name"] != "")
              parents += ({ attr["name"] });
	    // FALL_THROUGH
	  case "autodoc":
            counter = 0;
            docgroupcounters += ({ 0 });
            break;

          case "image":
            string|zero imageFilename;
            array(SimpleNode) children = n->get_children();
            if (sizeof(children || ({})) != 1
                || children[0]->get_node_type() != XML_TEXT) {
	      if (!(imageFilename = n->get_attributes()["src"]))
		processError("bad image tag: %s\n", n->html_of_node());
	      processWarning("Invalid image tag: %s\n", n->html_of_node());
	    } else
	      imageFilename = children[0]->get_text();
            imageFilename = combine_path(imageSourceDir, imageFilename);
            imageFilename = combine_path(cwd, imageFilename);
            string formatExt = (basename(imageFilename) / ".")[-1];
            string canonicalName =
              (parents + ({ (string) ++counter })) * CONCAT_CHAR;
            string destFilename = imageDestDir + "/" + canonicalName
              + "." + formatExt;

	    mapping args = n->get_attributes();
	    if (!quiet)
	      werror("copying from [%s] to [%s]\n",
		     imageFilename, destFilename);
	    if(!Stdio.cp(imageFilename, destFilename)) {
	      werror("Error: Could not move %s to %s.\n", imageFilename, destFilename);
	      if(!Stdio.read_file(imageFilename))
		werror("(Could not read %s)\n", imageFilename);
	    }
	    else {
	      object(Image.Image)|zero o = Image.load(imageFilename);
	      if(o && o->xsize() && o->ysize()) {
		args->width = (string)o->xsize();
		args->height = (string)o->ysize();
	      }
	    }
            args->file = canonicalName + "." + formatExt;
            break;

          case "illustration": {
            string canonicalName =
              (parents + ({ (string) ++counter })) * CONCAT_CHAR;
            string where = canonicalName;
            if (sizeof(position))
              where += " (documentation at " + position + ")";
            [string data, string formatExt] =
              makeIllustration(n->value_of_node(), illustrationDir, where,
                               sourceDir);
            string destFilename = imageDestDir + "/" + canonicalName
              + "." + formatExt;
            if (!quiet)
              werror("generating [%s]\n", destFilename);
            if (Stdio.write_file(destFilename, data) != sizeof(data))
              processError("Could not write %s: %s", destFilename,
                           strerror(errno()));

            // Replace the illustration with the generated image.
            mapping args = n->get_attributes();
            object(Image.Image)|zero o = Image.load(destFilename);
            if (o && o->xsize() && o->ysize()) {
              args->width = (string)o->xsize();
              args->height = (string)o->ysize();
            }
            args->file = canonicalName + "." + formatExt;
            n->set_tag_name("image");
            n->replace_children(({ SimpleTextNode(args->file) }));
            break;
          }
        }
      }
    },
    lambda(SimpleNode n) {
      if (n->get_node_type() == XML_ELEMENT) {
        switch (n->get_any_name()) {
          case "class":
          case "module":
            docgroupcounters =
              docgroupcounters[0 .. sizeof(docgroupcounters) - 2];
            // fall through
          case "docgroup":
            parents = parents[0 .. sizeof(parents) - 2];
            break;
        }
      }
    }
  );
  SimpleRootNode root = SimpleRootNode();
  root->replace_children(({ SimpleHeaderNode(([ "version":"1.0",
						"encoding":"utf-8",
					     ])),
			    SimpleTextNode("\n"),
			    n,
			    SimpleTextNode("\n"),
			 }));
  // The parser has decoded the UTF-8, so encode it again.
  return string_to_utf8(root->html_of_node());
}

//========================================================================
// BUILDING OF THE BIG TREE
//========================================================================

protected int isAutoDoc(SimpleNode node) { return node->get_any_name() == "autodoc"; }
protected int isNameSpace(SimpleNode node) { return node->get_any_name() == "namespace"; }
protected int isClass(SimpleNode node) { return node->get_any_name() == "class"; }
protected int isModule(SimpleNode node) { return node->get_any_name() == "module"; }
protected int isInherit(SimpleNode node) { return node->get_any_name() == "inherit"; }
protected int isImport(SimpleNode node) { return node->get_any_name() == "import"; }
protected int isDoc(SimpleNode node) { return node->get_any_name() == "doc"; }
protected int isDocGroup(SimpleNode node) { return node->get_any_name() == "docgroup"; }
protected int isModifiers(SimpleNode node) { return node->get_any_name() == "modifiers"; }

protected string getName(SimpleNode node) {
  string name = node->get_attributes() && node->get_attributes()["name"];
  if (name) {
    if (isInherit(node) || isImport(node)) {
      // Separate name-space for inherits and imports.
      return node->get_any_name() + ":" + name;
    }
  }
  return name;
}

protected int isText(SimpleNode node) { return node->get_node_type() == XML_TEXT; }

// This function is just used to get something suitable to use
// for sorting multiple docgroups for the same symbol.
protected string renderType(SimpleNode node)
{
  SimpleNode type_node;
  if ((< "method", "variable", "constant", "directive", "generic",
	 "typedef", "inherit", "import" >)[node->get_any_name()]) {
    type_node = node;
  } else {
    type_node =
      node->get_first_element("method") ||
      node->get_first_element("variable") ||
      node->get_first_element("constant") ||
      node->get_first_element("directive") ||
      node->get_first_element("generic") ||
      node->get_first_element("typedef") ||
      node->get_first_element("inherit") ||
      node->get_first_element("import");
    if (!type_node) {
      werror("Unknown type_node: %O\n", node->render_xml());
      type_node = node;
    }
  }
  return type_node->render_xml();
}

protected SimpleNode mergeDoc(SimpleNode orig, SimpleNode new)
{
  // NB: There can only be one <text> node in a <doc> node,
  //     and it comes first among the element nodes.
  SimpleNode orig_text = orig->get_first_element("text");
  SimpleNode new_text = new->get_first_element("text");
  if (new_text && sizeof(String.trim(new_text->value_of_node()))) {
    if (!orig_text) {
      orig->add_child(new_text);
    } else if (!sizeof(String.trim(orig_text->value_of_node()))) {
      orig->replace_child(orig_text, new_text);
    } else {
      orig_text->replace_children(orig_text->get_children() +
				  new_text->get_children());
    }
  }

  // Append the remaining (typically <group>) nodes in new after
  // the previously existing in orig.
  array(SimpleNode) new_children = new->get_children() - ({ new_text });
  orig->replace_children(orig->get_children() + new_children);
}

//!   Puts all children of @[source] into the tree @[dest], in their
//!   correct place module-hierarchically.
//!
//!   Used to merge the results of extractions of different Pike and C files.
//!
//!   Some minor effort is expended to normalize the result to some
//!   sort of canonical order.
//!
//! @param source
//! @param dest
//!   The nodes @[source] and @[dest] are @tt{<class>@}, @tt{<module>@},
//!   @tt{<namespace>@} or @tt{<autodoc>@} nodes that are identical in
//!   the sense that they represent the same module, class or namespace.
//!   Typically they both represent @tt{<autodoc>@} nodes.
//!
//! @note
//!   Both @[source] and @[dest] are modified destructively.
//!
//! @note
//!   After calling this method, any @tt{<class>@} or @tt{<module>@} nodes
//!   that have been marked with @@appears or @@belongs, are still in the
//!   wrong place in the tree, so @[handleAppears()] (or @[postProcess()])
//!   must be called on the whole documentation tree to relocate them once
//!   the tree has been fully merged.
void mergeTrees(SimpleNode dest, SimpleNode source)
{
  mapping(string : SimpleNode) dest_children = ([]);
  mapping(string : array(SimpleNode)) dest_groups = ([]);
  SimpleNode dest_has_doc;
  array(SimpleNode) dest_annotations = ({});
  array(SimpleNode) dest_attributes = ({});
  multiset(string) dest_modifiers = (<>);
  array(SimpleNode) other_children = ({});

  if ((dest->get_node_type() == Parser.XML.Tree.XML_ROOT) ||
      (source->get_node_type() == Parser.XML.Tree.XML_ROOT)) {
    error("mergeTrees() MUST be called with element nodes.\n");
  }

  // Transfer any attributes (like eg appears).
  mapping(string:string) dest_attrs = dest->get_attributes();
  foreach(source->get_attributes(); string attr; string val) {
    if ((dest_attrs[attr] || val) != val) {
      processWarning("Attribute '" + attr +
		     "' ('" + dest_attrs[attr] + "') for node " +
		     getName(dest) +
		     "differs from the same for node " +
		     getName(source) +
		     " ('" + val + "').");
    } else {
      dest_attrs[attr] = val;
    }
  }

  foreach(dest->get_children(), SimpleNode node) {
    string name = getName(node);
    if (name) {
      dest_children[name] = node;
    } else if (isDoc(node)) {
      // Strip empty doc nodes.
      if (sizeof(String.trim(node->value_of_node())))
	dest_has_doc = node;
    } else if (isDocGroup(node)) {
      // Docgroups are special:
      //  * More than one symbol my be documented in the group.
      //  * The same symbol may be documented multiple times
      //    with different signatures.
      foreach(node->get_elements(), SimpleNode sub) {
	if (name = getName(sub)) {
	  dest_groups[name] += ({ node });
	}
      }
    } else if (isModifiers(node)) {
      dest_modifiers = (multiset(string))node->get_elements()->get_any_name();
    } else if (!isText(node) ||
               sizeof(String.trim(node->value_of_node()))) {
      other_children += ({ node });
    }
  }

  array(SimpleNode) children = source->get_elements();
  foreach(children; int i; SimpleNode node) {
    switch(node->get_any_name()) {
      case "appendix":
	// FIXME: Warn when not in compat mode.
	// FALL_THROUGH
      case "namespace":
      case "class":
      case "module":
      case "enum":
        {
	  string name = getName(node);

	  if (!name) {
            if (node->get_any_name() != "enum") {
              processError("No name for %s:\n"
                           "%O\n",
                           node->get_any_name(), node->render_xml()[..256]);
            }

            name = "";
	  }

	  SimpleNode n = dest_children[name];
	  if (n) {
	    if (node->get_any_name() != n->get_any_name()) {
	      if (!(<"module", "class">)[n->get_any_name()] ||
		  !(<"module", "class">)[node->get_any_name()]) {
		processError("entity '" + name +
			     "' used both as a " + node->get_any_name() +
			     " and a " + n->get_any_name() + ".");
	      }
	      processWarning("entity '" + name +
			     "' used both as a " + node->get_any_name() +
			     " and a " + n->get_any_name() + ".");
	      processWarning("Converting to 'class'.");
	      n->set_tag_name("class");
	      node->set_tag_name("class");
	    }
	  } else {
	    // Create a dummy node to merge with, so that we can normalize.
	    n = SimpleElementNode(node->get_any_name(),
				  node->get_attributes());
	    dest_children[name] = n;
	  }
	  mergeTrees(n, node);
        }
	children[i] = 0;
        break;

      case "docgroup":
	{
	  foreach(node->get_elements(), SimpleNode sub) {
	    string name = getName(sub);
	    if (!name) continue;
	    dest_groups[name] += ({ node });
	  }
	  SimpleNode doc = node->get_first_element("doc");
          if (doc && !sizeof(String.trim(doc->value_of_node()))) {
	    // The doc is NULL.
	    node->remove_child(doc);
	  }
        }
	children[i] = 0;
        break;

      case "modifiers":
        dest_modifiers |= (multiset)node->get_elements()->get_any_name();
        break;

      case "attributes":
        dest_attributes += node->get_elements();
        break;

      case "annotations":
        dest_annotations += node->get_elements();
        break;

      case "doc":
        if (!sizeof(String.trim(node->value_of_node()))) {
	  // NULL doc.
	} else if (dest_has_doc) {
	  if ((node->get_attributes()["placeholder"] == "true") ||
              (String.trim(node->value_of_node()) ==
               String.trim(dest_has_doc->value_of_node()))) {
	    // New doc is placeholder or same as old.
	  } else if (dest_has_doc->get_attributes()["placeholder"] != "true") {
	    // werror("Original doc: %O\n", dest_has_doc->value_of_node());
	    // werror("New doc: %O\n", node->value_of_node());
	    if (isNameSpace(dest))
	      processWarning("Duplicate documentation for namespace " +
			     getName(dest));
	    else if (isClass(dest))
	      processWarning("Duplicate documentation for class " +
			     getName(dest));
	    else if (isModule(dest))
	      processWarning("Duplicate documentation for module " +
			     getName(dest));
	    else
	      processWarning("Duplicate documentation");
	    // Attempt to merge the two.
	    mergeDoc(dest_has_doc, node);
	  } else {
	    // Old doc was placeholder or empty.
	    dest_has_doc = node;
	  }
        } else {
	  dest_has_doc = node;
	}
	children[i] = 0;
	break;

      default:
	if (!isText(node) ||
            sizeof(String.trim(node->value_of_node()))) {
	  if (node->get_any_name() != "source-position") {
	    werror("Got other node: %O\n", node->render_xml());
	  }
	  other_children += ({ node });
	}
	children[i] = 0;
	break;
    }
  }

  source->replace_children(children - ({ 0 }));

  // Create a canonical order (and whitespace) for the children
  // of the dest node.
  children = ({});

  if (sizeof(dest_annotations)) {
    SimpleElementNode annotations = SimpleElementNode("annotations", ([]));
    annotations->replace_children(dest_annotations);
    children = ({ SimpleTextNode("\n"), annotations });
  }

  if (sizeof(dest_attributes)) {
    SimpleElementNode attributes = SimpleElementNode("annotations", ([]));
    attributes->replace_children(dest_attributes);
    children = ({ SimpleTextNode("\n"), attributes });
  }

  if (sizeof(dest_modifiers)) {
    SimpleElementNode modifiers = SimpleElementNode("modifiers", ([]));
    modifiers->replace_children(map(indices(dest_modifiers),
				    SimpleElementNode, ([])));
    children += ({ SimpleTextNode("\n"), modifiers });
  }

  if (dest_has_doc) {
    children += ({ SimpleTextNode("\n"), dest_has_doc });
  }

  multiset(SimpleNode) added_nodes = (<>);

  foreach(sort(indices(dest_groups)), string name) {
    array(SimpleNode) nodes = dest_groups[name];

    if (!nodes) continue;

    if (sizeof(nodes) > 1) {
      array(SimpleNode) filtered =
        filter(nodes, nodes->get_first_element("doc"));
      if (sizeof(filtered)) {
        // Keep only the nodes that have documentation.
        nodes = filtered;
      }
    }

    if (sizeof(nodes) > 1)
      sort(map(nodes, renderType), nodes);

    foreach(nodes, SimpleNode n) {
      if (added_nodes[n]) continue;

      children += ({ SimpleTextNode("\n"), n, });
      added_nodes[n] = 1;
    }
  }

  foreach(sort(indices(dest_children)), string name) {
    SimpleNode node = dest_children[name];

    if (!node) continue;

    children += ({ SimpleTextNode("\n"), node, });
  }

  // Handle any remaining nodes.
  if (sizeof(other_children)) {
    if (!isText(other_children[0]))
      children += ({ SimpleTextNode("\n") });
    children += other_children;
    if (!isText(other_children[-1]))
      children += ({ SimpleTextNode("\n") });
  } else
    children += ({ SimpleTextNode("\n") });

  dest->replace_children(children);
}

protected void reportError(string filename, mixed ... args) {
  werror("[%s]\t%s\n", filename, sprintf(@args));
}

//========================================================================
// HANDLING @appears directives
//========================================================================

protected object(SimpleNode)|zero findNode(SimpleNode root,
                                           array(string) ref) {
  SimpleNode n = root;
  // top:: is an anchor to the root of the current namespace.
  if (sizeof(ref) && ref[0] == "top::")
    ref = ref[1..];
  if (!sizeof(ref))
    return root;
  while (sizeof(ref)) {
    array(SimpleNode) children = n->get_children();
    object(SimpleNode)|zero found = 0;
    foreach (children, SimpleNode child) {
      string tag = child->get_any_name();
      if (tag == "namespace" || tag == "module" || tag == "class") {
        string|zero name = child->get_attributes()["name"];
        if (name && name == ref[0]) {
          found = child;
          break;
        }
      }
    }
    if (!found) {
      if ((n == root) && (root->get_any_name() == "autodoc")) {
	// Create namespaces on demand.
	found = SimpleElementNode("namespace", ([ "name": ref[0] ]));
	root->add_child(found);
      } else {
	return 0;
      }
    }
    n = found;
    ref = ref[1..];
  }
  return n;
}

protected class ReOrganizeTask(SimpleNode n, SimpleNode parent) {
  array(string) belongsRef;
  string newName;

  protected string _sprintf(int c, mixed|void ignored) {
    if (c == 'O') {
      return sprintf("%O(n: %O[%O], parent: %O): belongs: %O, name: %O",
                     this_program,
                     n->get_any_name(),
                     n->get_attributes()->name ||
                     n->get_attributes()["homogen-name"],
                     parent->get_any_name(),
                     belongsRef * ".", newName);
    }
    return UNDEFINED;
  }
}

protected array(ReOrganizeTask) tasks;

// current is a <module>, <class> or <docgroup> node
protected void recurseAppears(string namespace,
			   SimpleNode current,
			   SimpleNode parent) {
  mapping attr = current->get_attributes() || ([]);
  if (attr["appears"] || attr["belongs"] || attr["global"]) {
    ReOrganizeTask t = ReOrganizeTask(current, parent);
    parent->remove_child(current);
    array(string) a = ({});
    if (string attrRef = attr["appears"]) {
      a = splitRef(attrRef);
      t->newName = a[-1];
      a = a[0 .. sizeof(a)-2];
    }
    else if (string belongsRef = attr["belongs"]) {
      a = splitRef(belongsRef);
    }
    if (sizeof(a) && has_suffix(a[0], "::")) {
      // Note: This assignment affects the default namespace
      //       for nodes under this one, but it seems a
      //       reasonable behaviour.
      if (a[0] != "top::")
	namespace = a[0];
    } else {
      // Prefix with the current namespace.
      a = ({ namespace }) + a;
    }
    // Strip the :: from the namespace name.
    a[0] = a[0][..<2];
    t->belongsRef = a;
    tasks += ({ t });
  }
  if ( (<"class", "module">)[ current->get_any_name() ] )
    foreach (current->get_children(), SimpleNode child)
      if ((<"module", "class", "docgroup">)[child->get_any_name()])
        recurseAppears(namespace, child, current);
}

//! Take care of all the @@appears and @@belongs directives everywhere,
//! and rearranges the nodes in the tree accordingly
//!
//! @param root
//!   The root (@tt{<autodoc>@}) node of the documentation tree.
void handleAppears(SimpleNode root, .Flags|void flags)
{
  if (undefinedp(flags)) flags = .FLAG_NORMAL;
  tasks = ({ });
  foreach(root->get_elements("namespace"), SimpleNode namespaceNode) {
    string namespace = namespaceNode->get_attributes()->name + "::";
    foreach(namespaceNode->get_children(), SimpleNode child) {
      if ((<"module", "class", "docgroup">)[child->get_any_name()]) {
	recurseAppears(namespace, child, namespaceNode);
      }
    }
  }
  tasks = Array.sort_array(
    tasks,
    lambda (ReOrganizeTask task1, ReOrganizeTask task2) {
      return sizeof(task1->belongsRef) > sizeof(task2->belongsRef);
    } );
  foreach (tasks, ReOrganizeTask task) {
    SimpleNode n = task->n;
    string type = n->get_any_name();
    array(string) belongsRef = task->belongsRef;
    string newName = task->newName;
    SimpleNode belongsNode = findNode(root, belongsRef);
    if (!belongsNode) {
      if (flags & .FLAG_VERB_MASK)
	werror("Couldn't find the new parent node: %O for fragment:\n%s\n",
	       belongsRef*".", (string)n);
      task->parent->add_child(n);	// Attempt to restore the doc node.
      continue;
    }
    if (type == "docgroup") {
      if (newName) {
	mapping m = n->get_attributes();
	if(m["homogen-name"])
	  m["homogen-name"] = newName;
        foreach (n->get_children(), SimpleNode child)
          if (child->get_node_type() == XML_ELEMENT) {
            mapping attributes = child->get_attributes();
            if (attributes["name"])
              // this ought to happen only once in this loop...
              attributes["name"] = newName;
          }
      }
    }
    else if (type == "class" || type == "module") {
      if (newName)
        n->get_attributes()["name"] = newName;
    }

    m_delete(n->get_attributes(), "belongs");
    m_delete(n->get_attributes(), "appears");

    // Perform a merge in case the destination already has some doc.
    if ((flags & .FLAG_VERB_MASK) >= .FLAG_VERBOSE) {
      werror("Merging <%s> node %s:: with <%s> %s...\n",
	     belongsNode->get_any_name(), belongsRef*".",
	     n->get_any_name(), newName || "");
    }
    SimpleNode fakeBelongsNode =
      SimpleElementNode(belongsNode->get_any_name(), ([]))->add_child(n);
    mergeTrees(belongsNode, fakeBelongsNode);
  }
}

//========================================================================
// RESOLVING REFERENCES
//========================================================================

constant pike_release_versions = ({
  "7.0", "7.2", "7.4", "7.6", "7.8", "8.0", "9.0", "9.2",
});
constant pike_devel_versions = ({
  "0.7", "7.1", "7.3", "7.5", "7.7", "7.9", "8.1", "9.1",
});

constant pike_release_to_devel_version =
  mkmapping(pike_release_versions, pike_devel_versions);
constant pike_devel_to_release_version =
  mkmapping(pike_devel_versions, pike_release_versions);

// Rather DWIM splitting of a string into a chain of identifiers:
// "Module.Class->funct(int i)" ==> ({"Module","Class","func"})
// "\"foo.pike\"" ==> ({ "\"foo.pike\"" })
// ".protocol" ==> ({ "", "protocol" })
// ".module.ANY" ==> ({ "", "ANY" })
// "predef::GI.repository.4.0.Gtk" ==> ({ "predef::", "GI", "repository",
//                                        "4", "0", "Gtk" })
protected array(string) splitRef(string ref) {
  if ((sizeof(ref)>1) && (ref[0] == '"')) {
    if ((ref == "\".\"") || (ref == "\"module.pmod\"")) {
      // Some special cases for referring to the current module.
      return ({ "" });
    }
    // Explictly named program.
    // Try to DWIM it...
    ref = ref[1..<1];
    ref = replace(ref, ({ ".pike", ".pmod" }), ({ "", "" }));
    // FIXME: What about module.pike/module.pmod?
    return ref/"/";
  }
  while(has_prefix(ref, "\0")) {
    ref = ref[1..];
  }
  array(string) a = Parser.Pike.split(ref);
  string namespace;
  array result = ({});
  if (sizeof(a)) {
    // Check for a namespace.
    if (a[0] == "::") {
      namespace = "::";
      a = a[1..];
    } else if ((sizeof(a) > 1) && a[1] == "::") {
      namespace = a[0]+"::";
      a = a[2..];
    }
  }
  if (namespace) {
    result = ({ namespace });
  } else if (a[0] == ".") {
    result = ({ "" });
    a = a[1..];
    if (sizeof(a) > 1 && (a[0] == "module") && (a[1] == ".")) {
      // .module.XXXX
      a = a[2..];
    }
  }
  for (;;) {
    if (!sizeof(a))
      return result;
    string token = a[0];
    a = a[1..];
    if (isIdent(token) || isInteger(token))
      result += ({ token });
    else
      return result;
    token = sizeof(a) ? a[0] : "";
    if (token == "(") {
      // Skip parenthesized expressions.
      int cnt = 1;
      int i = 1;
      while ((cnt > 0) && (i < sizeof(a))) {
	if (a[i] == "(") cnt++;
	else if (a[i] == ")") cnt--;
	i++;
      }
      a = a[i..];
      token = sizeof(a) ? a[0] : "";
    }
    if ((<".", "->">)[token])
      a = a[1..];
    else if (has_prefix(token, ".")) {
      a[0] = a[0][1..];
    } else
      return result;
  }
}

protected string mergeRef(array(string) ref) {
  string s = "";
  if (sizeof(ref) && has_suffix(ref[0], "::")) {
    s = ref[0];
    ref = ref[1..];
  }
  s += (ref - ({ "" })) * ".";
  return s;
}

protected class Scope(string|void type, string|void name,
                      int(1bit)|void is_global) {
  multiset(string) idents = (<>);

  multiset(string) failures = (<>);

  protected string _sprintf(int t) {
    return t=='O' && sprintf("%O(%O:%O:%s)", this_program, type, name,
			     (sort(indices(idents))*",") );
  }
}

protected class ScopeStack {
  mapping(string:array(Scope)) scopes = ([]);
  mapping(string:multiset(string)) namespace_extends = ([]);
  string namespace = "predef";

  array(array(string|array(Scope))) namespaceStack = ({});

  void enter(string|void type, string|void name, int(1bit)|void is_global) {
    //werror("entering scope type(%O), name(%O)\n", type, name);
    if (type == "namespace") {
      namespaceStack += ({ ({ namespace, scopes[name] }) });
      scopes[namespace = name] = ({ Scope(type, name+"::", is_global) });
      if (name = pike_release_to_devel_version[name]) {
	// Add an alias for development version.
	scopes[name] = scopes[namespace];
      }
    } else {
      if (!sizeof(scopes[namespace]||({}))) {
	werror("WARNING: Implicit enter of namespace %s:: for %s %s\n",
	       namespace, type, name||"");
        scopes[namespace] = ({ Scope("namespace", namespace+"::", is_global) });
      }
      scopes[namespace] += ({ Scope(type, name, is_global) });
    }
  }

  void leave() {
    if (sizeof(scopes[namespace]||({}))) {
      if (sizeof(scopes[namespace][-1]->failures)) {
	werror("WARNING: Failed to resolv the following symbols in scope %O:\n"
	       "%{  %O\n%}\n",
	       namespace + "::" + scopes[namespace][1..]->name * ".",
	       indices(scopes[namespace][-1]->failures));
      }
      if (sizeof(scopes[namespace][-1]) == 1) {
	// Leaving namespace...
	scopes[namespace] = namespaceStack[-1][1];
	namespace = namespaceStack[-1][0];
	namespaceStack = namespaceStack[..<1];
      } else {
	scopes[namespace] = scopes[namespace][..<1];
      }
    }
  }

  void extend_namespace(string parent, string child)
  {
    if (!namespace_extends[child]) {
      namespace_extends[child] = (<parent>);
    } else {
      namespace_extends[child][parent] = 1;
    }
  }

  void addName(string sym) { scopes[namespace][-1]->idents[sym] = 1; }

  void remName(string sym) { scopes[namespace][-1]->idents[sym] = 0; }

  mapping resolveRef(string ref) {
    array(string) idents = splitRef(ref);
    int not_param = has_suffix(ref, "()");
    if (!sizeof(idents))
      return ([ "resolution-failure" : "yes" ]);

#if 0
    if (has_prefix(ref, "glGetIntegerv")) {
      werror("ref:%O\n"
	     "idents:%O\n"
	     "stack:%O\n",
	     ref, idents,
	     namespaceStack);
    }
#endif /* 0 */

    if (has_suffix(idents[0], "::")) {
      // Namespace specifier.
      if (idents[0] == "top::") {
	// top:: is an anchor to the root of the current namespace.
	idents[0] = namespace + "::";
      }
      ref = mergeRef(idents);

      // we consider it to be an absolute reference
      // TODO: should we check that the symbol really DOES appear
      // in the specified scope too?
      return ([ "resolved" : ref ]);
    }

    // Relative reference.
    if (!scopes[namespace][-1]->failures[ref]) {
      array(string) matches = ({});

      ref = (idents - ({""}))*".";

      string firstIdent = idents[0];
      for(int i = sizeof(scopes[namespace]); i--;) {
	Scope s = scopes[namespace][i];
	if (s->idents[firstIdent] || s->idents["/precompiled/" + firstIdent])
	  if (s->type == "params" && !not_param) {
	    return ([ "param" : ref ]);
	  }
	  else {
	    //werror("[[[[ found in type(%O) name(%O)\n", s->type, s->name);
	    string res = namespace + "::";
	    // work our way from the root of the stack
	    for (int j = 1; j <= i; j++) {
	      string name = scopes[namespace][j]->name;
	      if (name && name != "")
		res += name + ".";
	      //werror("[[[[ name == %O\n", name);
	    }
	    if (!s->idents[firstIdent]) res += "/precompiled/";
	    matches += ({ res + ref });
	  }
      }
      string|zero ns = namespace;
      for (multiset(string) extends = namespace_extends[ns];
	   (ns && extends); extends = namespace_extends[ns]) {
	ns = 0;
	foreach(extends; string ns2;) {
	  if (namespace_extends[ns2]) ns = ns2;
	  matches += ({ ns2 + "::" + ref });
	}
      }
      if (sizeof(matches)) {
	return ([ "resolved" : matches*"\0" ]);
      }
      // Resolution failure.
      int i;
      for (i = sizeof(scopes[namespace]); i--;) {
	if (scopes[namespace][i]->type != "params") {
	  scopes[namespace][i]->failures[ref] = 1;
	  break;
	}
      }
    }
    return ([ "resolution-failure" : "yes" ]);
  }
}

protected void fixupRefs(ScopeStack scopes, SimpleNode node) {
  node->walk_preorder(
    lambda(SimpleNode n) {
      if (n->get_node_type() == XML_ELEMENT) {
        // More cases than just "ref" ??
        // Add them here if we decide that also references in e.g.
        // object types should be resolved.
	string name = n->get_any_name();
        if ((<"ref", "classname", "object">)[name]) {
          mapping m = n->get_attributes();
          if (m["resolved"])
            return;
          mapping resolved = scopes->resolveRef(m->to || n->value_of_node());
          foreach (indices(resolved), string i)
            m[i] = resolved[i];
        }
      }
    }
  );
}

// expects a <autodoc>, <namespace>, <module> or <class> node
protected void resolveFun(ScopeStack scopes, SimpleNode node) {
  if (node->get_any_name() == "namespace") {
    // Create the namespace.
    scopes->enter("namespace", node->get_attributes()["name"],
                  !!node->get_attributes()["is_global"]);
  }
  // first collect the names of all things inside the scope
  foreach (node->get_children(), SimpleNode child) {
    if (child->get_node_type() == XML_ELEMENT) {
      switch (child->get_any_name()) {
        case "docgroup":
          // add the names of all things documented
          // in the docgroup.
          foreach (child->get_children(), SimpleNode thing)
            if (child->get_node_type() == XML_ELEMENT) {
              mapping attributes = thing->get_attributes() || ([]);
              string name = attributes["name"];
              if (name)
                scopes->addName(name);
            }
          break;
        case "module":
        case "class":
          // add the name of the submodule/subclass to the scope
          string name = child->get_attributes()["name"];
          if (name)
            scopes->addName(name);
          break;
        default:
          break; // do nothing (?)
      }
    }
  }
  foreach (node->get_children(), SimpleNode child) {
    if (child->get_node_type() == XML_ELEMENT) {
      string tag = child->get_any_name();
      switch (tag) {
        case "namespace":
	  resolveFun(scopes, child);
	  break;
        case "class":
        case "module":
          scopes->enter(tag, child->get_attributes()["name"],
                        !! child->get_attributes()["is_global"]);
          {
            resolveFun(scopes, child);
          }
          scopes->leave();
          break;
        case "docgroup":
          {
            scopes->enter("params");
            foreach (child->get_children(), SimpleNode n) {
              if (n->get_any_name() == "method") {
                foreach (filter(n->get_children(),
                                lambda (SimpleNode n) {
                                  return n->get_any_name() == "arguments";
                                }), SimpleNode m)
                  foreach (m->get_children(), SimpleNode argnode) {
		    if(argnode->get_node_type() != XML_ELEMENT)
		      continue;
                    scopes->addName(argnode->get_attributes()["name"]);
		  }
	      }
	    }
            object(SimpleNode)|zero doc = 0;
	    foreach(child->get_children(), SimpleNode n) {
	      if (n->get_any_name() == "doc") {
		doc = n;
		fixupRefs(scopes, n);
	      }
	    }
	    if (!doc)
	      werror("No doc element found\n%s\n\n", child->render_xml());
	    scopes->leave();
	    if (((child->get_attributes()["homogen-type"] == "inherit") ||
		 (child->get_attributes()["homogen-type"] == "import")) &&
		(child->get_attributes()["homogen-name"])) {
	      // Avoid finding ourselves...
	      scopes->remName(child->get_attributes()["homogen-name"]);
	      foreach(child->get_children(), SimpleNode n) {
		if (n->get_any_name() != "doc") {
		  fixupRefs(scopes, n);
		}
	      }
	      scopes->addName(child->get_attributes()["homogen-name"]);
	    } else {
	      foreach(child->get_children(), SimpleNode n) {
		if (n->get_any_name() != "doc") {
		  fixupRefs(scopes, n);
		}
	      }
	    }
          }
          break;
        case "doc":  // doc for the <class>/<module> itself
          fixupRefs(scopes, child);
          break;
        case "inherit":
        case "import":
	  child = child->get_first_element("classname");
          mapping m = child->get_attributes();
          if (m["resolved"])
            break;
          mapping resolved = scopes->resolveRef(child->value_of_node());
          foreach (resolved; string i; string v)
	    m[i] = v;
	  // werror("Inherit: m:%O\n", m);
	  break;
        default:
          ; // do nothing
      }
    }
  }
  if (node->get_any_name() == "namespace") {
    // Leave the namespace.
    scopes->leave();
  }
}

// Resolves references, regarding the SimpleNode 'tree' as the root of
// the whole hierarchy. 'tree' might be the node <root> or <module
// name="Pike">
void oldResolveRefs(SimpleNode tree) {
  ScopeStack scopes = ScopeStack();
  scopes->enter("namespace", "predef");    // The default scope
  resolveFun(scopes, tree);
  scopes->leave();
}

protected inline enum LookupFlags {
  LOOKUP_DEFAULT = 0,
  LOOKUP_TRACE = 1,
  LOOKUP_NO_IMPORTS = 2,
}

protected class DummyNScope(string name)
{
  string|zero lookup(array(string) ref)
  {
    return 0;
  }
}

ADT.Queue(<NScope>) pending_inherits = ADT.Queue(<NScope>)();

//! A symbol lookup scope.
class NScope
{
  string name;
  int(1bit) is_global;
  string node_name;
  string type;
  string path;

  //! Canonical target specified by @@alias, and its resolved scope.
  string alias;
  NScope canonical;
  NScope alias_target;

  mapping(string:int(1..1)|NScope) symbols = ([]);
  mapping(string:string|NScope) imported_symbols;
  mapping(string:string|NScope) inherits;
  multiset(string|NScope) imports;

  // @[tree] is a node of type autodoc, namespace, module, class, enum,
  // or docgroup.
  protected void create(SimpleNode tree, string|void path)
  {
    if (tree->get_node_type() == XML_ROOT) {
      tree = tree->get_first_element();
    }
    type = tree->get_any_name();
    node_name = name = tree->get_attributes()->name;
    alias = tree->get_attributes()->alias;
    if (path) {
      name = path + name;
      path = name + ".";
    } else if (type == "namespace") {
      name += "::";
      path = name;
    } else if (type != "autodoc") {
      error("Unsupported node type: %O, name: %O, path: %O\n",
	    type, name, path);
    }
    if (!(<"autodoc", "namespace", "module", "class", "method", "enum",
            "variable", "constant" >)[type]) {
      error("Unsupported node type: %O, name: %O, path: %O\n",
	    type, name, path);
    }
    this::path = path;
    if (tree->get_attributes()->is_global) {
      is_global = 1;
    }
    enterNode(tree);
  }

  //! This function improves the symbol resolution by adding
  //! implicit inherits for modules in compatibility namespaces.
  void addImplicitInherits(string|void fallback_namespace)
  {
    switch(type) {
    default:
      return;
    case "autodoc":
      foreach(symbols;;int(1..)|NScope scope) {
	if (objectp(scope)) {
	  scope->addImplicitInherits();
	}
      }
      break;
    case "namespace":
      if (inherits && sizeof(inherits) == 1) {
        string inh = indices(inherits)[0];
        if (has_prefix(inh, "\0")) break;
        foreach(symbols;; int(1..)|NScope scope) {
	  if (objectp(scope)) {
            scope->addImplicitInherits(inh);
	  }
	}
      }
      break;
    case "module":
      if (!inherits) inherits = ([]);
      if (!has_suffix(fallback_namespace, "::")) {
        fallback_namespace += "::";
      }
      string inh = fallback_namespace + (name/"::")[-1];
      inherits["\0"+inh] = inh;
      foreach(symbols;;int(1..)|NScope scope) {
	if (objectp(scope)) {
	  scope->addImplicitInherits(fallback_namespace);
	}
      }
      pending_inherits->put(this);
      break;
    }
  }

  array(SimpleNode) object_types_for_node(SimpleNode n)
  {
    switch(n->get_any_name()) {
    case "type": case "subtype": case "returntype":
    case "or": case "and":
      return map(n->get_children(), object_types_for_node) * ({});
    case "object":
      return ({ n });
    case "attribute":
      return map(n->get_elements("subtype"), object_types_for_node) * ({});
    }

    return ({});
  }

  void enterNode(SimpleNode tree)
  {
    foreach(tree->get_children(), SimpleNode child) {
      string n;
      switch (child->get_any_name()) {
      case "docgroup":
	string h_name = child->get_attributes()["homogen-name"];
	NScope h_scope = symbols[h_name];
	foreach(child->get_children(), SimpleNode thing) {
	  n = (thing->get_attributes() || ([]))->name;
	  string subtype = thing->get_any_name();
	  switch(subtype) {
          case "variable":
          case "constant":
            // The above need a scope in case they are indexed via.
            // Eg: SSL.Port()->ctx->add_cert().
            //
            // FALL_THROUGH
	  case "method":
	    if (n) {
              // NB: h_scope is used to join the scopes for the various
              //     methods so that the documentation can refer to any
              //     of the method arguments.
              //     Cf: Stdio.File()->set_read_callback() et al.
              //
              // NB: Note that this will pollute the scope for methods
              //     that have multiple documentation blocks where one
              //     or more are non-homogenous. In practice this should
              //     not be a problem.
              //
              // FIXME: The above also has the potential issue where there
              //        are separate documentation blocks for two methods,
              //        followed by a common documentation block. This will
              //        cause one of the earlier scopes to be lost.
	      NScope scope = h_scope || symbols[n];
	      if (!scope) {
		scope = NScope(thing, path);
	      } else if (!objectp(scope)) {
		werror("%s is both a non-scope and a %s scope!\n",
		       path + n, subtype);
		scope = NScope(thing, path);
	      } else {
		scope->enterNode(thing);
	      }
              string target = child->get_attributes()->alias ||
                thing->get_attributes()->alias;
              if (target) {
                if (scope->alias && scope->alias != target)
                  error("Conflicting @alias targets for %s.\n", scope->name);
                scope->alias = target;
              }
              h_scope = symbols[n] = scope;
	    }
	    break;
	  case "import":
	    SimpleNode imp = thing->get_first_element("classname");
	    string scope = imp->value_of_node();
	    if (!n) n = scope;
            mapping(string:string) attrs = thing->get_attributes();
	    // We can't lookup the import yet, so put a place holder for it.
            if (attrs->symbol) {
              if (!imported_symbols) imported_symbols = ([]);
              imported_symbols[(scope/".")[-1]] =
                (attrs->recurse? "\0": "") + scope;
            } else if (imports) {
	      imports[scope] = 1;
	    } else {
	      imports = (< scope >);
	    }
            pending_inherits->put(this);
	    break;
	  case "inherit":
	    SimpleNode inh = thing->get_first_element("classname");
	    scope = inh->value_of_node();
	    if (!n) n = scope;
	    // We can't lookup the inherit yet, so put a place holder for it.
	    if (inherits) {
	      inherits[n] = scope;
	    } else {
	      inherits = ([ n:scope ]);
	    }
            pending_inherits->put(this);
	    break;
	  default:
            // variable, constant, typedef, generic, enum, etc.
	    if (n) {
	      if (objectp(symbols[n])) {
		werror("%s is both a %s scope and a %O!\n",
		       path + n, symbols[n]->type, subtype);
	      } else {
		symbols[n] = 1;
	      }
	    }
	    break;
	  }
	}
	break;
      case "namespace":
      case "module":
      case "class":
      case "enum":
	// FIXME: What about unnamed enums?
	n = child->get_attributes()->name;
	if (n) {
	  if (child->get_any_name() == "namespace") {
	    n += "::";
	  }
	  symbols[n] = NScope(child, path);
	  if (child->get_any_name() == "enum") {
	    // Ugly kludge:
	    // Use an implicit inherit to be able to find the values
	    // where expected...
	    if (inherits) {
	      inherits["\0"+n] = symbols[n];
	    } else {
	      inherits = ([ "\0"+n:symbols[n] ]);
	    }
	    break;
	  }
	}
	break;
      case "arguments":
        foreach(child->get_elements("argument"), SimpleNode arg) {
          string arg_name = arg->get_attributes()->name;
          if (objectp(symbols[arg_name])) {
            werror("%s is both a %s scope and an argument!\n",
                   path + arg_name, h_scope->type);
          } else {
            symbols[arg_name] = 1;
	  }
	}
	break;
      case "type":
        // Handle stuff like @[SSL.Port()->ctx->add_cert()].
        // FALL_THROUGH
      case "returntype":
        // Handle stuff like @[master()->report()].
        // CAVEAT: This causes references to symbols from
        //         the function doc to also follow the return
        //         value's type. In practice this is likely
        //         not a problem.
        foreach(Array.uniq(object_types_for_node(child)), SimpleNode obj_type) {
          string obj_name = String.trim(obj_type->value_of_node());
          if (!sizeof(obj_name)) continue;
          if (!inherits) inherits = ([]);
          inherits["\0" + obj_name] = obj_name;
          pending_inherits->put(this);
        }
        break;
      default:
	break;
      }
    }
  }

  protected string _sprintf(int c)
  {
    return sprintf("NScope(type:%O, name:%O, symbols:%d, inherits:%d)",
		   type, name, sizeof(symbols), sizeof(inherits||([])));
  }

  string|zero lookup(array(string) path, int(0..1)|void no_imports,
                     multiset(NScope) seen = (<>))
  {
    if (alias_target && sizeof(path) && !symbols[path[0]])
      return alias_target->lookup(path, no_imports, seen);

    if( !sizeof(path) )
      return name;

    if (seen[this]) return 0;

    seen[this] = 1;

    int(1bit)|NScope scope =
      symbols[path[0]] || symbols["/precompiled/"+path[0]];

    if (!scope && has_prefix(path[0], "`") && !has_prefix(path[0], "``")) {
      // Potential getter/setter.
      string sym = path[0][1..];
      if (has_suffix(path[0], "=")) {
        sym = sym[..<1];
      }
      scope = symbols[sym];
    }

    if (!scope) {
      // Not immediately available in this scope.
      if (imported_symbols && (scope = imported_symbols[path[0]])) {
        if (objectp(scope)) {
          string res = scope->lookup(path[1..], 1, seen);
          if (res) return res;
        }
      }

      if (inherits) {
        // Use a stable tie-break when several inherits define the same name.
        foreach(sort(indices(inherits)), string inh) {
          string|NScope inherited = inherits[inh];
          if (objectp(inherited)) {
            string res = inherited->lookup(path, 1, seen);
            if (res) return res;
          }
        }
      }
      if (imports && !no_imports) {
	foreach(imports; scope; ) {
	  if (objectp(scope)) {
            string res = scope->lookup(path, 1, seen);
	    if (res) return res;
	  }
	}
      }
      return 0;
    } else if (sizeof(path) == 1) {
      if (objectp(scope)) {
	return scope->name;
      }
      if (type == "namespace") {
        return name + path[0];
      }
      return name + "." + path[0];
    } else if (!objectp(scope)) {
      return 0;
    }

    return scope->lookup(path[1..], 1);
  }

  //! Lookup the inherit with the name @[inh].
  //!
  //! Performs a breadth-first search for the inherit.
  NScope lookup_inherit(string inh)
  {
    if ((inh == "predef") || ((int)inh)) return 0;
    ADT.Queue(<NScope>) inherited_scopes = ADT.Queue(<NScope>)();
    inherited_scopes->put(this);
    while(sizeof(inherited_scopes)) {
      NScope scope = inherited_scopes->get();
      if (!scope->inherits) continue;
      NScope found = scope->inherits[inh];
      if (objectp(found)) return found;
      if (found) return UNDEFINED;	// Not resolved yet.
      foreach(sort(indices(scope->inherits)), string inh) {
        if (has_prefix(inh, "\0")) continue;	// Skip implicit inherits.
        string|NScope subscope = scope->inherits[inh];
        if (objectp(subscope)) {
          inherited_scopes->put(subscope);
        }
      }
    }

    return UNDEFINED;
  }

  NScope lookup_scope(array(string) path, LookupFlags|void lookup_flags,
                      multiset(NScope) seen = (<>))
  {
    if (alias_target && sizeof(path) && !symbols[path[0]])
      return alias_target->lookup_scope(path, lookup_flags, seen);

    if( !sizeof(path) ) {
      return this;
    }

    if (seen[this]) {
      return UNDEFINED;
    }

    seen[this] = 1;

    if ((path[0] == "this_program") && (<"module", "class">)[type]) {
      return this;
    }

    int(1bit)|NScope scope =
      symbols[path[0]] || symbols["/precompiled/"+path[0]];

    if (!scope && has_prefix(path[0], "`") && !has_prefix(path[0], "``")) {
      // Potential getter/setter.
      string sym = path[0][1..];
      if (has_suffix(path[0], "=")) {
        sym = sym[..<1];
      }
      scope = symbols[sym];
    }

    if (!scope) {
      // Not immediately available in this scope.

      if (has_suffix(path[0], "::")) {
        switch(path[0]) {
        case "::":
          path = path[1..];
          lookup_flags |= LOOKUP_NO_IMPORTS;
          break;
        default:
          string inh = path[0][..<2];
          if (inherits) {
            scope = lookup_inherit(inh);
            if (objectp(scope)) {
              return scope->lookup_scope(path[1..], lookup_flags);
            }
          }
          if (has_suffix(name || "", inh) && (splitRef(name)[-1] == inh)) {
            return lookup_scope(path[1..], lookup_flags);
          }
          return 0;	// Either not resolved yet or not found.
        }
      }

      if (imported_symbols && (scope = imported_symbols[path[0]])) {
        return scope->lookup_scope(path[1..], LOOKUP_NO_IMPORTS | lookup_flags,
                                   seen);
      }

      if (inherits) {
        foreach(sort(indices(inherits)), string inh) {
          string|NScope scope = inherits[inh];
          if (stringp(scope)) {
            continue;	// Skip for now.
          }
          if (objectp(scope)) {
            NScope res =
              scope->lookup_scope(path, LOOKUP_NO_IMPORTS | lookup_flags,
                                  seen);
            if (res) {
              return res;
            }
          }
        }
      }
      if (imports && !(lookup_flags & LOOKUP_NO_IMPORTS)) {
        // NB: The cast to array de-couples the loop from
        //     the altering of the imports multiset.
        foreach((array)imports, string|NScope scope) {
          if (stringp(scope)) {
            continue;	// Skip for now.
          }
          if (objectp(scope)) {
            NScope res =
              scope->lookup_scope(path, LOOKUP_NO_IMPORTS | lookup_flags,
                                  seen);
            if (res) {
              return res;
            }
          }
        }
      }
      return UNDEFINED;
    } else if (sizeof(path) == 1) {
      if (objectp(scope)) {
        return scope;
      }
      return UNDEFINED;
    } else if (!objectp(scope)) {
      return UNDEFINED;
    }
    return scope->lookup_scope(path[1..], LOOKUP_NO_IMPORTS | lookup_flags,
                               seen);
  }

  NScope resolve(NScope root, array(string) path)
  {
    if (!sizeof(path)) return this;

    // Try direct.
    NScope subscope = lookup_scope(path);
    if (subscope) return subscope;

    // Try lexical parent.
    if (!name) return UNDEFINED;	// No lexical parent.
    if ((is_global || (type == "module")) && (path[0] == "")) {
      // Local directory indexing.
      path = path[1..];

      if (type == "module") {
        // Special case to handle local directory indexing from module.pmod.
        subscope = lookup_scope(path);
        if (subscope) return subscope;
      }
    }

    NScope lexical_parent = root->lookup_scope(splitRef(name)[..<1]);
    return lexical_parent->resolve(root, path);
  }

  variant NScope resolve(NScope root, string sym)
  {
    return resolve(root, splitRef(sym));
  }

  array(string|int)|zero low_resolve_inherit(string inh, array(string) path,
                                             int|void depth)
  {
    if (!inherits || !sizeof(inherits)) return 0;
    if (inherits[inh]) {
      if (stringp(inherits[inh])) {
        string sym = inherits[inh];
        m_delete(inherits, inh);	// Avoid infinite loop.
        if (!(inherits[inh] = lookup(splitRef(sym)))) {
          inherits[inh] = sym;
          werror("Failed to lookup inherited symbol %O.\n", sym);
          return 0;
        }
      }
      string|zero found = inherits[inh]->lookup(path);
      if (found) return ({ depth, found });
    }
    array(string|int)|zero res;
    mapping(string: string|NScope) inhs = inherits;
    inherits = UNDEFINED;	// Avoid infinite loop.
    foreach(sort(indices(inhs)), string i) {
      string|NScope s = inhs[i];
      if (stringp(s)) continue;
      if (!s->low_resolve_inherit) {
        werror("Unexpected inherited scope: %O\n", s);
        continue;
      }
      array(string|int) sub =
        s->low_resolve_inherit(inh, path, depth + 1);
      if (sub && (!res || (res[0] > sub[0]))) {
        res = sub;
      }
    }
    inherits = inhs;
    return res;
  }

  string|zero resolve_inherit(string inh, array(string) path)
  {
    array(string|int)|zero res = low_resolve_inherit(inh, path);
    return res && [string]res[1];
  }
}

class NScopeStack
{
  NScope scopes;
  NScope top;
  array(NScope) stack = ({});
  mapping(string:mapping(string:int(1..))) failures = ([]);
  string logfile;
  .Flags flags;

  protected void warn(sprintf_format fmt, sprintf_args ... args)
  {
    if (flags & .FLAG_VERB_MASK) {
      werror(fmt, @args);
    }
  }

  protected void create(NScope scopes, string|void logfile, .Flags|void flags)
  {
    this::scopes = scopes;
    this::logfile = logfile;
    if (undefinedp(flags)) flags = .FLAG_NORMAL;
    this::flags = flags;
  }

  protected void _destruct()
  {
    logfile = logfile || "resolution.log";
    rm(logfile);
    if (sizeof(failures)) {
      warn("Resolution failed for %d symbols. Logging to %s\n",
	   sizeof(failures), logfile);
      Stdio.File f = Stdio.File(logfile, "cwt");
      f->write("Reference target: Reference source:references\n\n");
      mapping(string:array(string)) rev = ([]);
      foreach(sort(indices(failures)), string ref) {
	mapping(string:int) where = failures[ref];
	array(array(string|int)) srcs = (array)where;
	sort(map(srcs, predef::`[], 0), srcs);
	f->write("  %O: %{%O:%d, %}\n", ref, srcs);
	foreach(indices(where), string source)
	  if(rev[source])
	    rev[source] += ({ ref });
	  else
	    rev[source] = ({ ref });
      }
      f->write("\n\nReference source: Reference targets.\n\n");
      foreach(sort(indices(rev)), string source) {
	array(string) targets = rev[source];
	f->write("%O:%{ %O%}\n", source, sort(targets));
      }
      f->close();
    }
  }

  protected string _sprintf(int c)
  {
    return sprintf("NScopeStack(num_scopes: %d, top: %O)",
		   sizeof(stack), top);
  }

  void addImplicitInherits()
  {
    scopes->addImplicitInherits();
  }

  void reset()
  {
    top = scopes;
    stack = ({});
  }

  void enter(string symbol)
  {
    int(1..1)|NScope scope = top->symbols[symbol];
    if (!scope) {
      if (!(scope = top->symbols["/precompiled/" + symbol])) {
	error("No such symbol: %O in scope %O %O\n", symbol, top, stack);
      }
    }
    if (!objectp(scope)) {
      error("Symbol %s is not a scope.\n"
	    "Stack: %O\n", top->path + symbol, stack);
    }
    stack += ({ top });
    top = scope;
  }

  void leave()
  {
    if (!top) {
      error("leave() called too many times()\n");
    }
    if (sizeof(stack)) {
      top = stack[-1];
      stack = stack[..<1];
    } else {
      top = 0;
    }
  }

  NScope|int(0..1) lookup(string ref)
  {
    array(string) path = splitRef(ref);
    int(1..1)|NScope val = scopes;
    foreach(path, string sym) {
      if (objectp(val)) {
	val = val->symbols[sym] || val->symbols["/precompiled/" + sym];
      } else {
	return 0;
      }
    }
    return val;
  }

  string|zero resolve(array(string) ref)
  {
    if (!sizeof(ref)) {
      return top->name;
    }
    int pos = sizeof(stack);
    NScope current = top;
    if (has_suffix(ref[0], "::")) {
      // Inherit or namespace.
      switch(ref[0]) {
      case "this_program::":
      case "this::":
	while (pos) {
	  if ((<"class", "module", "namespace">)[current->type]) {
	    return current->lookup(ref[1..]);
	  }
	  pos--;
	  current = stack[pos];
	}
	return 0;
      case "::":
	if ((sizeof(ref) > 1) && (ref[1] == "this_program")) {
	  // Handle ::this_program.
	  NScope this_p;
	  while (pos--) {
	    if ((current->type == "class") || (current->type == "module")) {
	      this_p = current;
	      current = stack[pos];
	      break;
	    }
	    current = stack[pos];
	  }
	  if (this_p) {
	    ref[1] = splitRef(this_p->name)[-1];
	  } else {
	    current = top;
	    pos = sizeof(stack);
	  }
	}
	while(pos) {
	  if (current->inherits) {
            foreach(sort(indices(current->inherits)), string inh) {
              string|NScope scope = current->inherits[inh];
	      if (stringp(scope)) scope = lookup(scope);
	      if (objectp(scope)) {
		string res = scope->lookup(ref[1..]);
		if (res) return res;
	      }
	    }
	  }
	  pos--;
	  current = stack[pos];
	}
	break;
      default:
	// Strip the trailing "::".
	string inh = ref[0][..sizeof(ref[0])-3];
        if (inh == "global") {
          pos = sizeof(stack);
          current = top;
          while(pos) {
            /* Check whether the scope at pos is a global:: scope. */
            if (current->is_global) {
              string res = current->lookup(ref[1..]);
              if (res) return res;
            }
            /* Go to the next lexical scope. */
            pos--;
            current = stack[pos];
          }
        } else {
          while(pos) {
            string|NScope scope;
            /* 1: Direct inherits. */
            if (current->inherits && (scope = current->inherits[inh])) {
              if (stringp(scope)) scope = lookup(scope);
              if (objectp(scope)) {
                string res = scope->lookup(ref[1..]);
                if (res) return res;
              }
            }
            /* 2: Name of current class. */
            if ((<"namespace", "module", "class">)[current->type] &&
                ((current->node_name == inh) ||
                 (current->node_name == inh + "::"))) {
              string res = current->lookup(ref[1..]);
              if (res) return res;
            }
            /* 3: Recurse surrounding parent classes. */
            pos--;
            current = stack[pos];
          }
          pos = sizeof(stack);
          current = top;
          string res;
          while(pos) {
            /* 4: Indirect inherits in the current class. */
            if (current->inherits) {
              res = current->resolve_inherit(inh, ref[1..]);
              if (res) return res;
            }
            /* 5: Recurse surrounding parent classes. */
            pos--;
            current = stack[pos];
          }
        }
	ref = ({ inh + "::" }) + ref[1..];
	break;
      }
      return scopes->lookup(ref, 1);
    }
    if (!sizeof(ref[0])) {
      // .module
#if 0
      // FIXME: The following does not handle the module.pmod case.
      if (pos) {
	current = stack[--pos];
      } else {
	current = top;
      }
#endif /* 0 */
      ref = ref[1..];
    }
    if (sizeof(ref) <= 1) {
      // Handle some special symbols.
      switch(sizeof(ref) && ref[0]) {
      case 0:
      case "this":
      case "this_program":
	int tmp = pos;
	while(tmp--) {
	  if ((<"class", "module">)[stack[tmp]->type]) {
	    return stack[tmp]->name;
	  }
	}
	break;
      }
    }
    while(pos--) {
      // Look in imports too.
      string res = current->lookup(ref);
      if (res) return res;
      current = stack[pos];
    }
    // Fall back to looking in predef::.
    return scopes->lookup(({ "predef::" }) + ref);
  }
}

void doResolveNode(NScopeStack scopestack, SimpleNode tree)
{
  int pop = 0;
  switch(tree->get_any_name()) {
  case "autodoc":
    scopestack->reset();
    pop = 1;
    break;
  case "namespace":
    scopestack->enter(tree->get_attributes()->name + "::");
    pop = 1;
    break;
  case "class":
  case "module":
    scopestack->enter(tree->get_attributes()->name);
    pop = 1;
    break;
  case "docgroup":
    if (tree->get_attributes()["homogen-type"] == "method") {
      string n = tree->get_attributes()["homogen-name"];
      if (n) {
	scopestack->enter(n);
	pop = 1;
      } else {
	array(SimpleNode) methods = tree->get_children();
	methods = filter(methods, methods->get_attributes());
	methods = filter(methods, methods->get_attributes()->name);
	if (sizeof(methods)) {
	  // Enter the first named method.
	  scopestack->enter(methods[0]->get_attributes()->name);
	  pop = 1;
	} else {
	  werror("No named methods in docgroup\n");
	}
      }
    }
    break;
  case "inherit":
    foreach(tree->get_children(), SimpleNode child) {
      mapping(string:string) m;
      if ((child->get_any_name() == "classname") &&
	  (!(m = child->get_attributes())->resolved)) {
	string ref = child->value_of_node();
	NScope ns;
	if (ns = (scopestack->top->inherits[ref])) {
          if (stringp(ns)) continue;
	  string resolution = scopestack->resolve(splitRef(ns->name));
	  if (resolution) {
	    m->resolved = resolution;
	  }
	}
      }
    }
    break;
  case "modifiers":
  case "enum":
  case "doc":
    break;
  case "ref":
  case "classname":
  case "object":
    mapping(string:string) m = tree->get_attributes();
    if (!m->resolved) {
      string ref = m->to || tree->value_of_node();
      string resolution = scopestack->resolve(splitRef(ref));
      if (resolution) {
	m->resolved = resolution;
      } else {
	if (!scopestack->failures[ref]) {
	  scopestack->failures[ref] = ([]);
	}
	scopestack->failures[ref][scopestack->top->name]++;
      }
    }
    return;	// No need to recurse...
  }
  foreach(tree->get_children(), SimpleNode child) {
    doResolveNode(scopestack, child);
  }
  if (pop) {
    scopestack->leave();
  }
}

void resolveInherits(NScope root)
{
  int loop_limit = 10;
  int(1bit) init_namespaces = 1;
  int(0..2) state = 1;

  do {
    ADT.Queue(<NScope>) todo = pending_inherits;
    pending_inherits = ADT.Queue(<NScope>)();

    while (sizeof(todo)) {
      NScope scope = todo->get();
      int(1bit) scope_is_pending;

      if (sizeof(scope->imported_symbols || ([]))) {
        foreach(scope->imported_symbols; string s; string|NScope scope_or_sym) {
          if (objectp(scope_or_sym)) continue;
          string sym = scope_or_sym;
          if (init_namespaces && !has_suffix(sym, "::")) {
            scope_is_pending = 1;
            continue;
          }
          scope->imported_symbols[s] = 0;	// Temporary removal.
          if (has_prefix(sym, "\0")) sym = sym[1..];
          NScope val = scope->resolve(root, sym);
          if (objectp(val)) {
            scope->imported_symbols[s] = val;
            state = 0;
            if (has_prefix(scope_or_sym, "\0")) {
              // Recursion marker.
              // Copy any new symbol imports from val to us.
              foreach(val->imported_symbols || ([]);
                      string i; string|NScope ns) {
                if (!scope->imported_symbols[i]) {
                  scope->imported_symbols[i] = ns;
                  if (!objectp(ns)) {
                    scope_is_pending = 1;
                  }
                }
              }
            }
            continue;
          }
          scope->imported_symbols[s] = scope_or_sym;	// Restore.
          scope_is_pending = 1;
        }
      }

      if (sizeof(scope->imports || (<>))) {
        foreach((array)scope->imports, string|NScope sym) {
          if (objectp(sym)) continue;
          if (init_namespaces && !has_suffix(sym, "::")) {
            scope_is_pending = 1;
            continue;
          }
          scope->imports[sym] = 0;	// Temporary removal.
          NScope val = scope->resolve(root, sym);
          if (objectp(val)) {
            scope->imports[val] = 1;
            state = 0;
#if 0
            werror("%O: Resolved import %O to %O\n",
                   scope->name, sym, val->name);
#endif
            continue;
          }
          scope->imports[sym] = 1;	// Restore.
          scope_is_pending = 1;
        }
      }

      if (sizeof(scope->inherits || ([]))) {
        foreach(scope->inherits; string inh; string|NScope sym) {
          if (objectp(sym)) continue;
          if (init_namespaces && !has_suffix(sym, "::")) {
            scope_is_pending = 1;
            continue;
          }
          m_delete(scope->inherits, inh);	// Temporary removal.
          NScope val = scope->resolve(root, sym);
          if (objectp(val)) {
            scope->inherits[inh] = val;
            state = 0;
#if 0
            werror("%O: Resolved inherit %O:%O to %O\n",
                   scope->name, sym, inh, val->name);
#endif
            continue;
          }
          // NB: Do not restore failed implicit inherits in the
          //     last pass as they may very well not exist.
          if ((state < 2) && (loop_limit || !has_prefix(inh, "\0"))) {
            scope->inherits[inh] = sym;	// Restore.
            scope_is_pending = 1;
          }
        }
      }

      if (scope_is_pending) {
        pending_inherits->put(scope);
      }
    }

    if (init_namespaces) {
      init_namespaces = 0;
      state = 0;
    } else if (state) {
      // Failed to update any of the remaining pending inherits.
      if (state == 2) break;
    }
    state++;
  } while (sizeof(pending_inherits) && loop_limit--);

  if (sizeof(pending_inherits)) {
    werror("Failed to resolve all inherits for scopes after %d passes:\n",
           11 - loop_limit);
    foreach(Array.uniq(values(pending_inherits)), NScope scope) {
      foreach(scope->inherits || ([]); string inh; string|NScope sym) {
        if (stringp(sym)) {
          werror("%O: inherit %O:%O\n", scope->name, sym, inh);
        }
      }
      foreach(scope->imported_symbols || ([]); string s; string|NScope sym) {
        if (stringp(sym)) {
          werror("%O: import symbol %O:%O\n", scope->name, sym, s);
        }
      }
      foreach((array)(scope->imports || (<>)), string|NScope sym) {
        if (stringp(sym)) {
          werror("%O: import %O\n", scope->name, sym);
        }
      }
    }
  } else {
    werror("Resolved all inherits after %d passes.\n", 10 - loop_limit);
  }
}

//! Resolve explicit documentation aliases without changing the XML hierarchy.
//! Targets are fully qualified within the alias's namespace, or use an
//! explicit namespace prefix. Missing targets and cycles are errors.
protected mapping(string:string) resolveAliases(NScope root)
{
  array(NScope) scopes = ({});
  multiset(NScope) collected = (<>);
  void collect(NScope scope) {
    if (collected[scope]) return;
    collected[scope] = 1;
    scopes += ({ scope });
    foreach(scope->symbols;; int(1..1)|NScope child) {
      if (objectp(child)) collect(child);
    }
  };
  collect(root);

  multiset(NScope) resolving = (<>);
  NScope follow(NScope scope) {
    if (!scope->alias) return scope;
    if (scope->canonical) return scope->canonical;
    if (resolving[scope])
      error("Cyclic @alias involving %s.\n", scope->name);
    resolving[scope] = 1;

    array(string) path = splitRef(scope->alias);
    string namespace = splitRef(scope->name)[0];
    if (!sizeof(path))
      error("Empty @alias target for %s.\n", scope->name);
    if (path[0] == "top::") {
      path[0] = namespace;
    } else if (!has_suffix(path[0], "::")) {
      path = ({ namespace }) + path;
    }

    NScope target = root;
    foreach(path, string part) {
      int(1..1)|NScope child = target->symbols[part] ||
        target->symbols["/precompiled/" + part];
      while (!child && target->alias) {
        follow(target);
        target = target->alias_target;
        child = target->symbols[part] ||
          target->symbols["/precompiled/" + part];
      }
      if (!objectp(child))
        error("Unknown @alias target %O for %s.\n", scope->alias, scope->name);
      target = child;
    }
    NScope canonical = follow(target);
    if (has_prefix(canonical->name, scope->name + "."))
      error("Cyclic @alias target inside %s.\n", scope->name);
    scope->canonical = canonical;
    scope->alias_target = target;
    resolving[scope] = 0;
    return scope->canonical;
  };

  mapping(string:string) aliases = ([]);
  foreach(scopes, NScope scope)
    if (scope->alias) aliases[scope->name] = follow(scope)->name;
  return aliases;
}

// Keep the written link text, but canonicalize resolved link destinations.
protected void canonicalizeAliasRefs(SimpleNode tree,
                                     mapping(string:string) aliases)
{
  if (!sizeof(aliases)) return;
  array(string) names = indices(aliases);
  sort(map(names, sizeof), names);
  names = reverse(names);
  tree->walk_preorder(lambda(SimpleNode node) {
    mapping(string:string) attrs = node->get_attributes();
    if (!attrs || !attrs->resolved) return;
    foreach(names, string name) {
      if (attrs->resolved == name || has_prefix(attrs->resolved, name + ".")) {
        attrs->resolved = aliases[name] + attrs->resolved[sizeof(name)..];
        break;
      }
    }
  });
}

//! Resolve all remaining unresolved references in
//! the documentation tree @[tree].
//!
//! @param logfile
//!   Path to file where to log any unresolved references.
//!   Defaults to @expr{"resolution.log"@}.
void resolveRefs(SimpleNode tree, string|void logfile, .Flags|void flags)
{
  if ((flags & .FLAG_VERB_MASK) >= .FLAG_VERBOSE)
    werror("Building the scope structure...\n");
  NScopeStack scopestack = NScopeStack(NScope(tree), logfile, flags);
  if ((flags & .FLAG_VERB_MASK) >= .FLAG_VERBOSE)
    werror("Adding implicit inherits for compatibility modules...\n");
  scopestack->addImplicitInherits();
  if ((flags & .FLAG_VERB_MASK) >= .FLAG_VERBOSE)
    werror("Adding aliases for various version scopes...\n");
  NScope prev = scopestack->scopes->symbols["predef::"];
  foreach(reverse(pike_release_versions), string rel) {
    NScope found = scopestack->scopes->symbols[rel + "::"];
    if (found) {
      prev = found;
    } else {
      if ((flags & .FLAG_VERB_MASK) >= .FLAG_VERBOSE)
        werror("Aliasing %s:: to %s.\n", rel, prev->name);
      scopestack->scopes->symbols[rel + "::"] = prev;
    }
  }
  // Map intermediate version namespaces to existing.
  foreach(pike_devel_to_release_version; string dev; string rel) {
    NScope found = scopestack->scopes->symbols[dev + "::"];
    if (found) continue;
    found = scopestack->scopes->symbols[rel + "::"];
    if (found) {
      if ((flags & .FLAG_VERB_MASK) >= .FLAG_VERBOSE)
        werror("Aliasing %s:: to %s.\n", dev, found->name);
      scopestack->scopes->symbols[dev + "::"] = found;
    }
  }
  if ((flags & .FLAG_VERB_MASK) >= .FLAG_VERBOSE)
    werror("Resolving inherits...\n");
  mapping(string:string) aliases = resolveAliases(scopestack->scopes);
  resolveInherits(scopestack->scopes);
  scopestack->reset();
  if ((flags & .FLAG_VERB_MASK) >= .FLAG_VERBOSE)
    werror("Resolving references...\n");
  doResolveNode(scopestack, tree);
  canonicalizeAliasRefs(tree, aliases);
  destruct(scopestack);
  if ((flags & .FLAG_VERB_MASK) >= .FLAG_VERBOSE)
    werror("Done.\n");
}

//! Filter nodes from @[tree] that are undocumented and
//! do not have the attribute @tt{keep@} set.
//!
//! This is mainly used to filter undocumented classes that
//! have been automatically added by the @[PikeExtractor].
void cleanUndocumented(SimpleNode tree, .Flags|void flags)
{
  int(0..1) check_node(SimpleNode n) {
    array(SimpleNode) children = n->get_children();
    int num = sizeof(children);
    children = filter(children, map(children, check_node));
    if (sizeof(children) != num) {
#if 0
      werror("Removing empty children from %s %O: %O\n",
             n->get_tag_name(), n->get_attributes()->name,
             (array(string))(n->get_children() - children));
#endif
      n->replace_children(children);
      check_node(n);
    }

    string name = n->get_tag_name();
    if(name!="class" && name!="module") return 1;
    if (n->get_attributes()->keep || n->get_attributes()->alias) return 1;

    array ch = n->get_elements()->get_tag_name();
    ch -= ({ "modifiers" });
    ch -= ({ "source-position" });
    if(sizeof(ch)) return 1;
    if ((flags & .FLAG_VERB_MASK) >= .FLAG_VERBOSE) {
      werror("Removed empty %s: %O\n", name, n->get_attributes()->name);
      if ((flags & .FLAG_VERB_MASK) >= .FLAG_DEBUG) {
        werror("%O\n", (string)n);
      }
    }
    return 0;
  };

  check_node(tree);
}

//! Perform the last steps on a completed documentation tree.
//!
//! @param root
//!   Root @tt{<autodoc>@} node of the completed documentation tree.
//!
//! Calls @[handleAppears()], @[cleanUndocumented()] and @[resolveRefs()]
//! in turn.
//!
//! @seealso
//!   @[handleAppears()], @[cleanUndocumented()], @[resolveRefs()]
void postProcess(SimpleNode root, string|void logfile, .Flags|void flags) {
  //  werror("handleAppears\n%s%O\n", ctime(time()), Debug.pp_memory_usage());
  handleAppears(root, flags);
  //  werror("cleanUndocumented\n%s%O\n", ctime(time()), Debug.pp_memory_usage());
  cleanUndocumented(root, flags);
  //  werror("resolveRefs\n%s%O\n", ctime(time()), Debug.pp_memory_usage());
  resolveRefs(root, logfile, flags);
  //  werror("done postProcess\n%s%O\n", ctime(time()), Debug.pp_memory_usage());
}
