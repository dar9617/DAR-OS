/*
 * Draws the DAR OS boot animation and writes it as Samsung QMG version 15.
 * Format notes: github.com/minhmc2007/openQMG (MIT), docs/qmg-format.md
 *
 *   cc -O2 -o dar_os dar_os.c -lm && ./dar_os <out dir> [raw]
 *
 * Writes bootsamsung.qmg (letters are drawn), bootsamsungloop.qmg (light runs
 * along them) and shutdown.qmg (letters go away). "raw" also writes RGB565 frames.
 *
 * ponytail: only "same as neighbour" and literal pixels, no delta tables. Enough
 * for flat line art. Add the tables if the art gets gradients and files get big.
 */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { W = 1440, H = 2960, N = W * H };

/* ---- drawing ---- */

static const float STROKE = 21, CAP = 200, PI = 3.14159265f;
static float dist[N], along[N]; /* distance to the line, and position on it */
static float px, py, len;       /* pen */
static float ox, oy;            /* letter origin, bottom left */

static void segment(float x1, float y1)
{
    float x0 = px, y0 = py, dx = x1 - x0, dy = y1 - y0, l = hypotf(dx, dy), m = STROKE + 2;
    if (l < 1e-3f)
        return;
    for (int y = (int)(fminf(y0, y1) - m); y <= fmaxf(y0, y1) + m; y++)
        for (int x = (int)(fminf(x0, x1) - m); x <= fmaxf(x0, x1) + m; x++) {
            float t = ((x - x0) * dx + (y - y0) * dy) / (l * l);
            t = t < 0 ? 0 : t > 1 ? 1 : t;
            float d = hypotf(x - x0 - t * dx, y - y0 - t * dy);
            /* where lines cross, the one drawn first keeps the pixel */
            if (d < dist[y * W + x] && dist[y * W + x] > STROKE / 2 - 1) {
                dist[y * W + x] = d;
                along[y * W + x] = len + t * l;
            }
        }
    len += l;
    px = x1;
    py = y1;
}

static void at(float x, float y) { px = ox + x; py = oy - y; }
static void line(float x, float y) { segment(ox + x, oy - y); }

static void arc(float cx, float cy, float rx, float ry, float from, float to)
{
    for (int i = 0; i <= 64; i++) {
        float a = (from + (to - from) * i / 64) * PI / 180;
        line(cx + rx * cosf(a), cy + ry * sinf(a));
    }
}

static void word(void)
{
    const float c = CAP, r = c / 2, gap = 52, space = 118;
    const float wd = 158, wa = 188, wr = 140, wo = 200, ws = 134;
    for (int i = 0; i < N; i++)
        dist[i] = 1e9f;
    ox = (W - (wd + wa + wr + wo + ws + 3 * gap + space)) / 2;
    oy = H / 2 + c / 2;
    /* D */
    at(0, 0), line(0, c), line(wd - r, c), arc(wd - r, r, r, r, 90, -90), line(0, 0);
    ox += wd + gap;
    /* A, without the bar */
    at(0, 0), line(wa / 2, c), line(wa, 0);
    ox += wa + gap;
    /* R */
    at(0, 0), line(0, c), line(wr - 58, c), arc(wr - 58, c - 58, 58, 58, 90, -90), line(0, c - 116);
    at(wr - 66, c - 116), line(wr, 0);
    ox += wr + space;
    /* O */
    at(r, c), arc(r, r, r, r, 90, -270);
    ox += wo + gap;
    /* S */
    at(ws - 8, c - 26), arc(ws / 2, c - 52, ws / 2 - 4, 52, 35, 270), arc(ws / 2, 48, ws / 2, 48, 90, -145);
}

static float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }

/* The part of the line from tail to head is visible. A light sits at glow. */
static void draw(uint16_t *f, float tail, float head, float glow)
{
    static const float rest[3] = {112, 146, 186}, light[3] = {255, 255, 255};
    for (int i = 0; i < N; i++) {
        f[i] = 0;
        float a = clamp01(STROKE / 2 + 0.5f - dist[i]);
        if (a <= 0)
            continue;
        a *= clamp01((head - along[i]) / 24) * clamp01((along[i] - tail) / 24 + 1);
        float back = glow - along[i]; /* long trail behind the light, short edge in front */
        float g = back >= 0 ? expf(-back / 210) : clamp01(1 + back / 26);
        float v[3];
        for (int k = 0; k < 3; k++)
            v[k] = a * (rest[k] + (light[k] - rest[k]) * g);
        f[i] = (uint16_t)((int)(v[0] * 31 / 255 + .5f) << 11 | (int)(v[1] * 63 / 255 + .5f) << 5 |
                          (int)(v[2] * 31 / 255 + .5f));
    }
}

/* ---- QMG ---- */

static uint8_t bits[N * 3], codes[N], side[N * 3];
static size_t nbits, ncodes, nside;

static void put(uint8_t *b, size_t *n, unsigned v, int count)
{
    while (count--) {
        if (!(*n & 7))
            b[*n >> 3] = 0;
        b[*n >> 3] |= (v >> count & 1) << (7 - (*n & 7));
        ++*n;
    }
}
static void put16(unsigned v) { side[nside++] = v & 255; side[nside++] = v >> 8 & 255; }
static size_t pad4(uint8_t *b, size_t bytes)
{
    while (bytes & 3)
        b[bytes++] = 0;
    return bytes;
}

static const int DX[3] = {-1, 0, -1}, DY[3] = {0, -1, -1};

/* Bitmap of pixels equal to their left (0), upper (1) or upper left (2) neighbour. */
static unsigned same(const uint16_t *f, int x, int y, int mode)
{
    unsigned m = 0;
    for (int i = 0; i < 16; i++) {
        int X = x + i % 4, Y = y + i / 4;
        if (X + DX[mode] >= 0 && Y + DY[mode] >= 0 &&
            f[Y * W + X] == f[(Y + DY[mode]) * W + X + DX[mode]])
            m |= 1u << i;
    }
    return m;
}

static void tile_first(const uint16_t *f, int x, int y)
{
    unsigned best = same(f, x, y, 0);
    int mode = 0;
    if (x && best == 0xffff) { /* also the cheapest: each row repeats the pixel at its left */
        put(bits, &nbits, 3, 2);
        return;
    }
    for (int m = 1; m < 3; m++) {
        unsigned s = same(f, x, y, m);
        if (__builtin_popcount(s) > __builtin_popcount(best))
            best = s, mode = m;
    }
    put(bits, &nbits, mode, 2);
    put16(best);
    for (int i = 0; i < 16; i++)
        if (!(best >> i & 1)) {
            put(codes, &ncodes, 7, 3);
            put16(f[(y + i / 4) * W + x + i % 4]);
        }
}

static void tile_next(const uint16_t *f, const uint16_t *p, int x, int y)
{
    unsigned best = 0;
    int mode = 4;
    for (int i = 0; i < 16; i++)
        if (f[(y + i / 4) * W + x + i % 4] == p[(y + i / 4) * W + x + i % 4])
            best |= 1u << i;
    if (best == 0xffff) {
        put(bits, &nbits, 5, 3);
        return;
    }
    for (int m = 0; m < 3; m++) {
        unsigned s = same(f, x, y, m);
        if (m == 0 && x && s == 0xffff) {
            put(bits, &nbits, 3, 3);
            return;
        }
        if (__builtin_popcount(s) > __builtin_popcount(best))
            best = s, mode = m;
    }
    put(bits, &nbits, mode, 3);
    for (int i = 0; i < 16; i++) {
        if (best >> i & 1) {
            put(bits, &nbits, 1, 1);
        } else {
            put(bits, &nbits, 7, 4); /* 0, then 111 */
            put16(f[(y + i / 4) * W + x + i % 4]);
        }
    }
}

static void le(uint8_t *p, uint32_t v, int n)
{
    while (n--)
        *p++ = v & 255, v >>= 8;
}

static size_t block(FILE *o, const uint16_t *f, const uint16_t *prev, int index, int count, int delay)
{
    nbits = ncodes = nside = 0;
    if (!prev) {
        for (int y = 0; y < H; y += 4)
            for (int x = 0; x < W; x += 4)
                tile_first(f, x, y);
    } else {
        for (int y = 0; y < H; y += 16)
            for (int x = 0; x < W; x += 16) {
                int same_block = 1;
                for (int r = 0; r < 16 && same_block; r++)
                    same_block = !memcmp(f + (y + r) * W + x, prev + (y + r) * W + x, 32);
                put(bits, &nbits, same_block ? 3 : 5, same_block ? 2 : 3); /* 11 keep, 101 inter */
                for (int i = 0; i < 16 && !same_block; i++)
                    tile_next(f, prev, x + i % 4 * 4, y + i / 4 * 4);
            }
    }
    size_t a = pad4(bits, (nbits + 7) / 8), b = pad4(codes, (ncodes + 7) / 8), c = pad4(side, nside);
    uint32_t size = 32 + a + b + c;
    if (size > N * 2) {
        fprintf(stderr, "frame %d is too big\n", index);
        exit(1);
    }
    uint8_t h[32] = {'Q', 'M', 15, 0, 0x80};
    le(h + 6, W, 2), le(h + 8, H, 2);
    h[11] = 0x20;
    le(h + 12, prev ? size : size / 4, 4);
    le(h + 16, count, 2), le(h + 18, index, 2), le(h + 20, delay, 2);
    le(h + 24, 32 + a, 4), le(h + 28, prev ? 0 : 32 + a + b, 4); /* 0 as in Samsung's files */
    fwrite(h, 1, 32, o), fwrite(bits, 1, a, o), fwrite(codes, 1, b, o), fwrite(side, 1, c, o);
    return size;
}

static float ease(float t) { return t * t * (3 - 2 * t); }

int main(int argc, char **argv)
{
    static uint16_t f[2][N];
    /* The delay field copies Samsung's own files: 0 for the boot files, 33 ms for shutdown. */
    static const struct { const char *name; int frames, delay; } A[3] = {
        {"bootsamsung", 48, 0}, {"bootsamsungloop", 60, 0}, {"shutdown", 40, 33}};
    if (argc < 2)
        return 2;
    word();
    for (int k = 0; k < 3; k++) {
        char path[1024];
        snprintf(path, sizeof path, "%s/%s.qmg", argv[1], A[k].name);
        FILE *o = fopen(path, "wb"), *raw = NULL;
        if (argc > 2) {
            snprintf(path, sizeof path, "%s/%s.raw", argv[1], A[k].name);
            raw = fopen(path, "wb");
        }
        if (!o || (argc > 2 && !raw))
            return perror(path), 1;
        size_t total = 0;
        for (int i = 0; i < A[k].frames; i++) {
            float t = (float)i / (A[k].frames - 1), end = len + 1400;
            if (k == 0) /* starts black, ends in the resting state the loop starts from */
                draw(f[i & 1], -99, ease(fminf(t / .72f, 1)) * (len + 40), ease(fminf(t / .72f, 1)) * (len + 40) + clamp01((t - .72f) / .28f) * 1400);
            else if (k == 1)
                draw(f[i & 1], -99, 1e9f, -26 + (float)i / A[k].frames * end);
            else
                draw(f[i & 1], ease(t) * (len + 40) - 25, 1e9f, ease(t) * (len + 40));
            total += block(o, f[i & 1], i ? f[!(i & 1)] : NULL, i + 1, A[k].frames, A[k].delay);
            if (raw)
                fwrite(f[i & 1], 2, N, raw);
        }
        if (fclose(o) || (raw && fclose(raw)))
            return perror("write"), 1;
        printf("%s: %d frames, %zu KB\n", A[k].name, A[k].frames, total / 1024);
    }
    return 0;
}
