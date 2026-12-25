#include <dirent.h>
#include <errno.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#ifdef _WIN32
#include <windows.h>
#include <direct.h>
#include <io.h>
#include <sys/utime.h>
#else
#include <pthread.h>
#include <unistd.h>
#include <utime.h>
#endif
#include "../sys/dat.h"
#include "../sys/dos.h"
#include "../sys/fns.h"

#ifdef _WIN32
#define dup	_dup
#define dup2	_dup2
#define close	_close
#define fileno	_fileno
#define rmdir	_rmdir
#endif

/*
 * filestest: the game's files as sys/files.c gives them, held to what
 * each call must do, those the game writes in the preferences held in
 * memory while open and put on the disk by a writer.
 *
 *	filestest [-s seed] dir
 *
 * Each case runs in a directory of its own under dir, with preferences,
 * two game directories, read in turn, and a CD, three ways. First each
 * file is written at once by its caller, as cfgtest and a run whose
 * writer thread failed write them. Then a writer's jobs run one at a
 * time when the test chooses, the disk changing only when one runs.
 * Then, in four rounds, the jobs run at random, from seed (the time's
 * by default), which is printed. A check of the disk runs the jobs
 * waiting first, and every run of a case leaves the same files.
 *
 * A file is read from the preferences, else from the first game
 * directory that holds it, whatever the case of its name, and the
 * settings' file past them from the program's directory, then from the
 * program's text. A file written goes to the preferences, the
 * directories leading to it made, and one opened to read and write is
 * the game's copied there. The game reads what it wrote at once, a
 * queued job dropped for a later one on its file. Delete removes the
 * preferences' file, and renamefile moves it, the old name kept on the
 * disk until the new one holds the bytes. A write the disk refuses is
 * printed once, keeps its bytes for the run, and is tried again at the
 * next write and at the end. One another program holds on Windows is
 * waited for as it opens. A run ended in its write leaves a private
 * file, removed by a later run once a minute old, and two runs that
 * write one file at once each have a private one of their own. A link
 * is written where it leads, and the file takes its place where nothing
 * can be written there. Files put in the preferences, edited or taken
 * out outside the game are the game's too. A file in memory fills a
 * hole with zeros, refuses the reads and writes its open leaves out,
 * seeks before 0 and past 2^31-1 and writes past 64 MB, and the port's
 * handles stop at 32. _dos_findfirst lists the preferences' and the
 * game's files as one, sorted whatever the case, however many: in the
 * root, where the saves lie, each name in its own case, of 234
 * characters at most, but the private names, and elsewhere 8.3 names in
 * upper case, each dated as its file within DOS's dates. A directory
 * bound read only over the root, as an install's saves, lists under the
 * preferences' copy a write over one of its files makes. Read only
 * preferences refuse every write, and so do those the host refuses to
 * list, but those listed before stay as they were. A file the host says
 * nothing of is there and refuses to open. A file whose host's path
 * runs past the port's 1024 bytes is read from the next game directory
 * that holds it, never under its name cut to fit, and a write of it is
 * refused, and so is a program's directory too long. A name kept with
 * ISO 9660's last dot, README., is read as README where the name itself
 * is missing. The CD, D:, is read alone: a write, a deletion, a rename
 * or a date on its drive refused. A game path is folded as DOS folds
 * it, an empty part and . dropped, .. taking the part before it away,
 * the root staying the root, and one longer than the port's 1024 bytes
 * is refused.
 *
 * LBA2's WriteSaveGame, Def_WriteValue's writes and the save manager's
 * copy run as their own code runs them.
 *
 * Each failure is a line, and filestest exits 1 after any.
 */

enum
{
	Npath = 1024,
	Nmany = 1100,	/* past the found list's first 512 entries and their double */
	Rounds = 4,
	Maxfile = 64<<20,	/* sys/files.c's */
	Nport = 32,	/* sys/files.c's: the handles open at once */
	Nsave = 234,	/* sys/files.c's: the longest name of a save the search gives */
	Nwarm = 9,	/* the files of warms the writer reads: four whole, the heads of five */
	Longago = 1000000000,	/* 2001-09-09, a date no run gives */
};

/* the game's directory and the saves', as the game names them, and the saves' below the game's and in the preferences */
#define GAME	""
#define SAVES	""
#define SAVEDIR	""
#define SAVED	""

enum
{
	Mnone,		/* each file written at once by its caller */
	Mstep,		/* the jobs run one at a time when the test says */
	Mrandom,	/* the jobs run at random */
};

typedef struct Dfile Dfile;
typedef struct Disk Disk;

/* A file of the disk, named by its path below the directory read. */
struct Dfile
{
	char	name[Npath];
	uint8_t	*b;
	uint32_t	len;
};

/* The files of a directory and of its directories. */
struct Disk
{
	Dfile	*f;
	int	n;
	int	max;
};

/* a file's time, and the year since 1980 its DOS date must hold */
static struct
{
	char		*name;
	long long	t;	/* seconds since 1970, UTC */
	int		held;	/* by every host's time_t, utime and stat */
	int		year;
} datecases[] = {
	{"Y1969.HQR", -17236800, 0, 0},	/* 1969-06-15 12:00 */
	{"Y1975.HQR", 172065600, 1, 0},	/* 1975-06-15 12:00 */
	{"Y2026.HQR", 1781524800, 1, 46},	/* 2026-06-15 12:00 */
	{"Y2110.HQR", 4432276800, 0, 127},	/* 2110-06-15 12:00 */
};

int32_t	OpenReadWrite(char*);
int32_t	Delete(char*);
void*	LoadMalloc(char*);
void	Touch(char*);
void	AddExt(char*, char*);

static uint32_t	denied = 0;	/* what Read and Write give for a handle opened without them */

static char	top[Npath];	/* the run's directory */
static char	root[Npath];	/* the case's directory */
static char	*runname;
static int	casenum;
static int	failed;
static int	mode;
static uint32_t	state;	/* rnd's */
static Disk	last;	/* the preferences as the last job left them */
static int	waits;	/* the writer's waits, which the test's hook stands in for */
static int	saved;	/* stderr, while a case's is captured */
static FILE	*capf;
#ifndef _WIN32
static char	readonly[Npath];	/* preferences made read only, made writable again at exit */
#endif

void
fatal(char *fmt, ...)
{
	va_list arg;

	va_start(arg, fmt);
	fprintf(stderr, "filestest: ");
	vfprintf(stderr, fmt, arg);
	fprintf(stderr, "\n");
	va_end(arg);
	exit(2);
}

static void
fail(const char *fmt, ...)
{
	va_list arg;

	va_start(arg, fmt);
	fprintf(stderr, "filestest: %s, case %d: ", runname, casenum);
	vfprintf(stderr, fmt, arg);
	fprintf(stderr, "\n");
	va_end(arg);
	failed = 1;
}

/* xorshift32 over state, kept nonzero */
static uint32_t
rnd(void)
{
	state ^= state << 13;
	state ^= state >> 17;
	state ^= state << 5;
	return state;
}

/* The host's path of name under the case's directory. */
static char*
host(const char *name)
{
	static char buf[4][Npath];
	static int i;

	i = (i + 1) % 4;
	if (snprintf(buf[i], sizeof buf[i], "%s/%s", root, name) >= (int)sizeof buf[i])
		fatal("%s/%s: too long", root, name);
	return buf[i];
}

#ifdef _WIN32
static void
mkdirs(const char *path)
{
	char p[Npath], *s;

	snprintf(p, sizeof p, "%s", path);
	for (s = p + 1; *s != '\0'; s++)
		if (*s == '/') {
			*s = '\0';
			_mkdir(p);
			*s = '/';
		}
	_mkdir(p);
}
#else
static void
mkdirs(const char *path)
{
	char p[Npath], *s;

	snprintf(p, sizeof p, "%s", path);
	for (s = p + 1; *s != '\0'; s++)
		if (*s == '/') {
			*s = '\0';
			mkdir(p, 0777);
			*s = '/';
		}
	mkdir(p, 0777);
}
#endif

/* Whether the host's path names a directory. */
static int
hostdir(const char *path)
{
	struct stat st;

	return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

static void
cleardisk(Disk *d)
{
	int i;

	for (i = 0; i < d->n; i++)
		free(d->f[i].b);
	d->n = 0;
}

/* Names compared as strcmp does, but whatever their case under Wine, where a file replaced keeps its own spelling: Windows gives it the new one. */
static int
namescmp(const char *a, const char *b)
{
#ifdef _WIN32
	if (GetProcAddress(GetModuleHandleA("ntdll.dll"), "wine_get_version") != NULL)
		return _stricmp(a, b);
#endif
	return strcmp(a, b);
}

/* The file name of d, NULL where it lacks it. */
static Dfile*
diskfile(Disk *d, const char *name)
{
	int i;

	for (i = 0; i < d->n; i++)
		if (namescmp(d->f[i].name, name) == 0)
			return &d->f[i];
	return NULL;
}

/* d's file name set to the n bytes of b, added where d lacks it. */
static void
setfile(Disk *d, const char *name, const void *b, uint32_t n)
{
	Dfile *f;

	f = diskfile(d, name);
	if (f == NULL) {
		if (d->n == d->max) {
			d->max = d->max > 0 ? 2*d->max : 64;
			d->f = realloc(d->f, (size_t)d->max * sizeof d->f[0]);
			if (d->f == NULL)
				fatal("no memory");
		}
		f = &d->f[d->n++];
		snprintf(f->name, sizeof f->name, "%s", name);
	} else
		free(f->b);
	f->b = malloc(n > 0 ? n : 1);
	if (f->b == NULL)
		fatal("no memory");
	if (n > 0)
		memcpy(f->b, b, n);
	f->len = n;
}

/* The files of dir and of its directories into d, each named by its path below the first with slashes. */
static void
readtree(const char *dir, const char *below, Disk *d)
{
	char path[Npath], name[Npath];
	struct stat st;
	struct dirent *e;
	uint8_t *b;
	DIR *dp;
	FILE *f;

	dp = opendir(dir);
	if (dp == NULL)
		return;
	while ((e = readdir(dp)) != NULL) {
		if (strcmp(e->d_name, ".") == 0 || strcmp(e->d_name, "..") == 0)
			continue;
		if (snprintf(path, sizeof path, "%s/%s", dir, e->d_name) >= (int)sizeof path
		|| snprintf(name, sizeof name, "%s%s", below, e->d_name) >= (int)sizeof name - 1)
			fatal("%s/%s: too long", dir, e->d_name);
		if (stat(path, &st) < 0)
			continue;
		if (S_ISDIR(st.st_mode)) {
			strcat(name, "/");
			readtree(path, name, d);
			continue;
		}
		b = malloc(st.st_size > 0 ? (size_t)st.st_size : 1);
		f = fopen(path, "rb");
		if (b == NULL || f == NULL || (st.st_size > 0 && fread(b, 1, (size_t)st.st_size, f) != (size_t)st.st_size))
			fatal("cannot read %s", path);
		fclose(f);
		setfile(d, name, b, (uint32_t)st.st_size);
		free(b);
	}
	closedir(dp);
}

/* Whether a holds b's files, with the same bytes, why saying where they part. */
static int
samedisk(Disk *a, Disk *b, char *why, size_t n)
{
	Dfile *f;
	int i;

	for (i = 0; i < a->n; i++) {
		f = diskfile(b, a->f[i].name);
		if (f == NULL) {
			snprintf(why, n, "%s in the one alone", a->f[i].name);
			return 0;
		}
		if (f->len != a->f[i].len || memcmp(f->b, a->f[i].b, f->len) != 0) {
			snprintf(why, n, "%s of %lu and %lu bytes apart", f->name,
				(unsigned long)a->f[i].len, (unsigned long)f->len);
			return 0;
		}
	}
	if (a->n != b->n) {
		snprintf(why, n, "%d files and %d", a->n, b->n);
		return 0;
	}
	return 1;
}

/* The preferences as the disk holds them, taken as the last job left them. */
static void
snap(void)
{
	cleardisk(&last);
	readtree(host("pref"), "", &last);
}

/* With the jobs run when the test says, the preferences as the last job left them. */
static void
same(void)
{
	char why[2*Npath];
	Disk d;

	memset(&d, 0, sizeof d);
	readtree(host("pref"), "", &d);
	if (!samedisk(&d, &last, why, sizeof why))
		fail("the disk changed with no job run: %s", why);
	cleardisk(&d);
	free(d.f);
}

/* After a call that writes: with the jobs run when the test says, the disk as the last job left it, and with the jobs at random, some run. */
static void
after(void)
{
	int n;

	switch (mode) {
	case Mnone:
		break;
	case Mstep:
		same();
		break;
	case Mrandom:
		for (n = rnd()%3; n > 0 && stepwrite(); n--)
			;
		break;
	}
}

/* The jobs waiting run, and the disk then taken as the last job left it: how many ran. */
static int
settle(void)
{
	int n;

	n = 0;
	if (mode != Mnone)
		while (stepwrite())
			n++;
	snap();
	return n;
}

/*
 * The writer's lock, for files.c, the test standing in for its thread:
 * a wait runs the next job, and with the jobs run at random, so may the
 * taking of the lock, as the thread would finish one between two calls.
 */
static void
hook(int op)
{
	static int waiting;

	if (op == Wwait) {
		waits++;
		waiting = 1;
		if (!stepwrite())
			fatal("a wait with no job to run");
		waiting = 0;
	}
	if (op == Wlock && mode == Mrandom && !waiting && rnd()%4 == 0)
		stepwrite();
}

/* A writer as the mode has it, after an endwrites too. */
static void
startwriter(void)
{
	setwriter(mode == Mnone ? NULL : hook);
}

/* The case's stderr kept, to see what files.c prints. */
static void
capture(void)
{
	fflush(stderr);
	capf = fopen(host("stderr"), "w+");
	if (capf == NULL)
		fatal("cannot write %s", host("stderr"));
	saved = dup(2);
	if (saved < 0 || dup2(fileno(capf), 2) < 0)
		fatal("cannot capture stderr");
}

/* stderr given back, the lines kept printed but those starting with want: how many did. */
static int
captured(char *want)
{
	char line[4*Npath];
	int n;

	fflush(stderr);
	dup2(saved, 2);
	close(saved);
	rewind(capf);
	n = 0;
	while (fgets(line, sizeof line, capf) != NULL)
		if (strncmp(line, want, strlen(want)) == 0)
			n++;
		else
			fputs(line, stderr);
	fclose(capf);
	return n;
}

/* The host's file name under the case's directory written with s, a file of the preferences taken as on the disk. */
static void
put(const char *name, const char *s)
{
	FILE *f;
	char *p, *slash;

	p = host(name);
	slash = strrchr(p, '/');
	*slash = '\0';
	mkdirs(p);
	*slash = '/';
	if ((f = fopen(p, "wb")) == NULL || fputs(s, f) == EOF || fclose(f) != 0)
		fatal("cannot write %s", p);
	if (strncmp(name, "pref/", 5) == 0)
		setfile(&last, name + 5, s, (uint32_t)strlen(s));
}

/* The host's file or empty directory name under the case's directory taken away, outside the game. */
static void
take(const char *name)
{
	char *p;

	p = host(name);
	if ((hostdir(p) ? rmdir(p) : remove(p)) != 0)
		fatal("cannot remove %s: %s", p, strerror(errno));
	snap();
}

/* How many private files the host's directory name under the case's holds. */
static int
privates(const char *name)
{
	struct dirent *e;
	DIR *dp;
	int n;

	dp = opendir(host(name));
	if (dp == NULL)
		return 0;
	n = 0;
	while ((e = readdir(dp)) != NULL)
		if (strncmp(e->d_name, ".lbaw-", 6) == 0)
			n++;
	closedir(dp);
	return n;
}

/* The host's file name under the case's directory dated t. */
static void
date(const char *name, time_t t)
{
	struct utimbuf u;

	u.actime = t;
	u.modtime = t;
	if (utime(host(name), &u) != 0)
		fatal("cannot date %s", host(name));
}

/* The date of the host's file name under the case's directory, -1 where it is missing. */
static time_t
dateof(const char *name)
{
	struct stat st;

	return stat(host(name), &st) == 0 ? st.st_mtime : -1;
}

/* The host's file name under the case's directory, read into buf: its bytes, -1 where it is missing. */
static int
get(const char *name, char *buf, size_t n)
{
	FILE *f;
	size_t k;

	if ((f = fopen(host(name), "rb")) == NULL)
		return -1;
	k = fread(buf, 1, n - 1, f);
	buf[k] = '\0';
	fclose(f);
	return (int)k;
}

/* Whether the host's file under the case's directory holds s, the jobs waiting run first. */
static void
holds(const char *name, const char *s)
{
	char buf[256];

	settle();
	if (get(name, buf, sizeof buf) < 0)
		fail("%s: missing, want \"%s\"", name, s);
	else if (strcmp(buf, s) != 0)
		fail("%s: \"%s\", want \"%s\"", name, buf, s);
}

/* Whether the host's file under the case's directory is missing, the jobs waiting run first. */
static void
missing(const char *name)
{
	char buf[256];

	settle();
	if (get(name, buf, sizeof buf) >= 0)
		fail("%s: holds \"%s\", want none", name, buf);
}

/* The game's file name read whole through the port, into buf: -1 where it opens none. */
static int
readall(const char *name, char *buf, size_t n)
{
	uint32_t k;
	int32_t h;

	if ((h = OpenRead((char*)name)) == 0)
		return -1;
	k = Read(h, buf, (uint32_t)(n - 1));
	if (k > n - 1)
		k = 0;
	buf[k] = '\0';
	Close(h);
	return (int)k;
}

/* Whether the game reads s from name. */
static void
reads(const char *name, const char *s)
{
	char buf[256];

	if (readall(name, buf, sizeof buf) < 0)
		fail("game's %s: opens none, want \"%s\"", name, s);
	else if (strcmp(buf, s) != 0)
		fail("game's %s: \"%s\", want \"%s\"", name, buf, s);
}

/* Whether FileSize gives name's size as n. */
static void
sizes(const char *name, uint32_t n)
{
	uint32_t k;

	if ((k = FileSize((char*)name)) != n)
		fail("game's %s: FileSize %lu, want %lu", name, (unsigned long)k, (unsigned long)n);
}

/* Whether the game finds no file name. */
static void
lacks(const char *name)
{
	char buf[256];

	if (readall(name, buf, sizeof buf) >= 0)
		fail("game's %s: opens \"%s\", want none", name, buf);
	sizes(name, 0);
}

/* The game's file name written whole with s through OpenWrite, as the game writes a save. */
static void
writeall(const char *name, const char *s)
{
	uint32_t n;
	int32_t h;

	if ((h = OpenWrite((char*)name)) == 0) {
		fail("game's %s: cannot open to write", name);
		return;
	}
	n = (uint32_t)strlen(s);
	if (Write(h, (void*)s, n) != n)
		fail("game's %s: short write", name);
	Close(h);
	after();
}

/* Whether the game's file name opens neither to write nor to read and write. */
static void
refuses(const char *name)
{
	int32_t h;

	if ((h = OpenWrite((char*)name)) != 0) {
		fail("game's %s: opens to write", name);
		Close(h);
	}
	if ((h = OpenReadWrite((char*)name)) != 0) {
		fail("game's %s: opens to read and write", name);
		Close(h);
	}
}

/* The game's file name opened to read and write, and closed as it was. */
static void
reopened(const char *name)
{
	int32_t h;

	if ((h = OpenReadWrite((char*)name)) == 0) {
		fail("game's %s: cannot open to read and write", name);
		return;
	}
	Close(h);
	after();
}

/* The game's file name deleted, as want says it must be: 1, or 0 for none. */
static void
removes(const char *name, int want)
{
	int r;

	r = (int)Delete((char*)name);
	if (r != want)
		fail("game's %s: Delete gives %d, want %d", name, r, want);
	after();
}

/* The game's file from renamed to, as want says it must be: 1, or 0 for none. */
static void
renames(const char *from, const char *to, int want)
{
	int r;

	r = renamefile((char*)from, (char*)to);
	if (r != want)
		fail("game's %s: renamefile to %s gives %d, want %d", from, to, r, want);
	after();
}

/* Whether endwrites leaves the write of name, a path of the preferences, saying so. */
static void
leaves(const char *name)
{
	char err[2*Npath];

	if (endwrites(err, sizeof err) == 0)
		fail("endwrites: %s written, where the disk refuses it", name);
	else if (strstr(err, name) == NULL || strstr(err, host("pref")) == NULL)
		fail("endwrites: \"%s\" names no %s in %s", err, name, host("pref"));
}

/* Whether endwrites leaves no write. */
static void
leavesnone(void)
{
	char err[2*Npath];

	if (endwrites(err, sizeof err) < 0)
		fail("endwrites: %s", err);
}

/*
 * The names _dos_findfirst lists for pattern and attr, each with its
 * size and dir for a directory, a line each, in buf.
 */
static void
list(const char *pattern, unsigned attr, char *buf, size_t n)
{
	struct find_t ft;
	unsigned r;
	size_t k;

	buf[0] = '\0';
	k = 0;
	for (r = _dos_findfirst(pattern, attr, &ft); r == 0 && k < n; r = _dos_findnext(&ft))
		k += (size_t)snprintf(buf + k, n - k, "%s %lu%s\n", ft.name, (unsigned long)ft.size,
			(ft.attrib & _A_SUBDIR) ? " dir" : "");
}

/* Whether _dos_findfirst lists want for pattern and attr. */
static void
listsattr(const char *pattern, unsigned attr, const char *want)
{
	char buf[2048];

	list(pattern, attr, buf, sizeof buf);
	if (namescmp(buf, want) != 0)
		fail("%s lists \"%s\", want \"%s\"", pattern, buf, want);
}

/* Whether _dos_findfirst lists want for pattern's files. */
static void
lists(const char *pattern, const char *want)
{
	listsattr(pattern, _A_NORMAL, want);
}

/* DOS's date and time of t, as _dos_findfirst gives a file's, its year within 1980 to 2107. */
static void
dosdate(time_t t, int year, unsigned *wdate, unsigned *wtime)
{
	struct tm *tm;

	tm = localtime(&t);
	if (tm == NULL) {
		*wdate = 1<<5 | 1;
		*wtime = 0;
		return;
	}
	if (year < 0)
		year = tm->tm_year < 80 ? 0 : tm->tm_year - 80 > 127 ? 127 : tm->tm_year - 80;
	*wdate = (unsigned)(year<<9 | (tm->tm_mon + 1)<<5 | tm->tm_mday);
	*wtime = (unsigned)(tm->tm_hour<<11 | tm->tm_min<<5 | tm->tm_sec/2);
}

/*
 * The order of the layers, the case of names, and a path below a
 * missing directory or below a file, which names none though the top
 * holds a file of its last part's name, on the disk or in memory. A name
 * in both game directories is the first's, its size too, their voices
 * are listed as one in upper case, and OpenReadWrite seeds the
 * preferences from the last.
 */
static void
layers(void)
{
	put("pref/X.LBA", "pref's x");
	put("game0/ONE.TXT", "game0's one");
	put("game1/one.txt", "game1's one, longer");
	put("game1/Two.Txt", "game1's two");
	put("pref/two.txt", "pref's two");
	put("game1/THREE.TXT", "game1's three");
	put("game0/VOX/EN_000.VOX", "game0's");
	put("game1/vox/en_000.vox", "game1's voice");
	put("game1/vox/FR_000.VOX", "game1's fr");
	put("game1/S0009.LBA", "game1's save");
	reads(GAME "ONE.TXT", "game0's one");
	reads("one.txt", "game0's one");
	sizes("one.txt", 11);
	reads(GAME "TWO.TXT", "pref's two");
	reads("three.TXT", "game1's three");
	lacks("FOUR.TXT");
	reads("X.LBA", "pref's x");
	writeall("Y.LBA", "game's y");
	lacks("NODIR\\X.LBA");
	lacks("NODIR\\Y.LBA");
	lacks("X.LBA\\X.LBA");
	lacks("Y.LBA\\Y.LBA");
	lists(GAME "VOX\\*.VOX", "EN_000.VOX 7\nFR_000.VOX 10\n");
	sizes(GAME "VOX\\EN_000.VOX", 7);
	sizes("vox\\fr_000.vox", 10);
	reopened("S0009.LBA");
	reads("S0009.LBA", "game1's save");
	holds("pref/S0009.LBA", "game1's save");
	holds("game1/S0009.LBA", "game1's save");
}

/*
 * A new file, and a file written whole over another: the game reads the
 * last bytes at once, the disk gets them when their job runs, and a job
 * queued for a file is dropped for a later one.
 */
static void
rewrites(void)
{
	int n;

	writeall(SAVES "NEW.LBA", "first");
	reads(SAVES "NEW.LBA", "first");
	holds("pref/" SAVED "NEW.LBA", "first");
	writeall(SAVES "NEW.LBA", "second, longer");
	reads(SAVES "NEW.LBA", "second, longer");
	lists(SAVES "*.*", "NEW.LBA 14\n");
	writeall(SAVES "new.lba", "third");
	reads(SAVES "NEW.LBA", "third");
	lists(SAVES "*.*", "NEW.LBA 5\n");
	n = settle();
	if (mode == Mstep && n != 1)
		fail("the rewrites' jobs: %d where 1 was due", n);
	holds("pref/" SAVED "NEW.LBA", "third");
	reads(SAVES "NEW.LBA", "third");
}

/*
 * A game's file opened to read and write: the preferences get its bytes
 * as they are changed, or as they were, and the game's stays. One no
 * directory holds opens none.
 */
static void
copies(void)
{
	int32_t h;

	put("game0/DATA.BIN", "abcdef");
	put("game1/SAME.BIN", "as it was");
	if ((h = OpenReadWrite(GAME "DATA.BIN")) == 0)
		fail("DATA.BIN: cannot open to read and write");
	else {
		if (Seek(h, 2, SEEK_SET) != 2 || Write(h, "XY", 2) != 2)
			fail("DATA.BIN: cannot write at 2");
		Close(h);
		after();
	}
	reads("DATA.BIN", "abXYef");
	holds("pref/DATA.BIN", "abXYef");
	holds("game0/DATA.BIN", "abcdef");
	reopened("SAME.BIN");
	holds("pref/SAME.BIN", "as it was");
	holds("game1/SAME.BIN", "as it was");
	if ((h = OpenReadWrite("NONE.BIN")) != 0) {
		fail("NONE.BIN, missing: opens to read and write");
		Close(h);
	}
	missing("pref/NONE.BIN");
}

/*
 * Delete, of the preferences' files, with new bytes on their way, of
 * one the game's directory also holds, twice, the game's showing after,
 * and of the game's. A file deleted by another spelling and written
 * again under it takes that spelling, and one written by another
 * spelling keeps its own.
 */
static void
removals(void)
{
	put("pref/" SAVED "OLD.LBA", "old");
	put("pref/" SAVED "S0005.LBA", "pref's five");
	put("pref/" SAVED "S0006.LBA", "six");
	put("pref/" SAVED "S0007.LBA", "seven");
	put("game0/KEEP.TXT", "kept");
	put("game0/" SAVED "S0005.LBA", "game0's");
	writeall(SAVES "OLD.LBA", "new");
	removes(SAVES "OLD.LBA", 1);
	lacks(SAVES "OLD.LBA");
	lists(SAVES "OLD.*", "");
	missing("pref/" SAVED "OLD.LBA");
	removes(GAME "KEEP.TXT", 0);
	holds("game0/KEEP.TXT", "kept");
	writeall(SAVES "OLD.LBA", "back");
	reads(SAVES "OLD.LBA", "back");
	holds("pref/" SAVED "OLD.LBA", "back");
	removes(SAVES "S0005.LBA", 1);
	reads(SAVES "S0005.LBA", "game0's");
	sizes(SAVES "S0005.LBA", 7);
	removes(SAVES "S0005.LBA", 0);
	reads(SAVES "S0005.LBA", "game0's");
	removes(SAVES "s0006.lba", 1);
	writeall(SAVES "s0006.lba", "six again");
	lists(SAVES "S0006.*", "s0006.lba 9\n");
	writeall(SAVES "s0007.lba", "seven again");
	lists(SAVES "S0007.*", "S0007.LBA 11\n");
	holds("pref/" SAVED "s0006.lba", "six again");
	holds("pref/" SAVED "S0007.LBA", "seven again");
}

/*
 * renamefile: a file renamed over another, which keeps its spelling, a
 * missing one renamed, one renamed to itself, and one renamed over a
 * directory, which OpenRead, FileSize, OpenWrite and Delete refuse too.
 */
static void
renaming(void)
{
	put("pref/" SAVED "S0007.LBA", "seven");
	put("pref/" SAVED "S0008.LBA", "eight");
	mkdirs(host("pref/" SAVED "D.LBA"));
	renames(SAVES "S0008.LBA", SAVES "D.LBA", 0);
	lacks(SAVES "D.LBA");
	refuses(SAVES "D.LBA");
	removes(SAVES "D.LBA", 0);
	renames(SAVES "S0008.LBA", SAVES "s0008.lba", 1);
	reads(SAVES "S0008.LBA", "eight");
	renames(SAVES "S0008.LBA", SAVES "s0007.lba", 1);
	reads(SAVES "S0007.LBA", "eight");
	lacks(SAVES "S0008.LBA");
	lists(SAVES "S000?.LBA", "S0007.LBA 5\n");
	renames(SAVES "S0099.LBA", SAVES "S0098.LBA", 0);
	holds("pref/" SAVED "S0007.LBA", "eight");
	missing("pref/" SAVED "S0008.LBA");
	missing("pref/" SAVED "S0098.LBA");
}

/*
 * Writes, removals and renames of three saves, the jobs left to wait:
 * with the jobs run when the test says, those a later one on the same
 * file makes needless are dropped, and the disk gets the three left, in
 * order.
 */
static void
order(void)
{
	int n;

	writeall(SAVES "S0011.LBA", "first");
	removes(SAVES "S0011.LBA", 1);
	writeall(SAVES "S0011.LBA", "second");
	renames(SAVES "S0011.LBA", SAVES "S0012.LBA", 1);
	reads(SAVES "S0012.LBA", "second");
	writeall(SAVES "S0011.LBA", "third");
	removes(SAVES "S0012.LBA", 1);
	renames(SAVES "S0011.LBA", SAVES "S0013.LBA", 1);
	writeall(SAVES "S0012.LBA", "fourth");
	lacks(SAVES "S0011.LBA");
	reads(SAVES "S0012.LBA", "fourth");
	reads(SAVES "S0013.LBA", "third");
	lists(SAVES "*.LBA", "S0012.LBA 6\nS0013.LBA 5\n");
	n = settle();
	if (mode == Mstep && n != 3)
		fail("the jobs: %d where 3 were due", n);
	missing("pref/" SAVED "S0011.LBA");
	holds("pref/" SAVED "S0012.LBA", "fourth");
	holds("pref/" SAVED "S0013.LBA", "third");
}

/*
 * The jobs waiting run one by one, one of the saves a, b and c whole on
 * the disk after each.
 */
static void
keepsone(const char *a, const char *b, const char *c)
{
	char buf[64];

	while (mode != Mnone && stepwrite())
		if (get(a, buf, sizeof buf) <= 0 && get(b, buf, sizeof buf) <= 0 && get(c, buf, sizeof buf) <= 0)
			fail("%s, %s and %s: none on the disk between two jobs", a, b, c);
	snap();
}

/*
 * A save renamed, then written again under its new name or renamed once
 * more before the jobs run: the old name leaves the disk once the last
 * one holds the bytes, so that a run ended between two jobs loses none.
 */
static void
waiting(void)
{
	put("pref/" SAVED "A.LBA", "a save");
	put("pref/" SAVED "D.LBA", "another");
	renames(SAVES "A.LBA", SAVES "B.LBA", 1);
	writeall(SAVES "B.LBA", "played on");
	keepsone("pref/" SAVED "A.LBA", "pref/" SAVED "B.LBA", "pref/" SAVED "B.LBA");
	missing("pref/" SAVED "A.LBA");
	holds("pref/" SAVED "B.LBA", "played on");
	renames(SAVES "D.LBA", SAVES "E.LBA", 1);
	renames(SAVES "E.LBA", SAVES "F.LBA", 1);
	keepsone("pref/" SAVED "D.LBA", "pref/" SAVED "E.LBA", "pref/" SAVED "F.LBA");
	missing("pref/" SAVED "D.LBA");
	missing("pref/" SAVED "E.LBA");
	holds("pref/" SAVED "F.LBA", "another");
}

/* The game's file name opened and closed. */
static void
opened(const char *name)
{
	int32_t h;

	if ((h = OpenRead((char*)name)) == 0)
		fail("%s: cannot open", name);
	else
		Close(h);
}

/* The host's file name under the case's directory made of n bytes. */
static void
putbig(const char *name, int n)
{
	FILE *f;

	if ((f = fopen(host(name), "wb")) == NULL || fseek(f, n - 1, SEEK_SET) != 0 || fputc('x', f) == EOF || fclose(f) != 0)
		fatal("cannot write %s", host(name));
}

/*
 * The game's files warmed: with a writer, a job for each HQR file and
 * each of LBA2's islands among a game directory's own files, its FLA's
 * and its MUSIC's, then one for the head of each movie, tune and track
 * of theirs and of the CD's directory, which run after the writes asked
 * before and after them, and endwrites drops those left. The game's
 * other files, its other subdirectories, a directory bound below the top
 * and the preferences stay out.
 */
static void
warms(void)
{
	char buf[256], err[256];
	int n;

	mkdirs(host("other"));
	if (bindpath(0, "VIDEO", host("other"), err, sizeof err) < 0)
		fail("VIDEO bound to other: %s", err);
	put("other/I.HQR", "i");
	put("game0/A.HQR", "a");
	put("game0/b.ile", "b");
	put("game1/C.Obl", "c");
	put("game1/D.TXT", "d");
	put("game0/FLA/E.HQR", "e");
	mkdirs(host("game1/H.HQR"));
	put("cd/F.HQR", "f");
	put("pref/G.HQR", "g");
	put("game0/FLA/J.FLA", "j");
	put("game0/MUSIC/K.WAV", "k");
	put("game0/L.wav", "l");
	put("game1/M.mp3", "m");
	put("cd/N.Ogg", "n");
	warmgame();
	writeall(SAVES "S0021.LBA", "first");
	if (mode == Mstep) {
		if (!stepwrite())
			fail("the jobs: none run after a write and the files to warm");
		else if (get("pref/" SAVED "S0021.LBA", buf, sizeof buf) < 0)
			fail("the files warmed before the write asked after them");
		snap();
	}
	n = settle();
	if (mode == Mstep && n != Nwarm)
		fail("the files warmed: %d where %d were due", n, Nwarm);
	holds("pref/" SAVED "S0021.LBA", "first");
	warmgame();
	n = waits;
	leavesnone();
	if (waits != n)
		fail("endwrites waited on the files to warm");
	warmgame();
	if (stepwrite())
		fail("a file warmed after endwrites");
}

/*
 * A voice bank read whole by the writer once the game opens it, a
 * megabyte a job, ahead of the files to warm, one half read among them,
 * a save asked meanwhile written between two, once where it is opened
 * twice, and what is left of it dropped by endwrites. Another file
 * opened asks for none.
 */
static void
opens(void)
{
	char buf[256];
	int n;

	put("game0/D.TXT", "d");
	putbig("game0/BIG.VOX", 5 << 19);
	opened("D.TXT");
	n = settle();
	if (mode == Mstep && n != 0)
		fail("a file opened: %d jobs where none was due", n);
	opened("BIG.VOX");
	opened("BIG.VOX");
	if (mode == Mstep) {
		if (!stepwrite())
			fail("a voice bank opened: no job");
		snap();
	}
	writeall(SAVES "S0022.LBA", "second");
	if (mode == Mstep) {
		stepwrite();
		if (get("pref/" SAVED "S0022.LBA", buf, sizeof buf) < 0)
			fail("the save waited for the rest of the voice bank");
		snap();
	}
	n = settle();
	if (mode == Mstep && n != 2)
		fail("the rest of the voice bank: %d jobs where 2 were due", n);
	putbig("game0/BIG.HQR", 5 << 19);
	warmgame();
	if (mode == Mstep)
		stepwrite();
	opened("BIG.VOX");
	if (mode == Mstep) {
		stepwrite();
		remove(host("game0/BIG.HQR"));
		n = settle();
		if (n != 3)
			fail("the voice bank opened while a file is warmed: %d jobs where 3 were due", n);
	}
	holds("pref/" SAVED "S0022.LBA", "second");
	opened("BIG.VOX");
	if (mode == Mstep)
		stepwrite();
	n = waits;
	leavesnone();
	if (waits != n)
		fail("endwrites waited on the voice bank");
	if (stepwrite())
		fail("the voice bank read after endwrites");
}

#ifndef _WIN32
static pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t cond = PTHREAD_COND_INITIALIZER;
static pthread_t writing;	/* the writer's thread, set under mutex */
static int begun;	/* the times it gave the lock up, for each job and at its end, under mutex */

/* The writer's lock, for a writer on a thread of its own. */
static void
threadhook(int op)
{
	switch (op) {
	case Wlock:
		pthread_mutex_lock(&mutex);
		break;
	case Wunlock:
		if (pthread_equal(pthread_self(), writing))
			begun++;
		pthread_mutex_unlock(&mutex);
		break;
	case Wwait:
		pthread_cond_wait(&cond, &mutex);
		break;
	case Wwake:
		pthread_cond_broadcast(&cond);
		break;
	}
}

static void*
work(void *arg)
{
	threadhook(Wlock);
	writing = pthread_self();
	threadhook(Wunlock);
	writer();
	return arg;
}

/*
 * The writer on a thread of its own, asked to end as it reads a voice
 * bank of 64 pieces: it ends after the piece in hand, and a save asked
 * just before is on the disk.
 */
static void
ends(void)
{
	pthread_t t;
	int n;

	if (mode != Mstep)
		return;
	putbig("game0/LONG.VOX", 64<<20);
	begun = 0;
	setwriter(threadhook);
	if (pthread_create(&t, NULL, work, NULL) != 0)
		fatal("no thread for the writer");
	opened("LONG.VOX");
	threadhook(Wlock);
	while (begun < 4)
		threadhook(Wwait);
	n = begun;
	threadhook(Wunlock);
	leavesnone();
	pthread_join(t, NULL);
	if (begun - n > 4)
		fail("endwrites: the writer read on for %d pieces of 64", begun - n);
	startwriter();
}
#endif

/* The listing: the layers as one, sorted whatever the case, once each, the saves' names in their own case and elsewhere 8.3 names in upper case. */
static void
listings(void)
{
	put("game1/" SAVED "b.hqr", "bb");
	put("game0/" SAVED "A.HQR", "a");
	put("pref/" SAVED "c.Hqr", "ccc");
	put("game1/" SAVED "A.HQR", "other");
	put("game0/" SAVED "long name.hqr", "x");
	put("game1/FLA/b.fla", "bb");
	put("game0/fla/A.FLA", "a");
	put("pref/Fla/c.Fla", "ccc");
	put("game1/FLA/A.FLA", "other");
	put("game0/fla/long name.fla", "x");
	put("game0/fla/TOOLONGNAME.FLA", "x");
	lists(SAVES "*.HQR", "A.HQR 1\nb.hqr 2\nc.Hqr 3\nlong name.hqr 1\n");
	lists(SAVES "*.hqr", "A.HQR 1\nb.hqr 2\nc.Hqr 3\nlong name.hqr 1\n");
	lists("FLA\\*.FLA", "A.FLA 1\nB.FLA 2\nC.FLA 3\n");
	lists(GAME "fla\\*.fla", "A.FLA 1\nB.FLA 2\nC.FLA 3\n");
}

/*
 * A listing of more entries than the found list starts with, through
 * the layers: each listed once, the first layer's, sorted.
 */
static void
many(void)
{
	char name[Npath], want[32];
	struct find_t ft;
	unsigned r;
	int n;

	for (n = 0; n < Nmany; n++) {
		snprintf(name, sizeof name, "%s/F%04d.HQR", n%2 == 0 ? "pref" : "game0", n);
		put(name, "x");
		if (n%10 == 0) {
			snprintf(name, sizeof name, "game1/f%04d.hqr", n);
			put(name, "yy");
		}
	}
	n = 0;
	r = _dos_findfirst("*.HQR", _A_NORMAL, &ft);
	while (r == 0 && n < Nmany) {
		snprintf(want, sizeof want, "F%04d.HQR", n);
		if (strcmp(ft.name, want) != 0 || ft.size != 1) {
			fail("*.HQR lists %s %lu as its entry %d, want %s 1", ft.name,
				(unsigned long)ft.size, n, want);
			return;
		}
		n++;
		r = _dos_findnext(&ft);
	}
	if (r == 0 || n != Nmany)
		fail("*.HQR lists %s%d entries, want %d", r == 0 ? "more than " : "", n, Nmany);
}

/*
 * A file's date and time as DOS's words, its year within DOS's 1980 to
 * 2107, and a time localtime cannot give DOS's first day. A time the
 * host's time_t, utime or stat gives back otherwise, as Wine's stat
 * gives back 1969's and 2110's, is passed by, and fails where
 * datecases marks it held. Every file is dated before the preferences
 * are first read.
 */
static void
dates(void)
{
	char name[Npath];
	struct find_t ft;
	struct utimbuf ut;
	struct stat st;
	time_t t;
	unsigned wdate, wtime;
	int i, dated[nelem(datecases)];

	for (i = 0; i < (int)nelem(datecases); i++) {
		t = (time_t)datecases[i].t;
		snprintf(name, sizeof name, "pref/%s", datecases[i].name);
		put(name, "x");
		ut.actime = t;
		ut.modtime = t;
		dated[i] = (long long)t == datecases[i].t && utime(host(name), &ut) == 0
			&& stat(host(name), &st) == 0 && st.st_mtime == t;
		if (!dated[i] && datecases[i].held)
			fail("%s: cannot date it %lld", name, datecases[i].t);
	}
	for (i = 0; i < (int)nelem(datecases); i++) {
		if (!dated[i])
			continue;
		if (_dos_findfirst(datecases[i].name, _A_NORMAL, &ft) != 0) {
			fail("%s lists nothing", datecases[i].name);
			continue;
		}
		dosdate((time_t)datecases[i].t, datecases[i].year, &wdate, &wtime);
		if (ft.wr_date != wdate || ft.wr_time != wtime)
			fail("%s: date %#x, time %#x, want %#x, %#x", datecases[i].name, ft.wr_date, ft.wr_time, wdate, wtime);
	}
}

/*
 * Touch, the 1990s games' own, dates a file of the preferences now, on
 * the disk and in the listing. One on its way takes its write's date,
 * the game's stays as it is in the game's directory alone, and a missing
 * one stays missing.
 */
static void
touches(void)
{
	struct find_t ft;
	unsigned wdate, wtime;
	time_t now;

	put("pref/VOX/EN_000.VOX", "voice");
	put("game0/VOX/EN_001.VOX", "the game's");
	date("pref/VOX/EN_000.VOX", Longago);
	date("game0/VOX/EN_001.VOX", Longago);
	now = time(NULL);
	Touch(GAME "VOX\\EN_000.VOX");
	if (dateof("pref/VOX/EN_000.VOX") < now - 1)
		fail("VOX\\EN_000.VOX touched: an old date on the disk");
	dosdate(dateof("pref/VOX/EN_000.VOX"), -1, &wdate, &wtime);
	if (_dos_findfirst(GAME "VOX\\EN_000.VOX", _A_NORMAL, &ft) != 0 || ft.wr_date != wdate || ft.wr_time != wtime)
		fail("VOX\\EN_000.VOX touched: listed at another date than the disk's");
	Touch(GAME "VOX\\EN_001.VOX");
	if (dateof("game0/VOX/EN_001.VOX") != Longago)
		fail("VOX\\EN_001.VOX, the game's, dated");
	missing("pref/VOX/EN_001.VOX");
	writeall(GAME "VOX\\EN_002.VOX", "new");
	Touch(GAME "VOX\\EN_002.VOX");
	holds("pref/VOX/EN_002.VOX", "new");
	if (dateof("pref/VOX/EN_002.VOX") < now - 1)
		fail("VOX\\EN_002.VOX, written and touched: an old date on the disk");
	Touch(GAME "NOVOX\\EN_009.VOX");
	if (hostdir(host("pref/NOVOX")))
		fail("NOVOX\\EN_009.VOX, missing: NOVOX made");
}

/*
 * WriteSaveGame's sequence (sources/savegame.c): the record into the
 * .TMP, its version byte and tail written through OpenReadWrite, the
 * .TMP renamed over the save.
 */
static void
savegame(char *name, const char *rec, char ver, const char *tail)
{
	char tmp[256];
	uint32_t n;
	int32_t h;

	snprintf(tmp, sizeof tmp, "%s", name);
	AddExt(tmp, "TMP");
	writeall(tmp, rec);
	if ((h = OpenReadWrite(tmp)) == 0) {
		fail("OpenReadWrite %s: no handle", tmp);
		return;
	}
	n = (uint32_t)strlen(tail);
	if (Seek(h, 0, SEEK_SET) != 0 || Write(h, &ver, 1) != 1 || Seek(h, 0, SEEK_END) <= 0
	|| Write(h, (void*)tail, n) != n)
		fail("the version and tail of %s", tmp);
	Close(h);
	after();
	renames(tmp, name, 1);
}

/* The jobs waiting run as settle runs them, the disk never holding name meanwhile with the jobs run when the test says: how many ran. */
static int
settlewithout(const char *name)
{
	char buf[8];
	int n;

	n = 0;
	if (mode != Mnone)
		while (stepwrite()) {
			n++;
			if (mode == Mstep && get(name, buf, sizeof buf) >= 0)
				fail("%s on the disk", name);
		}
	snap();
	return n;
}

/*
 * A save as WriteSaveGame writes it, seen at once and its .TMP gone.
 * With the jobs run when the test says, the .TMP's writes are dropped
 * for its rename, so that the disk holds the save alone. Then saved
 * again with the jobs done and still to be taken back, and twice before
 * they run.
 */
static void
savegames(void)
{
	int n;

	savegame("S0101.LBA", "-record one", '1', ", tail one");
	reads("S0101.LBA", "1record one, tail one");
	lacks("S0101.TMP");
	n = settlewithout("pref/S0101.TMP");
	if (mode == Mstep && n != 2)
		fail("the save's jobs: %d where 2 were due", n);
	holds("pref/S0101.LBA", "1record one, tail one");
	savegame("S0101.LBA", "-record two", '2', ", tail two");
	settlewithout("pref/S0101.TMP");
	savegame("S0101.LBA", "-record three", '3', ", tail three");
	savegame("S0101.LBA", "-record four", '4', ", four");
	reads("S0101.LBA", "4record four, four");
	lists("S0101.*", "S0101.LBA 18\n");
	n = settlewithout("pref/S0101.TMP");
	if (mode == Mstep && n != 2)
		fail("the two saves' jobs: %d where 2 were due", n);
	holds("pref/S0101.LBA", "4record four, four");
	missing("pref/S0101.TMP");
}

/* Whether Def_ReadValue2 reads key's value in LBA.CFG as want. */
static void
value(char *key, int32_t want)
{
	int32_t v;

	v = 0;
	if (!Def_ReadValue2((unsigned char*)"LBA.CFG", (unsigned char*)key, &v) || v != want)
		fail("LBA.CFG's %s: %ld, want %ld", key, (long)v, (long)want);
}

/* key's value set in LBA.CFG through Def_WriteValue. */
static void
setvalue(char *key, int32_t v)
{
	if (!Def_WriteValue((unsigned char*)"LBA.CFG", (unsigned char*)key, v))
		fail("Def_WriteValue %s: refused", key);
	after();
}

static char cfgtext[] =
	"; the preferences' own\r\n"
	"Language: English\r\n"
	"WaveVolume: 255\r\n"
	"MusicVolume: 187\r\n"
	"CDVolume: 216\r\n"
	"LineVolume: 216\r\n"
	"MasterVolume: 255\r\n"
	"End: 1\r\n";

static char *volumes[] = {"WaveVolume", "MusicVolume", "CDVolume", "LineVolume", "MasterVolume", NULL};

/*
 * The volumes' five keys written one after the other into an lba.cfg
 * spelled in lowercase, each read back by the next: the file keeps its
 * spelling, and with the jobs run when the test says, the disk gets the
 * last write alone.
 */
static void
cfgs(void)
{
	int i, n;

	put("pref/lba.cfg", cfgtext);
	put("game0/LBA.CFG", "Language: French\r\n");
	for (i = 0; volumes[i] != NULL; i++) {
		setvalue(volumes[i], 100+i);
		value(volumes[i], 100+i);
		if (i > 0)
			value(volumes[i-1], 100+i-1);
	}
	lists("*.CFG", "lba.cfg 137\n");
	n = settle();
	if (mode == Mstep && n != 1)
		fail("lba.cfg's jobs: %d where 1 was due", n);
	for (i = 0; volumes[i] != NULL; i++)
		value(volumes[i], 100+i);
	holds("pref/lba.cfg", "; the preferences' own\r\nLanguage: English\r\nWaveVolume: 100\r\nMusicVolume: 101\r\n"
		"CDVolume: 102\r\nLineVolume: 103\r\nMasterVolume: 104\r\nEnd: 1\r\n");
	holds("game0/LBA.CFG", "Language: French\r\n");
}

/*
 * lba.cfg edited outside the game while it runs, made longer, then
 * shorter: a key written after it keeps every other line of the file as
 * it is then.
 */
static void
edited(void)
{
	put("pref/LBA.CFG", "WaveVolume: 1\r\n");
	value("WaveVolume", 1);
	put("pref/LBA.CFG", "WaveVolume: 1\r\nLanguage: English\r\nMusicVolume: 2\r\n");
	setvalue("WaveVolume", 3);
	holds("pref/LBA.CFG", "WaveVolume: 3\r\nLanguage: English\r\nMusicVolume: 2\r\n");
	put("pref/LBA.CFG", "WaveVolume: 4\r\nEnd: 1\r\n");
	setvalue("WaveVolume", 5);
	holds("pref/LBA.CFG", "WaveVolume: 5\r\nEnd: 1\r\n");
}

#ifndef _WIN32
/*
 * A game directory's configuration file linked to nothing: its size 0
 * and its open failing, the lookup going on to the program's text. On
 * POSIX systems, as Windows' links need a privilege.
 */
static void
deadconfig(void)
{
	if (symlink("nowhere", host("game0/LBA.CFG")) < 0)
		fatal("cannot link %s: %s", host("game0/LBA.CFG"), strerror(errno));
	value("WaveVolume", 9);
	if (remove(host("game0/LBA.CFG")) != 0)
		fatal("cannot remove %s", host("game0/LBA.CFG"));
}
#endif

/*
 * LBA.CFG opened for reading and writing, its bytes read and left as
 * they are, which must be want: its close puts the whole file in the
 * preferences, as OpenReadWrite does a game directory's file.
 */
static void
cfgcopy(const char *want)
{
	char buf[256];
	uint32_t n;
	int32_t h;

	if ((h = OpenReadWrite("LBA.CFG")) == 0) {
		fail("OpenReadWrite LBA.CFG: no handle");
		return;
	}
	n = Read(h, buf, sizeof buf - 1);
	buf[n] = '\0';
	if (strcmp(buf, want) != 0)
		fail("OpenReadWrite LBA.CFG: \"%s\", want \"%s\"", buf, want);
	Close(h);
	after();
}

/*
 * The configuration file's places, as sys/sdl.c and sys/sys.c give
 * them: past the preferences and the game's directories, the program's
 * directory, then the program's text of it. Each answers OpenRead and
 * OpenReadWrite as the places before it lose the file, another name of
 * the root taken from the program's directory never, and Def_WriteValue
 * writes into the preferences the whole file it read, its key changed,
 * the file it read left as it was.
 */
static void
config(void)
{
	static char own[] = "; the game's\r\nLanguage: Deutsch\r\nWaveVolume: 5\r\n";
	static char beside[] = "; beside the program\r\nLanguage: Italiano\r\nWaveVolume: 7\r\n";
	static char text[] = "; the program's\r\nLanguage: English\r\nWaveVolume: 9\r\n";

	put("prog/lba.cfg", beside);
	put("prog/S0001.LBA", "the program's");
	put("game1/LBA.CFG", own);
	if (setprogdir(host("prog")) != 0)
		fail("%s refused", host("prog"));
	bindconfig("LBA.CFG", text);
	lacks("S0001.LBA");
	value("WaveVolume", 5);
	cfgcopy(own);
	holds("pref/LBA.CFG", own);
	removes("LBA.CFG", 1);
	setvalue("WaveVolume", 41);
	value("WaveVolume", 41);
	holds("pref/LBA.CFG", "; the game's\r\nLanguage: Deutsch\r\nWaveVolume: 41\r\n");
	holds("game1/LBA.CFG", own);
	removes("LBA.CFG", 1);
	value("WaveVolume", 5);
	take("game1/LBA.CFG");
	value("WaveVolume", 7);
	cfgcopy(beside);
	removes("LBA.CFG", 1);
	setvalue("WaveVolume", 43);
	holds("pref/LBA.CFG", "; beside the program\r\nLanguage: Italiano\r\nWaveVolume: 43\r\n");
	holds("prog/lba.cfg", beside);
	removes("lba.cfg", 1);
	take("prog/lba.cfg");
#ifndef _WIN32
	deadconfig();
#endif
	value("WaveVolume", 9);
	cfgcopy(text);
	removes("LBA.CFG", 1);
	setvalue("WaveVolume", 47);
	settle();
	value("WaveVolume", 47);
	holds("pref/LBA.CFG", "; the program's\r\nLanguage: English\r\nWaveVolume: 47\r\n");
	setprogdir("");
}

/*
 * The 1994 save manager's copy (sources/gamemenu.c): a free name sought
 * by FileSize past a save on the disk, one just written, one of the
 * game's directory and one just removed, then the save read whole and
 * written under it with another player's name.
 */
static void
copysave(void)
{
	static uint8_t save[] = "\003Twinsen\0the rest of the save";
	static uint8_t want[] = "\003Zoe\0the rest of the save";
	char name[16], buf[64];
	uint32_t size, n;
	uint8_t *p;
	int32_t h;
	int i, k;
	FILE *f;

	if ((f = fopen(host("pref/S0001.LBA"), "wb")) == NULL || fwrite(save, 1, sizeof save - 1, f) != sizeof save - 1
	|| fclose(f) != 0)
		fatal("cannot write %s", host("pref/S0001.LBA"));
	setfile(&last, "S0001.LBA", save, sizeof save - 1);
	put("pref/S0004.LBA", "four");
	put("game0/S0003.LBA", "three");
	writeall("S0002.LBA", "two");
	removes("S0004.LBA", 1);
	for (i = 1; i <= 4; i++) {
		snprintf(name, sizeof name, "S%04d.LBA", i);
		if (FileSize(name) == 0)
			break;
	}
	if (i != 4) {
		fail("the free name: S%04d.LBA where S0004.LBA was due", i);
		return;
	}
	p = LoadMalloc("S0001.LBA");
	size = FileSize("S0001.LBA");
	if (p == NULL || size != sizeof save - 1) {
		fail("LoadMalloc S0001.LBA");
		return;
	}
	n = (uint32_t)strlen((char*)p+1) + 1;
	if ((h = OpenWrite(name)) == 0) {
		fail("OpenWrite %s: no handle", name);
		Free(p);
		return;
	}
	Write(h, p, 1);
	Write(h, "Zoe", 4);
	Write(h, p+n+1, size-n-1);
	Close(h);
	Free(p);
	after();
	settle();
	k = readall(name, buf, sizeof buf);
	if (k != (int)sizeof want - 1 || memcmp(buf, want, sizeof want - 1) != 0)
		fail("the copy %s: %d bytes, want the %d of Zoe's save", name, k, (int)sizeof want - 1);
	lists("*.LBA", "S0001.LBA 29\nS0002.LBA 3\nS0003.LBA 5\nS0004.LBA 25\n");
}

/*
 * The CD, read alone: a write, a deletion, a rename and a date on its
 * drive refused, the preferences' file of the same name kept.
 */
static void
cd(void)
{

	put("cd/VOX/VOICE.VOX", "voice");
	put("cd/README.TXT", "readme");
	put("pref/README.TXT", "pref's readme");
	date("pref/README.TXT", Longago);
	reads("D:\\VOX\\VOICE.VOX", "voice");
	reads("D:\\README.TXT", "readme");
	refuses("D:\\VOX\\VOICE.VOX");
	refuses("D:\\NEW.TXT");
	removes("D:\\README.TXT", 0);
	renames("D:\\README.TXT", GAME "OTHER.TXT", 0);
	renames(GAME "README.TXT", "D:\\OTHER.TXT", 0);
	Touch("D:\\README.TXT");
	if (dateof("pref/README.TXT") != Longago)
		fail("Touch D:\\README.TXT dates the preferences' README.TXT");
	reads("README.TXT", "pref's readme");
	holds("cd/VOX/VOICE.VOX", "voice");
	holds("cd/README.TXT", "readme");
	holds("pref/README.TXT", "pref's readme");
	missing("cd/NEW.TXT");
	missing("pref/NEW.TXT");
	missing("pref/VOX/VOICE.VOX");
	missing("pref/OTHER.TXT");
}

/*
 * Every bind a start can make: -g and -c each given the most times the
 * port takes, then the configuration file beside the program and its
 * text, the last game directory's and the last CD's files read.
 */
static void
binds(void)
{
	char dir[Ngame+Ncd][Npath], name[64], pref[Npath], *game[Ngame], *cds[Ncd];
	int i;

	for (i = 0; i < Ngame+Ncd; i++) {
		snprintf(name, sizeof name, i < Ngame ? "g%d/G%d.TXT" : "c%d/C%d.TXT", i, i);
		put(name, name);
		snprintf(name, sizeof name, i < Ngame ? "g%d" : "c%d", i);
		strcpy(dir[i], host(name));
		if (i < Ngame)
			game[i] = dir[i];
		else
			cds[i-Ngame] = dir[i];
	}
	put("prog/GAME.CFG", "the program's");
	strcpy(pref, host("pref"));
	if (setprogdir(host("prog")) != 0)
		fail("%s refused", host("prog"));
	setdirs(pref, game, Ngame, cds, Ncd);
	bindconfig("GAME.CFG", "the text");
	reads("G7.TXT", "g7/G7.TXT");
	reads("D:\\C15.TXT", "c15/C15.TXT");
	reads("GAME.CFG", "the program's");
	setprogdir("");
}

/*
 * A Save bound read only over the saves', as an install's: a write over
 * one of its files goes to the preferences, whose copy lists in its
 * place, in its own spelling, and a removal takes the preferences' copy
 * alone.
 */
static void
bound(void)
{
	char dir[Npath], err[256];

	put("install/Save/En prison.LBA", "theirs");
	put("install/Save/Zoe 31 .LBA", "their zoe");
	put("install/Save/Parachutes.LBA", "their ten");
	put("pref/" SAVED "ZOE 31 .LBA", "ours, zoe");
	snprintf(dir, sizeof dir, "%s", host("install/Save"));
	if (bindpath(0, SAVEDIR, dir, err, sizeof err) < 0) {
		fail("bindpath %s: %s", dir, err);
		return;
	}
	lists(SAVES "*.LBA", "En prison.LBA 6\nParachutes.LBA 9\nZOE 31 .LBA 9\n");
	reads(SAVES "En prison.LBA", "theirs");
	writeall(SAVES "En prison.LBA", "ours alone");
	reads(SAVES "En prison.LBA", "ours alone");
	lists(SAVES "*.LBA", "En prison.LBA 10\nParachutes.LBA 9\nZOE 31 .LBA 9\n");
	holds("pref/" SAVED "En prison.LBA", "ours alone");
	holds("install/Save/En prison.LBA", "theirs");
	removes(SAVES "Parachutes.LBA", 0);
	holds("install/Save/Parachutes.LBA", "their ten");
	removes(SAVES "En prison.LBA", 1);
	reads(SAVES "En prison.LBA", "theirs");
	lists(SAVES "*.LBA", "En prison.LBA 6\nParachutes.LBA 9\nZOE 31 .LBA 9\n");
	missing("pref/" SAVED "En prison.LBA");
	holds("install/Save/En prison.LBA", "theirs");
}

/*
 * Game paths folded as DOS folds them, so that .. stays within the
 * preferences and the game's directories, a file on its way to the disk
 * is read through a doubled separator and written through one, and a
 * path longer than the port's 1024 bytes is refused.
 */
static void
folds(void)
{
	static char toolong[Npath + 64];

	put("OUT.TXT", "outside");
	lacks("..\\OUT.TXT");
	lacks("SUB\\..\\..\\OUT.TXT");
	put("game0/IN.TXT", "game0's");
	reads("SUB\\..\\.\\IN.TXT", "game0's");
	writeall("SUB\\F.TXT", "f");
	reads("SUB\\\\F.TXT", "f");
	reads("SUB\\.\\F.TXT", "f");
	writeall(".\\SUB\\\\G.TXT", "g");
	lists("SUB\\..\\SUB\\*.TXT", "F.TXT 1\nG.TXT 1\n");
	holds("pref/SUB/F.TXT", "f");
	holds("pref/SUB/G.TXT", "g");
	/* the root stays the root */
	reads("..\\IN.TXT", "game0's");
	reads("C:\\SUB\\..\\IN.TXT", "game0's");
	writeall("..\\NEW.TXT", "new");
	holds("pref/NEW.TXT", "new");
	missing("NEW.TXT");
	holds("OUT.TXT", "outside");
	memset(toolong, 'A', sizeof toolong - 1);
	lacks(toolong);
	refuses(toolong);
}

/*
 * A write the disk refuses, a directory made where the save goes once
 * the saves' was read: the game reads the save, the failure is printed
 * once, and the bytes are kept and tried again at the next write and at
 * the end, endwrites naming the file and the reason, until the disk
 * takes them. Written again once it does, the save is the last one.
 */
static void
refused(void)
{
	int n;

	put("pref/" SAVED "A.LBA", "a");
	lists(SAVES "*.LBA", "A.LBA 1\n");
	mkdirs(host("pref/" SAVED "B.LBA"));
	mkdirs(host("pref/" SAVED "C.LBA"));
	capture();
	writeall(SAVES "B.LBA", "bytes");
	reads(SAVES "B.LBA", "bytes");
	settle();
	reads(SAVES "B.LBA", "bytes");
	lists(SAVES "*.LBA", "A.LBA 1\nB.LBA 5\n");
	writeall(SAVES "D.LBA", "another");
	holds("pref/" SAVED "D.LBA", "another");
	leaves(SAVED "B.LBA");
	leaves(SAVED "B.LBA");
	take("pref/" SAVED "B.LBA");
	leavesnone();
	snap();
	n = captured("lba: writing " SAVED "B.LBA: ");
	if (n != 1)
		fail("the failure of B.LBA printed %d times", n);
	holds("pref/" SAVED "B.LBA", "bytes");
	take("pref/" SAVED "C.LBA");
	startwriter();
	lists(SAVES "*.LBA", "A.LBA 1\nB.LBA 5\nD.LBA 7\n");
	mkdirs(host("pref/" SAVED "C.LBA"));
	capture();
	writeall(SAVES "C.LBA", "first");
	settle();
	take("pref/" SAVED "C.LBA");
	writeall(SAVES "D.LBA", "the next write");
	holds("pref/" SAVED "C.LBA", "first");
	n = captured("lba: writing " SAVED "C.LBA: ");
	if (n != 1)
		fail("the failure of C.LBA printed %d times", n);
	writeall(SAVES "C.LBA", "again");
	reads(SAVES "C.LBA", "again");
	holds("pref/" SAVED "C.LBA", "again");
}

/*
 * A rename whose write fails, the target a directory the view has not
 * seen: the failure printed, and the source kept on the disk, where the
 * next run finds the save, until the write is done. The view has it
 * moved for this run.
 */
static void
renamefail(void)
{
	int n;

	writeall(SAVES "S0010.LBA", "ten");
	settle();
	mkdirs(host("pref/" SAVED "S0011.LBA"));
	capture();
	renames(SAVES "S0010.LBA", SAVES "S0011.LBA", 1);
	settle();
	reads(SAVES "S0011.LBA", "ten");
	lacks(SAVES "S0010.LBA");
	lists(SAVES "*.LBA", "S0011.LBA 3\n");
	holds("pref/" SAVED "S0010.LBA", "ten");
	leaves(SAVED "S0011.LBA");
	holds("pref/" SAVED "S0010.LBA", "ten");
	n = captured("lba: writing " SAVED "S0011.LBA: ");
	if (n != 1)
		fail("the rename's failure printed %d times", n);
	take("pref/" SAVED "S0011.LBA");
	leavesnone();
	snap();
	holds("pref/" SAVED "S0011.LBA", "ten");
	missing("pref/" SAVED "S0010.LBA");
}

/*
 * A file put in the preferences while a write the disk refused waits to
 * be tried again: freshen finds it, so that a key goes in that one.
 */
static void
putlater(void)
{
	put("pref/" SAVED "A.LBA", "a");
	lacks(GAME "SET.CFG");
	lists(SAVES "*.LBA", "A.LBA 1\n");
	mkdirs(host("pref/" SAVED "B.LBA"));
	capture();
	writeall(SAVES "B.LBA", "bytes");
	settle();
	put("pref/SET.CFG", "theirs");
	if (!freshen(GAME "SET.CFG"))
		fail("freshen: SET.CFG unknown");
	reads(GAME "SET.CFG", "theirs");
	reads(SAVES "B.LBA", "bytes");
	take("pref/" SAVED "B.LBA");
	leavesnone();
	snap();
	captured("lba: writing " SAVED "B.LBA: ");
	holds("pref/" SAVED "B.LBA", "bytes");
	holds("pref/SET.CFG", "theirs");
}

/*
 * Files put in the preferences, edited or taken out outside the game
 * while it runs: a file's bytes and its size are the disk's, one taken
 * out opens none, a listing finds the new ones once the game's writes
 * are done, and a directory made outside takes the game's files, as one
 * taken away does, made again.
 */
static void
outside(void)
{
	put("pref/" SAVED "A.LBA", "a");
	put("pref/" SAVED "B.LBA", "b");
	lists(SAVES "*.LBA", "A.LBA 1\nB.LBA 1\n");
	put("pref/" SAVED "A.LBA", "edited, longer");
	sizes(SAVES "A.LBA", 14);
	reads(SAVES "A.LBA", "edited, longer");
	put("pref/" SAVED "C.LBA", "put in");
	lists(SAVES "*.LBA", "A.LBA 14\nB.LBA 1\nC.LBA 6\n");
	reads(SAVES "C.LBA", "put in");
	take("pref/" SAVED "B.LBA");
	lacks(SAVES "B.LBA");
	renames(SAVES "B.LBA", SAVES "F.LBA", 0);
	lists(SAVES "*.LBA", "A.LBA 14\nC.LBA 6\n");
	writeall(SAVES "D.LBA", "d");
	put("pref/" SAVED "E.LBA", "e");
	settle();
	lists(SAVES "*.LBA", "A.LBA 14\nC.LBA 6\nD.LBA 1\nE.LBA 1\n");
	put("pref/NEW/X.TXT", "x");
	writeall(GAME "NEW\\Y.TXT", "y");
	holds("pref/NEW/Y.TXT", "y");
	reads(GAME "NEW\\X.TXT", "x");
	lists(GAME "NEW\\*.TXT", "X.TXT 1\nY.TXT 1\n");
	take("pref/NEW/X.TXT");
	take("pref/NEW/Y.TXT");
	take("pref/NEW");
	writeall(GAME "NEW\\Z.TXT", "z");
	holds("pref/NEW/Z.TXT", "z");
	put("pref/NEW/Z.TXT", "edited");
	reads(GAME "NEW\\Z.TXT", "edited");
}

/*
 * Preferences whose directory is missing, made with those leading to
 * it, and preferences that lie below a file, which refuse each write, a
 * line printed, prefready saying why, until the file is gone.
 */
static void
made(void)
{
	char pref[Npath], g0[Npath], err[2*Npath], *game[1];
	int n;

	strcpy(g0, host("game0"));
	game[0] = g0;
	strcpy(pref, host("new/deep/pref"));
	setdirs(pref, game, 1, NULL, 0);
	if (prefready(err, sizeof err) < 0)
		fail("prefready: %s", err);
	writeall(SAVES "S0001.LBA", "one");
	holds("new/deep/pref/" SAVED "S0001.LBA", "one");
	put("blocked", "a file");
	strcpy(pref, host("blocked/pref"));
	setdirs(pref, game, 1, NULL, 0);
	if (prefready(err, sizeof err) == 0)
		fail("prefready: 0 below a file");
	else if (strstr(err, pref) == NULL)
		fail("prefready: \"%s\" names no %s", err, pref);
	capture();
	refuses(SAVES "S0002.LBA");
	n = captured("lba: ");
	if (n != 2)
		fail("the two refusals: %d lines", n);
	take("blocked");
	writeall(SAVES "S0002.LBA", "two");
	holds("blocked/pref/" SAVED "S0002.LBA", "two");
}

/*
 * The voice cache (sources/message.c), a directory of the preferences:
 * its files written whole as the saves are, found by their path
 * whatever the case of its directory, listed in VOX alone, in upper
 * case as DOS listed them, the game's directory's beside, and deleted.
 * A write makes the directories leading to its file.
 */
static void
voices(void)
{
	put("pref/VOX/en_002.vox", "two");
	put("pref/EN_009.VOX", "nine");
	put("game0/vox/fr_000.Vox", "fr");
	writeall(GAME "VOX\\EN_000.VOX", "zero");
	writeall("vox\\EN_001.VOX", "one");
	lists(GAME "VOX\\*.VOX", "EN_000.VOX 4\nEN_001.VOX 3\nEN_002.VOX 3\nFR_000.VOX 2\n");
	reads("vox\\en_000.vox", "zero");
	writeall(GAME "NEW\\DIR\\EN_000.VOX", "new");
	lists(GAME "NEW\\DIR\\*.VOX", "EN_000.VOX 3\n");
	settle();
	if (!hostdir(host("pref/NEW/DIR")))
		fail("NEW\\DIR: not on the disk");
	removes(GAME "VOX\\EN_000.VOX", 1);
	removes("vox\\EN_001.VOX", 1);
	lists(GAME "VOX\\*.VOX", "EN_002.VOX 3\nFR_000.VOX 2\n");
	holds("pref/VOX/en_002.vox", "two");
	holds("pref/NEW/DIR/EN_000.VOX", "new");
	missing("pref/VOX/EN_000.VOX");
	missing("pref/VOX/EN_001.VOX");
}

/*
 * A file's handle in memory: a write past its end filling with zeros,
 * seeks refused before 0 and past 2^31-1, writes past 64 MB refused,
 * reads past its end giving none, and those its open leaves out
 * refused, an empty file written, bytes on their way kept by the read
 * that opened them, and a 33rd handle refused.
 * A path asked of bytes on their way waits for them, and LoadMalloc
 * gives its block back when no handle is left to open its file.
 */
static void
handles(void)
{
	char b[64], path[Npath], *all;
	int32_t h, hs[Nport];
	void *p, *m, *r;
	int i;

	put("game0/G.HQR", "the game's hqr");
	if ((h = OpenWrite(SAVES "H.LBA")) == 0) {
		fail("OpenWrite H.LBA: no handle");
		return;
	}
	if (Write(h, "0123456789", 10) != 10)
		fail("H.LBA: a write of 10 bytes");
	if (Seek(h, 20, SEEK_SET) != 20 || Write(h, "abcde", 5) != 5)
		fail("H.LBA: a write past its end");
	if (Seek(h, -1, SEEK_SET) != -1 || Seek(h, 0, SEEK_CUR) != 25)
		fail("H.LBA: a seek before its start taken, or its place lost");
	if (Seek(h, -5, SEEK_END) != 20 || Seek(h, 0, 3) != -1)
		fail("H.LBA: a seek from its end, or of no mode");
	if (Read(h, b, 4) != denied)
		fail("H.LBA, opened to write: a read succeeds");
	if (Seek(h, INT32_MAX, SEEK_SET) != INT32_MAX || Seek(h, 1, SEEK_CUR) != -1)
		fail("H.LBA: a seek to 2^31-1 refused, or one past it taken");
	if (Write(h, "x", 1) != denied)
		fail("H.LBA: a write past 64 MB succeeds");
	if (Seek(h, Maxfile-4, SEEK_SET) != Maxfile-4 || Write(h, "xxxxxxxx", 8) != denied)
		fail("H.LBA: a write across 64 MB succeeds");
	if (Write(h, "x", 0) != 0)
		fail("H.LBA: a write of nothing gives bytes");
	Close(h);
	after();
	if ((h = OpenRead(SAVES "H.LBA")) == 0) {
		fail("OpenRead H.LBA: no handle");
		return;
	}
	/* -1 reads 16000000 bytes, which the buffer must hold */
	all = malloc(16000000);
	if (all == NULL)
		fatal("no memory");
	if (Read(h, all, 0xFFFFFFFF) != 25 || memcmp(all, "0123456789\0\0\0\0\0\0\0\0\0\0abcde", 25) != 0)
		fail("H.LBA: read to its end, not its 25 bytes with their hole of zeros");
	free(all);
	if (Read(h, b, 1) != 0 || Seek(h, 100, SEEK_SET) != 100 || Read(h, b, 1) != 0)
		fail("H.LBA: a read at its end or past it gives bytes");
	if (Seek(h, 3, SEEK_SET) != 3 || Read(h, b, 4) != 4 || memcmp(b, "3456", 4) != 0)
		fail("H.LBA: a read from 3");
	if (Write(h, "x", 1) != denied)
		fail("H.LBA, opened to read: a write succeeds");
	Close(h);
	if (Read(h, b, 1) != denied || Write(h, "x", 1) != denied || Seek(h, 0, SEEK_SET) != -1)
		fail("H.LBA: read, written or sought once closed");
	h = OpenRead(SAVES "H.LBA");
	if (mode == Mstep) {
		writeall(SAVES "H.LBA", "the second bytes of H");
		if (Read(h, b, sizeof b) != 25 || memcmp(b, "0123456789", 10) != 0)
			fail("H.LBA: the copy a read took of bytes on their way");
	}
	Close(h);
	writeall(SAVES "H.LBA", "the second bytes of H");
	writeall(SAVES "Z.LBA", "");
	sizes(SAVES "Z.LBA", 0);
	reads(SAVES "Z.LBA", "");
	if ((h = OpenReadWrite(SAVES "H.LBA")) == 0 || Seek(h, 2, SEEK_SET) != 2 || Write(h, "ZZ", 2) != 2
	|| Read(h, b, 2) != 2 || memcmp(b, "se", 2) != 0)
		fail("OpenReadWrite H.LBA: a write at 2, a read after it");
	if (h != 0) {
		Close(h);
		after();
	}
	reads(SAVES "H.LBA", "thZZsecond bytes of H");
	writeall("R.LBA", "the bytes of r");
	if (readpath("R.LBA", path, sizeof path) < 0 || get("pref/R.LBA", b, sizeof b) != 14
	|| strcmp(b, "the bytes of r") != 0)
		fail("readpath R.LBA: its bytes not on the disk");
	if (mode == Mstep)
		snap();
	for (i = 0; i < Nport; i++)
		if ((hs[i] = OpenRead(i%2 == 0 ? SAVES "H.LBA" : "G.HQR")) == 0)
			fail("handle %d refused", i+1);
	if (OpenRead(SAVES "H.LBA") != 0 || OpenRead("G.HQR") != 0)
		fail("a 33rd handle opens");
	refuses(SAVES "Y.LBA");
	refuses(SAVES "H.LBA");
	m = Malloc(30);
	Free(m);
	p = LoadMalloc("H.LBA");
	r = Malloc(30);
	if (p != NULL || r != m)
		fail("LoadMalloc's block kept with no handle left");
	Free(r);
	for (i = 0; i < Nport; i++)
		if (hs[i] != 0)
			Close(hs[i]);
	after();
	holds("pref/" SAVED "H.LBA", "thZZsecond bytes of H");
	holds("pref/" SAVED "Z.LBA", "");
	missing("pref/" SAVED "Y.LBA");
}

/*
 * A run's start: the private files runs ended in their write left, a
 * minute old, removed as their directory is first read, v0.1.0's among
 * them, whose names hold no process's number, and a younger one, another
 * run's on its way to the disk, kept and out of the lists. The
 * preferences' test of a new file removes its own.
 */
static void
start(void)
{
	put("pref/ONE.TXT", "one");
	put("pref/.lbaw-ONE.TXT.new", "half");
	put("pref/" SAVED "S0001.LBA", "one");
	put("pref/" SAVED ".lbaw-7-S0001.LBA.new", "half");
	put("pref/" SAVED ".lbaw-7-S0002.LBA.new", "on its way");
	date("pref/.lbaw-ONE.TXT.new", time(NULL) - 90);
	date("pref/" SAVED ".lbaw-7-S0001.LBA.new", time(NULL) - 90);
	reads("ONE.TXT", "one");
	lists(SAVES "*.LBA", "S0001.LBA 3\n");
	lists(SAVES "*.new", "");
	missing("pref/.lbaw-ONE.TXT.new");
	missing("pref/" SAVED ".lbaw-7-S0001.LBA.new");
	writeall(SAVES "S0001.LBA", "one again");
	holds("pref/" SAVED "S0001.LBA", "one again");
	holds("pref/" SAVED ".lbaw-7-S0002.LBA.new", "on its way");
	writeall("ONE.TXT", "one again");
	settle();
	if (privates("pref") != (SAVED[0] == '\0' ? 1 : 0))
		fail("%d private files left in the preferences", privates("pref"));
}

/*
 * Two runs that write one file at once: each goes through a private name
 * of its own, which its process's number makes. Directories take the
 * names without one here, where a write would be refused.
 */
static void
tworuns(void)
{
	mkdirs(host("pref/.lbaw-S0001.LBA.new"));
	mkdirs(host("pref/.lbaw-probe.new"));
	writeall("S0001.LBA", "ours");
	holds("pref/S0001.LBA", "ours");
	take("pref/.lbaw-S0001.LBA.new");
	take("pref/.lbaw-probe.new");
}

/*
 * The saves' names, listed in their own case whatever their length and
 * their spaces, read whatever their case, written over, renamed and
 * deleted: a date, YYYYMMDDhhmmss.LBA, and a quick save's
 * .LBA_quick.LBA after it, as DotEmu names its own, or a player's words.
 * Elsewhere a name fits 8.3, and a writer's private file in the game's
 * directory, which no run removes, stays out of the lists.
 */
static void
longnames(void)
{
	put("pref/" SAVED "20200509161619.LBA", "dated");
	put("pref/" SAVED "20200509161619.LBA_quick.LBA", "quick");
	put("pref/" SAVED "Cochons.LBA", "short");
	put("pref/" SAVED "En prison.LBA", "spaced");
	put("pref/" SAVED ".x.LBA", "dot");
	put("pref/" SAVED "shoot/lba00001.pcx", "shot");
	put("pref/" SAVED "shoot/long shot.pcx", "long");
	put("game0/" SAVED "Zoe 31 .LBA", "a space before the dot");
	put("game1/" SAVED "Parachutes.LBA", "ten");
	put("game0/" SAVED ".lbaw-7-S0002.LBA.new", "half");
	put("pref/VOX/EN_000.VOX", "voice");
	put("pref/VOX/EN_0000000.VOX", "long voice");
	put("pref/VOX/long voice.vox", "long");
	lists(SAVES "*.LBA", ".x.LBA 3\n20200509161619.LBA 5\n20200509161619.LBA_quick.LBA 5\nCochons.LBA 5\n"
		"En prison.LBA 6\nParachutes.LBA 3\nZoe 31 .LBA 22\n");
	listsattr(SAVES "s*.*", _A_SUBDIR, "shoot 0 dir\n");
	lists(SAVES "shoot\\*.PCX", "LBA00001.PCX 4\n");
	lists(GAME "VOX\\*.VOX", "EN_000.VOX 5\n");
	reads(SAVES "PARACHUTES.LBA", "ten");
	reads(SAVES "ZOE 31 .LBA", "a space before the dot");
	reads(SAVES "20200509161619.lba", "dated");
	writeall(SAVES "20200509161619.LBA_quick.LBA", "quick again");
	reads(SAVES "20200509161619.LBA_quick.LBA", "quick again");
	renames(SAVES "20200509161619.LBA", SAVES "En prison bis.LBA", 1);
	renames(SAVES "En prison bis.LBA", SAVES "20200509161619.lba", 1);
	removes(SAVES "20200509161619.LBA_quick.LBA", 1);
	lists(SAVES "2*.LBA", "20200509161619.lba 5\n");
	holds("pref/" SAVED "20200509161619.lba", "dated");
	missing("pref/" SAVED "20200509161619.LBA_quick.LBA");
	missing("pref/" SAVED "En prison bis.LBA");
}

#ifndef _WIN32
/*
 * The saves' longest name, whose private name fills a host's 255 bytes,
 * listed and written back, and a name a character longer and those
 * holding a \ or a : left out of the lists. On POSIX systems, as
 * Windows' paths take 260 bytes whole.
 */
static void
longest(void)
{
	char longname[Nsave+1], over[Nsave+2], path[Npath], want[Npath];

	memset(longname, 'L', Nsave-4);
	memcpy(longname+Nsave-4, ".LBA", 5);
	memset(over, 'O', Nsave+1-4);
	memcpy(over+Nsave+1-4, ".LBA", 5);
	snprintf(path, sizeof path, "pref/" SAVED "%s", longname);
	put(path, "longest");
	snprintf(path, sizeof path, "pref/" SAVED "%s", over);
	put(path, "over");
	put("pref/" SAVED "a\\b.LBA", "a backslash");
	put("pref/" SAVED "a:b.LBA", "a colon");
	snprintf(want, sizeof want, "%s 7\n", longname);
	lists(SAVES "*.LBA", want);
	snprintf(path, sizeof path, SAVES "%s", over);
	refuses(path);
	snprintf(path, sizeof path, SAVES "%s", longname);
	writeall(path, "written back");
	snprintf(want, sizeof want, "%s 12\n", longname);
	lists(SAVES "*.LBA", want);
	snprintf(path, sizeof path, "pref/" SAVED "%s", longname);
	holds(path, "written back");
}

/*
 * Read only preferences: a file opened to write refused, as fopen did,
 * a line printed each time, and taken once they are writable again. The
 * test makes them so on POSIX systems, as a user other than root.
 */
static void
readonlypref(void)
{
	int n;

	if (geteuid() == 0)
		return;
	put("pref/S0001.LBA", "one");
	snprintf(readonly, sizeof readonly, "%s", host("pref"));
	if (chmod(readonly, 0555) < 0)
		fatal("cannot make %s read only", readonly);
	capture();
	refuses("S0001.LBA");
	refuses("S0002.LBA");
	if (Def_WriteValue((unsigned char*)"LBA.CFG", (unsigned char*)"WaveVolume", 1))
		fail("Def_WriteValue in preferences that take no file succeeds");
	n = captured("lba: ");
	if (n < 4)
		fail("four refusals: %d lines", n);
	after();
	settle();
	reads("S0001.LBA", "one");
	if (chmod(readonly, 0755) < 0)
		fatal("cannot make %s writable", readonly);
	readonly[0] = '\0';
	holds("pref/S0001.LBA", "one");
	writeall("S0001.LBA", "one again");
	holds("pref/S0001.LBA", "one again");
}

/*
 * Preferences the host withholds for a while, as those of a network's
 * folder: a folder it refuses to list takes no write, which would go
 * over a file the game knows nothing of, and freshen says so, and a file
 * it says nothing of is there and refuses to open. The game has both
 * again once the host gives them, the directories too. A folder listed
 * before is as it was then while it refuses to be listed again. On POSIX
 * systems, as a user other than root.
 */
static void
withheld(void)
{
	int n;

	if (geteuid() == 0)
		return;
	put("pref/ONE.TXT", "theirs");
	put("pref/NEW/X.TXT", "x");
	snprintf(readonly, sizeof readonly, "%s", host("pref"));
	if (chmod(readonly, 0300) < 0)
		fatal("cannot withhold %s's list", readonly);
	capture();
	refuses("ONE.TXT");
	if (freshen(GAME "ONE.TXT"))
		fail("freshen: the files of a folder withheld known");
	n = captured("lba: ");
	if (n != 3)
		fail("three refusals: %d lines", n);
	if (chmod(readonly, 0400) < 0)
		fatal("cannot withhold %s's files", readonly);
	lists("*.TXT", "ONE.TXT 1\n");
	sizes("ONE.TXT", 1);
	if (OpenRead("ONE.TXT") != 0)
		fail("a file withheld opens");
	if (chmod(readonly, 0755) < 0)
		fatal("cannot give %s back", readonly);
	reads(GAME "NEW\\X.TXT", "x");
	reads("ONE.TXT", "theirs");
	sizes("ONE.TXT", 6);
	writeall("ONE.TXT", "ours");
	holds("pref/ONE.TXT", "ours");
	put("pref/TWO.TXT", "two");
	if (chmod(readonly, 0300) < 0)
		fatal("cannot withhold %s's list again", readonly);
	lists("*.TXT", "ONE.TXT 4\n");
	reads("ONE.TXT", "ours");
	capture();
	if (!freshen(GAME "ONE.TXT") || freshen(GAME "TWO.TXT"))
		fail("freshen: ONE.TXT unknown or TWO.TXT known");
	captured("lba: TWO.TXT: ");
	if (chmod(readonly, 0755) < 0)
		fatal("cannot give %s back", readonly);
	readonly[0] = '\0';
	lists("*.TXT", "ONE.TXT 4\nTWO.TXT 3\n");
}

/* The link name made under the case's directory, leading to to. */
static void
linkto(const char *name, const char *to)
{
	if (symlink(to, host(name)) != 0)
		fatal("cannot link %s: %s", host(name), strerror(errno));
	snap();
}

/*
 * A file of the preferences that is a link, as a player who keeps the
 * settings elsewhere makes one: written where it leads, the link left.
 * One that leads to itself is as missing, and the file written takes its
 * place, as it does that of a link to where nothing can be written, as
 * into a store of settings held read only, the file there left. That one
 * as a user other than root.
 */
static void
links(void)
{
	struct stat st;

	put("real/S0001.LBA", "theirs");
	linkto("pref/S0001.LBA", "../real/S0001.LBA");
	put("game0/LOOP.TXT", "the game's");
	linkto("pref/LOOP.TXT", "LOOP.TXT");
	put("store/SET.CFG", "theirs");
	linkto("pref/SET.CFG", "../store/SET.CFG");
	reads("S0001.LBA", "theirs");
	writeall("S0001.LBA", "ours");
	holds("real/S0001.LBA", "ours");
	if (lstat(host("pref/S0001.LBA"), &st) != 0 || !S_ISLNK(st.st_mode))
		fail("pref/S0001.LBA: a file in the link's place");
	reads("LOOP.TXT", "the game's");
	writeall("LOOP.TXT", "ours");
	holds("pref/LOOP.TXT", "ours");
	if (geteuid() == 0)
		return;
	snprintf(readonly, sizeof readonly, "%s", host("store"));
	if (chmod(readonly, 0555) < 0)
		fatal("cannot make %s read only", readonly);
	reads("SET.CFG", "theirs");
	writeall("SET.CFG", "ours");
	holds("pref/SET.CFG", "ours");
	holds("store/SET.CFG", "theirs");
	if (chmod(readonly, 0755) < 0)
		fatal("cannot make %s writable", readonly);
	readonly[0] = '\0';
}
#endif

#ifdef _WIN32
/* The handle arg closed a fifth of a second later. */
static DWORD WINAPI
letgo(void *arg)
{
	Sleep(200);
	CloseHandle(arg);
	return 0;
}

/*
 * A save another program holds for itself, as an antivirus does one just
 * written: the game's open waits until it is let go. On Windows alone,
 * where an open can hold a file.
 */
static void
heldsave(void)
{
	HANDLE h, t;

	put("pref/" SAVED "A.LBA", "held");
	h = CreateFileA(host("pref/" SAVED "A.LBA"), GENERIC_READ, 0, NULL, OPEN_EXISTING, 0, NULL);
	if (h == INVALID_HANDLE_VALUE)
		fatal("cannot hold %s: error %lu", host("pref/" SAVED "A.LBA"), GetLastError());
	t = CreateThread(NULL, 0, letgo, h, 0, NULL);
	if (t == NULL)
		fatal("cannot start a thread: error %lu", GetLastError());
	reads(SAVES "A.LBA", "held");
	WaitForSingleObject(t, INFINITE);
	CloseHandle(t);
}

/*
 * The preferences' folder held by another program for itself, so that it
 * refuses to be listed: freshen says that its files are unknown, for no
 * key to go in the game's own settings in their place, until it is let
 * go. On Windows alone, where an open can hold a folder.
 */
static void
heldpref(void)
{
	HANDLE h;
	int n;

	put("pref/SET.CFG", "theirs");
	h = CreateFileA(host("pref"), GENERIC_READ, 0, NULL, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, NULL);
	if (h == INVALID_HANDLE_VALUE)
		fatal("cannot hold %s: error %lu", host("pref"), GetLastError());
	capture();
	if (freshen(GAME "SET.CFG"))
		fail("freshen: the files of a folder held known");
	n = captured("lba: SET.CFG: ");
	if (n != 1)
		fail("a refusal: %d lines", n);
	CloseHandle(h);
	if (!freshen(GAME "SET.CFG"))
		fail("freshen: SET.CFG unknown");
	reads("SET.CFG", "theirs");
}
#endif

/* The preferences a case made read only made writable again, the test ended in that case. */
static void
writable(void)
{
#ifndef _WIN32
	if (readonly[0] != '\0')
		chmod(readonly, 0755);
#endif
}

/*
 * DOS's search: *.* taking a name without an extension, as DOS matches
 * the name and the extension each, a ? a character or none, a * the rest
 * whatever follows it, the 8.3 names alone but in the saves', in upper
 * case, directories with _A_SUBDIR alone, and a pattern too long for a
 * path DOS's path not found.
 */
static void
searches(void)
{
	static char toolong[2*Npath];
	struct find_t ft;

	put("game0/NOEXT", "x");
	put("pref/S0001.LBA", "one");
	put("pref/VOX/en_000.vox", "x");
	put("pref/VOX/long voice.vox", "x");
	put("pref/VOX/ABCDEFGHIJ.X", "x");
	mkdirs(host("pref/SUB"));
	lists("*.*", "NOEXT 1\nS0001.LBA 3\n");
	listsattr(GAME "*.*", _A_SUBDIR, "NOEXT 1\nS0001.LBA 3\nSUB 0 dir\nVOX 0 dir\n");
	lists(GAME "VOX\\*.*", "EN_000.VOX 1\n");
	lists(GAME "NODIR\\*.*", "");
	memset(toolong, 'x', sizeof toolong - 1);
	if (_dos_findfirst(toolong, _A_NORMAL, &ft) != 3)
		fail("a pattern of %d bytes: not DOS's path not found", (int)strlen(toolong));
	put("game0/A.TXT", "a");
	put("game0/AB.TXT", "ab");
	writeall("ABC.TXT", "abc");
	lists("A?.TXT", "A.TXT 1\nAB.TXT 2\n");
	lists("A*C.TXT", "A.TXT 1\nAB.TXT 2\nABC.TXT 3\n");
	lists("?.TXT", "A.TXT 1\n");
}

#ifndef _WIN32
/* A directory below dir whose path has len bytes, made, its path in out, which holds Npath bytes. */
static void
deepdir(char *out, const char *dir, size_t len)
{
	size_t k, part;

	k = strlen(dir);
	if (k + 2 > len || len >= Npath)
		fatal("%s: no room for a directory of %lu bytes", dir, (unsigned long)len);
	memcpy(out, dir, k + 1);
	while (k < len) {
		if (len - k <= 201)
			part = len - k - 1;
		else
			part = len - k - 3 < 200 ? len - k - 3 : 200;
		out[k++] = '/';
		memset(out + k, 'd', part);
		k += part;
		out[k] = '\0';
		mkdirs(out);
	}
}

/* The host's file name in the host's directory dir written with s, its path past Npath bytes if need be. */
static void
putat(const char *dir, const char *name, const char *s)
{
	char path[2*Npath];
	FILE *f;

	snprintf(path, sizeof path, "%s/%s", dir, name);
	if ((f = fopen(path, "wb")) == NULL || fputs(s, f) == EOF || fclose(f) != 0)
		fatal("cannot write %s", path);
}

/*
 * A game directory at the edge of the port's paths, before game1: its
 * LONG.CFG read while the file's path fits in 1024 bytes, and past that
 * game1's, where the name cut to fit, LONG.CF, or the directory itself
 * would be read. Then preferences of 1018 bytes, where LONGDIR is too
 * long a part and X after it fits: LONGDIR\X read from game0, its X
 * left unread, and a write of it refused. Then preferences whose saves'
 * directory has 1010 bytes and holds A.LBA and a save of 27 characters,
 * whose path runs past the port's 1024 bytes: *.LBA lists A.LBA alone,
 * never the long save with the size of the file its name cut to fit
 * names. Then the program's directory: one too long for the port's paths
 * refused, the one before kept, its configuration file read there while
 * its path fits the port's 1024 bytes, the program's text past that.
 */
static void
longpath(void)
{
	static size_t lens[] = {1014, 1015, 1022, 1023};
	static char toolong[2*Npath];
	char deep[Npath], save[Npath], g0[Npath], g1[Npath], cd[Npath], pref[Npath], *game[2], *cds[1];
	int i, n;

#ifdef __APPLE__
	/* Darwin caps paths at 1024 bytes, so it cannot make the full boundary fixtures. */
	if (pathconf("/", _PC_PATH_MAX) <= Npath + 10) {
		puts("filestest: longpath skipped (Darwin PATH_MAX is too short for the fixtures)");
		return;
	}
#endif
	put("game0/LONGDIR/X", "game0's");
	put("game1/LONG.CFG", "game1's");
	strcpy(pref, host("pref"));
	strcpy(g0, host("game0"));
	strcpy(g1, host("game1"));
	strcpy(cd, host("cd"));
	cds[0] = cd;
	for (i = 0; i < (int)nelem(lens); i++) {
		deepdir(deep, host("deep"), lens[i]);
		/* A path the port refuses may exceed the host's PATH_MAX too. */
		if (lens[i] + strlen("/LONG.CFG") < Npath) {
			putat(deep, "LONG.CFG", "deep");
			putat(deep, "LONG.CF", "cut");
		}
		game[0] = deep;
		game[1] = g1;
		setdirs(pref, game, 2, cds, 1);
		reads("LONG.CFG", lens[i] + strlen("/LONG.CFG") < Npath ? "deep" : "game1's");
	}
	deepdir(deep, host("deeppref"), 1018);
	putat(deep, "X", "pref's");
	game[0] = g0;
	game[1] = g1;
	setdirs(deep, game, 2, cds, 1);
	reads("LONGDIR\\X", "game0's");
	capture();
	refuses("LONGDIR\\X");
	n = captured("lba: ");
	if (n != 2)
		fail("the two refusals: %d lines", n);
	reads("LONGDIR\\X", "game0's");
	deepdir(deep, host("deepsave"), 1010 - strlen(SAVED));
	if (snprintf(save, sizeof save, "%s/%s", deep, SAVEDIR) >= (int)sizeof save)
		fatal("%s/%s: too long", deep, SAVEDIR);
	mkdirs(save);
	putat(save, "A.LBA", "a");
	putat(save, "ABCDEFGHIJKLMNOPQRSTUVW.LBA", "long");
	putat(save, "ABCDEFGHIJKL", "decoy");
	setdirs(deep, game, 2, cds, 1);
	lists(SAVES "*.LBA", "A.LBA 1\n");
	reads(SAVES "A.LBA", "a");
	setdirs(pref, game, 2, cds, 1);
	put("prog/LONG.CFG", "the program's");
	memset(toolong, 'x', sizeof toolong - 1);
	if (setprogdir(host("prog")) != 0)
		fail("%s refused", host("prog"));
	else if (setprogdir(toolong) == 0)
		fail("a program's directory of %d bytes taken", (int)strlen(toolong));
	else {
		bindconfig("LONG.CFG", NULL);
		reads("LONG.CFG", "game1's");
	}
	toolong[1023] = '\0';
	if (setprogdir(toolong) != 0)
		fail("a program's directory of 1023 bytes refused");
	toolong[1023] = 'x';
	toolong[1024] = '\0';
	if (setprogdir(toolong) == 0)
		fail("a program's directory of 1024 bytes taken");
	toolong[1024] = 'x';
	take("game1/LONG.CFG");
	for (i = 0; i < (int)nelem(lens); i++) {
		deepdir(deep, host("deepprog"), lens[i]);
		putat(deep, "LONG.CFG", "the program's");
		if (setprogdir(deep) != 0) {
			fail("a program's directory of %lu bytes refused", (unsigned long)lens[i]);
			continue;
		}
		setdirs(pref, game, 2, cds, 1);
		bindconfig("LONG.CFG", "the program's text");
		reads("LONG.CFG", lens[i] + strlen("/LONG.CFG") < Npath ? "the program's" : "the program's text");
	}
	setprogdir("");
}

/*
 * A copy of the CD whose root keeps ISO 9660's last dot, README., read
 * as README, and a directory holding the name in another case and,
 * made after it, the name with a last dot in eight cases, where the
 * name itself is read whatever order the host lists them in.
 */
static void
lastdot(void)
{
	static char *dots[] = {"README.", "readme.", "Readme.", "ReadMe.", "rEADME.", "READme.", "readME.", "ReAdMe."};
	char name[64];
	int i;

	put("cd/README.", "dot");
	reads("D:\\README", "dot");
	put("cd/BOTH/readme", "none");
	for (i = 0; i < (int)nelem(dots); i++) {
		snprintf(name, sizeof name, "cd/BOTH/%s", dots[i]);
		put(name, "dot");
	}
	reads("D:\\BOTH\\README", "none");
}
#endif

static void (*cases[])(void) = {
	layers,
	rewrites,
	copies,
	removals,
	renaming,
	order,
	waiting,
	listings,
	many,
	dates,
	touches,
	savegames,
	cfgs,
	edited,
	config,
	copysave,
	cd,
	binds,
	bound,
	folds,
	refused,
	renamefail,
	putlater,
	outside,
	made,
	voices,
	handles,
	start,
	tworuns,
	longnames,
#ifndef _WIN32
	longest,
	readonlypref,
	withheld,
	links,
#else
	heldsave,
	heldpref,
#endif
	searches,
	warms,
	opens,
#ifndef _WIN32
	ends,
	longpath,
	lastdot,
#endif
};

/* Case n run in a directory of its own under the run's, its writer as the mode has it. */
static void
runcase(int n)
{
	char *game[2], *cds[1];
	char pref[Npath], g0[Npath], g1[Npath], cd[Npath];

	casenum = n;
	if (snprintf(root, sizeof root, "%s/case%d", top, n) >= (int)sizeof root)
		fatal("%s: too long", top);
	mkdirs(host("pref"));
	mkdirs(host("game0"));
	mkdirs(host("game1"));
	mkdirs(host("cd"));
	strcpy(pref, host("pref"));
	strcpy(g0, host("game0"));
	strcpy(g1, host("game1"));
	strcpy(cd, host("cd"));
	game[0] = g0;
	game[1] = g1;
	cds[0] = cd;
	setdirs(pref, game, 2, cds, 1);
	setprogdir("");
	startwriter();
	snap();
	cases[n]();
	leavesnone();
	setwriter(NULL);
	snap();
}

/* Every case run in dir/name, in a mode, the random jobs drawn from s. */
static void
runall(const char *dir, char *name, int m, uint32_t s)
{
	int n;

	runname = name;
	mode = m;
	state = s != 0 ? s : 1;
	if (snprintf(top, sizeof top, "%s/%s", dir, name) >= (int)sizeof top)
		fatal("%s/%s: too long", dir, name);
	for (n = 0; n < (int)nelem(cases); n++)
		runcase(n);
}

/* The preferences each case left in run a and in run b, under dir: the same. */
static void
compare(const char *dir, char *a, char *b)
{
	char why[2*Npath], pa[Npath], pb[Npath];
	Disk da, db;
	int n;

	runname = b;
	memset(&da, 0, sizeof da);
	memset(&db, 0, sizeof db);
	for (n = 0; n < (int)nelem(cases); n++) {
		casenum = n;
		snprintf(pa, sizeof pa, "%s/%s/case%d/pref", dir, a, n);
		snprintf(pb, sizeof pb, "%s/%s/case%d/pref", dir, b, n);
		readtree(pa, "", &da);
		readtree(pb, "", &db);
		if (!samedisk(&da, &db, why, sizeof why))
			fail("the files left apart from %s's: %s", a, why);
		cleardisk(&da);
		cleardisk(&db);
	}
	free(da.f);
	free(db.f);
}

int
main(int argc, char **argv)
{
	char run[32];
	uint32_t seed;
	int i, r;

	seed = (uint32_t)time(NULL);
	i = 1;
	if (argc > 2 && strcmp(argv[1], "-s") == 0) {
		seed = (uint32_t)strtoul(argv[2], NULL, 10);
		i = 3;
	}
	if (argc - i != 1) {
		fprintf(stderr, "usage: filestest [-s seed] dir\n");
		return 2;
	}
	atexit(writable);
	printf("filestest: seed %lu\n", (unsigned long)seed);
	fflush(stdout);
	runall(argv[i], "none", Mnone, 0);
	runall(argv[i], "step", Mstep, 0);
	for (r = 1; r <= Rounds; r++) {
		snprintf(run, sizeof run, "random%d", r);
		runall(argv[i], run, Mrandom, seed + (uint32_t)r);
	}
	compare(argv[i], "none", "step");
	for (r = 1; r <= Rounds; r++) {
		snprintf(run, sizeof run, "random%d", r);
		compare(argv[i], "none", run);
	}
	if (failed)
		return 1;
	printf("filestest: ok\n");
	return 0;
}
