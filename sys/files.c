#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <limits.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <utime.h>
#ifdef _WIN32
#include <direct.h>
#include <io.h>
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#else
#include <unistd.h>
#endif
#include "dat.h"
#include "dos.h"
#include "fns.h"

/*
 * The game's files on the host's, as lib386/lib_sys/files.c and
 * files_a.asm gave them under DOS.
 *
 * A path is read from the preferences first, where everything the game
 * writes goes (its saves, the voice cache, lba.cfg's changes), then
 * from each bind at its directory or above it, in the order bound: the
 * game's directories at the top, one or more, the CD's directory of the
 * game, a copy of it or another version's install (bindpath), what an
 * install binds besides (install.c), a file or a text of the port's
 * alone at its path (bindfile, bindtext), and last the settings beside
 * the program and the program's own text of them (bindconfig). A path on
 * D: is read from the CDs bound there in turn (bindcds), each a
 * directory or a CD's image (cdimage.c). Each part of a path is found
 * whatever its case.
 *
 * A file opened to write is held in memory and goes to the disk whole at
 * its close, as a job: its bytes written to a private name beside it,
 * synced, and renamed over it. A file's removal is a job too. With a
 * writer (setwriter, its thread sdl.c's) the jobs wait for it, in the
 * order asked, and while none waits it reads the game's files ahead
 * (warmgame, warmfile). Without one each is done at once. A write that
 * fails is kept, tried again at the next one and at the end (endwrites).
 *
 * Each directory of the preferences is read into a view at its first
 * use, which answers for them, so that the game sees its writes at once
 * and waits neither on the disk nor on a directory, which a rename holds
 * while ext4 flushes the file's data. A search reads them again once
 * every write is done, for the files put there outside the game.
 */

enum
{
	Npath = 1024,	/* a path's bytes, the host's or the game's, its 0 counted */
	Nname = 256,	/* a name's, as find_t holds one */
	Nfile = 32,	/* the files open at once */
	Hbase = 5,	/* the first handle, DOS's first free one */
	Nbind = Ngame + Ncd + Nrow + 3,	/* -g's and -c's, or an install's own, its saves' and -c's, then lba.cfg's file and text */
	Maxfile = 64<<20,	/* a file of the preferences held in memory grows to this at most */
	Tries = 20,	/* Windows: an open, rename or remove tried this often */
	Pause = 50,	/* ms between two tries */
	Left = 60,	/* s: a private file this old was left by a run ended in its write */
	Unknown = 1,	/* the bytes a file has that the host says nothing of, as one of none is a missing file's */
	Cddrive = 'D',
};

/* where a game path lies */
enum
{
	Wnone,	/* where the port has nothing, or past the paths' length */
	Wgame,	/* in the game's directory */
	Wcd,	/* on the CD's drive */
};

typedef struct Bind Bind;
typedef struct Place Place;
typedef struct Dirs Dirs;
typedef struct File File;
typedef struct Entry Entry;
typedef struct Job Job;

/*
 * What is bound at a game path: a host's directory or a CD's image, the
 * files below the path read from it, or a file alone, the path's own.
 */
struct Bind
{
	int	cd;	/* the path is on the CD's drive */
	char	path[Npath];	/* with slashes, "" for the top */
	char	dir[Npath];	/* the host's directory, image or file */
	Image	*img;	/* dir's image, else NULL */
	char	in[Npath];	/* the image's directory bound, "" for its root */
	int	file;	/* dir a file bound alone, or text */
	const char	*text;	/* the port's text bound alone, else NULL */
};

struct Dirs
{
	char	pref[Npath];
	Bind	bind[Nbind];	/* read in this order, after pref */
	int	nbind;
	char	prog[Npath];	/* the program's directory, which bindconfig reads */
};

/* What a place holds, and what a handle reads. */
enum
{
	Hfree,		/* a handle's alone: closed */
	Hdir,		/* a place's alone: a directory */
	Hdisk,		/* a file on the disk */
	Hmem,		/* bytes in memory: a file of the preferences, or the port's text */
	Himage,		/* a file in a CD's image */
	Hsound,		/* a place's alone: a sound of a CD's image, which cd.c reads (cdtrack) */
};

/* Where a game path's file lies. */
struct Place
{
	int	kind;
	char	path[Npath];	/* Hdisk's, on the host */
	const uint8_t	*b;	/* Hmem's */
	Image	*img;	/* Himage's and Hsound's */
	uint32_t	start;	/* Himage's first sector */
	uint32_t	size;	/* the bytes of Hdisk's, Hmem's and Himage's */
	int32_t	track;	/* Hsound's audio track, */
	uint32_t	first;	/* its first frame there */
	uint32_t	frames;	/* and its frames */
};

struct File
{
	int	kind;
	FILE	*f;	/* Hdisk's */
	uint8_t	*b;	/* Hmem's bytes, */
	uint32_t	room;	/* and those b holds room for */
	Image	*img;	/* Himage's, the file's at its first sector start */
	uint32_t	start;
	uint32_t	len;	/* its bytes */
	uint32_t	pos;	/* the next */
	int	rd;	/* opened for reading */
	int	wr;	/* opened for writing */
	int	changed;	/* to be written at its close */
	char	name[Npath];	/* the path it was opened by, of one to write the preferences' with slashes */
};

/* What the view holds of a name of a directory of the preferences. */
enum
{
	Edisk,		/* a file on the disk */
	Edir,		/* a directory */
	Ebytes,		/* a file whose bytes the disk is still to get */
	Egone,		/* removed */
};

struct Entry
{
	char	name[Nname];	/* as spelled */
	int	state;
	uint8_t	*b;	/* Ebytes' */
	uint32_t	len;	/* a file's size */
	time_t	mtime;
	uint64_t	job;	/* the last job naming it */
	Entry	*sub;	/* Edir's entries */
	int	listed;	/* Edir's read from the disk into sub */
	Entry	*next;
};

/* A job of the writer's, and where it stands. */
enum
{
	Jwrite,		/* the bytes, whole, as the file */
	Jremove,	/* the file removed */
	Jwarm,		/* the game's file read, for the page cache to hold */
};

enum
{
	Jqueued,
	Jbusy,
	Jdone,
	Jfailed,	/* to be tried again */
};

/* What the writer reads of the game's files. */
enum
{
	Piece = 1<<20,	/* bytes a job at a time, a write asked meanwhile done between two */
	Head = 1<<18,	/* of each streamed file at the start */
};

struct Job
{
	int	op;
	int	state;	/* under the writer's lock */
	int	err;	/* the last failure's errno, printed */
	uint64_t	num;
	char	name[Npath];	/* the preferences' path, with slashes */
	char	path[Npath];	/* the file's on the host */
	uint8_t	*b;	/* Jwrite's, its own copy */
	uint32_t	len;
	time_t	mtime;	/* the date the view gives the file */
	uint64_t	after;	/* Jremove's: the write that holds the file's bytes, to be done before, else 0 */
	uint64_t	at;	/* Jwarm's: the file's byte to read next, */
	uint64_t	left;	/* and the bytes still to read, those past the file's end counted in */
	Job	*next;
};

static Dirs dirs;
static File files[Nfile];
static Entry top = {.state = Edir};	/* the preferences' own directory */
static int writable;	/* the preferences took a new file */
static Job *jobs;	/* in the order asked, under the writer's lock */
static uint64_t njob;	/* the jobs numbered so far */
static int ending;	/* the writer's loop to end, under its lock */
static void (*hook)(int);	/* the writer's lock, NULL without a writer */
static char *warmed[] = {".hqr", ".ile", ".obl"};	/* the endings of the game's data files the writer reads once */
static char *streamed[] = {".fla", ".mp3", ".ogg", ".wav"};	/* of those the game reads as they play, their heads read once */
static char *opened[] = {".fla", ".vox"};	/* of those the writer reads whole as the game opens them */
static char *within[] = {"", "FLA", "MUSIC"};	/* the directories of a game directory that hold them */
static char privstart[] = ".lbaw-";	/* a private name's start, and its end */
static char privend[] = ".new";
static char savedir[] = "";	/* the directory of the saves, whose names are the host's */

enum
{
	Nproc = 11,	/* a process's number in a private name at the most, and its - */
	Nsave = Nname-1 - (int)(sizeof privstart - 1) - Nproc - (int)(sizeof privend - 1),	/* a name's longest whose private name a host's 255 bytes hold */
};

static int
isfile(const char *path)
{
	struct stat st;

	return stat(path, &st) == 0 && S_ISREG(st.st_mode);
}

/* isdir: whether the host's path names a directory. */
int
isdir(const char *path)
{
	struct stat st;

	return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

static int
exists(const char *path)
{
	struct stat st;

	return stat(path, &st) == 0;
}

/*
 * Whether a call that failed on the host's path did as nothing is there:
 * any other reason keeps from us what may be. Windows is asked itself,
 * as mingw's opendir gives ENOENT for every one, and Microsoft's calls
 * for a network's folder that is away.
 */
static int
absent(const char *path)
{
#ifdef _WIN32
	unsigned long e;

	if (GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES)
		return 0;
	e = GetLastError();
	return e == ERROR_FILE_NOT_FOUND || e == ERROR_PATH_NOT_FOUND || e == ERROR_INVALID_NAME;
#else
	USED(path);
	return errno == ENOENT || errno == ENOTDIR || errno == ELOOP;
#endif
}

/* path made on the host: 0, or -1. */
static int
makedir(const char *path)
{
#ifdef _WIN32
	return _mkdir(path);
#else
	return mkdir(path, 0777);
#endif
}

/* The directories leading to the host's file path made, where they are missing. */
static void
makeparents(const char *path)
{
#ifdef _WIN32
	static char seps[] = "/\\";
#else
	static char seps[] = "/";
#endif
	char dir[Npath], *p, c;

	snprintf(dir, sizeof dir, "%s", path);
	for (p = dir; *p != '\0' && (p = strpbrk(p + 1, seps)) != NULL;) {
		c = *p;
		*p = '\0';
		makedir(dir);
		*p = c;
	}
}

/* The last part of a path with slashes. */
static const char*
lastpart(const char *rel)
{
	const char *p;

	p = strrchr(rel, '/');
	return p != NULL ? p+1 : rel;
}

/* Whether name ends in one of the n of list. */
static int
ends(const char *name, char **list, size_t n)
{
	size_t i, l, m;

	l = strlen(name);
	for (i = 0; i < n; i++) {
		m = strlen(list[i]);
		if (l > m && watcomstrnicmp(name + l - m, list[i], m) == 0)
			return 1;
	}
	return 0;
}

/* dir/name in out: 0, or -1 if out is too short. */
static int
pathof(char *out, int n, const char *dir, const char *name)
{
	int k;

	k = snprintf(out, n, "%s/%s", dir, name);
	return k >= 0 && k < n ? 0 : -1;
}

/* Whether the host's paths a and b name one file, which Windows takes whatever its case. */
static int
samepath(const char *a, const char *b)
{
#ifdef _WIN32
	return watcomstricmp(a, b) == 0;
#else
	if (strcmp(a, b) == 0)
		return 1;
#ifdef __APPLE__
	/* A case-only rename on a case-insensitive APFS volume names one file. */
	{
		struct stat sa, sb;

		if (watcomstricmp(a, b) == 0 && stat(a, &sa) == 0 && stat(b, &sb) == 0
	&& sa.st_dev == sb.st_dev && sa.st_ino == sb.st_ino)
			return 1;
	}
#endif
	return 0;
#endif
}

/* Whether name is a writer's private file. */
static int
isprivate(const char *name)
{
	size_t n, p, e;

	n = strlen(name);
	p = strlen(privstart);
	e = strlen(privend);
	return n > p+e && strncmp(name, privstart, p) == 0 && strcmp(name+n-e, privend) == 0;
}

/* The number of the process, which no other running has. */
static unsigned long
procnum(void)
{
#ifdef _WIN32
	return GetCurrentProcessId();
#else
	return (unsigned long)getpid();
#endif
}

/*
 * The private name a write of the host's file path goes to first, beside
 * it, the process's own, as another run may write the same file at once:
 * 0, or -1 if out is too short.
 */
static int
privatename(char *out, int n, const char *path)
{
	const char *p;
	int k;

	p = strrchr(path, '/');
	if (p == NULL)
		return -1;
	k = snprintf(out, n, "%.*s/%s%lu-%s%s", (int)(p - path), path, privstart, procnum(), p+1, privend);
	return k >= 0 && k < n ? 0 : -1;
}

/* A name into an entry's, which every one fits (ispref). */
static void
copyname(char *to, const char *name)
{
	size_t n;

	n = strlen(name);
	if (n >= Nname)
		n = Nname-1;
	memcpy(to, name, n);
	to[n] = '\0';
}

/* A copy of n bytes, NULL if memory is short. */
static uint8_t*
copybytes(const uint8_t *b, uint32_t n)
{
	uint8_t *c;

	c = malloc(n > 0 ? n : 1);
	if (c != NULL && n > 0)
		memcpy(c, b, n);
	return c;
}

/* The directory d's entry spelled name, a new one, gone, at its end where it has none. */
static Entry*
entry(Entry *d, const char *name)
{
	Entry *e, **l;

	for (l = &d->sub; (e = *l) != NULL; l = &e->next)
		if (strcmp(e->name, name) == 0)
			return e;
	e = malloc(sizeof *e);
	if (e == NULL)
		fatal("no memory for the preferences' files");
	memset(e, 0, sizeof *e);
	copyname(e->name, name);
	e->state = Egone;
	*l = e;
	return e;
}

/* The entry e taken from the disk as the host's path is there, a file of Unknown bytes where the host refuses to say, or left. */
static void
askentry(Entry *e, const char *path)
{
	struct stat st;

	if (stat(path, &st) == 0) {
		e->state = S_ISDIR(st.st_mode) ? Edir : Edisk;
		e->len = (uint32_t)st.st_size;
		e->mtime = st.st_mtime;
	} else if (!absent(path)) {
		e->state = Edisk;
		e->len = Unknown;
		e->mtime = 0;
	}
}

/* The private file at path removed where it is Left seconds old, which a run ended in its write left. */
static void
sweep(const char *path)
{
	struct stat st;

	if (stat(path, &st) == 0 && time(NULL) - st.st_mtime >= Left)
		remove(path);
}

/* The job num, or NULL once it is done and taken from the list. */
static Job*
findjob(uint64_t num)
{
	Job *j;

	for (j = jobs; j != NULL && j->num != num; j = j->next)
		;
	return j;
}

/*
 * The directory d, the host's at path, read into the view: the files and
 * directories as spelled, but for those the view has, whose writes and
 * removals may still be on their way. One the host refuses to list, or
 * lists in part, is read again at its next use, and so is the
 * preferences' own where it is missing, as with the drive that holds it:
 * prefready makes it.
 */
static void
listdir(Entry *d, const char *path)
{
	char file[Npath];
	struct dirent *e;
	Entry *f;
	DIR *dir;

	dir = opendir(path);
	if (dir == NULL) {
		d->listed = d != &top && absent(path);
		return;
	}
	for (errno = 0; (e = readdir(dir)) != NULL; errno = 0) {
		if (strcmp(e->d_name, ".") == 0 || strcmp(e->d_name, "..") == 0 || strlen(e->d_name) >= Nname)
			continue;
		if (pathof(file, sizeof file, path, e->d_name) < 0)
			continue;
		if (isprivate(e->d_name)) {
			sweep(file);
			continue;
		}
		f = entry(d, e->d_name);
		if (f->state == Egone && findjob(f->job) == NULL)
			askentry(f, file);
	}
	d->listed = errno == 0 || errno == ENOENT;
	closedir(dir);
}

/* The directory d's entry for name, its exact spelling first, then whatever its case, the removed ones too with gone set. */
static Entry*
look(Entry *d, const char *name, int gone)
{
	Entry *e;

	for (e = d->sub; e != NULL; e = e->next)
		if ((gone || e->state != Egone) && strcmp(e->name, name) == 0)
			return e;
	for (e = d->sub; e != NULL; e = e->next)
		if ((gone || e->state != Egone) && watcomstricmp(e->name, name) == 0)
			return e;
	return NULL;
}

/*
 * The entry of the directory d a write of name changes: one that exists
 * keeps its spelling, as a file found whatever its case does, else
 * name's is taken.
 */
static Entry*
spell(Entry *d, const char *name)
{
	Entry *e;

	e = look(d, name, 0);
	if (e != NULL)
		return e;
	e = look(d, name, 1);
	if (e == NULL)
		return entry(d, name);
	copyname(e->name, name);
	return e;
}

/* The entry below d whose last job is num, or NULL. */
static Entry*
jobentry(Entry *d, uint64_t num)
{
	Entry *e, *f;

	for (e = d->sub; e != NULL; e = e->next) {
		if (e->job == num)
			return e;
		if (e->state == Edir && (f = jobentry(e, num)) != NULL)
			return f;
	}
	return NULL;
}

/* The entries below d freed, d to be read again. */
static void
freeview(Entry *d)
{
	Entry *e;

	while ((e = d->sub) != NULL) {
		d->sub = e->next;
		freeview(e);
		free(e->b);
		free(e);
	}
	d->listed = 0;
}

/* A file's bytes synced to the disk: 0, or -1. */
static int
syncfile(FILE *f)
{
#ifdef _WIN32
	return _commit(_fileno(f));
#else
	return fsync(fileno(f));
#endif
}

/*
 * from renamed over to at once: 0, or -1 with errno set, and on Windows
 * _doserrno to its error, as the C library sets them.
 */
static int
moveover(char *from, char *to)
{
#ifdef _WIN32
	unsigned long e;

	if (MoveFileExA(from, to, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
		return 0;
	e = GetLastError();
	_doserrno = e;
	switch (e) {
	case ERROR_FILE_NOT_FOUND:
	case ERROR_PATH_NOT_FOUND:
		errno = ENOENT;
		break;
	case ERROR_ACCESS_DENIED:
	case ERROR_SHARING_VIOLATION:
	case ERROR_LOCK_VIOLATION:
		errno = EACCES;
		break;
	case ERROR_DISK_FULL:
	case ERROR_HANDLE_DISK_FULL:
		errno = ENOSPC;
		break;
	case ERROR_WRITE_PROTECT:
		errno = EROFS;
		break;
	case ERROR_NOT_SAME_DEVICE:
		errno = EXDEV;
		break;
	default:
		errno = EIO;
		break;
	}
	return -1;
#else
	#ifdef __APPLE__
	/* rename over a case alias keeps the old spelling on case-insensitive APFS. */
	{
		char dir[Npath], name[Npath], *slash;
		DIR *d;
		struct dirent *entry;
		int alias;

		strcpy(dir, to);
		slash = strrchr(dir, '/');
		if (slash == NULL) {
			strcpy(name, dir);
			dir[0] = '.';
			dir[1] = '\0';
		} else {
			strcpy(name, slash + 1);
			*slash = '\0';
			if (dir[0] == '\0')
				strcpy(dir, "/");
		}
		alias = 0;
		if ((d = opendir(dir)) != NULL) {
			while ((entry = readdir(d)) != NULL)
				if (watcomstricmp(entry->d_name, name) == 0 && strcmp(entry->d_name, name) != 0) {
					alias = 1;
					break;
				}
			closedir(d);
		}
		if (alias && remove(to) != 0)
			return -1;
	}
	#endif
	return rename(from, to);
#endif
}

/*
 * Whether a failed open, rename or remove is tried again: on Windows,
 * where another program (an antivirus, the indexer) may hold the file,
 * for a second while it fails as such a file does, its sharing or lock
 * refused or, with denied set, its access denied.
 */
static int
again(int i, int denied)
{
#ifdef _WIN32
	unsigned long e;

	e = _doserrno;
	_doserrno = 0;
	if (i+1 < Tries && (e == ERROR_SHARING_VIOLATION || e == ERROR_LOCK_VIOLATION || (denied && e == ERROR_ACCESS_DENIED))) {
		Sleep(Pause);
		return 1;
	}
#endif
	USED(i);
	USED(denied);
	return 0;
}

/* from renamed over to, tried again where again says: 0, or an errno. */
static int
replace(char *from, char *to)
{
	int i, e;

	for (i = 0;; i++) {
		if (moveover(from, to) == 0)
			return 0;
		e = errno;
		if (!again(i, 1))
			return e;
	}
}

/* path removed, one already gone counting as removed: 0, or an errno. */
static int
removefile(char *path)
{
	int i, e;

	for (i = 0;; i++) {
		if (remove(path) == 0)
			return 0;
		e = errno;
		if (absent(path))
			return 0;
		if (!again(i, 1))
			return e;
	}
}

/* The host's file path dated t: 0, or -1 as utime gives it. */
static int
setdate(const char *path, time_t t)
{
	struct utimbuf u;

	u.actime = t;
	u.modtime = t;
	return utime(path, &u);
}

/* The host's file path, or the one it links to, in out, so that a write leaves the link in its place. */
static void
linkend(const char *path, char *out, size_t n)
{
#ifndef _WIN32
	char real[PATH_MAX];
	int use;

	use = realpath(path, real) != NULL && strlen(real) < n;
#ifdef __APPLE__
	if (use) {
		const char *actual, *wanted;
		struct stat st;

		actual = strrchr(real, '/');
		wanted = strrchr(path, '/');
		actual = actual != NULL ? actual + 1 : real;
		wanted = wanted != NULL ? wanted + 1 : path;
		if (strcmp(actual, wanted) != 0 && watcomstricmp(actual, wanted) == 0
		&& lstat(path, &st) == 0 && !S_ISLNK(st.st_mode))
			use = 0;
	}
#endif
	if (use)
		path = real;
#endif
	snprintf(out, n, "%s", path);
}

/*
 * A job's bytes written to a private name beside path, synced, dated as
 * the view dates them, and renamed over it, so that the file is the old
 * one or the new one whatever ends the program, a directory taken away
 * outside the game made again: 0, or an errno.
 */
static int
writeat(Job *j, char *path)
{
	char tmp[Npath];
	FILE *f;
	int i, e;

	if (privatename(tmp, sizeof tmp, path) < 0)
		return ENAMETOOLONG;
	for (i = 0; (f = fopen(tmp, "wb")) == NULL; i++) {
		e = errno;
		if (i == 0 && e == ENOENT)
			makeparents(tmp);
		else if (!again(i, 1))
			return e;
	}
	e = 0;
	if ((j->len > 0 && fwrite(j->b, 1, j->len, f) != j->len) || fflush(f) != 0 || syncfile(f) != 0)
		e = errno != 0 ? errno : EIO;
	if (fclose(f) != 0 && e == 0)
		e = errno != 0 ? errno : EIO;
	setdate(tmp, j->mtime);
	if (e == 0)
		e = replace(tmp, path);
	if (e != 0)
		remove(tmp);
	return e;
}

/* A job's bytes written where its file is or leads, a link to where nothing can be written replaced by the file: 0, or an errno. */
static int
writefile(Job *j)
{
	char end[Npath];
	int e;

	linkend(j->path, end, sizeof end);
	e = writeat(j, end);
	if ((e == EACCES || e == EPERM || e == EROFS) && strcmp(end, j->path) != 0)
		e = writeat(j, j->path);
	return e;
}

/* A piece of what is left of j's file read, its bytes dropped, and nothing left once the file ends. */
static void
warmpiece(Job *j)
{
	static uint8_t b[65536];
	size_t n, k;
	FILE *f;

	f = fopen(j->path, "rb");
	if (f == NULL || j->at > LONG_MAX || fseek(f, (long)j->at, SEEK_SET) != 0) {
		j->left = 0;
	} else {
		for (n = 0; n < Piece && j->left > 0; n += k) {
			k = j->left < sizeof b ? (size_t)j->left : sizeof b;
			if (fread(b, 1, k, f) != k) {
				j->left = 0;
				break;
			}
			j->left -= k;
		}
		j->at += n;
	}
	if (f != NULL)
		fclose(f);
}

static void
lock(void)
{
	if (hook != NULL)
		hook(Wlock);
}

static void
unlock(void)
{
	if (hook != NULL)
		hook(Wunlock);
}

/* Whether j waits for the write that holds its file's bytes. */
static int
held(Job *j)
{
	Job *k;

	k = findjob(j->after);
	return k != NULL && k->state != Jdone;
}

/* The next job to do: the first write or removal queued that waits for none, else the first file to warm, else NULL. */
static Job*
nextjob(void)
{
	Job *j, *w;

	w = NULL;
	for (j = jobs; j != NULL; j = j->next) {
		if (j->state != Jqueued)
			continue;
		if (j->op != Jwarm && !held(j))
			return j;
		if (j->op == Jwarm && w == NULL)
			w = j;
	}
	return w;
}

/*
 * Where job j stands once done with e, a failure's errno: a file with
 * bytes left to read is queued again until the writer is to end, and a
 * write or a removal that fails, printed once for each reason, is kept
 * to be tried again, but where a later job on its file makes it
 * needless.
 */
static void
settlejob(Job *j, int e)
{
	Job *k;

	if (j->op == Jwarm) {
		j->state = j->left > 0 && !ending ? Jqueued : Jdone;
		return;
	}
	for (k = j->next; k != NULL && (k->op == Jwarm || !samepath(k->path, j->path)); k = k->next)
		;
	if (e == 0 || k != NULL) {
		j->state = Jdone;
		return;
	}
	if (e != j->err)
		fprintf(stderr, "lba: %s %s: %s\n", j->op == Jwrite ? "writing" : "removing", j->name, strerror(e));
	j->err = e;
	j->state = Jfailed;
}

/* The next job done, the lock, held, given up while it runs: 0 with none to do. */
static int
onejob(void)
{
	Job *j;
	int e;

	j = nextjob();
	if (j == NULL)
		return 0;
	j->state = Jbusy;
	unlock();
	e = 0;
	if (j->op == Jwrite)
		e = writefile(j);
	else if (j->op == Jremove)
		e = removefile(j->path);
	else
		warmpiece(j);
	lock();
	settlejob(j, e);
	if (hook != NULL)
		hook(Wwake);
	return 1;
}

/* The writer woken for the jobs queued, the lock held, or without one, or once its loop ends, the jobs done. */
static void
wake(void)
{
	if (hook != NULL && !ending)
		hook(Wwake);
	else
		while (onejob())
			;
}

/*
 * The jobs done taken from the list, a file written going back to the
 * disk's in the view where its job is the last to name it.
 */
static void
reap(void)
{
	Job *j, *done, **l;
	Entry *e;

	done = NULL;
	lock();
	for (l = &jobs; (j = *l) != NULL;) {
		if (j->state == Jdone) {
			*l = j->next;
			j->next = done;
			done = j;
		} else
			l = &j->next;
	}
	unlock();
	while ((j = done) != NULL) {
		done = j->next;
		e = jobentry(&top, j->num);
		if (e != NULL && e->state == Ebytes) {
			free(e->b);
			e->b = NULL;
			e->state = Edisk;
		}
		free(j->b);
		free(j);
	}
}

/*
 * A job on the preferences' file rel, the view's entry e, the host's at
 * path: the entry's bytes, copied, to write, or the file to remove, once
 * the write after is done. An earlier job on the same file still to do
 * is dropped, which this one makes needless, what waited for it then
 * waiting as this one says, and the other failed ones are tried again.
 */
static void
queue(int op, Entry *e, const char *rel, const char *path, uint64_t after)
{
	Job *j, *k, *m, **l;

	j = malloc(sizeof *j);
	if (j == NULL)
		fatal("no memory for the preferences' files");
	memset(j, 0, sizeof *j);
	j->op = op;
	j->state = Jqueued;
	j->num = ++njob;
	j->after = after;
	snprintf(j->name, sizeof j->name, "%s", rel);
	snprintf(j->path, sizeof j->path, "%s", path);
	if (op == Jwrite) {
		j->b = copybytes(e->b, e->len);
		if (j->b == NULL)
			fatal("no memory for the preferences' files");
		j->len = e->len;
		j->mtime = e->mtime;
	}
	e->job = j->num;
	lock();
	for (l = &jobs; (k = *l) != NULL;) {
		if (k->state == Jfailed)
			k->state = Jqueued;
		if (k->op == Jwarm || k->state == Jdone || !samepath(k->path, j->path)) {
			l = &k->next;
			continue;
		}
		for (m = jobs; m != NULL; m = m->next)
			if (m->after == k->num)
				m->after = op == Jwrite ? j->num : after;
		if (k->state == Jqueued) {
			*l = k->next;
			free(k->b);
			free(k);
		} else
			l = &k->next;
	}
	*l = j;
	wake();
	unlock();
}

/* Whether the job j is still to be done, but one held by a write that failed. */
static int
todo(Job *j)
{
	Job *k;

	if (j == NULL || j->state == Jbusy)
		return j != NULL;
	k = findjob(j->after);
	return j->state == Jqueued && (k == NULL || k->state != Jfailed);
}

/* The writer waited for until it has done job num, or failed to. */
static void
waitjob(uint64_t num)
{
	lock();
	while (todo(findjob(num)))
		hook(Wwait);
	unlock();
}

/*
 * A job for the writer to read n bytes of the host's file path from its
 * byte at, 0 for all to its end: ahead of the others to read with
 * first, or after them, and none where the same is queued.
 */
static void
warm(const char *path, uint64_t at, uint64_t n, int first)
{
	Job *j, *k, **l;

	if (hook == NULL || ending || path[0] == '\0')
		return;
	j = malloc(sizeof *j);
	if (j == NULL)
		return;
	memset(j, 0, sizeof *j);
	j->op = Jwarm;
	j->state = Jqueued;
	j->num = ++njob;
	j->at = at;
	j->left = n != 0 ? n : UINT64_MAX;
	snprintf(j->path, sizeof j->path, "%s", path);
	lock();
	for (k = jobs; k != NULL; k = k->next)
		if (k->op == Jwarm && k->state == Jqueued && k->at == j->at && k->left == j->left && samepath(k->path, path))
			break;
	if (k != NULL) {
		free(j);
	} else {
		for (l = &jobs; *l != NULL; l = &(*l)->next)
			if (first && (*l)->op == Jwarm)
				break;
		j->next = *l;
		*l = j;
		wake();
	}
	unlock();
}

/*
 * warmfile: n bytes from at of the host's file path, 0 for all to its
 * end, which the game reads as it plays, read by the writer while it has
 * nothing to write, so that the page cache holds each part before the
 * game's thread asks for it. A read from a busy disk holds that thread
 * for 10 to 200 ms, which runs the sound's streams short. Without a
 * writer it returns at once.
 */
void
warmfile(const char *path, uint64_t at, uint64_t n)
{
	reap();
	warm(path, at, n, 1);
}

/*
 * The view read from the disk again, where every write and removal is
 * done, so that a search finds the files put in the preferences outside
 * the game. While one waits, the view has what the disk is still to get,
 * and where the host refuses to list them, it stays as it was.
 */
static void
refresh(void)
{
	Entry old;
	Job *j;

	reap();
	lock();
	for (j = jobs; j != NULL && j->op == Jwarm; j = j->next)
		;
	unlock();
	if (j != NULL)
		return;
	old = top;
	top.sub = NULL;
	listdir(&top, dirs.pref);
	if (top.listed) {
		freeview(&old);
	} else {
		freeview(&top);
		top = old;
	}
}

/*
 * setwriter: the writer's lock (Wlock and its kin), whose thread runs
 * writer, or NULL, every job then done at once. It is set before the
 * game's first file, and taken off after endwrites, the jobs that failed
 * dropped. The view is read again at its next use.
 */
void
setwriter(void (*fn)(int))
{
	Job *j;

	for (j = jobs; j != NULL; j = j->next)
		j->state = Jdone;
	reap();
	hook = fn;
	ending = 0;
	freeview(&top);
}

/* writer: the writer's thread, its jobs done until endwrites ends it, the writes and removals in their order before the files to warm. */
void
writer(void)
{
	lock();
	while (!ending)
		if (!onejob())
			hook(Wwait);
	unlock();
}

/* Whether the writer has a job in hand. */
static int
busy(void)
{
	Job *j;

	for (j = jobs; j != NULL && j->state != Jbusy; j = j->next)
		;
	return j != NULL;
}

/* stepwrite: the first job waiting done, for a test standing in for the writer's thread, which has one in hand at a time: 1 if one ran, else 0. */
int
stepwrite(void)
{
	int r;

	lock();
	r = !busy() && onejob();
	unlock();
	return r;
}

/* The files whose writes failed named in err with the last one's reason: 0 for none, else -1. */
static int
failures(char *err, int nerr)
{
	char names[256];
	Job *j;
	int e;

	names[0] = '\0';
	e = 0;
	for (j = jobs; j != NULL; j = j->next)
		if (j->op == Jwrite && j->state == Jfailed) {
			if (names[0] != '\0')
				strncat(names, ", ", sizeof names - strlen(names) - 1);
			strncat(names, j->name, sizeof names - strlen(names) - 1);
			e = j->err;
		}
	if (e == 0)
		return 0;
	snprintf(err, nerr, "%s not written in %s: %s", names, dirs.pref, strerror(e));
	return -1;
}

/*
 * endwrites: the writer's loop ended, after the job in hand or the piece
 * of a file it is at, the game's files still to read dropped, and the
 * writes and the removals left done on the caller's thread, those that
 * failed tried again: 0, or -1 for a write that fails still, the reason
 * in err. It is called again to try once more, and setwriter gives up.
 */
int
endwrites(char *err, int nerr)
{
	Job *j;

	lock();
	ending = 1;
	if (hook != NULL)
		hook(Wwake);
	while (busy())
		hook(Wwait);
	for (j = jobs; j != NULL; j = j->next) {
		if (j->op == Jwarm)
			j->state = Jdone;
		else if (j->state == Jfailed)
			j->state = Jqueued;
	}
	while (onejob())
		;
	unlock();
	return failures(err, nerr);
}

/* Append to path, a directory of len bytes, /name: 0, or -2 where path's n bytes cannot hold it, path then the directory. */
static int
append(char *path, size_t len, size_t n, const char *name)
{
	int k;

	k = snprintf(path + len, n - len, "/%s", name);
	if (k < 0 || (size_t)k >= n - len) {
		path[len] = '\0';
		return -2;
	}
	return 0;
}

/*
 * Whether the host's entry e is name and a last dot, whatever its case,
 * as ISO 9660 writes a name without an extension (CD_LBA.;1) and some
 * copies of a CD keep it on the host, where DOS and Windows read the
 * name without the dot.
 */
static int
dotted(const char *e, const char *name)
{
	size_t n;

	n = strlen(name);
	return strlen(e) == n + 1 && e[n] == '.' && watcomstrnicmp(e, name, n) == 0;
}

/*
 * The last part of path (name, from byte len on) spelled as the entry
 * found: Windows finds a name whatever its case, and MoveFileExA gives
 * a file it replaces the spelling it is asked for.
 */
static void
respell(char *path, size_t len, size_t n, const char *name)
{
#ifdef _WIN32
	WIN32_FIND_DATAA fd;
	HANDLE h;

	h = FindFirstFileA(path, &fd);
	if (h == INVALID_HANDLE_VALUE)
		return;
	FindClose(h);
	if (watcomstricmp(fd.cFileName, name) == 0)
		append(path, len, n, fd.cFileName);
#endif
	USED(path);
	USED(len);
	USED(n);
	USED(name);
}

/*
 * Append to path, a host's directory, the entry name names whatever its
 * case: the entry itself if it exists, one equal but for case if there
 * is one, else one with a last dot more (dotted), else name as it is. 0
 * if found, -1 if not, -2 where path's n bytes cannot hold it.
 */
static int
addpart(char *path, size_t n, const char *name)
{
	char dot[Nname];
	DIR *d;
	struct dirent *e;
	size_t len;
	int r;

	len = strlen(path);
	if (append(path, len, n, name) < 0)
		return -2;
	if (exists(path)) {
		respell(path, len, n, name);
		return 0;
	}
	path[len] = '\0';
	r = -1;
	dot[0] = '\0';
	d = opendir(path);
	if (d != NULL) {
		while ((e = readdir(d)) != NULL) {
			if (watcomstricmp(e->d_name, name) == 0) {
				r = append(path, len, n, e->d_name);
				break;
			}
			if (dot[0] == '\0' && dotted(e->d_name, name))
				snprintf(dot, sizeof dot, "%s", e->d_name);
		}
		closedir(d);
	}
	if (r == -1 && dot[0] != '\0')
		r = append(path, len, n, dot);
	if (r == -1)
		append(path, len, n, name);
	return r;
}

/*
 * findhost: the host's path in out of rel under dir, each part found
 * whatever its case: 0 if it exists, else -1, out holding the path it
 * would have, or nothing for a path its n bytes cannot hold, so that it
 * names no other file.
 */
int
findhost(const char *dir, const char *rel, char *out, int n)
{
	char buf[Npath], *p, *q;
	int r;

	out[0] = '\0';
	if (strlen(dir) >= (size_t)n || strlen(rel) >= sizeof buf)
		return -1;
	snprintf(out, n, "%s", dir);
	snprintf(buf, sizeof buf, "%s", rel);
	r = 0;
	for (p = buf; p != NULL && *p != '\0'; p = q) {
		q = strchr(p, '/');
		if (q != NULL)
			*q++ = '\0';
		if (*p == '\0')
			continue;
		r = addpart(out, n, p);
		if (r == -2) {
			out[0] = '\0';
			return -1;
		}
	}
	return r;
}

/* setpref: the preferences, where everything written goes, read again at their next use, the binds cleared, each one's image closed. */
void
setpref(char *pref)
{
	Bind *b;

	if (strlen(pref) >= sizeof dirs.pref)
		fatal("%s: too long a path", pref);
	snprintf(dirs.pref, sizeof dirs.pref, "%s", pref);
	for (b = dirs.bind; b < dirs.bind + dirs.nbind; b++)
		if (b->img != NULL)
			imageclose(b->img);
	dirs.nbind = 0;
	freeview(&top);
	writable = 0;
}

/*
 * setdirs: the preferences, the game's directories, ngame of them,
 * bound at the top in turn, and the CDs' roots, ncd of them, each a
 * directory or a CD's image, bound at the CD's drive's in turn.
 */
void
setdirs(char *pref, char **game, int ngame, char **cd, int ncd)
{
	char err[256];
	int i;

	setpref(pref);
	for (i = 0; i < ngame; i++)
		if (bindpath(0, "", game[i], err, sizeof err) < 0)
			fatal("%s: %s", game[i], err);
	bindcds(cd, ncd);
}

/* bindcds: the ncd CDs of cd, each a directory or a CD's image, bound in turn at the CD's drive's root. */
void
bindcds(char **cd, int ncd)
{
	char err[256];
	int i;

	for (i = 0; i < ncd; i++)
		if (bindpath(1, "", cd[i], err, sizeof err) < 0)
			fatal("%s: %s", cd[i], err);
}

/* The next bind, at path on the CD's drive with cd set, of dir: it, or NULL with the reason in err. */
static Bind*
newbind(int cd, char *path, char *dir, char *err, int nerr)
{
	Bind *b;
	char *p;
	int n, m;

	if (dirs.nbind == Nbind) {
		snprintf(err, nerr, "more than %d binds", Nbind);
		return NULL;
	}
	b = &dirs.bind[dirs.nbind];
	memset(b, 0, sizeof *b);
	n = snprintf(b->path, sizeof b->path, "%s", path);
	m = snprintf(b->dir, sizeof b->dir, "%s", dir);
	if (n < 0 || n >= (int)sizeof b->path || m < 0 || m >= (int)sizeof b->dir) {
		snprintf(err, nerr, "too long a path");
		return NULL;
	}
	for (p = b->path; *p != '\0'; p++)
		if (*p == '\\')
			*p = '/';
	b->cd = cd;
	return b;
}

/*
 * bindpath binds dir at path, a game path on the CD's drive with cd
 * set, "" for the top: the files below path are read from dir after the
 * binds made before. On the CD's drive a file is a CD's image, read as
 * the CD. 0, or -1 with the reason in err.
 */
int
bindpath(int cd, char *path, char *dir, char *err, int nerr)
{
	Bind *b;

	if ((b = newbind(cd, path, dir, err, nerr)) == NULL)
		return -1;
	if (cd && isfile(dir)) {
		b->img = imageopen(dir, err, nerr);
		if (b->img == NULL)
			return -1;
	}
	dirs.nbind++;
	return 0;
}

/* bindimage binds the directory in of the CD's image at image at path, as bindpath binds a directory: 0, or -1 with the reason in err. */
int
bindimage(int cd, char *path, char *image, char *in, char *err, int nerr)
{
	Bind *b;

	if ((b = newbind(cd, path, image, err, nerr)) == NULL)
		return -1;
	if (snprintf(b->in, sizeof b->in, "%s", in) >= (int)sizeof b->in) {
		snprintf(err, nerr, "too long a path");
		return -1;
	}
	b->img = imageopen(image, err, nerr);
	if (b->img == NULL)
		return -1;
	if (!imagedir(b->img, b->in)) {
		imageclose(b->img);
		snprintf(err, nerr, "%s: no such directory", in);
		return -1;
	}
	dirs.nbind++;
	return 0;
}

/* bindfile binds the host's file at path, which names it: 0, or -1 with the reason in err. */
int
bindfile(int cd, char *path, char *file, char *err, int nerr)
{
	Bind *b;

	if ((b = newbind(cd, path, file, err, nerr)) == NULL)
		return -1;
	b->file = 1;
	dirs.nbind++;
	return 0;
}

/* bindtext binds text, which the caller keeps, at path, which names it: 0, or -1 with the reason in err. */
int
bindtext(int cd, char *path, const char *text, char *err, int nerr)
{
	Bind *b;

	if ((b = newbind(cd, path, "", err, nerr)) == NULL)
		return -1;
	b->file = 1;
	b->text = text;
	dirs.nbind++;
	return 0;
}

/*
 * The program's directory, sdl.c's, whose configuration file
 * bindconfig binds after the game's: 0, or -1 for one too long for the
 * port's paths, the directory before kept.
 */
int
setprogdir(const char *dir)
{
	if (strlen(dir) >= sizeof dirs.prog)
		return -1;
	snprintf(dirs.prog, sizeof dirs.prog, "%s", dir);
	return 0;
}

/*
 * bindconfig binds the configuration file name after the binds made
 * before it: the file of that name in the program's directory
 * (setprogdir), found whatever its case, then text, the program's own
 * of it, where text is set.
 */
void
bindconfig(char *name, const char *text)
{
	char path[Npath], err[256];

	if (dirs.prog[0] != '\0' && findhost(dirs.prog, name, path, sizeof path) == 0 && !isdir(path)
	&& bindfile(0, name, path, err, sizeof err) < 0)
		fatal("%s: %s", path, err);
	if (text != NULL && bindtext(0, name, text, err, sizeof err) < 0)
		fatal("%s: %s", name, err);
}

/*
 * A path folded as DOS folds one, into out: its parts separated by /,
 * the empty ones and . dropped, each .. taking the part before it away,
 * the root staying the root. 0, or -1 where out's n bytes cannot hold it.
 */
static int
fold(const char *path, char *out, size_t n)
{
	const char *p, *q;
	char *s;
	size_t len, k;

	out[0] = '\0';
	len = 0;
	for (p = path; p != NULL; p = q) {
		q = strpbrk(p, "\\/");
		k = q != NULL ? (size_t)(q - p) : strlen(p);
		if (q != NULL)
			q++;
		if (k == 0 || (k == 1 && p[0] == '.'))
			continue;
		if (k == 2 && p[0] == '.' && p[1] == '.') {
			s = strrchr(out, '/');
			len = s != NULL ? (size_t)(s - out) : 0;
			out[len] = '\0';
			continue;
		}
		if (len + k + 2 > n) {
			out[0] = '\0';
			return -1;
		}
		if (len > 0)
			out[len++] = '/';
		memcpy(out + len, p, k);
		len += k;
		out[len] = '\0';
	}
	return 0;
}

/*
 * Where a game path lies, a W value, rel getting it below there, folded.
 * A relative path is the game's, and so is one on a drive but the CD's.
 */
static int
where(const char *path, char *rel, size_t n)
{
	int w;

	w = Wgame;
	if (path[0] != '\0' && path[1] == ':') {
		if (toupper((unsigned char)path[0]) == Cddrive)
			w = Wcd;
		path += 2;
	}
	return fold(path, rel, n) == 0 ? w : Wnone;
}

/*
 * Whether a game path names a file of the preferences: rel gets its
 * path, each part of which a host's file name holds.
 */
static int
ispref(const char *path, char *rel, size_t n)
{
	const char *p;
	size_t k;

	if (where(path, rel, n) != Wgame || rel[0] == '\0')
		return 0;
	for (p = rel; *p != '\0'; p += k + (p[k] == '/')) {
		k = strcspn(p, "/");
		if (k >= Nname)
			return 0;
	}
	return 1;
}

/*
 * The directory name made in the view's directory d and on the host at
 * path, once a file's removal there is done, or taken as the host has it,
 * to be read at its first use: its entry, or NULL.
 */
static Entry*
newdir(Entry *d, const char *name, const char *path)
{
	Entry *e;
	int made;

	e = spell(d, name);
	waitjob(e->job);
	made = makedir(path) == 0;
	if (!made && !isdir(path))
		return NULL;
	e->state = Edir;
	e->len = 0;
	e->mtime = time(NULL);
	e->listed = made;
	return e;
}

/*
 * The host's path in out of rel in the preferences, from the view, the
 * writer's jobs done taken back first: each part as its entry spells it,
 * else as it is, each directory read at its first use, an entry of
 * Unknown bytes asked of the host again, and with make each directory
 * leading to rel made and kept, below those the host lists.
 * *d gets the view's directory that holds rel's last part and *e that
 * part's entry, each NULL where the view lacks it, the preferences' own
 * directory being rel "". 0 if the file exists, else -1, out holding the
 * path it would have, or nothing for a path its n bytes cannot hold.
 */
static int
walk(const char *rel, char *out, int n, int make, Entry **d, Entry **e)
{
	char buf[Npath], *p, *q;
	Entry *dir, *f;

	*d = NULL;
	*e = NULL;
	out[0] = '\0';
	if (strlen(dirs.pref) >= (size_t)n || strlen(rel) >= sizeof buf)
		return -1;
	reap();
	if (!top.listed)
		listdir(&top, dirs.pref);
	snprintf(out, n, "%s", dirs.pref);
	snprintf(buf, sizeof buf, "%s", rel);
	dir = &top;
	f = &top;
	for (p = buf; p != NULL && *p != '\0'; p = q) {
		q = strchr(p, '/');
		if (q != NULL)
			*q++ = '\0';
		*d = dir;
		f = dir != NULL ? look(dir, p, 0) : NULL;
		if (append(out, strlen(out), n, f != NULL ? f->name : p) < 0) {
			out[0] = '\0';
			*d = NULL;
			return -1;
		}
		if (f != NULL && f->state == Edisk && f->len == Unknown)
			askentry(f, out);
		if (f == NULL && dir != NULL && dir->listed && make && q != NULL)
			f = newdir(dir, p, out);
		if (f != NULL && f->state == Edir && !f->listed)
			listdir(f, out);
		dir = f != NULL && f->state == Edir ? f : NULL;
	}
	*e = f;
	return f != NULL ? 0 : -1;
}

/*
 * freshen: whether the preferences say if they hold the game path's
 * file, so that a change to it is made in that one, their directory read
 * again where the view lacks it, as it may have been put there outside
 * the game since, and made where it is missing. 0 with a line saying so
 * where the host refuses to list them.
 */
int32_t
freshen(char *path)
{
	char rel[Npath], out[Npath], err[Npath+256];
	Entry *d, *e;

	if (!ispref(path, rel, sizeof rel))
		return 1;
	prefready(err, sizeof err);
	if (walk(rel, out, sizeof out, 0, &d, &e) == 0)
		return 1;
	if (d == NULL)
		return top.listed;
	*strrchr(out, '/') = '\0';
	listdir(d, out);
	if (!d->listed)
		fprintf(stderr, "lba: %s: its directory cannot be read\n", rel);
	return d->listed;
}

/* The rest of rel below path, a bind's, compared whatever its case: NULL if rel lies outside it. */
static const char*
below(const char *path, const char *rel)
{
	size_t n;

	n = strlen(path);
	if (n == 0)
		return rel;
	if (watcomstrnicmp(rel, path, n) != 0)
		return NULL;
	if (rel[n] == '/')
		return rel + n + 1;
	if (rel[n] == '\0')
		return rel + n;
	return NULL;
}

/* The image's path of r, below b, a bind of an image's directory, into out: 0, or -1 where its n bytes cannot hold it. */
static int
imagepath(Bind *b, const char *r, char *out, int n)
{
	int k;

	if (b->in[0] == '\0' || r[0] == '\0')
		k = snprintf(out, n, "%s%s", b->in, r);
	else
		k = snprintf(out, n, "%s/%s", b->in, r);
	return k >= 0 && k < n ? 0 : -1;
}

/* Whether rel, below the bind b, is a sound of its image (imagesound), where it lies into p: 0 if so. */
static int
soundat(Bind *b, const char *rel, Place *p)
{
	char in[Npath];

	p->kind = Hsound;
	p->img = b->img;
	if (b->img == NULL || imagepath(b, rel, in, sizeof in) < 0)
		return -1;
	return imagesound(b->img, in, &p->track, &p->first, &p->frames);
}

/* What the host has at p's path, a file and its size or a directory, into p: 0, or -1 for neither, errno saying why. */
static int
hostplace(Place *p)
{
	struct stat st;

	if (stat(p->path, &st) < 0)
		return -1;
	p->kind = S_ISDIR(st.st_mode) ? Hdir : Hdisk;
	p->size = (uint32_t)st.st_size;
	if (S_ISDIR(st.st_mode) || S_ISREG(st.st_mode))
		return 0;
	errno = ENOENT;
	return -1;
}

/* The file or the directory rel below the bind b, where it lies into p: 0 if b holds it. */
static int
fileat(Bind *b, const char *rel, Place *p)
{
	char in[Npath];

	p->img = b->img;
	if (b->text != NULL) {
		p->kind = Hmem;
		p->b = (const uint8_t*)b->text;
		p->size = (uint32_t)strlen(b->text);
		return 0;
	}
	if (b->file) {
		snprintf(p->path, sizeof p->path, "%s", b->dir);
		return hostplace(p);
	}
	if (b->img == NULL)
		return findhost(b->dir, rel, p->path, sizeof p->path) == 0 ? hostplace(p) : -1;
	if (imagepath(b, rel, in, sizeof in) < 0)
		return -1;
	p->kind = Himage;
	if (imagefile(b->img, in, &p->start, &p->size) == 0)
		return 0;
	p->kind = Hdir;
	return imagedir(b->img, in) ? 0 : -1;
}

/* Where rel lies in the first bind, on the CD's drive with cd set, that holds it: 0 if found. */
static int
locate(int cd, const char *rel, Place *p)
{
	const char *r;
	Bind *b;

	for (b = dirs.bind; b < dirs.bind + dirs.nbind; b++) {
		if (b->cd != cd || (r = below(b->path, rel)) == NULL || (b->file && r[0] != '\0'))
			continue;
		if (soundat(b, r, p) == 0 || fileat(b, r, p) == 0)
			return 0;
	}
	return -1;
}

/*
 * Where rel lies in the preferences, as the view holds it, a file the
 * disk lost since it was listed gone from there too, and one the host
 * keeps from us still there, its open refused: 0 if found. The bytes p
 * then points at are the view's until its next lookup.
 */
static int
inpref(const char *rel, Place *p)
{
	Entry *d, *e;

	if (walk(rel, p->path, sizeof p->path, 0, &d, &e) < 0)
		return -1;
	if (e->state == Edir) {
		p->kind = Hdir;
	} else if (e->state == Ebytes) {
		p->kind = Hmem;
		p->b = e->b;
		p->size = e->len;
	} else if (hostplace(p) == 0) {
		if (p->kind == Hdir) {
			e->state = Egone;
			return -1;
		}
	} else if (absent(p->path)) {
		e->state = Egone;
		return -1;
	} else {
		p->kind = Hdisk;
		p->size = e->len;
	}
	return 0;
}

/* Where rel lies in the preferences or the first bind of the game's that holds it: 0 if found. */
static int
ingame(const char *rel, Place *p)
{
	return inpref(rel, p) == 0 ? 0 : locate(0, rel, p);
}

/* Where a game path's file lies to read it: 0 if it exists. */
static int
readplace(const char *path, Place *p)
{
	char rel[Npath];

	switch (where(path, rel, sizeof rel)) {
	case Wgame:
		return ingame(rel, p);
	case Wcd:
		return locate(1, rel, p);
	default:
		return -1;
	}
}

/* n bytes from at of the file where p lies, 0 for all to its end, read ahead by the writer. */
static void
warmplace(Place *p, uint32_t at, uint32_t n)
{
	const char *path;
	uint64_t from, span;

	from = at;
	span = n;
	switch (p->kind) {
	case Hdisk:
		path = p->path;
		break;
	case Himage:
		if (at > p->size)
			at = p->size;
		if (n == 0 || n > p->size - at)
			n = p->size - at;
		path = imagewhere(p->img, p->start, at, n, &from, &span);
		break;
	default:
		return;
	}
	if (path != NULL)
		warmfile(path, from, span);
}

/*
 * The files of the host's directory dir for the writer to read once: the
 * data files whole, or with heads the first bytes of those the game
 * reads as they play.
 */
static void
warmdir(const char *dir, int heads)
{
	char path[Npath];
	struct dirent *e;
	struct stat st;
	DIR *d;

	d = opendir(dir);
	if (d == NULL)
		return;
	while ((e = readdir(d)) != NULL) {
		if (!(heads ? ends(e->d_name, streamed, nelem(streamed)) : ends(e->d_name, warmed, nelem(warmed)))
		|| pathof(path, sizeof path, dir, e->d_name) < 0)
			continue;
		if (stat(path, &st) == 0 && S_ISREG(st.st_mode))
			warm(path, 0, heads ? Head : 0, 0);
	}
	closedir(d);
}

/*
 * warmgame: the game's files of the host's directories queued for the
 * writer to read once while it has nothing to write, so that the page
 * cache holds them before the game asks (warmfile): the data files of
 * each directory bound at the game's top, then the heads of those it
 * reads as they play, the CD's directories' too, which warmfile's whole
 * follow as they open. Without a writer it returns at once.
 */
void
warmgame(void)
{
	char path[Npath];
	size_t i;
	Bind *b;
	int heads;

	if (hook == NULL)
		return;
	for (heads = 0; heads < 2; heads++)
		for (b = dirs.bind; b < dirs.bind + dirs.nbind; b++) {
			if (b->img != NULL || b->file)
				continue;
			if (b->cd) {
				if (heads)
					warmdir(b->dir, heads);
				continue;
			}
			if (b->path[0] != '\0')
				continue;
			for (i = 0; i < nelem(within); i++)
				if (findhost(b->dir, within[i], path, sizeof path) == 0)
					warmdir(path, heads);
		}
}

/*
 * prefready: whether the preferences take files, their directory made
 * where it is missing and a private file made there and removed: 0, or
 * -1 with the reason in err. Asked again until they do, and once their
 * directory is gone.
 */
int
prefready(char *err, int nerr)
{
	char probe[Npath], path[Npath];
	FILE *f;

	if (writable && isdir(dirs.pref))
		return 0;
	writable = 0;
	if (pathof(probe, sizeof probe, dirs.pref, "probe") < 0 || privatename(path, sizeof path, probe) < 0) {
		snprintf(err, nerr, "%s: %s", dirs.pref, strerror(ENAMETOOLONG));
		return -1;
	}
	makeparents(path);
	f = fopen(path, "wb");
	if (f == NULL) {
		snprintf(err, nerr, "%s: %s", dirs.pref, strerror(errno));
		return -1;
	}
	fclose(f);
	remove(path);
	writable = 1;
	return 0;
}

/*
 * Whether the preferences' path rel can take a file: a file's or a free
 * name, whose private name the host holds too, the directories leading
 * to it made, in preferences that take files, else a line saying why.
 */
static int
canwrite(const char *rel)
{
	char path[Npath], tmp[Npath], err[Npath+256];
	Entry *d, *e;

	if (prefready(err, sizeof err) < 0) {
		fprintf(stderr, "lba: %s\n", err);
		return 0;
	}
	walk(rel, path, sizeof path, 1, &d, &e);
	if (d == NULL || !d->listed) {
		fprintf(stderr, "lba: writing %s: its directory cannot be made or read\n", rel);
		return 0;
	}
	return (e == NULL || e->state != Edir)
		&& strlen(lastpart(rel)) <= Nsave && privatename(tmp, sizeof tmp, path) == 0;
}

/*
 * The preferences' file rel given the bytes b, which the view takes,
 * dated mtime, and the job that writes them: its number, or 0 where no
 * directory can hold rel.
 */
static uint64_t
commit(const char *rel, uint8_t *b, uint32_t len, time_t mtime)
{
	char path[Npath];
	Entry *d, *e;

	walk(rel, path, sizeof path, 1, &d, &e);
	if (d == NULL) {
		fprintf(stderr, "lba: writing %s: no directory for it\n", rel);
		free(b);
		return 0;
	}
	e = spell(d, lastpart(rel));
	free(e->b);
	e->state = Ebytes;
	e->b = b;
	e->len = len;
	e->mtime = mtime;
	queue(Jwrite, e, rel, path, 0);
	return e->job;
}

/*
 * The host's file at path opened to read in f: 0, or -1. One another
 * program holds is waited for, a second at most until a file opens, as
 * the game may open its settings anew for each key.
 */
static int
opendisk(File *f, const char *path)
{
	static int tries;
	long n;

	while ((f->f = fopen(path, "rb")) == NULL) {
		if (!again(tries, 0))
			return -1;
		tries++;
	}
	tries = 0;
	if (fseek(f->f, 0, SEEK_END) != 0 || (n = ftell(f->f)) < 0 || n > INT32_MAX || fseek(f->f, 0, SEEK_SET) != 0) {
		fclose(f->f);
		return -1;
	}
	f->len = (uint32_t)n;
	return 0;
}

/* The file where p lies opened to read in f, one closed: 0, or -1, f closed still. */
static int
openplace(File *f, const Place *p)
{
	int r;

	memset(f, 0, sizeof *f);
	r = 0;
	switch (p->kind) {
	case Hdisk:
		r = opendisk(f, p->path);
		break;
	case Hmem:
		f->b = copybytes(p->b, p->size);
		f->len = p->size;
		r = f->b != NULL ? 0 : -1;
		break;
	case Himage:
		f->img = p->img;
		f->start = p->start;
		f->len = p->size;
		break;
	default:
		errno = EACCES;
		r = -1;
		break;
	}
	if (r < 0)
		return -1;
	f->kind = p->kind;
	f->rd = 1;
	return 0;
}

/* n bytes of f from its place on into buf: the count read, short only at its end or where the disk or the image fails. */
static uint32_t
readfile(File *f, uint8_t *buf, uint32_t n)
{
	if (!f->rd || f->pos >= f->len)
		return 0;
	if (n > f->len - f->pos)
		n = f->len - f->pos;
	switch (f->kind) {
	case Hdisk:
		n = (uint32_t)fread(buf, 1, n, f->f);
		break;
	case Hmem:
		memcpy(buf, f->b + f->pos, n);
		break;
	case Himage:
		n = imageread(f->img, f->start, f->pos, buf, n);
		break;
	default:
		n = 0;
		break;
	}
	f->pos += n;
	return n;
}

/* Room in f's bytes for end of them: 0, or -1 if memory is short. */
static int
grow(File *f, uint32_t end)
{
	uint8_t *b;
	uint32_t room;

	if (end <= f->room && f->b != NULL)
		return 0;
	room = f->room > 0 ? f->room : 4096;
	while (room < end)
		room = room > Maxfile/2 ? Maxfile : 2*room;
	b = realloc(f->b, room);
	if (b == NULL)
		return -1;
	f->b = b;
	f->room = room;
	return 0;
}

/* n bytes of buf put in f, a file of the preferences in memory, at its place, zeros between its end and there: 0, or -1 past Maxfile. */
static int
putbytes(File *f, const uint8_t *buf, uint32_t n)
{
	uint64_t end;

	if (n == 0)
		return 0;
	end = (uint64_t)f->pos + n;
	if (end > Maxfile || grow(f, (uint32_t)end) < 0)
		return -1;
	if (f->pos > f->len)
		memset(f->b + f->len, 0, f->pos - f->len);
	memcpy(f->b + f->pos, buf, n);
	f->pos = (uint32_t)end;
	if (f->len < f->pos)
		f->len = f->pos;
	f->changed = 1;
	return 0;
}

/* f's place put off bytes from its start, from its place or from its end, as whence says: the place, or -1. */
static int32_t
seekfile(File *f, int64_t off, int whence)
{
	if (whence == SEEK_CUR)
		off += f->pos;
	else if (whence == SEEK_END)
		off += f->len;
	else if (whence != SEEK_SET)
		return -1;
	if (off < 0 || off > INT32_MAX || (f->kind == Hdisk && fseek(f->f, (long)off, SEEK_SET) != 0))
		return -1;
	f->pos = (uint32_t)off;
	return (int32_t)off;
}

/* f closed, one written given to the view and to the writer. */
static void
closefile(File *f)
{
	if (f->kind == Hdisk) {
		fclose(f->f);
	} else if (f->changed) {
		commit(f->name, f->b, f->len, time(NULL));
		f->b = NULL;
	}
	free(f->b);
	memset(f, 0, sizeof *f);
}

/* The bytes of the file where p lies, whole, in memory, and their count: NULL on an error. */
static uint8_t*
placebytes(const Place *p, uint32_t *len)
{
	uint8_t *b;
	File f;

	if (openplace(&f, p) < 0)
		return NULL;
	b = NULL;
	if (f.len <= Maxfile) {
		b = malloc(f.len > 0 ? f.len : 1);
		if (b != NULL && readfile(&f, b, f.len) != f.len) {
			free(b);
			b = NULL;
		}
	}
	*len = f.len;
	closefile(&f);
	return b;
}

/*
 * The bytes of the game's file rel, to be read and written, into *b: the
 * preferences', or the game's, with *changed set so that the preferences
 * get those even if left as they are. 0, or an errno, ENOENT for no file.
 */
static int
prefbytes(const char *rel, uint8_t **b, uint32_t *len, int *changed)
{
	Place p;

	*changed = 0;
	if (inpref(rel, &p) < 0) {
		*changed = 1;
		if (locate(0, rel, &p) < 0)
			return ENOENT;
	}
	*b = placebytes(&p, len);
	return *b != NULL ? 0 : EIO;
}

/* A closed handle's file, or NULL with every one open. */
static File*
freefile(void)
{
	File *f;

	for (f = files; f < files + Nfile; f++)
		if (f->kind == Hfree)
			return f;
	errno = EMFILE;
	return NULL;
}

/* A game path's file opened to read, one the game reads as it plays read ahead: NULL where it cannot be, errno saying why. */
static File*
openread(const char *name)
{
	Place p;
	File *f;

	if (readplace(name, &p) < 0) {
		errno = ENOENT;
		return NULL;
	}
	f = freefile();
	if (f == NULL || openplace(f, &p) < 0)
		return NULL;
	snprintf(f->name, sizeof f->name, "%s", name);
	if (ends(name, opened, nelem(opened)))
		warmplace(&p, 0, 0);
	return f;
}

/*
 * A file of the preferences opened in memory, written whole at its
 * close: empty, or with both set holding the game's bytes, to be read
 * and written, one the game lacks made where make is set. NULL where it
 * cannot be, errno saying why.
 */
static File*
openwrite(const char *name, int both, int make)
{
	char rel[Npath];
	uint8_t *b;
	uint32_t len;
	int e, changed;
	File *f;

	if (!ispref(name, rel, sizeof rel) || !canwrite(rel)) {
		errno = EACCES;
		return NULL;
	}
	f = freefile();
	if (f == NULL)
		return NULL;
	b = NULL;
	len = 0;
	changed = 1;
	e = both ? prefbytes(rel, &b, &len, &changed) : 0;
	if (e != 0 && (e != ENOENT || !make)) {
		errno = e;
		return NULL;
	}
	f->kind = Hmem;
	f->b = b;
	f->room = len;
	f->len = len;
	f->rd = both;
	f->wr = 1;
	f->changed = changed;
	snprintf(f->name, sizeof f->name, "%s", rel);
	return f;
}

/* The handle of f, or 0 for none. */
static int32_t
handle(File *f)
{
	return f != NULL ? Hbase + (int32_t)(f - files) : 0;
}

/* The file open at handle h, or NULL. */
static File*
file(int32_t h)
{
	if (h < Hbase || h >= Hbase+Nfile || files[h-Hbase].kind == Hfree)
		return NULL;
	return &files[h-Hbase];
}

/* The preferences' file rel dated now, in the view and on the disk: 0, or -1 where they lack it. */
static int
datefile(const char *rel)
{
	char path[Npath];
	Entry *d, *e;

	if (walk(rel, path, sizeof path, 0, &d, &e) < 0 || e->state == Edir)
		return -1;
	e->mtime = time(NULL);
	return e->state == Edisk ? setdate(path, e->mtime) : 0;
}

/*
 * renamefile: a file of the preferences renamed over another, 1 if it
 * was, 0 where either name lies outside them. Its bytes move in the view
 * at once, the writer getting them whole as the target, then the
 * source's removal, which waits for that write.
 */
int32_t
renamefile(char *from, char *to)
{
	char f[Npath], t[Npath], rf[Npath], rt[Npath];
	uint8_t *b;
	uint32_t len;
	uint64_t job;
	Entry *sd, *s, *dd, *d;
	Place p;

	if (!ispref(from, rf, sizeof rf) || !ispref(to, rt, sizeof rt) || inpref(rf, &p) < 0 || p.kind == Hdir || !canwrite(rt))
		return 0;
	walk(rf, f, sizeof f, 0, &sd, &s);
	walk(rt, t, sizeof t, 0, &dd, &d);
	if (s == d)
		return 1;
	if (inpref(rf, &p) < 0 || (b = placebytes(&p, &len)) == NULL || (job = commit(rt, b, len, s->mtime)) == 0)
		return 0;
	free(s->b);
	s->b = NULL;
	s->state = Egone;
	queue(Jremove, s, rf, f, job);
	return 1;
}

/* Delete removes the preferences' file only, in the view at once and on the disk by a job: 1 if it did, 0 for a name outside them. */
int32_t
Delete(char *name)
{
	char path[Npath], rel[Npath];
	Entry *d, *e;

	if (!ispref(name, rel, sizeof rel) || walk(rel, path, sizeof path, 0, &d, &e) < 0 || e->state == Edir)
		return 0;
	free(e->b);
	e->b = NULL;
	e->state = Egone;
	queue(Jremove, e, rel, path, 0);
	return 1;
}

/*
 * GetHDFreeSize is func.asm's, DOS's free space on the current drive:
 * as much as the voices the game copies from the CD could want, the
 * same for every run, so that a replay takes the same path, and not so
 * much that the game's sums overflow.
 */
int32_t
GetHDFreeSize(void)
{
	return 512 << 20;
}

/* The host's path to read a game path from: 0 if the file exists there, outside a CD's image and the port's text. */
int
readpath(char *path, char *out, int n)
{
	char rel[Npath];
	Entry *d, *e;
	Place p;
	int k;

	out[0] = '\0';
	/* a file's bytes still on their way: its path waits for them */
	if (ispref(path, rel, sizeof rel) && walk(rel, out, n, 0, &d, &e) == 0 && e->state == Ebytes)
		waitjob(e->job);
	if (readplace(path, &p) < 0 || p.kind != Hdisk)
		return -1;
	k = snprintf(out, n, "%s", p.path);
	return k >= 0 && k < n ? 0 : -1;
}

/* havefile: whether a game path names a file the game can read, on the host or in a CD's image. */
int
havefile(char *path)
{
	Place p;

	return readplace(path, &p) == 0 && p.kind != Hdir;
}

/* havecd: whether the CD's drive has a bind, a directory or a CD's image. */
int
havecd(void)
{
	Bind *b;

	for (b = dirs.bind; b < dirs.bind + dirs.nbind; b++)
		if (b->cd)
			return 1;
	return 0;
}

/* cdimagefile: whether a CD path names a file of a CD's image, the image, the file's first sector and its bytes into *img, *start and *size. */
int
cdimagefile(char *path, Image **img, uint32_t *start, uint32_t *size)
{
	Place p;

	if (readplace(path, &p) < 0 || p.kind != Himage)
		return 0;
	*img = p.img;
	*start = p.start;
	*size = p.size;
	return 1;
}

/*
 * cdtrack: the sound of a CD's image a CD path names (imagesound), the
 * image into *img, its audio track's number into *num, the track's frame
 * it starts at into *first and its frames into *n: 0, or -1 for none.
 */
int
cdtrack(char *path, Image **img, int32_t *num, uint32_t *first, uint32_t *n)
{
	Place p;

	if (readplace(path, &p) < 0 || p.kind != Hsound)
		return -1;
	*img = p.img;
	*num = p.track;
	*first = p.first;
	*n = p.frames;
	return 0;
}

/* OpenRead is files.c's OpenRead: 0 if the file cannot be opened. */
int32_t
OpenRead(char *name)
{
	return handle(openread(name));
}

/* OpenWrite is files.c's OpenWrite: 0 for a name the preferences cannot take. */
int32_t
OpenWrite(char *name)
{
	return handle(openwrite(name, 0, 1));
}

/* OpenReadWrite is files.c's OpenReadWrite: 0 for a file the game lacks too. */
int32_t
OpenReadWrite(char *name)
{
	return handle(openwrite(name, 1, 0));
}

/* Read is files.c's Read: a length of -1 reads to the end, as 16 Mb did. */
uint32_t
Read(int32_t h, void *buf, uint32_t n)
{
	File *f;

	f = file(h);
	if (f == NULL)
		return 0;
	return readfile(f, buf, n == UINT32_MAX ? 16000000 : n);
}

/* Write is files.c's Write: the bytes written, all or none. */
uint32_t
Write(int32_t h, void *buf, uint32_t n)
{
	File *f;

	f = file(h);
	if (f == NULL || !f->wr || putbytes(f, buf, n) < 0)
		return 0;
	return n;
}

void
Close(int32_t h)
{
	File *f;

	f = file(h);
	if (f != NULL)
		closefile(f);
}

/* Seek is lseek: the new position, or -1. */
int32_t
Seek(int32_t h, int32_t pos, int32_t mode)
{
	File *f;

	f = file(h);
	return f != NULL ? seekfile(f, pos, mode) : -1;
}

/* FileSize is files.c's FileSize: the file's bytes, 0 for none. */
uint32_t
FileSize(char *name)
{
	Place p;

	if (readplace(name, &p) < 0 || p.kind == Hdir || p.kind == Hsound)
		return 0;
	return p.size;
}

/* Touch is files_a.asm's Touch: the preferences' file dated now. */
void
Touch(char *name)
{
	char rel[Npath];

	if (ispref(name, rel, sizeof rel))
		datefile(rel);
}

/*
 * AddExt is files.c's AddExt: the path's extension replaced, as
 * _splitpath and _makepath made it, the dot added if ext has none.
 */
void
AddExt(char *path, char *ext)
{
	char drive[3], dir[256], name[256], old[256];

	watcomsplitpath(path, drive, dir, name, old);
	strcpy(path, drive);
	strcat(path, dir);
	strcat(path, name);
	if (*ext != 0 && *ext != '.')
		strcat(path, ".");
	strcat(path, ext);
}

/*
 * DOS's search for files (_dos_findfirst, _dos_findnext): the entries of
 * the preferences' directory, then of each bind at the pattern's
 * directory or above it in turn, whose names match the pattern as DOS
 * matched one, its name and its extension each (dosmatch), the first
 * found of a name whatever its case, as a path finds it, the
 * directories too with _A_SUBDIR. A name is 8.3, as the voice cache's
 * names are sized for, and comes in upper case, as DOS gave it, so that
 * the cache, which compares its names byte for byte, holds each file
 * once. In the saves' directory a name runs to Nsave characters in its
 * own case, as LbaWin's and the Classic's searches give them: DotEmu
 * names a save by its date, YYYYMMDDhhmmss.LBA. A name holding a \, a /
 * or a :, which the game's paths read as a directory or a drive, . and
 * .., and the writer's private files are left out. DOS gave them in the
 * directory's order. Here they come sorted by name whatever its case,
 * every one of them, the same on every system, so that a replay sees the
 * same saves list. A pattern too long for a path is DOS's path not
 * found.
 */

enum
{
	Nfound = 512,	/* the found list's first entries, doubled as it grows */
	N83 = 12,	/* an 8.3 name's longest */
	Nomore = 18,	/* DOS's error: no more files */
	Nodir = 3,	/* DOS's error: path not found */
};

typedef struct Found Found;
typedef struct Search Search;

/* an entry _dos_findfirst found */
struct Found
{
	char		name[Nname];
	uint8_t		attrib;
	uint32_t	size;
	uint16_t	date;
	uint16_t	time;
};

/* A search's pattern, whether it takes directories, and its longest name. */
struct Search
{
	const char	*pat;
	int	subdirs;
	size_t	max;
};

static Found	*found;	/* the search's entries, maxfound of them allocated */
static size_t	nfound, maxfound, ifound;

/*
 * Whether the np bytes of a pattern's part match the ns of a name's, as
 * DOS matches them whatever the case: a ? any character, the blanks DOS
 * fills a name with past its end among them, a * the rest of the part
 * whatever follows it in the pattern.
 */
static int
match(const char *pat, size_t np, const char *s, size_t ns)
{
	size_t i;

	for (i = 0; i < np; i++) {
		if (pat[i] == '*')
			return 1;
		if (i >= ns) {
			if (pat[i] != '?')
				return 0;
		} else if (pat[i] != '?' && toupper((unsigned char)pat[i]) != toupper((unsigned char)s[i]))
			return 0;
	}
	return np >= ns;
}

/* Whether a file's name matches a DOS pattern: its name and its extension each. */
static int
dosmatch(const char *pat, const char *name)
{
	const char *pd, *nd;
	size_t pn, nn;

	pd = strrchr(pat, '.');
	nd = strrchr(name, '.');
	pn = pd != NULL ? (size_t)(pd - pat) : strlen(pat);
	nn = nd != NULL ? (size_t)(nd - name) : strlen(name);
	if (!match(pat, pn, name, nn))
		return 0;
	if (pd == NULL)
		return nd == NULL;
	return match(pd + 1, strlen(pd + 1), nd != NULL ? nd + 1 : "", nd != NULL ? strlen(nd + 1) : 0);
}

/*
 * Whether a search gives a host's name: of max characters at most, one
 * a DOS path names (without a \, / or :, which the game's paths read as
 * a directory or a drive, nor . or ..), no private file's, and where
 * max is N83 one DOS could hold, 8.3 without a space.
 */
static int
findable(const char *name, size_t max)
{
	const char *d;
	size_t n;

	n = strlen(name);
	if (n > max || strpbrk(name, "\\/:") != NULL || strcmp(name, ".") == 0 || strcmp(name, "..") == 0
	|| isprivate(name))
		return 0;
	if (max != N83)
		return 1;
	if (strchr(name, ' ') != NULL || name[0] == '.')
		return 0;
	d = strchr(name, '.');
	if (d == NULL)
		return n <= 8;
	return d - name <= 8 && strchr(d + 1, '.') == NULL && strlen(d + 1) <= 3;
}

/* Whether the search s takes an entry of this name, a directory with dir set. */
static int
takes(Search *s, const char *name, int dir)
{
	return (!dir || s->subdirs) && findable(name, s->max) && dosmatch(s->pat, name);
}

/*
 * An entry the search s takes, its date and time DOS's words, kept where
 * it is the first of its name whatever its case, in upper case as DOS
 * gave it where the search's names are 8.3 (max N83).
 */
static void
keepfound(Search *s, const char *name, uint8_t attrib, uint32_t size, uint16_t date, uint16_t time)
{
	Found *f;
	size_t i, n;

	for (i = 0; i < nfound; i++)
		if (watcomstricmp(found[i].name, name) == 0)
			return;
	if (nfound == maxfound) {
		n = maxfound > 0 ? 2 * maxfound : Nfound;
		if (n > SIZE_MAX / sizeof found[0])
			return;
		f = realloc(found, n * sizeof found[0]);
		if (f == NULL)
			return;
		found = f;
		maxfound = n;
	}
	f = &found[nfound++];
	copyname(f->name, name);
	if (s->max == N83)
		watcomstrupr(f->name);
	f->attrib = attrib;
	f->size = size;
	f->date = date;
	f->time = time;
}

/*
 * An entry the search s takes, its date the host's, its year within
 * DOS's 1980 to 2107, as cdimage.c's listed keeps an image's, and a time
 * localtime cannot give, as mingw's before 1970, DOS's first day.
 */
static void
addfound(Search *s, const char *name, uint8_t attrib, uint32_t size, time_t mtime)
{
	struct tm *tm;
	int y;

	tm = localtime(&mtime);
	if (tm == NULL) {
		keepfound(s, name, attrib, size, 1<<5 | 1, 0);
		return;
	}
	y = tm->tm_year < 80 ? 0 : tm->tm_year - 80;
	if (y > 127)
		y = 127;
	keepfound(s, name, attrib, size, (uint16_t)(y<<9 | (tm->tm_mon + 1)<<5 | tm->tm_mday),
		(uint16_t)(tm->tm_hour<<11 | tm->tm_min<<5 | tm->tm_sec/2));
}

/*
 * The entries of the host's directory dir the search s takes, but for a
 * name whose path the port's paths cannot hold, which no lookup reaches.
 */
static void
scan(Search *s, const char *dir)
{
	char file[Npath];
	struct stat st;
	struct dirent *e;
	DIR *d;

	d = opendir(dir);
	if (d == NULL)
		return;
	while ((e = readdir(d)) != NULL) {
		if (!takes(s, e->d_name, 0) || pathof(file, sizeof file, dir, e->d_name) < 0 || stat(file, &st) < 0)
			continue;
		if (!S_ISDIR(st.st_mode))
			addfound(s, e->d_name, _A_ARCH, (uint32_t)st.st_size, st.st_mtime);
		else if (s->subdirs)
			addfound(s, e->d_name, _A_SUBDIR, 0, st.st_mtime);
	}
	closedir(d);
}

/* The entries of the view's directory d the search s takes, as scan finds them on the disk. */
static void
scanview(Search *s, Entry *d)
{
	Entry *e;

	for (e = d->sub; e != NULL; e = e->next) {
		if (e->state == Egone || !takes(s, e->name, e->state == Edir))
			continue;
		if (e->state == Edir)
			addfound(s, e->name, _A_SUBDIR, 0, e->mtime);
		else
			addfound(s, e->name, _A_ARCH, e->len, e->mtime);
	}
}

/* An entry of a CD's image, kept where the search arg takes it. */
static void
imagefound(void *arg, char *name, int dir, uint32_t size, uint16_t date, uint16_t time)
{
	if (takes(arg, name, dir))
		keepfound(arg, name, dir ? _A_SUBDIR : _A_ARCH, size, date, time);
}

/* The part of path, a bind's, that names an entry of the directory rel, else NULL. */
static const char*
entryof(const char *path, const char *rel)
{
	size_t n;

	n = strlen(rel);
	if (n > 0 && (watcomstrnicmp(path, rel, n) != 0 || path[n] != '/'))
		return NULL;
	if (n > 0)
		path += n + 1;
	if (*path == '\0' || strchr(path, '/') != NULL)
		return NULL;
	return path;
}

/*
 * The entries of rel the search s takes in each bind, on the CD's drive
 * with cd set, that holds the directory, and those the binds' own paths
 * name there, a file bound alone or the directory of another bind.
 */
static void
scanbinds(Search *s, int cd, const char *rel)
{
	char path[Npath];
	const char *r, *e;
	struct stat st;
	Bind *b;

	for (b = dirs.bind; b < dirs.bind + dirs.nbind; b++) {
		if (b->cd != cd)
			continue;
		if ((e = entryof(b->path, rel)) != NULL && takes(s, e, !b->file)) {
			if (!b->file)
				keepfound(s, e, _A_SUBDIR, 0, 0, 0);
			else if (b->text != NULL)
				keepfound(s, e, _A_ARCH, (uint32_t)strlen(b->text), 0, 0);
			else if (stat(b->dir, &st) == 0)
				addfound(s, e, _A_ARCH, (uint32_t)st.st_size, st.st_mtime);
		}
		if (b->file || (r = below(b->path, rel)) == NULL)
			continue;
		if (b->img != NULL) {
			if (imagepath(b, r, path, sizeof path) == 0)
				imagelist(b->img, path, imagefound, s);
		} else if (findhost(b->dir, r, path, sizeof path) == 0)
			scan(s, path);
	}
}

static int
foundcmp(const void *a, const void *b)
{
	return watcomstricmp(((const Found*)a)->name, ((const Found*)b)->name);
}

static unsigned
nextfound(struct find_t *ft)
{
	Found *f;

	if (ifound >= nfound)
		return Nomore;
	f = &found[ifound++];
	memset(ft, 0, sizeof *ft);
	ft->attrib = (char)f->attrib;
	ft->wr_time = f->time;
	ft->wr_date = f->date;
	ft->size = f->size;
	snprintf(ft->name, sizeof ft->name, "%s", f->name);
	return 0;
}

unsigned
_dos_findfirst(const char *pattern, unsigned attr, struct find_t *ft)
{
	char rel[Npath], host[Npath], *dir, *pat;
	Entry *d, *e;
	Search s;
	int w;

	nfound = 0;
	ifound = 0;
	w = where(pattern, rel, sizeof rel);
	if (w == Wnone)
		return Nodir;
	dir = "";
	pat = strrchr(rel, '/');
	if (pat != NULL) {
		*pat++ = '\0';
		dir = rel;
	} else
		pat = rel;
	s.pat = pat;
	s.subdirs = (attr & _A_SUBDIR) != 0;
	s.max = N83;
	if (w == Wgame) {
		if (watcomstricmp(dir, savedir) == 0)
			s.max = Nsave;
		refresh();
		walk(dir, host, sizeof host, 0, &d, &e);
		if (e != NULL && e->state == Edir)
			scanview(&s, e);
	}
	scanbinds(&s, w == Wcd, dir);
	if (nfound > 1)
		qsort(found, nfound, sizeof found[0], foundcmp);
	return nextfound(ft);
}

unsigned
_dos_findnext(struct find_t *ft)
{
	return nextfound(ft);
}
