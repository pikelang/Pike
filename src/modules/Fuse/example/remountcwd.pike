// Mount the current directory read-only somewhere else.
//
// Usage: pike remountcwd.pike [FUSE options] <mountpoint>
//
// To test:
//   mkdir /tmp/test
//   pike remountcwd.pike -f /tmp/test &
//   ls -la /tmp/test
//   fusermount3 -u /tmp/test     (fusermount for FUSE 2, umount on BSD/macOS)

class RemountFS
{
    inherit Fuse.Operations;

    // NB: Absolute, since the process changes directory to / if it
    //     daemonizes (ie unless -f or -d is given).
    protected string root;

    protected void create(string root)
    {
        this::root = root;
    }

    protected string real_path(string path)
    {
        return combine_path(root, "./" + path);
    }

    Stdio.Stat|int getattr(string path, mixed|void open_handle)
    {
        // NB: Don't follow symlinks; they are handled by readlink().
        return file_stat(real_path(path), 1) || errno() || System.ENOENT;
    }

    string|int readlink(string path)
    {
        string target;
        // NB: predef::, since this method is also called readlink.
        if (catch { target = predef::readlink(real_path(path)); })
            return errno() || System.EINVAL;
        return target;
    }

    int readdir(string path,
                function(string, int|void, Stdio.Stat|void:int) filler,
                int|void off, mixed|void opendir_handle)
    {
        array(string) names = get_dir(real_path(path));
        if (!names) return errno() || System.ENOENT;

        names = ({ ".", ".." }) + sort(names);
        for (int i = off; i < sizeof(names); i++) {
            Stdio.Stat st = file_stat(real_path(path + "/" + names[i]), 1);
            if (filler(names[i], i + 1, st)) {
                // The buffer is full; we will be called again with off
                // set to i + 1.
                return 0;
            }
        }
        return 0;
    }

    mapping(string:int)|int statfs(string path)
    {
        return filesystem_stat(root) || errno() || System.EIO;
    }

    int access(string path, int mode)
    {
        if (mode & 2) return System.EROFS;  // W_OK
        return file_stat(real_path(path), 1) ? 0 : System.ENOENT;
    }

    // State for an open file. Callbacks may be called concurrently, so
    // the seek() and read() pair is protected by a lock.
    protected class Handle
    {
        Stdio.File file;
        Thread.Mutex lock = Thread.Mutex();

        protected void create(Stdio.File file)
        {
            this::file = file;
        }
    }

    Handle|int open(string path, int flags)
    {
        if ((flags & O_ACCMODE) != O_RDONLY) return System.EROFS;
        Stdio.File f = Stdio.File();
        if (!f->open(real_path(path), "r")) return f->errno();
        return Handle(f);
    }

    string|int read(string path, int len, int offset, mixed|void open_handle)
    {
        Handle h = open_handle;
        if (!h) return System.EBADF;
        Thread.MutexKey key = h->lock->lock();
        if (h->file->seek(offset) < 0) return h->file->errno();
        return h->file->read(len) || h->file->errno();
    }

    void release(string path, mixed|void open_handle)
    {
        Handle h = open_handle;
        if (h) h->file->close();
    }
}

int main(int argc, array(string) argv)
{
    // Mount read-only, so that the kernel rejects writes with EROFS.
    return Fuse.run(RemountFS(getcwd()),
                    argv[..0] + ({ "-o", "ro" }) + argv[1..]);
}
