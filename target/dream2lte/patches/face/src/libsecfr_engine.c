// SPDX-License-Identifier: GPL-3.0-or-later
// Face unlock on the Galaxy S8+.
//
// The One UI 8 face service (libFaceService.so) talks to the class android::KinibiEngine in libsecfr_engine.so, and that
// class wants a secure app that only newer phones have. The S8+ has its own secure app for faces, which only the stock
// phone's libsecfr_engine.so can talk to. This library sits between the two: it takes the name libsecfr_engine.so, so the
// linker finds the functions below before the ones in the One UI 8 engine (now libsecfr_engnew.so, still used for the rest),
// and passes every call on to the stock engine (libsecfr_engs8p.so).
//
// Nothing here runs in system_server: if it fails, face unlock fails and the PIN still works.
// FaceEngine calls these functions one at a time, under its own lock.
//
// (not here, because the S8+ has nothing to offer for them and the One UI 8 engine then answers "invalid state" by itself:
// getLibVersion, upgradeTemplate, updateAuthId)
//
// Build: CC=$NDK/aarch64-linux-android31-clang; $CC -shared -xc /dev/null -Wl,-soname,libsecfr_engnew.so -o /tmp/new.so
//        $CC -O2 -Wall -shared -fPIC -s -Wl,-soname,libsecfr_engine.so -Wl,-z,undefs -Wl,--no-as-needed
//            -o ../vendor/lib64/libsecfr_engine.so libsecfr_engine.c /tmp/new.so -llog -ldl
#include <dlfcn.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#ifndef TEST
#include <android/log.h>
#define LOG(...) __android_log_print(ANDROID_LOG_INFO, "sec_fr_s8p", __VA_ARGS__)
#endif
#define STOCK "/vendor/lib64/libsecfr_engs8p.so"

typedef uint8_t u8; typedef uint32_t u32; typedef uint64_t u64;
enum { W = 640, H = 480, FRAME = W * H * 3 / 2, TMPL = 0x80000, BLOB = 0x400 };
enum { E_STATE = -2, E_PARAM = -9, E_FAIL = -1 };
enum { S_NOT_DETECTED = 2, S_POSITION = 7, S_NO_MATCH = 10, S_STOP = 100, S_MATCH = 3000 };   // FaceRecognizer's status codes

struct vec { u8 *b, *e, *cap; };                             // std::vector<unsigned char>
struct str { union { u8 s[24]; struct { u64 cap, n; char *p; } l; }; };             // std::string, libc++
struct __attribute__((packed)) hat { u8 version; u64 challenge, user, auth; u32 type; u64 time; u8 hmac[32]; };
struct __attribute__((packed)) challenge { u32 user, sensor; u64 value; u8 more[40]; u32 ms; };
struct frame { int fd, w, h, a, b, rotation, format, size, off, c; u8 *y, *u, *v; int ny, nu, nv; u8 secure; u64 more[3]; };
struct frames { struct frame *b, *e, *cap; };
struct status { u32 match, progress, wearing, code, saved, rect[4]; };
_Static_assert(sizeof(struct hat) == 69 && sizeof(struct challenge) == 60 && sizeof(struct frame) == 0x68, "Samsung's layouts");
_Static_assert(__builtin_offsetof(struct frame, secure) == 0x4c, "Samsung's layouts");

void *_Znwm(size_t); void _ZdlPv(void *); void _ZdaPv(void *);
extern u32 level __asm__("_ZN7android10FaceEngine21mFeatureSecurityLevelE");
int nv21(void *, const struct frame *, u8 **) __asm__("_ZN7android12KinibiEngine20allocNV21FrameBufferERKNS_24sec_fr_engine_frame_infoEPPh");

// The stock engine. All of these return 0 when they worked.
static struct {
    int (*init)(void), (*deinit)(void), (*pre_enroll)(u64 *, u8 *, u32 *);
    int (*init_enroll)(const struct hat *, const u8 *, u32, u32, const char *, u32);
    int (*on_enroll_frame)(const u8 *, u32, u32, u32, u8 *, u32 *, u32 *, u32 *, u32);
    int (*enrolled)(u8 *, u32 *, u64 *);
    int (*init_authenticate)(u32, const char *, u32, const u8 *, u32, u32);
    int (*send_template)(const u8 *, u32, u32);
    int (*on_authenticate_frame)(const u8 *, u32, u32, u32, u8 *, u32 *, u32 *, u32 *, u32);
    int (*authenticated)(u32, struct hat *, const u8 *, u32, u64 *, u8 *, u32 *, u32 *);
    int (*get_auth_id)(const u8 *, u32, u64 *);
} s8;
static const char *const names[] = { "init", "deinit", "pre_enroll", "init_enroll", "on_enroll_frame", "enrolled",
    "init_authenticate", "send_template", "on_authenticate_frame", "authenticated", "get_auth_id" };
_Static_assert(sizeof s8 == sizeof names, "one name for each function");

static int open_, used;                                      // secure app loaded; it already ran an enrolment or a check
static struct { u64 value; u32 len; u8 blob[BLOB]; } given[4];     // challenges handed out, with the form the secure app wants back
static unsigned next;
static struct { char path[101]; u32 gid; struct hat hat; u8 sid[BLOB]; u32 nsid; int ready; } who;
static struct { u8 *b; u32 n, id; } saved[2];                // the enrolled faces, kept until the check starts
static unsigned nsaved;
static u8 tmpl[TMPL]; static u32 ntmpl, matched;             // the face as the secure app last returned it (encrypted by it)

static size_t len(const struct vec *v) { return (size_t)(v->e - v->b); }

static int assign(struct vec *v, const u8 *p, u32 n)
{
    u8 *b = _Znwm(n ? n : 1);
    memcpy(b, p, n);
    if (v->b) _ZdlPv(v->b);
    *v = (struct vec){ b, b + n, b + (n ? n : 1) };
    return 0;
}

static u32 path_of(const struct str *s, char out[101])
{
    int l = s->s[0] & 1;
    u64 n = l ? s->l.n : s->s[0] >> 1;
    if (!n || n > 100) return 0;                             // the stock engine takes at most 100 characters
    memcpy(out, l ? s->l.p : (const char *)s->s + 1, n);
    out[n] = 0;
    return (u32)n;
}

static int stock(void)
{
    static int state;                                        // 0 not tried, 1 loaded, -1 failed
    if (state) return state;
    state = -1;
    void *lib = dlopen(STOCK, RTLD_NOW | RTLD_LOCAL);
    if (!lib) { LOG("%s", dlerror()); return state; }
    for (size_t i = 0; i < sizeof names / sizeof *names; i++) {
        char name[64] = "sec_fr_engine_";
        if (!(((void **)&s8)[i] = dlsym(lib, strcat(name, names[i])))) { LOG("no %s", name); return state; }
    }
    return state = 1;
}

static int start(void)
{
    if (stock() < 0) return E_FAIL;
    if (open_) return 0;
    int r = s8.init();
    used = 0;
    open_ = !r;
    if (r) LOG("init %d", r);
    return r;
}

static void forget(void) { while (nsaved) { nsaved--; free(saved[nsaved].b); saved[nsaved].b = 0; } }

static int stop(void)
{
    forget();
    who.ready = 0;
    if (!open_) return 0;
    open_ = 0;
    return s8.deinit();
}

// The stock service opened the secure app anew for every enrolment and every check
static int fresh(void)
{
    if (!open_) return E_STATE;
    if (used) { open_ = 0; s8.deinit(); if (start()) return E_FAIL; }
    used = 1;
    ntmpl = matched = 0;
    return 0;
}

static u8 *frame_of(void *self, const struct frames *f, int *r)
{
    u8 *p = 0;
    *r = E_PARAM;
    if (f->b == f->e || f->b->secure || f->b->format) return 0;
    // The stock engine always reads a whole 640x480 picture
    if (f->b->w != W || f->b->h != H || f->b->ny != W * H || f->b->ny + f->b->nv + 1 != FRAME) {
        LOG("frame %dx%d, %d + %d bytes", f->b->w, f->b->h, f->b->ny, f->b->nv);
        return 0;
    }
    *r = nv21(self, f->b, &p);
    return *r ? 0 : p;
}

static u32 code_of(int r) { return r == S_POSITION ? S_NOT_DETECTED : (u32)r; }   // 7 needs the face's place, which the S8+ does not tell

#define KINIBI(name) __asm__("_ZN7android12KinibiEngine" name) __attribute__((visibility("default")))
#define VEC "NSt3__16vectorIhNS1_9allocatorIhEEEE"
#define STR "NSt3__112basic_stringIcNS1_11char_traitsIcEENS1_9allocatorIcEEEE"
#define FRAMES "NSt3__16vectorINS_24sec_fr_engine_frame_infoENS1_9allocatorIS3_EEEERNS_20sec_fr_engine_statusEPNS_23sec_fr_engine_dump_infoE"

int k_init(void *) KINIBI("4initEv");
int k_init(void *self) { (void)self; return start(); }

int k_deinit(void *, int) KINIBI("6deinitEi");
int k_deinit(void *self, int how) { (void)self; (void)how; return stop(); }

int k_deinit_l(void *, int) KINIBI("8deinit_lEb");
int k_deinit_l(void *self, int how) { (void)self; (void)how; return stop(); }

int k_library(void *) KINIBI("11initLibraryEv");
int k_library(void *self) { (void)self; return open_ ? 0 : E_STATE; }

int k_challenge(void *, u32, u32, struct challenge *) KINIBI("17generateChallengeEjjR26sec_fr_generated_challenge");
int k_challenge(void *self, u32 user, u32 sensor, struct challenge *c)
{
    (void)self;
    if (!open_) return E_STATE;
    unsigned i = next++ % 4;
    given[i].value = 0;
    given[i].len = BLOB;
    u64 value = 0;
    int r = s8.pre_enroll(&value, given[i].blob, &given[i].len);
    LOG("challenge %d, %u bytes", r, given[i].len);
    if (r) return r;
    if (!value || given[i].len > BLOB) return E_FAIL;
    given[i].value = value;
    *c = (struct challenge){ .user = user, .sensor = sensor, .value = value, .ms = 600000 };
    return 0;
}

// The secure app itself checks the signature of the token when an enrolment starts. This is only asked for "reset lockout" and
// "set feature", for which the stock app has no command, so here a token is known by the random number it was made for.
int k_check(void *, const struct hat *, const struct challenge *) KINIBI("8checkHatEPK15hw_auth_token_tRK26sec_fr_generated_challenge");
int k_check(void *self, const struct hat *h, const struct challenge *c)
{
    (void)self;
    static const u8 none[32];
    return h && h->challenge && h->challenge == c->value && memcmp(h->hmac, none, 32) ? 0 : E_PARAM;
}

int k_enroll(void *, const struct hat *, u32, const struct str *, const struct challenge *)
    KINIBI("10initEnrollEPK15hw_auth_token_tjRK" "NSt3__112basic_stringIcNS4_11char_traitsIcEENS4_9allocatorIcEEEERK26sec_fr_generated_challenge");
int k_enroll(void *self, const struct hat *h, u32 face, const struct str *path, const struct challenge *c)
{
    (void)self; (void)face;
    char p[101];
    u32 n = path_of(path, p);
    if (!h || !n) return E_PARAM;
    for (int i = 0; i < 4; i++) if (c->value && given[i].value == c->value) {
        int r = fresh();
        if (!r) r = s8.init_enroll(h, given[i].blob, given[i].len, c->user, p, n);
        LOG("enroll %d", r);
        return r;
    }
    return E_PARAM;
}

int k_enroll_frame(void *, const struct frames *, struct status *, void *) KINIBI("13onEnrollFrameERK" FRAMES);
int k_enroll_frame(void *self, const struct frames *f, struct status *s, void *dump)
{
    (void)dump;
    int r; u32 end = 0, n = 0;
    if (!open_ || !used) return E_STATE;
    u8 *p = frame_of(self, f, &r);
    if (!p) return r;
    s->progress = s->wearing = 0;
    r = s8.on_enroll_frame(p, W, H, (u32)f->b->rotation, tmpl, &n, &s->progress, &end, 0);
    _ZdaPv(p);
    ntmpl = n <= TMPL ? n : 0;
    LOG("enroll frame %d, %u%%, end %u", r, s->progress, end);
    if (r < 0 || (end == 1 && (r || s->progress != 100))) return r < 0 ? r : E_FAIL;     // the secure app gave up
    s->code = code_of(r);
    return 0;
}

int k_enrolled(void *, struct vec *, u64 *, struct vec *) KINIBI("8enrolledER" VEC "RmS6_");
int k_enrolled(void *self, struct vec *sid, u64 *auth, struct vec *face)
{
    (void)self;
    u8 b[BLOB]; u32 n = BLOB;
    if (!open_ || !ntmpl) return E_STATE;
    int r = s8.enrolled(b, &n, auth);
    LOG("enrolled %d, %u + %u bytes", r, n, ntmpl);
    if (r) return r;
    if (!n || n > BLOB) return E_FAIL;
    return assign(sid, b, n) | assign(face, tmpl, ntmpl);
}

// The new service names the user and sends the enrolled faces before the check starts, the stock engine wants them after it
int k_user(void *, const struct str *, const struct vec *, u32, struct hat *)
    KINIBI("12initTemplateERK" STR "RKNS1_6vectorIhNS5_IhEEEEjR15hw_auth_token_t");
int k_user(void *self, const struct str *path, const struct vec *sid, u32 gid, struct hat *h)
{
    (void)self;
    forget();
    who.ready = 0;
    if (!open_) return E_STATE;
    if (!path_of(path, who.path) || !len(sid) || len(sid) > BLOB) return E_PARAM;
    who.gid = gid;
    who.hat = *h;
    who.hat.type = 8;                                        // as the stock service filled it in
    who.nsid = (u32)len(sid);
    memcpy(who.sid, sid->b, who.nsid);
    who.ready = 1;
    return 0;
}

int k_send(void *, const struct vec *, u32, u8 *) KINIBI("12sendTemplateERK" VEC "jRb");
int k_send(void *self, const struct vec *face, u32 id, u8 *upgrade)
{
    (void)self;
    *upgrade = 0;
    if (!open_ || !who.ready || nsaved == 2) return E_STATE;
    if (!len(face) || len(face) > TMPL) return E_PARAM;
    if (!(saved[nsaved].b = malloc(len(face)))) return E_FAIL;
    memcpy(saved[nsaved].b, face->b, len(face));
    saved[nsaved].n = (u32)len(face);
    saved[nsaved++].id = id;
    return 0;
}

int k_auth(void *, const struct vec *, u32, const struct vec *) KINIBI("16initAuthenticateERK" VEC "jS7_");
int k_auth(void *self, const struct vec *c, u32 mode, const struct vec *extra)
{
    (void)self; (void)extra;
    if (!who.ready || !nsaved) return E_STATE;
    int r = fresh();
    // mode 4 = "open your eyes" is on; the stock app calls that 10, and 2 without it
    if (!r) r = s8.init_authenticate(who.gid, who.path, (u32)strlen(who.path), len(c) && len(c) <= 256 ? c->b : 0,
                                     len(c) <= 256 ? (u32)len(c) : 0, mode & 4 ? 10 : 2);
    for (unsigned i = 0; !r && i < nsaved; i++) r = s8.send_template(saved[i].b, saved[i].n, saved[i].id);
    LOG("check, mode %u, %u faces: %d", mode, nsaved, r);
    forget();
    return r;
}

int k_auth_frame(void *, const struct frames *, struct status *, void *) KINIBI("19onAuthenticateFrameERK" FRAMES);
int k_auth_frame(void *self, const struct frames *f, struct status *s, void *dump)
{
    (void)dump;
    int r; u32 end = 0, n = 0, ok = 0;
    if (!open_ || !used || !who.ready) return E_STATE;
    matched = 0;
    u8 *p = frame_of(self, f, &r);
    if (!p) return r;
    r = s8.on_authenticate_frame(p, W, H, (u32)f->b->rotation, tmpl, &n, &ok, &end, 0);
    _ZdaPv(p);
    ntmpl = n <= TMPL ? n : 0;
    LOG("frame %d, match %u, end %u", r, ok, end);
    if (r < 0) return r;
    s->wearing = 0;
    matched = !r && ok == 1;
    s->code = matched ? S_MATCH : end == 1 ? S_STOP : r ? code_of(r) : S_NO_MATCH;
    return 0;
}

int k_authed(void *, u32, struct hat *, u64 *, struct vec *, u32 *)
    KINIBI("13authenticatedEjP15hw_auth_token_tRmRNSt3__16vectorIhNS4_9allocatorIhEEEERj");
int k_authed(void *self, u32 what, struct hat *h, u64 *auth, struct vec *wrapped, u32 *id)
{
    (void)self; (void)what;
    u8 b[512] = { 0 }; u32 n = 0;
    *auth = 0;                                               // without it the service reports nothing
    if (!open_ || !who.ready || !matched) return E_STATE;    // only right after a frame that matched
    matched = 0;
    *h = who.hat;
    *id = 0;
    int r = s8.authenticated(1, h, who.sid, who.nsid, auth, b, &n, id);
    LOG("matched %d, face %u", r, *id);
    if (r) { *auth = 0; return r; }
    if (n && n <= sizeof b) assign(wrapped, b, n);
    matched = *id;
    return 0;
}

int k_update(void *, struct vec *, u32 *) KINIBI("14updateTemplateERNSt3__16vectorIhNS1_9allocatorIhEEEERj");
int k_update(void *self, struct vec *face, u32 *id)
{
    (void)self;
    if (!matched || !ntmpl) return E_STATE;                  // then the service keeps the face it has
    *id = matched;
    matched = 0;
    return assign(face, tmpl, ntmpl);
}

int k_auth_id(void *, const struct vec *, u64 *) KINIBI("9getAuthIdERK" VEC "Rm");
int k_auth_id(void *self, const struct vec *sid, u64 *auth)
{
    (void)self;
    if (!open_) return E_STATE;
    return len(sid) && len(sid) <= BLOB ? s8.get_auth_id(sid->b, (u32)len(sid), auth) : E_PARAM;
}

int k_level(void *, u32 *) KINIBI("16getSecurityLevelERj");
int k_level(void *self, u32 *out) { (void)self; *out = level; return 0; }

int k_param(void *, const struct vec *) KINIBI("8setParamERK" VEC);
int k_param(void *self, const struct vec *p) { (void)self; (void)p; return 0; }
