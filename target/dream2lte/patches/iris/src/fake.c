// SPDX-License-Identifier: GPL-3.0-or-later
// fake.c: the real daros_iris service with a made-up camera and trustlet, for tests in the emulator.
// setprop debug.tiruan.cocok <n>  : match at picture n (0 = never, -1 = no eyes in sight)
// setprop debug.tiruan.mati <n>   : the service dies at picture n
#define _GNU_SOURCE
#include <sys/ioctl.h>
#define ioctl(fd, req, p) (*(uint64_t *)((char *)(p) + 8) = 0x1000, 0)
#define TIRUAN
#define DRIVER NULL
#define SENSOR "/vendor/etc/iris-tiruan"
#define SMEM "/dev/null"
#define KUNCI SENSOR
#include "daros_iris.c"

static int prop(const char *n, int d) { char v[PROP_VALUE_MAX]; return __system_property_get(n, v) > 0 ? atoi(v) : d; }
int mcOpenDevice(uint32_t d) { usleep(110000); return 0; }
int mcCloseDevice(uint32_t d) { return 0; }
int mcMallocWsm(uint32_t d, uint32_t a, uint32_t n, uint8_t **p, uint32_t f) { *p = calloc(1, n); return 0; }
int mcFreeWsm(uint32_t d, uint8_t *p) { free(p); return 0; }
int mcOpenSession(mc_session *s, const uint8_t *u, uint8_t *t, uint32_t n) { s->session = 7; return 0; }
int mcCloseSession(mc_session *s) { return 0; }
int mcMap(mc_session *s, void *p, uint32_t n, mc_map *m) { m->sva = 0x100000; m->len = n; return 0; }
int mcUnmap(mc_session *s, void *p, mc_map *m) { return 0; }
int mcWaitNotification(mc_session *s, int32_t t) { return 0; }
int mcGetSessionErrorCode(mc_session *s, int32_t *e) { *e = 0; return 0; }

static void eye(uint8_t *o, int k) {  // a made-up face, pixels in the order of the real camera
  for (int r = 0; r < 135; r++) for (int c = 0; c < 240; c++) {
    int v = 90 + c / 4 + (r < 20 && c < 60 ? 90 : 0);          // bright top left corner = right way up
    for (int e = 0; e < 2; e++) {
      int dx = c - (e ? 182 : 58), dy = r - 67 + (k % 20 < 10 ? 2 : -2), q = dx * dx + dy * dy;
      if (q < 900) v = q < 60 ? 10 : q < 300 ? 70 : 200;
    }
    o[(239 - c) * 135 + 134 - r] = v;
  }
}
int mcNotify(mc_session *s) {
  static int n; uint32_t c = rd(in);
  wr(t_ta + 0x14, c); wr(t_ta + 0x20, 0); wr(out + 4, 0);
  if (c == C_ENROLL) {
    n = 0; say("tiruan: tiket versi %d, jenis %d", in[4], rd(in + 4 + 25) >> 24);
    if (memcmp(in + 5, in + 4 + 69, 8)) wr(out + 4, -25);
  } else if (c == C_AUTH) { n = 0; if (rd(in + 4) != 1005 || memcmp(in + 8, "\1\0\0\3\xe8" "D", 6)) wr(out + 4, -7); }
  else if (c == C_PREVIEW) eye(out + 8, n);
  else if (c == C_ENROLL_FRAME) {
    static const uint8_t U[] = {3, 3, 3, 12, 12, 13, 13, 4, 6, 7, 5, 15, 18};
    n++; usleep(9000); memset(out + 0x80050, 255, 20);
    int st = n <= 52 ? U[(n - 1) / 4] : n < 80 ? 1001 : 0;
    wr(out + 0x8000c, st); wr(out + 0x80014, n < 52 ? 0 : (n - 52) * 100 / 28); wr(out + 0x80008, 0);
    if (!st) { memset(out + 8, 'D', 1000); wr(out + 0x80008, 1000); }
  } else if (c == C_AUTH_FRAME) {
    n++; usleep(9000); memset(out + 0x44, 255, 20);
    int g = prop("debug.tiruan.cocok", 3), m = prop("debug.tiruan.mati", 0);
    if (m && n >= m) _exit(3);
    wr(out + 8, g < 0 ? 3 : g && n >= g ? 0 : 1002);
  }
  return 0;
}

static struct { void (*d)(int32_t, const mem *, unsigned, void *, void *); void *u; } K;
static pthread_t kt; static volatile int jalan;
static void *putar(void *x) {
  int f[2] = {0x00fd42fd, 5}; mem m = {f, sizeof f, 0, 0};
  usleep(142000);
  for (; jalan; usleep(66667)) K.d(0x10000, &m, 0, 0, K.u);
  return 0;
}
static void k_cb(cam *c, void (*n)(int32_t, int32_t, int32_t, void *), void (*d)(int32_t, const mem *, unsigned, void *, void *),
                 void (*t)(int64_t, int32_t, const mem *, unsigned, void *), mem *(*g)(int, size_t, unsigned, void *), void *u) { K.d = d; K.u = u; }
static void k_msg(cam *c, int32_t m) {}
static int k_mulai(cam *c) { jalan = 1; return pthread_create(&kt, 0, putar, 0); }
static void k_henti(cam *c) { jalan = 0; pthread_join(kt, 0); }
static int k_set(cam *c, const char *p) { say("tiruan: setelan %s", p); return 0; }
static char *k_get(cam *c) { return strdup("tiruan=1"); }
static void k_put(cam *c, char *p) { free(p); }
static void k_lepas(cam *c) {}
static int k_tutup(cam *c) { return 0; }
static cam_ops OPS = {.set_callbacks = k_cb, .enable_msg_type = k_msg, .start_preview = k_mulai, .stop_preview = k_henti,
                      .set_parameters = k_set, .get_parameters = k_get, .put_parameters = k_put, .release = k_lepas};
static cam CAM = {.close = k_tutup, .ops = &OPS};
static int m_cb(const mod_cb *c) { return 0; }
static int m_buka(void *m, const char *id, uint32_t v, cam **c) { *c = &CAM; return strcmp(id, "2"); }
__attribute__((visibility("default"))) cam_mod HMI = {.set_callbacks = m_cb, .open_legacy = m_buka};
