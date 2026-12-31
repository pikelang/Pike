#pike __REAL_VERSION__
#require constant(System._Inotify.parse_event)

/* vim:syntax=lpc
 */

//! @ignore
inherit System._Inotify;
//! @endignore


//! Turn an event mask into a human readable representation, for
//! debugging purposes.
//!
//! @returns
//!   Returns the names of all constants whose bits are all set in
//!   @[mask], separated by @expr{"|"@}. This includes the combined
//!   constants, e.g. @expr{"IN_CLOSE|IN_CLOSE_NOWRITE|IN_CLOSE_WRITE"@}
//!   for @[IN_CLOSE].
string describe_mask(int mask) {
    array(string) list = ({});

    foreach (sort(indices(this_program));; string name) {
        if (has_prefix(name, "IN_")) {
            int value = `[](this_program, name);

            if (value == (value & mask)) list += ({ name });
        }
    }

    return list * "|";
}

//! A watch in an @[Instance]. This is the base class of @[DirWatch] and
//! @[FileWatch].
class Watch {
    //! The path that was given to @[Instance()->add_watch()].
    string name;

    //! The function to call for each event.
    function(int, int, string, mixed ...:void) callback;

    //! The events to watch for.
    int mask;

    //! Extra arguments to @[callback].
    array extra;

    protected void create(string name, int mask,
                          function(int, int, string, mixed ...:void) callback,
                          array extra) {
        this::name = name;
        this::mask = mask;
        this::callback = callback;
        this::extra = extra;
    }
}

//! A watch for a directory.
class DirWatch {
    inherit Watch;

    //! Call the callback with the path of the file in the directory that
    //! the event is about, or the path of the directory if the event is
    //! about the directory itself.
    void handle_event(int wd, int mask, int cookie,
                      int|string name) {
        if (name && name != "") {
            name = (has_suffix(this::name, "/")
                    ? this::name : (this::name+"/")) + name;
        } else {
            name = this::name;
        }

        callback(mask, cookie, name, @extra);
    }
}

//! A watch for anything that isn't a directory.
class FileWatch {
    inherit Watch;

    //! Call the callback with the path of the file.
    void handle_event(int wd, int mask, int cookie,
                      int|string name) {
        callback(mask, cookie, this::name, @extra);
    }
}

//! More convenient interface to @tt{inotify(7)@}, with a callback for
//! each watch. Events are read and parsed automatically by the backend.
//!
//! @example
//!   void changed(int event, int cookie, string path)
//!   {
//!     write("%s: %s\n", path, System.Inotify.describe_mask(event));
//!   }
//!
//!   int main()
//!   {
//!     object instance = System.Inotify.Instance();
//!     instance->add_watch("/tmp", System.Inotify.IN_CLOSE_WRITE |
//!                         System.Inotify.IN_DELETE, changed);
//!     return -1;
//!   }
//!
//! @note
//!   The backend keeps a reference to the object, so it isn't freed when
//!   there are no other references to it. Call @[destruct()] to stop all
//!   watches and close the file descriptor.
//!
//! @note
//!   The number of inotify instances per user is limited, on Linux by
//!   @tt{/proc/sys/fs/inotify/max_user_instances@}. Use the same object
//!   for several watches when possible.
//!
//! @note
//!   If events arrive faster than they are handled some are lost, which
//!   the system reports as an event with @[IN_Q_OVERFLOW]. It doesn't
//!   belong to any watch, so no callback is called. Programs that need to
//!   know can override @[event_callback()], or use @[_Instance].
//!
//! @seealso
//!   @[_Instance], @[Filesystem.Monitor]
class Instance {
    inherit _Instance;
    protected mapping(int:object) watches = ([]);

    //! Called for each event. Calls the callback of the watch that the
    //! event belongs to.
    //!
    //! @seealso
    //!   @[_Instance()->poll()]
    void event_callback(int wd, int event, int cookie, string path)
    {
        Watch watch = watches[wd];
        if (watch) {
            if (event & IN_IGNORED) {
                m_delete(watches, wd);
            }
            watch->handle_event(wd, event, cookie, path);
        }
    }

    protected void create() {
        set_event_callback(event_callback);
        set_nonblocking();
    }

    //! Add a watch for a file or directory.
    //!
    //! @param filename
    //!   Path of the file or directory. Files in a directory are included,
    //!   but not those in its subdirectories.
    //!
    //! @param mask
    //!   The events to watch for, as one or more of the @expr{IN_*@}
    //!   constants combined with @expr{|@}.
    //!
    //! @param callback
    //!   Function to call for each event. The arguments are:
    //!   @array
    //!     @elem int 0
    //!       The event, as @expr{IN_*@} constants. It may have other bits
    //!       than those in @[mask], e.g. @[IN_ISDIR].
    //!     @elem int 1
    //!       A cookie, which is the same for the @[IN_MOVED_FROM] and
    //!       @[IN_MOVED_TO] events of a file that is renamed.
    //!     @elem string 2
    //!       The path of the file that the event is about. It's
    //!       @[filename], followed by the name of the file if the event is
    //!       about a file in a watched directory.
    //!     @elem mixed 3..
    //!       The arguments in @[extra].
    //!   @endarray
    //!   It's called with @[IN_IGNORED] when the watch has been removed,
    //!   regardless of @[mask].
    //!
    //! @param extra
    //!   Extra arguments to @[callback].
    //!
    //! @returns
    //!   Returns a watch descriptor, which can be given to @[rm_watch()],
    //!   or @expr{-1@} if the file doesn't exist or can't be accessed. The
    //!   reason is then given by @[errno()]. Other failures throw errors.
    //!
    //! @note
    //!   There is only one watch for each file, also if it's added with
    //!   different paths, e.g. through a link. Adding it again returns the
    //!   same watch descriptor, and replaces the path, @[callback] and
    //!   @[extra]. The events are replaced too, unless @[IN_MASK_ADD] is
    //!   included in @[mask].
    //!
    //! @note
    //!   If @[mask] includes @[IN_CREATE] and @[filename] is a directory,
    //!   there are also simulated events for the files that are already in
    //!   it. See @[_Instance()->add_watch()].
    //!
    //! @seealso
    //!   @[rm_watch()]
    int add_watch(string filename, int mask,
                  function(int, int, string, mixed ...:void) callback,
                  mixed ... extra)
    {
        int wd = ::add_watch(filename, mask);

        // NB: -1 is also used for IN_Q_OVERFLOW events.
        if (wd == -1) return wd;

//! @ignore
# if constant(@module@.IN_MASK_ADD)
        /*
         * just in case we want to use the mask in the watches later,
         * they better be correct
         */
        if ((mask & IN_MASK_ADD) && has_index(watches, wd)) {
            mask |= watches[wd]->mask;
        }
# endif
//! @endignore
        if (Stdio.is_dir(filename)) {
            watches[wd] = DirWatch(filename, mask, callback, extra);
        } else {
            watches[wd] = FileWatch(filename, mask, callback, extra);
        }

        return wd;
    }
}
