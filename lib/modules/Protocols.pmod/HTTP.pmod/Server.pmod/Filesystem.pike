#pike __REAL_VERSION__

// example server implementation user the Port server backend

inherit Protocols.HTTP.Server.Port;

Filesystem.Base fs;

string serverid=version()+": Filesystem HTTP Server";

protected void create(Filesystem.Base _fs,
		      void|int portno,
		      void|string interface)
{
   fs=_fs;
   ::create(got_request,portno,interface);
}

// Paths that aren't absolute, or that have a ".." segment, could reach
// files outside the root of the filesystem object.
protected int(0..1) valid_path(string path)
{
   return has_prefix(path,"/") && !has_value(path,"\0") &&
      !has_value(replace(path,"\\","/")/"/","..");
}

void got_request(Protocols.HTTP.Server.Request rid)
{
   object(Filesystem.Stat)|zero st=
      valid_path(rid->not_query) ? fs->stat(rid->not_query) : 0;
   if (st && st->isreg)
   {
      Stdio.File f=fs->open(rid->not_query,"r");
      if (f)
      {
	 rid->response_and_finish(
	    (["file":f,
	      "server":serverid]));
	 return;
      }
   }

   rid->response_and_finish(
      (["error":404,
	"type":"text/html",
	"data":"<h1>404 File not found</h1>",
	"server":serverid]));
}
