#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "dos.h"
#include "dat.h"
#include "fns.h"

/*
 * FEATURE: F9's screenshots (replay.c's keyboard), the screen shown
 * written as Screenshot\LBA00000.BMP in the preferences, each numbered
 * past those already there. Taken from LbaWin 0.8.1, which writes Log.
 */

/* v at p, least byte first */
static void
put32(uint8_t *p, uint32_t v)
{
	p[0] = v;
	p[1] = v>>8;
	p[2] = v>>16;
	p[3] = v>>24;
}

/* SaveBmp is LbaWin.exe 0x4039f0: the w by h pixels at b as a BMP of the DAC's 256 colours, its lines from the last. */
static void
SaveBmp(char *path, uint8_t *b, int32_t w, int32_t h)
{
	enum {
		Info = 14,	/* the picture's header, after the file's */
		Colours = Info + 40,
		Pixels = Colours + 256*4,
	};
	uint8_t head[Pixels];
	uint32_t pal[256];
	int32_t f, i;

	f = OpenWrite(path);
	if (f == 0)
		return;
	memset(head, 0, sizeof head);
	memcpy(head, "BM", 2);
	put32(head+2, Pixels + w*h);
	put32(head+10, Pixels);
	put32(head+Info, Colours - Info);
	put32(head+Info+4, w);
	put32(head+Info+8, h);
	head[Info+12] = 1;	/* plane */
	head[Info+14] = 8;	/* bits a pixel */
	put32(head+Info+20, w*h);
	dacrgb(pal);
	for (i = 0; i < 256; i++)
		put32(head + Colours + 4*i, pal[i] & 0xFFFFFF);
	Write(f, head, sizeof head);
	for (i = h - 1; i >= 0; i--)
		Write(f, b + i*w, w);
	Close(f);
}

/* TakeScreenShot is LbaWin.exe 0x41bfd0, its numbers InitDirectories' (0x41dbf0): the screen shown in the next file. */
void
TakeScreenShot(void)
{
	static int32_t NumScreenShot = -1;	/* LbaWin.exe 0x430314, -1 until the files there are read */
	struct find_t ft;
	char path[32];
	unsigned r;
	int n;

	if (NumScreenShot < 0) {
		NumScreenShot = 0;
		for (r = _dos_findfirst("Screenshot\\LBA*.BMP", _A_NORMAL, &ft); r == 0; r = _dos_findnext(&ft))
			if (sscanf(ft.name, "LBA%d", &n) == 1 && n >= NumScreenShot)
				NumScreenShot = n + 1;
	}
	snprintf(path, sizeof path, "Screenshot\\LBA%05d.BMP", (int)NumScreenShot++);
	if (vga.mode == Mcga)
		SaveBmp(path, vga.vram, 320, 200);
	else
		SaveBmp(path, vga.vram, Screen_X, Screen_Y);
}
