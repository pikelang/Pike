/*
|| This file is part of Pike. For copyright information see COPYRIGHT.
|| Pike is distributed under GPL, LGPL and MPL. See the file COPYING
|| for more information.
*/

/* The FUSE operations supported by the Fuse module.
 *
 * Included multiple times by fuse.cmod, with these macros defined:
 *
 *   FUSE_OP(field)
 *     The struct fuse_operations member field, implemented by the
 *     C function pf_field, which calls the Pike method field().
 *
 *   FUSE_OP_AS(field, name)
 *     As FUSE_OP, but calls the Pike method name() instead.
 *
 * NB: No include guard on purpose.
 */

FUSE_OP(getattr)
FUSE_OP(readlink)
FUSE_OP(opendir)
FUSE_OP(readdir)
FUSE_OP(fsyncdir)
FUSE_OP(releasedir)
FUSE_OP(mknod)
FUSE_OP(mkdir)
FUSE_OP(unlink)
FUSE_OP(rmdir)
FUSE_OP(symlink)
FUSE_OP(rename)
FUSE_OP(link)
FUSE_OP(chmod)
FUSE_OP(chown)
FUSE_OP(truncate)
FUSE_OP(utimens)
FUSE_OP(lock)
FUSE_OP(open)
FUSE_OP(read)
FUSE_OP(write)
FUSE_OP(statfs)
FUSE_OP(flush)
FUSE_OP(release)
FUSE_OP(fsync)
FUSE_OP(setxattr)
FUSE_OP(getxattr)
FUSE_OP(listxattr)
FUSE_OP(removexattr)
FUSE_OP(access)
/* NB: create() is the Pike constructor. */
FUSE_OP_AS(create, creat)
