#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "dat.h"
#include "fns.h"
#include "drlibs/dr_mp3.h"
#define STB_VORBIS_HEADER_ONLY
#include "stb/stb_vorbis.c"

/*
 * An MP3 or Ogg Vorbis file decoded into 16-bit samples, interleaved: a
 * file that starts "OggS" by stb_vorbis, any other by dr_mp3, which
 * leaves out an MP3's encoder delay and padding where its LAME tag gives
 * them, so that its samples are those the encoder was given (Gapless).
 * A file gives its length in frames, which decread holds to, the frames
 * a decoder fails to give read as silence.
 *
 * FEATURE: with Padded, an MP3 decoded as the Classic's SoLoud decodes
 * the music's files (WavStream::parse), whose older dr_mp3 reads every
 * MP3 frame as sound, the tag's own, which is silent, the delay and the
 * padding among them, so that the music falls where the Classic's does.
 * Taken from the Classic 3.2.3.
 */

enum
{
	Mp3,
	Ogg,
	Most = 0x10000,	/* the frames a decoder is asked for at once, whose samples an int counts */
	Near = 5,	/* the seconds of an MP3 decoded sooner than its seek points are made */
	Drop = 512,	/* the frames of an Ogg Vorbis file let go at once */
};

struct Decoder
{
	int	kind;
	drmp3	mp3;
	drmp3_seek_point	*points;	/* an MP3's, one a second, once a far seek needs them */
	stb_vorbis	*ogg;
	uint32_t	rate;
	uint32_t	channels;
	uint64_t	frames;	/* the length */
	uint64_t	pos;	/* the next frame */
};

/* decopen: the decoder of the host's file path, an MP3 read as mode says (Gapless, Padded), or NULL. */
Decoder*
decopen(const char *path, int mode)
{
	Decoder *d;
	stb_vorbis_info info;
	unsigned char magic[4];
	FILE *f;
	size_t n;
	int err;

	f = fopen(path, "rb");
	if (f == NULL)
		return NULL;
	n = fread(magic, 1, sizeof magic, f);
	fclose(f);
	d = calloc(1, sizeof *d);
	if (d == NULL)
		return NULL;
	if (n == sizeof magic && memcmp(magic, "OggS", 4) == 0) {
		d->kind = Ogg;
		d->ogg = stb_vorbis_open_filename(path, &err, NULL);
		if (d->ogg == NULL) {
			free(d);
			return NULL;
		}
		info = stb_vorbis_get_info(d->ogg);
		d->rate = info.sample_rate;
		d->channels = (uint32_t)info.channels;
		d->frames = stb_vorbis_stream_length_in_samples(d->ogg);
	} else {
		d->kind = Mp3;
		if (!drmp3_init_file(&d->mp3, path, NULL)) {
			free(d);
			return NULL;
		}
		if (mode == Padded) {
			d->mp3.streamStartOffset = 0;
			d->mp3.delayInPCMFrames = 0;
			d->mp3.paddingInPCMFrames = 0;
			drmp3_seek_to_pcm_frame(&d->mp3, 0);
		}
		d->rate = d->mp3.sampleRate;
		d->channels = d->mp3.channels;
		d->frames = drmp3_get_pcm_frame_count(&d->mp3);
	}
	if (d->rate == 0 || d->channels == 0 || d->channels > 2 || d->frames == 0) {
		decclose(d);
		return NULL;
	}
	return d;
}

/* decinfo: the file's rate in Hz, its channels and its length in frames. */
void
decinfo(Decoder *d, uint32_t *rate, uint32_t *channels, uint64_t *frames)
{
	*rate = d->rate;
	*channels = d->channels;
	*frames = d->frames;
}

/*
 * decread: up to n frames from the next into buf, their samples
 * interleaved. The frames read, fewer only at the file's end.
 */
uint64_t
decread(Decoder *d, int16_t *buf, uint64_t n)
{
	uint64_t got, k;

	if (n > d->frames - d->pos)
		n = d->frames - d->pos;
	for (got = 0; got < n; got += k) {
		k = n - got;
		if (k > Most)
			k = Most;
		if (d->kind == Ogg)
			k = (uint64_t)stb_vorbis_get_samples_short_interleaved(d->ogg, (int)d->channels,
				buf + got*d->channels, (int)(k*d->channels));
		else
			k = drmp3_read_pcm_frames_s16(&d->mp3, k, buf + got*d->channels);
		/* what the decoder could not give */
		if (k == 0) {
			k = n - got;
			memset(buf + got*d->channels, 0, k*d->channels*sizeof buf[0]);
		}
	}
	d->pos += n;
	return n;
}

/*
 * An MP3's seek points, one a second, by which dr_mp3 seeks from then
 * on. It makes them by reading every MP3 frame's header, then decodes up
 * to where it stood, which the start spares.
 */
static void
makepoints(Decoder *d)
{
	uint32_t n;

	n = (uint32_t)(d->frames / d->rate) + 1;
	d->points = calloc(n, sizeof d->points[0]);
	if (d->points != NULL && drmp3_seek_to_pcm_frame(&d->mp3, 0)
	&& drmp3_calculate_seek_points(&d->mp3, &n, d->points))
		drmp3_bind_seek_table(&d->mp3, n, d->points);
}

/*
 * Whether an Ogg Vorbis file is moved to frame: to the packet that holds
 * it, then past the packet's frames before it, as stb_vorbis_seek does.
 * In a damaged file the packet's place may be unknown, or its frames
 * fewer than it said, which stb_vorbis_seek takes on trust.
 */
static int
movedogg(Decoder *d, uint64_t frame)
{
	int16_t s[2*Drop];
	stb_vorbis_int64 at;
	uint64_t n;
	int k;

	if (!stb_vorbis_seek_frame(d->ogg, (unsigned int)frame))
		return 0;
	at = stb_vorbis_get_sample_offset64(d->ogg);
	if (at < 0 || (uint64_t)at > frame)
		return 0;
	for (n = frame - (uint64_t)at; n > 0; n -= (uint64_t)k) {
		k = n < Drop ? (int)n : Drop;
		k = stb_vorbis_get_samples_short_interleaved(d->ogg, (int)d->channels, s, k*(int)d->channels);
		if (k <= 0)
			return 0;
	}
	return 1;
}

/*
 * Whether the decoder is moved to frame, within the file. Without seek
 * points dr_mp3 decodes up to the place, from where it stands or from
 * the file's start, a millisecond for a second of music.
 */
static int
moved(Decoder *d, uint64_t frame)
{
	uint64_t way;

	if (d->kind == Ogg)
		return movedogg(d, frame);
	way = frame < d->pos ? frame : frame - d->pos;
	if (way > (uint64_t)Near*d->rate && d->points == NULL)
		makepoints(d);
	return drmp3_seek_to_pcm_frame(&d->mp3, frame) != 0;
}

/*
 * decseek: the next frame made frame: 0, or -1, which leaves the file at
 * its end. The decoder stays where it stands for the next frame already
 * and for the file's end.
 */
int
decseek(Decoder *d, uint64_t frame)
{
	if (frame > d->frames || (frame < d->frames && frame != d->pos && !moved(d, frame))) {
		d->pos = d->frames;
		return -1;
	}
	d->pos = frame;
	return 0;
}

/* decclose: the decoder let go. */
void
decclose(Decoder *d)
{
	if (d->kind == Ogg)
		stb_vorbis_close(d->ogg);
	else {
		drmp3_uninit(&d->mp3);
		free(d->points);
	}
	free(d);
}
