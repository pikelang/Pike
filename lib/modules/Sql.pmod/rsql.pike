// Remote SQL server interface

#pike __REAL_VERSION__

#define RSQL_PORT 3994
#define RSQL_VERSION 1

#if constant(thread_create)
#define LOCK object key=mutex->lock()
#define UNLOCK destruct(key)
protected private object(Thread.Mutex) mutex = Thread.Mutex();
#else
#define LOCK
#define UNLOCK
#endif

#define ERROR(X ...) predef::error(X)

inherit __builtin.Sql.Connection;

protected object(Stdio.File) sock;
protected int seqno = 0;

// Results that the server hasn't been told to free yet.
protected mapping(string:int(1..1)) expired_queries = ([]);

// Sequence numbers of the requests to free results that the replies
// haven't been read for.
protected array(int) unread_replies = ({});

protected private string host, user, pw;
protected private int port;
protected private mapping options;

protected private string db;

protected void low_reconnect()
{
  object losock = Stdio.File();
  if(sock)
    destruct(sock);
  if (host == "") {
#ifdef ENABLE_SPAWN_RSQLD
    Process.spawn_pike(({ "-x", "rsqld", "--stdin" }), ([
			 "stdin":losock->pipe(),
		       ]));
#else /* !ENABLE_SPAWN_RSQLD */
    ERROR("Automatic spawning of rsqld not enabled.\n");
#endif /* ENABLE_SPAWN_RSQLD */
  } else {
    if(!losock->connect(host, port||RSQL_PORT))
      ERROR("Can't connect to "+host+(port? ":"+port:"")+": "+
            strerror(losock->errno())+".\n");
  }
  if(8!=losock->write("RSQL%4c", RSQL_VERSION) ||
     losock->read(4) != "SQL!") {
    destruct(losock);
    ERROR("Initial handshake error on "+host+(port? ":"+port:"")+"\n");
  }
  sock = losock;
  expired_queries = ([]);
  unread_replies = ({});
  // FIXME: Propagate options?
  if(!do_request('L', ({user,pw}), 1)) {
    sock = 0;
    if(losock)
      destruct(losock);
    ERROR("Login refused on "+host+(port? ":"+port:"")+"\n");
  }
}

protected void low_connect(string the_host, int the_port, string the_user,
			   string the_pw, mapping the_options)
{
  host = the_host;
  port = the_port;
  user = the_user;
  pw = the_pw;
  options = the_options;
  low_reconnect();
}

// Send a request. The mutex must be held, except during login.
protected void send_request(int cmd, string arg)
{
  sock->write("?<%c>%4c%4c%s", cmd, ++seqno, sizeof(arg), arg);
}

// Read the reply to request number seq. Returns the status character
// followed by the data, or zero if the connection is lost or out of
// sync.
protected string|zero read_reply(int cmd, int seq)
{
  string res = sock->read(12);
  int len;
  if (!res || sizeof(res) != 12 || res[1..7] != sprintf("<%c>%4c", cmd, seq) ||
      !(<'.', '!'>)[res[0]])
    return 0;
  sscanf(res[8..], "%4c", len);
  string data = len ? sock->read(len) : "";
  return data && sizeof(data) == len && res[..0] + data;
}

// Tell the server to free the results in expired_queries, without
// waiting for the replies. The mutex must be held.
protected void send_expired()
{
  foreach(indices(expired_queries), string qid) {
    m_delete(expired_queries, qid);
    if (sock) {
      send_request('Z', encode_value(qid));
      unread_replies += ({ seqno });
    }
  }
}

// Called when a result object is destructed. That can happen at any
// time, also in the middle of a request, so this can't wait for the
// mutex. If it is taken the next request frees the result.
protected void release_query(string qid)
{
  expired_queries[qid] = 1;
#if constant(thread_create)
  // With 2, trylock() fails instead of throwing an error if the lock is
  // held by this thread.
  if (object key = mutex->trylock(2)) {
    send_expired();
    destruct(key);
  }
#endif
}

protected mixed do_request(int cmd, mixed|void arg, int|void noreconnect)
{
  string data = arg ? encode_value(arg) : "";
  LOCK;
  noreconnect = noreconnect || !options || !options->reconnect;
  if(!sock)
    if(noreconnect) {
      UNLOCK;
      ERROR("No connection\n");
    } else {
      UNLOCK;
      low_reconnect();
      select_db(db);
      LOCK;
      noreconnect = 1;
    }
  send_expired();
  send_request(cmd, data);
  int seq = seqno;
  string|zero res = "";
  while (res && sizeof(unread_replies)) {
    res = read_reply('Z', unread_replies[0]);
    unread_replies = unread_replies[1..];
  }
  res = res && read_reply(cmd, seq);
  if (!res) {
    destruct(sock);
    UNLOCK;
    if(noreconnect)
      ERROR("RSQL connection closed\n");
    return do_request(cmd, arg);
  }
  UNLOCK;
  mixed val = sizeof(res) > 1 && decode_value(res[1..]);
  if (res[0] == '!') ERROR(val);
  return val;
}

protected mixed do_proxy(string cmd, array(mixed) args)
{
  return do_request('P', ({ cmd, args }));
}

void select_db(string the_db)
{
  do_request('D', the_db);
  db = the_db;
}

int|string error()
{
  return do_request('E');
}

void create_db(string db)
{
  do_request('C', db);
}

void drop_db(string db)
{
  do_request('X', db);
}

string server_info()
{
  return do_request('I');
}

string host_info()
{
  return do_request('i');
}

void shutdown()
{
  do_request('s');
}

int ping()
{
  catch {
    return do_request('p', UNDEFINED, 1);
  };
  catch {
    if (do_request('p') >= 0) return 1;
  };
  return -1;
}

void reload()
{
  do_request('r');
}

array(string) list_dbs(string|void wild)
{
  return do_request('l', wild);
}

array(string) list_tables(string|void wild)
{
  return do_request('t', wild);
}

array(mapping(string:mixed)) list_fields(string ... args)
{
  return do_request('f', args);
}

string quote(string s)
{
  return do_request('q', s);
}

protected class RemoteResult(protected function(int,mixed:mixed) do_request,
                             protected mixed qid,
                             protected int(0..1)|void untyped)
{
  inherit __builtin.Sql.Result;

  protected void _destruct()
  {
    // Zero if the connection object has been destructed.
    if (do_request) release_query(qid);
  }

  int|array(string|int) fetch_row()
  {
    int|array(string|int) row = do_request('R', qid);
    // UNDEFINED is an ordinary zero after the transfer.
    if (row && untyped)
      foreach(row; int i; string|int val)
        if (val == 0) row[i] = UNDEFINED;
    return row;
  }

  array(mapping(string:mixed)) fetch_fields()
  {
    return do_request('F', qid);
  }

  int num_rows()
  {
    return do_request('N', qid);
  }

  int num_fields()
  {
    return do_request('n', qid);
  }

  int eof()
  {
    return do_request('e', qid);
  }

  void seek(int skip)
  {
    do_request('S', ({qid,skip}));
  }
}

variant RemoteResult big_query(object|string q)
{
  mixed qid = do_request('Q', q);
  return qid && RemoteResult(do_request, qid, 1);
}

variant RemoteResult big_typed_query(object|string q)
{
  mixed qid = do_request('Q', ({ "big_typed_query", q }));
  return qid && RemoteResult(do_request, qid);
}

variant RemoteResult streaming_query(object|string q)
{
  mixed qid = do_request('Q', ({ "streaming_query", q }));
  return qid && RemoteResult(do_request, qid, 1);
}

variant RemoteResult streaming_typed_query(object|string q)
{
  mixed qid = do_request('Q', ({ "streaming_typed_query", q }));
  return qid && RemoteResult(do_request, qid);
}

array(mapping(string:mixed)) query(mixed ... args)
{
  return do_request('@', args);
}

int insert_id()
{
  return do_request('#');
}

string get_charset()
{
  return do_request('h');
}

void set_charset(string charset)
{
  do_request('H', charset);
}

protected function|mixed `->(string cmd)
{
  return ::`->(cmd) ||
    lambda(mixed ... args) {
      return do_proxy(cmd, args);
    };
}

protected void create(string|void host, string|void db, string|void user,
		      string|void _pw, mapping|void options)
{
  string|zero pw = _pw;
  _pw = "CENSORED";

  // Reconstruct the original URL (minus rsql://)

  if(!host) {
    destruct(this);
    return;
  }
  if(db)
    host = host+"/"+db;
  if(pw)
    user = (user||"")+":"+pw;
  if(user)
    host = user+"@"+host;

  array(string) arr = host/"/";
  if(sizeof(arr)<2) {
    destruct(this);
    return;
  }

  db = arr[1..]*"/";
  host = arr[0];
  user = pw = 0;

  arr = host/"@";
  if(sizeof(arr)>1) {
    user = arr[..<1]*"@";
    host = arr[-1];
    arr = user/":";
    if(sizeof(arr)>1) {
      pw = arr[1..]*":";
      user = arr[0];
    }
  }
  int port = 0;
  sscanf(host, "%s:%d", host, port);
  low_connect(host, port, user, pw, options);
  select_db(db);
}
