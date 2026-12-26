// SPDX-License-Identifier: GPL-3.0-or-later
#define _GNU_SOURCE
// daros_iris: iris service of the Galaxy S8+ for DAR OS (32-bit, vendor side). Its log messages are Indonesian, like the phone's owner.
//
// It opens the iris camera through the old camera driver (HAL1, camera 2). The pictures
// stay in secure memory that only Samsung's own iris trustlet (0x47) can read. This
// service hands the address of every picture to that trustlet and passes the answer on
// to the DAR OS iris app through a socket (uid system only).
//
// Completely idle when unused: camera and trustlet are opened when the screen turns on
// while the phone is locked, and closed again after 9 seconds at most, Samsung's own
// limit for the infrared light.
#include <android/log.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <malloc.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/inotify.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/system_properties.h>
#include <time.h>
#include <unistd.h>

#define DIR "/data/vendor/daros_iris"
#ifndef TIRUAN  // TIRUAN: test in the emulator with a made-up camera and trustlet (fake.c)
#define DRIVER "/vendor/lib/hw/camera.vendor.universal8895.so"
#define SENSOR "/sys/class/camera/secure/secure_sensorid"
#define SMEM "/dev/s5p-smem"
#define KUNCI "/vendor/lib/hw/camera.universal8895.so"  // same as in camera.c
#endif
static void say(const char *f, ...) {
  va_list a; va_start(a, f);
  __android_log_vprint(ANDROID_LOG_WARN, "daros_iris", f, a);  // W: persist.log.tag=W
  va_end(a);
}
static long ms(void) {
  struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t);
  return t.tv_sec * 1000L + t.tv_nsec / 1000000;
}
static int opt(const char *name, int def, int lo, int hi) {  // test knobs: debug.daros.iris.<name>
  char p[PROP_VALUE_MAX], k[96];
  snprintf(k, sizeof k, "debug.daros.iris.%s", name);
  if (__system_property_get(k, p) <= 0) return def;
  int v = atoi(p);
  return v < lo ? lo : v > hi ? hi : v;
}

// ---- trustlet (same order of calls as Samsung's libIrisTlc.so) ----
typedef struct { uint32_t session, device; } mc_session;
typedef struct { uint32_t sva, len; } mc_map;
int mcOpenDevice(uint32_t);
int mcCloseDevice(uint32_t);
int mcMallocWsm(uint32_t, uint32_t, uint32_t, uint8_t **, uint32_t);
int mcFreeWsm(uint32_t, uint8_t *);
int mcOpenSession(mc_session *, const uint8_t *, uint8_t *, uint32_t);
int mcCloseSession(mc_session *);
int mcMap(mc_session *, void *, uint32_t, mc_map *);
int mcUnmap(mc_session *, void *, mc_map *);
int mcNotify(mc_session *);
int mcWaitNotification(mc_session *, int32_t);
int mcGetSessionErrorCode(mc_session *, int32_t *);

static const uint8_t U_DRV[16] = {255, 255, 255, 255, 0xd0, [15] = 0x1a};
static const uint8_t U_TA[16] = {255, 255, 255, 255, [15] = 0x47};
enum { BUF = 0xaf000, TMPL_MAX = 0x80000 - 5 };
static mc_session s_drv, s_ta;
static uint8_t *t_drv, *t_ta, *in, *out;
static mc_map m_in, m_out;

static uint32_t rd(const uint8_t *p) { uint32_t v; memcpy(&v, p, 4); return v; }
static void wr(uint8_t *p, uint32_t v) { memcpy(p, &v, 4); }
static void wr8(uint8_t *p, uint64_t v) { memcpy(p, &v, 8); }

enum { C_PREVIEW = 2, C_INIT = 6, C_ENROLL, C_ENROLL_FRAME, C_POST_ENROLL, C_AUTH, C_AUTH_FRAME = 12 };
static int perintah(uint32_t cmd) {  // 0 = answered; the result is at out+4
  wr(in, cmd); wr(t_ta, cmd); wr8(t_ta + 4, m_in.sva); wr(t_ta + 0x14, 0); wr8(t_ta + 0x18, m_out.sva);
  int r = mcNotify(&s_ta);
  if (r) { say("mcNotify(%u) gagal: 0x%x", cmd, r); return -1; }
  if ((r = mcWaitNotification(&s_ta, 5000))) {
    int32_t e = 0; mcGetSessionErrorCode(&s_ta, &e);
    say("perintah %u tidak dijawab: 0x%x (kode sesi 0x%x)", cmd, r, e); return -1;
  }
  r = rd(t_ta + 0x20);
  if (rd(t_ta + 0x14) != cmd || r) {
    say("jawaban perintah %u aneh: %u, kode %d", cmd, rd(t_ta + 0x14), r); return r ? r : -1;
  }
  return 0;
}
static void tee_close(void) {
  if (m_in.sva) mcUnmap(&s_ta, in, &m_in);
  if (m_out.sva) mcUnmap(&s_ta, out, &m_out);
  if (s_ta.session) mcCloseSession(&s_ta);
  if (s_drv.session) mcCloseSession(&s_drv);
  if (t_ta) mcFreeWsm(0, t_ta);
  if (t_drv) mcFreeWsm(0, t_drv);
  mcCloseDevice(0);
  memset(&s_ta, 0, sizeof s_ta); memset(&s_drv, 0, sizeof s_drv);
  memset(&m_in, 0, sizeof m_in); memset(&m_out, 0, sizeof m_out);
  t_ta = t_drv = 0;
}
static int tee_open(void) {
  int r;
  if ((r = mcOpenDevice(0))) { say("mcOpenDevice: 0x%x", r); return -1; }
  if ((r = mcMallocWsm(0, 0, 0x24, &t_ta, 0)) || (r = mcMallocWsm(0, 0, 0x24, &t_drv, 0))) { say("mcMallocWsm: 0x%x", r); return -1; }
  if ((r = mcOpenSession(&s_drv, U_DRV, t_drv, 0x24))) { say("sesi penggerak aman: 0x%x", r); return -1; }
  if ((r = mcOpenSession(&s_ta, U_TA, t_ta, 0x24))) { say("sesi aplikasi iris: 0x%x", r); return -1; }
  if ((r = mcMap(&s_ta, in, BUF, &m_in)) || (r = mcMap(&s_ta, out, BUF, &m_out))) { say("mcMap: 0x%x", r); return -1; }
  // InitLib: libIrisTlc's own values; the S8+ camera is not tilted (0); pictures of 1920x1920
  static const uint32_t init[] = {0, 330, 20, 100, 0, 10, 1, 1, 0, 0, 1, 330, 160, 333, 1000, 10, 0, 1920, 1920};
  memset(in, 0, 0x50); wr(out + 4, 1); memcpy(in + 4, init, sizeof init);
  if (perintah(C_INIT)) return -1;
  if ((r = rd(out + 4))) say("aplikasi iris menolak mulai: %d", r);
  return r ? -1 : 0;
}

// ---- camera (HAL1) ----
typedef struct mem { void *data; size_t size; void *handle; void (*release)(struct mem *); } mem;
struct cam;
typedef struct {
  int (*set_preview_window)(struct cam *, void *);
  void (*set_callbacks)(struct cam *, void (*)(int32_t, int32_t, int32_t, void *),
                        void (*)(int32_t, const mem *, unsigned, void *, void *),
                        void (*)(int64_t, int32_t, const mem *, unsigned, void *),
                        mem *(*)(int, size_t, unsigned, void *), void *);
  void (*enable_msg_type)(struct cam *, int32_t);
  void (*disable_msg_type)(struct cam *, int32_t);
  int (*msg_type_enabled)(struct cam *, int32_t);
  int (*start_preview)(struct cam *);
  void (*stop_preview)(struct cam *);
  void *lain[10];  // preview_enabled .. cancel_picture
  int (*set_parameters)(struct cam *, const char *);
  char *(*get_parameters)(struct cam *);
  void (*put_parameters)(struct cam *, char *);
  int (*send_command)(struct cam *, int32_t, int32_t, int32_t);
  void (*release)(struct cam *);
  int (*dump)(struct cam *, int);
} cam_ops;
typedef struct cam { uint32_t tag, version; void *module; uint32_t reserved[12]; int (*close)(struct cam *); cam_ops *ops; void *priv; } cam;
typedef struct { void (*device)(const void *, int, int); void (*torch)(const void *, const char *, int); } mod_cb;
typedef struct {
  uint32_t tag; uint16_t mv, hv; const char *id, *name, *author; void *methods, *dso; uint32_t reserved[25];
  int (*count)(void); int (*info)(int, void *); int (*set_callbacks)(const mod_cb *); void (*tags)(void *);
  int (*open_legacy)(void *, const char *, uint32_t, cam **);
} cam_mod;
_Static_assert(sizeof(void *) == 8 || (__builtin_offsetof(cam_mod, open_legacy) == 0x90 && __builtin_offsetof(cam, priv) == 0x44), "tata letak");

static cam_mod *mod;
static cam *kam;
static char dasar[8192];  // the iris camera's own settings, read once

// Exposure the trustlet asks for: shutter, gain, pulse width, pulse delay, light current.
// The upper limits of the light are Samsung's own (eye safety): never raise them.
static const int C_LO[5] = {1, 1, 0, 0, 1}, C_HI[5] = {332, 160, 240, 1000, 5}, C_AWAL[5] = {332, 20, 240, 0, 5};
static int cahaya[5] = {332, 20, 240, 0, 5}, cahaya_cocok[5] = {332, 20, 240, 0, 5};
static volatile int cahaya_baru;
static void pasang_cahaya(void) {
  static char p[sizeof dasar + 128];
  cahaya_baru = 0;
  snprintf(p, sizeof p, "%s;shutterspeed=%d;gain=%d;pulse-width=%d;pulse-delay=%d;dac=%d", dasar,
           cahaya[0], cahaya[1], cahaya[2], cahaya[3], cahaya[4]);
  int r = kam->ops->set_parameters(kam, p);
  if (r) say("setelan cahaya ditolak: %d", r);
}

// ---- state ----
enum { DIAM, KENALI, DAFTAR };
static volatile int mode, siap, selesai;  // siap: the trustlet can take pictures
static volatile char sebab;               // why the scan ended (set by the picture thread)
static int klien = -1, pipa[2], smem = -1, laju = -1, armed, layar, gagal, lompat, intip;
// All cameras share one chip and the iris camera locks it into secure mode: opened together, the kernel
// driver hangs until the phone restarts. A file lock shared with the camera driver (camera.c) prevents it.
static int kunci = -1, pantau = -1, tunda;  // tunda: camera still in use, try again in a moment
static long t_mulai, t_layar, t_gambar1;
static volatile long t_mata, batas;
static int n_gambar;
static uint8_t tiket[69 + 8];  // PIN ticket of the gatekeeper + challenge
static uint8_t *tmpl; static uint32_t tmpl_len;
static char jejak[1000]; static int jejak_len;  // state of every picture, logged at the end

static void bangunkan(char c) { while (write(pipa[1], &c, 1) < 0 && errno == EINTR) {} }
static void kirim(char jenis, const void *d, int n) {  // one message = one packet
  static pthread_mutex_t L = PTHREAD_MUTEX_INITIALIZER;
  static uint8_t b[4 + 135 * 240];
  pthread_mutex_lock(&L);
  if (klien >= 0) {
    wr(b, jenis); if (n) memcpy(b + 4, d, n);
    send(klien, b, 4 + n, MSG_DONTWAIT | MSG_NOSIGNAL);
  }
  pthread_mutex_unlock(&L);
}
static void kirim_i(char jenis, int v) { kirim(jenis, &v, 4); }

static int tulis(const char *a, const void *d, size_t n) {  // complete or not at all
  char b[100]; snprintf(b, sizeof b, "%s~", a);
  int f = open(b, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
  int ok = f >= 0 && write(f, d, n) == (ssize_t)n && !fsync(f);
  if (f >= 0) close(f);
  ok = ok && !rename(b, a);
  if (!ok) say("tulis %s: %s", a, strerror(errno));
  return ok ? 0 : -1;
}
static int baca(const char *a, void *d, size_t n) {
  int f = open(a, O_RDONLY | O_CLOEXEC);
  if (f < 0) return 0;
  ssize_t k = read(f, d, n);
  close(f);
  return k > 0 ? k : 0;
}
// Counts failures in a row: goes up before the camera opens, back to zero after a clean end.
// When phone or service died in the middle of a scan three times, the service refuses to work.
static void hitung_gagal(int n) {
  int f = open(DIR "/gagal", O_WRONLY | O_CREAT | O_CLOEXEC, 0600);
  if (f < 0) return;
  char c = '0' + n;
  if (pwrite(f, &c, 1, 0) == 1 && n) fdatasync(f);
  close(f);
}

static uint64_t phys(int fd) {  // address of the picture in secure memory
  struct { int32_t fd, pad; uint64_t pa; } q = {fd, 0, 0};
  if (ioctl(smem, 0xc0105308, &q)) { say("alamat gambar: %s", strerror(errno)); return 0; }
  return q.pa;
}
static void usai(char s) {  // from any thread; the main thread closes the camera
  if (!__sync_bool_compare_and_swap(&selesai, 0, 1)) return;
  sebab = s; bangunkan('!');
}

static long t_muat;
static int muat(void) {  // load the stored irises into the trustlet = a fresh attempt
  t_muat = ms();
  // The trustlet wants a list of templates, but gives a bare one: in front go the number 1 and the length (big-endian).
  in[8] = 1; wr(in + 9, __builtin_bswap32(tmpl_len));
  memcpy(in + 13, tmpl, tmpl_len); wr(in + 4, tmpl_len + 5); memset(in + 0x80008, 0, 0x138);
  wr(in + 0x8013c, strlen(strcpy((char *)in + 0x800d8, DIR)));
  int r = perintah(C_AUTH);
  return r ? r : (int)rd(out + 4);
}
static void *buka_aman(void *x) {
  long t0 = ms();
  hitung_gagal(gagal + 1);
  long t1 = ms();
  int r = tee_open();
  long t2 = ms();
  if (!r && mode == KENALI) r = muat();
  else if (!r) {
    memset(in, 0, 0xb9); memcpy(in + 4, tiket, sizeof tiket);
    wr(in + 0xb5, strlen(strcpy((char *)in + 0x51, DIR)));
    if (!(r = perintah(C_ENROLL))) r = rd(out + 4);
    memset(tiket, 0, sizeof tiket);
  }
  say("aplikasi keamanan: tanda %ld, buka %ld, siapkan %ld ms, hasil %d", t1 - t0, t2 - t1, ms() - t2, r);
  if (r) { kirim_i('E', r); usai('E'); } else siap = 1;
  return 0;
}

static void ikuti_cahaya(const uint8_t *p) {
  for (int i = 0; i < 5; i++) {
    int v = rd(p + 4 * i);
    if (v == -1) continue;
    v = v < C_LO[i] ? C_LO[i] : v > C_HI[i] ? C_HI[i] : v;
    if (v != cahaya[i]) { cahaya[i] = v; cahaya_baru = 1; }
  }
  if (cahaya_baru) bangunkan('!');  // applied by the main thread, so that the picture thread never waits
}
static void gambar(int fd) {
  n_gambar++;
  if (!t_gambar1) t_gambar1 = ms();
  if (!siap || selesai) return;
  if (lompat) { lompat = 0; return; }  // do not pile up when the last picture took long
  long t0 = ms();
  uint64_t pa = phys(fd);
  if (!pa) return;
  if (mode == DAFTAR || intip) {
    memset(in, 0, 0x28);
    wr(in + 4, 1920); wr(in + 8, 1920); wr(in + 0x10, 270); wr(in + 0x14, 135); wr(in + 0x18, 240); wr8(in + 0x1c, pa);
    if (perintah(C_PREVIEW)) { usai('E'); return; }
    if (!rd(out + 4)) kirim('P', out + 8, 135 * 240);
  }
  int st, r;
  // The engine rarely recovers once its exposure has drifted: start afresh every 3.5 seconds.
  if (mode == KENALI && t0 - t_muat >= opt("segar", 3500, 50, 9000)) {
    if ((r = muat())) { kirim_i('E', r); usai('E'); return; }
    memcpy(cahaya, C_AWAL, sizeof cahaya); cahaya_baru = 1;
  }
  memset(in, 0, 0x20);
  if (mode == KENALI) {
    wr(in + 4, 1920); wr(in + 8, 1920); wr(in + 0xc, 270); wr8(in + 0x14, pa);
    if (perintah(C_AUTH_FRAME)) { usai('E'); return; }
    r = rd(out + 4); st = rd(out + 8);
    if (st == 0) {
      kirim_i('M', ms() - t_layar);
      memcpy(cahaya_cocok, cahaya, sizeof cahaya);
      uint32_t n = rd(out + 0x80058);
      if (rd(out + 0x8005c) && n && n <= TMPL_MAX) { memcpy(tmpl, out + 0x58, n); tmpl_len = n; tulis(DIR "/0tmpl.dat", tmpl, n); }
    } else {
      ikuti_cahaya(out + 0x44);
      int h[15] = {st}; memcpy(h + 1, out + 0xc, 56); kirim('S', h, sizeof h);
    }
  } else {
    wr(in + 4, 1920); wr(in + 8, 1920); wr(in + 0xc, 270); wr8(in + 0x18, pa);
    if (perintah(C_ENROLL_FRAME)) { usai('E'); return; }
    r = rd(out + 4); st = rd(out + 0x8000c);
    static int maju;
    int h[16] = {st, rd(out + 0x80014)}; memcpy(h + 2, out + 0x80018, 56); kirim('G', h, sizeof h);
    if (h[1] != maju) { maju = h[1]; long a = ms() + 9000, z = t_mulai + 30000; batas = a < z ? a : z; }
    uint32_t n = rd(out + 0x80008);
    if (st == 0 && n && n <= TMPL_MAX) {
      memcpy(tmpl, out + 8, n); tmpl_len = n;
      memcpy(cahaya_cocok, cahaya, sizeof cahaya);
      r = tulis(DIR "/0tmpl.dat", tmpl, n);
      perintah(C_POST_ENROLL);
      kirim_i('F', r);
    } else ikuti_cahaya(out + 0x80050);
  }
  long t1 = ms();
  if (st != 3 && st != 8) t_mata = t1;  // 3 and 8: no eyes seen yet
  lompat = t1 - t0 >= 66;
  if (jejak_len < (int)sizeof jejak - 24) jejak_len += snprintf(jejak + jejak_len, 24, r ? " %d/%ld(%d)" : " %d/%ld", st, t1 - t0, r);
  if (st == 0) usai('M');
  else if (st < 0) { kirim_i('E', st); usai('E'); }
}
static void on_notify(int32_t m, int32_t a, int32_t b, void *u) {
  say("pesan kamera 0x%x %d %d", m, a, b);
  if (m == 1) usai('E');  // CAMERA_MSG_ERROR
}
static void on_data(int32_t m, const mem *d, unsigned i, void *meta, void *u) {
  const int *p = d ? d->data : 0;
  if (m == 0x10000 && p && p[0] == 0x00fd42fd) gambar(p[1]);
}
static void on_ts(int64_t t, int32_t m, const mem *d, unsigned i, void *u) {}
static void mem_free(mem *m) { free(m->data); free(m); }
static mem *get_mem(int fd, size_t size, unsigned num, void *u) {
  mem *m = calloc(1, sizeof *m);
  m->size = size * num; m->data = calloc(1, m->size); m->handle = m; m->release = mem_free;
  return m;
}
static void nd(const void *c, int a, int b) {}
static void nt(const void *c, const char *a, int b) {}
static const mod_cb MCB = {nd, nt};

static int kamera_buka(void) {
  if (mod->open_legacy(mod, "2", 0x100, &kam) || !kam) { kam = 0; return -1; }
  kam->ops->set_callbacks(kam, on_notify, on_data, on_ts, get_mem, 0);
  if (!dasar[0]) {
    char *p = kam->ops->get_parameters(kam);
    if (p) { snprintf(dasar, sizeof dasar, "%s", p); kam->ops->put_parameters(kam, p); }
  }
  pasang_cahaya();
  kam->ops->enable_msg_type(kam, 0x10000);
  return kam->ops->start_preview(kam);
}

// The trustlet runs on the little cores (0-3) only. Ask for their full speed while scanning;
// the request ends by itself when the file is closed or the service dies.
static void percepat(int ya) {
  if (laju >= 0) close(laju);
  laju = ya ? open("/dev/cluster0_freq_min", O_WRONLY | O_CLOEXEC) : -1;
  int khz = opt("khz", 1690000, 0, 1690000);
  if (laju >= 0 && write(laju, &khz, sizeof khz) != sizeof khz) say("kecepatan inti: %s", strerror(errno));
}

static pthread_t utas_aman;
static void berhenti(char s) {
  long t0 = ms();
  selesai = 1;
  if (kam) { kam->ops->stop_preview(kam); kam->ops->release(kam); kam->close(kam); kam = 0; }
  flock(kunci, LOCK_UN);
  long t1 = ms();
  pthread_join(utas_aman, 0);
  tee_close();
  hitung_gagal(gagal = 0);
  if (smem >= 0) close(smem);
  smem = -1; percepat(0);
  say("%s: %c, gambar pertama %ld ms, lama %ld ms, %d gambar, tutup %ld + %ld ms, cahaya %d/%d/%d/%d/%d, jejak%s",
      mode == KENALI ? "kenali" : "daftar", s, t_gambar1 ? t_gambar1 - t_mulai : -1, t0 - t_mulai, n_gambar,
      t1 - t0, ms() - t1, cahaya[0], cahaya[1], cahaya[2], cahaya[3], cahaya[4], jejak);
  mode = DIAM; intip = 0;
  alarm(0);
  kirim_i('H', s);
}
static void mulai(int m) {
  if (mode) return;
#ifndef UJI
  if (m == KENALI && !tmpl_len) return;
#endif
  if (gagal >= 3) { kirim_i('H', 'X'); return; }
  if (flock(kunci, LOCK_EX | LOCK_NB)) {
    if (!tunda) kirim_i('H', 'K');
    tunda = 1; return;
  }
  tunda = 0;
  alarm(m == KENALI ? 20 : 60);  // if anything hangs, the service dies and the kernel closes the camera
  mode = m; siap = selesai = lompat = n_gambar = jejak_len = 0; jejak[0] = sebab = 0; t_gambar1 = 0;
  t_mulai = t_mata = ms();
  batas = t_mulai + 9000;
  memcpy(cahaya, m == KENALI ? cahaya_cocok : C_AWAL, sizeof cahaya);
  smem = open(SMEM, O_RDONLY | O_CLOEXEC); percepat(1);
  pthread_create(&utas_aman, 0, buka_aman, 0);
  kirim_i('B', m);
  int r = kamera_buka();
  if (r) { say("kamera iris gagal dibuka: %d", r); kirim_i('E', -1000); usai('E'); }
}

static int coba(void) {  // locked and the screen has just turned on: scan
  if (!armed || !layar || !t_layar || ms() - t_layar > 5000) return 0;
  mulai(KENALI);
  return 1;
}

static void baca_layar(void *c, const char *n, const char *v, uint32_t s) { *(int *)c = atoi(v) == 2; }
static void *utas_layar(void *x) {
  const prop_info *p; uint32_t s = 0; int lalu = -1, kini = 0;
  while (!(p = __system_property_find("debug.tracing.screen_state"))) sleep(1);
  for (;;) {
    __system_property_wait(p, s, &s, 0);  // returns at once the first time
    __system_property_read_callback(p, baca_layar, &kini);
    // 'n': the screen was already on when the service started. Do not scan, so that a service that
    // keeps dying does not use up its three attempts in one single wake-up.
    if (kini != lalu) { bangunkan(!kini ? 'F' : lalu < 0 ? 'n' : 'N'); lalu = kini; }
  }
}

static void perintah_klien(const uint8_t *b, int n) {
  switch (b[0]) {
    case 'A':  // locked: scan whenever the screen turns on
      armed = 1; coba();
      break;
    case 'D': armed = 0; if (mode == KENALI) berhenti('D'); break;
    case 'S': t_mata = ms(); if (layar) mulai(KENALI); break;  // scan now, or keep looking for eyes a little longer
    case 'C': if (mode) berhenti('C'); break;
    case 'I': if (mode == KENALI) intip = n > 1 && b[1]; break;  // preview pictures
    case 'E':                                            // enrol: ticket 69 + challenge 8
      if (n != 1 + (int)sizeof tiket) break;
      if (mode) berhenti('C');
      memcpy(tiket, b + 1, sizeof tiket);
      mulai(DAFTAR);
      break;
    case 'R': if (mode) berhenti('C'); unlink(DIR "/0tmpl.dat"); tmpl_len = 0; break;
    case 'X': hitung_gagal(gagal = 0); break;
  }
  int q[2] = {tmpl_len > 0, gagal};
  if (b[0] == 'Q' || b[0] == 'R' || b[0] == 'X') kirim('Q', q, sizeof q);
}

static void waktu_habis(int s) { _exit(9); }

int main(void) {
  signal(SIGALRM, waktu_habis);
  signal(SIGPIPE, SIG_IGN);
  char id[8] = "", g = '0';
  baca(SENSOR, id, 7);
  if (atoi(id) != 254) { say("bukan sensor iris yang dikenal: %s", id); return 7; }
  char *e = getenv("ANDROID_SOCKET_daros_iris");
  int soket = e ? atoi(e) : -1;
  if (soket < 0 || listen(soket, 1) || pipe2(pipa, O_CLOEXEC | O_NONBLOCK)) { say("soket: %s", strerror(errno)); return 8; }
  int f = open(KUNCI, O_RDONLY | O_CLOEXEC);
  kunci = fcntl(f, F_DUPFD_CLOEXEC, 500);  // high number: released after the camera when this service dies
  close(f);
  pantau = inotify_init1(IN_CLOEXEC | IN_NONBLOCK);
  if (kunci < 0 || inotify_add_watch(pantau, KUNCI, IN_OPEN) < 0) { say("kunci kamera: %s", strerror(errno)); return 10; }
  void *h = dlopen(DRIVER, RTLD_NOW);
  mod = h ? dlsym(h, "HMI") : 0;
  if (!mod || !mod->open_legacy) { say("driver kamera: %s", h ? "tanpa pintu lama" : dlerror()); return 3; }
  mod->set_callbacks(&MCB);
  in = memalign(4096, BUF); out = memalign(4096, BUF); tmpl = malloc(TMPL_MAX);
  if (!in || !out || !tmpl) return 4;
  tmpl_len = baca(DIR "/0tmpl.dat", tmpl, TMPL_MAX);
  baca(DIR "/gagal", &g, 1);
  gagal = g >= '0' && g <= '9' ? g - '0' : 0;
  say("siap: iris terdaftar %u byte, gagal beruntun %d", tmpl_len, gagal);
  pthread_t t; pthread_create(&t, 0, utas_layar, 0);

  for (;;) {
    struct pollfd p[3] = {{pipa[0], POLLIN, 0}, {klien < 0 ? soket : klien, POLLIN, 0}, {pantau, POLLIN, 0}};
    int k = poll(p, 3, mode || tunda ? 100 : -1);
    if (k > 0 && p[2].revents) {  // another app opens a camera and waits for the lock: give way
      char b[512];
      while (read(pantau, b, sizeof b) > 0) {}
      if (mode) berhenti('K');
    }
    if (k > 0 && p[0].revents) {
      char c;
      while (read(pipa[0], &c, 1) == 1) {
        if (c == 'N') { layar = 1; t_layar = ms(); coba(); }
        else if (c == 'n') layar = 1;
        else if (c == 'F') { layar = 0; if (mode) berhenti('F'); }
      }
    }
    if (k > 0 && p[1].revents) {
      if (klien < 0) {
        struct ucred u = {0}; socklen_t l = sizeof u;
        int c = accept4(soket, 0, 0, SOCK_CLOEXEC);
        if (c >= 0 && (getsockopt(c, SOL_SOCKET, SO_PEERCRED, &u, &l) || u.uid != 1000)) { close(c); c = -1; }
        klien = c;
      } else {
        uint8_t b[128];
        ssize_t n = recv(klien, b, sizeof b, 0);
        if (n > 0) perintah_klien(b, n);
        else { armed = 0; if (mode) berhenti('C'); close(klien); klien = -1; }
      }
    }
    if (!mode) { if (tunda && !coba()) tunda = 0; continue; }
    long now = ms();
    if (sebab) berhenti(sebab);
    else if (now >= batas) berhenti('T');
    else if (mode == KENALI && now - t_mata > opt("tanpa_mata", 5000, 500, 9000)) berhenti('N');
    else if (cahaya_baru && kam) pasang_cahaya();
  }
}
