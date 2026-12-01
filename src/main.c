/*
|| This file is part of Pike. For copyright information see COPYRIGHT.
|| Pike is distributed under GPL, LGPL and MPL. See the file COPYING
|| for more information.
*/

#include "global.h"
#include "fdlib.h"
#include "backend.h"
#include "object.h"
#include "lex.h"
#include "pike_types.h"
#include "pike_threads.h"
#include "builtin_functions.h"
#include "array.h"
#include "stralloc.h"
#include "interpret.h"
#include "pike_error.h"
#include "pike_macros.h"
#include "callback.h"
#include "signal_handler.h"
#include "dynamic_load.h"
#include "gc.h"
#include "multiset.h"
#include "mapping.h"
#include "cpp.h"
#include "main.h"
#include "operators.h"
#include "rbtree.h"
#include "constants.h"
#include "version.h"
#include "program.h"
#include "pike_rusage.h"
#include "module_support.h"
#include "opcodes.h"
#include "buffer.h"

#include "pike_embed.h"

#ifdef LIBPIKE
#if defined(HAVE_DLOPEN) && defined(HAVE_DLFCN_H)
#include <dlfcn.h>
#undef LIBPIKE
#endif
#endif

#include "las.h"

#ifdef HAVE_UNISTD_H
#include <unistd.h>
#endif

#include <errno.h>
#include <locale.h>

#include "time_stuff.h"

#ifdef HAVE_SYS_RESOURCE_H
#include <sys/resource.h>
#endif

/* Define this to trace the execution of main(). */
/* #define TRACE_MAIN */

#ifdef PIKE_EXTRA_DEBUG
#define TRACE_MAIN
#endif /* PIKE_EXTRA_DEBUG */

#ifdef TRACE_MAIN
#define TRACE(...)	fprintf(stderr, __VA_ARGS__)
#else /* !TRACE_MAIN */
#define TRACE(...)
#endif /* TRACE_MAIN */

/*
 * Code searching for master & libpike.
 */

#define MASTER_COOKIE1 "(#*&)@(*&$"
#define MASTER_COOKIE2 "Master Cookie:"

#define MASTER_COOKIE MASTER_COOKIE1 MASTER_COOKIE2

/* The installer patches this slot in the executable. Allow up to three
 * UTF-8 bytes per Windows path code unit, plus the terminator.
 */
#ifdef __NT__
#define MASTER_PATH_SLOT_SIZE (3 * 32767 + 1)
#else
#ifndef MAXPATHLEN
#define MAXPATHLEN 32768
#endif
#define MASTER_PATH_SLOT_SIZE MAXPATHLEN
#endif

static const char _master_location[
    CONSTANT_STRLEN(MASTER_COOKIE) + MASTER_PATH_SLOT_SIZE] = MASTER_COOKIE;
static const char *master_file_location = _master_location + CONSTANT_STRLEN(MASTER_COOKIE);

/* These allocations precede initialization of the debug allocator. */
#ifdef DEBUG_MALLOC
#define startup_malloc (malloc)
#define startup_free (free)
#else
#define startup_malloc malloc
#define startup_free free
#endif

#ifdef USE_JEMALLOC_EXTENT_FIT_WORKAROUND
#ifdef HAVE___JE_MALLCTL
#define STARTUP_MALLCTL __je_mallctl
#else
#define STARTUP_MALLCTL mallctl
#endif
extern int STARTUP_MALLCTL(const char *, void *, size_t *, void *, size_t);
extern char **environ;

/* jemalloc 5.1.0 may leave freed extents unused until decay purges them,
 * exhausting the address-space limit. Its extent-fit option is read at
 * allocator startup, before main() on dynamically linked NetBSD builds.
 */
static void tune_jemalloc(char **argv)
{
  static const char conf_name[] = "MALLOC_CONF=";
  static const char option[] = "lg_extent_max_active_fit:";
  static const char setting[] = "lg_extent_max_active_fit:30";
  struct rlimit limit;
  const char *version;
  const char *options = NULL;
  const char *entry;
  size_t size, fit, count, conf_index = 0, options_length = 0;
  char **new_env;
  char *new_conf;
  int fd;

#ifdef HAVE_ISSETUGID
  if (issetugid()) return;
#endif
  if (getrlimit(RLIMIT_AS, &limit) || limit.rlim_cur == RLIM_INFINITY)
    return;

  size = sizeof(version);
  if (STARTUP_MALLCTL("version", &version, &size, NULL, 0) ||
      strncmp(version, "5.1.0", 5) || (version[5] && version[5] != '-'))
    return;

  size = sizeof(fit);
  if (STARTUP_MALLCTL("opt.lg_extent_max_active_fit", &fit, &size, NULL, 0) ||
      fit != 6)
    return;

  for (count = 0; environ[count]; count++) {
    if (!options && !strncmp(environ[count], conf_name,
                              CONSTANT_STRLEN(conf_name))) {
      options = environ[count] + CONSTANT_STRLEN(conf_name);
      conf_index = count;
    }
  }
  if (options) {
    /* Honor explicit settings, including the default value. The same
     * check prevents another exec if the new allocator ignores our option.
     */
    entry = options;
    while (entry) {
      if (!strncmp(entry, option, CONSTANT_STRLEN(option))) return;
      entry = strchr(entry, ',');
      if (entry) entry++;
    }
    options_length = strlen(options);
  } else {
    conf_index = count;
  }

  /* This procfs entry identifies the running executable even if its
   * original pathname now names a different file.
   */
  fd = open("/proc/curproc/file", O_RDONLY | O_CLOEXEC);
  if (fd < 0) return;

  /* Keep the current environment intact if exec fails. */
  new_env = startup_malloc((count + 2) * sizeof(*new_env));
  new_conf = startup_malloc(sizeof(conf_name) + options_length +
                            sizeof(setting));
  if (new_env && new_conf) {
    memcpy(new_env, environ, count * sizeof(*new_env));
    memcpy(new_conf, conf_name, CONSTANT_STRLEN(conf_name));
    size = CONSTANT_STRLEN(conf_name);
    if (options_length) {
      memcpy(new_conf + size, options, options_length);
      size += options_length;
      new_conf[size++] = ',';
    }
    memcpy(new_conf + size, setting, sizeof(setting));
    new_env[conf_index] = new_conf;
    new_env[options ? count : count + 1] = NULL;
    fexecve(fd, argv, new_env);
  }
  close(fd);
  if (new_conf) startup_free(new_conf);
  if (new_env) startup_free(new_env);
}
#endif /* USE_JEMALLOC_EXTENT_FIT_WORKAROUND */

static void set_master(const char *file)
{
  size_t length = strlen(file) + 1;
  char *new_location = startup_malloc(length);

  if (!new_location) {
    fprintf(stderr, "Out of memory setting master path.\n");
    exit(1);
  }
  memcpy(new_location, file, length);
  if (master_file_location != _master_location + CONSTANT_STRLEN(MASTER_COOKIE))
    startup_free((void *)master_file_location);
  master_file_location = new_location;
}

/* Replace the filename in path with name, keeping the directory prefix. */
static char *replace_filename(const char *path, const char *name)
{
  const char *base = path;
  const char *p;
  size_t prefix, len = strlen(name);
  char *result;

  for (p = path; *p; p++) {
    if (*p == '/'
#ifdef __NT__
        || *p == '\\'
#endif
       )
      base = p + 1;
  }
  prefix = base - path;
  if (len >= (size_t)-1 - prefix ||
      !(result = startup_malloc(prefix + len + 1))) {
    fprintf(stderr, "Out of memory constructing startup path.\n");
    exit(1);
  }
  memcpy(result, path, prefix);
  memcpy(result + prefix, name, len + 1);
  return result;
}

#ifdef __NT__
static char *startup_utf16_to_utf8(const WCHAR *path)
{
  size_t length = pike_utf16_to_utf8_buffer(path, NULL, 0);
  char *utf8;

  if (!length) return NULL;
  utf8 = startup_malloc(length);
  if (utf8) pike_utf16_to_utf8_buffer(path, (p_wchar0 *)utf8, length);
  return utf8;
}

static void get_master_key(HKEY cat)
{
  HKEY key;
  LONG error;
  DWORD size = 0, type;

  if (RegOpenKeyExA(cat,
                    "SOFTWARE\\Pike\\"
                    DEFINETOSTR(PIKE_MAJOR_VERSION) "."
                    DEFINETOSTR(PIKE_MINOR_VERSION) "."
                    DEFINETOSTR(PIKE_BUILD_VERSION),
                    0, KEY_READ, &key) != ERROR_SUCCESS)
    return;

  error = RegQueryValueExW(key, L"PIKE_MASTER", NULL, &type, NULL, &size);
  while (error == ERROR_SUCCESS && type == REG_SZ) {
    WCHAR *path;
    DWORD length = size;
    size_t bytes = size;

    if (bytes > (size_t)-1 - sizeof(WCHAR) ||
        !(path = startup_malloc(bytes + sizeof(WCHAR))))
      break;
    error = RegQueryValueExW(key, L"PIKE_MASTER", NULL, &type,
                             (LPBYTE)path, &length);
    if (error == ERROR_SUCCESS && type == REG_SZ) {
      if (!(length % sizeof(WCHAR))) {
        char *utf8;

        /* RegQueryValueExW does not guarantee a terminating NUL. */
        path[length / sizeof(WCHAR)] = 0;
        utf8 = startup_utf16_to_utf8(path);
        if (utf8) {
          set_master(utf8);
          startup_free(utf8);
        }
      }
    }
    startup_free(path);
    if (error != ERROR_MORE_DATA || length <= size) break;
    size = length;
    error = ERROR_SUCCESS;
  }
  RegCloseKey(key);
}

static char *get_executable_path(void)
{
  DWORD capacity = 256;

  for (;;) {
    WCHAR *buffer = startup_malloc(capacity * sizeof(WCHAR));
    DWORD length;

    if (!buffer) {
      SetLastError(ERROR_OUTOFMEMORY);
      return NULL;
    }
    length = GetModuleFileNameW(NULL, buffer, capacity);
    if (!length) {
      DWORD error = GetLastError();

      startup_free(buffer);
      SetLastError(error);
      return NULL;
    }
    if (length < capacity) {
      char *path = startup_utf16_to_utf8(buffer);

      startup_free(buffer);
      if (!path) SetLastError(ERROR_OUTOFMEMORY);
      return path;
    }
    startup_free(buffer);
    if (capacity > ((DWORD)-1 / sizeof(WCHAR)) / 2) {
      SetLastError(ERROR_FILENAME_EXCED_RANGE);
      return NULL;
    }
    capacity *= 2;
  }
}
#endif /* __NT__ */

static void set_default_master(const char *bin_name)
{
#define mp master_file_location
  if(getenv("PIKE_MASTER")) {
    set_master(getenv("PIKE_MASTER"));
  }

#ifdef __NT__
  if(!*mp) get_master_key(HKEY_CURRENT_USER);
  if(!*mp) get_master_key(HKEY_LOCAL_MACHINE);
#endif

  if (!*mp && strncmp(DEFAULT_MASTER, "NONE/", 5) != 0) {
#if defined(__NT__) || defined(__amigaos__)
    set_master(DEFAULT_MASTER);
#else
    char tmp[CONSTANT_STRLEN(DEFAULT_MASTER) + 10 + 10 + 10];

    snprintf(tmp, sizeof(tmp), DEFAULT_MASTER, PIKE_MAJOR_VERSION,
             PIKE_MINOR_VERSION, PIKE_BUILD_VERSION);
    set_master(tmp);
#endif
  }

#ifdef __NT__
  (void) bin_name;
  if (!(*mp == '/' || *mp == '\\' ||
        (isalpha((unsigned char)*mp) && mp[1] == ':'))) {
    char *exepath;

    if (!*mp) set_master("master.pike");
    exepath = get_executable_path();
    if (!exepath) {
      fprintf(stderr, "Failed to get path to exe file: %lu\n",
              (unsigned long)GetLastError());
    } else {
      char *path = replace_filename(exepath, mp);

      set_master(path);
      startup_free(path);
      startup_free(exepath);
    }
  }
#else
  if (!*mp) {
    char *path = replace_filename(bin_name, "master.pike");

    set_master(path);
    startup_free(path);
  }
#endif

  TRACE("Default master at \"%s\"...\n", mp);
#undef mp
}

#ifdef LIBPIKE
static char *libpike_file;
static void *libpike;

typedef void (*modfun)(void);
#ifdef NO_CAST_TO_FUN
/* Function pointers can't be casted to scalar pointers according to
 * ISO-C (probably to support true Harward achitecture machines).
 */
static modfun CAST_TO_FUN(void *ptr)
{
  union {
    void *ptr;
    modfun fun;
  } u;
  u.ptr = ptr;
  return u.fun;
}
#else /* !NO_CAST_TO_FUN */
#define CAST_TO_FUN(X)	((modfun)X)
#endif /* NO_CAST_TO_FUN */

static void (*init_pike_var)(const char **argv, const char *file);
static void (*init_pike_runtime_var)(void (*exit_cb)(int));
static void (*add_predefine_var)(char *s);
#endif /* LIBPIKE */

static void find_lib_dir(int argc, char **argv)
{
  int e;

  TRACE("find_lib_dir...\n");

  set_default_master(argv[0]);

  for(e=1; e<argc; e++)
  {
    TRACE("Parse argument %d:\"%s\"...\n", e, argv[e]);

    if(argv[e][0] != '-') break;

    switch(argv[e][1])
    {
    default:
      break;

    case 'm':
      if(argv[e][2])
      {
	set_master(argv[e]+2);
      }else{
	e++;
	if(e >= argc)
	{
	  fprintf(stderr,"Missing argument to -m\n");
	  exit(1);
	}
	set_master(argv[e]);
      }
      break;

    case 's':
      if((!argv[e][2]) ||
	 ((argv[e][2] == 's') && !argv[e][3])) {
	e++;
      }
      break;

    case 'D': case 'q':
      if(!argv[e][2]) e++;
      break;
    }
  }

#ifdef LIBPIKE
  libpike_file = replace_filename(master_file_location, "pike.so");
#endif /* LIBPIKE */
}

#ifdef __amigaos__
static const char version_tag[] __attribute__((used)) =
  "\0$VER: pike " DEFINETOSTR(PIKE_MAJOR_VERSION)
     "." DEFINETOSTR(PIKE_MINOR_VERSION)
     " (" DEFINETOSTR(PIKE_BUILD_DATE)
     ") build " DEFINETOSTR(PIKE_BUILD_VERSION) "\0";
#endif

int main(int argc, char **argv)
{
  JMP_BUF back;
  int e, num;
  char *p;
#ifdef USE_JEMALLOC_EXTENT_FIT_WORKAROUND
  tune_jemalloc(argv);
#endif
#ifdef PIKE_EXTRA_DEBUG
  if (sizeof(void *) == 8) {
    /* 64-bit Solaris 10 in Xenofarm fails with SIGPIPE.
     * Force a core dump.
     */
    signal(SIGPIPE, abort);
  }
#endif

#ifdef HAVE_MALLOPT
  TRACE("Init malloc...\n");

  /* The malloc implementation in recent glibc (eg Linux)
   * defaults to using one arena / thread. This means that
   * memory once allocated from one thread can't later be
   * allocated by another thread.
   *
   * cf [bug 6045] and http://sourceware.org/bugzilla/show_bug.cgi?id=11261
   *
   * We try to alleviate the problem by reducing the number
   * of arenas as much as possible.
   */

#ifdef M_ARENA_TEST
  /* NB: Some versions of glibc don't support setting M_ARENA_TEST to 0. */
  /* Note also that the test is inverted since mallopt returns 0 on success. */
  mallopt(M_ARENA_TEST, 0) && mallopt(M_ARENA_TEST, 1);
#endif
#ifdef M_ARENA_MAX
  mallopt(M_ARENA_MAX, 1);
#endif
#endif /* HAVE_MALLOPT */

  TRACE("Init master...\n");

  find_lib_dir(argc, argv);

#ifdef LIBPIKE
#ifdef HAVE_DLINIT
  if (!dlinit()) {
    fprintf(stderr, "dlinit failed.\n");
    exit(1);
  }
#endif /* HAVE_DLINIT */

  if (!(libpike = dlopen(libpike_file, RTLD_NOW))) {
    const char *err = dlerror();
    if (!err) err = "Unknown reason.";
    fprintf(stderr, "Failed to open %s: %s\n", libpike_file, err);
    exit(1);
  }

#define LOOKUP(symbol) do {						\
    if (!(PIKE_CONCAT(symbol, _var) =					\
	  CAST_TO_FUN(dlsym(libpike, TOSTR(symbol)))) &&		\
	!(PIKE_CONCAT(symbol, _var) =					\
	  CAST_TO_FUN(dlsym(libpike, "_" TOSTR(symbol))))) {		\
      fprintf(stderr, "Missing symbol in %s: " TOSTR(symbol) "\n",	\
	      libpike_file);						\
      dlclose(libpike);							\
      exit(1);								\
    }									\
  } while(0)

  LOOKUP(init_pike);
#define init_pike init_pike_var
  LOOKUP(init_pike_runtime);
#define init_pike_runtime init_pike_runtime_var
  LOOKUP(add_predefine);
#define add_predefine add_predefine_var

#endif /* LIBPIKE */

  TRACE("init_pike()\n");

  init_pike(argv, master_file_location);

  for(e=1; e<argc; e++)
  {
    TRACE("Parse argument %d:\"%s\"...\n", e, argv[e]);

    if(argv[e][0]=='-')
    {
      for(p=argv[e]+1; *p;)
      {
	switch(*p)
	{
	case 'D':
          if (p[1]) {
            add_predefine(p+1);
            p+=strlen(p);
          } else {
            p++;
            e++;
            if (e < argc) {
              add_predefine(argv[e]);
            } else {
              fprintf(stderr, "Missing argument to -D\n");
              exit(1);
            }
          }
	  break;

	case 'm':
	  if(p[1])
	  {
	    p+=strlen(p);
	  }else{
	    e++;
	    if(e >= argc)
	    {
	      fprintf(stderr,"Missing argument to -m\n");
	      exit(1);
	    }
	    p+=strlen(p);
	  }
	  break;

	case 's':
	  if(!p[1])
	  {
	    e++;
	    if(e >= argc)
	    {
	      fprintf(stderr,"Missing argument to -s\n");
	      exit(1);
	    }
	    p=argv[e];
	  }else{
	    p++;
            if(*p == 's') goto handle_S_opt;	/* Compat: -ss */
	  }
	  Pike_stack_size=strtol(p,&p,0);
	  p+=strlen(p);

	  if(Pike_stack_size < 256)
	  {
	    fprintf(stderr,"Stack size must at least be 256.\n");
	    exit(1);
	  }
	  break;

        case 'S':
        handle_S_opt:
          if(!p[1])
          {
            e++;
            if(e >= argc)
            {
              fprintf(stderr,"Missing argument to -S\n");
              exit(1);
            }
            p=argv[e];
          }else{
            p++;
          }
#ifdef _REENTRANT
          thread_stack_size=strtol(p,&p,0);
#endif
          p+=strlen(p);
          break;

	case 'q':
	  if(!p[1])
	  {
	    e++;
	    if(e >= argc)
	    {
	      fprintf(stderr,"Missing argument to -q\n");
	      exit(1);
	    }
	    p=argv[e];
	  }else{
	    p++;
	  }
	  set_pike_evaluator_limit(strtol(p, &p, 0));
	  p+=strlen(p);
	  break;

	case 'd':
	more_d_flags:
	  switch(p[1])
	  {
	    case '0': case '1': case '2': case '3': case '4':
	    case '5': case '6': case '7': case '8': case '9':
	      d_flag+=strtol(p+1,&p,10);
	      break;

	    case 'c':
	      p++;
#if (defined(YYDEBUG) && (YYDEBUG==1)) && defined(PIKE_DEBUG)
	      yydebug++;
#endif /* YYDEBUG && PIKE_DEBUG */
	      break;

	    case 's':
	      set_pike_debug_options(DEBUG_SIGNALS, DEBUG_SIGNALS);
	      p++;
	      goto more_d_flags;

	    case 't':
	      set_pike_debug_options(NO_TAILRECURSION, NO_TAILRECURSION);
	      p++;
	      goto more_d_flags;

	    case 'g':
	      set_pike_debug_options(GC_RESET_DMALLOC, GC_RESET_DMALLOC);
	      p++;
	      goto more_d_flags;

	    case 'p':
	      set_pike_debug_options(NO_PEEP_OPTIMIZING, NO_PEEP_OPTIMIZING);
	      p++;
	      goto more_d_flags;

	    case 'T':
	      set_pike_debug_options(ERRORCHECK_MUTEXES, ERRORCHECK_MUTEXES);
	      p++;
	      goto more_d_flags;

	    case 'L':
	      set_pike_debug_options (WINDOWS_ERROR_DIALOGS,
				      WINDOWS_ERROR_DIALOGS);
	      p++;
	      goto more_d_flags;

	    default:
	      d_flag += (p[0] == 'd');
	      p++;
	  }
	  break;

	case 'r':
	more_r_flags:
	  switch(p[1])
          {
	  case 't':
	    set_pike_runtime_options(RUNTIME_CHECK_TYPES, RUNTIME_CHECK_TYPES);
	    p++;
	    goto more_r_flags;

	  case 'T':
	    set_pike_runtime_options(RUNTIME_STRICT_TYPES,
				     RUNTIME_STRICT_TYPES);
	    p++;
	    goto more_r_flags;

         default:
            p++;
	    break;
	  }
	  break;

	case 'a':
	  if(p[1]>='0' && p[1]<='9')
	    a_flag+=strtol(p+1,&p,10);
	  else
	    a_flag++,p++;
	  break;

	case 't':
	  more_t_flags:
	  switch (p[1]) {
	    case '0': case '1': case '2': case '3': case '4':
	    case '5': case '6': case '7': case '8': case '9':
	      Pike_interpreter.trace_level+=strtol(p+1,&p,10);
	      break;

	    case 'g':
	      gc_trace++;
	      p++;
	      goto more_t_flags;

	    default:
	      if (p[0] == 't')
		Pike_interpreter.trace_level++;
	      p++;
	  }
	  default_t_flag = Pike_interpreter.trace_level;
	  break;

	case 'p':
	  if(p[1]=='s')
	  {
	    pike_enable_stack_profiling();
	    p+=strlen(p);
	  }else{
	    if(p[1]>='0' && p[1]<='9')
	      p_flag+=strtol(p+1,&p,10);
	    else
	      p_flag++,p++;
	  }
	  break;

	case 'l':
	  if(p[1]>='0' && p[1]<='9')
	    l_flag+=strtol(p+1,&p,10);
	  else
	    l_flag++,p++;
	  break;

	default:
	  p+=strlen(p);
	}
      }
    }else{
      break;
    }
  }

#ifndef PIKE_MUTEX_ERRORCHECK
  if (set_pike_debug_options(0,0) & ERRORCHECK_MUTEXES)
    fputs ("Warning: -dT (error checking mutexes) not supported on this system.\n",
	   stderr);
#endif
  if (d_flag)
    set_pike_debug_options(ERRORCHECK_MUTEXES, ERRORCHECK_MUTEXES);

#ifdef HAVE_SETERRORMODE
  if (!(debug_options & WINDOWS_ERROR_DIALOGS)) {
    /* This avoids popups when LoadLibrary fails to find a dll.
     *
     * Note that the popup is the _only_ way to see which dll (loaded
     * indirectly by dependencies from the one in the LoadLibrary
     * call) that Windows didn't find. :( Hence the -rl runtime option
     * to turn it on.
     *
     * Note: This setting is process global. */
    SetErrorMode (SEM_FAILCRITICALERRORS |
		  /* Maybe set this too? Don't know exactly when it
		   * has effect. /mast */
		  /*SEM_NOOPENFILEERRORBOX | */
		  SetErrorMode (0));
  }
#endif

  init_pike_runtime(exit);

  /* NOTE: Reuse master_location here to avoid duplicates of
   *       the MASTER_COOKIE string in the binary.
   */
  add_pike_string_constant("__master_cookie",
			   _master_location, CONSTANT_STRLEN(MASTER_COOKIE));

  if(SETJMP(back))
  {
    if(throw_severity == THROW_EXIT || throw_severity == THROW_THREAD_EXIT)
    {
      num=throw_value.u.integer;
    }else{
      if (TYPEOF(throw_value) == T_OBJECT &&
	  throw_value.u.object->prog == master_load_error_program &&
          !master_object) {
	/* Report this specific error in a nice way. Since there's no
	 * master it'd be reported with a raw error dump otherwise. */
	struct generic_error_struct *err;

        struct byte_buffer buf = BUFFER_INIT();
	struct svalue t;

	move_svalue (Pike_sp++, &throw_value);
	mark_free_svalue (&throw_value);
	err =
	  get_storage (Pike_sp[-1].u.object, generic_error_program);

	SET_SVAL(t, PIKE_T_STRING, 0, string, err->error_message);

	describe_svalue(&buf, &t,0,0);
	fputs(buffer_get_string(&buf), stderr);
        buffer_free(&buf);
      }
      else
	call_handle_error();
      num=10;
    }
  }else{
    struct object *m;

    back.severity=THROW_EXIT;

    if ((m = load_pike_master())) {
      TRACE("Call master->_main()...\n");

      pike_push_argv(argc, argv);

      apply(m, "_main", 1);
      pop_stack();
      num=0;
    } else {
      num = -1;
    }
  }
  UNSETJMP(back);

  TRACE("Exit %d...\n", num);

  pike_do_exit(num);
  return num; /* avoid warning */
}
