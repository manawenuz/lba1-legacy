#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include "dat.h"
#include "fns.h"

/*
 * SDL3, which no other file knows: the window and what it shows, the
 * sound's streams, the keyboard's and the gamepads' events, the clock,
 * and the start of the program.
 */

enum
{
	Ext = 0x100,	/* an extended key: E0 before its code */
	Up = 0x80,	/* a key's release, its code's top bit */
	Kw = 0x2C,	/* W on AZERTY, the game's K_W */
	Winh = 2*480,	/* the window's first height at most, at a display's scale of 1: the game's 480 lines twice */
	Drift = 5000,	/* the most steer nudges a stream's rate, in millionths */
	Screen = 16683,	/* us, a frame of the screen */
	Dry = 2000,	/* us, the most a stream run dry still holds */
	Quiet = 16,	/* a sample of the music within this of 0 is silence: -66 dB */
	Burst = 100000,	/* us, the most the clock hands on at once, timer.c's Late */
	Again = 2000,	/* ms from a sound device that failed to open to the next try */
	Npad = 8,	/* the gamepads open at once, at most */
	Deadzone = 10000,	/* a stick's or a trigger's, the Classic's */
	Firstaxis = 21,	/* the code of the left stick's left, the axes' first */
	Padmoves = 0xF<<SDL_GAMEPAD_BUTTON_DPAD_UP | 0x3FF<<Firstaxis,	/* the cross's codes, the sticks' and the triggers' */
	Nalert = 2048,	/* a message's bytes at most, its files' and its folder's names among them */
};

static const char title[] = "Little Big Adventure";	/* the window's, and the messages' */
static SDL_Window *window;
static SDL_Renderer *renderer;
static SDL_Texture *texture;	/* the screen as shown, made for Wide_X (maketexture) */
static uint8_t *lastvram;	/* the frame last shown, its size and its DAC */
static int lastw, lasth;
static uint8_t lastdac[256][3];
static int stale = 1;	/* the window lacks the frame last shown */
static int dummy;	/* SDL's dummy video, where nothing shows */
static int winw, winh;	/* the window's first size for the screen's width (place) */
static int recentre;	/* that size and the display's middle to be given to the window as it leaves the whole display */
static int dispw, disph, dispset;	/* the display setdisplay gave, -D's or a record's */
static uint64_t dispframe;	/* ns, the display's frame setrefresh gave, 0 unknown */
static int frameset;
static int framegiven;	/* -R gave dispframe, which the presents keep to too */
static int vsyncwant;	/* the refreshes a present waits for, as sdlvsync was last asked */
static int vsynclast;	/* the renderer's vsync, as made or as last asked */
static int vsyncsaid;	/* the renderer's refusal said */
static int textinput;	/* SDL's text input on */
static int lastscan;	/* the last key pressed, for its text */
static SDL_AtomicInt polled;	/* SDL's ticks at the last poll */
static SDL_AtomicInt ending;	/* the program's end begun */
static int recorded;	/* the run records its input or replays it, without a box for the player */
static SDL_TimerID watchid;	/* the watchdog's timer */
static SDL_Mutex *wlock;	/* files.c's writer's lock, and its condition */
static SDL_Condition *wcond;
static SDL_Thread *wthread;

/*
 * The organisation and the application that name the preferences'
 * folder SDL makes: Adeline\Little Big Adventure in the user's AppData
 * on Windows, lba1 in XDG_DATA_HOME or ~/.local/share elsewhere, SDL
 * leaving out an empty organisation.
 */
#ifdef _WIN32
static const char preforg[] = "Adeline";
static const char prefapp[] = "Little Big Adventure";
#else
static const char preforg[] = "";
static const char prefapp[] = "lba1";
#endif

/*
 * The screen's scale modes: SDL's linear filter, as the Classic 3.2.3
 * gives its texture (TLBA1C.exe 0x406b70), where lba.cfg's
 * SmoothScaling is ON, the default (sdlfilter), and with OFF SDL 3.4's
 * pixel art mode, which draws each pixel the same size at any scale and
 * blends the line between two, where the headers name it, the nearest
 * pixel otherwise. scale takes the nearest pixel too from a library
 * older than 3.4, which a build on 3.4's headers may run on.
 */
#if SDL_VERSION_ATLEAST(3, 4, 0)
static const SDL_ScaleMode pixelart = SDL_SCALEMODE_PIXELART;
#else
static const SDL_ScaleMode pixelart = SDL_SCALEMODE_NEAREST;
#endif
static int smooth = 1;	/* the screen scaled through the linear filter */

/* SDL's scan codes, USB's, to the PC keyboard's (XT set 1) */
static const uint16_t xt[SDL_SCANCODE_COUNT] = {
	[SDL_SCANCODE_A] = 0x1E, [SDL_SCANCODE_B] = 0x30, [SDL_SCANCODE_C] = 0x2E,
	[SDL_SCANCODE_D] = 0x20, [SDL_SCANCODE_E] = 0x12, [SDL_SCANCODE_F] = 0x21,
	[SDL_SCANCODE_G] = 0x22, [SDL_SCANCODE_H] = 0x23, [SDL_SCANCODE_I] = 0x17,
	[SDL_SCANCODE_J] = 0x24, [SDL_SCANCODE_K] = 0x25, [SDL_SCANCODE_L] = 0x26,
	[SDL_SCANCODE_M] = 0x32, [SDL_SCANCODE_N] = 0x31, [SDL_SCANCODE_O] = 0x18,
	[SDL_SCANCODE_P] = 0x19, [SDL_SCANCODE_Q] = 0x10, [SDL_SCANCODE_R] = 0x13,
	[SDL_SCANCODE_S] = 0x1F, [SDL_SCANCODE_T] = 0x14, [SDL_SCANCODE_U] = 0x16,
	[SDL_SCANCODE_V] = 0x2F, [SDL_SCANCODE_W] = 0x11, [SDL_SCANCODE_X] = 0x2D,
	[SDL_SCANCODE_Y] = 0x15, [SDL_SCANCODE_Z] = 0x2C,
	[SDL_SCANCODE_1] = 0x02, [SDL_SCANCODE_2] = 0x03, [SDL_SCANCODE_3] = 0x04,
	[SDL_SCANCODE_4] = 0x05, [SDL_SCANCODE_5] = 0x06, [SDL_SCANCODE_6] = 0x07,
	[SDL_SCANCODE_7] = 0x08, [SDL_SCANCODE_8] = 0x09, [SDL_SCANCODE_9] = 0x0A,
	[SDL_SCANCODE_0] = 0x0B,
	[SDL_SCANCODE_RETURN] = 0x1C, [SDL_SCANCODE_ESCAPE] = 0x01,
	[SDL_SCANCODE_BACKSPACE] = 0x0E, [SDL_SCANCODE_TAB] = 0x0F,
	[SDL_SCANCODE_SPACE] = 0x39, [SDL_SCANCODE_MINUS] = 0x0C,
	[SDL_SCANCODE_EQUALS] = 0x0D, [SDL_SCANCODE_LEFTBRACKET] = 0x1A,
	[SDL_SCANCODE_RIGHTBRACKET] = 0x1B, [SDL_SCANCODE_BACKSLASH] = 0x2B,
	[SDL_SCANCODE_NONUSHASH] = 0x2B, [SDL_SCANCODE_SEMICOLON] = 0x27,
	[SDL_SCANCODE_APOSTROPHE] = 0x28, [SDL_SCANCODE_GRAVE] = 0x29,
	[SDL_SCANCODE_COMMA] = 0x33, [SDL_SCANCODE_PERIOD] = 0x34,
	[SDL_SCANCODE_SLASH] = 0x35, [SDL_SCANCODE_CAPSLOCK] = 0x3A,
	[SDL_SCANCODE_F1] = 0x3B, [SDL_SCANCODE_F2] = 0x3C, [SDL_SCANCODE_F3] = 0x3D,
	[SDL_SCANCODE_F4] = 0x3E, [SDL_SCANCODE_F5] = 0x3F, [SDL_SCANCODE_F6] = 0x40,
	[SDL_SCANCODE_F7] = 0x41, [SDL_SCANCODE_F8] = 0x42, [SDL_SCANCODE_F9] = 0x43,
	[SDL_SCANCODE_F10] = 0x44, [SDL_SCANCODE_F11] = 0x57, [SDL_SCANCODE_F12] = 0x58,
	[SDL_SCANCODE_SCROLLLOCK] = 0x46,
	[SDL_SCANCODE_INSERT] = Ext|0x52, [SDL_SCANCODE_HOME] = Ext|0x47,
	[SDL_SCANCODE_PAGEUP] = Ext|0x49, [SDL_SCANCODE_DELETE] = Ext|0x53,
	[SDL_SCANCODE_END] = Ext|0x4F, [SDL_SCANCODE_PAGEDOWN] = Ext|0x51,
	[SDL_SCANCODE_RIGHT] = Ext|0x4D, [SDL_SCANCODE_LEFT] = Ext|0x4B,
	[SDL_SCANCODE_DOWN] = Ext|0x50, [SDL_SCANCODE_UP] = Ext|0x48,
	[SDL_SCANCODE_NUMLOCKCLEAR] = 0x45, [SDL_SCANCODE_KP_DIVIDE] = Ext|0x35,
	[SDL_SCANCODE_KP_MULTIPLY] = 0x37, [SDL_SCANCODE_KP_MINUS] = 0x4A,
	[SDL_SCANCODE_KP_PLUS] = 0x4E, [SDL_SCANCODE_KP_ENTER] = Ext|0x1C,
	[SDL_SCANCODE_KP_1] = 0x4F, [SDL_SCANCODE_KP_2] = 0x50, [SDL_SCANCODE_KP_3] = 0x51,
	[SDL_SCANCODE_KP_4] = 0x4B, [SDL_SCANCODE_KP_5] = 0x4C, [SDL_SCANCODE_KP_6] = 0x4D,
	[SDL_SCANCODE_KP_7] = 0x47, [SDL_SCANCODE_KP_8] = 0x48, [SDL_SCANCODE_KP_9] = 0x49,
	[SDL_SCANCODE_KP_0] = 0x52, [SDL_SCANCODE_KP_PERIOD] = 0x53,
	[SDL_SCANCODE_NONUSBACKSLASH] = 0x56,
	[SDL_SCANCODE_LCTRL] = 0x1D, [SDL_SCANCODE_LSHIFT] = 0x2A,
	[SDL_SCANCODE_LALT] = 0x38, [SDL_SCANCODE_RCTRL] = Ext|0x1D,
	[SDL_SCANCODE_RSHIFT] = 0x36, [SDL_SCANCODE_RALT] = Ext|0x38,
};

/*
 * SDL's keys and the virtual keys the Classic gives them, SdlKeyToVk's
 * cases (TLBA1C.exe 0x405ce0), the symbols among them a French
 * keyboard's keys
 */
static struct {
	SDL_Keycode	key;
	uint8_t	vk;
} keyvk[] = {
	{SDLK_BACKSPACE, 0x08}, {SDLK_TAB, 0x09}, {SDLK_RETURN, 0x0D},
	{SDLK_ESCAPE, 0x1B}, {SDLK_SPACE, 0x20}, {SDLK_EXCLAIM, 0x3D},
	{SDLK_DOLLAR, 0x3B}, {SDLK_RIGHTPAREN, 0xBD}, {SDLK_ASTERISK, 0x3F},
	{SDLK_COMMA, 0xBC}, {SDLK_0, 0x30}, {SDLK_1, 0x31}, {SDLK_2, 0x32},
	{SDLK_3, 0x33}, {SDLK_4, 0x34}, {SDLK_5, 0x35}, {SDLK_6, 0x36},
	{SDLK_7, 0x37}, {SDLK_8, 0x38}, {SDLK_9, 0x39}, {SDLK_COLON, 0x3E},
	{SDLK_SEMICOLON, 0xBA}, {SDLK_LESS, 0x3C}, {SDLK_EQUALS, 0xBB},
	{SDLK_CARET, 0x40}, {SDLK_A, 0x41}, {SDLK_B, 0x42}, {SDLK_C, 0x43},
	{SDLK_D, 0x44}, {SDLK_E, 0x45}, {SDLK_F, 0x46}, {SDLK_G, 0x47},
	{SDLK_H, 0x48}, {SDLK_I, 0x49}, {SDLK_J, 0x4A}, {SDLK_K, 0x4B},
	{SDLK_L, 0x4C}, {SDLK_M, 0x4D}, {SDLK_N, 0x4E}, {SDLK_O, 0x4F},
	{SDLK_P, 0x50}, {SDLK_Q, 0x51}, {SDLK_R, 0x52}, {SDLK_S, 0x53},
	{SDLK_T, 0x54}, {SDLK_U, 0x55}, {SDLK_V, 0x56}, {SDLK_W, 0x57},
	{SDLK_X, 0x58}, {SDLK_Y, 0x59}, {SDLK_Z, 0x5A}, {SDLK_DELETE, 0x2E},
	{SDLK_CAPSLOCK, 0x14}, {SDLK_F1, 0x70}, {SDLK_F2, 0x71},
	{SDLK_F3, 0x72}, {SDLK_F4, 0x73}, {SDLK_F5, 0x74}, {SDLK_F6, 0x75},
	{SDLK_F7, 0x76}, {SDLK_F8, 0x77}, {SDLK_F9, 0x78}, {SDLK_F10, 0x79},
	{SDLK_F11, 0x7A}, {SDLK_F12, 0x7B}, {SDLK_PRINTSCREEN, 0x2C},
	{SDLK_SCROLLLOCK, 0x91}, {SDLK_PAUSE, 0x13}, {SDLK_INSERT, 0x2D},
	{SDLK_HOME, 0x24}, {SDLK_PAGEUP, 0x21}, {SDLK_END, 0x23},
	{SDLK_PAGEDOWN, 0x22}, {SDLK_RIGHT, 0x27}, {SDLK_LEFT, 0x25},
	{SDLK_DOWN, 0x28}, {SDLK_UP, 0x26}, {SDLK_NUMLOCKCLEAR, 0x90},
	{SDLK_KP_DIVIDE, 0x6F}, {SDLK_KP_MULTIPLY, 0x6A},
	{SDLK_KP_MINUS, 0x6D}, {SDLK_KP_PLUS, 0x6B}, {SDLK_KP_ENTER, 0x6C},
	{SDLK_KP_1, 0x61}, {SDLK_KP_2, 0x62}, {SDLK_KP_3, 0x63},
	{SDLK_KP_4, 0x64}, {SDLK_KP_5, 0x65}, {SDLK_KP_6, 0x66},
	{SDLK_KP_7, 0x67}, {SDLK_KP_8, 0x68}, {SDLK_KP_9, 0x69},
	{SDLK_KP_0, 0x60}, {SDLK_KP_PERIOD, 0x6E}, {SDLK_APPLICATION, 0x5D},
	{SDLK_F13, 0x7C}, {SDLK_F14, 0x7D}, {SDLK_F15, 0x7E},
	{SDLK_F16, 0x7F}, {SDLK_F17, 0x80}, {SDLK_F18, 0x81},
	{SDLK_F19, 0x82}, {SDLK_F20, 0x83}, {SDLK_F21, 0x84},
	{SDLK_F22, 0x85}, {SDLK_F23, 0x86}, {SDLK_F24, 0x87},
	{SDLK_LCTRL, 0xA2}, {SDLK_LSHIFT, 0xA0}, {SDLK_LALT, 0xA4},
	{SDLK_LGUI, 0x5B}, {SDLK_RCTRL, 0xA3}, {SDLK_RSHIFT, 0xA1},
	{SDLK_RALT, 0xA5}, {SDLK_RGUI, 0x5C},
};

/*
 * The BIOS's words for the keys that type no character (its function
 * 0, which GetAscii called): scan code and character, 0 for most.
 */
static const struct {
	uint8_t	scan;
	uint16_t	word;
} biosspecial[] = {
	{0x01, 0x011B}, {0x0E, 0x0E08}, {0x0F, 0x0F09}, {0x1C, 0x1C0D},
	{0x48, 0x4800}, {0x50, 0x5000}, {0x4B, 0x4B00}, {0x4D, 0x4D00},
	{0x47, 0x4700}, {0x4F, 0x4F00}, {0x49, 0x4900}, {0x51, 0x5100},
	{0x52, 0x5200}, {0x53, 0x5300},
	{0x3B, 0x3B00}, {0x3C, 0x3C00}, {0x3D, 0x3D00}, {0x3E, 0x3E00},
	{0x3F, 0x3F00}, {0x40, 0x4000}, {0x41, 0x4100}, {0x42, 0x4200},
	{0x43, 0x4300}, {0x44, 0x4400}, {0x57, 0x8500}, {0x58, 0x8600},
};

/* CP437's upper half, in Unicode */
static const uint16_t cp437[128] = {
	0x00C7, 0x00FC, 0x00E9, 0x00E2, 0x00E4, 0x00E0, 0x00E5, 0x00E7,
	0x00EA, 0x00EB, 0x00E8, 0x00EF, 0x00EE, 0x00EC, 0x00C4, 0x00C5,
	0x00C9, 0x00E6, 0x00C6, 0x00F4, 0x00F6, 0x00F2, 0x00FB, 0x00F9,
	0x00FF, 0x00D6, 0x00DC, 0x00A2, 0x00A3, 0x00A5, 0x20A7, 0x0192,
	0x00E1, 0x00ED, 0x00F3, 0x00FA, 0x00F1, 0x00D1, 0x00AA, 0x00BA,
	0x00BF, 0x2310, 0x00AC, 0x00BD, 0x00BC, 0x00A1, 0x00AB, 0x00BB,
	0x2591, 0x2592, 0x2593, 0x2502, 0x2524, 0x2561, 0x2562, 0x2556,
	0x2555, 0x2563, 0x2551, 0x2557, 0x255D, 0x255C, 0x255B, 0x2510,
	0x2514, 0x2534, 0x252C, 0x251C, 0x2500, 0x253C, 0x255E, 0x255F,
	0x255A, 0x2554, 0x2569, 0x2566, 0x2560, 0x2550, 0x256C, 0x2567,
	0x2568, 0x2564, 0x2565, 0x2559, 0x2558, 0x2552, 0x2553, 0x256B,
	0x256A, 0x2518, 0x250C, 0x2588, 0x2584, 0x258C, 0x2590, 0x2580,
	0x03B1, 0x00DF, 0x0393, 0x03C0, 0x03A3, 0x03C3, 0x00B5, 0x03C4,
	0x03A6, 0x0398, 0x03A9, 0x03B4, 0x221E, 0x03C6, 0x03B5, 0x2229,
	0x2261, 0x00B1, 0x2265, 0x2264, 0x2320, 0x2321, 0x00F7, 0x2248,
	0x00B0, 0x2219, 0x00B7, 0x221A, 0x207F, 0x00B2, 0x25A0, 0x00A0,
};

/*
 * alert: a line for the player, on stderr and, as a program started from
 * a desktop shows none, in a box, the game's window hidden and the
 * watchdog waiting, but for a record's run and a replay. With again set
 * the box asks whether to try once more: 1 but where the player answers
 * to go without, as a box closed answers nothing, else 0.
 */
int
alert(int again, char *fmt, ...)
{
	static const SDL_MessageBoxButtonData close[] = {
		{SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT | SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, 0, "Close"},
	};
	static const SDL_MessageBoxButtonData retry[] = {	/* the first has zenity's focus */
		{SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, 1, "Try again"},
		{0, 0, "Quit without saving"},
	};
	SDL_MessageBoxData box;
	char text[Nalert];
	va_list arg;
	int id, ok, was;

	va_start(arg, fmt);
	vsnprintf(text, sizeof text, fmt, arg);
	va_end(arg);
	fprintf(stderr, "lba: %s\n", text);
	if (recorded)
		return 0;
	was = SDL_SetAtomicInt(&ending, 1);
	if (window != NULL)
		SDL_HideWindow(window);
	memset(&box, 0, sizeof box);
	box.flags = SDL_MESSAGEBOX_ERROR;
	box.title = title;
	box.message = text;
	box.buttons = again ? retry : close;
	box.numbuttons = again ? (int)SDL_arraysize(retry) : (int)SDL_arraysize(close);
	id = 1;
	ok = SDL_ShowMessageBox(&box, &id);
	SDL_SetAtomicInt(&polled, (int)SDL_GetTicks());
	SDL_SetAtomicInt(&ending, was);
	return again && ok && id != 0;
}

/* fatal: a fault the program cannot go on from told to the player, and its end. */
void
fatal(char *fmt, ...)
{
	char text[Nalert];
	va_list arg;

	va_start(arg, fmt);
	vsnprintf(text, sizeof text, fmt, arg);
	va_end(arg);
	alert(0, "%s", text);
	portexit(1);
}

/*
 * A loop that waits without idle hangs the game, since only pumping moves
 * the clocks and the keys: say so when no events were taken for 2 s. A
 * replay waits on nothing outside it, so that such a loop never ends
 * there: after 10 s it is ended, a failure. The program's end, where the
 * writer puts the last files on the disk without a pump, has 60 s.
 */
static Uint32 SDLCALL
watchdog(void *arg, SDL_TimerID id, Uint32 interval)
{
	static int warned;
	unsigned t, p;

	USED(arg);
	USED(id);
	/* the last poll read before the clock, which cannot then be the earlier */
	p = (unsigned)SDL_GetAtomicInt(&polled);
	t = (unsigned)SDL_GetTicks() - p;
	if (SDL_GetAtomicInt(&ending)) {
		if (t >= 60000 && playing()) {
			fprintf(stderr, "lba: the replay's end hangs: ended\n");
			_Exit(1);
		}
		return interval;
	}
	if (t < 2000)
		warned = 0;
	else if (!warned) {
		fprintf(stderr, "lba: no events taken for %u ms: a loop waits without idle\n", t);
		warned = 1;
	}
	if (t >= 10000 && playing()) {
		fprintf(stderr, "lba: the replay hangs: ended\n");
		_Exit(1);
	}
	return interval;
}

/*
 * The watchdog started once the start has bound the game's files and
 * opened the record and the replay, which it reads from its thread, its
 * clock from now.
 */
static void
startwatch(void)
{
	SDL_SetAtomicInt(&polled, (int)SDL_GetTicks());
	watchid = SDL_AddTimer(500, watchdog, NULL);
}

/* portexit is the C library's exit for the port: the program's end, which the watchdog lets run. */
void
portexit(int status)
{
	SDL_SetAtomicInt(&ending, 1);
	exit(status);
}

/* The writer's lock, for files.c: its calls on SDL's mutex and condition. */
static void
writehook(int op)
{
	switch (op) {
	case Wlock:
		SDL_LockMutex(wlock);
		break;
	case Wunlock:
		SDL_UnlockMutex(wlock);
		break;
	case Wwait:
		SDL_WaitCondition(wcond, wlock);
		break;
	case Wwake:
		SDL_BroadcastCondition(wcond);
		break;
	default:
		fprintf(stderr, "lba: the writer's lock called with %d\n", op);
		break;
	}
}

static int SDLCALL
writing(void *arg)
{
	USED(arg);
	writer();
	return 0;
}

/*
 * The preferences' last files written and the writer's thread ended,
 * before SDL_Quit and at exit, under the watchdog's watch of the
 * program's end, which then stops. A request to end changes nothing
 * meanwhile (holdterm), so that every save asked reaches the disk.
 */
static void
endwriter(void)
{
	char err[Nalert];

	SDL_SetAtomicInt(&ending, 1);
	holdterm(1);
	while (endwrites(err, sizeof err) < 0 && alert(1, "%s", err))
		;
	if (wthread != NULL) {
		SDL_WaitThread(wthread, NULL);
		wthread = NULL;
	}
	setwriter(NULL);
	holdterm(0);
	SDL_DestroyCondition(wcond);
	SDL_DestroyMutex(wlock);
	wcond = NULL;
	wlock = NULL;
	if (watchid != 0) {
		SDL_RemoveTimer(watchid);
		watchid = 0;
	}
}

/*
 * The writer of the preferences' files and reader of the game's data
 * files (files.c), on a thread of its own, so that the disk's waits
 * fall outside the game's, or on SDL's failure to make it the files
 * written at once. Its end at exit comes after the record's
 * (recordinput), registered later.
 */
static void
startwriter(void)
{
	atexit(endwriter);
	wlock = SDL_CreateMutex();
	wcond = SDL_CreateCondition();
	if (wlock != NULL && wcond != NULL) {
		setwriter(writehook);
		wthread = SDL_CreateThread(writing, "writer", NULL);
		if (wthread != NULL)
			return;
		setwriter(NULL);
	}
	fprintf(stderr, "lba: no writer thread, the files written at once: %s\n", SDL_GetError());
	SDL_DestroyCondition(wcond);
	SDL_DestroyMutex(wlock);
	wcond = NULL;
	wlock = NULL;
}

void
sdlclose(void)
{
	hookkeys(0);
	endwriter();
	SDL_Quit();
}

/*
 * SDL and the window, its texture made by sdlscreen. The signals stay
 * timer.c's: SDL would make them a quit event, which a busy loop never
 * reads. A display that scales its windows gives this one every pixel it
 * has, in place of a picture drawn smaller and enlarged.
 *
 * FEATURE: the window is made hidden, for sdlfullscreen to show it once
 * the game has read lba.cfg, on the whole display from its first frame
 * where FlagFullScreen says so, as the Classic makes its window hidden
 * for the whole display. Taken from the Classic 3.2.3.
 */
static void
sdlinit(void)
{
	SDL_Surface *icon;

	/* An identifier would become the window's class on X11, in place of the program's file name. */
	SDL_SetAppMetadata(title, NULL, NULL);
	SDL_SetHint(SDL_HINT_NO_SIGNAL_HANDLERS, "1");
	if (!SDL_Init(SDL_INIT_VIDEO))
		fatal("SDL_Init: %s", SDL_GetError());
	dummy = SDL_GetCurrentVideoDriver() != NULL && strcmp(SDL_GetCurrentVideoDriver(), "dummy") == 0;
	if (!SDL_CreateWindowAndRenderer(title, 2*Screen_X, 2*Screen_Y,
	    SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIDDEN | SDL_WINDOW_HIGH_PIXEL_DENSITY, &window, &renderer))
		fatal("SDL_CreateWindowAndRenderer: %s", SDL_GetError());
	/*
	 * After the exit handlers the graphics driver registered as the
	 * window was made, so that SDL ends before them: NVIDIA's EGL takes
	 * itself down in its own, and the renderer's end then calls it.
	 */
	atexit(sdlclose);
	SDL_GetRenderVSync(renderer, &vsynclast);
	/* The window's icon: SDL's dummy video, which the replays use, refuses it. */
	icon = SDL_LoadBMP_IO(SDL_IOFromConstMem(lbabmp, nlbabmp), true);
	if (icon != NULL) {
		SDL_SetWindowIcon(window, icon);
		SDL_DestroySurface(icon);
	}
	SDL_StopTextInput(window);
	startwriter();
}

/* The display DesiredDisplayNum chose, or 0 */
static SDL_DisplayID wantdisplay;

/*
 * The window's display: the one DesiredDisplayNum chose while the
 * window is hidden, else the one SDL gives it, or the primary.
 */
static SDL_DisplayID
windisplay(void)
{
	SDL_DisplayID d;

	if (wantdisplay != 0 && (SDL_GetWindowFlags(window) & SDL_WINDOW_HIDDEN) != 0)
		return wantdisplay;
	d = SDL_GetDisplayForWindow(window);
	if (d == 0)
		d = SDL_GetPrimaryDisplay();
	return d;
}

/*
 * FEATURE: the display's size, which the wide screen takes its shape
 * from: the one -D or a record gave (setdisplay), else the desktop's of
 * the window's display, or 0 by 0 on SDL's error. The port's own.
 */
void
sdldesktop(int *w, int *h)
{
	const SDL_DisplayMode *m;

	if (dispset) {
		*w = dispw;
		*h = disph;
		return;
	}
	*w = *h = 0;
	m = SDL_GetDesktopDisplayMode(windisplay());
	if (m == NULL)
		return;
	*w = m->w;
	*h = m->h;
}

/*
 * FEATURE: the window, hidden, put in the middle of DesiredDisplayNum's
 * display: the nth of SDL's from 0, and the first, SDL's primary, when
 * n lies below 0 or past the last, as the Classic 3.2.3's
 * SDLViewer::ChooseDisplayMode takes display 0 (TLBA1C.exe 0x4072e0).
 * SDL's X11 and Wayland move a hidden window as it shows, and give it
 * the display it was made on until then: wantdisplay keeps the choice
 * for the window's size and place. Taken from the Classic 3.2.3.
 */
void
sdldisplay(void)
{
	SDL_DisplayID *ids, d;
	int i, n;

	ids = SDL_GetDisplays(&n);
	if (ids == NULL)
		return;
	i = DesiredDisplayNum;
	if (i < 0 || i >= n)
		i = 0;
	d = n > 0 ? ids[i] : 0;
	SDL_free(ids);
	if (d == 0)
		return;
	wantdisplay = d;
	SDL_SetWindowPosition(window, SDL_WINDOWPOS_CENTERED_DISPLAY(d), SDL_WINDOWPOS_CENTERED_DISPLAY(d));
	SDL_SyncWindow(window);
}

/* setdisplay: the first call's w by h taken as the display. */
void
setdisplay(int w, int h)
{
	if (dispset)
		return;
	dispw = w;
	disph = h;
	dispset = 1;
}

/*
 * The frame of the window's display now, in ns, from its mode's rate,
 * 0 for a rate SDL leaves unknown or on its error.
 */
static uint64_t
sdldisplayframe(void)
{
	const SDL_DisplayMode *m;
	uint64_t num, den;

	m = SDL_GetCurrentDisplayMode(windisplay());
	if (m == NULL)
		return 0;
	if (m->refresh_rate_numerator > 0 && m->refresh_rate_denominator > 0) {
		num = (uint64_t)m->refresh_rate_numerator;
		den = (uint64_t)m->refresh_rate_denominator;
		return (1000000000*den + num/2) / num;
	}
	return 0;
}

/*
 * FEATURE: the display's frame the run paces its frames by: the one -R
 * or a record gave (setrefresh), else the window's display's now. The
 * port's own.
 */
uint64_t
sdlrefresh(void)
{
	if (frameset)
		return dispframe;
	return sdldisplayframe();
}

/* setrefresh: the first call's frame, in ns, 0 for unknown, taken as the display's. */
void
setrefresh(uint64_t ns)
{
	if (frameset)
		return;
	dispframe = ns;
	frameset = 1;
}

/*
 * FEATURE: the frame of the display the window shows on, which
 * DisplaySync's vsync follows: -R's, given where the system gives the
 * rate wrong, else the window's display's now. The port's own.
 */
uint64_t
sdlwindowframe(void)
{
	if (framegiven)
		return dispframe;
	return sdldisplayframe();
}

/* The renderer's vsync as vsyncwant says, 0 while the window is hidden, minimized or occluded. */
static void
applyvsync(void)
{
	int n, ok;

	n = vsyncwant;
	if (SDL_GetWindowFlags(window) & (SDL_WINDOW_HIDDEN|SDL_WINDOW_MINIMIZED|SDL_WINDOW_OCCLUDED))
		n = 0;
	if (n == vsynclast)
		return;
	vsynclast = n;
	ok = SDL_SetRenderVSync(renderer, n);
	if (!ok && n > 1)
		ok = SDL_SetRenderVSync(renderer, 1);
	if (!ok && !vsyncsaid) {
		fprintf(stderr, "lba: SDL_SetRenderVSync: %s\n", SDL_GetError());
		vsyncsaid = 1;
	}
}

/*
 * FEATURE: sdlvsync: the presents synchronized with every nth refresh
 * of the display, 0 for none, and 0 while the window is hidden,
 * minimized or occluded, where a present waiting for the display would
 * hold the game's clock back. A renderer refusing n above 1 takes 1.
 * Taken from the Classic 3.2.3, whose renderer presents with vsync.
 */
void
sdlvsync(int n)
{
	vsyncwant = n;
	applyvsync();
}

/*
 * The window's first size for the screen's width: the screen's times
 * the largest whole number the display's usable area takes, the whole
 * display where the window manager gives that area empty, but at most
 * the number that keeps it within Winh lines, as many times more as the
 * display's scale enlarges its windows, or for a screen larger than
 * that area the largest of the screen's shape it takes. The window's
 * display is given back.
 */
static SDL_DisplayID
place(void)
{
	SDL_DisplayID d;
	SDL_Rect r;
	float s;
	int k, most;

	d = windisplay();
	winw = Screen_X;
	winh = Screen_Y;
	if (!SDL_GetDisplayUsableBounds(d, &r) || r.w <= 0 || r.h <= 0)
		if (!SDL_GetDisplayBounds(d, &r))
			r.w = r.h = 0;
	if (r.w > 0 && r.h > 0) {
		s = SDL_GetDisplayContentScale(d);
		most = (int)(s > 1 ? s*Winh : Winh) / Screen_Y;
		k = r.w/Screen_X < r.h/Screen_Y ? r.w/Screen_X : r.h/Screen_Y;
		if (k > most)
			k = most;
		if (k >= 1) {
			winw = k*Screen_X;
			winh = k*Screen_Y;
		} else if (r.w*Screen_Y < r.h*Screen_X) {
			winw = r.w;
			winh = r.w*Screen_Y/Screen_X;
		} else {
			winw = r.h*Screen_X/Screen_Y;
			winh = r.h;
		}
	}
	return d;
}

/*
 * The renderer's drawing as large as the screen, letterboxed in the
 * window.
 *
 * FEATURE: with IntegerScaling the screen scaled by the largest whole
 * multiple the window takes, black around it, and the window kept as
 * large as the screen, which SDL crops in a smaller one. The port's own.
 */
static void
logical(void)
{
	if (FlagIntegerScaling) {
		SDL_SetRenderLogicalPresentation(renderer, Screen_X, Screen_Y, SDL_LOGICAL_PRESENTATION_INTEGER_SCALE);
		SDL_SetWindowMinimumSize(window, Screen_X, Screen_Y);
	} else {
		SDL_SetRenderLogicalPresentation(renderer, Screen_X, Screen_Y, SDL_LOGICAL_PRESENTATION_LETTERBOX);
	}
}

/* The texture's scale mode, as smooth says. */
static void
scale(void)
{
	if (smooth)
		SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_LINEAR);
	else if (SDL_GetVersion() < SDL_VERSIONNUM(3, 4, 0) || !SDL_SetTextureScaleMode(texture, pixelart))
		SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST);
}

/* sdlfilter: the screen scaled through the linear filter where on is set, sharp otherwise (scale). */
void
sdlfilter(int on)
{
	smooth = on;
	scale();
	stale = 1;
}

/* The screen's texture, or a new one in its place, made for the screen Wide_X wide, the widest the run takes. */
static void
maketexture(void)
{
	SDL_DestroyTexture(texture);
	texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_XRGB8888,
		SDL_TEXTUREACCESS_STREAMING, Wide_X, Screen_Y);
	if (texture == NULL)
		fatal("SDL_CreateTexture: %s", SDL_GetError());
	scale();
	stale = 1;
}

/*
 * The window's renderer made again, and its texture, which goes with it,
 * where the display's driver was lost with the one before.
 */
static void
rerender(void)
{
	SDL_DestroyRenderer(renderer);
	texture = NULL;
	renderer = SDL_CreateRenderer(window, NULL);
	if (renderer == NULL)
		fatal("SDL_CreateRenderer: %s", SDL_GetError());
	SDL_GetRenderVSync(renderer, &vsynclast);
	applyvsync();
	logical();
	maketexture();
}

/* The window at its first size, in the middle of display d. */
static void
settle(SDL_DisplayID d)
{
	SDL_SetWindowSize(window, winw, winh);
	SDL_SetWindowPosition(window, SDL_WINDOWPOS_CENTERED_DISPLAY(d), SDL_WINDOWPOS_CENTERED_DISPLAY(d));
	recentre = 0;
}

/*
 * The screen's texture and what sdlshow keeps, and the window at its
 * first size, centred on its display as SDL centred the window it made,
 * before the game shows it.
 */
void
sdlscreen(void)
{
	settle(place());
	logical();
	maketexture();
	lastvram = calloc((size_t)Wide_X*Screen_Y, 1);
	if (lastvram == NULL)
		fatal("no memory for a screen of %dx%d", (int)Wide_X, (int)Screen_Y);
}

/*
 * FEATURE: the screen shown at its new width after Widescreen display's
 * choice, and the window at its first size for that width in the
 * display's middle, at once in a window, as it leaves the whole display
 * otherwise. The port's own.
 */
void
sdlsize(void)
{
	SDL_DisplayID d;

	d = place();
	logical();
	if (SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN)
		recentre = 1;
	else
		settle(d);
	stale = 1;
}

/*
 * FEATURE: the screen on the whole display or in a window, as the
 * option menu's Fullscreen display switches it. Taken from the Classic
 * 3.2.3.
 */

/*
 * The window on the whole display, or off it, by the game's call or the
 * window manager's: the pointer hidden there alone, the size and the
 * place Widescreen display left for the window given to it, and
 * FlagFullScreen made to say so, which the option menu shows and the next
 * switch turns over. A record's run and its replay, which hold the keys
 * alone, keep the flag.
 *
 * FIXED: the Classic hides the pointer as it makes its window and shows
 * it after a switch back to a window, so that a window lacks it at the
 * start and has it after a switch. The pointer is hidden on the whole
 * display alone, from the start, as the game draws none of its own.
 */
static void
switched(int on)
{
	if (on ? !SDL_HideCursor() : !SDL_ShowCursor())
		fprintf(stderr, "lba: the pointer: %s\n", SDL_GetError());
	if (!on && recentre)
		settle(windisplay());
	if (!recorded)
		FlagFullScreen = on;
}

/*
 * FEATURE: sdlfullscreen is TLBA1C.exe 0x407420, SDLViewer::SetFullScreen,
 * in SDL3's calls, as FlagFullScreen says: the window on the whole
 * display at the desktop's mode, or back in a window at its first size,
 * then shown, as the end of CreateSdlWindow (0x405020) shows it, and the
 * screen drawn again whole at once, its picture letterboxed by the
 * logical presentation, as the Classic's ComputeTarget (0x406d40)
 * letterboxes it. At the start that picture is the first the renderer
 * draws, for which it compiles its shaders, 25 to 230 ms that then fall
 * before the first sound. A call that fails is said, and the game goes
 * on, as with the Classic's SdlError. Taken from the Classic 3.2.3.
 */
void
sdlfullscreen(int on)
{
	if (!SDL_SetWindowFullscreen(window, on))
		fprintf(stderr, "lba: SDL_SetWindowFullscreen: %s\n", SDL_GetError());
	if (!on && !SDL_SetWindowSize(window, winw, winh))
		fprintf(stderr, "lba: SDL_SetWindowSize: %s\n", SDL_GetError());
	switched(on);
	/*
	 * FEATURE: with refusealtf4, SDL's own close on Alt+F4 (Windows')
	 * is off before the window shows, so that where the hook lets
	 * Alt+F4 through, before the window's focus puts it in place, or
	 * under Wine, which gives it F4 without its Alt flag, syskeys.c's
	 * altf4 keeps F4 from the game. The port's own.
	 */
	if (refusealtf4())
		SDL_SetHint(SDL_HINT_WINDOWS_CLOSE_ON_ALT_F4, "0");
	SDL_ShowWindow(window);
	stale = 1;
	sdlshow();
}

/*
 * The sound's streams, 16-bit, each opened at its first frames and kept
 * a lead ahead of the device, which a pause of the game spends while the
 * device plays on: one of the device's pulls, a frame of the screen
 * (what the clock hands on at a retrace) and the lag the clock asks for
 * (clocklag, timer.c), 20 ms, or the longest it caught up after lately,
 * 50 at the most. A pause past what a stream holds is heard once, and
 * the leads grow to it, then give it back. The clock catches up after a
 * lag of up to its Late, a tenth of a second, handing on at once what
 * the pause held back. A longer lag it gives up, and sdllate puts the
 * leads back as silence. The device's clock drifts from ours, and a tune
 * held long without a rest would drain its stream or fill it past its
 * limit: steer nudges the stream's rate, by Drift millionths at most, to
 * hold what waits at the lead.
 */
typedef struct Sound Sound;
struct Sound
{
	SDL_AudioStream *stream;	/* opened at the sound's first frames */
	SDL_AudioSpec spec;
	float gain;
	int early;	/* the chunks that come at once as a play starts, Ahead for a recording's */
	int floor;	/* the samples within it of 0 are silence, -1 for a recording's, which play whole */
	int chunk;	/* bytes, the frames that come at a time */
	int on;	/* a play begun */
	int wait;	/* the chunks still to come before the device plays them */
	int rest;	/* frames of silence in a row, a tenth of a second at most */
};

/* The sounds: the samples as the card plays them, the music's chip and the CD. */
enum
{
	Swave,
	Smidi,
	Scd,
	/* FEATURE: the PlayStation's track in the XMIDI's place, at the CD's gain. Taken from the PlayStation. */
	Sps,
	/* FEATURE: the voices of the Classic's music (stream.c), each at its volume. The port's own. */
	Svoice,
	Nsound = Svoice + 3,
};

/*
 * The samples rest at zeros, as mixhalf leaves them, and the chip within
 * Quiet of 0 (the EMU8000 gives 0 there, Nuked OPL3 a dozen below).
 */
static Sound sounds[Nsound] = {
	[Swave] = {.gain = 1, .early = 1},
	[Smidi] = {.gain = 1, .early = 1, .floor = Quiet},
	[Scd] = {.gain = 1, .early = Ahead, .floor = -1},
	[Sps] = {.gain = 1, .early = Ahead, .floor = -1},
	[Svoice] = {.gain = 1, .early = Ahead, .floor = -1},
	[Svoice+1] = {.gain = 1, .early = Ahead, .floor = -1},
	[Svoice+2] = {.gain = 1, .early = Ahead, .floor = -1},
};
static uint64_t nosound;	/* SDL's ticks before which no device is tried, 0 as one comes */
static uint32_t silence[1024];

/*
 * A stream of spec on the default device, which every stream shares,
 * held until its play's first frames wait, or NULL. The first opens the
 * device, which holds the game for tens of milliseconds, and the clock
 * then goes on from the present (clockagain). A device that fails to
 * open, as one another program holds for itself, is tried again Again
 * later. Where SDL finds no sound driver, which it looks for at each
 * start, the run stays silent.
 */
static SDL_AudioStream*
openstream(const SDL_AudioSpec *spec)
{
	static int opened, told;
	SDL_AudioStream *s;

	if (SDL_GetTicks() < nosound)
		return NULL;
	s = NULL;
	if (SDL_WasInit(SDL_INIT_AUDIO) || SDL_InitSubSystem(SDL_INIT_AUDIO))
		s = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, spec, NULL, NULL);
	if (s == NULL) {
		if (!told)
			fprintf(stderr, "lba: no sound: %s\n", SDL_GetError());
		told = 1;
		nosound = SDL_WasInit(SDL_INIT_AUDIO) ? SDL_GetTicks() + Again : UINT64_MAX;
		return NULL;
	}
	if (!opened)
		clockagain();
	opened = 1;
	return s;
}

/* s stopped, what waits of it dropped: its next frames begin a play. */
static void
stop(Sound *s)
{
	if (s->stream != NULL) {
		SDL_PauseAudioStreamDevice(s->stream);
		SDL_ClearAudioStream(s->stream);
	}
	s->on = 0;
	s->rest = 0;
}

/* The stream of s, opened or made to take frames at rate of channels: 0, or -1 without a device. */
static int
opensound(Sound *s, int rate, int channels)
{
	SDL_AudioSpec spec;

	if (s->stream != NULL && s->spec.freq == rate && s->spec.channels == channels)
		return 0;
	spec.format = SDL_AUDIO_S16LE;
	spec.channels = channels;
	spec.freq = rate;
	if (s->stream != NULL) {
		stop(s);
		SDL_SetAudioStreamFormat(s->stream, &spec, NULL);
	} else {
		s->stream = openstream(&spec);
		if (s->stream == NULL)
			return -1;
		SDL_SetAudioStreamGain(s->stream, s->gain);
	}
	s->spec = spec;
	return 0;
}

/* The bytes of us of s. */
static int
bytesof(Sound *s, int us)
{
	return 2*s->spec.channels*(int)((int64_t)us*s->spec.freq/1000000);
}

/* The pull in us of the device s plays on, which may move to another as it plays: 2048 frames at 44100 Hz for one unknown. */
static int
pullof(Sound *s)
{
	SDL_AudioSpec dev;
	int frames;

	if (!SDL_GetAudioDeviceFormat(SDL_GetAudioStreamDevice(s->stream), &dev, &frames) || dev.freq <= 0 || frames <= 0)
		return 46440;
	return (int)((int64_t)frames*1000000/dev.freq);
}

/*
 * The lead of s in bytes, its chunk's among them where a chunk lasts
 * longer than the screen's frame, as a half of the samples: two chunks at
 * the least, the one playing and the one to come, as the card had, and
 * for a recording those that come before the clock passes them, so that
 * it plays as the game asks.
 */
static int
leadof(Sound *s)
{
	int n;

	n = bytesof(s, pullof(s) + Screen + (int)(clocklag()/1000));
	if (s->chunk > bytesof(s, Screen))
		n += s->chunk;
	if (n < 2*s->chunk)
		n = 2*s->chunk;
	if (n < s->early*s->chunk)
		n = s->early*s->chunk;
	return n;
}

/* Silence to s until n bytes wait there, or the whole frames of them. */
static void
fill(Sound *s, int n)
{
	int q, m;

	n -= n % (2*s->spec.channels);
	for (q = SDL_GetAudioStreamQueued(s->stream); q < n; q += m) {
		m = n - q < (int)sizeof silence ? n - q : (int)sizeof silence;
		SDL_PutAudioStreamData(s->stream, silence, m);
	}
}

/* The rate of s, which holds n bytes, set to bring them back to lead. */
static void
steer(Sound *s, int n, int lead)
{
	float e;

	e = (float)(n - lead) / lead;
	if (e > 1)
		e = 1;
	else if (e < -1)
		e = -1;
	SDL_SetAudioStreamFrequencyRatio(s->stream, 1 + e*Drift/1000000);
}

/* Whether s has rested for a tenth of a second, the n bytes of 16-bit samples at p the last. */
static int
resting(Sound *s, const uint8_t *p, int n)
{
	int i, v;

	if (s->floor < 0)
		return 0;
	for (i = 0; i < n; i += 2) {
		v = (int16_t)(p[i] | p[i+1]<<8);
		if (v > s->floor || v < -s->floor) {
			s->rest = 0;
			return 0;
		}
	}
	if (s->rest < s->spec.freq/10)
		s->rest += n/(2*s->spec.channels);
	return s->rest >= s->spec.freq/10;
}

/*
 * n bytes at buf, frames at rate of channels that come at a time, to s.
 * A play starts on silence that makes up the lead with the chunks that
 * come at once, and the device plays once they wait. A stream a pause
 * ran dry, which holds Dry at most where the device took the rest, takes
 * silence up to the lead less the frames to come, the clock's lag's
 * among them, which come at once. Of a sound that rests the lead is held
 * in place of the frames, so that a rest within a tune keeps its time.
 * The frames are dropped where more than Burst past the lead waits, the
 * clock having run ahead (a replay).
 */
static void
play(Sound *s, const void *buf, int n, int rate, int channels)
{
	int q, lead;

	if (opensound(s, rate, channels) < 0)
		return;
	s->chunk = n;
	lead = leadof(s);
	if (!s->on) {
		fill(s, lead - s->early*n);
		s->wait = s->early;
		s->on = 1;
	}
	if (resting(s, buf, n)) {
		fill(s, lead);
	} else {
		if (s->wait == 0 && SDL_GetAudioStreamQueued(s->stream) < bytesof(s, Dry))
			fill(s, lead - n - bytesof(s, (int)(clocklate()/1000)));
		q = SDL_GetAudioStreamQueued(s->stream);
		if (q <= lead + bytesof(s, Burst)) {
			SDL_PutAudioStreamData(s->stream, buf, n);
			steer(s, q + n, lead);
		}
	}
	if (s->wait > 0 && --s->wait == 0)
		SDL_ResumeAudioStreamDevice(s->stream);
}

/* The gain of s. */
static void
gain(Sound *s, float g)
{
	s->gain = g;
	if (s->stream != NULL)
		SDL_SetAudioStreamGain(s->stream, g);
}

/* sdlwave: the samples' next frames at rate, a half of the card's buffer. */
void
sdlwave(const uint32_t *buf, int frames, int rate)
{
	play(&sounds[Swave], buf, 4*frames, rate, 2);
}

/* sdlwavegain: the mixer chip's gain on the samples. */
void
sdlwavegain(float g)
{
	gain(&sounds[Swave], g);
}

/* sdlmidi: n frames of the music's chip at its rate, the OPL3's 49716 Hz or the EMU8000's 44100. */
void
sdlmidi(int16_t *buf, int n, int rate)
{
	/* the OPL3's rate, first to open the device, has SDL pull 2048 frames at once, which doubles every lead's pull */
	if (sounds[Smidi].stream == NULL && rate > 48000)
		SDL_SetHint(SDL_HINT_AUDIO_DEVICE_SAMPLE_FRAMES, "1024");
	play(&sounds[Smidi], buf, 4*n, rate, 2);
}

/* sdlmidigain: the mixer chip's gain on the music. */
void
sdlmidigain(float g)
{
	gain(&sounds[Smidi], g);
}

/* sdlcd: n bytes of the CD's audio, a frame, at 44100 Hz. */
void
sdlcd(const void *buf, int n)
{
	play(&sounds[Scd], buf, n, 44100, 2);
}

void
sdlcdstop(void)
{
	stop(&sounds[Scd]);
}

/* sdlcdgain: the mixer chip's gain on the CD, the PlayStation's tracks' too. */
void
sdlcdgain(float g)
{
	gain(&sounds[Scd], g);
	gain(&sounds[Sps], g);
}

/* sdlpstrack: n bytes of the PlayStation's track, a frame, at 44100 Hz. */
void
sdlpstrack(const void *buf, int n)
{
	play(&sounds[Sps], buf, n, 44100, 2);
}

void
sdlpstrackstop(void)
{
	stop(&sounds[Sps]);
}

/* sdlvoice: n bytes of voice i, a frame of its file at rate of channels. */
void
sdlvoice(int i, void *buf, int n, int rate, int channels)
{
	play(&sounds[Svoice+i], buf, n, rate, channels);
}

void
sdlvoicestop(int i)
{
	stop(&sounds[Svoice+i]);
}

void
sdlvoicegain(int i, float g)
{
	gain(&sounds[Svoice+i], g);
}

/*
 * sdllate: the lag the clock gave up, which spent what the streams held
 * ahead, made silence: each that plays filled to what it holds on the
 * average between two chunks.
 */
void
sdllate(void)
{
	Sound *s;

	for (s = sounds; s < sounds + Nsound; s++)
		if (s->on && s->wait == 0)
			fill(s, leadof(s) - s->chunk/2);
}

uint64_t
sdlnanos(void)
{
	return SDL_GetTicksNS();
}

void
sdlsleep(uint64_t ns)
{
	SDL_DelayNS(ns);
}

/* dacrgb: the DAC's 256 colours at pal as XRGB8888, their 6 bits widened to 8 as DOSBox shows them */
void
dacrgb(uint32_t *pal)
{
	uint32_t c, v;
	int i, j;

	for (i = 0; i < 256; i++) {
		c = 0xFF;
		for (j = 0; j < 3; j++) {
			v = vga.dac[i][j];
			c = c<<8 | v<<2 | v>>4;
		}
		pal[i] = c;
	}
}

/*
 * The picture's w by h pixels in the video memory, and the part of the
 * screen it fills: mode 13h the largest 4:3 rectangle in the screen's
 * middle, as a monitor showed it, and the screen's own mode all of it.
 */
static void
picture(int *w, int *h, SDL_FRect *dst)
{
	*w = Screen_X;
	*h = Screen_Y;
	*dst = (SDL_FRect){0, 0, Screen_X, Screen_Y};
	if (vga.mode == Mcga) {
		*w = 320;
		*h = 200;
		dst->w = Screen_Y*4/3;
		dst->x = (Screen_X - dst->w) / 2;
	}
}

/*
 * The picture's w by h pixels to the texture in the DAC's colours, or -1
 * where the renderer refuses. Where the texture is wider or taller than
 * the picture, the picture's last column and row go once more beside it,
 * which the linear filter reads at the picture's edge. The texture's
 * memory, which may be the display's, is written alone.
 */
static int
paint(int w, int h)
{
	uint32_t pal[256], *q;
	const uint8_t *p;
	void *pixels;
	int x, y, tw, th, pitch;

	tw = w < Wide_X ? w + 1 : w;
	th = h < Screen_Y ? h + 1 : h;
	if (!SDL_LockTexture(texture, &(SDL_Rect){0, 0, tw, th}, &pixels, &pitch))
		return -1;
	dacrgb(pal);
	for (y = 0; y < th; y++) {
		p = vga.vram + (y < h ? y : h - 1)*w;
		q = (uint32_t*)((uint8_t*)pixels + y*pitch);
		for (x = 0; x < w; x++)
			q[x] = pal[p[x]];
		if (tw > w)
			q[w] = pal[p[w-1]];
	}
	SDL_UnlockTexture(texture);
	return 0;
}

/*
 * Show the screen, unless it is as last shown and the window still has
 * it. The retrace is timer.c's, and with DisplaySync each present waits
 * for the display's refreshes too (sdlvsync). Under SDL's dummy video
 * sdlshow returns at once.
 */
void
sdlshow(void)
{
	SDL_FRect src, dst;
	int w, h;

	if (dummy)
		return;
	picture(&w, &h, &dst);
	if (!stale && w == lastw && h == lasth && memcmp(vga.dac, lastdac, sizeof lastdac) == 0
	&& memcmp(vga.vram, lastvram, (size_t)w*h) == 0)
		return;
	stale = 1;
	if (paint(w, h) < 0)
		return;
	stale = 0;
	lastw = w;
	lasth = h;
	memcpy(lastdac, vga.dac, sizeof lastdac);
	memcpy(lastvram, vga.vram, (size_t)w*h);
	src = (SDL_FRect){0, 0, w, h};
	SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
	SDL_RenderClear(renderer);
	SDL_RenderTexture(renderer, texture, &src, &dst);
	SDL_RenderPresent(renderer);
}

/*
 * FEATURE: the action key, W, a virtual key as LbaWin's and the
 * Classic's are. With LbaWinSettings's 4 set, the key that types W in
 * the keyboard's layout gives the game K_W, W's code on AZERTY, and the
 * key in that place, where it types another letter, the code of W's
 * place: the two trade codes. Taken from LbaWin 0.7.4 and the Classic
 * 3.2.3.
 */
static int
actionkey(int c, SDL_Keycode k)
{
	if (k == SDLK_W)
		return Kw;
	if (c == Kw)
		return xt[SDL_GetScancodeFromKey(SDLK_W, NULL)];
	return c;
}

/*
 * SdlKeyToVk is TLBA1C.exe 0x405ce0: the virtual key of SDL's key k,
 * Windows', or for a key keyvk leaves out, of the scan codes of
 * APOSTROPHE and GRAVE, and 0 for the others.
 */
static int
sdlkeytovk(SDL_Keycode k, SDL_Scancode sc)
{
	int i;

	for (i = 0; i < (int)nelem(keyvk); i++)
		if (keyvk[i].key == k)
			return keyvk[i].vk;
	if (sc == SDL_SCANCODE_APOSTROPHE)
		return 0xC0;
	if (sc == SDL_SCANCODE_GRAVE)
		return 0xDE;
	return 0;
}

/* The code and the virtual key a key held down gave, which its repeats and its release give too, whatever the layout has become. */
static struct
{
	int c;
	int vk;
} held[SDL_SCANCODE_COUNT];

/*
 * A key as the keyboard sends it: E0 first for an extended one, the top
 * bit set on release, and the BIOS's word for one that types no
 * character, with its virtual key for the Classic's input where it is
 * other than a US keyboard's. The characters come as text (text).
 */
static void
key(const SDL_KeyboardEvent *e)
{
	SDL_Scancode sc;
	int c, i;
	int vk;

	sc = e->scancode;
	if (e->down && !e->repeat) {
		held[sc].c = LbaWinSettings & 4 ? actionkey(xt[sc], e->key) : xt[sc];
		held[sc].vk = sdlkeytovk(e->key, sc);
	}
	c = held[sc].c;
	vk = held[sc].vk;
	/*
	 * FEATURE: with GamePad a key that has no XT code, Print Screen,
	 * Pause, the menu's key or F13 to F24, reaches the Classic's input
	 * by its virtual key alone, as the Classic's ManageEvents gives it
	 * KeyState. Taken from the Classic 3.2.3.
	 */
	if (c == 0) {
		if (FlagGamePad && vk != 0)
			vkin(vk, e->down);
		return;
	}
	if (vk == usvkey(c, c & Ext))
		vk = -1;
	if (c & Ext)
		keyin(0xE0, -1);
	keyin((c & 0x7F) | (e->down ? 0 : Up), vk);
	if (!e->down)
		return;
	lastscan = c & 0x7F;
	/* With Num Lock on the keypad types its digit (text), the BIOS's word alone. */
	if (sc >= SDL_SCANCODE_KP_1 && sc <= SDL_SCANCODE_KP_PERIOD && (e->mod & SDL_KMOD_NUM))
		return;
	for (i = 0; i < (int)nelem(biosspecial); i++)
		if (biosspecial[i].scan == lastscan) {
			wordin(biosspecial[i].word);
			break;
		}
}

/*
 * Typed text, in CP437, as the BIOS of a PC with the user's keyboard
 * would have had it, with its key's scan code.
 */
static void
text(const char *s)
{
	const uint8_t *p;
	uint32_t r;
	int c, i, n;

	for (p = (const uint8_t*)s; *p != 0; p += n) {
		if (*p < 0x80) {
			r = *p;
			n = 1;
		} else if ((*p & 0xE0) == 0xC0 && p[1] != 0) {
			r = (uint32_t)(*p & 0x1F)<<6 | (p[1] & 0x3F);
			n = 2;
		} else if ((*p & 0xF0) == 0xE0 && p[1] != 0 && p[2] != 0) {
			r = (uint32_t)(*p & 0x0F)<<12 | (uint32_t)(p[1] & 0x3F)<<6 | (p[2] & 0x3F);
			n = 3;
		} else {
			n = 1;
			continue;
		}
		c = -1;
		if (r < 0x80)
			c = (int)r;
		else
			for (i = 0; i < 128; i++)
				if (cp437[i] == r)
					c = 0x80 + i;
		if (c >= 0)
			wordin(lastscan<<8 | c);
	}
}

/*
 * FEATURE: the gamepads, with GamePad, as the Classic's SDL driver takes
 * them from SDL 2's GameController: every gamepad opened as it comes
 * (sdlgamepad), its buttons 0 to 20 and, past a dead zone of 10000, the
 * sticks' directions and the triggers, codes 21 to 30, each handed on
 * (padin) as it goes down or up. SDL 3 numbers the buttons as SDL 2 but
 * the face buttons, by their places where SDL 2 numbers a Nintendo
 * pad's by their labels (padbutton), and adds five past the touchpad,
 * which the port drops. Taken from the Classic 3.2.3.
 *
 * FIXED: the Classic holds one state for every gamepad, so that the
 * noise of a second one's stick at rest lets go the direction held on
 * the first. Each has its own here, and the game holds a code while any
 * gamepad does.
 */
typedef struct Pad Pad;
struct Pad
{
	SDL_JoystickID id;	/* 0 for a place left free */
	SDL_Gamepad *pad;
	uint32_t held;	/* the codes down on it */
};

static Pad pads[Npad];
static uint32_t padcodes;	/* the codes down in the game */

/* sdlgamepad: SDL's gamepads, whose events then come, an added one first for each there. */
void
sdlgamepad(void)
{
	if (!SDL_InitSubSystem(SDL_INIT_GAMEPAD))
		fprintf(stderr, "lba: no gamepad: %s\n", SDL_GetError());
}

/* sdlpadclear: the codes down forgotten, as input.c's ClearInputs lets the pad's inputs go. */
void
sdlpadclear(void)
{
	padcodes = 0;
}

/* The gamepad id, 0 for a place left free, or NULL. */
static Pad*
padof(SDL_JoystickID id)
{
	Pad *p;

	for (p = pads; p < pads + Npad; p++)
		if (p->id == id)
			return p;
	return NULL;
}

/* The codes some gamepad holds. */
static uint32_t
padheld(void)
{
	Pad *p;
	uint32_t held;

	held = 0;
	for (p = pads; p < pads + Npad; p++)
		held |= p->held;
	return held;
}

/* code down or up in the game */
static void
padgive(int code, int down)
{
	uint32_t bit;

	bit = (uint32_t)1 << code;
	padcodes = down ? padcodes | bit : padcodes & ~bit;
	padin(code, down);
}

/* code down or up on p, given where the game's changes, as the Classic's PadButton's state says it */
static void
padpress(Pad *p, int code, int down)
{
	uint32_t bit;

	bit = (uint32_t)1 << code;
	p->held = down ? p->held | bit : p->held & ~bit;
	if (down != ((padcodes & bit) != 0) && down == ((padheld() & bit) != 0))
		padgive(code, down);
}

/*
 * The Classic's code of SDL's button b of p: SDL 3 numbers the face
 * buttons by their places, where the Classic's SDL 2 numbers a Nintendo
 * pad's by their labels, A, B, X and Y its codes 0 to 3, which their
 * labels give back here. A face button of another label, and every other
 * button, keeps its place's number.
 */
static int
padbutton(Pad *p, int b)
{
	if (b > SDL_GAMEPAD_BUTTON_NORTH)
		return b;
	switch (SDL_GetGamepadButtonLabel(p->pad, (SDL_GamepadButton)b)) {
	case SDL_GAMEPAD_BUTTON_LABEL_A:
		return SDL_GAMEPAD_BUTTON_SOUTH;
	case SDL_GAMEPAD_BUTTON_LABEL_B:
		return SDL_GAMEPAD_BUTTON_EAST;
	case SDL_GAMEPAD_BUTTON_LABEL_X:
		return SDL_GAMEPAD_BUTTON_WEST;
	case SDL_GAMEPAD_BUTTON_LABEL_Y:
		return SDL_GAMEPAD_BUTTON_NORTH;
	default:
		return b;
	}
}

/*
 * padaxis is TLBA1C.exe 0x405250 PadAxis and 0x4052e0 PadTrigger: a
 * stick's axis past the dead zone either way presses its direction and
 * lets the other go, within it lets both go, and a trigger past it
 * presses its code.
 *
 * FIXED: the Classic presses the direction again at each motion of the
 * stick past the dead zone, which presses its key again at each, a
 * burst of presses. A direction is pressed as the stick crosses into
 * it.
 *
 * FIXED: ahead of an axis's first motion past a quarter of its way from
 * the middle, SDL gives the value it read as the gamepad came, the
 * axis's end where the system holds none before the first report, so
 * that the Classic presses up or left and lets it go at a stick's first
 * flick down or right. The axis is taken as SDL holds it as its event
 * is read, and left alone on a gamepad gone, whose axes SDL puts back to
 * those first values.
 */
static void
padaxis(Pad *p, int axis)
{
	int neg, pos, value;

	if (!SDL_GamepadConnected(p->pad))
		return;
	value = SDL_GetGamepadAxis(p->pad, (SDL_GamepadAxis)axis);
	if (axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER || axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) {
		padpress(p, Firstaxis + 8 + (axis - SDL_GAMEPAD_AXIS_LEFT_TRIGGER), value > Deadzone);
		return;
	}
	if (axis < SDL_GAMEPAD_AXIS_LEFTX || axis > SDL_GAMEPAD_AXIS_RIGHTY)
		return;
	neg = Firstaxis + 2*axis;
	pos = neg + 1;
	if (value > Deadzone) {
		padpress(p, neg, 0);
		padpress(p, pos, 1);
	} else if (value < -Deadzone) {
		padpress(p, pos, 0);
		padpress(p, neg, 1);
	} else {
		padpress(p, neg, 0);
		padpress(p, pos, 0);
	}
}

/*
 * The cross's, the sticks' and the triggers' codes held but forgotten
 * (sdlpadclear) given again in play (padplay), as a key held stays
 * down there.
 *
 * FIXED: the Classic lets the gamepad's inputs go as play starts again
 * and presses them again at their next motion alone, so that the cross
 * held, or a stick or a trigger held still, leaves Twinsen standing once
 * a menu, the inventory or the holomap closes, where a key held walks
 * on. The buttons stay let go, so that the one that closed the menu
 * acts once pressed again.
 */
static void
padagain(void)
{
	uint32_t again;
	int code;

	again = padheld() & ~padcodes & Padmoves;
	if (again == 0 || !padplay())
		return;
	for (code = 0; code < 32; code++)
		if ((again & (uint32_t)1 << code) != 0)
			padgive(code, 1);
}

/*
 * A gamepad come or gone, as TLBA1C.exe 0x405320, ManageEvents, opens
 * the one come. What is down on one gone goes up.
 *
 * FIXED: the Classic leaves the handle of a gamepad gone open. It is
 * closed.
 */
static void
padplug(SDL_JoystickID id, int added)
{
	Pad *p;
	int code;

	p = padof(added ? 0 : id);
	if (p == NULL) {
		if (added)
			fprintf(stderr, "lba: gamepad %u: more than %d are open\n", (unsigned)id, Npad);
		return;
	}
	if (!added) {
		for (code = 0; code < 32; code++)
			if ((p->held & (uint32_t)1 << code) != 0)
				padpress(p, code, 0);
		SDL_CloseGamepad(p->pad);
		p->id = 0;
		return;
	}
	p->pad = SDL_OpenGamepad(id);
	if (p->pad == NULL) {
		fprintf(stderr, "lba: gamepad %u: %s\n", (unsigned)id, SDL_GetError());
		return;
	}
	p->id = id;
}

/*
 * The window's events: the keys, typed text while the game asks for it
 * (AsciiMode), the gamepads, the window's and the display's changes, the
 * renderer's losses, a device come for the sound, the focus, which puts
 * syskeys.c's hook in place and takes it away, the window's end. Then
 * the gamepads' directions held that play forgot, given again.
 */
void
sdlpoll(void)
{
	SDL_Event e;
	Pad *p;

	SDL_SetAtomicInt(&polled, (int)SDL_GetTicks());
	if ((AsciiMode != 0) != textinput) {
		textinput = AsciiMode != 0;
		if (textinput)
			SDL_StartTextInput(window);
		else
			SDL_StopTextInput(window);
	}
	while (SDL_PollEvent(&e)) {
		switch (e.type) {
		case SDL_EVENT_QUIT:
			endrun();
			break;
		case SDL_EVENT_KEY_DOWN:
		case SDL_EVENT_KEY_UP:
			key(&e.key);
			break;
		case SDL_EVENT_TEXT_INPUT:
			text(e.text.text);
			break;
		case SDL_EVENT_GAMEPAD_ADDED:
		case SDL_EVENT_GAMEPAD_REMOVED:
			padplug(e.gdevice.which, e.type == SDL_EVENT_GAMEPAD_ADDED);
			break;
		/* The buttons past the touchpad are SDL 3's own: the Classic counts SDL 2's 21, 0 to 20. */
		case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
		case SDL_EVENT_GAMEPAD_BUTTON_UP:
			p = padof(e.gbutton.which);
			if (p != NULL && e.gbutton.button <= SDL_GAMEPAD_BUTTON_TOUCHPAD)
				padpress(p, padbutton(p, e.gbutton.button), e.gbutton.down);
			break;
		case SDL_EVENT_GAMEPAD_AXIS_MOTION:
			p = padof(e.gaxis.which);
			if (p != NULL)
				padaxis(p, e.gaxis.axis);
			break;
		case SDL_EVENT_WINDOW_FOCUS_GAINED:
			hookkeys(1);
			break;
		case SDL_EVENT_WINDOW_FOCUS_LOST:
			hookkeys(0);
			break;
		case SDL_EVENT_WINDOW_ENTER_FULLSCREEN:
		case SDL_EVENT_WINDOW_LEAVE_FULLSCREEN:
			switched(e.type == SDL_EVENT_WINDOW_ENTER_FULLSCREEN);
			break;
		case SDL_EVENT_WINDOW_EXPOSED:
			applyvsync();
			stale = 1;
			break;
		case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
		case SDL_EVENT_RENDER_TARGETS_RESET:
			stale = 1;
			break;
		case SDL_EVENT_WINDOW_SHOWN:
		case SDL_EVENT_WINDOW_HIDDEN:
		case SDL_EVENT_WINDOW_MINIMIZED:
		case SDL_EVENT_WINDOW_RESTORED:
		case SDL_EVENT_WINDOW_OCCLUDED:
			applyvsync();
			break;
		case SDL_EVENT_WINDOW_DISPLAY_CHANGED:
		case SDL_EVENT_DISPLAY_CURRENT_MODE_CHANGED:
			displayvsync();
			break;
		case SDL_EVENT_RENDER_DEVICE_RESET:
			maketexture();
			break;
		case SDL_EVENT_RENDER_DEVICE_LOST:
			rerender();
			break;
		case SDL_EVENT_AUDIO_DEVICE_ADDED:
			nosound = 0;
			break;
		}
	}
	padagain();
}

static void
usage(void)
{
	alert(0, "usage: lba [-g gamedir]... [-c cd]... [-p prefdir] [-D WxH] [-R hz] [-r record | -i record] [-s sums] [-S n[-m[/k]]] [-w wave] [-m music]");
	portexit(2);
}

/*
 * The directories: the game's (LBA.CFG and the HQR files), one or more,
 * read in the order given, the CDs, each its root's directory or its
 * image, a cue sheet or an ISO, read in the order given (CD_LBA, and
 * LBA/ with the movies and the voices), and the preferences, where
 * everything written goes, SDL's by default. Without -g the
 * install the port starts in, the current directory's or the program's,
 * gives the game's directories and its CD, -c's CDs in its CD's place
 * (install.c), and with -g the CD is by default the first game
 * directory's parent. The configuration file is read after them from
 * the program's directory (files.c). A record and its replay leave the
 * CD-ROM drives and the user's Saved Games out. The input can be
 * recorded (-r) or played from a record (-i), the screens shown summed
 * (-s), the nth, or the nth to the mth (every kth), written as lban.bmp
 * (-S), and the samples mixed (-w) and the music made (-m) written raw:
 * replay.c. The wide screen takes its shape from the display, -D's,
 * else a record's, else the desktop's, and DisplaySync its pace and its
 * presents' vsync from the display's refresh in hertz, -R's, 1 to 1000
 * or 0 for unknown, the pace else a record's, else the window's
 * display's, and vsync else the window's display's.
 */
int
main(int argc, char *argv[])
{
	char *game[Ngame], *cd[Ncd], *pref, *rec, *in, *sums, *e, cdbuf[1024], err[Nalert];
	const char *base, *saved;
	uint32_t n, m, k;
	long dw, dh;
	double hz;
	int i, ngame, ncd;

	meminit();
	ngame = 0;
	ncd = 0;
	pref = NULL;
	rec = NULL;
	in = NULL;
	sums = NULL;
	for (i = 1; i < argc; i++)
		if (strcmp(argv[i], "-r") == 0 || strcmp(argv[i], "-i") == 0)
			recorded = 1;
	for (i = 1; i < argc; i++) {
		if (argv[i][0] != '-' || argv[i][1] == '\0' || argv[i][2] != '\0' || i+1 >= argc)
			usage();
		switch (argv[i][1]) {
		case 'g':
			if (ngame == Ngame)
				fatal("-g given more than %d times", Ngame);
			game[ngame++] = argv[++i];
			break;
		case 'c':
			if (ncd == Ncd)
				fatal("-c given more than %d times", Ncd);
			cd[ncd++] = argv[++i];
			break;
		case 'p':
			pref = argv[++i];
			break;
		case 'D':
			dw = strtol(argv[++i], &e, 10);
			dh = *e == 'x' ? strtol(e+1, &e, 10) : 0;
			if (dw <= 0 || dw > 65535 || dh <= 0 || dh > 65535 || *e != '\0')
				usage();
			setdisplay((int)dw, (int)dh);
			break;
		case 'R':
			hz = strtod(argv[++i], &e);
			if (e == argv[i] || *e != '\0')
				usage();
			if (hz == 0)
				setrefresh(0);
			else if (hz >= 1 && hz <= 1000)
				setrefresh((uint64_t)(1e9/hz + 0.5));
			else
				usage();
			framegiven = 1;
			break;
		case 'r':
			rec = argv[++i];
			break;
		case 'i':
			in = argv[++i];
			break;
		case 's':
			sums = argv[++i];
			break;
		case 'S':
			n = (uint32_t)strtoul(argv[++i], &e, 10);
			m = n;
			k = 1;
			if (*e == '-')
				m = (uint32_t)strtoul(e+1, &e, 10);
			if (*e == '/')
				k = (uint32_t)strtoul(e+1, NULL, 10);
			shotat(n, m, k);
			break;
		case 'w':
			waveto(argv[++i]);
			break;
		case 'm':
			musicto(argv[++i]);
			break;
		default:
			usage();
		}
	}
	if (rec != NULL && in != NULL)
		usage();
	sdlinit();
	if (pref == NULL) {
		pref = SDL_GetPrefPath(preforg, prefapp);
		if (pref == NULL)
			fatal("SDL_GetPrefPath: %s", SDL_GetError());
	}
	base = SDL_GetBasePath();
	saved = NULL;
	if (recorded)
		setdrives(0);
	else
		saved = SDL_GetUserFolder(SDL_FOLDER_SAVEDGAMES);
	if (ngame == 0) {
		if (startin(pref, base, cd, ncd, saved) == NULL && findhost(".", "RESS.HQR", cdbuf, sizeof cdbuf) < 0)
			fatal("no game found here. Copy the program into the game's folder, as GOG, Steam or the CD installs it, or name that folder with -g.");
	} else {
		if (ncd == 0) {
			if (strlen(game[0]) + 3 >= sizeof cdbuf)
				fatal("%s: too long a path", game[0]);
			snprintf(cdbuf, sizeof cdbuf, "%s/..", game[0]);
			cd[ncd++] = cdbuf;
		}
		setdirs(pref, game, ngame, cd, ncd);
	}
	if (base != NULL && setprogdir(base) < 0)
		fatal("%s: too long a path", base);
	if (prefready(err, sizeof err) < 0)
		alert(0, "the game cannot be saved: %s", err);
	warmgame();
	if (rec != NULL)
		recordinput(rec);
	if (in != NULL)
		playinput(in);
	if (sums != NULL)
		sumto(sums);
	startwatch();
	return lbamain(argc, argv);
}
