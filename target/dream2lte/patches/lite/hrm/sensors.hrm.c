// SPDX-License-Identifier: GPL-3.0-or-later
// Heart rate for Samsung Health on the Galaxy S8+.
//
// sensors.bio.so only delivers the raw light values of the ADPD143RI chip. On the stock phone libsensorservice.so
// turned them into a heart rate with libhr.so; the One UI 8 system comes from a phone without that chip and has no such code.
// This library loads sensors.bio.so, passes its sensors on, and adds the two that the stock system made from them.
// HealthService only accepts type 65562 with the exact name "HRM Sensor".
//
// Build: $NDK/aarch64-linux-android31-clang -O2 -Wall -shared -fPIC -s -o sensors.hrm.so sensors.hrm.c -llog -ldl
#include <dlfcn.h>
#include <errno.h>
#include <pthread.h>
#include <stdint.h>
#include <string.h>
#ifndef TEST
#include <android/log.h>
#define LOG(...) __android_log_print(ANDROID_LOG_INFO, "sensors.hrm", __VA_ARGS__)
#endif

// hardware/hardware.h and hardware/sensors.h, 64-bit layout
struct sensor { const char *name, *vendor; int version, handle, type; float max, res, power; int32_t min_delay;
                uint32_t fifo_res, fifo_max; const char *str, *perm; int64_t max_delay; uint64_t flags; void *pad[2]; };
struct event { int32_t version, sensor, type, pad; int64_t time; union { float data[16]; int32_t ints[16]; int8_t bytes[64]; }; uint32_t flags, pad2[3]; };
struct module;
struct device { uint32_t tag, version; struct module *module; uint64_t pad[12]; int (*close)(struct device *);
                int (*activate)(struct device *, int, int); int (*set_delay)(struct device *, int, int64_t);
                int (*poll)(struct device *, struct event *, int); int (*batch)(struct device *, int, int, int64_t, int64_t);
                int (*flush)(struct device *, int); void *more[8]; };
struct methods { int (*open)(const struct module *, const char *, struct device **); };
struct module { uint32_t tag; uint16_t api, hal; const char *id, *name, *author; struct methods *methods; void *dso; uint64_t pad[25];
                int (*list)(struct module *, const struct sensor **); int (*mode)(unsigned); };
_Static_assert(sizeof(struct sensor) == 104 && sizeof(struct event) == 104, "sensors.h layout");
_Static_assert(__builtin_offsetof(struct module, list) == 248 && __builtin_offsetof(struct device, close) == 112, "hardware.h layout");

enum { RAW, HRM, RATE, N };                                  // who listens to the raw sensor
enum { H_HRM = 0x5f68726d, H_RATE = 0x5f687273 };            // the stock handles
enum { T_RATE = 21, T_BIO = 65561, T_HRM = 65562 };

static struct module *bio_mod;
static struct device *bio, dev;
static struct sensor list[32];
static int count, raw = -1;
static void (*hr_reset)(int), (*hr_close)(void);
static int (*hr_alg)(int, int, int, float *, float *, float *, float *, int *, float, float, float);

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static unsigned on, flushes[N];
static int64_t period[N];
static struct event q[64];
static int q_at, q_end;

static int who(int handle) { return handle == raw ? RAW : handle == H_HRM ? HRM : handle == H_RATE ? RATE : -1; }

static void load(void)
{
    void *lib = dlopen("/vendor/lib64/sensors.bio.so", RTLD_NOW);
    if (!lib || !(bio_mod = dlsym(lib, "HMI"))) { LOG("sensors.bio.so: %s", dlerror()); return; }
    const struct sensor *s;
    int n = bio_mod->list(bio_mod, &s);
    for (int i = 0; i < n && count < 30; i++) {
        if (s[i].type == T_BIO) raw = s[i].handle;
        list[count++] = s[i];
    }
    void *hr = dlopen("/vendor/lib64/libhr.so", RTLD_NOW);
    if (hr) {
        hr_reset = dlsym(hr, "_Z11reset_statei");
        hr_close = dlsym(hr, "_Z11close_statev");
        hr_alg = dlsym(hr, "_Z14hrspo2_alg_extiiiPfS_S_S_Pifff");
    }
    if (raw < 0 || !hr_reset || !hr_close || !hr_alg) { LOG("no heart rate: raw %d, libhr %s", raw, hr ? "loaded" : dlerror()); return; }
    list[count++] = (struct sensor){ "HRM Sensor", "Samsung Electronics", 1, H_HRM, T_HRM, 200, 1, 1, 0, 0, 0,
        "com.samsung.sensor.bio_hrm", "com.samsung.permission.SSENSOR", 0, 2, {0} };
    list[count++] = (struct sensor){ "HeartRate Sensor", "Samsung Electronics", 1, H_RATE, T_RATE, 200, 1, 1, 1000000, 0, 0,
        "android.sensor.heart_rate", "android.permission.BODY_SENSORS", 0, 2, {0} };
}

static void init(void) { static pthread_once_t once = PTHREAD_ONCE_INIT; pthread_once(&once, load); }

static void push(struct event e, int handle, int type) { e.sensor = handle; e.type = type; q[q_end++] = e; }

static void process(const struct event *e)
{
    for (int w = HRM; w < N; w++)
        for (; flushes[w] && q_end < 32; flushes[w]--)
            q[q_end++] = (struct event){ .version = 1, .ints = { 1, w == HRM ? H_HRM : H_RATE } };   // flush complete
    if (e->sensor != raw || e->type != T_BIO) { q[q_end++] = *e; return; }
    if (on & 1 << RAW) q[q_end++] = *e;
    if (!(on & (1 << HRM | 1 << RATE))) return;
    float hr = 0, a = 0, b = 0, c = 0;
    int ready = 0;
    // ponytail: a phone at rest instead of the accelerometer, which another library owns. It only cancels hand
    // movement; if readings are poor while moving, wrap sensors.sensorhub.so too and pass its values.
    // libhr.so overwrites x18, which newer Android code reserves
    uint64_t x18;
    __asm__ volatile("mov %0, x18" : "=r"(x18));
    hr_alg((int)e->data[0], (int)e->data[1], (int)e->data[2], &hr, &a, &b, &c, &ready, 0, 0, 9.81f);
    __asm__ volatile("mov x18, %0" : : "r"(x18));
    if (!ready) return;
    struct event o = { .version = sizeof o, .time = e->time };
    if (on & 1 << HRM) {
        o.data[0] = hr; o.data[1] = c * 10; o.data[2] = b; o.data[3] = o.data[4] = a;
        push(o, H_HRM, T_HRM);
    }
    if (on & 1 << RATE) {
        memset(o.data, 0, sizeof o.data);
        o.data[0] = hr > 0 ? hr : 0; o.bytes[4] = hr > 0 ? 3 : 0;   // status: high accuracy or unreliable
        push(o, H_RATE, T_RATE);
    }
}

static int do_poll(struct device *d, struct event *out, int n)
{
    (void)d;
    while (q_at == q_end) {                                  // only the poll thread touches the queue
        struct event in[8];
        int r = bio->poll(bio, in, 8);
        if (r < 0) return r;
        pthread_mutex_lock(&lock);
        q_at = q_end = 0;
        for (int i = 0; i < r; i++) process(&in[i]);
        pthread_mutex_unlock(&lock);
    }
    if (n > q_end - q_at) n = q_end - q_at;
    memcpy(out, q + q_at, n * sizeof *out);
    q_at += n;
    return n;
}

static int do_activate(struct device *d, int handle, int enable)
{
    (void)d;
    int w = who(handle), r = 0;
    if (w < 0) return bio->activate(bio, handle, enable);
    pthread_mutex_lock(&lock);
    unsigned was = on, now = enable ? on | 1u << w : on & ~(1u << w);
    if (!was != !now) r = bio->activate(bio, raw, !!now);
    if (!enable || !r) {
        on = now;
        if (!enable) period[w] = flushes[w] = 0;
        if (now >> HRM && !(was >> HRM)) hr_reset(0);
        if (was >> HRM && !(now >> HRM)) hr_close();
    }
    pthread_mutex_unlock(&lock);
    return r;
}

static int do_batch(struct device *d, int handle, int flags, int64_t ns, int64_t latency)
{
    (void)d;
    int w = who(handle);
    if (w < 0) return bio->batch(bio, handle, flags, ns, latency);
    pthread_mutex_lock(&lock);
    period[w] = w == RAW ? ns : 200000000;                   // the stock system asked for 200 ms here
    ns = INT64_MAX;
    for (int i = 0; i < N; i++) if (period[i] && period[i] < ns) ns = period[i];
    int r = bio->batch(bio, raw, 0, ns == INT64_MAX ? 200000000 : ns, 0);
    pthread_mutex_unlock(&lock);
    return r;
}

static int do_delay(struct device *d, int handle, int64_t ns) { return do_batch(d, handle, 0, ns, 0); }

static int do_flush(struct device *d, int handle)
{
    (void)d;
    int w = who(handle), r = -EINVAL;
    if (w <= RAW) return bio->flush(bio, handle);
    pthread_mutex_lock(&lock);
    if (on & 1 << w) { flushes[w]++; r = 0; }
    pthread_mutex_unlock(&lock);
    return r;
}

static int do_close(struct device *d) { (void)d; return bio->close(bio); }

static int get_list(struct module *m, const struct sensor **out) { (void)m; init(); *out = list; return count; }

static int do_open(const struct module *m, const char *id, struct device **out)
{
    init();
    if (!bio_mod) return -ENODEV;
    int r = bio_mod->methods->open(bio_mod, id, &bio);
    if (r) return r;
    dev = *bio;                                              // same version and optional functions
    dev.module = (struct module *)m;
    dev.close = do_close; dev.activate = do_activate; dev.set_delay = do_delay;
    dev.poll = do_poll; dev.batch = do_batch; dev.flush = do_flush;
    *out = &dev;
    return 0;
}

static struct methods methods = { do_open };
__attribute__((visibility("default"))) struct module HMI = { 0x48574d54 /* HWMT */, 1, 0, "sensors", "S8+ heart rate sensor", "DAR OS",
    &methods, 0, {0}, get_list, 0 };
