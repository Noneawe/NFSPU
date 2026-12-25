/* Native versions of two hot guest functions.  tools/lift.py renames the lifted
 * ones to *_lifted; the wrappers here choose.
 * NFS_NATIVE: 0 (default) lifted code, 1 native, 2 run both, compare the bits
 * and print the time each takes.
 * Both keep the original order of the float operations, so results are equal. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "recomp_types.h"

void sub_0053A6C0_lifted(void);
void sub_00539F50_lifted(void);
void sub_005376C0_lifted(void);
void sub_005392D0_lifted(void);
void sub_005391B0_lifted(void);
int nfs_wide(void);                      /* thrash.c */

static int g_mode;
__attribute__((constructor)) static void native_init(void) {
    const char *e = getenv("NFS_NATIVE");
    g_mode = e ? atoi(e) : 0;
    if (g_mode) fprintf(stderr, "[native] mode %d\n", g_mode);
}

/* the x87 stack as the generated code of the same build keeps it */
#ifdef RECOMP_X87_RING
#define PUSH_ST0(v) fp_push_ring((v), 0)
#define ST0 g_stp[0]
#else
#define PUSH_ST0(v) fp_push_impl(g_st, &g_fp_top, (v))
#define ST0 g_st[0]
#endif

#define GF(va) ((float *)ADDR((uint32_t)(va)))

/* determinant of the n x n matrix in the upper left of a 4-wide one, by the
 * first row, the sum kept in a float as the game keeps it */
static float det(const float *m, int n) {
    if (n == 1) return m[0];
    float sum = 0.0f, sign = 1.0f, minor[16];
    for (int k = 0; k < n; k++, sign = -sign) {
        for (int i = 1; i < n; i++)
            for (int j = 0, c = 0; j < n; j++)
                if (j != k) memcpy(&minor[(i - 1) * 4 + c++], &m[i * 4 + j], 4);
        sum = (float)((double)det(minor, n - 1) * m[k] * sign + sum);
    }
    return sum;
}

/* count vectors of 4 floats times the 4x4 matrix; strides in bytes */
static void transform(const float *m, uint32_t count, uint32_t src, uint32_t ss, uint32_t dst, uint32_t ds) {
    if (!ss) ss = 16;
    if (!ds) ds = 16;
    int in_place = src == dst;
#define P(a, b) ((double)v[a] * m[b])
    for (; count; count--, src += ss, dst += ds) {
        const float *v = GF(src);
        float *o = GF(dst);
        if (in_place) {
            float x = (float)(P(3, 12) + P(0, 0) + P(1, 4) + P(2, 8));
            float y = (float)(P(3, 13) + P(2, 9) + P(0, 1) + P(1, 5));
            float z = (float)(P(1, 6) + P(3, 14) + P(2, 10) + P(0, 2));
            float w = (float)(P(2, 11) + P(0, 3) + P(3, 15) + P(1, 7));
            o[0] = x, o[1] = y, o[2] = z, o[3] = w;
        } else {
            o[0] = (float)(P(0, 0) + P(1, 4) + P(2, 8) + P(3, 12));
            o[1] = (float)(P(2, 9) + P(0, 1) + P(1, 5) + P(3, 13));
            o[2] = (float)(P(3, 14) + P(0, 2) + P(2, 10) + P(1, 6));
            o[3] = (float)(P(3, 15) + P(1, 7) + P(2, 11) + P(0, 3));
        }
    }
#undef P
}

/* check mode: totals, printed now and then */
static struct { uint64_t calls, bad, ns_lifted, ns_native; } g_st_[2];
static __thread int t_checking;
static uint64_t ns(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000000000u + (uint64_t)t.tv_nsec;
}
static void tally(int i, int bad, uint64_t lifted, uint64_t native) {
    g_st_[i].calls++, g_st_[i].bad += bad, g_st_[i].ns_lifted += lifted, g_st_[i].ns_native += native;
    if (g_st_[i].calls % 100000 == 0)
        fprintf(stderr, "[native] %s: %llu calls, %llu differ, lifted %llu ns, native %llu ns a call\n",
                i ? "transform" : "det", (unsigned long long)g_st_[i].calls, (unsigned long long)g_st_[i].bad,
                (unsigned long long)(g_st_[i].ns_lifted / g_st_[i].calls),
                (unsigned long long)(g_st_[i].ns_native / g_st_[i].calls));
}

/* float det(float *m, int n): cdecl, result in st0 */
void sub_0053A6C0(void) {
    if (!g_mode || t_checking) { sub_0053A6C0_lifted(); return; }
    const float *m = GF(MEM32(g_esp + 4));
    int n = (int)MEM32(g_esp + 8);
    if (g_mode == 1) {
        float r = det(m, n);
        PUSH_ST0(r);
        g_esp += 4;
        return;
    }
    uint64_t t0 = ns();
    float r = det(m, n);
    uint64_t t1 = ns();
    t_checking = 1;                    /* the lifted one recurses through here */
    sub_0053A6C0_lifted();
    t_checking = 0;
    uint64_t t2 = ns();
    float got = (float)ST0;
    tally(0, memcmp(&got, &r, 4) != 0, t2 - t1, t1 - t0);
}

/* thiscall (ecx = matrix): count, src, src stride, dst, dst stride */
void sub_00539F50(void) {
    if (!g_mode) { sub_00539F50_lifted(); return; }
    const float *m = GF(g_ecx);
    uint32_t a[5];
    for (int i = 0; i < 5; i++) a[i] = MEM32(g_esp + 4 + 4 * i);
    if (g_mode == 1) {
        transform(m, a[0], a[1], a[2], a[3], a[4]);
        g_esp += 4 + 20;
        return;
    }
    /* native into a copy first: the lifted one may overwrite its input */
    static float out[65536][4];
    uint32_t n = a[0] <= 65536 ? a[0] : 0, ds = a[4] ? a[4] : 16, ss = a[2] ? a[2] : 16;
    static float keep[65536][4];
    for (uint32_t i = 0; i < n; i++) memcpy(keep[i], GF(a[3] + i * ds), 16);
    uint64_t t0 = ns();
    transform(m, n, a[1], ss, a[3], ds);
    uint64_t t1 = ns();
    for (uint32_t i = 0; i < n; i++) memcpy(out[i], GF(a[3] + i * ds), 16);
    for (uint32_t i = 0; i < n; i++) memcpy(GF(a[3] + i * ds), keep[i], 16);
    uint64_t t2 = ns();
    sub_00539F50_lifted();
    uint64_t t3 = ns();
    int bad = 0;
    for (uint32_t i = 0; i < n; i++) bad |= memcmp(out[i], GF(a[3] + i * ds), 16) != 0;
    tally(1, bad, t3 - t2, t1 - t0);
}

/* video mode search (w, h, bpp, ...): the game asks for 640x480; with NFS_WIDE
 * it gets the mode of the same height and the screen's proportions instead, and
 * computes its view and HUD for that width */
void sub_005376C0(void) {
    if (nfs_wide() && MEM32(g_esp + 4) == 640) MEM32(g_esp + 4) = nfs_wide();
    sub_005376C0_lifted();
}

/* The full-screen camera set up last is nfs_wide() wide: a race, with its
 * fly-by and pause menu.  The front end's cameras are 640 wide. */
static int g_wide_scene;
int nfs_wide_scene(void) { return g_wide_scene; }

/* 2D camera setup (thiscall, ecx = camera; half viewport at +0x1f0): the HUD's
 * full-screen one tells a race from the front end */
void sub_005392D0(void) {
    uint32_t cam = g_ecx;
    sub_005392D0_lifted();
    float hw = *GF(cam + 0x1f0), hh = *GF(cam + 0x1f4);
    if (nfs_wide() && hh == 240 && (hw == 320 || hw * 2 == nfs_wide())) g_wide_scene = hw != 320;
}

/* perspective camera setup (fov in degrees, aspect, near, far).  The game
 * passes aspect 4:3 whatever the picture's width, which stretches the view.
 * Widen the fov it sees: the matrix, the culling planes and the other values
 * derived from it (sun, sky) then agree. */
void sub_005391B0(void) {
    if (!nfs_wide()) { sub_005391B0_lifted(); return; }  /* console: the game's own camera */
    uint32_t cam = g_ecx;
    float fov = *GF(g_esp + 4), aspect = *GF(g_esp + 8);
    float hw = *GF(cam + 0x1f0), k = 640.0f / (nfs_wide() ? nfs_wide() : 640);
    int fe = !g_wide_scene && nfs_wide() && hw * 2 == nfs_wide();
    if (g_wide_scene || fe) {
        *GF(g_esp + 4) = atanf(tanf(fov * (float)M_PI / 360) / k) * 360 / (float)M_PI;
        *GF(g_esp + 8) = aspect / k;
    }
    sub_005391B0_lifted();
    /* the game calls this again with the stored pair (0x539110): keep it 4:3 */
    *GF(cam + 0xd4) = fov;
    *GF(cam + 0xd8) = aspect;
    /* vertical culling angle: the game derives it from fov * aspect, which the
     * widened pair would push past 90 degrees */
    float v = fov * (float)M_PI / 360 * aspect;
    *GF(cam + 0x100) = tanf(v);
    *GF(cam + 0x104) = cosf(v);
    /* front end: its 2D is 640 wide, so the 3D goes into the left 640 columns
     * too (x' = k x + (k - 1), normalised device units; w is -z here) */
    if (fe) *GF(cam + 0x148 + 8 * 4) += 1 - k;
}
