// SPDX-License-Identifier: GPL-3.0-or-later
// camera.universal8895.so (32-bit) for DAR OS: front door of the camera driver, with a lock shared with the iris service.
//
// All cameras of the S8+ share one chip, and the iris camera locks it into secure mode. Opened
// together, even for a few milliseconds, the kernel driver hangs and no camera gives a picture
// until the phone restarts. This module loads the original camera wrapper
// (camera.asli.universal8895.so) and adds one thing only: it waits for the iris scan to end before
// a camera opens, and holds the lock while it is open so that no iris scan can start.
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <sys/file.h>
#include <unistd.h>

#define KUNCI "/vendor/lib/hw/camera.universal8895.so"  // this very file; the iris service watches it and closes its camera as soon as it is opened

typedef struct dev { uint32_t tag, version; void *module; uintptr_t reserved[12]; int (*close)(struct dev *); } dev;
typedef struct mod mod;
typedef struct { int (*open)(const mod *, const char *, dev **); } metode;
struct mod { uint32_t tag; uint16_t mv, hv; const char *id, *name, *author; metode *m; void *dso; uintptr_t reserved[25]; void *lain[13]; };
_Static_assert(sizeof(mod) == 180 && sizeof(dev) == 64, "tata letak hardware.h, 32-bit");

__attribute__((visibility("default"))) mod HMI;
static mod *asli;

// The original close function and the lock's number are kept in spare fields of hw_device_t.
static int tutup(dev *d) {
  int (*c)(dev *) = (void *)d->reserved[10];
  int f = d->reserved[11], r = c(d);
  close(f);
  return r;
}
static int buka(const mod *m, const char *id, dev **d) {
  int a = open(KUNCI, O_RDONLY | O_CLOEXEC);
  int f = fcntl(a, F_DUPFD_CLOEXEC, 500);  // high number: released last when this process dies
  close(a);
  // Usually free at once; an iris scan needs about 0.1 s to close. After 1.5 s (iris service hangs)
  // report "in use": trying again is better than a camera that hangs.
  for (int i = 0; f >= 0 && flock(f, LOCK_SH | LOCK_NB); i++) {
    if (i == 300) { close(f); return -EBUSY; }
    usleep(5000);
  }
  int r = asli->m->open(asli, id, d);
  if (r || !*d || (*d)->close == tutup) { close(f); return r; }
  (*d)->reserved[10] = (uintptr_t)(*d)->close;
  (*d)->reserved[11] = f;
  (*d)->close = tutup;
  return 0;
}
static metode M = {buka};

__attribute__((constructor)) static void siap(void) {
  void *h = dlopen("/vendor/lib/hw/camera.asli.universal8895.so", RTLD_NOW);
  asli = h ? dlsym(h, "HMI") : 0;
  if (!asli) return;  // empty HMI: the camera provider reports a broken module
  HMI = *asli;
  HMI.m = &M;
}
