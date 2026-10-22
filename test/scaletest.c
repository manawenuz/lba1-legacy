#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <SDL3/SDL.h>

/*
 * scaletest: the screen's scale modes as SDL's renderers draw them, the
 * linear filter, the nearest pixel and SDL 3.4's pixel art mode, which
 * sys/sdl.c's scale gives the screen's texture, held to what each must
 * give.
 *
 *	scaletest [renderer...]
 *
 * A texture of 8 by 6 pixels, each its own colour, is drawn into a
 * target 3 times its size, then 2.5 times, and read back. The nearest
 * pixel gives each pixel of the target the pixel of the texture its
 * centre falls in, at both sizes, along each axis the one on either
 * side where the centre lies on an edge, or the one its left edge falls
 * in, as SDL's software renderer takes it. The pixel art mode gives that pixel
 * at 3 times, and at 2.5 times a pixel between it and the texture's
 * pixels beside it, that pixel itself where the target's pixel lies a
 * pixel or more from the edges of the texture's. The linear filter
 * gives a pixel between the texture's four about its centre, and other
 * than the nearest pixel at some place. Each renderer named is tried,
 * or each SDL offers where none is named, on a hidden window: Linux's
 * the software renderer alone, on SDL's dummy video. Direct3D 11 is
 * tried again on its WARP device where it fails to start, as on a
 * computer without a graphics card. A renderer that fails to start is
 * said so and passed by where none is named, and is a failure where it
 * is named, as is a run where none starts. Each failure is a line, and
 * scaletest exits 1 after any.
 */

enum
{
	Tw = 8,	/* the texture's pixels across */
	Th = 6,	/* and down */
	Slack = 1,	/* the difference in each channel a renderer's rounding may give */
};

typedef struct Size Size;

/* a target's size, in pixels, Tw*n/d by Th*n/d */
struct Size
{
	int	n, d;	/* the scale, n over d */
	int	w, h;
};

static const Size sizes[] = {
	{ 3, 1, 3*Tw, 3*Th },
	{ 5, 2, 5*Tw/2, 5*Th/2 },
};

static uint32_t	pix[Th][Tw];	/* the texture's pixels, XRGB8888 */
static int	failed;
static int	started;	/* the renderers that started */

static int	same(uint32_t, uint32_t);

/* each pixel its own colour, far from its neighbours' */
static void
fill(void)
{
	int x, y;

	for (y = 0; y < Th; y++)
		for (x = 0; x < Tw; x++)
			pix[y][x] = ((uint32_t)(x*97 + y*53) % 256) << 16 | ((uint32_t)(x*29 + y*151) % 256) << 8 |
				(uint32_t)(x*181 + y*71) % 256;
}

static int
channel(uint32_t p, int c)
{
	return (int)(p >> (8*c) & 0xFF);
}

/* the texture's pixel along one axis that a target's pixel i takes, the nearest, of n in all */
static int
nearest(int i, const Size *s, int n)
{
	int k;

	k = (2*i + 1) * s->d / (2*s->n);
	return k < n ? k : n - 1;
}

/* the texture's pixel along one axis that a target's pixel i's left edge falls in */
static int
leftmost(int i, const Size *s)
{
	return i * s->d / s->n;
}

/*
 * The texture's pixels along one axis the nearest pixel may give a
 * target's pixel i, into k: the one its centre falls in, the one before
 * where the centre lies on their edge, and the one its left edge falls
 * in. Their count.
 */
static int
nearests(int i, const Size *s, int n, int k[3])
{
	int c, m;

	m = 0;
	k[m++] = nearest(i, s, n);
	c = (2*i + 1) * s->d;
	if (c % (2*s->n) == 0 && k[0] > 0)
		k[m++] = k[0] - 1;
	k[m++] = leftmost(i, s);
	return m;
}

/* Whether p is the texture's pixel the nearest pixel may give the target's pixel x, y. */
static int
isnearest(uint32_t p, int x, int y, const Size *s)
{
	int kx[3], ky[3], i, j, nx, ny;

	nx = nearests(x, s, Tw, kx);
	ny = nearests(y, s, Th, ky);
	for (j = 0; j < ny; j++)
		for (i = 0; i < nx; i++)
			if (same(p, pix[ky[j]][kx[i]]))
				return 1;
	return 0;
}

/*
 * Whether a target's pixel i lies a target's pixel or more from the
 * edges of the texture's pixel it falls in: its centre, in the
 * texture's pixels, (i+0.5)*d/n, a target's pixel d/n of them.
 */
static int
inner(int i, const Size *s)
{
	int c, k;

	c = (2*i + 1) * s->d;	/* the centre, in 1/(2n) of the texture's pixels */
	k = c / (2*s->n);
	return c - 2*s->n*k >= 2*s->d && 2*s->n*(k+1) - c >= 2*s->d;
}

/* Whether p lies between the texture's pixels about (x, y) and their neighbours, channel by channel. */
static int
between(uint32_t p, int x, int y)
{
	int c, i, j, lo, hi, v, xi, yj;

	for (c = 0; c < 3; c++) {
		lo = 255;
		hi = 0;
		for (j = -1; j <= 1; j++)
			for (i = -1; i <= 1; i++) {
				xi = x + i;
				yj = y + j;
				if (xi < 0 || xi >= Tw || yj < 0 || yj >= Th)
					continue;
				v = channel(pix[yj][xi], c);
				if (v < lo)
					lo = v;
				if (v > hi)
					hi = v;
			}
		v = channel(p, c);
		if (v < lo - Slack || v > hi + Slack)
			return 0;
	}
	return 1;
}

/* Whether p is q within the rounding. */
static int
same(uint32_t p, uint32_t q)
{
	int c, d;

	for (c = 0; c < 3; c++) {
		d = channel(p, c) - channel(q, c);
		if (d < -Slack || d > Slack)
			return 0;
	}
	return 1;
}

static void
fail(const char *rn, const char *mode, const Size *s, int x, int y, uint32_t got, const char *want)
{
	failed = 1;
	printf("scaletest: %s, %s at %d/%d: pixel %d,%d is %06lx, want %s\n", rn, mode, s->n, s->d, x, y,
		(unsigned long)(got & 0xFFFFFF), want);
}

/*
 * The texture drawn into a target of size s in mode, its pixels read
 * back into out, s->w by s->h: 1, or 0 where the renderer refuses the
 * mode or fails.
 */
static int
draw(SDL_Renderer *r, SDL_Texture *t, SDL_ScaleMode mode, const Size *s, uint32_t *out)
{
	SDL_Texture *target;
	SDL_Surface *got, *xrgb;
	SDL_FRect dst;
	int ok, y;

	if (!SDL_SetTextureScaleMode(t, mode))
		return 0;
	target = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, s->w, s->h);
	if (target == NULL)
		return 0;
	ok = 0;
	got = NULL;
	xrgb = NULL;
	dst.x = 0;
	dst.y = 0;
	dst.w = (float)s->w;
	dst.h = (float)s->h;
	if (SDL_SetRenderTarget(r, target) && SDL_SetRenderDrawColor(r, 0, 0, 0, 255) && SDL_RenderClear(r)
	&& SDL_RenderTexture(r, t, NULL, &dst) && (got = SDL_RenderReadPixels(r, NULL)) != NULL
	&& (xrgb = SDL_ConvertSurface(got, SDL_PIXELFORMAT_XRGB8888)) != NULL && xrgb->w == s->w && xrgb->h == s->h) {
		for (y = 0; y < s->h; y++)
			memcpy(out + y*s->w, (uint8_t*)xrgb->pixels + y*xrgb->pitch, (size_t)s->w * 4);
		ok = 1;
	}
	SDL_DestroySurface(xrgb);
	SDL_DestroySurface(got);
	SDL_SetRenderTarget(r, NULL);
	SDL_DestroyTexture(target);
	return ok;
}

/* The three modes on renderer r, at each size. */
static void
modes(const char *rn, SDL_Renderer *r, SDL_Texture *t)
{
	static uint32_t out[3*Tw * 3*Th];
	uint32_t p;
	const Size *s;
	size_t k;
	int x, y, xn, yn, apart;

	for (k = 0; k < sizeof sizes / sizeof sizes[0]; k++) {
		s = &sizes[k];
		if (!draw(r, t, SDL_SCALEMODE_NEAREST, s, out)) {
			fail(rn, "the nearest pixel", s, 0, 0, 0, "a drawing");
			continue;
		}
		for (y = 0; y < s->h; y++)
			for (x = 0; x < s->w; x++) {
				p = out[y*s->w + x];
				if (!isnearest(p, x, y, s)) {
					fail(rn, "the nearest pixel", s, x, y, p, "the texture's nearest");
					return;
				}
			}
		if (!draw(r, t, SDL_SCALEMODE_LINEAR, s, out)) {
			fail(rn, "the linear filter", s, 0, 0, 0, "a drawing");
			continue;
		}
		apart = 0;
		for (y = 0; y < s->h; y++)
			for (x = 0; x < s->w; x++) {
				p = out[y*s->w + x];
				xn = nearest(x, s, Tw);
				yn = nearest(y, s, Th);
				if (!between(p, xn, yn)) {
					fail(rn, "the linear filter", s, x, y, p, "a blend of its neighbours");
					return;
				}
				if (!same(p, pix[yn][xn]))
					apart = 1;
			}
		if (!apart)
			fail(rn, "the linear filter", s, 0, 0, out[0], "a blend somewhere");
#if SDL_VERSION_ATLEAST(3, 4, 0)
		if (SDL_GetVersion() < SDL_VERSIONNUM(3, 4, 0))
			continue;
		if (!draw(r, t, SDL_SCALEMODE_PIXELART, s, out)) {
			printf("scaletest: %s refuses the pixel art mode, which sys/sdl.c takes as the nearest pixel\n", rn);
			continue;
		}
		for (y = 0; y < s->h; y++)
			for (x = 0; x < s->w; x++) {
				p = out[y*s->w + x];
				xn = nearest(x, s, Tw);
				yn = nearest(y, s, Th);
				if ((s->d == 1 || (inner(x, s) && inner(y, s))) && !same(p, pix[yn][xn])) {
					fail(rn, "the pixel art mode", s, x, y, p, "the texture's nearest");
					return;
				}
				if (!between(p, xn, yn)) {
					fail(rn, "the pixel art mode", s, x, y, p, "a blend of its neighbours");
					return;
				}
			}
#endif
	}
}

/* Renderer rn made on window w, or with Direct3D 11's WARP device where Direct3D 11 fails. */
static SDL_Renderer*
renderer(SDL_Window *w, const char *rn)
{
	SDL_Renderer *r;

	r = SDL_CreateRenderer(w, rn);
#if SDL_VERSION_ATLEAST(3, 4, 0)
	if (r == NULL && strcmp(rn, "direct3d11") == 0) {
		SDL_SetHint(SDL_HINT_RENDER_DIRECT3D11_WARP, "1");
		r = SDL_CreateRenderer(w, rn);
		SDL_ResetHint(SDL_HINT_RENDER_DIRECT3D11_WARP);
		if (r != NULL)
			printf("scaletest: direct3d11 on its WARP device\n");
	}
#endif
	return r;
}

/* The modes on renderer rn, named on the command line where named is set. */
static void
test(SDL_Window *w, const char *rn, int named)
{
	SDL_Renderer *r;
	SDL_Texture *t;

	r = renderer(w, rn);
	if (r == NULL) {
		printf("scaletest: %s: %s\n", rn, SDL_GetError());
		if (named)
			failed = 1;
		return;
	}
	started++;
	t = SDL_CreateTexture(r, SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_STATIC, Tw, Th);
	if (t == NULL || !SDL_SetTextureBlendMode(t, SDL_BLENDMODE_NONE) || !SDL_UpdateTexture(t, NULL, pix, sizeof pix[0])) {
		printf("scaletest: %s: the texture: %s\n", rn, SDL_GetError());
		failed = 1;
	} else
		modes(rn, r, t);
	SDL_DestroyTexture(t);
	SDL_DestroyRenderer(r);
}

int
main(int argc, char *argv[])
{
	SDL_Window *w;
	int i;

#ifndef _WIN32
	SDL_SetHintWithPriority(SDL_HINT_VIDEO_DRIVER, "dummy", SDL_HINT_OVERRIDE);
#endif
	if (!SDL_Init(SDL_INIT_VIDEO)) {
		printf("scaletest: SDL_Init: %s\n", SDL_GetError());
		return 1;
	}
	w = SDL_CreateWindow("scaletest", 64, 64, SDL_WINDOW_HIDDEN);
	if (w == NULL) {
		printf("scaletest: SDL_CreateWindow: %s\n", SDL_GetError());
		SDL_Quit();
		return 1;
	}
	fill();
	if (argc > 1)
		for (i = 1; i < argc; i++)
			test(w, argv[i], 1);
	else
		for (i = 0; i < SDL_GetNumRenderDrivers(); i++)
			test(w, SDL_GetRenderDriver(i), 0);
	SDL_DestroyWindow(w);
	SDL_Quit();
	if (started == 0) {
		printf("scaletest: no renderer started\n");
		failed = 1;
	}
	if (!failed)
		printf("scaletest: ok\n");
	return failed;
}
