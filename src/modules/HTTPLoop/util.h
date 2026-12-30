/*
|| This file is part of Pike. For copyright information see COPYRIGHT.
|| Pike is distributed under GPL, LGPL and MPL. See the file COPYING
|| for more information.
*/

time_t aap_get_time(void);
ptrdiff_t aap_swrite(int to, char *buf, size_t towrite);

struct args;
int aap_scan_headers(struct args *req, ptrdiff_t *host_start);
int aap_keep_alive(struct args *req);
int aap_check_head(struct args *req);
