#pike __REAL_VERSION__
#require constant(_Gz)

//!
inherit _Gz;

//! Read and check a gzip header.
//!
//! @param f
//!   File to read the header from. May be left out if the entire header
//!   is in @[buf].
//!
//! @param buf
//!   Data that has already been read from @[f].
//!
//! @returns
//!   Returns the data in @[buf] that follows the header, which is the
//!   empty string if there is none, and any data after the header that
//!   was read from @[f] with the name or comment field of the header.
//!   The rest of the content is left unread in @[f]. Returns
//!   @expr{0@} (zero) if the header is incomplete or uses reserved
//!   flags.
//!
//! @throws
//!   Throws an error if the data doesn't start with the magic bytes of
//!   a gzip header.
string(8bit)|zero
 check_header(Stdio.Stream|void f, Stdio.Buffer|string(8bit)|void buf) {
  int flags, len;

  buf = Stdio.Buffer(buf);

  int buf_read(int n) {
    n -= sizeof(buf);
    return n <= 0 || f && n == buf->input_from(f, n);
  };

  // Skips a zero terminated field. f is read in growing pieces until
  // the zero is in buf, so that a long field takes linear time.
  int skip_zstring() {
    for (int chunk = 4096; !buf->read_cstring(); chunk *= 2)
      if (!f || buf->input_from(f, chunk) <= 0)
        return 0;
    return 1;
  };

  if (!buf_read(4))
    return 0;

  array res = buf->sscanf("\x1f\x8b\x08%1c");
  if (!res)
    error("Missing gzip magic header %O\n", ((string)buf)[..2]);

  flags = res[0];
  if (flags & 0xe0 || !buf_read(6))
    return 0;
  buf->consume(6);

  if (flags & 4) {
    if (!buf_read(2))
      return 0;
    [len] = buf->sscanf("%-2c");
    if (!buf_read(len))
      return 0;
    buf->consume(len);
  }

  if (flags & 8 && !skip_zstring())
    return 0;

  if (flags & 16 && !skip_zstring())
    return 0;

  if (flags & 2) {
    if (!buf_read(2))
      return 0;
    buf->consume(2);
  }

  return buf->read();
}

//! Write a gzip header to a file or buffer.
//!
//! @param f
//!   File or buffer to write a gzip header to.
//!
//! @returns
//!   Returns @expr{1@} on success and @expr{0@} (zero)
//!   on failure.
int make_header(Stdio.Stream|Stdio.Buffer f) {
  constant fmt = "\x1f\x8b\x08\0\0\0\0\0\0\3";
  if (f->add) {
    f->add(fmt);
    return 1;
  }
  return f->write(fmt) == sizeof(fmt);
}
