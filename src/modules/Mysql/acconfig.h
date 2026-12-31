/*
|| This file is part of Pike. For copyright information see COPYRIGHT.
|| Pike is distributed under GPL, LGPL and MPL. See the file COPYING
|| for more information.
*/

/*
 * Config-file for the Pike mySQL-module.
 *
 * Henrik Grubbström 1997-01-30
 */

#ifndef PIKE_MYSQL_CONFIG_H
#define PIKE_MYSQL_CONFIG_H

@TOP@
@BOTTOM@

/* Define if you have mySQL */
#undef HAVE_MYSQL

/* Define if your mysql.h defines MYSQL_OPT_SSL_MODE */
#undef HAVE_MYSQL_OPT_SSL_MODE

/* Define if mysql.h defines SSL_MODE_REQUIRED */
#undef HAVE_SSL_MODE_REQUIRED

/* Define if mysql.h defines SSL_MODE_VERIFY_CA */
#undef HAVE_SSL_MODE_VERIFY_CA

/* Define if mysql.h defines MYSQL_OPT_SSL_VERIFY_SERVER_CERT */
#undef HAVE_MYSQL_OPT_SSL_VERIFY_SERVER_CERT

/* Return type of mysql_fetch_lengths(). Usually unsigned long. */
#undef FETCH_LENGTHS_TYPE

/* Define if your mysql.h defines MYSQL_OPT_RECONNECT */
#undef HAVE_MYSQL_OPT_RECONNECT

/* Define if your mysql.h defines MYSQL_OPT_CONNECT_TIMEOUT */
#undef HAVE_MYSQL_OPT_CONNECT_TIMEOUT

/* Define if your mysql.h defines MYSQL_OPT_COMPRESS */
#undef HAVE_MYSQL_OPT_COMPRESS

/* Define if your mysql.h defines MYSQL_OPT_NAMED_PIPE */
#undef HAVE_MYSQL_OPT_NAMED_PIPE

/* Define if your mysql.h defines MYSQL_INIT_COMMAND */
#undef HAVE_MYSQL_INIT_COMMAND

/* Define if your mysql.h defines MYSQL_READ_DEFAULT_FILE */
#undef HAVE_MYSQL_READ_DEFAULT_FILE

/* Define if your mysql.h defines MYSQL_READ_DEFAULT_GROUP */
#undef HAVE_MYSQL_READ_DEFAULT_GROUP

/* Define if your mysql.h defines MYSQL_SET_CHARSET_DIR */
#undef HAVE_MYSQL_SET_CHARSET_DIR

/* Define if your mysql.h defines MYSQL_SET_CHARSET_NAME */
#undef HAVE_MYSQL_SET_CHARSET_NAME

/* Define if your mysql.h defines MYSQL_OPT_LOCAL_INFILE */
#undef HAVE_MYSQL_OPT_LOCAL_INFILE

/* Define if your mysql.h defines SHUTDOWN_DEFAULT */
#undef HAVE_SHUTDOWN_DEFAULT

/* Define if your mysql.h defines MARIADB_CLIENT_VERSION */
#undef HAVE_MARIADB_CLIENT_VERSION

/* Define if MYSQL_FIELD has a charsetnr member */
#undef HAVE_MYSQL_FIELD_CHARSETNR

/* Define if MYSQL has a net.vio member */
#undef HAVE_MYSQL_FIELD_NET_VIO

/* Define to 1 if you have the <mysql/mysqld_ername.h> header file. */
#undef HAVE_MYSQL_MYSQLD_ERNAME_H

#endif /* PIKE_MYSQL_CONFIG_H */
