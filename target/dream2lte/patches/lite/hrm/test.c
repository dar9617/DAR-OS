// Runs sensors.hrm.c with the real libhr.so and a made-up pulse, on any arm64 Linux (not macOS: libhr.so uses x18).
//   $NDK/aarch64-linux-android31-clang -O1 -static -o t test.c -lm && ./t <libhr.so from the phone>
#define TEST
#include <assert.h>
#include <fcntl.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/mman.h>
#define LOG(...) (printf(__VA_ARGS__), puts(""))
static void *t_dlopen(const char *, int); static void *t_dlsym(void *, const char *); static char *t_dlerror(void) { return "-"; }
#define dlopen t_dlopen
#define dlsym t_dlsym
#define dlerror t_dlerror
#include "sensors.hrm.c"
#undef dlopen

// --- just enough of a loader for libhr.so
static uint8_t *img; static uint32_t symtab, strtab, nsym;
static int s_log(void) { return 0; }
static int s_snprintf(char *b, size_t n) { return (int)strlcpy(b, "2.17.27", n); }
static int s_prop(const char *k, char *v) { (void)k; strcpy(v, "dream2lte"); return 9; }
static const char *opened;
static int s_open(const char *p) { opened = p; return 77; }
static ssize_t s_read(int f, char *b) { (void)f; strcpy(b, strstr(opened, "name") ? "ADPD143RI" : "100000"); return (ssize_t)strlen(b); }
static ssize_t s_write(int f, const void *b, size_t n) { (void)f; (void)b; return (ssize_t)n; }
static int s_ok(void) { return 0; }
static void s_die(void) { puts("stack check failed"); exit(1); }
static const struct { const char *n; void *f; } subs[] = { {"__android_log_print", s_log}, {"snprintf", s_snprintf}, {"__system_property_get", s_prop},
    {"open", s_open}, {"read", s_read}, {"write", s_write}, {"close", s_ok}, {"__cxa_atexit", s_ok}, {"__cxa_finalize", s_ok}, {"__stack_chk_fail", s_die},
    {"acos", acos}, {"cos", cos}, {"sqrtf", sqrtf}, {"atoi", atoi}, {"memcpy", memcpy}, {"memset", memset}, {"strcmp", strcmp}, {"strlen", strlen},
    {"strncmp", strncmp}, {"strncpy", strncpy} };
#define AT(T, o) (*(T *)(img + (o)))
static void *find(const char *n)
{
    for (uint32_t i = 1; i < nsym; i++) if (AT(uint16_t, symtab + 24 * i + 6) && !strcmp((char *)img + strtab + AT(uint32_t, symtab + 24 * i), n)) return img + AT(uint64_t, symtab + 24 * i + 8);
    for (size_t i = 0; i < sizeof subs / sizeof *subs; i++) if (!strcmp(subs[i].n, n)) return subs[i].f;
    printf("missing %s\n", n); exit(1);
}
static void load_hr(const char *path)
{
    enum { SIZE = 0x28000, CODE = 0xc000, PAD = 0x24000 };
    static uint8_t f[65536]; FILE *h = fopen(path, "rb"); assert(h); assert(fread(f, 1, sizeof f, h) == 38808); fclose(h);
    img = mmap(0, SIZE, PROT_READ | PROT_WRITE, MAP_ANON | MAP_PRIVATE, -1, 0); assert(img != MAP_FAILED);
    uint64_t dyn = 0;
    for (int i = 0; i < *(uint16_t *)(f + 56); i++) {
        uint8_t *p = f + *(uint64_t *)(f + 32) + 56 * i; uint64_t off = *(uint64_t *)(p + 8), va = *(uint64_t *)(p + 16);
        if (*(uint32_t *)p == 1) memcpy(img + va, f + off, *(uint64_t *)(p + 32));
        if (*(uint32_t *)p == 2) dyn = va;
    }
    uint64_t t[40] = {0}; for (; AT(uint64_t, dyn); dyn += 16) if (AT(uint64_t, dyn) < 40) t[AT(uint64_t, dyn)] = AT(uint64_t, dyn + 8);
    symtab = (uint32_t)t[6]; strtab = (uint32_t)t[5]; nsym = AT(uint32_t, t[4] + 4); assert(!t[25] || !t[27]);
    for (int k = 0; k < 2; k++) for (uint64_t r = t[k ? 23 : 7], e = r + t[k ? 2 : 8]; r < e; r += 24) {
        uint32_t type = AT(uint32_t, r + 8), s = AT(uint32_t, r + 12);
        AT(uint64_t, AT(uint64_t, r)) = type == 1027 ? (uint64_t)img + AT(uint64_t, r + 16) : (uint64_t)find((char *)img + strtab + AT(uint32_t, symtab + 24 * s));
    }
    for (uint32_t o = 0xf00; o < 0x6200; o += 4) if ((AT(uint32_t, o) & ~31u) == 0xd53bd040) {      // the stack guard: read a zero page, not the thread pointer
        uint32_t d = (PAD >> 12) - (o >> 12); AT(uint32_t, o) = 0x90000000 | (d & 3) << 29 | (d >> 2) << 5 | (AT(uint32_t, o) & 31);
    }
    assert(!mprotect(img, CODE, PROT_READ | PROT_EXEC)); __builtin___clear_cache((char *)img, (char *)img + CODE);
}

// --- a stand-in for sensors.bio.so: 100 samples a second, light that dims with every beat
static double bpm; static int active, tick, stop = 1 << 30, finger = 1; static int64_t asked;
static int f_activate(struct device *d, int h, int e) { (void)d; assert(h == 3); assert(active != e); active = e; return 0; }
static int f_batch(struct device *d, int h, int fl, int64_t ns, int64_t l) { (void)d; (void)fl; (void)l; assert(h == 3); asked = ns; return 0; }
static int f_flush(struct device *d, int h) { (void)d; assert(h == 3); return 0; }
static int f_poll(struct device *d, struct event *e, int n)
{
    (void)d; assert(active && n >= 1);
    if (tick >= stop) return -1;                             // the real one would wait for ever
    double x = fmod(tick / 100.0 * bpm / 60, 1), p = exp(-pow((x - .2) / .09, 2)) + .35 * exp(-pow((x - .5) / .12, 2)), z = 15 * sin(tick * 1.7);
    *e = (struct event){ .version = 104, .sensor = 3, .type = T_BIO, .time = 10000000LL * tick++ };
    e->data[0] = (float)(finger ? 200000 - 2500 * p + z : 900); e->data[1] = (float)(finger ? 150000 - 1200 * p - z : 700);
    return 1;
}
static int f_open(const struct module *m, const char *i, struct device **o)
{ (void)m; (void)i; static struct device b; b = (struct device){ .version = 0x1030001, .activate = f_activate, .batch = f_batch, .flush = f_flush, .poll = f_poll }; *o = &b; return 0; }
static int f_list(struct module *m, const struct sensor **o)
{ (void)m; static struct sensor s[] = {{ .name = "ADPD143RI", .handle = 3, .type = T_BIO }}; *o = s; return 1; }
static struct methods f_methods = { f_open }; static struct module f_mod = { .methods = &f_methods, .list = f_list };
static void *t_dlopen(const char *p, int f) { (void)f; return strstr(p, "bio") ? (void *)&f_mod : img; }
static void *t_dlsym(void *l, const char *n) { return l == &f_mod ? &f_mod : find(n); }

int main(int c, char **v)
{
    setbuf(stdout, 0); assert(c == 2); load_hr(v[1]);
    const struct sensor *s; struct device *d; struct event e;
    assert(HMI.list(&HMI, &s) == 3 && s[1].type == 65562 && !strcmp(s[1].name, "HRM Sensor"));
    assert(!HMI.methods->open(&HMI, "sensors", &d));
    assert(d->flush(d, H_HRM) == -EINVAL);
    const double want[] = { 52, 72, 95, 130 };
    for (int k = 0; k < 4; k++) {
        bpm = want[k]; int got = 0, first = -1, raws = 0, flushed = 0, start = tick; double last = 0;
        assert(!d->batch(d, H_HRM, 0, 200000000, 0) && !d->activate(d, H_HRM, 1) && asked == 200000000);
        if (k == 1) assert(!d->batch(d, 3, 0, 10000000, 0) && !d->activate(d, 3, 1) && asked == 10000000);
        if (k == 2) assert(!d->activate(d, H_RATE, 1));
        assert(!d->flush(d, H_HRM));
        while (tick - start < 4000) {
            assert(d->poll(d, &e, 1) == 1);
            if (e.type == 0) { assert(e.ints[0] == 1 && e.ints[1] == H_HRM); flushed++; }
            if (e.type == T_BIO) raws++;
            if (e.type == T_RATE && last > 0) assert(e.bytes[4] == 3);
            if (e.type == T_HRM) { got++; if (e.data[0] > 0) { if (first < 0) first = tick - start; last = e.data[0]; } }
            if (e.type == T_HRM && tick - start > 3900 && got % 5 == 0) printf("   detak %.0f jarak %.1f snr %.2f\n", e.data[0], e.data[1], e.data[2]);
        }
        if (k == 1) assert(!d->activate(d, 3, 0) && active);
        if (k == 2) assert(!d->activate(d, H_RATE, 0) && active);
        assert(!d->activate(d, H_HRM, 0) && !active);
        printf("denyut %.0f -> terukur %.0f, angka pertama setelah %.1f detik, %d laporan, %d data mentah\n", bpm, last, first / 100.0, got, raws);
        assert(flushed == 1 && (k == 1) == (raws > 0) && fabs(last - bpm) <= 3);
    }
    finger = 0; stop = tick + 1500; double top = 0; assert(!d->activate(d, H_HRM, 1));
    while (d->poll(d, &e, 1) == 1) if (e.type == T_HRM && e.data[0] > top) top = e.data[0];
    printf("tanpa jari -> angka tertinggi %.0f\n", top); assert(top == 0);
    puts("LULUS");
}
