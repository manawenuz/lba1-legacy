#include <inttypes.h>
#include <setjmp.h>
#include <signal.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#ifndef _WIN32
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#endif
#include "../sys/dat.h"
#include "../sys/fns.h"

/*
 * clocktest: sys/timer.c's clock driven as the game drives it, the
 * screen and the rest of the port stubs of the test's own, counting the
 * retraces each loop of the game's calls waits for.
 *
 *	clocktest
 *
 * A turn is a string of calls: f framesync, the top of the main loop's
 * frame, p pump, a read of the keys or the clock inside a frame, i
 * idle, a loop's wait, v vsync, a palette's wait for the retrace. Each
 * case runs one turn to settle, then Turns turns, in each of the
 * screen's modes, 640x480 and mode 13h, and counts the retraces they
 * passed. Then the timer's ticks from frame to frame: TimerRef and
 * TimerSystem step together, 0 or 1 a frame. Then, on POSIX systems, an
 * interrupt, a termination and the terminal's closing, each of which
 * ends the run at its next pump, the last but under nohup, and one that
 * comes as the run's end puts its last files on the disk, which leaves
 * no alarm to cut them short. Last, the window closed inside a pump,
 * which runs whole, the next one ending the run before its count moves.
 * The clock runs as outside a replay, its sleeps stubs that return at
 * once. Each failure is a line, and clocktest exits 1 after any.
 */

enum
{
	Turns = 100,	/* the turns a case counts */
	Steps = 30,	/* the frames whose steps a case checks */
};

static const struct {
	char	*turn;	/* the calls of a turn */
	uint32_t	want;	/* the retraces of Turns turns */
} cases[] = {
	{ "f", Turns },	/* a loop of waits, or a frame of the main loop */
	{ "fp", Turns },	/* a frame reading the keys inside it */
	{ "fpp", Turns },	/* reading them twice */
	{ "ifpi", Turns },	/* a frame between two waits */
	{ "fv", Turns },	/* a palette's fade */
};

extern volatile uint32_t	TimerSystem;	/* sys/timer.c's, the system's time in its ticks */

Vga	vga;	/* sys/video.c's */
static uint64_t	real;	/* ns, sdlnanos's, still but in lags */
static int	timed;	/* sdlsleep moves it */
static int	nlate;	/* sdllate's calls */
static int	closing;	/* the window closed at each poll, the run's end taken */
static jmp_buf	ended;	/* where the run's end goes back to */
static uint64_t	replayed;	/* the last pump replay had */
static int	failed;	/* a check failed */

uint64_t
sdlnanos(void)
{
	return real;
}

void
sdlsleep(uint64_t ns)
{
	if (timed)
		real += ns;
}

void
sdllate(void)
{
	nlate++;
}

void
sdlshow(void)
{
}

void
summed(uint32_t n, uint64_t t)
{
	USED(n);
	USED(t);
}

void
sdlpoll(void)
{
	if (closing)
		endrun();
}

int
playing(void)
{
	return 0;
}

void
portexit(int status)
{
	if (closing)
		longjmp(ended, 1);
	exit(status);
}

void
replay(uint64_t n)
{
	replayed = n;
}

void
wavetick(uint64_t t)
{
	USED(t);
}

void
cdtick(uint64_t t)
{
	USED(t);
}

void
miditick(uint64_t t)
{
	USED(t);
}

/* One turn's calls. */
static void
turn(const char *s)
{
	for (; *s != '\0'; s++) {
		switch (*s) {
		case 'f':
			framesync();
			break;
		case 'p':
			pump();
			break;
		case 'i':
			idle();
			break;
		case 'v':
			vsync();
			break;
		default:
			fprintf(stderr, "clocktest: bad call %c\n", *s);
			exit(2);
		}
	}
}

/*
 * The screen's mode: TimerRef and TimerSystem step together, 0 or 1 from
 * frame to frame, the frames lasting less than a tick, a line where they
 * do otherwise.
 */
static void
ticks(int mode)
{
	uint32_t r, t;
	int k;

	vga.mode = mode;
	turn("f");
	turn("f");
	for (k = 0; k < Steps; k++) {
		r = TimerRef;
		t = TimerSystem;
		turn("f");
		if (TimerRef - r > 1 || TimerSystem - t != TimerRef - r) {
			fprintf(stderr, "clocktest: in mode %d a frame steps TimerRef %u and TimerSystem %u ticks, want 0 or 1 and the same\n",
				mode, (unsigned)(TimerRef - r), (unsigned)(TimerSystem - t));
			failed = 1;
			return;
		}
	}
}

/* ms of the port's clock, a millisecond at a time. */
static void
spend(int ms)
{
	for (; ms > 0; ms--)
		idle();
}

/* The real clock ms on while the game stands still: the lag clocklag gives then, held to want, and a step of the port's. */
static void
pausefor(const char *what, int ms, uint64_t want)
{
	uint64_t got;

	real += (uint64_t)ms*1000000;
	got = clocklag()/1000000;
	idle();
	if (got == want)
		return;
	failed = 1;
	fprintf(stderr, "clocktest: %s: the streams to play through %u ms, want %u\n", what, (unsigned)got, (unsigned)want);
}

/*
 * The lag the sound's streams are to play through: 20 ms at the least,
 * the longest the clock met, 50 ms at the most, a millisecond less each
 * second, a longer than Late given up and left out, and all of it
 * forgotten as the clock starts again.
 */
static void
lags(void)
{
	timed = 1;
	clockagain();
	pausefor("a start", 0, 20);
	pausefor("a pause of 15 ms", 15, 20);
	spend(100);
	real += 46000000;
	if (clocklate() != 46000000) {
		failed = 1;
		fprintf(stderr, "clocktest: a pause of 46 ms leaves the clock %u us late\n", (unsigned)(clocklate()/1000));
	}
	pausefor("a pause of 46 ms", 0, 46);
	spend(10000);
	pausefor("10 s after", 0, 35);
	if (clocklate() > 1000000) {
		failed = 1;
		fprintf(stderr, "clocktest: the clock %u us late 10 s after\n", (unsigned)(clocklate()/1000));
	}
	pausefor("a pause of 30 ms", 30, 35);
	spend(1000);
	nlate = 0;
	pausefor("a pause of 150 ms", 150, 34);
	if (nlate != 1) {
		failed = 1;
		fprintf(stderr, "clocktest: a pause of 150 ms: given up %d times, want 1\n", nlate);
	}
	spend(60000);
	pausefor("a minute after", 0, 20);
	real += 40000000;
	spend(100);
	pausefor("a pause of 40 ms caught up after unasked", 0, 38);
	pausefor("a pause of 81 ms", 81, 50);
	spend(100);
	real += 70000000;
	clockagain();
	pausefor("the clock started again", 0, 20);
	timed = 0;
}

/* The window closed inside a pump: a line where that pump is cut short, or where the next one runs. */
static void
closed(void)
{
	static uint64_t n;

	n = pumps();
	closing = 1;
	if (setjmp(ended) == 0) {
		pump();
		pump();
	}
	closing = 0;
	if (pumps() != n + 1 || replayed != n + 1) {
		fprintf(stderr, "clocktest: the window closed in pump %" PRIu64 ", the run ends at the count %" PRIu64 " and has replayed to %" PRIu64 "\n",
			n + 1, pumps(), replayed);
		failed = 1;
	}
}

#ifndef _WIN32
static unsigned	due;	/* s, the alarm asked last */
static int	raising;	/* a termination comes as the alarm is put off */

/* alarm is the C library's, for sys/timer.c. */
unsigned
alarm(unsigned secs)
{
	due = secs;
	if (secs == 0 && raising) {
		raising = 0;
		raise(SIGTERM);
	}
	return 0;
}

/* A run that takes sig and pumps, with ign the terminal's closing ignored before it: status 1 where it goes on. */
static void
taking(int sig, int ign)
{
	if (ign)
		signal(SIGHUP, SIG_IGN);
	clockinit();
	raise(sig);
	pump();
	_exit(1);
}

/* A run's end that a termination comes in as it puts the alarm off: status 1 where one is left. */
static void
ending(int sig, int ign)
{
	USED(sig);
	USED(ign);
	clockinit();
	raising = 1;
	holdterm(1);
	_exit(due != 0);
}

/* fn's status in a process of its own, 128 and the signal that ended it more: want. */
static void
apart(void (*fn)(int, int), int sig, int ign, int want, const char *what)
{
	pid_t pid;
	int status;

	pid = fork();
	if (pid == 0)
		fn(sig, ign);
	if (pid < 0 || waitpid(pid, &status, 0) != pid) {
		perror("clocktest: fork");
		exit(2);
	}
	status = WIFSIGNALED(status) ? 128+WTERMSIG(status) : WEXITSTATUS(status);
	if (status != want) {
		fprintf(stderr, "clocktest: %s: status %d, want %d\n", what, status, want);
		failed = 1;
	}
}

static void
requests(void)
{
	apart(taking, SIGINT, 0, 0, "an interrupt");
	apart(taking, SIGTERM, 0, 0, "a termination");
	apart(taking, SIGHUP, 0, 0, "the terminal's closing");
	apart(taking, SIGHUP, 1, 1, "the terminal's closing under nohup");
	apart(ending, SIGTERM, 0, 0, "a termination in the run's end");
}
#endif

int
main(void)
{
	size_t i;
	uint32_t before, got;
	int k, m;

	clockinit();
	for (m = Svga; m <= Mcga; m++) {
		vga.mode = m;
		for (i = 0; i < nelem(cases); i++) {
			turn(cases[i].turn);
			before = shown();
			for (k = 0; k < Turns; k++)
				turn(cases[i].turn);
			got = shown() - before;
			if (got != cases[i].want) {
				fprintf(stderr, "clocktest: in mode %d, %d turns of %s wait %u retraces, want %u\n",
					m, Turns, cases[i].turn, (unsigned)got, (unsigned)cases[i].want);
				failed = 1;
			}
		}
	}
	ticks(Svga);
	ticks(Mcga);
	lags();
#ifndef _WIN32
	requests();
#endif
	closed();
	return failed;
}
