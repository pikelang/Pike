// Debug output of the IMAP parser and requests. It includes the data
// the client sent, so it is only written if IMAP_DEBUG is defined.
#ifdef IMAP_DEBUG
#define IMAP_DWRITE(X...)	werror(X)
#else
#define IMAP_DWRITE(X...)
#endif
