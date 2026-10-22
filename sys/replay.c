#include <inttypes.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "dat.h"
#include "fns.h"

/*
 * Runs that repeat. The clock moves only as the game goes (timer.c), so
 * a run depends on its input alone. The input is recorded here, each
 * byte from the keyboard (xtcode) and each word for the BIOS's buffer
 * (biosword) with the number of the pump it came in, and played back
 * from such a record instead of the system's, as fast as the machine
 * goes. The record holds the keys as the system gave them, F4 that
 * syskeys.c keeps from the game while Alt is down among them, and its
 * replay keeps that F4 out as the run did. Each screen shown can be
 * summed, a CRC-32 of its video memory, DAC and mode, and one written as
 * a BMP, to compare two runs, or two builds, frame by frame.
 *
 * A record is text, a line per input: the pump in decimal, then k and
 * the byte or b and the word, in hex, each written as it comes, as are
 * the sums, so that a run killed keeps its lines whole. Its last line
 * holds the pump the run ended at and e, and its first names it (# lba
 * input). The sums are a line per screen shown that differs
 * from the one before: its number, the clock in ns, the sum. When the
 * samples play, they add a line per half of them mixed: w, its number,
 * the sum of its frames. When the CD plays, it adds a line per frame of
 * its audio handed on: c, its number, its sum. When the music's driver
 * is on, it adds a line per period of its timer: m, the chip's samples
 * made so far, the sum of the period's. The halves can be written too
 * (waveto), raw, 16-bit stereo at their rate, and the chip's samples, at
 * its rate (musicto).
 *
 * FEATURE: a record keeps the display its run took, "# display WxH"
 * after its first line, which the wide screen takes its shape from, and
 * a replay takes it, a record made before that line replaying as on a
 * display of 640x480. It keeps the display's frame its run took,
 * "# frame N" in ns after it, 0 for unknown, which DisplaySync paces
 * the game's frames by, and a replay takes it, a record made before
 * that line replaying as on a display of an unknown rate. The port's
 * own.
 */

static FILE *rec;
static FILE *play;
static FILE *sums;
static FILE *wave;
static FILE *music;
static uint32_t shot = 1, lastshot, shotstep = 1;	/* none unless shotat */
static uint64_t due;
static int duekind;
static unsigned dueval;
static uint32_t crctab[256];
static uint32_t lastsum;

/*
 * f written at each line, so that a run ended at once (the watchdog's
 * _Exit) keeps every line. Windows' C library buffers a stream asked
 * for lines whole: there f is written at each call.
 */
static void
bylines(FILE *f)
{
#ifdef _WIN32
	setvbuf(f, NULL, _IONBF, 0);
#else
	setvbuf(f, NULL, _IOLBF, BUFSIZ);
#endif
}

/* A file the run writes, option's, closed, and said to be cut short where the disk refused a part of it. */
static void
endfile(FILE **f, char *option)
{
	int bad;

	if (*f == NULL)
		return;
	bad = ferror(*f);
	if (fclose(*f) != 0 || bad)
		fprintf(stderr, "lba: %s's file is cut short: a write failed\n", option);
	*f = NULL;
}

/*
 * The run's end: the files it writes, the record's last line the pump at
 * whose top the run ended, the one after the last it ran whole, where a
 * replay stops before making anything.
 */
static void
endfiles(void)
{
	if (rec != NULL)
		fprintf(rec, "%" PRIu64 " e\n", pumps() + 1);
	endfile(&rec, "-r");
	endfile(&sums, "-s");
	endfile(&wave, "-w");
	endfile(&music, "-m");
}

/* A file the run writes, open until its end. */
static FILE*
create(char *file)
{
	FILE *f;

	f = fopen(file, "wb");
	if (f == NULL)
		fatal("cannot create %s", file);
	atexit(endfiles);
	return f;
}

void
recordinput(char *file)
{
	rec = create(file);
	bylines(rec);
	fprintf(rec, "# lba input\n");
}

/*
 * The display w by h the run takes, its window placed, and its frame,
 * which the pace follows, written into the record before any input.
 */
void
recorddisplay(int w, int h)
{
	uint64_t f;

	if (rec == NULL)
		return;
	f = sdlrefresh();
	setrefresh(f);
	fprintf(rec, "# display %dx%d\n# frame %" PRIu64 "\n", w, h, f);
}

/*
 * The next input played, or the end where the record stops short. The
 * run ended at the top of the last line's pump, so the pump before asks
 * for the end.
 */
static void
next(void)
{
	char line[128], kind;
	uint64_t p, f;
	unsigned v;
	int n, w, h;

	while (fgets(line, sizeof line, play) != NULL) {
		if (sscanf(line, "# display %dx%d", &w, &h) == 2)
			setdisplay(w, h);
		if (sscanf(line, "# frame %" SCNu64, &f) == 1)
			setrefresh(f);
		if (line[0] == '#' || line[0] == '\n' || line[0] == '\r')
			continue;
		v = 0;
		n = sscanf(line, "%" SCNu64 " %c %x", &p, &kind, &v);
		if (n < 2 || (kind != 'e' && n < 3) || strchr("kbe", kind) == NULL)
			fatal("bad input line: %s", line);
		due = kind == 'e' && p > 0 ? p - 1 : p;
		duekind = kind;
		dueval = v;
		return;
	}
	due = 0;
	duekind = 'e';
}

void
playinput(char *file)
{
	play = fopen(file, "rb");
	if (play == NULL)
		fatal("cannot open %s", file);
	next();
	setdisplay(640, 480);
	setrefresh(0);
}

int
playing(void)
{
	return play != NULL;
}

/*
 * A byte from the keyboard to the game but for F4's that altf4 keeps
 * out.
 *
 * FEATURE: LbaWin's F12, whose release switches the screen between the
 * whole display and a window and writes LbaWinFullScreen at once
 * (WriteFullScreen), the key going to the game too, as LbaWin's
 * KeyboardMessage (0x402b00) calls ToggleCooperativeLevel (0x404d50)
 * there. Taken from LbaWin 0.8.1.
 */
static void
keyboard(int c)
{
	enum {
		F12up = 0xD8,	/* the keyboard's codes: F12 released */
		Extended = 0xE0,	/* an extended key's first */
	};
	static int ext;	/* the byte before c an E0 */

	if (c == F12up && !ext)
		WriteFullScreen();
	ext = c == Extended;
	if (!altf4(c))
		xtcode(c);
}

/*
 * A byte from the keyboard: the system's, unless playing a record,
 * recorded, then given to the game but for F4's that altf4 keeps out.
 */
void
keyin(int c)
{
	if (play != NULL)
		return;
	if (rec != NULL)
		fprintf(rec, "%" PRIu64 " k %x\n", pumps(), (unsigned)c);
	keyboard(c);
}

void
wordin(int w)
{
	if (play != NULL)
		return;
	if (rec != NULL)
		fprintf(rec, "%" PRIu64 " b %x\n", pumps(), (unsigned)w);
	if (!altf4word(w))
		biosword(w);
}

/* The inputs played at this pump, and at the record's end, the run's. */
void
replay(uint64_t pump)
{
	while (play != NULL && due <= pump) {
		switch (duekind) {
		case 'k':
			keyboard((int)dueval);
			break;
		case 'b':
			if (!altf4word((int)dueval))
				biosword((int)dueval);
			break;
		default:
			endrun();
			return;
		}
		next();
	}
}

void
sumto(char *file)
{
	sums = create(file);
	bylines(sums);
}

/* crc: the CRC-32 of n bytes at p, on from c, a CRC before them or 0. */
static uint32_t
crc(uint32_t c, const uint8_t *p, size_t n)
{
	uint32_t k;
	int i, j;

	if (crctab[1] == 0) {
		for (i = 0; i < 256; i++) {
			k = (uint32_t)i;
			for (j = 0; j < 8; j++)
				k = k & 1 ? 0xEDB88320 ^ k>>1 : k>>1;
			crctab[i] = k;
		}
	}
	c = ~c;
	while (n-- > 0)
		c = crctab[(c ^ *p++) & 0xFF] ^ c>>8;
	return ~c;
}

/* shotat: the screens from n to m to be written, every kth. */
void
shotat(uint32_t n, uint32_t m, uint32_t k)
{
	shot = n;
	lastshot = m;
	shotstep = k != 0 ? k : 1;
}

static void
put16(uint8_t *p, unsigned v)
{
	p[0] = (uint8_t)v;
	p[1] = (uint8_t)(v >> 8);
}

static void
put32(uint8_t *p, uint32_t v)
{
	put16(p, v);
	put16(p+2, v>>16);
}

/* The screen's w by h pixels as an 8-bit BMP: headers, palette, rows from the bottom. */
static void
writebmp(char *file, int w, int h)
{
	uint8_t hdr[54], pal[1024], *d;
	FILE *f;
	int bad, i, y;

	memset(hdr, 0, sizeof hdr);
	hdr[0] = 'B';
	hdr[1] = 'M';
	put32(hdr+2, sizeof hdr + sizeof pal + (uint32_t)w*h);
	put32(hdr+10, sizeof hdr + sizeof pal);
	put32(hdr+14, 40);
	put32(hdr+18, (uint32_t)w);
	put32(hdr+22, (uint32_t)h);
	put16(hdr+26, 1);
	put16(hdr+28, 8);
	put32(hdr+34, (uint32_t)w*h);
	put32(hdr+46, 256);
	for (i = 0; i < 256; i++) {
		d = vga.dac[i];
		pal[4*i+0] = (uint8_t)(d[2]<<2 | d[2]>>4);
		pal[4*i+1] = (uint8_t)(d[1]<<2 | d[1]>>4);
		pal[4*i+2] = (uint8_t)(d[0]<<2 | d[0]>>4);
		pal[4*i+3] = 0;
	}
	f = fopen(file, "wb");
	if (f == NULL)
		fatal("cannot create %s", file);
	fwrite(hdr, 1, sizeof hdr, f);
	fwrite(pal, 1, sizeof pal, f);
	for (y = h - 1; y >= 0; y--)
		fwrite(vga.vram + y*w, 1, (size_t)w, f);
	bad = ferror(f);
	if (fclose(f) != 0 || bad)
		fatal("cannot write %s", file);
}

/* The screen shown n at clock t: its sum if it changed, and the shot. */
void
summed(uint32_t n, uint64_t t)
{
	char file[32];
	uint32_t s;
	uint8_t m;
	int w, h;

	w = vga.mode == Mcga ? 320 : Screen_X;
	h = vga.mode == Mcga ? 200 : Screen_Y;
	if (sums != NULL) {
		m = vga.mode;
		s = crc(0, vga.vram, (size_t)w*h);
		s = crc(s, &vga.dac[0][0], sizeof vga.dac);
		s = crc(s, &m, 1);
		if (s != lastsum) {
			fprintf(sums, "%" PRIu32 " %" PRIu64 " %08" PRIx32 "\n", n, t, s);
			lastsum = s;
		}
	}
	if (n >= shot && n <= lastshot && (n-shot) % shotstep == 0) {
		snprintf(file, sizeof file, "lba%" PRIu32 ".bmp", n);
		writebmp(file, w, h);
	}
}

void
waveto(char *file)
{
	wave = create(file);
}

/* The samples' half n, mixed: its sum, and its frames written. */
void
summedwave(uint64_t n, const uint32_t *buf, int frames)
{
	if (sums != NULL)
		fprintf(sums, "w %" PRIu64 " %08" PRIx32 "\n", n, crc(0, (const uint8_t*)buf, (size_t)frames*4));
	if (wave != NULL)
		fwrite(buf, 4, (size_t)frames, wave);
}

/* The CD's frame of audio n, handed on: its sum. */
void
summedcd(uint64_t n, const uint8_t *buf, int len)
{
	if (sums != NULL)
		fprintf(sums, "c %" PRIu64 " %08" PRIx32 "\n", n, crc(0, buf, (size_t)len));
}

void
musicto(char *file)
{
	music = create(file);
}

/* The chip's n frames made by the clock's sample s: their sum, and the frames written. */
void
summedmidi(uint64_t s, int16_t *buf, int n)
{
	if (sums != NULL)
		fprintf(sums, "m %" PRIu64 " %08" PRIx32 "\n", s, crc(0, (uint8_t*)buf, (size_t)n*4));
	if (music != NULL)
		fwrite(buf, 4, n, music);
}
