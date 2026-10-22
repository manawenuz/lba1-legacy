#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "../sys/dat.h"
#include "../sys/fns.h"

/*
 * badfiles: damaged images of CDs and music files, given to their
 * readers (sys/cdimage.c, sys/decode.c).
 *
 *	badfiles dir images music [n [seed]]
 *
 * The files are those cdimagetest left in images and dectest in music,
 * copied into dir, with two cue sheets of the test's own, one of them
 * for an MP3 and an Ogg Vorbis file. Each is read whole, then n copies
 * of it (50 by default, a sheet's ten times as many) are damaged at
 * random from seed, most of them where the file keeps its sizes: a few
 * fields changed, the file cut short, or bytes put in or taken out. The
 * reader refuses a copy, or gives what is asked of it: a file or a track
 * it says it holds is there to its end, nothing is written past what is
 * given, and no call lasts. The first failure ends the test, its file
 * left in dir. A sanitizer sees the readers' own memory.
 */

enum
{
	Sector = 2048,
	Raw = 2352,
	Pvd = 16,	/* an image's volume descriptor, then its root's sector and its game's directory's */
	Root = 18,
	Game = 19,
	Head = 256,	/* a file's bytes, or a sector's, where most copies are damaged */
	Shift = 64,	/* the bytes put in or taken out at most */
	Maxsize = 1<<20,
	Npath = 1100,
	Nread = 4096,	/* the frames asked for at most, of 4 bytes */
	Nseek = 6,	/* the places read of a file */
	Ndir = 3,	/* the directories read one within another */
	Nentry = 200,	/* an image's entries read at most */
	Mark = 0xa5,	/* the bytes past those asked for */
	Slow = 10,	/* the seconds of the processor a call may take */
};

/* the ways the port opens a music file */
enum
{
	Nhow = 2,
};

typedef struct File File;
typedef struct Dir Dir;

/*
 * A file to damage, the one it is opened by, its sheet or itself, and
 * for a file of an image's sectors, their bytes and those of each before
 * its data.
 */
struct File
{
	char	*name;
	char	*by;
	int	size;
	int	head;
};

/* a directory being listed */
struct Dir
{
	Image	*m;
	char	path[Npath];
	int	depth;
};

static File images[] = {
	{"disc.iso", "disc.iso", Sector, 0},
	{"disc.bin", "disc.cue", Raw, 16},
	{"mode2.bin", "mode2.cue", Raw, 24},
	{"named.bin", "named.cue", Raw, 16},
	{"wave16.bin", "wave16.cue", Raw, 16},
	{"wave.bin2", "wave.cue", 0, 0},
	{"1.mp3", "music.cue", 0, 0},
	{"6.ogg", "music.cue", 0, 0},
	{"gap.cue", "gap.cue", 0, 0},
	{"split.cue", "split.cue", 0, 0},
	{"wave.cue", "wave.cue", 0, 0},
	{"music.cue", "music.cue", 0, 0},
};

static File music[] = {
	{"0.mp3", "0.mp3", 0, 0},
	{"1.mp3", "1.mp3", 0, 0},
	{"2.mp3", "2.mp3", 0, 0},
	{"3.mp3", "3.mp3", 0, 0},
	{"4.mp3", "4.mp3", 0, 0},
	{"5.mp3", "5.mp3", 0, 0},
	{"6.ogg", "6.ogg", 0, 0},
	{"7.ogg", "7.ogg", 0, 0},
};

/* cdimagetest's files */
static char *discs[] = {
	"disc.iso", "disc.cue", "disc.bin", "mode2.cue", "mode2.bin", "named.cue", "named.bin",
	"split.cue", "split.bin", "split.bin2", "split.bin3", "wave16.cue", "wave16.bin",
	"wave.cue", "wave.bin", "wave.bin2", "wave.bin3",
};

/* the test's own sheets, gap.cue and music.cue */
static char gap[] =
	"FILE \"disc.bin\" BINARY\n  TRACK 01 MODE1/2352\n    INDEX 01 00:00:00\n"
	"  TRACK 02 AUDIO\n    INDEX 01 00:00:32\n"
	"  TRACK 03 AUDIO\n    PREGAP 00:00:05\n    INDEX 00 00:00:70\n    INDEX 01 00:00:72\n";
static char coded[] =
	"FILE \"disc.iso\" BINARY\n  TRACK 01 MODE1/2048\n    INDEX 01 00:00:00\n"
	"FILE \"1.mp3\" MP3\n  TRACK 02 AUDIO\n    INDEX 01 00:00:00\n"
	"FILE \"6.ogg\" OGG\n  TRACK 03 AUDIO\n    PREGAP 00:00:05\n    INDEX 00 00:00:00\n    INDEX 01 00:02:00\n";

static char *dir;
static uint32_t seed;
static char what[128];	/* the copy being read */
static clock_t since;
static int nentry;
static uint8_t whole[Maxsize], bad[Maxsize + Shift];
static int16_t buf[2*Nread + 16];

/* fatal: the test's end at its first failure, or at one of sys/files.c's. */
void
fatal(char *fmt, ...)
{
	va_list arg;

	va_start(arg, fmt);
	fprintf(stderr, "badfiles: %s: ", what);
	vfprintf(stderr, fmt, arg);
	fprintf(stderr, "\n");
	va_end(arg);
	exit(1);
}

/* a number below n */
static uint32_t
rnd(uint32_t n)
{
	seed ^= seed<<13;
	seed ^= seed>>17;
	seed ^= seed<<5;
	return seed % n;
}

/* a place among n: near its start, near its end, at it, or anywhere */
static uint64_t
place(uint64_t n)
{
	uint64_t near, high;

	near = rnd(n < Nread ? (uint32_t)n + 1 : Nread);
	switch (rnd(4)) {
	case 0:
		return near;
	case 1:
		return n - near;
	case 2:
		return n;
	default:
		high = rnd(UINT32_MAX);
		return (high<<32 | rnd(UINT32_MAX)) % (n + 1);
	}
}

/* The call just made ended in time. */
static void
ended(char *call)
{
	clock_t t;

	t = clock();
	if ((double)(t - since) / CLOCKS_PER_SEC > Slow)
		fatal("%s took more than %d s", call, Slow);
	since = t;
}

/* The buffer before a call that is to write n bytes at most into it, and after. */
static void
mark(void)
{
	memset(buf, Mark, sizeof buf);
}

static void
marked(char *call, size_t n)
{
	uint8_t *p;

	ended(call);
	for (p = (uint8_t*)buf + n; p < (uint8_t*)buf + sizeof buf; p++)
		if (*p != Mark)
			fatal("%s wrote past the %u bytes it gave", call, (unsigned int)n);
}

static void
join(char *out, char *d, char *name)
{
	if (snprintf(out, Npath, "%s/%s", d, name) >= Npath)
		fatal("%s/%s: too long a path", d, name);
}

/* The bytes of the host's file path. */
static uint64_t
hostsize(const char *path)
{
	FILE *f;
	long n;

	f = fopen(path, "rb");
	if (f == NULL || fseek(f, 0, SEEK_END) != 0 || (n = ftell(f)) < 0)
		fatal("cannot read %s", path);
	fclose(f);
	return n;
}

/* The n bytes at b as dir's file name. */
static void
put(char *name, uint8_t *b, size_t n)
{
	char path[Npath];
	FILE *f;

	join(path, dir, name);
	f = fopen(path, "wb");
	if (f == NULL || fwrite(b, 1, n, f) != n || fclose(f) != 0)
		fatal("cannot write %s", path);
}

/* The file name of d into whole: its bytes. */
static size_t
get(char *d, char *name)
{
	char path[Npath];
	FILE *f;
	size_t n;

	join(path, d, name);
	f = fopen(path, "rb");
	if (f == NULL)
		fatal("no %s", path);
	n = fread(whole, 1, sizeof whole, f);
	fclose(f);
	if (n == 0 || n == sizeof whole)
		fatal("%s: empty, or of more than %d bytes", path, Maxsize - 1);
	return n;
}

/* A place to damage among the first n bytes of the file f: three in four where it keeps its sizes. */
static size_t
where(File *f, uint32_t n)
{
	static const int sectors[] = {Pvd, Root, Game};
	uint32_t at;

	if (rnd(4) == 0)
		return rnd(n);
	at = rnd(n < Head ? n : Head);
	if (f->size != 0)
		at += sectors[rnd(nelem(sectors))]*f->size + f->head;
	return at < n ? at : rnd(n);
}

/* The n bytes of the file f damaged, from whole into bad: their number then. */
static size_t
damage(File *f, size_t n)
{
	size_t at, k, j;
	int i;

	memcpy(bad, whole, n);
	for (i = 1 + rnd(4); i > 0; i--) {
		/* a field of 1, 2 or 4 bytes, or a stretch of the file over another */
		k = (size_t)1 << rnd(3);
		at = where(f, n - Shift);
		switch (rnd(5)) {
		case 0:
			memset(bad+at, 0, k);
			break;
		case 1:
			memset(bad+at, 0xff, k);
			if (rnd(2) == 0)
				bad[at + rnd(k)] = 0x7f;
			break;
		case 2:
			k = 1 + rnd(Shift);
			memcpy(bad+at, whole + where(f, n - Shift), k);
			break;
		case 3:
			bad[at] += rnd(2) == 0 ? 1 : 0xff;
			break;
		default:
			for (j = 0; j < k; j++)
				bad[at+j] = rnd(256);
			break;
		}
	}
	at = where(f, n);
	k = 1 + rnd(Shift);
	switch (rnd(12)) {
	case 0:
		return at;
	case 1:
		if (k > n - at)
			k = n - at;
		memmove(bad+at, bad+at+k, n-at-k);
		return n - k;
	case 2:
		memmove(bad+at+k, bad+at, n-at);
		return n + k;
	default:
		return n;
	}
}

/* The decoder of path, an MP3 read gapless or as the Classic reads it. */
static Decoder*
opened(char *path, int how)
{
	return decopen(path, how == 0 ? Gapless : Padded);
}

/* Whether the music file path is taken in the way how, and then read at places of its length. */
static int
playhow(char *path, int how)
{
	uint32_t rate, channels;
	uint64_t frames, at, n, got;
	Decoder *d;
	int i;

	d = opened(path, how);
	ended("opening it");
	if (d == NULL)
		return 0;
	decinfo(d, &rate, &channels, &frames);
	if (rate == 0 || channels < 1 || channels > 2 || frames == 0)
		fatal("taken with a rate of %u Hz, %u channels, %.0f frames", rate, channels, (double)frames);
	at = 0;
	for (i = 0; i < Nseek; i++) {
		n = 1 + rnd(Nread);
		mark();
		got = decread(d, buf, n);
		if (got != (n < frames - at ? n : frames - at))
			fatal("%.0f frames read of %.0f from %.0f of %.0f", (double)got, (double)n, (double)at, (double)frames);
		marked("reading it", (size_t)(got*channels*sizeof buf[0]));
		at = place(frames);
		if (decseek(d, at) < 0)
			at = frames;
		ended("seeking it");
	}
	if (decseek(d, frames + 1) == 0)
		fatal("sought past its end");
	decclose(d);
	return 1;
}

static int
play(char *path)
{
	int how, taken;

	taken = 1;
	for (how = 0; how < Nhow; how++)
		taken &= playhow(path, how);
	return taken;
}

/* The sound the image gives for name, a player's: its track, its first frame there and its frames: 0, or -1. */
static int
sound(Image *m, char *name, int32_t *num, uint32_t *first, uint32_t *n)
{
	return imagesound(m, name, num, first, n);
}

/* The sound of name lies within its track. */
static void
hear(Image *m, char *name)
{
	uint32_t first, n;
	int32_t num;

	if (sound(m, name, &num, &first, &n) == 0 && (uint64_t)first + n > imageaudio(m, num))
		fatal("%s: %u frames from %u of track %d's %u", name, n, first, (int)num, imageaudio(m, num));
	ended("a sound's place");
}

/* The image's file path read at places of its bytes. */
static void
readfile(Image *m, char *path)
{
	uint32_t s, size, pos, n, got;
	uint64_t at, span;
	const char *host;
	int i;

	if (imagefile(m, path, &s, &size) < 0)
		return;
	for (i = 0; i < Nseek; i++) {
		pos = (uint32_t)place(size);
		n = rnd(4*Nread);
		if (n > size - pos)
			n = size - pos;
		mark();
		got = imageread(m, s, pos, (uint8_t*)buf, n);
		marked("reading a file", got);
		if (got != n)
			fatal("%s: %u bytes read of %u from %u of %u", path, got, n, pos, size);
		host = imagewhere(m, s, pos, n, &at, &span);
		if (span < n || at + span > hostsize(host))
			fatal("%s: %u bytes from %u of %u said past the end of %s", path, n, pos, size, host);
	}
}

/* imagelist's entry: a directory's own listed in turn, a file read and heard. */
static void
entry(void *arg, char *name, int isdir, uint32_t size, uint16_t date, uint16_t time)
{
	Dir *d, in;

	d = arg;
	USED(size);
	USED(date);
	USED(time);
	if (++nentry > Nentry)
		return;
	in.m = d->m;
	in.depth = d->depth + 1;
	if (snprintf(in.path, sizeof in.path, "%s%s%s", d->path, d->path[0] != '\0' ? "/" : "", name) >= (int)sizeof in.path)
		return;
	if (isdir && in.depth < Ndir)
		imagelist(d->m, in.path, entry, &in);
	else if (!isdir) {
		readfile(d->m, in.path);
		hear(d->m, in.path);
	}
}

/*
 * The audio track num read at places of its bytes. A decoded file may
 * refuse a seek, and each file's last frame may be cut short.
 */
static void
readtrack(Image *m, int32_t num)
{
	uint64_t len, at, n;
	uint32_t k, got;
	const char *host;
	int i;

	len = (uint64_t)imageaudio(m, num) * Raw;
	for (i = 0; i < Nseek && (len > 0 || i == 0); i++) {
		at = place(len);
		k = 1 + rnd(4*Nread);
		n = k < len - at ? k : len - at;
		mark();
		got = imagetrackread(m, num, at, (uint8_t*)buf, k);
		marked("reading a track", k);
		if (got > n || (!imagecoded(m, num) && got + 2*Raw <= n))
			fatal("track %d: %u bytes read of %.0f from %.0f of %.0f", (int)num, got, (double)n, (double)at, (double)len);
		n = k;
		host = imagetrackwhere(m, num, &at, &n);
		if (host != NULL && (n > k || at + n >= hostsize(host) + Raw))
			fatal("track %d: %u bytes said past the end of %s", (int)num, k, host);
	}
}

/* Whether the image path is taken, and then its directories, its files and its tracks read. */
static int
look(char *path)
{
	char err[200], name[16];
	Image *m;
	Dir d;
	int32_t i;

	memset(err, 0, sizeof err);
	m = imageopen(path, err, sizeof err);
	ended("opening it");
	if (m == NULL) {
		if (err[0] == '\0')
			fatal("refused without a reason");
		return 0;
	}
	if (strlen(imagelabel(m)) > 32)
		fatal("a label of %u bytes", (unsigned int)strlen(imagelabel(m)));
	nentry = 0;
	d.m = m;
	d.path[0] = '\0';
	d.depth = 0;
	imagelist(m, d.path, entry, &d);
	ended("listing it");
	for (i = 0; i <= 100; i++) {
		readtrack(m, i);
		snprintf(name, sizeof name, "TRACK%02d.WAV", (int)i);
		hear(m, name);
	}
	imageclose(m);
	return 1;
}

/* The file f given to its reader whole, then as n copies damaged, dir's whole again after them. */
static void
copies(File *f, int (*reader)(char*), int n)
{
	char path[Npath];
	size_t size;
	int i;

	size = get(dir, f->name);
	if (size <= Head)
		n *= 10;
	join(path, dir, f->by);
	for (i = 0; i <= n; i++) {
		snprintf(what, sizeof what, "%s, copy %d of %d", f->name, i, n);
		if (i > 0)
			put(f->name, bad, damage(f, size));
		since = clock();
		if (!reader(path) && i == 0)
			fatal("refused whole");
	}
	put(f->name, whole, size);
}

int
main(int argc, char *argv[])
{
	size_t i;
	int n;

	if (argc < 4 || argc > 6) {
		fprintf(stderr, "usage: badfiles dir images music [n [seed]]\n");
		return 2;
	}
	dir = argv[1];
	n = argc > 4 ? atoi(argv[4]) : 50;
	seed = argc > 5 ? strtoul(argv[5], NULL, 0) : 1;
	if (seed == 0)
		seed = 1;
	snprintf(what, sizeof what, "the files whole");
	for (i = 0; i < nelem(discs); i++)
		put(discs[i], whole, get(argv[2], discs[i]));
	for (i = 0; i < nelem(music); i++)
		put(music[i].name, whole, get(argv[3], music[i].name));
	put("gap.cue", (uint8_t*)gap, strlen(gap));
	put("music.cue", (uint8_t*)coded, strlen(coded));
	for (i = 0; i < nelem(images); i++)
		copies(&images[i], look, n);
	for (i = 0; i < nelem(music); i++)
		copies(&music[i], play, n);
	printf("badfiles: ok\n");
	return 0;
}
