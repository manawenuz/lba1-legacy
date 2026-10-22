#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../sys/dat.h"
#include "../sys/fns.h"

/*
 * dectest: a music file sought (sys/decode.c), held to the same file
 * read from its start.
 *
 *	dectest dir
 *
 * The files are the test's own, written in dir, one for each kind of the
 * table below. An MP3 holds pulses drawn at random, its MP3 frames
 * borrowing as many bytes from those before them as the format allows,
 * at random too, so that a decoder started in their middle drops the
 * first few. An Ogg Vorbis file holds noise, its packets split between
 * pages, its comment over pages on which none ends. After each of many
 * seeks, near and far, forward and back, about the MP3 frames' and the
 * packets' edges and at the ends, the frames read must be those that a
 * reading from the start gives there, bit for bit. A file with bytes put
 * in its middle must still be sought and give its length, the same
 * frames up to them, but at its end, which the MP3 frames lost there
 * shorten, and past them an Ogg Vorbis file may refuse a seek, after
 * which it stands at its end. So may one whose packets there are of
 * another type than sound's, which the decoder passes, losing its place,
 * and one whose first packets are cut short, their pages said to be the
 * last and to end early. One of three channels must be refused. Each
 * failure is a line, and dectest exits 1 after any.
 *
 * Read as the Classic reads it (Padded), a tagged file must give its
 * tag's MP3 frame, silent, and its encoder's delay, then the frames it
 * gives gapless.
 */

enum
{
	Nmp3 = 400,	/* the MP3 frames of a file, 10 s or so */
	Maxsize = 420,	/* an MP3 frame's bytes at most */
	Nseek = 100,	/* a file's seeks */
	Nread = 1500,	/* the frames read after each */
	Mark = 0x5555,	/* a sample before a reading */
	Delay = 576,	/* the encoder's delay and padding a tag gives */
	Padding = 1000,
	Decdelay = 529,	/* the decoder's own delay, which dr_mp3 adds to the encoder's */
	Nhow = 2,	/* the ways the port opens a file */
};

/* the Ogg Vorbis files' */
enum
{
	Npacket = 440,	/* the packets of sound of a file, 10 s or 20 s */
	Block = 1024,	/* the frames each gives after the first */
	Trim = 300,	/* the last one's frames left out by its page */
	Nseg = 20,	/* a page's segments at most, of up to 255 bytes */
	Maxcomment = 20000,
	Channels = 39,	/* the place of its channels' number, in its first page */
};

/* a file's damages, the last two an Ogg Vorbis file's */
enum
{
	Whole,
	Junk,	/* bytes put in its middle */
	Other,	/* packets there of another type than sound's */
	Early,	/* a page for each of its first ones, one in two said to be the last, Trim frames early */
	Ndamage,
	Njunk = 333,
	Nother = 30,	/* the packets damaged, more than a page's */
};

typedef struct Kind Kind;
typedef struct Page Page;

struct Kind
{
	char	*name;
	int	mpeg1;	/* at 44100 Hz, or MPEG 2 at 22050 */
	int	mono;
	int	crc;
	int	bits;	/* its bit rate's number in a header */
	int	size;	/* an MP3 frame's bytes */
	int	tag;	/* an Info tag first, of so many times its MP3 frames, with LAME's delay, 0 for none */
	int	comment;	/* an Ogg Vorbis file, its comment of so many bytes, 0 for an MP3 */
};

/* an Ogg page being filled */
struct Page
{
	FILE	*f;
	uint32_t	num;	/* its number in the file */
	int	flags;	/* 1: its first packet began before it, 2: the file's first, 4: its last */
	uint64_t	end;	/* the file's frames to the end of the last packet that ends on it, or -1 */
	int	nseg;
	size_t	n;
	uint8_t	seg[Nseg];
	uint8_t	body[255*Nseg];
};

static Kind kinds[] = {
	{"MPEG 1 stereo at 128 kbit/s", 1, 0, 0, 9, 417, 0, 0},
	{"MPEG 1 stereo at 128 kbit/s, tagged", 1, 0, 0, 9, 417, 2, 0},
	{"MPEG 1 mono at 32 kbit/s, with CRCs", 1, 1, 1, 1, 104, 0, 0},
	{"MPEG 2 stereo at 64 kbit/s, tagged", 0, 0, 0, 8, 208, 2, 0},
	{"MPEG 2 mono at 8 kbit/s", 0, 1, 0, 1, 26, 0, 0},
	{"MPEG 1 stereo, tagged with half its MP3 frames", 1, 0, 0, 9, 417, 1, 0},
	{"Ogg Vorbis stereo at 44100 Hz", 1, 0, 0, 0, 0, 0, 10},
	{"Ogg Vorbis mono at 22050 Hz, its comment over pages of its own", 0, 1, 0, 0, 0, 0, Maxcomment},
};

static char *dir;
static int failed;
static uint32_t seed;

static uint32_t
rnd(uint32_t n)
{
	seed = seed*1103515245 + 12345;
	return (seed >> 16) % n;
}

/* The n low bits of v put into b from its bit *at on. */
static void
put(uint8_t *b, size_t *at, uint32_t v, int n)
{
	for (; n > 0; n--, (*at)++)
		if (v>>(n-1) & 1)
			b[*at/8] |= 0x80 >> *at%8;
}

/*
 * A granule of a channel: up to most pairs of lines of 0 and 1, by the
 * format's first table, with their signs, into data, and what the side
 * information says of it into side.
 */
static void
granule(Kind *k, int most, uint8_t *data, size_t *at, uint8_t *side, size_t *sat)
{
	static const uint8_t code[4] = {1, 1, 1, 0}, len[4] = {1, 3, 2, 3};
	size_t start;
	int i, n, v;

	start = *at;
	n = 1 + rnd(most);
	for (i = 0; i < n; i++) {
		v = rnd(3) == 0 ? rnd(4) : 0;
		put(data, at, code[v], len[v]);
		if (v & 2)
			put(data, at, rnd(2), 1);
		if (v & 1)
			put(data, at, rnd(2), 1);
	}
	put(side, sat, (uint32_t)(*at - start), 12);
	put(side, sat, n, 9);	/* big_values */
	put(side, sat, 180 + rnd(16), 8);	/* global_gain */
	put(side, sat, 0, k->mpeg1 ? 4 : 9);	/* no scale factors */
	put(side, sat, 0, 1);	/* a long block */
	put(side, sat, 1<<10 | 1<<5 | 1, 15);	/* the first table, in the three regions */
	put(side, sat, 0, k->mpeg1 ? 10 : 9);
}

/* An MP3 frame's header, its CRC's two bytes left 0, and the bytes they take. */
static int
header(Kind *k, uint8_t *b)
{
	b[0] = 0xff;
	b[1] = 0xe2 | k->mpeg1<<3 | 0x10 | !k->crc;
	b[2] = k->bits << 4;
	b[3] = k->mono ? 0xc0 : 0;
	return k->crc ? 6 : 4;
}

/* k's MP3 into f, junk bytes put in its middle. */
static void
makemp3(Kind *k, FILE *f, int junk)
{
	static uint8_t frame[Nmp3][Maxsize], data[(Nmp3+1)*Maxsize];
	uint8_t tag[Maxsize];
	size_t at, sat;
	uint32_t own, start, end, borrow, max;
	int i, g, c, h, side, ngr, nch, most;

	ngr = k->mpeg1 ? 2 : 1;
	nch = k->mono ? 1 : 2;
	side = k->mpeg1 ? (k->mono ? 17 : 32) : (k->mono ? 9 : 17);
	memset(frame, 0, sizeof frame);
	memset(data, 0, sizeof data);
	h = header(k, frame[0]);
	own = k->size - h - side;
	most = own*8 / (6*ngr*nch);
	end = 0;
	for (i = 0; i < Nmp3; i++) {
		header(k, frame[i]);
		/* its data starts borrow bytes before its own place */
		max = i*own - end;
		if (max > (k->mpeg1 ? 511u : 255u))
			max = k->mpeg1 ? 511 : 255;
		borrow = rnd(4) == 0 ? max : rnd(max + 1);
		start = i*own - borrow;
		sat = 0;
		put(frame[i] + h, &sat, borrow, k->mpeg1 ? 9 : 8);
		sat += k->mpeg1 ? (k->mono ? 5+4 : 3+8) : (k->mono ? 1 : 2);
		at = (size_t)start*8;
		for (g = 0; g < ngr; g++)
			for (c = 0; c < nch; c++)
				granule(k, most, data, &at, frame[i] + h, &sat);
		end = (uint32_t)((at + 7) / 8);
	}
	for (i = 0; i < Nmp3; i++)
		memcpy(frame[i] + h + side, data + i*own, own);
	if (k->tag != 0) {
		memset(tag, 0, sizeof tag);
		header(k, tag);
		at = (h + side)*8;
		put(tag, &at, 'I'<<24 | 'n'<<16 | 'f'<<8 | 'o', 32);
		put(tag, &at, 1, 32);	/* the MP3 frames' count follows */
		put(tag, &at, Nmp3*k->tag/2, 32);
		put(tag, &at, 'L'<<24 | 'A'<<16 | 'M'<<8 | 'E', 32);
		at += (21-4)*8;
		put(tag, &at, Delay, 12);
		put(tag, &at, Padding, 12);
		fwrite(tag, 1, k->size, f);
	}
	for (i = 0; i < Nmp3; i++) {
		fwrite(frame[i], 1, k->size, f);
		if (i == Nmp3/2)
			for (c = 0; c < junk; c++)
				putc((int)rnd(255), f);
	}
}

/* The n low bits of v put into b from its bit *at on, the lowest first, as Vorbis packs them. */
static void
putlow(uint8_t *b, size_t *at, uint32_t v, int n)
{
	for (; n > 0; n--, v >>= 1, (*at)++)
		if (v & 1)
			b[*at/8] |= 1 << *at%8;
}

/* The CRC of an Ogg page's bytes, from crc. */
static uint32_t
oggcrc(uint32_t crc, uint8_t *b, size_t n)
{
	int i;

	for (; n > 0; n--) {
		crc ^= (uint32_t)*b++ << 24;
		for (i = 0; i < 8; i++)
			crc = crc<<1 ^ (crc>>31 ? 0x04c11db7 : 0);
	}
	return crc;
}

/* The page p into its file, the next begun. */
static void
endpage(Page *p)
{
	uint8_t h[27];
	size_t at;
	uint32_t crc;

	memset(h, 0, sizeof h);
	memcpy(h, "OggS", 4);
	h[5] = p->flags;
	at = 6*8;
	putlow(h, &at, (uint32_t)p->end, 32);
	putlow(h, &at, (uint32_t)(p->end >> 32), 32);
	putlow(h, &at, 1, 32);	/* the stream's number */
	putlow(h, &at, p->num++, 32);
	h[26] = p->nseg;
	crc = oggcrc(oggcrc(oggcrc(0, h, sizeof h), p->seg, p->nseg), p->body, p->n);
	putlow(h, &at, crc, 32);
	fwrite(h, 1, sizeof h, p->f);
	fwrite(p->seg, 1, p->nseg, p->f);
	fwrite(p->body, 1, p->n, p->f);
	p->flags = 0;
	p->nseg = 0;
	p->n = 0;
	p->end = ~0ull;
}

/* The packet at b of bits put on the page p and those after it, the file's frames to its end end. */
static void
packet(Page *p, uint8_t *b, size_t bits, uint64_t end)
{
	size_t n, k;
	int begun;

	n = (bits + 7) / 8;
	begun = 0;
	do {
		if (p->nseg == Nseg) {
			endpage(p);
			p->flags = begun;
		}
		k = n < 255 ? n : 255;
		p->seg[p->nseg++] = k;
		memcpy(p->body + p->n, b, k);
		p->n += k;
		b += k;
		n -= k;
		begun = 1;
	} while (k == 255);
	p->end = end;
}

/* The header packet of a type begun in b, of n bytes: the bit its first field starts at. */
static size_t
oggheader(uint8_t *b, size_t n, int type)
{
	memset(b, 0, n);
	b[0] = type;
	memcpy(b + 1, "vorbis", 6);
	return 7*8;
}

/* A codebook of codes of len bits each, dims numbers to a code, of -1.5 to 1.5 with values. */
static void
book(uint8_t *b, size_t *at, int len, int dims, int values)
{
	int i;

	putlow(b, at, 0x564342, 24);
	putlow(b, at, dims, 16);
	putlow(b, at, 1<<len, 24);
	putlow(b, at, 0, 2);	/* their lengths in no order, none left out */
	for (i = 0; i < 1<<len; i++)
		putlow(b, at, len-1, 5);
	putlow(b, at, values, 4);
	if (!values)
		return;
	putlow(b, at, 0x80000000 | 787<<21 | 3, 32);	/* from -3/2 */
	putlow(b, at, 788<<21 | 1, 32);	/* by 1 */
	putlow(b, at, 2-1, 4);	/* a value's bits */
	putlow(b, at, 0, 1);
	for (i = 0; i < 4; i++)
		putlow(b, at, i, 2);
}

/*
 * The setup header of nch channels into b, of n bytes: its bits. It
 * holds a codebook for the residue's two classes, one for the floor's
 * points and one for the residue's values, then a floor, a residue, a
 * mapping, which couples two channels, and a mode of short blocks.
 */
static size_t
setup(uint8_t *b, size_t n, int nch)
{
	static const int point[] = {40, 100, 200, 350, 550, 800};
	size_t at, i;

	at = oggheader(b, n, 5);
	putlow(b, &at, 3-1, 8);
	book(b, &at, 1, 1, 0);
	book(b, &at, 4, 1, 0);
	book(b, &at, 4, 2, 1);
	at += 6 + 16;	/* a time domain transform, which Vorbis leaves unused */

	putlow(b, &at, 1-1, 6);
	putlow(b, &at, 1, 16);	/* a floor of type 1 */
	putlow(b, &at, 2, 5);	/* in two partitions */
	putlow(b, &at, 0, 2*4);	/* of one class */
	putlow(b, &at, 3-1, 3);	/* of three points */
	putlow(b, &at, 0, 2);
	putlow(b, &at, 1+1, 8);	/* by the second codebook */
	putlow(b, &at, 1-1, 2);
	putlow(b, &at, 10, 4);	/* a point's bits */
	for (i = 0; i < nelem(point); i++)
		putlow(b, &at, point[i], 10);

	putlow(b, &at, 1-1, 6);
	putlow(b, &at, nch, 16);	/* a residue of type 1, or of type 2, both channels in one */
	putlow(b, &at, 0, 24);
	putlow(b, &at, nch*Block, 24);
	putlow(b, &at, 32-1, 24);	/* a partition's lines */
	putlow(b, &at, 2-1, 6);
	putlow(b, &at, 0, 8);	/* its classes by the first codebook */
	putlow(b, &at, 0, 4);	/* the first silent */
	putlow(b, &at, 1, 4);	/* the second in one pass */
	putlow(b, &at, 2, 8);	/* by the third codebook */

	putlow(b, &at, 1-1, 6);
	at += 16 + 1;	/* a mapping of type 0, of one floor and one residue */
	putlow(b, &at, nch-1, 1);
	if (nch == 2) {
		putlow(b, &at, 1-1, 8);
		putlow(b, &at, 0, 1);
		putlow(b, &at, 1, 1);
	}
	at += 2 + 3*8;

	putlow(b, &at, 1-1, 6);
	at += 1 + 16 + 16 + 8;
	putlow(b, &at, 1, 1);
	return at;
}

/*
 * k's Ogg Vorbis file into f, damaged so. A codebook's codes are of one
 * length, so that any bits are codes and a packet of sound, past its
 * floors' first heights, is drawn at random.
 */
static void
makeogg(Kind *k, FILE *f, int damaged)
{
	static Page p;
	static uint8_t b[Maxcomment + 64];
	size_t at, n;
	int i, c, nch, early, last;

	nch = k->mono ? 1 : 2;
	memset(&p, 0, sizeof p);
	p.f = f;
	p.flags = 2;	/* the file's first page */
	at = oggheader(b, sizeof b, 1);
	putlow(b, &at, 0, 32);
	putlow(b, &at, nch, 8);
	putlow(b, &at, k->mpeg1 ? 44100 : 22050, 32);
	at += 3*32;	/* its bit rates, left out */
	putlow(b, &at, 11, 4);	/* a short block of 2048 lines, a long one of 4096 */
	putlow(b, &at, 12, 4);
	putlow(b, &at, 1, 1);
	packet(&p, b, at, 0);
	endpage(&p);

	at = oggheader(b, sizeof b, 3);
	putlow(b, &at, 0, 32);	/* no encoder's name */
	putlow(b, &at, 1, 32);
	putlow(b, &at, k->comment, 32);
	memset(b + at/8, 'x', k->comment);
	b[at/8 + 1] = '=';
	at += (size_t)k->comment*8;
	putlow(b, &at, 1, 1);
	packet(&p, b, at, 0);
	packet(&p, b, setup(b, sizeof b, nch), 0);
	endpage(&p);

	for (i = 0; i < Npacket; i++) {
		n = 40 + rnd(260);
		memset(b, 0, n);
		at = 0;
		putlow(b, &at, damaged == Other && i >= Npacket/2 && i < Npacket/2 + Nother, 1);	/* its type, sound's 0 */
		for (c = 0; c < nch; c++) {
			putlow(b, &at, 1, 1);
			putlow(b, &at, 128 + rnd(128), 8);
			putlow(b, &at, 128 + rnd(128), 8);
			putlow(b, &at, rnd(1<<15), 24);
		}
		while (at < n*8)
			putlow(b, &at, rnd(2), 1);
		early = damaged == Early && i < Nother;
		last = i == Npacket-1 || (early && i%2 != 0);
		if (last)
			p.flags |= 4;	/* the file's last page */
		packet(&p, b, at, (uint64_t)i*Block - (last ? Trim : 0));
		if (early || (i == Npacket/2 && damaged == Junk))
			endpage(&p);
		if (i == Npacket/2 && damaged == Junk)
			for (c = 0; c < Njunk; c++)
				putc((int)rnd(255), f);
	}
	endpage(&p);
}

/* The decoder of the file at path, opened in the port's way how. */
static Decoder*
opened(char *path, int how)
{
	return decopen(path, how == 0 ? Gapless : Padded);
}

static void
fail(Kind *k, int how, char *what, uint64_t at)
{
	printf("dectest: %s, way %d: %s at %llu\n", k->name, how, what, (unsigned long long)at);
	failed = 1;
}

/* The frame of the ith seek in a file of n. */
static uint64_t
place(int i, uint64_t n, uint32_t size)
{
	switch (i % 4) {
	case 0:
		return i < 20 ? (uint64_t)i*61 : n - 1 - rnd(3000);
	case 1:
		/* about an MP3 frame's or a packet's edge */
		return (uint64_t)(1 + rnd((uint32_t)(n/size) - 2))*size - 1 + rnd(3);
	default:
		return ((uint64_t)rnd(0x8000)<<15 | rnd(0x8000)) % n;
	}
}

/* The frames of an MP3 frame of k's, or of a packet. */
static uint32_t
frames(Kind *k)
{
	if (k->comment != 0)
		return Block;
	return k->mpeg1 ? 1152 : 576;
}

/* Whether a reading left the n samples of b, all at Mark before it, as they were. */
static int
unwritten(int16_t *b, uint64_t n)
{
	uint64_t i;

	for (i = 0; i < n; i++)
		if (b[i] != Mark)
			return 0;
	return 1;
}

/*
 * k's decoder d sought and read, against all, the n frames its reading
 * from the start gives, of nch channels: where damaged, up to its
 * middle, the frames past it being other ones, and where its first pages
 * are, none, the seeks there alone.
 */
static void
seeks(Kind *k, int how, Decoder *d, int16_t *all, uint64_t n, uint32_t nch, int damaged)
{
	static int16_t buf[2*Nread];
	uint64_t at, want, got, same, most, j;
	uint32_t size;
	int i;

	size = frames(k);
	same = n;
	most = n;
	if (damaged == Early) {
		same = 0;
		most = Nother*Block;
	} else if (damaged) {
		same = n/2 - size;
		if (k->comment == 0)
			most = n - 10*size;
	}
	for (i = 0; i < Nseek; i++) {
		at = place(i, most, size);
		want = n - at < Nread ? n - at : Nread;
		if (decseek(d, at) != 0) {
			if (k->comment != 0 && at > same && decread(d, buf, 1) == 0)
				continue;
			fail(k, how, "not sought", at);
			return;
		}
		for (j = 0; j < want*nch; j++)
			buf[j] = Mark;
		got = decread(d, buf, want);
		if (got != want || unwritten(buf, want*nch) || (at + want <= same && memcmp(buf, all + at*nch, (size_t)want * nch * sizeof buf[0]) != 0)) {
			fail(k, how, "other frames than from the start", at);
			return;
		}
	}
	if (decseek(d, n) != 0 || decread(d, buf, 1) != 0 || decseek(d, n + 1) == 0)
		fail(k, how, "its end is wrong", n);
}

/* The file at path read from its start, then sought. */
static void
check(Kind *k, int how, char *path, int damaged)
{
	int16_t *all;
	Decoder *d;
	uint32_t rate, nch;
	uint64_t n, i, loud;

	d = opened(path, how);
	if (d == NULL) {
		fail(k, how, "not opened", 0);
		return;
	}
	decinfo(d, &rate, &nch, &n);
	if (k->comment != 0 && n != (Npacket-1)*Block - Trim)
		fail(k, how, "its length is wrong", n);
	all = malloc((size_t)n * nch * sizeof all[0]);
	if (all == NULL || n < Nread || decread(d, all, n) != n)
		fail(k, how, "not read", n);
	else {
		loud = 0;
		for (i = 0; i < n*nch; i++)
			loud += all[i] != 0;
		if (damaged != Early && loud < n*nch / (damaged ? 3 : 2))
			fail(k, how, "little sound", loud);
		seeks(k, how, d, all, n, nch, damaged);
	}
	free(all);
	decclose(d);
}

/* The file at path read whole, opened in the port's way how: its frames in memory of their own, their count into *n, or NULL. */
static int16_t*
whole(char *path, int how, uint64_t *n)
{
	int16_t *all;
	Decoder *d;
	uint32_t rate, nch;

	d = opened(path, how);
	if (d == NULL)
		return NULL;
	decinfo(d, &rate, &nch, n);
	all = malloc((size_t)*n * nch * sizeof all[0]);
	if (all != NULL && decread(d, all, *n) != *n) {
		free(all);
		all = NULL;
	}
	decclose(d);
	return all;
}

/* The file at path in the Classic's way, against the same gapless: what lies before the music, then the music. */
static void
checkpadded(Kind *k, char *path)
{
	int16_t *gapless, *padded;
	uint64_t n, np, i, first, nch;

	gapless = whole(path, 0, &n);
	padded = whole(path, 1, &np);
	nch = k->mono ? 1 : 2;
	first = k->tag != 0 ? frames(k) : 0;
	if (gapless == NULL || padded == NULL)
		fail(k, 1, "not read", 0);
	else {
		for (i = 0; i < first*nch; i++)
			if (padded[i] != 0) {
				fail(k, 1, "sound in the tag's MP3 frame", i/nch);
				break;
			}
		if (k->tag != 0)
			first += Delay + Decdelay;
		if (n > np - first)
			n = np - first;
		if (memcmp(padded + first*nch, gapless, (size_t)(n*nch) * sizeof gapless[0]) != 0)
			fail(k, 1, "the music lies elsewhere than", first);
	}
	free(gapless);
	free(padded);
}

/* An Ogg Vorbis file of three channels, more than the game's sound has, is refused. */
static void
checkchannels(void)
{
	char path[1024];
	Decoder *d;
	Kind *k;
	FILE *f;

	k = &kinds[nelem(kinds) - 1];
	snprintf(path, sizeof path, "%s/channels.ogg", dir);
	f = fopen(path, "wb");
	if (f == NULL) {
		fail(k, 0, "its file of three channels not written", 0);
		return;
	}
	makeogg(k, f, 0);
	fseek(f, Channels, SEEK_SET);
	putc(3, f);
	fclose(f);
	d = opened(path, 0);
	if (d != NULL) {
		fail(k, 0, "opened with three channels", 0);
		decclose(d);
	}
}

int
main(int argc, char *argv[])
{
	static char *name[Ndamage] = {"", "damaged", "other", "early"};
	char path[1024];
	Kind *k;
	FILE *f;
	int damaged, how;

	if (argc != 2) {
		fprintf(stderr, "usage: dectest dir\n");
		return 2;
	}
	dir = argv[1];
	for (k = kinds; k < kinds + nelem(kinds); k++)
		for (damaged = Whole; damaged < (k->comment != 0 ? Ndamage : Other); damaged++) {
			seed = (uint32_t)(k - kinds) + 1;
			snprintf(path, sizeof path, "%s/%d%s.%s", dir, (int)(k - kinds),
				name[damaged], k->comment != 0 ? "ogg" : "mp3");
			f = fopen(path, "wb");
			if (f == NULL) {
				printf("dectest: cannot write %s\n", path);
				return 1;
			}
			if (k->comment != 0)
				makeogg(k, f, damaged);
			else
				makemp3(k, f, damaged == Junk ? Njunk : 0);
			if (fclose(f) != 0) {
				printf("dectest: cannot write %s\n", path);
				return 1;
			}
			for (how = 0; how < Nhow; how++)
				check(k, how, path, damaged);
			if (!damaged && k->comment == 0)
				checkpadded(k, path);
		}
	checkchannels();
	if (!failed)
		printf("dectest: ok\n");
	return failed;
}
