#pike __REAL_VERSION__
//#pragma strict_types

constant doc = #"Usage: httpserver [flags] [port]
Starts a simple HTTP server on port 8080 unless another port is specified. The
server will present the contents of the current directory and it's children to
the world without any authentication.

      --version             print version information and exit
      --help                display this help and exit
";

constant version = sprintf(#"Pike httpserver %d.%d.%d
",(int)__REAL_VERSION__,__REAL_MINOR__,__REAL_BUILD__);

constant description = "Minimal HTTP-server.";

string cwd;

int main(int argc, array(string) argv)
{
    int my_port = 8080;
    if(argc>1)
        switch (argv[-1])
        {
         case "--version":
             exit(0, version);
         case "--help":
             exit(0, doc);
         default:
             my_port=(int)argv[-1];
        }
    cwd = getcwd();
    Protocols.HTTP.Server.Port(handle_request, my_port);
    write("%s is now accessible on port %d through http, "
          "without password.\n", getcwd(), my_port);
    return -1;
}

string dirlist( string dir, string rel_dir )
{
    string res = 
	"<html><head>\n"
        "<style>a { text-decoration: none;  }\n"
        ".odd { background-color:#efefef; }\n"
	".even { background-color:#fefefe; }\n"
        "</style>\n"
	"</head><body>\n"
	"<h1>"+Parser.encode_html_entities(rel_dir)+"</h1>"
        "<table cellspacing='0' cellpadding='2'>\n"
        "<tr><th align='left'>Filename</th>"
	"<th align='right'>Type</th>"
	"<th align='right'>Size</th></tr>\n";

    foreach( sort( get_dir( dir ) ); int i; string fn )
    {
        Stdio.Stat s = file_stat( combine_path(dir, fn) );
        if( !s ) 
            continue;

        string t = s->isdir?"":Protocols.HTTP.Server.filename_to_type(fn);
        if( t == "application/octet-stream" )
            t = "<span style='color:darkgrey'>unknown</span>";

        res += 
            sprintf("<tr class='%s'><td><a href='%s%s'>%s%[2]s</a></td>"
		    "<td align='right'>%s</td>"
		    "<td align='right'>%s</td></tr>\n", 
                    (i&1?"odd":"even"),
                    Protocols.HTTP.uri_encode(fn), s->isdir?"/":"", 
		    Parser.encode_html_entities(fn), t,
                    s->isdir?"":String.int2size(s->size));
    }
    return res+"</table></body></html>\n";
}

string file_not_found(string fname)
{
  return
    "<html><body><h1>File not found</h1>\n"
    "<tt>" + Parser.encode_html_entities(fname) + "</tt><br />\n"
    "</body></html>\n";
}

void handle_request(Protocols.HTTP.Server.Request request)
{
    string file = Protocols.HTTP.uri_decode(request->not_query);
    string rel_file = combine_path_unix("/", file)[1..];
    file = combine_path(cwd, rel_file);
    // On NT, combine_path() also takes "\", drive letters and
    // "\\server" as path syntax, which could lead out of cwd.
    string root = combine_path(cwd, ".");
    if (!has_suffix(root, "/"))
      root += "/";
    Stdio.Stat s;
    if (has_prefix(file + "/", root))
      s = file_stat( file );
    if( !s )
	request->response_and_finish( (["data":
					file_not_found(request->not_query),
					"type":"text/html",
					"error":404]) );
    else if( s->isdir )
        request->response_and_finish( ([ "data":dirlist(file, rel_file),
					 "type":"text/html" ]) );
    else
        request->response_and_finish( ([ "file":Stdio.File(file),
					 "type":Protocols.HTTP.Server.
					 filename_to_type(file) ]) );
}
