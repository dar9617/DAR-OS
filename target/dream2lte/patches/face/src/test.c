// SPDX-License-Identifier: GPL-3.0-or-later
// Drives Samsung's own FaceEngine (One UI 8) through libsecfr_engine.so against a made-up stock engine, on any Android device or
// emulator with the ROM's face libraries. It fails when the linker does not pick our functions or when a layout is wrong.
//   $CC -shared -fPIC -DSTOCK_ENGINE -o libsecfr_engs8p.so test.c        -> /vendor/lib64
//   $CC -o facetest test.c -ldl                                          -> /vendor/bin, then run it as root
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef uint8_t u8; typedef uint32_t u32; typedef uint64_t u64;
enum { CHALLENGE = 0x1122334455667788, AUTH = 0xabcdef };

#ifdef STOCK_ENGINE
#define E(name) __attribute__((visibility("default"))) int sec_fr_engine_##name
static int up, mode, faces, count;                           // mode 1 enrolling, 2 checking
E(init)(void) { assert(!up); up = 1; mode = faces = count = 0; return 0; }
E(deinit)(void) { assert(up); up = 0; return 0; }
E(pre_enroll)(u64 *c, u8 *b, u32 *n) { assert(*n == 0x400); *c = CHALLENGE; memset(b, 7, 300); *n = 300; return 0; }
E(init_enroll)(const u8 *hat, const u8 *b, u32 n, u32 gid, const char *path, u32 np)
{
    u64 c; memcpy(&c, hat + 1, 8);
    assert(up && !mode && c == CHALLENGE && n == 300 && b[299] == 7 && gid == 10 && np == strlen(path) && !strcmp(path, "/data/vendor_de/10/facedata"));
    mode = 1; return 0;
}
static void picture(const u8 *p, u32 w, u32 h, u32 rot, u32 fmt)
{
    assert(up && w == 640 && h == 480 && rot == 270 && !fmt);
    assert(p[0] == 1 && p[640 * 480 - 1] == 1 && p[640 * 480] == 3 && p[640 * 480 + 1] == 2 && p[640 * 480 * 3 / 2 - 1] == 2);   // Y, then V U V U ...
}
E(on_enroll_frame)(const u8 *p, u32 w, u32 h, u32 rot, u8 *t, u32 *nt, u32 *pct, u32 *end, u32 fmt)
{
    assert(mode == 1); picture(p, w, h, rot, fmt); *end = 0;
    if (count++ == 0) return 7;
    *pct = count > 2 ? 100 : 40; memset(t, 9, 5000); *nt = 5000; *end = *pct == 100; return 0;
}
E(enrolled)(u8 *sid, u32 *n, u64 *a) { assert(mode == 1 && count == 3); memset(sid, 5, 200); *n = 200; *a = AUTH; return 0; }
E(init_authenticate)(u32 gid, const char *path, u32 np, const u8 *c, u32 nc, u32 m)
{
    assert(up && !mode && gid == 10 && np == strlen(path) && !c && !nc && m == 10); mode = 2; return 0;
}
E(send_template)(const u8 *t, u32 n, u32 id) { assert(mode == 2 && n == 5000 && t[4999] == 9 && id == 1); faces++; return 0; }
E(on_authenticate_frame)(const u8 *p, u32 w, u32 h, u32 rot, u8 *t, u32 *nt, u32 *ok, u32 *end, u32 fmt)
{
    assert(mode == 2 && faces == 1); picture(p, w, h, rot, fmt);
    *ok = count++ == 2; *end = *ok || count == 4; if (*ok) { memset(t, 8, 6000); *nt = 6000; }
    return count == 1 ? 3 : 0;
}
E(authenticated)(u32 ok, u8 *hat, const u8 *sid, u32 n, u64 *a, u8 *w, u32 *nw, u32 *id)
{
    u64 op; memcpy(&op, hat + 1, 8);
    assert(ok == 1 && mode == 2 && op == 77 && hat[25] == 8 && n == 200 && sid[199] == 5);
    memset(hat + 37, 0xee, 32); *a = AUTH; w[0] = 1; *nw = 0; *id = 1; return 0;
}
E(get_auth_id)(const u8 *sid, u32 n, u64 *a) { assert(up && n == 200 && sid[0] == 5); *a = AUTH; return 0; }

#else
#include <dlfcn.h>
struct vec { u8 *b, *e, *cap; };
struct list { void *vt; void *items; size_t n; u32 flags; size_t size; };        // android::Vector
static void *lib;
#define F(name) ({ void *f_ = dlsym(lib, "_ZN7android10FaceEngine" name); if (!f_) { puts(name); abort(); } (int (*)())f_; })
#define OK(x) do { int r_ = (x); if (r_) { printf("line %d: %d\n", __LINE__, r_); exit(1); } } while (0)

int main(void)
{
    setvbuf(stdout, 0, _IONBF, 0);
    if (!(lib = dlopen("libFaceService.so", RTLD_NOW))) { puts(dlerror()); return 1; }
    static u8 y[640 * 480], uv[640 * 240];
    memset(y, 1, sizeof y);
    for (size_t i = 0; i < sizeof uv; i++) uv[i] = i & 1 ? 2 : 3;               // V first
    u8 info[0x90] = { 0 }, *infop = info;
    *(int *)(info + 0x18) = 640; *(int *)(info + 0x1c) = 480; *(int *)(info + 0x2c) = 270; *(int *)(info + 0x30) = sizeof y + sizeof uv;
    *(u8 **)(info + 0x48) = y; *(u8 **)(info + 0x50) = uv + 1; *(u8 **)(info + 0x58) = uv;
    *(int *)(info + 0x60) = sizeof y; *(int *)(info + 0x64) = *(int *)(info + 0x68) = sizeof uv - 1;
    struct list bufs = { 0, &infop, 1, 0, 8 };

    void *e = calloc(1, 0x400);
    F("C1Ev")(e); OK(F("4initEv")(e));
    u32 level = 0; OK(F("16getSecurityLevelERj")(e, &level)); assert(level == 2);
    OK(F("6loadTAEv")(e));
    u8 c[64] = { 0 };
    OK(F("17generateChallengeEjjR26sec_fr_generated_challenge")(e, 10, 4, c));
    assert(*(u32 *)c == 10 && *(u32 *)(c + 4) == 4 && *(u64 *)(c + 8) == CHALLENGE && *(u32 *)(c + 0x38) == 600000);

    u8 hat[72] = { 0 }; u64 v = CHALLENGE; memcpy(hat + 1, &v, 8); hat[37] = 1;
    const char *dir = "/data/vendor_de/10/facedata";
    struct { u64 cap, n; const char *p; } path = { 33, strlen(dir), dir };
    OK(F("13checkValidHATEPK15hw_auth_token_tR26sec_fr_generated_challenge")(e, hat, c));
    hat[1] ^= 1; assert(F("13checkValidHATEPK15hw_auth_token_tR26sec_fr_generated_challenge")(e, hat, c)); hat[1] ^= 1;
    OK(F("10initEnrollEPK15hw_auth_token_tjRKNSt3__112basic_stringIcNS4_11char_traitsIcEENS4_9allocatorIcEEEER26sec_fr_generated_challenge")(e, hat, 1, &path, c));
    u32 st = 0, wear = 0, pct = 0, ev = 0; struct vec dump = { 0 }, sid = { 0 }, face = { 0 };
    u32 want[3][2] = { { 2, 0 }, { 0, 40 }, { 0, 100 } };
    for (int i = 0; i < 3; i++) {
        OK(F("13onEnrollFrameERNS_6VectorIPKNS_7BufInfoEEEjRjS7_S7_RiRNSt3__16vectorIhNS9_9allocatorIhEEEE")(e, &bufs, 0, &st, &wear, &pct, &ev, &dump));
        printf("enroll: status %u, %u%%\n", st, pct); assert(st == want[i][0] && pct == want[i][1]);
    }
    u64 auth = 0;
    OK(F("10registeredERNSt3__16vectorIhNS1_9allocatorIhEEEERmS6_")(e, &sid, &auth, &face));
    assert(auth == AUTH && sid.e - sid.b == 200 && face.e - face.b == 5000);

    for (int round = 0; round < 2; round++) {                // the second time the match is not taken, and the session ends
        u8 up = 1; hat[1] = 77; memset(hat + 2, 0, 7);
        OK(F("12initTemplateERKNSt3__112basic_stringIcNS1_11char_traitsIcEENS1_9allocatorIcEEEERKNS1_6vectorIhNS5_IhEEEEjR15hw_auth_token_t")(e, &path, &sid, 10, hat));
        OK(F("12sendTemplateERKNSt3__16vectorIhNS1_9allocatorIhEEEEjRb")(e, &face, 1, &up)); assert(!up);
        struct vec none = { 0 };
        OK(F("8initAuthERKNSt3__16vectorIhNS1_9allocatorIhEEEEjS7_")(e, &none, 4, &none));
        u32 codes[4] = { 3, 10, 3000, 100 };
        for (int i = 0; i < 3 + round; i++) {
            OK(F("19onAuthenticateFrameERNS_6VectorIPKNS_7BufInfoEEEjRjS7_RiRNSt3__16vectorIhNS9_9allocatorIhEEEE")(e, &bufs, 0, &st, &wear, &ev, &dump));
            printf("check: status %u\n", st); assert(st == codes[i]);
        }
        u8 out[72] = { 0 }; u32 id = 0; struct vec w = { 0 }, newer = { 0 }; auth = 1;
        int r = F("6verifyER15hw_auth_token_tRmRNSt3__16vectorIhNS4_9allocatorIhEEEERj")(e, out, &auth, &w, &id);
        if (round) { assert(r && !auth && !id); break; }
        OK(r); assert(auth == AUTH && id == 1 && out[68] == 0xee && out[1] == 77);
        OK(F("14updateTemplateERNSt3__16vectorIhNS1_9allocatorIhEEEERj")(e, &newer, &id)); assert(id == 1 && newer.e - newer.b == 6000);
        OK(F("18getAuthenticatorIdERKNSt3__16vectorIhNS1_9allocatorIhEEEERm")(e, &sid, &auth)); assert(auth == AUTH);
    }
    *(int *)(info + 0x18) = 1280;                            // a picture of another size must never reach the stock engine
    assert(F("19onAuthenticateFrameERNS_6VectorIPKNS_7BufInfoEEEjRjS7_RiRNSt3__16vectorIhNS9_9allocatorIhEEEE")(e, &bufs, 0, &st, &wear, &ev, &dump));
    OK(F("8unloadTAEv")(e));
    puts("face test passed");
    return 0;
}
#endif
