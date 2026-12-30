#pike __REAL_VERSION__

// LDAP client protocol implementation for Pike.
//
// Honza Petrous, hop@unibase.cz
//
// ----------------------------------------------------------------------
//
// History:
//
//	v1.9  1999-02-19 created separate file
//			 - improved checking of readed bytes in 'readmsg'
//	v1.9.1.1
//	      1999-03-21 - changed FILE to File (unbuffered)
//			 - some inactive code
//
//	v1.10 1999-03-28 - rewritten methods 'readmsg' & 'writemsg'
//			   to new method 'xchgmsg'
//			 - added core for async operation
//

import Protocols.LDAP;

#include "ldap_globals.h"

  // private variables
  int next_id = 1;				// message id counter
  int ldap_version = LDAP_DEFAULT_VERSION;	// actually used protocol vers.
  string ldap_rem_errstr = ldap_error_strings[LDAP_SUCCESS]; // last remote error description
  int ldap_errno = LDAP_SUCCESS;		// last error code

  /*private*/ string readbuf="";		// read buffer
  private int ok;				// read buffer status
  /*private*/ string writebuf="";		// write buffer
//  private written;				// count of written chars
  private function con_ok;			// async callback functions
  object conthread;				// thread connection
  array extra_args;				// not used, yet
//  /*private*/ int errno;
  int connected = 0;

  //! @decl Stdio.Stream|SSL.File ldapfd
  //!
  //!   Helper fd.

#if constant(SSL.Cipher)
  Stdio.Stream|SSL.File ldapfd;		        // helper fd
#else
  Stdio.Stream ldapfd;			        // helper fd
#endif

protected int last_io_time; // Timestamp when I/O on the fd was made last.

// The message ID of the operation that do_op() sent last.
protected int current_msgid;

  int seterr(int errno, void|string errstr) {
  // Sets ldap_err* variables and returns errno

    ldap_rem_errstr = errstr;
    ldap_errno = errno;
    return errno;
  }

  //!
  //! Returns the error number from the last transaction. If the error
  //! is @[LDAP_SERVER_DOWN] then there was a socket error, and the
  //! I/O error number can be retrieved using
  //! @expr{@[ldapfd]->errno()@}.
  //!
  //! @seealso
  //!  @[error_string], @[server_error_string]
  int error_number() { return ldap_errno; }

  //!
  //! Returns the description of the error from the last transaction.
  //! This is the error string from the server, or a standard error
  //! message corresponding to the error number if the server didn't
  //! provide any description.
  //!
  //! If @[error_number] returns @[LDAP_SERVER_DOWN] then this is the
  //! @[strerror] message corresponding to the I/O error for the
  //! connection.
  //!
  //! @seealso
  //!  @[server_error_string], @[error_number]
  string error_string() { return ldap_rem_errstr || ldap_error_strings[ldap_errno]; }

//! Returns the error string from the server, or zero if the server
//! didn't provide any.
//!
//! @seealso
//!  @[error_string], @[error_number]
string|zero server_error_string() {return ldap_rem_errstr;}

  array error() { return ({error_number(), error_string()}); }


//! Returns when I/O was made last. Useful to find out whether it's
//! safe to continue using a connection that has been idle for some
//! time.
int get_last_io_time() {return last_io_time;}

  protected void read_answer() {
  // ----------------------
  // Reads LDAP PDU (with defined msgid) from the server

    int msglen = 0, ix, ofs;
    string s, shlp;

    if(sizeof(readbuf) < 2)
      readbuf = ldapfd->read(2); 	// 1. byte = 0x0C, 2. byte = msglen
    if (intp(readbuf) || (sizeof(readbuf) < 2)) {
      seterr (LDAP_SERVER_DOWN,
	      !readbuf ? strerror (ldapfd->errno()) : "Connection closed");
      ERROR ("LDAP read error: %s\n", ldap_rem_errstr);
      //return -ldap_errno;
      return;
    }
    if (readbuf[0] != '0') {
      seterr (LDAP_PROTOCOL_ERROR);
      DWRITE_HI("protocol.read_answer: ERROR: retv=<%O>\n", readbuf);
      THROW(({"LDAP: Protocol mismatch.\n",backtrace()}));
      //return -ldap_errno;
      return;
    }
    DWRITE("protocol.read_answer: sizeof = %d\n", sizeof(readbuf));

    msglen = readbuf[1];
    ofs = 2;
    if (msglen & 0x80) { // > 0x7f
      if (msglen == 0x80) { // RFC not allows unexplicitly defined length
	seterr (LDAP_PROTOCOL_ERROR);
	THROW(({"LDAP: Protocol mismatch.\n",backtrace()}));
	//return -ldap_errno;
	return;
      }
      ofs = (msglen & 0x7f) + 2;
      ix = ofs - sizeof(readbuf);
      if(ix > 0)
	s = ldapfd->read(ix);
      if (!s || (sizeof(s) < ix)) {
	seterr (LDAP_SERVER_DOWN,
		!s ? strerror (ldapfd->errno()) : "Connection closed");
	ERROR ("LDAP read error: %s\n", ldap_rem_errstr);
	//return -ldap_errno;
	return;
      }
      readbuf += s;
      msglen = 0; // !!! RESTRICTION: 2^32 !!!
      shlp = reverse(readbuf[2..ofs]);
      for (ix=0; ix<sizeof(shlp); ix++) {
        msglen += shlp[ix]*(1<<(ix*8));
      }
    }
    ix = (ofs + msglen) - sizeof(readbuf);
    if(ix > 0)
      s = ldapfd->read(ix);
    if (!s || (sizeof(s) < ix)) {
      seterr (LDAP_CONNECT_ERROR,
	      !s ? strerror (ldapfd->errno()) : "Connection closed");
      ERROR ("LDAP read error: %s\n", ldap_rem_errstr);
      //return -ldap_errno;
      return;
    }
    readbuf += s;
    //DWRITE("protocol.read_answer: %O\n", .ldap_privates.ldap_der_decode(readbuf));
    DWRITE("protocol.read_answer: ok=1.\n");
    ok = 1;

    last_io_time = time();

    if(con_ok)
      con_ok(this, @extra_args);
  }

  // Checks whether the LDAPMessage in pdu answers the operation that
  // do_op() sent last. Returns 1 if it does, and 0 if it should be
  // skipped: a late answer to an earlier operation, or an unsolicited
  // notification other than a Notice of Disconnection. After a Notice
  // of Disconnection the error is set from it, the connection is closed
  // and -1 is returned.
  protected int check_msgid(string pdu) {
    int msgid = -1, pos = 2;
    if (sizeof(pdu) > 2 && (pdu[1] & 0x80))
      pos += pdu[1] & 0x7f;
    if (sizeof(pdu) > pos + 2 && pdu[pos] == 2) {
      int len = pdu[pos + 1];
      pos += 2;
      if (len & 0x80) {
        // BER allows the long form for any length.
        int n = len & 0x7f;
        len = -1;
        if (n >= 1 && n <= 4 && sizeof(pdu) >= pos + n)
          sscanf(pdu[pos..pos + n - 1], "%" + n + "c", len);
        pos += n;
      }
      if (len >= 1 && len <= 4 && sizeof(pdu) >= pos + len)
        sscanf(pdu[pos..pos + len - 1], "%" + len + "c", msgid);
    }
    if (msgid < 0) {
      seterr (LDAP_PROTOCOL_ERROR);
      THROW(({"LDAP: Protocol mismatch.\n",backtrace()}));
    }
    if (msgid == current_msgid)
      return 1;
    if (msgid) {
      DWRITE("protocol.check_msgid: skipping answer to message %d.\n", msgid);
      return 0;
    }
    object msg = .ldap_privates.ldap_der_decode(pdu);
    object op = sizeof(msg->elements) > 1 && msg->elements[1];
    if (op && op->get_tag() == 24 && op->constructed &&
        sizeof(op->elements) > 3 &&
        op->elements[-1]->get_tag() == 10 &&
        op->elements[-1]->get_der_content() == "1.3.6.1.4.1.1466.20036") {
      // Notice of Disconnection (RFC 4511 4.4.1).
      string diag = op->elements[2]->value;
      seterr ((int)op->elements[0]->value || LDAP_SERVER_DOWN,
              sizeof(diag) ? diag : "Notice of Disconnection");
      catch { ldapfd->close(); };
      return -1;
    }
    DWRITE("protocol.check_msgid: skipping unsolicited notification.\n");
    return 0;
  }

  protected int is_whole_pdu() {
  // ----------------------
  // Check if LDAP PDU is complete in 'readbuf'

    int msglen, ix, ofs;
    string shlp;

    if (sizeof(readbuf) < 3)
      return 0;  // PDU have min. 3 bytes

    if (readbuf[0] != '0')
      return 1;  // PDU has bad header -> forced execution

    msglen = readbuf[1];
    if (msglen & 0x80) { // > 0x7f
      if (msglen == 0x80)
	return 1; // forced execution
      ofs = (msglen & 0x7f) + 2;
      ix = ofs - sizeof(readbuf);
      if(ix > 0)
	return 0;  // incomplete PDU
      msglen = 0;
      shlp = reverse(readbuf[2..ofs]);
      for (ix=0; ix<sizeof(shlp); ix++) {
        msglen += shlp[ix]*(1<<(ix*8));
      }
    }
    ix = (ofs + msglen) - sizeof(readbuf);
    if(ix > 0)
      return 0;  // incomplete PDU

    return 1;
  }

  protected void create(object fd) {
  // -------------------
    ldapfd = fd;
    last_io_time = time();
  }


  string|int do_op(object msgop, object|void controls) {
  // ---------------------------
  // Make LDAP PDU envelope for 'msgop', send it and read answer ...

    object msgval;
    object msgid;
    int rv = 0, msgnum;

    //THREAD_LOCK
    msgnum = next_id++;
    //THREAD_UNLOCK
    msgid = Standards.ASN1.Types.Integer(msgnum);
    if (controls) {
      msgval = Standards.ASN1.Types.Sequence(({msgid, msgop, controls}));
    } else {
      msgval = Standards.ASN1.Types.Sequence(({msgid, msgop}));
    }

    if (objectp(msgval)) {
      DWRITE("protocol.do_op: msg = [%d]\n",sizeof(msgval->get_der()));
    } else
      DWRITE("protocol.do_op: msg is null!\n");

    // call_out
    writebuf = msgval->get_der();
    rv = ldapfd->write(writebuf); // !!!!! - jak rozlisit async a sync ????
    // call_out
    if (rv < 2) {
      seterr (LDAP_SERVER_DOWN, strerror (ldapfd->errno()));
      ERROR ("LDAP write error: %s\n", ldap_rem_errstr);
      return -ldap_errno;
    }
    DWRITE("protocol.do_op: write OK [%d bytes].\n",rv);
    msgval = 0; msgid = 0;
    writebuf= "";
    current_msgid = msgnum;

    last_io_time = time();

    while (1) {
      readbuf = "";
      read_answer();
      switch (check_msgid(readbuf)) {
        case 1:
          return readbuf;
        case -1:
          return -ldap_errno;
      }
    }

  }

/* ------------ legacy support -----------------*/

  string|int readmsg(int|void msgid) {
  // Reads the next LDAP PDU that answers the operation do_op() sent
  // last. msgid isn't used.
    while (1) {
      string|int pdu = low_readmsg();
      if (intp(pdu))
        return pdu;
      switch (check_msgid(pdu)) {
        case 1:
          return pdu;
        case -1:
          return -ldap_errno;
      }
    }
  }

  protected string|int low_readmsg() {

    int msglen = 0, ix;
    string|int retv;
    string s, shlp;

    retv = ldapfd->read(2); 	// 1. byte = 0x0C, 2. byte = msglen
    if (!retv || (sizeof(retv) != 2) || (retv[0] != '0')) {
      seterr (LDAP_SERVER_DOWN,
	      !retv ? strerror (ldapfd->errno()) : "Connection closed");
      ERROR ("LDAP read error: %s\n", ldap_rem_errstr);
      return -ldap_errno;
    }
    DWRITE("protocol.readmsg: sizeof = %d\n", sizeof(retv));

    msglen = retv[1];
    if (msglen & 0x80) { // > 0x7f
      if (msglen == 0x80) { // RFC does not allow implicitly defined length
	seterr (LDAP_PROTOCOL_ERROR);
	THROW(({"LDAP: Protocol mismatch.\n",backtrace()}));
	return -ldap_errno;
      }
      s = ldapfd->read(msglen & 0x7f);
      if (!s) {
	seterr (LDAP_SERVER_DOWN, strerror (ldapfd->errno()));
	ERROR ("LDAP read error: %s\n", ldap_rem_errstr);
	return -ldap_errno;
      }
      retv += s;
      msglen = 0; // !!! RESTRICTION: 2^32 !!!
      shlp = reverse(s);
      for (ix=0; ix<sizeof(shlp); ix++) {
        msglen += shlp[ix]*(1<<(ix*8));
      }
    }
    DWRITE("protocol.readmsg: reading %d bytes.\n", msglen);
    s = ldapfd->read(msglen);
    if (!s | (sizeof(s) < msglen)) {
      seterr (LDAP_SERVER_DOWN,
	      !s ? strerror (ldapfd->errno()) : "Connection closed");
      ERROR ("LDAP read error: %s\n", ldap_rem_errstr);
      return -ldap_errno;
    }
    retv += s;
    last_io_time = time();
    DWRITE("protocol.readmsg: %O\n", .ldap_privates.ldap_der_decode(retv));
    return retv;
  }

  int writemsg(object msgop) {
  // Make LDAP PDU envelope for 'msgop' and send it

    object msgval;
    object msgid;
    int rv = 0, msgnum;

    //THREAD_LOCK
    msgnum = next_id++;
    //THREAD_UNLOCK
    msgid = Standards.ASN1.Types.Integer(msgnum);
    msgval = Standards.ASN1.Types.Sequence(({msgid, msgop}));

    if (objectp(msgval)) {
      DWRITE("protocol.writemsg: msg = [%d]\n",sizeof(msgval->get_der()));
    } else
      DWRITE("protocol.writemsg: msg is null!\n");

    // call_out
    rv = ldapfd->write(msgval->get_der());
    // call_out
    if (rv < 2) {
      seterr (LDAP_SERVER_DOWN, strerror (ldapfd->errno()));
      ERROR ("LDAP write error: %s\n", ldap_rem_errstr);
      return -ldap_errno;
    }
    DWRITE("protocol.writemsg: write OK [%d bytes].\n",rv);
    msgval = 0; msgid = 0;
    last_io_time = time();
    return msgnum;
  }
