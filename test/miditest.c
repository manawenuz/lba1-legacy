#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <io.h>
#else
#include <unistd.h>
#endif
#include "../sys/dat.h"
#include "../sys/fns.h"
#include "../sys/tlba1c.h"
#include "../sys/nuked/opl3.h"

#ifdef _WIN32
#define dup	_dup
#define dup2	_dup2
#define close	_close
#define fileno	_fileno
#endif

/*
 * miditest: the music's bank and tunes, whole and damaged, given to
 * sys/midi.c, the OPL3's driver and the sequencer behind it.
 *
 *	miditest dir [n [seed]]
 *
 * The bank and the tune are the test's own: five timbres of two and of
 * four operators, and a tune of a program, notes, a drum, a system
 * exclusive message and a loop. The tune plays to its end, each of its
 * notes keyed on in the chip, a table of registers here. The bank then
 * leaves the game without music, and the tune stays silent, a line said
 * each time, where they are cut short at each length and where each
 * damage of the tables below is done them. Last, n copies of each (2000
 * by default) are changed at random from seed and played for 4 seconds:
 * a sanitizer sees a reading past their memory, and a loop without end
 * holds the test. dir keeps what sys/midi.c says of them.
 */

enum
{
	Banksize = 256,
	Tunesize = 512,
	Ntimb = 5,
	Notes = 6,	/* the notes the tune plays, its loop's twice */
	Hz = 120,
};

/* places in the tune, for the damages */
enum
{
	Mfile,
	Mcat,
	Mform,
	Mtimb,
	Mevnt,
	Mtempo,
	Mprogram,
	Mnote,
	Msysex,
	Mloop,	/* the loop's two waits, one after the other */
	Mend,
	Nmark,
};

typedef struct Damage Damage;

/* n bytes put at a place of the tune, or at at in the bank */
struct Damage
{
	char	*name;
	int	at;
	int	off;
	int	n;
	uint8_t	b[8];
};

static Damage tunes[] = {
	{"another file", Mfile, 0, 4, {'R', 'I', 'F', 'F'}},
	{"its directory of 2 GB", Mfile, 4, 4, {0x7f, 0xff, 0xff, 0xff}},
	{"its directory of 4 GB less 8 bytes", Mfile, 4, 4, {0xff, 0xff, 0xff, 0xf8}},
	{"its catalog past the file", Mcat, 4, 4, {0x00, 0x00, 0xff, 0xff}},
	{"its catalog of 0 bytes", Mcat, 4, 4, {0, 0, 0, 0}},
	{"its form past the catalog", Mform, 4, 4, {0x00, 0x01, 0x00, 0x00}},
	{"its form of 0 bytes", Mform, 4, 4, {0, 0, 0, 0}},
	{"no timbre said", Mtimb, 8, 2, {0, 0}},
	{"more timbres than their chunk holds", Mtimb, 8, 2, {Ntimb + 1, 0}},
	{"65535 timbres", Mtimb, 8, 2, {0xff, 0xff}},
	{"timbres in 0 bytes", Mtimb, 4, 4, {0, 0, 0, 0}},
	{"its timbres' chunk of 4 GB", Mtimb, 4, 4, {0xff, 0xff, 0xff, 0xf4}},
	{"its events of 4 GB", Mevnt, 4, 4, {0xff, 0xff, 0xff, 0xff}},
	{"its events of 0 bytes", Mevnt, 4, 4, {0, 0, 0, 0}},
	{"a tempo of 2 bytes", Mtempo, 2, 1, {2}},
	{"a tempo of 2 MB", Mtempo, 2, 4, {0xff, 0xff, 0x7f, 0}},
	{"a program of 8 bits", Mprogram, 1, 1, {0x80}},
	{"a note of 8 bits", Mnote, 1, 1, {0xbc}},
	{"a velocity of 8 bits", Mnote, 2, 1, {0xff}},
	{"a message past the end", Msysex, 1, 2, {0x83, 0x7f}},
	{"a loop without a wait", Mloop, 0, 2, {0xc1, 0}},
	{"no end", Mend, 0, 3, {1, 1, 1}},
	{"an end of 128 bytes", Mend, 2, 2, {0x81, 0}},
};

/* the bank's: the first timbre's entry is at 0, its own bytes at Ntimb+1 entries */
static Damage banks[] = {
	{"a timbre past the file", 0, 2, 4, {0xff, 0xff, 0xff, 0xff}},
	{"a timbre at the file's last byte", 0, 2, 4, {Banksize - 1, 0, 0, 0}},
	{"a timbre of 0 bytes", 6*(Ntimb + 1), 0, 2, {0, 0}},
	{"a timbre of 13 bytes", 6*(Ntimb + 1), 0, 2, {13, 0}},
	{"a timbre of 65535 bytes", 6*(Ntimb + 1), 0, 2, {0xff, 0xff}},
	{"a table without its end", 6*Ntimb, 1, 1, {0}},
};

static uint8_t bank[Banksize], tune[Tunesize];
static uint32_t nbank, ntune;
static uint32_t mark[Nmark];

static uint8_t *file;	/* the bank FileSize and Load give */
static uint32_t nfile;
static uint8_t *block;	/* the memory of the tune played */
static uint32_t nblock;
static uint64_t now;	/* the clock */
static int keyons;	/* the voices keyed on */
static uint8_t keyed[2][9];

static char errname[1024];	/* where stderr goes while damaged files are played */
static FILE *errf;
static int saved;

static uint32_t seed = 1;
static int nfail;

/* sys/midi.c's calls, which lib386/lib_midi/lib_midi.h declares for the game */
void	PlayMidi(unsigned char*);
void	StopMidi(void);
int32_t	IsMidiPlaying(void);
void	VolumeMidi(int16_t);

/* the rest of the program's, for sys/midi.c */
char	PathConfigFile[] = "LBA.CFG";
int32_t	MusicJingles = Jmidi;
Tlba1c	tlba1c;
Synth	awe32;

FORMAT(1) static void
fail(char *fmt, ...)
{
	va_list arg;

	nfail++;
	printf("miditest: ");
	va_start(arg, fmt);
	vprintf(fmt, arg);
	va_end(arg);
	printf("\n");
}

void
fatal(char *fmt, ...)
{
	va_list arg;

	fprintf(stderr, "miditest: ");
	va_start(arg, fmt);
	vfprintf(stderr, fmt, arg);
	va_end(arg);
	fprintf(stderr, "\n");
	exit(1);
}

static uint32_t
rnd(void)
{
	seed = seed*1664525 + 1013904223;
	return seed >> 8;
}

unsigned char*
Def_ReadString(unsigned char *path, unsigned char *key)
{
	USED(path);
	USED(key);
	return NULL;
}

int32_t
Def_ReadValue2(unsigned char *path, unsigned char *key, int32_t *v)
{
	USED(path);
	USED(key);
	*v = -1;
	return 1;
}

uint32_t
FileSize(char *name)
{
	USED(name);
	return nfile;
}

uint32_t
Load(char *name, void *buf)
{
	USED(name);
	memcpy(buf, file, nfile);
	return nfile;
}

int
readpath(char *name, char *path, int n)
{
	USED(name);
	USED(path);
	USED(n);
	return -1;
}

int
watcomstricmp(const char *a, const char *b)
{
	return strcmp(a, b);
}

uint32_t
memleft(void *v)
{
	return nblock - (uint32_t)((uint8_t*)v - block);
}

void
pstrackstop(void)
{
}

int
pstrackplaying(void)
{
	return 0;
}

void
pstrackvolume(int32_t v)
{
	USED(v);
}

void
pstrackfade(uint32_t ms)
{
	USED(ms);
}

void
pstrackpause(void)
{
}

void
pstrackresume(void)
{
}

void
musicpause(int w)
{
	USED(w);
}

void
musicresume(int w)
{
	USED(w);
}

void
sdlmidi(int16_t *b, int n, int hz)
{
	USED(b);
	USED(n);
	USED(hz);
}

void
sdlmidigain(float g)
{
	USED(g);
}

void
summedmidi(uint64_t at, int16_t *b, int n)
{
	USED(at);
	USED(b);
	USED(n);
}

void
emu8kreset(uint16_t *rom, void (*out)(int32_t*, int))
{
	USED(rom);
	USED(out);
}

void
emu8kout(uint32_t port, uint32_t v)
{
	USED(port);
	USED(v);
}

uint32_t
emu8kin(uint32_t port)
{
	USED(port);
	return 0;
}

void
emu8krun(uint64_t t)
{
	USED(t);
}

uint64_t
emu8kmade(void)
{
	return 0;
}

/* the chip: its voices keyed on counted, the rest let go */
void
OPL3_Reset(opl3_chip *c, uint32_t hz)
{
	USED(c);
	USED(hz);
	memset(keyed, 0, sizeof keyed);
}

void
OPL3_WriteReg(opl3_chip *c, uint16_t reg, uint8_t v)
{
	uint8_t *k;

	USED(c);
	if ((reg & 0xff) < 0xb0 || (reg & 0xff) > 0xb8)
		return;
	k = &keyed[reg>>8 & 1][(reg & 0xff) - 0xb0];
	if ((v & 0x20) != 0 && !*k)
		keyons++;
	*k = (v & 0x20) != 0;
}

void
OPL3_Generate(opl3_chip *c, int16_t *b)
{
	USED(c);
	b[0] = 0;
	b[1] = 0;
}

/* stderr kept in errname, and given back: the lines it took */
static void
capture(void)
{
	fflush(stderr);
	errf = fopen(errname, "w+");
	if (errf == NULL)
		fatal("cannot write %s", errname);
	saved = dup(2);
	if (saved < 0 || dup2(fileno(errf), 2) < 0)
		fatal("cannot capture stderr");
}

static int
captured(void)
{
	int c, n;

	fflush(stderr);
	dup2(saved, 2);
	close(saved);
	rewind(errf);
	n = 0;
	while ((c = getc(errf)) != EOF)
		n += c == '\n';
	fclose(errf);
	return n;
}

static uint8_t*
put32(uint8_t *p, uint32_t v)
{
	p[0] = v;
	p[1] = v >> 8;
	p[2] = v >> 16;
	p[3] = v >> 24;
	return p + 4;
}

/* the chunk begun at mark m, ended at p: its length */
static void
endchunk(int m, uint8_t *p)
{
	uint32_t n;

	n = (uint32_t)(p - (tune + mark[m])) - 8;
	tune[mark[m]+4] = n >> 24;
	tune[mark[m]+5] = n >> 16;
	tune[mark[m]+6] = n >> 8;
	tune[mark[m]+7] = n;
}

/* s's n bytes at p, a mark on their first unless m is -1: past them */
static uint8_t*
bytes(uint8_t *p, int m, char *s, int n)
{
	if (m != -1)
		mark[m] = (uint32_t)(p - tune);
	memcpy(p, s, n);
	return p + n;
}

/* the bank: patches 0 to 3 of bank 0, the drum 36 of bank 127, 25 bytes the odd ones, else 14 */
static void
makebank(void)
{
	uint8_t *p;
	int i, k, n;

	p = bank + 6*(Ntimb + 1);
	for (i = 0; i < Ntimb; i++) {
		bank[6*i] = i == Ntimb-1 ? 36 : i;
		bank[6*i+1] = i == Ntimb-1 ? 127 : 0;
		put32(bank + 6*i + 2, (uint32_t)(p - bank));
		n = i % 2 ? 25 : 14;
		p[0] = n;
		p[1] = 0;
		p[2] = i == Ntimb-1 ? 60 : 0;
		for (k = 3; k < n; k++)
			p[k] = 0x21 + k;
		p += n;
	}
	bank[6*Ntimb] = 0xff;
	bank[6*Ntimb+1] = 0xff;
	nbank = (uint32_t)(p - bank);
}

static void
maketune(void)
{
	uint8_t *p;
	int i;

	p = bytes(tune, Mfile, "FORM\0\0\0\0XDIRINFO\0\0\0\2\1\0", 22);
	endchunk(Mfile, p);
	p = bytes(p, Mcat, "CAT \0\0\0\0XMID", 12);
	p = bytes(p, Mform, "FORM\0\0\0\0XMID", 12);
	p = bytes(p, Mtimb, "TIMB\0\0\0\0", 8);
	*p++ = Ntimb;
	*p++ = 0;
	for (i = 0; i < Ntimb; i++) {
		*p++ = bank[6*i];
		*p++ = bank[6*i+1];
	}
	endchunk(Mtimb, p);
	p = bytes(p, Mevnt, "EVNT\0\0\0\0", 8);
	p = bytes(p, -1, "\xff\x58\4\4\2\x18\x8", 7);
	p = bytes(p, Mtempo, "\xff\x51\3\7\xa1\x20", 6);
	p = bytes(p, -1, "\xb1\x72\0\xb1\7\x7f\xe1\0\x40", 9);
	p = bytes(p, Mprogram, "\xc1\1", 2);
	p = bytes(p, Mnote, "\x91\x3c\x64\x18\x20", 5);
	p = bytes(p, Msysex, "\xf0\5\x7e\x7f\x9\1\xf7", 7);
	p = bytes(p, -1, "\xc1\2\x91\x40\x64\x18\x99\x24\x7f\x81\x10\x7f\x20", 13);
	p = bytes(p, -1, "\xb1\x74\2\x91\x43\x64\x10", 7);
	p = bytes(p, Mloop, "\x20\x20", 2);
	p = bytes(p, -1, "\xb1\x75\x7f\xc1\3\x91\x48\x50\x10\x20\x20", 11);
	p = bytes(p, Mend, "\xff\x2f\0", 3);
	*p++ = 0;
	endchunk(Mevnt, p);
	endchunk(Mform, p);
	endchunk(Mcat, p);
	ntune = (uint32_t)(p - tune);
}

/* the driver started on the bank b of n bytes: whether it takes it */
static int
start(uint8_t *b, uint32_t n)
{
	ClearMidi();
	file = b;
	nfile = n;
	Midi_Driver_Enable = midiinit();
	return Midi_Driver_Enable;
}

/* the tune t of n bytes played in memory of its size, for 4 seconds at most: the periods it played, 0 where it is refused */
static int
play(uint8_t *t, uint32_t n)
{
	int k;

	block = malloc(n);
	if (block == NULL)
		fatal("out of memory");
	memcpy(block, t, n);
	nblock = n;
	keyons = 0;
	PlayMidi(block);
	VolumeMidi(100);
	for (k = 0; k < 4*Hz && IsMidiPlaying(); k++) {
		now += 1000000000 / Hz + 1;
		miditick(now);
	}
	StopMidi();
	free(block);
	return k;
}

/* d done to the n bytes at b, at of them, into to */
static void
damage(uint8_t *to, uint8_t *b, uint32_t n, uint32_t at, Damage *d)
{
	memcpy(to, b, n);
	memcpy(to + at + d->off, d->b, d->n);
}

/* n bytes at b, up to 4 of them changed at random, into to: their number, fewer at times */
static uint32_t
change(uint8_t *to, uint8_t *b, uint32_t n)
{
	static const uint8_t odd[] = { 0, 1, 0x7f, 0x80, 0xff, 0x2f, 0x74, 0x75 };
	int k;

	memcpy(to, b, n);
	for (k = 1 + rnd() % 4; k > 0; k--)
		to[rnd() % n] = rnd() % 2 ? odd[rnd() % nelem(odd)] : rnd();
	return rnd() % 8 == 0 ? 1 + rnd() % n : n;
}

int
main(int argc, char **argv)
{
	uint8_t b[Banksize], t[Tunesize];
	uint32_t i, n, k;
	int count, played, said, bad;

	if (argc < 2 || argc > 4) {
		fprintf(stderr, "usage: miditest dir [n [seed]]\n");
		return 2;
	}
	snprintf(errname, sizeof errname, "%s/stderr", argv[1]);
	count = argc > 2 ? atoi(argv[2]) : 2000;
	if (argc > 3)
		seed = strtoul(argv[3], NULL, 0);
	makebank();
	maketune();
	if (!start(bank, nbank))
		fatal("the bank is refused");
	k = play(tune, ntune);
	if (k == 0 || k == 4*Hz || keyons != Notes)
		fail("the tune played for %u periods, %d notes keyed on of %d", k, keyons, Notes);
	k = play(tune + mark[Mform], ntune - mark[Mform]);
	if (k == 0 || k == 4*Hz || keyons != Notes)
		fail("the tune's form alone played for %u periods, %d notes keyed on of %d", k, keyons, Notes);

	capture();
	bad = 0;
	for (n = 1; n < ntune; n++) {
		bad++;
		if (play(tune, n) != 0)
			fail("the tune cut to %u bytes of %u plays", n, ntune);
	}
	for (i = 0; i < nelem(tunes); i++) {
		bad++;
		damage(t, tune, ntune, mark[tunes[i].at], &tunes[i]);
		if (play(t, ntune) != 0)
			fail("the tune with %s plays", tunes[i].name);
	}
	for (n = 0; n < nbank; n++) {
		bad++;
		if (start(bank, n))
			fail("the bank cut to %u bytes of %u is taken", n, nbank);
	}
	for (i = 0; i < nelem(banks); i++) {
		bad++;
		damage(b, bank, nbank, banks[i].at, &banks[i]);
		if (start(b, nbank))
			fail("the bank with %s is taken", banks[i].name);
	}
	said = captured();
	if (said != bad)
		fail("%d lines said of %d damages", said, bad);

	capture();
	played = 0;
	for (; count > 0; count--) {
		n = change(b, bank, nbank);
		if (start(b, n))
			play(tune, ntune);
		start(bank, nbank);
		n = change(t, tune, ntune);
		played += play(t, n) != 0;
	}
	captured();
	if (argc > 2)
		printf("miditest: %d of the changed tunes played\n", played);
	if (nfail > 0) {
		printf("miditest: %d failed\n", nfail);
		return 1;
	}
	printf("miditest: ok\n");
	return 0;
}
