/*
 * MicroPHP Pico platform compatibility layer.
 *
 * Resolves the POSIX/newlib symbols the retained PHP language runtime
 * (Zend core, ext/standard, ext/spl, ext/date, ext/pcre, ext/uri's
 * RFC3986/generic parsers, ext/hash, ext/json, ext/random, TSRM,
 * sapi/embed) still references after patches/001-018 excluded every
 * feature this project deliberately does not port (BSD sockets, Fibers,
 * external process/command execution, ext/lexbor's WHATWG URL parser,
 * directory enumeration, and more -- see PORTING.md). None of the
 * functions below name a real operating-system service on a bare-metal
 * RP2350: there is no filesystem, no multi-user/multi-process identity,
 * no I/O multiplexer, and no signal-interruptible sleep. Each function
 * either provides the one meaningful bare-metal behavior actually
 * available (sleep() via the Pico SDK's real hardware timer; a fixed
 * single-user virtual identity; a root-only virtual current directory)
 * or fails honestly with a specific errno -- never a fabricated success.
 * See reviews/043-codex-review-external-process-exclusion.md and
 * reviews/044-pico-posix-compat-layer.md for the investigation and
 * reasoning behind every choice made here.
 */

#include <errno.h>
#include <grp.h>
#include <pwd.h>
#include <string.h>
#include <sys/select.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/utime.h>
#include <unistd.h>

#include "pico/time.h"

/* Not declared by any newlib header for external use (newlib's own
 * unistd.h guards these behind #ifdef _COMPILING_NEWLIB, since they are
 * meant to be supplied by whoever provides the C library's system-call
 * layer -- exactly this file's role here). php_sys_readlink and
 * VCWD_UTIME are not real POSIX names at all: they are PHP's own
 * zend_virtual_cwd.h macros, left unexpanded to their literal macro
 * names because the upstream #ifdef HAVE_SYMLINK / #ifdef HAVE_UTIME
 * guards around their real definitions are both false on this target --
 * see reviews/044-pico-posix-compat-layer.md's investigation for the
 * exact call sites and why. */
int _link(const char *existing, const char *new_path);
int _stat(const char *path, struct stat *buf);
int _unlink(const char *path);
ssize_t php_sys_readlink(const char *path, char *buf, size_t bufsiz);
int VCWD_UTIME(const char *path, struct utimbuf *times);

/* ---- Virtual single-user process identity --------------------------------
 * A bare-metal RP2350 has exactly one execution context with full,
 * unmediated access to the whole machine -- there is no privilege
 * separation to model, so UID/GID 0 ("root") is not a fabricated
 * elevation, it is the accurate description of this runtime's actual
 * access level. getuid()/getgid()/getpwuid()/getpwnam()/getgrnam()/
 * getgroups() all agree on this single identity, per reviews/043 item 4.
 */
#define MICROPHP_UID ((uid_t)0)
#define MICROPHP_GID ((gid_t)0)
#define MICROPHP_USERNAME "root"
#define MICROPHP_GROUPNAME "root"
#define MICROPHP_HOSTNAME "microphp"

uid_t getuid(void)
{
	return MICROPHP_UID;
}

gid_t getgid(void)
{
	return MICROPHP_GID;
}

/* No parent process exists to have a real PID. 0 is a documented
 * sentinel (never a legitimate PID on a real POSIX system -- PID 0 is
 * conventionally the kernel/scheduler's own reserved id), not a
 * fabricated ancestor. Its only reachable caller is ext/random's
 * fallback seed generator (ext/random/random.c's
 * php_random_generate_fallback_seed_ex()), which uses it as opaque
 * entropy input, not a correctness-relevant value. */
pid_t getppid(void)
{
	return 0;
}

int getgroups(int gidsetsize, gid_t grouplist[])
{
	if (gidsetsize == 0) {
		/* POSIX: report the count without touching grouplist. */
		return 1;
	}
	if (gidsetsize < 1) {
		errno = EINVAL;
		return -1;
	}
	grouplist[0] = MICROPHP_GID;
	return 1;
}

int gethostname(char *name, size_t len)
{
	static const char hostname[] = MICROPHP_HOSTNAME;
	if (len == 0) {
		errno = EINVAL;
		return -1;
	}
	if (len < sizeof(hostname)) {
		errno = ENAMETOOLONG;
		return -1;
	}
	memcpy(name, hostname, sizeof(hostname));
	return 0;
}

static struct passwd microphp_passwd = {
	.pw_name = (char *)MICROPHP_USERNAME,
	.pw_passwd = (char *)"*",
	.pw_uid = MICROPHP_UID,
	.pw_gid = MICROPHP_GID,
	.pw_comment = (char *)"",
	.pw_gecos = (char *)"",
	.pw_dir = (char *)"/",
	.pw_shell = (char *)"",
};

static char *microphp_group_members[] = { NULL };

static struct group microphp_group = {
	.gr_name = (char *)MICROPHP_GROUPNAME,
	.gr_passwd = (char *)"*",
	.gr_gid = MICROPHP_GID,
	.gr_mem = microphp_group_members,
};

struct passwd *getpwuid(uid_t uid)
{
	if (uid != MICROPHP_UID) {
		return NULL;
	}
	return &microphp_passwd;
}

struct passwd *getpwnam(const char *name)
{
	if (strcmp(name, MICROPHP_USERNAME) != 0) {
		return NULL;
	}
	return &microphp_passwd;
}

struct group *getgrnam(const char *name)
{
	if (strcmp(name, MICROPHP_GROUPNAME) != 0) {
		return NULL;
	}
	return &microphp_group;
}

/* Reentrant lookups: every string field is copied into the
 * caller-supplied buffer (never a pointer into static storage), per
 * reviews/043 item 4 ("use bounded buffers correctly for reentrant
 * lookup functions"). main/php_glob.c's glob0() -- the only caller of
 * both -- already retries with a doubled buffer on ERANGE. */
static int fill_passwd_r(const struct passwd *src, struct passwd *pwd,
		char *buf, size_t buflen, struct passwd **result)
{
	size_t name_len = strlen(src->pw_name) + 1;
	size_t passwd_len = strlen(src->pw_passwd) + 1;
	size_t dir_len = strlen(src->pw_dir) + 1;
	size_t shell_len = strlen(src->pw_shell) + 1;
	size_t needed = name_len + passwd_len + dir_len + shell_len;

	*result = NULL;

	if (buflen < needed) {
		return ERANGE;
	}

	*pwd = *src;

	pwd->pw_name = buf;
	memcpy(buf, src->pw_name, name_len);
	buf += name_len;

	pwd->pw_passwd = buf;
	memcpy(buf, src->pw_passwd, passwd_len);
	buf += passwd_len;

	pwd->pw_dir = buf;
	memcpy(buf, src->pw_dir, dir_len);
	buf += dir_len;

	pwd->pw_shell = buf;
	memcpy(buf, src->pw_shell, shell_len);

	pwd->pw_comment = (char *)"";
	pwd->pw_gecos = (char *)"";

	*result = pwd;
	return 0;
}

int getpwnam_r(const char *name, struct passwd *pwd, char *buf,
		size_t buflen, struct passwd **result)
{
	if (strcmp(name, MICROPHP_USERNAME) != 0) {
		*result = NULL;
		return 0;
	}
	return fill_passwd_r(&microphp_passwd, pwd, buf, buflen, result);
}

int getpwuid_r(uid_t uid, struct passwd *pwd, char *buf,
		size_t buflen, struct passwd **result)
{
	if (uid != MICROPHP_UID) {
		*result = NULL;
		return 0;
	}
	return fill_passwd_r(&microphp_passwd, pwd, buf, buflen, result);
}

/* ---- Root-only virtual current working directory -------------------------
 * reviews/043 item 5 explicitly accepts this: getcwd() always reports
 * "/"; chdir() accepts only "/" and rejects every other path with
 * ENOENT, honestly reflecting that no filesystem exists to change into.
 */
int chdir(const char *path)
{
	if (strcmp(path, "/") != 0) {
		errno = ENOENT;
		return -1;
	}
	return 0;
}

char *getcwd(char *buf, size_t size)
{
	static const char root[] = "/";
	if (buf == NULL) {
		/* The GNU dynamic-allocation extension (buf == NULL) is not
		 * supported -- kept allocation-free per reviews/043 item 9. The
		 * one real caller (Zend/zend_virtual_cwd.c's
		 * virtual_cwd_main_cwd_init()) always passes a real, fixed-size
		 * stack buffer. */
		errno = EINVAL;
		return NULL;
	}
	if (size < sizeof(root)) {
		errno = ERANGE;
		return NULL;
	}
	memcpy(buf, root, sizeof(root));
	return buf;
}

/* ---- Filesystem operations: no filesystem exists --------------------------
 * Every one of these names a path. This target has no mounted
 * filesystem of any kind (a future, separate milestone, not this
 * stage), so every path -- including a syntactically valid one other
 * than "/" -- honestly has no corresponding file, directory, or link:
 * ENOENT, never a fabricated success. This intentionally means
 * stat("/")/lstat("/") also fail, a known, documented gap between this
 * shim and the chdir()/getcwd() virtual root above -- see
 * reviews/044-pico-posix-compat-layer.md. */
int chmod(const char *path, mode_t mode)
{
	(void)path;
	(void)mode;
	errno = ENOENT;
	return -1;
}

int chown(const char *path, uid_t owner, gid_t group)
{
	(void)path;
	(void)owner;
	(void)group;
	errno = ENOENT;
	return -1;
}

int mkdir(const char *path, mode_t mode)
{
	(void)path;
	(void)mode;
	errno = ENOENT;
	return -1;
}

int rmdir(const char *path)
{
	(void)path;
	errno = ENOENT;
	return -1;
}

int lstat(const char *path, struct stat *buf)
{
	(void)path;
	(void)buf;
	errno = ENOENT;
	return -1;
}

int _stat(const char *path, struct stat *buf)
{
	(void)path;
	(void)buf;
	errno = ENOENT;
	return -1;
}

int _link(const char *existing, const char *new_path)
{
	(void)existing;
	(void)new_path;
	errno = ENOENT;
	return -1;
}

int _unlink(const char *path)
{
	(void)path;
	errno = ENOENT;
	return -1;
}

ssize_t php_sys_readlink(const char *path, char *buf, size_t bufsiz)
{
	(void)path;
	(void)buf;
	(void)bufsiz;
	errno = ENOENT;
	return -1;
}

int VCWD_UTIME(const char *path, struct utimbuf *times)
{
	(void)path;
	(void)times;
	errno = ENOENT;
	return -1;
}

/* ---- File-descriptor operations with no real target -----------------------
 * dup()/fsync()/ftruncate() operate on file descriptors this target
 * never gives a real duplicable/syncable/truncatable backing store: the
 * only real descriptors are USB CDC stdio (0/1/2), and there is no
 * filesystem-backed descriptor at all. A negative fd is always invalid
 * (EBADF); any other fd honestly fails with ENOSYS ("function not
 * implemented on this target"), never a fabricated success. See
 * reviews/043 item 8. */
int dup(int fd)
{
	if (fd < 0) {
		errno = EBADF;
		return -1;
	}
	errno = ENOSYS;
	return -1;
}

int fsync(int fd)
{
	if (fd < 0) {
		errno = EBADF;
		return -1;
	}
	errno = ENOSYS;
	return -1;
}

int ftruncate(int fd, off_t length)
{
	(void)length;
	if (fd < 0) {
		errno = EBADF;
		return -1;
	}
	errno = ENOSYS;
	return -1;
}

/* getdtablesize() never fails on a real POSIX system. Its only caller
 * (ext/standard/php_fopen_wrapper.c's php_stream_url_wrap_php(), the
 * php://fd wrapper) uses it only as an upper bound to validate a
 * requested descriptor number before calling dup() above -- which
 * always fails anyway, since duplication is unsupported. 20 is a
 * conservative, documented value: stdio uses fds 0-2 over USB CDC and
 * this target creates no other real descriptors. */
int getdtablesize(void)
{
	return 20;
}

int select(int nfds, fd_set *readfds, fd_set *writefds, fd_set *exceptfds,
		struct timeval *timeout)
{
	(void)nfds;
	(void)readfds;
	(void)writefds;
	(void)exceptfds;
	(void)timeout;
	errno = ENOSYS;
	return -1;
}

/* ---- sleep(): the one operation with a real bare-metal implementation ----
 * The Pico SDK's sleep_ms() is a real blocking wait backed by the
 * RP2350's hardware timer, not a syscall stub. POSIX sleep() returns the
 * number of seconds left if interrupted by a signal; this target has no
 * signal-delivery mechanism, so the sleep always completes in full and
 * returns 0. Looped in 1000-second chunks so every individual sleep_ms()
 * argument stays within uint32_t range regardless of the requested
 * duration. */
unsigned sleep(unsigned int seconds)
{
	while (seconds > 1000u) {
		sleep_ms(1000u * 1000u);
		seconds -= 1000u;
	}
	sleep_ms(seconds * 1000u);
	return 0;
}

/* sysconf(): only _SC_ARG_MAX is reached in the retained build
 * (ext/standard/exec.c's PHP_MINIT_FUNCTION(exec), computing the shared
 * escapeshellcmd()/escapeshellarg() length bound -- see
 * reviews/042-exclude-external-process.md and
 * reviews/044-pico-posix-compat-layer.md's investigation of every other
 * sysconf() call site in the retained build, all of which are compiled
 * out on this non-ZTS target). 4096 matches this codebase's own existing
 * portable fallback constant for platforms without a native limit --
 * the same value exec.c already falls back to when sysconf() itself is
 * absent or fails. Every other query is unimplemented and fails
 * accurately rather than guessing a value nothing here needs. */
long sysconf(int name)
{
	switch (name) {
		case _SC_ARG_MAX:
			return 4096;
		default:
			errno = EINVAL;
			return -1;
	}
}

/* umask(): stateful but real. POSIX umask() never fails and always
 * returns the previous mask. 0022 is the traditional Unix default
 * (owner read/write, group/other read-only for new files); this target
 * has no filesystem for it to actually gate against, but
 * ext/standard/file.c's PHP_FUNCTION(umask) still expects a consistent,
 * stateful value across calls within one run. */
static mode_t microphp_umask = 0022;

mode_t umask(mode_t mask)
{
	mode_t previous = microphp_umask;
	microphp_umask = mask & 0777;
	return previous;
}
