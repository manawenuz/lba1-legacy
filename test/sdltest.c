#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <SDL3/SDL.h>
#include "../sys/dat.h"
#include "../sys/fns.h"

/*
 * sdltest: sys/sdl.c held to what each of SDL's events must give.
 *
 *	sdltest -p dir
 *
 * sdl.c's main starts SDL as the port does, on SDL's offscreen video and
 * software renderer, then runs the test as the game. The test gives
 * SDL's events and holds what sdl.c makes of them:
 *
 * The keys give their XT codes as they go down and up, E0 first for an
 * extended one, the BIOS's word where they type no character, and the
 * characters typed, in CP437. A key goes up by the code it went down
 * with, whatever the keyboard's layout has become.
 *
 * The gamepads, SDL's virtual ones, which sdl.c opens as they come, give
 * the Classic's codes (padin): the buttons 0 to 20 as they go down and
 * up, a Switch Pro pad's face buttons by their labels, which trade A
 * with B and X with Y against their places, past a dead zone of 10000
 * the sticks' directions 21 to 28 and the triggers 29 and 30, each as it
 * goes down or up, an axis as SDL holds it, so that an event of the
 * value it held before gives the value after, a stick held pressing its
 * direction again as it moves once the codes are forgotten
 * (sdlpadclear), in play (padplay) the cross, the sticks and the
 * triggers held pressed again at once, the buttons left up, a code down
 * while one gamepad of several holds it, and as a gamepad goes the codes
 * down on it let go and none pressed, though SDL puts its sticks back to
 * the first values it read, their ends where the system gives those
 * before the gamepad's first report. A trigger's axis on a virtual
 * gamepad runs from -32768, let go, to 32767, which SDL gives as 0 to
 * 32767.
 *
 * The window shows the screen once, and again where the window, its
 * renderer or the display's driver has lost it, and hides the pointer
 * and sets FlagFullScreen as the window manager puts it on the whole
 * display, and back. Its first size is the screen's by a whole number,
 * twice at most by the display's scale, on displays of the test's own.
 *
 * The window closed asks for the run's end once, and the events after it
 * give their codes.
 *
 * The sound begins with the frames that follow a device's coming, in a
 * run that found none, which it says once, or 2 s after the device failed
 * to open. The silence in the place of a lag the clock gave up is whole
 * frames.
 *
 * Each failure is a line, and sdltest exits 1 after any.
 */

enum
{
	Nev = 32,
	Up = 0x80,	/* a code let go */
	Code = 0x100,	/* a byte of the keyboard's */
	Word = 0x10000,	/* a word of the BIOS's */
};

Vga	vga;
uint16_t	AsciiMode;
int32_t	Wide_X = 640;
int32_t	Screen_X = 640;
int32_t	Screen_Y = 480;
int32_t	FlagIntegerScaling;
int32_t	DesiredDisplayNum;
int32_t	FlagGamePad;
int32_t	FlagFullScreen;
int32_t	LbaWinSettings;

static int	got[Nev];	/* the codes handed on */
static int	ngot;
static int	gotvk;	/* the last key's virtual key */
static int	opened;	/* the times the sound's device has been opened */
static int	ended;	/* the times the run's end has been asked for */
static int	done;	/* the test over, its end alone the run's */
static int	inplay;	/* what padplay says: 1 in play, 0 in the menus */
static SDL_JoystickID	coming;	/* the last gamepad attached */
static int	atend;	/* its left stick reads its end up and to the left as it opens */
static SDL_AtomicInt	ticks;	/* SDL's clock in ms, which the test alone moves */
static int	busy;	/* another program holds the sound's device */
static int	tries;	/* the times that device has been asked for */
static int	partial;	/* a stream was given a part of a frame */
static int	failed;

static const int	none[] = {-1};

static void
give(int code)
{
	if (ngot < Nev)
		got[ngot++] = code;
}

void
padin(int n, int down)
{
	give(n | (down ? 0 : Up));
}

int
padplay(void)
{
	return inplay;
}

void
keyin(int c, int vk)
{
	give(Code | c);
	gotvk = vk;
}

void
wordin(int w)
{
	give(Word | w);
}

void
clockagain(void)
{
	opened++;
}

/* The first call of sdl.c's main: SDL's offscreen video and software renderer named, whatever the environment says. */
void
meminit(void)
{
#ifdef __APPLE__
	SDL_SetHintWithPriority(SDL_HINT_VIDEO_DRIVER, "cocoa", SDL_HINT_OVERRIDE);
#else
	SDL_SetHintWithPriority(SDL_HINT_VIDEO_DRIVER, "offscreen", SDL_HINT_OVERRIDE);
#endif
	SDL_SetHintWithPriority(SDL_HINT_RENDER_DRIVER, "software", SDL_HINT_OVERRIDE);
}

/* What sdl.c's main and its events call of the port, which the test leaves as it is. */
void
setdirs(char *pref, char **game, int ngame, char **cd, int ncd)
{
	(void)pref;
	(void)game;
	(void)ngame;
	(void)cd;
	(void)ncd;
}

char*
startin(char *pref, const char *base, char **cd, int ncd, const char *saved)
{
	(void)pref;
	(void)base;
	(void)cd;
	(void)ncd;
	(void)saved;
	return NULL;
}

int
findhost(const char *dir, const char *name, char *buf, int n)
{
	(void)dir;
	(void)name;
	(void)buf;
	(void)n;
	return 0;
}

void
setdrives(int on)
{
	(void)on;
}

void
setwriter(void (*fn)(int))
{
	(void)fn;
}

int
setprogdir(const char *dir)
{
	(void)dir;
	return 0;
}

void
writer(void)
{
}

void
warmgame(void)
{
}

int
prefready(char *err, int nerr)
{
	(void)err;
	(void)nerr;
	return 0;
}

int
endwrites(char *err, int nerr)
{
	(void)err;
	(void)nerr;
	return 0;
}

void
endrun(void)
{
	ended++;
}

void
holdterm(int on)
{
	(void)on;
}

void
recordinput(char *f)
{
	(void)f;
}

void
playinput(char *f)
{
	(void)f;
}

int
playing(void)
{
	return 0;
}

void
sumto(char *f)
{
	(void)f;
}

void
shotat(uint32_t n, uint32_t m, uint32_t k)
{
	(void)n;
	(void)m;
	(void)k;
}

void
waveto(char *file)
{
	(void)file;
}

void
musicto(char *file)
{
	(void)file;
}

void
vkin(int vk, int down)
{
	(void)vk;
	(void)down;
}

int
usvkey(int c, int ext)
{
	(void)c;
	(void)ext;
	return 0;
}

void
displayvsync(void)
{
}

int
refusealtf4(void)
{
	return 0;
}

void
hookkeys(int on)
{
	(void)on;
}

uint64_t
clocklate(void)
{
	return 0;
}

uint64_t
clocklag(void)
{
	return 0;
}

static void
fail(char *what, char *why)
{
	failed = 1;
	printf("sdltest: %s: %s\n", what, why);
}

static void
print(int code)
{
	if (code & Word)
		printf(" word %04x", code & 0xFFFF);
	else if (code & Code)
		printf(" key %02x", code & 0xFF);
	else
		printf(" %s%d", code & Up ? "-" : "+", code & 0x7F);
}

/* The events polled, and the codes they handed on held to want, -1 its end. */
static void
expect(char *what, const int *want)
{
	int i, n;

	ngot = 0;
	sdlpoll();
	for (n = 0; want[n] >= 0; n++)
		;
	if (ngot == n && memcmp(got, want, n * sizeof want[0]) == 0)
		return;
	failed = 1;
	printf("sdltest: %s: got", what);
	for (i = 0; i < ngot; i++)
		print(got[i]);
	printf(", want");
	for (i = 0; i < n; i++)
		print(want[i]);
	printf("\n");
}

static void
key(SDL_Scancode sc, SDL_Keycode k, SDL_Keymod mod, int down, char *what, const int *want)
{
	SDL_Event e;

	SDL_zero(e);
	e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
	e.key.scancode = sc;
	e.key.key = k;
	e.key.mod = mod;
	e.key.down = down;
	SDL_PushEvent(&e);
	expect(what, want);
}

static void
text(char *s, char *what, const int *want)
{
	SDL_Event e;

	SDL_zero(e);
	e.type = SDL_EVENT_TEXT_INPUT;
	e.text.text = s;
	SDL_PushEvent(&e);
	expect(what, want);
}

static void
keys(void)
{
	key(SDL_SCANCODE_RIGHT, SDLK_RIGHT, 0, 1, "the right arrow down", (const int[]){Code|0xE0, Code|0x4D, Word|0x4D00, -1});
	key(SDL_SCANCODE_RIGHT, SDLK_RIGHT, 0, 0, "the right arrow up", (const int[]){Code|0xE0, Code|0xCD, -1});
	key(SDL_SCANCODE_KP_6, SDLK_KP_6, 0, 1, "the keypad's 6 down", (const int[]){Code|0x4D, Word|0x4D00, -1});
	key(SDL_SCANCODE_KP_6, SDLK_KP_6, 0, 0, "the keypad's 6 up", (const int[]){Code|0xCD, -1});
	key(SDL_SCANCODE_KP_6, SDLK_KP_6, SDL_KMOD_NUM, 1, "the keypad's 6 down with Num Lock", (const int[]){Code|0x4D, -1});
	text("6", "the 6 it types", (const int[]){Word|0x4D36, -1});
	key(SDL_SCANCODE_KP_6, SDLK_KP_6, SDL_KMOD_NUM, 0, "the keypad's 6 up with Num Lock", (const int[]){Code|0xCD, -1});
	key(SDL_SCANCODE_2, SDLK_2, 0, 1, "the 2 down", (const int[]){Code|0x03, -1});
	text("\xC3\xA9\xE2\x82\xAC", "an e acute, then a euro sign, which CP437 lacks", (const int[]){Word|0x0382, -1});
	key(SDL_SCANCODE_2, SDLK_2, 0, 0, "the 2 up", (const int[]){Code|0x83, -1});
	key(SDL_SCANCODE_MUTE, SDLK_MUTE, 0, 1, "a key the PC lacks down", none);
	key(SDL_SCANCODE_MUTE, SDLK_MUTE, 0, 0, "a key the PC lacks up", none);

	LbaWinSettings = 4;
	key(SDL_SCANCODE_Z, SDLK_W, 0, 1, "AZERTY's W down", (const int[]){Code|0x2C, -1});
	if (gotvk != 'W')
		fail("AZERTY's W down", "another virtual key than W's");
	key(SDL_SCANCODE_Z, SDLK_Z, 0, 0, "that key up on QWERTY", (const int[]){Code|0xAC, -1});
	if (gotvk != 'W')
		fail("that key up on QWERTY", "another virtual key than it went down with");
	LbaWinSettings = 0;
}

/* SDL's call ahead of its reading of a gamepad's state, the first as it opens it. */
static void SDLCALL
state(void *arg)
{
	SDL_Joystick *j;

	(void)arg;
	if (!atend)
		return;
	j = SDL_GetJoystickFromID(coming);
	SDL_SetJoystickVirtualAxis(j, SDL_GAMEPAD_AXIS_LEFTX, -32768);
	SDL_SetJoystickVirtualAxis(j, SDL_GAMEPAD_AXIS_LEFTY, -32768);
	atend = 0;
}

/* A virtual gamepad of the maker and the product given, or NULL. */
static SDL_Joystick*
attach(char *name, int vendor, int product)
{
	SDL_VirtualJoystickDesc desc;
	SDL_JoystickID id;
	SDL_Joystick *j;

	SDL_INIT_INTERFACE(&desc);
	desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
	desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
	desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
	desc.axis_mask = (1u << SDL_GAMEPAD_AXIS_COUNT) - 1;
	desc.button_mask = (1u << SDL_GAMEPAD_BUTTON_COUNT) - 1;
	desc.vendor_id = (Uint16)vendor;
	desc.product_id = (Uint16)product;
	desc.name = name;
	desc.Update = state;
	id = SDL_AttachVirtualJoystick(&desc);
	coming = id;
	if (id == 0) {
		fail(name, (char*)SDL_GetError());
		return NULL;
	}
	expect(name, none);
	j = SDL_GetJoystickFromID(id);
	if (j == NULL || !SDL_IsGamepad(id)) {
		fail(name, "come, and no gamepad opened");
		return NULL;
	}
	return j;
}

static void
button(SDL_Joystick *j, int b, int down, char *what, const int *want)
{
	SDL_SetJoystickVirtualButton(j, b, down);
	expect(what, want);
}

static void
axis(SDL_Joystick *j, int a, int v, char *what, const int *want)
{
	SDL_SetJoystickVirtualAxis(j, a, (Sint16)v);
	expect(what, want);
}

/* An event of j's axis a at v put ahead of SDL's own, as SDL gives the value it read as a gamepad came. */
static void
stale(SDL_Joystick *j, int a, int v)
{
	SDL_Event e;

	SDL_zero(e);
	e.type = SDL_EVENT_GAMEPAD_AXIS_MOTION;
	e.gaxis.timestamp = SDL_GetTicksNS();
	e.gaxis.which = SDL_GetJoystickID(j);
	e.gaxis.axis = (Uint8)a;
	e.gaxis.value = (Sint16)v;
	SDL_PushEvent(&e);
}

static void
pads(void)
{
	SDL_Joystick *j, *k;

	/* the gamepads' presses taken in the background, as the offscreen window runs */
	SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
	sdlgamepad();
	j = attach("a gamepad", 0, 0);
	if (j == NULL)
		return;
	axis(j, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, -32768, "the left trigger at rest", none);
	axis(j, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, -32768, "the right trigger at rest", none);

	button(j, SDL_GAMEPAD_BUTTON_SOUTH, 1, "A down", (const int[]){0, -1});
	button(j, SDL_GAMEPAD_BUTTON_SOUTH, 0, "A up", (const int[]){Up|0, -1});
	button(j, SDL_GAMEPAD_BUTTON_START, 1, "Start down", (const int[]){6, -1});
	button(j, SDL_GAMEPAD_BUTTON_START, 0, "Start up", (const int[]){Up|6, -1});
	button(j, SDL_GAMEPAD_BUTTON_DPAD_RIGHT, 1, "the pad's right down", (const int[]){14, -1});
	button(j, SDL_GAMEPAD_BUTTON_DPAD_RIGHT, 0, "the pad's right up", (const int[]){Up|14, -1});
	button(j, SDL_GAMEPAD_BUTTON_LEFT_PADDLE1, 1, "a paddle down", (const int[]){17, -1});
	button(j, SDL_GAMEPAD_BUTTON_LEFT_PADDLE1, 0, "a paddle up", (const int[]){Up|17, -1});
	button(j, SDL_GAMEPAD_BUTTON_TOUCHPAD, 1, "the touchpad down", (const int[]){20, -1});
	button(j, SDL_GAMEPAD_BUTTON_TOUCHPAD, 0, "the touchpad up", (const int[]){Up|20, -1});
	button(j, SDL_GAMEPAD_BUTTON_MISC2, 1, "a button the Classic lacks down", none);
	button(j, SDL_GAMEPAD_BUTTON_MISC2, 0, "a button the Classic lacks up", none);

	axis(j, SDL_GAMEPAD_AXIS_LEFTX, -10000, "the left stick at the dead zone's edge", none);
	axis(j, SDL_GAMEPAD_AXIS_LEFTX, -10001, "the left stick to the left", (const int[]){21, -1});
	axis(j, SDL_GAMEPAD_AXIS_LEFTX, -30000, "the left stick further left", none);
	sdlpadclear();
	axis(j, SDL_GAMEPAD_AXIS_LEFTX, -25000, "the left stick held as the codes are forgotten", (const int[]){21, -1});
	axis(j, SDL_GAMEPAD_AXIS_LEFTX, 20000, "the left stick across to the right", (const int[]){Up|21, 22, -1});
	axis(j, SDL_GAMEPAD_AXIS_LEFTX, 0, "the left stick back", (const int[]){Up|22, -1});
	axis(j, SDL_GAMEPAD_AXIS_LEFTY, -20000, "the left stick up", (const int[]){23, -1});
	axis(j, SDL_GAMEPAD_AXIS_LEFTY, 0, "the left stick back from up", (const int[]){Up|23, -1});
	axis(j, SDL_GAMEPAD_AXIS_RIGHTX, 20000, "the right stick to the right", (const int[]){26, -1});
	axis(j, SDL_GAMEPAD_AXIS_RIGHTX, 0, "the right stick back", (const int[]){Up|26, -1});
	axis(j, SDL_GAMEPAD_AXIS_RIGHTY, 32767, "the right stick down", (const int[]){28, -1});
	axis(j, SDL_GAMEPAD_AXIS_RIGHTY, 0, "the right stick back from down", (const int[]){Up|28, -1});
	axis(j, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, 2*9000 - 32768, "the left trigger short of the dead zone", none);
	axis(j, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, 2*11000 - 32768, "the left trigger pressed", (const int[]){29, -1});
	axis(j, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, -32768, "the left trigger let go", (const int[]){Up|29, -1});
	axis(j, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, 32767, "the right trigger pressed", (const int[]){30, -1});
	stale(j, SDL_GAMEPAD_AXIS_RIGHTX, -32768);
	axis(j, SDL_GAMEPAD_AXIS_RIGHTX, 20000, "the right stick to the right behind an event of its end", (const int[]){26, -1});
	axis(j, SDL_GAMEPAD_AXIS_RIGHTX, 0, "the right stick back again", (const int[]){Up|26, -1});

	button(j, SDL_GAMEPAD_BUTTON_DPAD_LEFT, 1, "the pad's left down", (const int[]){13, -1});
	button(j, SDL_GAMEPAD_BUTTON_SOUTH, 1, "A down again", (const int[]){0, -1});
	sdlpadclear();
	expect("the codes forgotten in the menus", none);
	inplay = 1;
	expect("play with the pad's left, the right trigger and A held", (const int[]){13, 30, -1});
	expect("play once they are pressed again", none);
	button(j, SDL_GAMEPAD_BUTTON_SOUTH, 0, "A up once forgotten", none);
	button(j, SDL_GAMEPAD_BUTTON_DPAD_LEFT, 0, "the pad's left up in play", (const int[]){Up|13, -1});
	sdlpadclear();
	expect("the codes forgotten in play", (const int[]){30, -1});
	inplay = 0;

	k = attach("a second gamepad", 0, 0);
	if (k == NULL)
		return;
	axis(j, SDL_GAMEPAD_AXIS_LEFTX, -20000, "the first gamepad's stick to the left", (const int[]){21, -1});
	axis(k, SDL_GAMEPAD_AXIS_LEFTX, 900, "the second one's off its middle", none);
	axis(k, SDL_GAMEPAD_AXIS_LEFTX, -20000, "the second one's to the left too", none);
	axis(j, SDL_GAMEPAD_AXIS_LEFTX, 0, "the first one's back", none);
	axis(k, SDL_GAMEPAD_AXIS_LEFTX, 0, "the second one's back", (const int[]){Up|21, -1});
	button(k, SDL_GAMEPAD_BUTTON_SOUTH, 1, "the second one's A down", (const int[]){0, -1});
	SDL_DetachVirtualJoystick(SDL_GetJoystickID(k));
	expect("the second gamepad gone", (const int[]){Up|0, -1});

	button(j, SDL_GAMEPAD_BUTTON_WEST, 1, "X down", (const int[]){2, -1});
	axis(j, SDL_GAMEPAD_AXIS_LEFTX, -20000, "the left stick to the left again", (const int[]){21, -1});
	SDL_DetachVirtualJoystick(SDL_GetJoystickID(j));
	expect("the gamepad gone", (const int[]){Up|2, Up|21, Up|30, -1});

	atend = 1;
	j = attach("a gamepad whose left stick reads its end up and to the left", 0, 0);
	if (j == NULL)
		return;
	axis(j, SDL_GAMEPAD_AXIS_LEFTX, 0, "the middle its first report gives across", none);
	SDL_DetachVirtualJoystick(SDL_GetJoystickID(j));
	expect("that gamepad gone, its stick yet to report up and down", none);

	j = attach("a Switch Pro pad", 0x057E, 0x2009);
	if (j == NULL)
		return;
	axis(j, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, -32768, "the Switch Pro pad's left trigger at rest", none);
	axis(j, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, -32768, "the Switch Pro pad's right trigger at rest", none);
	button(j, SDL_GAMEPAD_BUTTON_SOUTH, 1, "the Switch Pro pad's B down", (const int[]){1, -1});
	button(j, SDL_GAMEPAD_BUTTON_SOUTH, 0, "the Switch Pro pad's B up", (const int[]){Up|1, -1});
	button(j, SDL_GAMEPAD_BUTTON_EAST, 1, "the Switch Pro pad's A down", (const int[]){0, -1});
	button(j, SDL_GAMEPAD_BUTTON_EAST, 0, "the Switch Pro pad's A up", (const int[]){Up|0, -1});
	button(j, SDL_GAMEPAD_BUTTON_WEST, 1, "the Switch Pro pad's Y down", (const int[]){3, -1});
	button(j, SDL_GAMEPAD_BUTTON_WEST, 0, "the Switch Pro pad's Y up", (const int[]){Up|3, -1});
	button(j, SDL_GAMEPAD_BUTTON_NORTH, 1, "the Switch Pro pad's X down", (const int[]){2, -1});
	button(j, SDL_GAMEPAD_BUTTON_NORTH, 0, "the Switch Pro pad's X up", (const int[]){Up|2, -1});
	SDL_DetachVirtualJoystick(SDL_GetJoystickID(j));
	expect("the Switch Pro pad gone", none);
}

/* sdl.c's window, the one SDL has. */
static SDL_Window*
thewindow(void)
{
	SDL_Window **all, *w;

	all = SDL_GetWindows(NULL);
	w = all != NULL ? all[0] : NULL;
	SDL_free(all);
	return w;
}

/* An event of the window's or its renderer's, polled. */
static void
event(Uint32 type)
{
	SDL_Event e;

	SDL_zero(e);
	e.type = type;
	e.window.windowID = SDL_GetWindowID(thewindow());
	SDL_PushEvent(&e);
	sdlpoll();
}

/* w by h pixels in the video memory, a quarter of each colour: red, green, blue and white. */
static void
draw(int w, int h)
{
	int x, y;

	for (y = 0; y < h; y++)
		for (x = 0; x < w; x++)
			vga.vram[y*w + x] = (uint8_t)(1 + (y >= h/2)*2 + (x >= w/2));
}

/* The window black, as one that lost its picture. */
static void
black(void)
{
	SDL_Renderer *r;

	r = SDL_GetRenderer(thewindow());
	SDL_SetRenderDrawColor(r, 0, 0, 0, 255);
	SDL_RenderClear(r);
	SDL_RenderPresent(r);
}

/* sdlshow called, and whether the window shows draw's four colours after it held to want. */
static void
shows(char *what, int want)
{
	static const Uint8 rgb[4][3] = {{255, 0, 0}, {0, 255, 0}, {0, 0, 255}, {255, 255, 255}};
	SDL_Surface *s;
	Uint8 r, g, b;
	int i, n;

	sdlshow();
	s = SDL_RenderReadPixels(SDL_GetRenderer(thewindow()), NULL);
	if (s == NULL) {
		fail(what, (char*)SDL_GetError());
		return;
	}
	n = 0;
	for (i = 0; i < 4; i++)
		if (SDL_ReadSurfacePixel(s, s->w*(1 + i%2*2)/4, s->h*(1 + i/2*2)/4, &r, &g, &b, NULL)
		&& r == rgb[i][0] && g == rgb[i][1] && b == rgb[i][2])
			n++;
	SDL_DestroySurface(s);
	if (n != (want ? 4 : 0))
		fail(what, want ? "the screen is not shown" : "the screen is shown again");
}

/* The window lost its picture, type says so, and it is shown again. */
static void
lost(Uint32 type, char *what)
{
	black();
	event(type);
	shows(what, 1);
}

static void
picture(void)
{
	static const uint8_t dac[5][3] = {{0, 0, 0}, {63, 0, 0}, {0, 63, 0}, {0, 0, 63}, {63, 63, 63}};

	vga.vram = malloc((size_t)Wide_X*Screen_Y);
	if (vga.vram == NULL) {
		fail("the screen", "no memory");
		return;
	}
	memcpy(vga.dac, dac, sizeof dac);
	draw(Screen_X, Screen_Y);
	sdlscreen();
	sdlfullscreen(0);
	shows("the window come", 1);
	black();
	shows("the same screen", 0);
	lost(SDL_EVENT_WINDOW_EXPOSED, "the window uncovered");
	lost(SDL_EVENT_RENDER_TARGETS_RESET, "the renderer's targets lost");
	lost(SDL_EVENT_RENDER_DEVICE_RESET, "the renderer's textures lost");
	lost(SDL_EVENT_RENDER_DEVICE_LOST, "the renderer lost");
	vga.mode = Mcga;
	draw(320, 200);
	black();
	shows("a movie's frame", 1);
	vga.mode = Svga;
}

/* The displays' usable areas and scales, in place of SDL's, and the height of the window's first size there. */
static const struct {
	int	w, h;
	float	scale;
	int	want;
} displays[] = {
	{2560, 1440, 1, 960},
	{1280, 720, 1, 480},
	{600, 440, 1, 440},	/* less than the screen */
	{3840, 2160, 1, 960},
	{3840, 2160, 1.5, 1440},
	{3840, 2160, 2, 1920},
	{2560, 1440, 2, 1440},	/* what the display takes */
};
static size_t display;

bool SDLCALL
SDL_GetDisplayUsableBounds(SDL_DisplayID id, SDL_Rect *r)
{
	(void)id;
	*r = (SDL_Rect){0, 0, displays[display].w, displays[display].h};
	return true;
}

float SDLCALL
SDL_GetDisplayContentScale(SDL_DisplayID id)
{
	(void)id;
	return displays[display].scale;
}

static void
sizes(void)
{
	char what[64];
	int w, h;

#ifdef __APPLE__
	/* Darwin's two-level namespace does not route SDL's dylib calls through these stubs. */
	puts("sdltest: display-size stubs skipped (Darwin symbol binding)");
	return;
#endif
	for (display = 0; display < nelem(displays); display++) {
		sdlsize();
		SDL_GetWindowSize(thewindow(), &w, &h);
		snprintf(what, sizeof what, "a display of %dx%d at %.1f", displays[display].w, displays[display].h, displays[display].scale);
		if (h != displays[display].want)
			fail(what, "the window's first size is another");
	}
	display = 0;
}

/* The window put on the whole display, or off it, by the window manager. */
static void
switched(int on, char *what)
{
	event(on ? SDL_EVENT_WINDOW_ENTER_FULLSCREEN : SDL_EVENT_WINDOW_LEAVE_FULLSCREEN);
	if (FlagFullScreen != on)
		fail(what, "FlagFullScreen says the opposite");
	if (SDL_CursorVisible() == on)
		fail(what, on ? "the pointer is shown" : "the pointer is hidden");
}

static void
closed(void)
{
	SDL_Event e;

	SDL_zero(e);
	e.type = SDL_EVENT_QUIT;
	SDL_PushEvent(&e);
	key(SDL_SCANCODE_2, SDLK_2, 0, 1, "a key as the window closes", (const int[]){Code|0x03, -1});
	if (ended != 1)
		fail("the window closed", "the run's end is not asked for once");
}

Uint64 SDLCALL
SDL_GetTicks(void)
{
	return (Uint64)SDL_GetAtomicInt(&ticks);
}

/* The sound's device, which the test stands for: its streams, all of 16 bits in stereo, hold nothing. */
SDL_AudioStream* SDLCALL
SDL_OpenAudioDeviceStream(SDL_AudioDeviceID id, const SDL_AudioSpec *spec, SDL_AudioStreamCallback fn, void *arg)
{
	(void)id;
	(void)fn;
	(void)arg;
	tries++;
	if (busy) {
		SDL_SetError("the device is in use");
		return NULL;
	}
	return SDL_CreateAudioStream(spec, spec);
}

int SDLCALL
SDL_GetAudioStreamQueued(SDL_AudioStream *s)
{
	(void)s;
	return 0;
}

bool SDLCALL
SDL_PutAudioStreamData(SDL_AudioStream *s, const void *buf, int n)
{
	(void)s;
	(void)buf;
	if (n % 4 != 0)
		partial = 1;
	return n % 4 == 0;
}

static void
sound(void)
{
	static const uint32_t frames[255];

	SDL_SetHintWithPriority(SDL_HINT_AUDIO_DRIVER, "none", SDL_HINT_OVERRIDE);
	sdlwave(frames, 255, 22050);
	SDL_SetHintWithPriority(SDL_HINT_AUDIO_DRIVER, "dummy", SDL_HINT_OVERRIDE);
	SDL_AddAtomicInt(&ticks, 2000);
	sdlwave(frames, 255, 22050);
	if (tries != 0)
		fail("a run without a sound driver", "one is looked for again");

	busy = 1;
	event(SDL_EVENT_AUDIO_DEVICE_ADDED);
	sdlwave(frames, 255, 22050);
	sdlwave(frames, 255, 22050);
	if (tries != 1)
		fail("a sound device in use", "it is tried other than once");
	busy = 0;
	event(SDL_EVENT_AUDIO_DEVICE_ADDED);
	sdlwave(frames, 255, 22050);
	if (opened != 1)
		fail("a sound device come", "the sound stays off");

	busy = 1;
	sdlcd(frames, sizeof frames);
	busy = 0;
	sdlcd(frames, sizeof frames);
	if (tries != 3)
		fail("a sound device in use again", "it is tried other than once");
	SDL_AddAtomicInt(&ticks, 2000);
	sdlcd(frames, sizeof frames);
	if (tries != 4)
		fail("that device 2 s later", "it is left alone");

	partial = 0;
	sdllate();
	if (partial)
		fail("the silence in the place of a lag", "it ends within a frame");
}

/* The run ended before the test: a line, and status 1. */
static void
early(void)
{
	if (done)
		return;
	printf("sdltest: an event ended the run\n");
	fflush(stdout);
	_Exit(1);
}

int
lbamain(int argc, char **argv)
{
	(void)argc;
	(void)argv;
	atexit(early);
	keys();
	pads();
	picture();
	sizes();
	switched(1, "the whole display");
	switched(0, "a window again");
	closed();
	sound();
	done = 1;
	if (!failed)
		printf("sdltest: ok\n");
	return failed;
}
