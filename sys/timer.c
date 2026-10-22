#include <signal.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#ifndef _WIN32
#include <unistd.h>
#endif
#include "dat.h"
#include "fns.h"

/*
 * The clocks of lib386/lib_sys/timer_a.asm, whose handler moved them 50
 * times a second: TimerRef (the game's), TimerSystem (the system's) and
 * the frame rate. SaveTimer and RestoreTimer (p_anim.asm) stop TimerRef
 * around menus by putting it back. The display's retrace is a clock too:
 * the screen is shown at most once a frame of its mode, and Vsync waits
 * for the next.
 *
 * Here they all follow a clock of our own, which moves where the game
 * waits (idle, vsync, framesync) and a little at each pump, for the
 * work between two: a run depends on its input alone, and a replay
 * repeats it (replay.c). Unless replaying, the clock is held to the real
 * one, never ahead of it. Behind it by more than Late, as after a load,
 * it gives the lag up, which the sound's streams take as silence
 * (sdllate). A shorter lag it catches up after, and the streams hold
 * enough ahead of the device to play through the longest it met lately
 * (clocklag). The retrace comes at VGA's frame of the screen's mode.
 */

enum
{
	Tick = 20000000,	/* ns, the timer's 50 Hz */
	Work = 10000,		/* ns, a pump */
	Idle = 1000000,		/* ns, an idle */
	Late = 100000000,	/* ns behind the real clock, given up */
	Ride = 20000000,	/* ns, the shortest lag clocklag gives */
	Most = 50000000,	/* ns, and the longest */
	Forget = 1000,		/* a lag is forgotten by this part of the time since */
	Frame = 16683217,	/* ns, VGA's frame at 640x480: 800 dots by 525 lines at 25.175 MHz, 59.94 Hz */
	Frame13 = 14268123,	/* ns, in mode 13h: 449 lines, 70.09 Hz */
	Grace = 10,		/* s, for a loop that never pumps to end in, longer than a disk's usual waits */
};

volatile uint32_t	TimerRef;
volatile uint32_t	TimerSystem;
uint16_t	NbFramePerSecond;
uint16_t	WaitNbTicks = 1;
uint16_t	CmptFrame;
uint16_t	Cmpt_18;

static uint64_t now;	/* ns, the port's clock */
static uint64_t lag;	/* ns, clocklag's at lagat */
static uint64_t lagat;	/* ns */
static int64_t skew;	/* the real clock when ours was 0 */
static int fast;	/* a replay, which waits for nothing */
static uint64_t ticks;	/* the timer's so far */
static uint64_t retrace;	/* ns, the last retrace the screen was shown at */
static uint32_t nshown;	/* the retraces the screen was shown at */
static uint64_t npump;
static volatile sig_atomic_t quitting;

#ifdef _WIN32
static void
deadline(unsigned secs)
{
	USED(secs);
}
#else
static int nohup;	/* the terminal's closing ignored since before the run, as nohup has it */

/* SIGALRM in secs seconds, none for 0 */
static void
deadline(unsigned secs)
{
	alarm(secs);
}
#endif

/* A request to end, taken at the next pump. Off Windows, a loop that never pumps dies Grace seconds later. */
static void
onterm(int sig)
{
	signal(sig, onterm);
	quitting = 1;
	deadline(Grace);
}

/* The requests to end given to fn: an interrupt, a termination and, off Windows, the terminal's closing. */
static void
setterm(void (*fn)(int))
{
	signal(SIGINT, fn);
	signal(SIGTERM, fn);
#ifndef _WIN32
	if (!nohup)
		signal(SIGHUP, fn);
#endif
}

/* endrun: the run's end asked for, which the next pump gives at its top, the pump it came in run whole, as its replay runs it. */
void
endrun(void)
{
	quitting = 1;
}

/*
 * holdterm: a request to end passed over while on, as the program's end
 * puts its last files on the disk, however long that takes. After it
 * one ends the program at once.
 */
void
holdterm(int on)
{
	setterm(on ? SIG_IGN : SIG_DFL);
	deadline(0);
}

void
clockinit(void)
{
	now = 0;
	skew = (int64_t)sdlnanos();
	fast = playing();
#ifndef _WIN32
	nohup = signal(SIGHUP, SIG_IGN) == SIG_IGN;
#endif
	setterm(onterm);
}

/* One tick, as timer_a.asm's NewIntPM08. */
static void
tick(void)
{
	TimerSystem++;
	TimerRef++;
	if (--WaitNbTicks == 0) {
		WaitNbTicks = 50;
		NbFramePerSecond = CmptFrame;
		CmptFrame = 0;
	}
	Cmpt_18 += 23864;
}

/* The ticks due by now. */
static void
interrupts(void)
{
	while (ticks < now/Tick) {
		tick();
		ticks++;
	}
}

/* Our clock to t, and unless replaying the real one waited for. */
static void
advance(uint64_t t)
{
	int64_t ahead;

	now = t;
	if (fast)
		return;
	ahead = skew + (int64_t)now - (int64_t)sdlnanos();
	if (ahead > 0) {
		sdlsleep((uint64_t)ahead);
	} else if (ahead < -Late) {
		skew -= ahead;
		sdllate();
	} else {
		clocklag();
	}
}

/* clockagain: the clock held to the real one from now on, what it lagged by till now given up and forgotten. */
void
clockagain(void)
{
	skew = (int64_t)sdlnanos() - (int64_t)now;
	lag = 0;
}

/*
 * clocklate: the ns the clock lies behind the real one now, whose frames
 * come at once as it catches up: 0 in a replay, and past Late, a lag it
 * gives up.
 */
uint64_t
clocklate(void)
{
	int64_t behind;

	behind = fast ? 0 : (int64_t)sdlnanos() - skew - (int64_t)now;
	return behind > 0 && behind <= Late ? (uint64_t)behind : 0;
}

/*
 * clocklag: the lag in ns the sound's streams are to play through: the
 * longest the clock met and catches up after, noted as it is asked for,
 * less a millisecond for each second since, Ride at the least and Most
 * at the most. A longer lag is a load's, where the sound changes anyway,
 * and streams kept ahead for it would trail the picture for a minute
 * after.
 */
uint64_t
clocklag(void)
{
	uint64_t gone, late;

	gone = (now - lagat) / Forget;
	lag = lag > Ride + gone ? lag - gone : Ride;
	lagat = now;
	late = clocklate();
	if (late > lag)
		lag = late < Most ? late : Most;
	return lag;
}

/* A frame of the screen's mode, in ns: VGA's. */
static uint64_t
frame(void)
{
	return vga.mode == Mcga ? Frame13 : Frame;
}

/*
 * pump: the clocks, the system's events or the record's, the sound the
 * clock passed, and the screen if a retrace came since it was last
 * shown.
 */
void
pump(void)
{
	uint64_t t;

	if (quitting) {
		deadline(0);
		portexit(0);
	}
	npump++;
	now += Work;
	interrupts();
	sdlpoll();
	replay(npump);
	wavetick(now);
	cdtick(now);
	miditick(now);
	t = now - now%frame();
	if (t > retrace) {
		retrace = t;
		nshown++;
		sdlshow();
		summed(nshown, t);
	}
}

/* What a loop that waits calls: pump, and give the time back. */
void
idle(void)
{
	pump();
	advance(now + Idle);
}

/* How many pumps so far: the record's measure of when. */
uint64_t
pumps(void)
{
	return npump;
}

/* How many times the screen was shown. */
uint32_t
shown(void)
{
	return nshown;
}

/* The next retrace waited for, the screen shown then. */
void
vsync(void)
{
	advance(now - now%frame() + frame());
	pump();
}

/*
 * The top of a frame of the main loop, which drew as fast as the machine
 * let it: pump, and wait for the retrace if the screen was not shown
 * since the last call, whose drawing would be lost.
 */
void
framesync(void)
{
	static uint32_t last;

	pump();
	if (nshown == last)
		vsync();
	last = nshown;
}
