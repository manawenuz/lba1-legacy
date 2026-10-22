/*
 * The port's data, shared by sdl.c, which reads SDL's headers alone, and
 * the files that stand for DOS, which read the game's (sys/compat.h
 * first). <stdint.h> before it.
 */

#define USED(x)		((void)(x))
#define nelem(a)	(sizeof(a)/sizeof((a)[0]))

enum
{
	Ahead = 8,	/* the CD's frames handed on before the clock passes them */
	Ngame = 8,	/* the game's directories at most, -g's (sdl.c) */
	Ncd = 8,	/* the CDs at most, -c's (sdl.c) */
};

enum
{
	Svga,		/* the game's, VESA mode 101h in LBA.EXE */
	Mcga,		/* 320x200, mode 13h, the movies' */
};

typedef struct Vga Vga;

/*
 * the video card as a linear frame buffer shows it: its memory, 640 by
 * 480, of which mode 13h shows 320 by 200, its DAC of 6-bit values, and
 * its mode
 */
struct Vga
{
	uint8_t	vram[640*480];
	uint8_t	dac[256][3];
	int	mode;
};

/* The calls files.c's writer makes of its lock, sdl.c's (setwriter) */
enum
{
	Wlock,
	Wunlock,
	Wwait,		/* the lock given up until a wake, then taken back */
	Wwake,		/* every waiter woken */
};

/* sys/lba.cfg's bytes and a 0, made by the Makefile: the program's own text of lba.cfg (sys.c) */
extern uint8_t	lbacfg[];

/* a CD's image, a cue sheet and its files or an ISO (cdimage.c) */
typedef struct Image Image;

extern Vga	vga;	/* the video card (video.c) */
extern uint16_t	AsciiMode;	/* the keys passed to the BIOS's buffer too, for GetAscii (keyb.c) */
extern char	PathConfigFile[];	/* lba.cfg's name, InitAdelineSystem's (sys.c) */
extern volatile uint32_t	TimerRef;	/* the game's time, in the PIT's ticks of 50 Hz (timer.c) */
extern int32_t	Wave_Driver_Enable;	/* the samples' driver loaded (wave.c) */
extern int32_t	PlayRate;	/* the samples' rate, in Hz */
