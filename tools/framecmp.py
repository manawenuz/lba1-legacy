"""framecmp: each of LBA.EXE's screens, as DOSBox showed it, among the port's.

    python3 -I tools/framecmp.py [-t tol] [-p share] [-l] frame.bmp... -- shot.ppm...

The port's frames are the 8-bit BMPs its -S writes, the screen's size
or, in the movies' mode, 320x200, with the DAC as their palette, all of
one size. The shots are LBA.EXE's screens in DOSBox, sampled back to
that size as binary PPMs (magick shot.png -crop 948x711+166+124 +repage
-filter point -resize '640x480!' shot.ppm, or '320x200!'), DOSBox
drawing both modes in that area of our Xephyr without blending. The
frames are taken in the order of their numbers (lbaN.bmp), a frame
equal to the one before it dropped.

A shot is compared with every frame on one pixel in 64, then in full
with the three nearest. Both are compared in the DAC's 6 bits a
channel: the port writes a value v of the DAC as v<<2|v>>4, DOSBox as
v*255/63 rounded, and each comes back to v, so that a pixel matches
when its three channels are the frame's. The planes of a picture are
compared whole as integers, a byte a pixel: their exclusive or holds a
0 where the pixel matches. With -t a pixel matches where its three
channels lie within tol of the frame's in 8 bits, for the shots of
another renderer, the frame's samples nearest by the sum of their
differences, and with -l the shots come from a screen that scales the
frame to twice its size linearly, as the Classic's does (SDL's linear
filter), averaged back by blocks of 2x2 (magick shot.png -scale 50%
shot.ppm): such a scale and average blur each pixel with its
neighbours by 1, 6 and 1 eighths each way, and each frame is so blurred
before it is compared within tol, its samples first and the three
nearest whole.

The shot is found when its best frame matches at least the share
(default 0.99) of its pixels, or, torn, when that share of its pixels
each match a frame or the one next to it: DOSBox shows a frame the game
is still writing, its first rows from one frame and the rest, from a
pixel of a row on, from the next, and a palette changed while it is
drawn the same way. Prints each shot's frame (or both) and share, then
how many were found, and exits 1 if one was not.

So it was run on the dream that opens a new game (INTROD.FLA): the
port replaying a new game cut at the introduction's text, -S over the
movie's screens (those of 320x200, its frames 71 or 86 ms apart), and
LBA.EXE in DOSBox (tools/dosrun under tools/xkeys) shot every quarter
of a second from the same point. test/sweep runs it on every scene, a
lower share asked where the actors need not stand alike, and
test/lbasave on LbaWin's and the Classic's screens, with -t and -l.
"""
import re
import struct
import sys

NEAR = 3  # the frames nearest a shot's sample compared in full

# a channel of the port's frame, v<<2|v>>4, back to the DAC's 6 bits
FROM8 = bytes(c >> 2 for c in range(256))
# a channel of DOSBox's back to the DAC's 6 bits
SIX = bytes(round(c * 63 / 255) for c in range(256))
# a byte of a difference: 0 where the pixel matches, else 1
ONE = bytes((0,) + (1,) * 255)

W, H = 0, 0  # the frames' size, the first's


def fail(msg):
    sys.stderr.write('framecmp: %s\n' % msg)
    sys.exit(1)


def bmp(path):
    """An 8-bit BMP's planes, red, green and blue, top row first, the
    first BMP's size every one's."""
    global W, H
    try:
        d = open(path, 'rb').read()
    except OSError as e:
        fail('%s: %s' % (path, e.strerror))
    if len(d) < 54 or d[:2] != b'BM':
        fail('%s: not a BMP' % path)
    off, = struct.unpack_from('<I', d, 10)
    hdr, w, h = struct.unpack_from('<Iii', d, 14)
    bits, = struct.unpack_from('<H', d, 28)
    if W == 0:
        W, H = w, h
    if (w, h, bits) != (W, H, 8) or len(d) < off + W * H or off - 14 - hdr < 4 * 256:
        fail('%s: not %dx%d of 8 bits' % (path, W, H))
    pal = d[14 + hdr:off]
    rows = b''.join(d[off + y * W:off + (y + 1) * W] for y in reversed(range(H)))
    return tuple(rows.translate(bytes(pal[4 * i + c] for i in range(256))) for c in (2, 1, 0))


def ppm(path):
    """A binary PPM's pixels as RGB bytes, those after the white space
    byte that ends its header, which may be white space themselves."""
    try:
        d = open(path, 'rb').read()
    except OSError as e:
        fail('%s: %s' % (path, e.strerror))
    m = re.match(rb'P6\s+(\d+)\s+(\d+)\s+255\s', d)
    if not m or (int(m.group(1)), int(m.group(2))) != (W, H) or len(d) != m.end() + W * H * 3:
        fail('%s: not a %dx%d PPM' % (path, W, H))
    return d[m.end():]


def interleave(p):
    """Three planes as RGB bytes."""
    out = bytearray(3 * len(p[0]))
    out[0::3], out[1::3], out[2::3] = p
    return bytes(out)


def six(p, table):
    """Three planes in the DAC's 6 bits, table mapping each channel back."""
    return tuple(c.translate(table) for c in p)


def whole(p):
    return tuple(int.from_bytes(c, 'little') for c in p)


def samples(p):
    """The planes' pixels one in 64, every eighth of every eighth row."""
    return tuple(b''.join(c[y * W + 4:(y + 1) * W:8] for y in range(4, H, 8)) for c in p)


def misses(a, b, n):
    """The pixels of n that differ between planes a and b, taken whole,
    as bytes of 0 and 1."""
    d = (a[0] ^ b[0]) | (a[1] ^ b[1]) | (a[2] ^ b[2])
    return d.to_bytes(n, 'little').translate(ONE)


def sample(rgb, linear=False):
    """One pixel in 64, every eighth of every eighth row, blurred as
    blur blurs it with linear."""
    if not linear:
        return bytes(rgb[3 * (y * W + x) + c] for y in range(4, H, 8) for x in range(4, W, 8) for c in range(3))
    out = []
    for y in range(4, H, 8):
        for x in range(4, W, 8):
            for c in range(3):
                s = 0
                for dy, wy in ((-1, 1), (0, 6), (1, 1)):
                    for dx, wx in ((-1, 1), (0, 6), (1, 1)):
                        s += wy * wx * rgb[3 * ((y + dy) * W + x + dx) + c]
                out.append((s + 32) >> 6)
    return bytes(out)


def blur(rgb):
    """The frame as a linear scale to twice its size, averaged by blocks
    of 2x2, shows it: each channel blurred by 1, 6 and 1 eighths each
    way, the edges held."""
    rows = []
    n = 3 * W
    for y in range(H):
        r = rgb[n * y:n * (y + 1)]
        rows.append([(r[i - 3] if i >= 3 else r[i]) + 6 * r[i] + (r[i + 3] if i + 3 < n else r[i])
                     for i in range(n)])
    out = bytearray(n * H)
    for y in range(H):
        a, b, c = rows[max(y - 1, 0)], rows[y], rows[min(y + 1, H - 1)]
        out[n * y:n * (y + 1)] = bytes((a[i] + 6 * b[i] + c[i] + 32) >> 6 for i in range(n))
    return bytes(out)


def within(a, b, i, tol):
    """Whether pixel i's three channels of a and b lie within tol."""
    return abs(a[i] - b[i]) <= tol and abs(a[i + 1] - b[i + 1]) <= tol and abs(a[i + 2] - b[i + 2]) <= tol


def share(a, b, tol):
    """The share of pixels whose channels are all within tol."""
    return sum(1 for i in range(0, 3 * W * H, 3) if within(a, b, i, tol)) / (W * H)


def torn(rgb, a, b, tol):
    """The share of pixels whose channels are all within tol of a's or of b's."""
    return sum(1 for i in range(0, 3 * W * H, 3) if within(rgb, a, i, tol) or within(rgb, b, i, tol)) / (W * H)


def number(path):
    m = re.search(r'(\d+)\D*$', path)
    return int(m.group(1)) if m else 0


def exact(paths, shots, need):
    """Each shot sought among the frames in the DAC's 6 bits: the count found."""
    frames, last = [], None
    for path in paths:
        p = six(bmp(path), FROM8)
        if p != last:
            frames.append((path, whole(samples(p))))
        last = p
    cache = {}

    def full(k):
        """Frame k's planes, whole."""
        if k not in cache:
            if len(cache) > 4 * NEAR:
                cache.clear()
            cache[k] = whole(six(bmp(frames[k][0]), FROM8))
        return cache[k]
    n, ns = W * H, len(samples(last)[0])
    found = 0
    for path in shots:
        rgb = ppm(path)
        p = six((rgb[0::3], rgb[1::3], rgb[2::3]), SIX)
        s = whole(samples(p))
        nearest = sorted(range(len(frames)), key=lambda k: misses(s, frames[k][1], ns).count(1))[:NEAR]
        w = whole(p)
        best = max((misses(w, full(k), n).count(0) / n, k) for k in nearest)
        what = '%s %.4f' % (frames[best[1]][0], best[0])
        ok = best[0] >= need
        for k in nearest:
            for j in (k - 1, k + 1):
                if ok or not 0 <= j < len(frames):
                    continue
                a, b = min(j, k), max(j, k)
                ma = int.from_bytes(misses(w, full(a), n), 'little')
                mb = int.from_bytes(misses(w, full(b), n), 'little')
                t = (ma & mb).to_bytes(n, 'little').count(0) / n
                if t >= need:
                    ok = True
                    what = '%s and %s %.4f, torn' % (frames[a][0], frames[b][0], t)
        found += ok
        print('%s: %s%s' % (path, what, '' if ok else ' not found'))
    return found, len(frames)


def near(paths, shots, need, tol, linear):
    """Each shot sought among the frames within tol in 8 bits, blurred
    with linear: the count found."""
    frames = []
    for path in paths:
        rgb = interleave(bmp(path))
        if not frames or frames[-1][1] != rgb:
            frames.append((path, rgb, sample(rgb, linear)))
    blurred = {}

    def full(k):
        """Frame k's pixels as the shots show them."""
        if not linear:
            return frames[k][1]
        if k not in blurred:
            blurred[k] = blur(frames[k][1])
        return blurred[k]
    found = 0
    for path in shots:
        rgb = ppm(path)
        s = sample(rgb)
        nearest = sorted(range(len(frames)), key=lambda k: sum(abs(x - y) for x, y in zip(s, frames[k][2])))[:NEAR]
        best = max((share(rgb, full(k), tol), k) for k in nearest)
        what = '%s %.4f' % (frames[best[1]][0], best[0])
        ok = best[0] >= need
        for k in nearest:
            for j in (k - 1, k + 1):
                if ok or not 0 <= j < len(frames):
                    continue
                a, b = min(j, k), max(j, k)
                t = torn(rgb, full(a), full(b), tol)
                if t >= need:
                    ok = True
                    what = '%s and %s %.4f, torn' % (frames[a][0], frames[b][0], t)
        found += ok
        print('%s: %s%s' % (path, what, '' if ok else ' not found'))
    return found, len(frames)


def main():
    args = sys.argv[1:]
    tol, need, linear = None, 0.99, False
    while args and args[0] in ('-t', '-p', '-l'):
        if args[0] == '-l':
            linear = True
            args = args[1:]
            continue
        if len(args) < 2:
            fail('%s needs a value' % args[0])
        if args[0] == '-t':
            tol = int(args[1])
        else:
            need = float(args[1])
        args = args[2:]
    if '--' not in args:
        sys.stderr.write('usage: framecmp [-t tol] [-p share] [-l] frame.bmp... -- shot.ppm...\n')
        sys.exit(2)
    i = args.index('--')
    paths, shots = sorted(args[:i], key=number), args[i + 1:]
    if not paths:
        fail('no frames')
    if tol is None and not linear:
        found, nframes = exact(paths, shots, need)
    else:
        found, nframes = near(paths, shots, need, 1 if tol is None else tol, linear)
    print('%d of %d shots found among %d frames' % (found, len(shots), nframes))
    sys.exit(0 if found == len(shots) else 1)


main()
