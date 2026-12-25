/* Replacement for Drivers/dx7z.dll (EA "THRASH" renderer interface) on
 * OpenGL ES 2.  The ABI is read off dx7z.dll; comments give the source.
 * Draws go to an offscreen target of the game's mode size, shown letterboxed.
 *
 * NFS_TRACE=<n>: log every call of frames n and n+1 (the first call of each
 * export is always logged).  NFS_SHOTS=<dir>: save frames as PPM. */
#define _GNU_SOURCE /* pthread_timedjoin_np */
#include "win32hle.h"
#include "input.h"
#include <SDL2/SDL.h>
#define GL_GLES_PROTOTYPES 0 /* loaded by name below */
#include <SDL2/SDL_opengles2.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <string.h>

#define THRASH_MODULE 0x7DF00000u
extern const win32hle_shim win32hle_module[];

/* ---- GL entry points, loaded through SDL ---- */
#define GL_FUNCS(F) \
    F(void, ActiveTexture, (GLenum)) F(void, AttachShader, (GLuint, GLuint)) \
    F(void, BindAttribLocation, (GLuint, GLuint, const char *)) F(void, BindFramebuffer, (GLenum, GLuint)) \
    F(void, BindRenderbuffer, (GLenum, GLuint)) F(void, BindTexture, (GLenum, GLuint)) \
    F(void, BlendFunc, (GLenum, GLenum)) F(void, Clear, (GLbitfield)) F(void, ClearColor, (float, float, float, float)) \
    F(void, CompileShader, (GLuint)) F(GLuint, CreateProgram, (void)) F(GLuint, CreateShader, (GLenum)) \
    F(void, DeleteTextures, (GLsizei, const GLuint *)) F(void, DepthFunc, (GLenum)) F(void, DepthMask, (GLboolean)) \
    F(void, Disable, (GLenum)) F(void, DrawArrays, (GLenum, GLint, GLsizei)) F(void, Enable, (GLenum)) \
    F(void, EnableVertexAttribArray, (GLuint)) F(void, FramebufferRenderbuffer, (GLenum, GLenum, GLenum, GLuint)) \
    F(void, FramebufferTexture2D, (GLenum, GLenum, GLenum, GLuint, GLint)) F(void, GenFramebuffers, (GLsizei, GLuint *)) \
    F(void, GenRenderbuffers, (GLsizei, GLuint *)) F(void, GenTextures, (GLsizei, GLuint *)) \
    F(void, GetShaderInfoLog, (GLuint, GLsizei, GLsizei *, char *)) F(void, GetProgramiv, (GLuint, GLenum, GLint *)) F(void, GetProgramInfoLog, (GLuint, GLsizei, GLsizei *, char *)) F(GLint, GetUniformLocation, (GLuint, const char *)) \
    F(void, LinkProgram, (GLuint)) F(void, PixelStorei, (GLenum, GLint)) \
    F(void, ReadPixels, (GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, void *)) \
    F(void, RenderbufferStorage, (GLenum, GLenum, GLsizei, GLsizei)) F(void, Scissor, (GLint, GLint, GLsizei, GLsizei)) \
    F(void, ShaderSource, (GLuint, GLsizei, const char *const *, const GLint *)) \
    F(void, TexImage2D, (GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void *)) \
    F(void, TexParameteri, (GLenum, GLenum, GLint)) F(void, Uniform1f, (GLint, float)) F(void, Uniform2f, (GLint, float, float)) F(void, Uniform3f, (GLint, float, float, float)) \
    F(void, UseProgram, (GLuint)) F(void, VertexAttribPointer, (GLuint, GLint, GLenum, GLboolean, GLsizei, const void *)) \
    F(void, Viewport, (GLint, GLint, GLsizei, GLsizei))
#define DECL(r, n, a) static r (*gl##n) a;
GL_FUNCS(DECL)

/* ---- state ---- */
typedef struct { float x, y, z, rhw; uint8_t color[4]; float u, v; } vertex;

/* video modes, 1-based as the game searches them (Porsche.exe 0x572a00):
 * stride 0x28, +0 w, +4 h, +8 bpp, +0x10 available, +0x14/+0x18 buffers.
 * setvideomode's first argument is the index. */
static struct { int w, h; } g_modes[] = { { 640, 480 }, { 640, 480 }, { 320, 240 }, { 320, 200 } };
enum { NMODES = 3, MAXV = 3 * 4096, NTEX = 4096 };

static int W = 640, H = 480;              /* the game's coordinates */
static int g_scale = 1;                      /* target pixels per game pixel (NFS_SCALE) */
static GLuint g_locktex;                     /* lockwindow's picture, when g_scale > 1 */

int nfs_wide_scene(void);                    /* native.c */

/* NFS_WIDE: "auto" or a width; 0 when unset.  Mode 1 takes that width. */
int nfs_wide(void) {
    static int w = -1;
    if (w >= 0) return w;
    const char *e = getenv("NFS_WIDE");
    SDL_DisplayMode d;
    w = e ? atoi(e) : 0;
    if (e && !strcmp(e, "auto") && !SDL_GetDesktopDisplayMode(0, &d) && d.w && d.h)
        w = (480 * SDL_max(d.w, d.h) / SDL_min(d.w, d.h) + 4) / 8 * 8;
    if (w) w = SDL_clamp(w, 640, 2048), g_modes[1].w = w;
    return w;
}

/* NFS_SCALE: "auto" (the screen's height over 480, rounded up) or 1..4 */
static int render_scale(void) {
    const char *e = getenv("NFS_SCALE");
    SDL_DisplayMode d;
    int s = e ? atoi(e) : 1;
    if (e && !strcmp(e, "auto") && !SDL_GetDesktopDisplayMode(0, &d))
        s = (SDL_min(d.w, d.h) + 479) / 480;
    return SDL_clamp(s, 1, 4);
}
static uint32_t g_fb, g_lock;                /* guest copy of the frame for lockwindow */
static int g_window = 2;                     /* THRASH_window: 1 front, 2 back, 3 depth */
static uint32_t g_state[8][256];             /* setstate/getstate; bits 16-18 are the stage */
#define STATE(id) g_state[((id) >> 16) & 7][(id) & 255]
static struct { uint32_t handle, w, h, type, sampler; GLuint gl; } g_tex[NTEX];   /* sampler: parameters last set + 1 */
static unsigned g_cur;
static vertex g_v[MAXV];
static int g_nv;
static uint32_t g_stride = 32;           /* setstate 0x13 */
static float g_zbias;                    /* setstate 0x18 */
static GLuint g_fbo, g_color, g_depth, g_prog, g_white;
static GLint u_size, u_ref, u_fog, u_fogcolor;
static int g_fog, g_fogtype = 4;         /* setstate 0x15: on; 4 exp, 8 exp2 */
static unsigned g_frame;
static unsigned g_race_frame;            /* last picture with the minimap */
static int g_nogl;                       /* NFS_NOGL: every GL call does nothing (CPU timing) */
static unsigned g_perfverts, g_perfdraws;
static uint64_t g_ns_shot;               /* in the current [perf] window */
#include "glq.h"

/* ---- tracing ---- */
static struct { const char *name; unsigned calls; } g_stat[64];
static void trace(const char *name, int argc) {
    static int from = -2;
    if (from == -2) from = getenv("NFS_TRACE") ? atoi(getenv("NFS_TRACE")) : -1;
    int i = 0;
    while (g_stat[i].name && g_stat[i].name != name) i++;
    g_stat[i].name = name;
    if (g_stat[i].calls++ && !(from >= 0 && (int)g_frame >= from && (int)g_frame < from + 2)) return;
    fprintf(stderr, "[thrash] %u %s", g_frame, name);
    for (int k = 0; k < argc; k++) fprintf(stderr, " %08X", A32(k));
    fputc('\n', stderr);
}
static void totals(void) {
    fprintf(stderr, "[thrash] frame %u:", g_frame);
    for (int i = 0; g_stat[i].name; i++) fprintf(stderr, " %s=%u", g_stat[i].name + 8, g_stat[i].calls);
    fputc('\n', stderr);
}

/* ---- drawing ---- */
static void flush(void) {
    if (!g_nv) return;
    g_perfverts += g_nv, g_perfdraws++;
    glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, sizeof(vertex), &g_v->x);
    glVertexAttribPointer(1, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(vertex), g_v->color);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(vertex), &g_v->u);
    glDrawArrays(GL_TRIANGLES, 0, g_nv);
    g_nv = 0;
}

static void bind_texture(void) {
    glBindTexture(GL_TEXTURE_2D, g_cur ? g_tex[g_cur].gl : g_white);
    uint32_t sampler = 1 + ((STATE(7) != 0) | (STATE(0x41) != 0) << 1 | (STATE(0x42) != 0) << 2);
    if (g_cur && g_tex[g_cur].sampler != sampler) {
        g_tex[g_cur].sampler = sampler;
        GLint f = STATE(7) ? GL_LINEAR : GL_NEAREST;
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, f);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, f);
        /* 0 clamp, 1 wrap (dx7z 0x60003d9f); GLES2 wraps only 2^n sizes */
        int pot_w = !(g_tex[g_cur].w & (g_tex[g_cur].w - 1)), pot_h = !(g_tex[g_cur].h & (g_tex[g_cur].h - 1));
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, STATE(0x41) && pot_w ? GL_REPEAT : GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, STATE(0x42) && pot_h ? GL_REPEAT : GL_CLAMP_TO_EDGE);
    }
}

/* D3D table fog on pre-transformed vertices runs on w = 1/rhw */
static void apply_fog(void) {
    uint32_t c = STATE(0x0F), d = STATE(0x0E);
    float density = 1.0f;
    if (d && d < 0x1000) density = 1.0f / (float)d;
    else if (d) memcpy(&density, &d, 4);
    glUniform2f(u_fog, g_fog ? density : 0.0f, g_fogtype == 8 ? 2.0f : 1.0f);
    glUniform3f(u_fogcolor, (c >> 16 & 255) / 255.0f, (c >> 8 & 255) / 255.0f, (c & 255) / 255.0f);
}

/* setstate ids as dx7z maps them onto D3D render states */
static void apply_state(uint32_t id, uint32_t v) {
    switch (id) {
    case 0x07: case 0x41: case 0x42: bind_texture(); break;              /* filtering, addressing */
    case 0x0E: case 0x0F: apply_fog(); break;
    case 0x15:                                  /* dx7z 0x6000480b..: 0 off, 2/4/8 type, else on */
        if (v == 4 || v == 8) g_fogtype = v;    /* ponytail: linear (2) never seen */
        else g_fog = v != 0;
        apply_fog();
        break;
    case 0x0A: if (v) glEnable(GL_BLEND); else glDisable(GL_BLEND); break;
    case 0x24: glUniform1f(u_ref, (v & 255) / 255.0f); break;            /* alpha test ref, 0 off */
    case 0x28: {                                                         /* depth compare, D3DCMP - 1 */
        static const GLenum f[] = { GL_NEVER, GL_LESS, GL_EQUAL, GL_LEQUAL, GL_GREATER, GL_NOTEQUAL, GL_GEQUAL, GL_ALWAYS };
        glDepthFunc(f[v & 7]);
        break;
    }
    case 0x38:                                                           /* blend mode */
        if (v == 1) glBlendFunc(GL_SRC_ALPHA, GL_ONE);
        else if (v == 3) glBlendFunc(GL_DST_COLOR, GL_ZERO);
        else glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);          /* ponytail: mode 2 not decoded */
        break;
    case 0x39: glDepthMask(v != 0); break;
    case 0x18: g_zbias = (float)(int32_t)v / 32768.0f; break;           /* dx7z 0x60005177 */
    }
}

static void add(uint32_t va) {
    /* guest vertex: x y z rhw, diffuse (BGRA), specular, u v */
    const uint8_t *p = hle_ptr(va);
    vertex *o = &g_v[g_nv++];
    memcpy(&o->x, p, 16);
    o->z += g_zbias;                     /* per vertex, as dx7z does (0x60006e9d) */
    memcpy(o->color, p + 16, 4);
    memcpy(&o->u, p + 24, 8);
}
static void triangle(uint32_t a, uint32_t b, uint32_t c) {
    /* setstate 2, the test dx7z makes at 0x60006e21: 2 drops one winding,
     * 1 the other, 0 neither */
    uint32_t cull = STATE(0x02);
    if (cull) {
        const float *p = hle_ptr(a), *q = hle_ptr(b), *r = hle_ptr(c);
        float cross = (r[1] - p[1]) * (q[0] - p[0]) - (q[1] - p[1]) * (r[0] - p[0]);
        if (cull == 2 ? cross >= 0 : cross < 0) return;
    }
    if (g_nv + 3 > MAXV) flush();
    add(a), add(b), add(c);
}
/* (count, vertices, 32-bit indices), dx7z 0x60006da0 / 0x600070f0 */
static void mesh(int corners, uint32_t count, uint32_t verts, uint32_t idx) {
    uint32_t stride = g_stride;
    for (uint32_t i = 0; i < count; i++, idx += 4 * corners) {
        uint32_t a = verts + stride * MEM32(idx);
        for (int k = 2; k < corners; k++)
            triangle(a, verts + stride * MEM32(idx + 4 * (k - 1)), verts + stride * MEM32(idx + 4 * k));
    }
}

static void lines(uint32_t count, uint32_t verts, uint32_t idx) {
    flush();
    /* Lines from the left part of the picture mean driving: the minimap, and the
     * full-width line of the countdown. The pause menu draws lines too (its button
     * outlines), but only in the middle. */
    for (uint32_t i = 0; i < count * 2; i++) {
        uint32_t v = verts + g_stride * MEM32(idx + 4 * i);
        float x;
        memcpy(&x, &MEM32(v), 4);
        if (x < 160) g_race_frame = g_frame;
    }
    for (uint32_t i = 0; i < count && g_nv + 2 <= MAXV; i++, idx += 8)
        add(verts + g_stride * MEM32(idx)), add(verts + g_stride * MEM32(idx + 4));
    if (!g_nv) return;
    glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, sizeof(vertex), &g_v->x);
    glVertexAttribPointer(1, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(vertex), g_v->color);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(vertex), &g_v->u);
    glDrawArrays(GL_LINES, 0, g_nv);
    g_nv = 0;
}

/* ---- textures ---- */
static unsigned tex_of(uint32_t handle) {
    /* talloc leaves the slot in the handle's block: no search per settexture */
    uint32_t i = handle ? MEM32(handle + 8) : 0;
    return i && i < NTEX && g_tex[i].handle == handle ? i : 0;
}
static uint32_t talloc(uint32_t w, uint32_t h, uint32_t type) {
    unsigned i = 1;
    while (i < NTEX - 1 && g_tex[i].handle) i++;
    g_tex[i].handle = hle_va(hle_alloc(0x40));
    MEM32(g_tex[i].handle) = w, MEM32(g_tex[i].handle + 4) = h;
    g_tex[i].w = w, g_tex[i].h = h, g_tex[i].type = type, g_tex[i].sampler = 0;
    MEM32(g_tex[i].handle + 8) = i;
    return g_tex[i].handle;
}
static uint32_t rgba(unsigned r, unsigned g, unsigned b, unsigned a) { return r | g << 8 | b << 16 | (uint32_t)a << 24; }
/* THRASH types (dx7z 0x6000ba..): 1 P4, 2 P8, 3 A1R5G5B5, 4 565, 5 888, 6 8888, 7 4444.
 * ponytail: palettes taken as 32-bit ARGB and level 0 only. */
static void tupdate(uint32_t handle, uint32_t data, uint32_t palette) {
    unsigned t = tex_of(handle);
    if (!t || !data) return;
    uint32_t w = g_tex[t].w, h = g_tex[t].h, n = w * h, type = g_tex[t].type;
    if (!n || n > 2048 * 2048) return;
    uint32_t *out = malloc(n * 4);
    const uint8_t *s = hle_ptr(data);
    const uint32_t *pal = palette ? hle_ptr(palette) : NULL;
    for (uint32_t i = 0; i < n; i++) {
        uint32_t c;
        switch (type) {
        case 1: case 2:
            c = type == 1 ? (s[i / 2] >> (i & 1 ? 4 : 0)) & 15 : s[i];
            if (pal) { uint32_t p = pal[c]; out[i] = rgba((p >> 16) & 255, (p >> 8) & 255, p & 255, p >> 24); }
            else out[i] = rgba(c, c, c, 255);
            break;
        case 3: c = ((const uint16_t *)s)[i];
            out[i] = rgba((c >> 10 & 31) * 255 / 31, (c >> 5 & 31) * 255 / 31, (c & 31) * 255 / 31, c >> 15 ? 255 : 0); break;
        case 4: c = ((const uint16_t *)s)[i];
            out[i] = rgba((c >> 11) * 255 / 31, (c >> 5 & 63) * 255 / 63, (c & 31) * 255 / 31, 255); break;
        case 5: out[i] = rgba(s[3 * i + 2], s[3 * i + 1], s[3 * i], 255); break;
        case 6: out[i] = rgba(s[4 * i + 2], s[4 * i + 1], s[4 * i], s[4 * i + 3]); break;
        case 7: c = ((const uint16_t *)s)[i];
            out[i] = rgba((c >> 8 & 15) * 17, (c >> 4 & 15) * 17, (c & 15) * 17, (c >> 12) * 17); break;
        default: out[i] = rgba(255, 0, 255, 255);
        }
    }
    flush();
    glBindTexture(GL_TEXTURE_2D, g_tex[t].gl);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, out);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    free(out);
    g_tex[t].sampler = 0;
    bind_texture();
}

/* ---- frame ---- */
static void shot(const char *why) {
    static unsigned n;
    static uint32_t last;
    const char *dir = getenv("NFS_SHOTS"), *every = getenv("NFS_SHOTS_MS");
    if (!dir || n >= 400 || (n && hle_ticks_ms() - last < (uint32_t)(every ? atoi(every) : 2000))) return;
    uint64_t t0 = hle_mono_ns();
    char path[512];
    snprintf(path, sizeof path, "%s/%03u_%s.ppm", dir, n++, why);
    FILE *f = fopen(path, "wb");
    if (!f) return;
    last = hle_ticks_ms();
    int sw = W * g_scale, sh = H * g_scale;
    uint8_t *px = malloc(sw * sh * 4);
    glReadPixels(0, 0, sw, sh, GL_RGBA, GL_UNSIGNED_BYTE, px);
    fprintf(f, "P6 %d %d 255\n", sw, sh);
    for (int i = 0; i < sw * sh; i++) memmove(px + 3 * i, px + 4 * i, 3);
    fwrite(px, 3, sw * sh, f);
    free(px);
    fclose(f);
    g_ns_shot += hle_mono_ns() - t0;
}

/* every 300 pictures: wall and game-thread CPU time per picture */
static void perf(void) {
    static uint64_t wall0, cpu0, last, worst;
    static unsigned n;
    struct timespec t;
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t);
    uint64_t wall = hle_mono_ns(), cpu = (uint64_t)t.tv_sec * 1000000000u + t.tv_nsec;
    if (last && wall - last - g_ns_shot > worst) worst = wall - last - g_ns_shot;
    last = wall;
    static uint64_t shots;                   /* screenshot time is not frame time */
    shots += g_ns_shot, g_ns_shot = 0;
    extern _Thread_local uint64_t hle_lock_ns;
    static uint64_t lock0;
    if (wall0 && ++n < 300) return;
    if (wall0)
        fprintf(stderr, "[perf] t=%.0f wall %.1f ms (worst %.0f), cpu %.1f ms, wait %.1f ms, render %.1f ms, swap %.1f ms, lock %.1f ms, %u draws, %u verts\n",
                hle_ticks_ms() / 1000.0, (wall - wall0 - shots) / 3e8, worst / 1e6, (cpu - cpu0) / 3e8,
                q_ns_wait / 3e8, q_ns_busy / 3e8, q_ns_swap / 3e8, (hle_lock_ns - lock0) / 3e8, g_perfdraws / 300, g_perfverts / 300);
    lock0 = hle_lock_ns;
    wall0 = wall, cpu0 = cpu, n = 0, g_perfverts = g_perfdraws = 0;
    q_ns_wait = q_ns_busy = q_ns_swap = shots = worst = 0;
}

/* NFS_FPS: pictures per second at the left edge, under the damage bars, as
 * seven-segment digits (no font needed).  Drawn into the window, over the picture. */
static void fps(int ww, int wh) {
    static int on = -1;
    static uint64_t t0;
    static unsigned n, shown;
    if (on < 0) on = getenv("NFS_FPS") && atoi(getenv("NFS_FPS"));
    if (!on) return;
    uint64_t t = hle_mono_ns();
    n++;
    if (t - t0 >= 500000000u) shown = (unsigned)(n * 1000000000ull / (t - t0) + 0), t0 = t, n = 0;
    static const uint8_t seg[10] = { 0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F };
    /* segments a..g as x, y, w, h in units of a fifth of the digit's width */
    static const uint8_t box[7][4] = { {0,0,5,1}, {4,0,1,5}, {4,4,1,5}, {0,8,5,1}, {0,4,1,5}, {0,0,1,5}, {0,4,5,1} };
    char text[8];
    int len = snprintf(text, sizeof text, "%u", shown > 999 ? 999 : shown), nv = 0;
    static vertex v[3 * 7 * 6];
    float u = (float)wh / 240, x0 = wh * 0.25f, y0 = wh * 0.22f;   /* clear of the touch buttons */
    for (int i = 0; i < len; i++)
        for (int k = 0; k < 7; k++) {
            if (!(seg[text[i] - '0'] >> k & 1)) continue;
            float x = x0 + u * (7 * i + box[k][0]), y = wh - y0 - u * box[k][1];   /* window y grows up */
            float r = x + u * box[k][2], b = y - u * box[k][3];
            const float c[6][2] = { {x,y}, {r,y}, {x,b}, {r,y}, {r,b}, {x,b} };
            for (int j = 0; j < 6; j++)
                v[nv++] = (vertex){ c[j][0], c[j][1], 0, 1, { 0, 255, 255, 255 }, 0, 0 };   /* BGRA: yellow */
        }
    glViewport(0, 0, ww, wh);
    glUniform2f(u_size, (float)ww, (float)wh);
    glBindTexture(GL_TEXTURE_2D, g_white);
    glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, sizeof(vertex), &v->x);
    glVertexAttribPointer(1, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(vertex), v->color);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(vertex), &v->u);
    glDrawArrays(GL_TRIANGLES, 0, nv);
    glUniform2f(u_size, (float)W, (float)H);
}

/* the offscreen picture, letterboxed into the window */
static void present(void) {
    flush();
    perf();
    if (!g_nogl) shot("frame");
    int ww, wh;
    SDL_GL_GetDrawableSize(hle_screen_sdl_window(), &ww, &wh);
    /* The menus, loading screens and movies are drawn 640 wide whatever the mode:
     * outside a race show that part only, centred. */
    int sw = nfs_wide_scene() ? W : SDL_min(W, 640);
    float su = (float)sw / W;
    int dw = ww, dh = ww * H / sw;
    if (dh > wh) dh = wh, dw = wh * sw / H;
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDisable(GL_SCISSOR_TEST), glDisable(GL_DEPTH_TEST), glDisable(GL_BLEND);
    glViewport(0, 0, ww, wh);
    glClearColor(0, 0, 0, 1), glClear(GL_COLOR_BUFFER_BIT);
    glViewport((ww - dw) / 2, (wh - dh) / 2, dw, dh);
    hle_screen_gl_picture(sw, H, (ww - dw) / 2, (wh - dh) / 2, dw, dh);
    /* row 0 of the target is the top of the picture: flip it here */
    vertex q[4] = { { 0, 0, 0, 1, { 255, 255, 255, 255 }, 0, 1 }, { (float)W, 0, 0, 1, { 255, 255, 255, 255 }, su, 1 },
                    { 0, (float)H, 0, 1, { 255, 255, 255, 255 }, 0, 0 }, { (float)W, (float)H, 0, 1, { 255, 255, 255, 255 }, su, 0 } };
    glBindTexture(GL_TEXTURE_2D, g_color);
    glUniform1f(u_ref, 0);
    glUniform2f(u_fog, 0, 1);
    glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, sizeof(vertex), &q->x);
    glVertexAttribPointer(1, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(vertex), q->color);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(vertex), &q->u);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    fps(ww, wh);
    q_swap(hle_screen_sdl_window());
    glBindFramebuffer(GL_FRAMEBUFFER, g_fbo);
    glViewport(0, 0, W * g_scale, H * g_scale);
    glEnable(GL_SCISSOR_TEST), glEnable(GL_DEPTH_TEST);
    apply_state(0x0A, STATE(0x0A));
    apply_state(0x24, STATE(0x24));
    apply_fog();
    bind_texture();
    hle_screen_pump();
    input_script_tick();
    pad_tick(g_race_frame && g_frame - g_race_frame < 3);
}

static GLuint shader(GLenum type, const char *src) {
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, NULL);
    glCompileShader(s);
    char log[1024] = "";
    glGetShaderInfoLog(s, sizeof log, NULL, log);
    if (*log) fprintf(stderr, "[gl] %s\n", log);
    return s;
}
static int nothing(void) { return 0; }
static void gl_init(void) {
    g_nogl = getenv("NFS_NOGL") != NULL;
    if (!g_nogl && !SDL_GL_CreateContext(hle_screen_sdl_window())) hle_fatal(SDL_GetError());
#define LOAD(r, n, a) if (!(*(void **)&gl##n = g_nogl ? (void *)nothing : SDL_GL_GetProcAddress("gl" #n))) hle_fatal("no gl" #n);
    GL_FUNCS(LOAD)
    g_prog = glCreateProgram();
    glAttachShader(g_prog, shader(GL_VERTEX_SHADER,
        "attribute vec4 p; attribute vec4 c; attribute vec2 t; uniform vec2 size, fog;\n"
        "varying vec4 vc; varying vec2 vt; varying float vf;\n"
        "void main() { float w = p.w > 0.0 ? 1.0 / p.w : 1.0; vc = c.bgra; vt = t;\n"
        "  float d = fog.x * w; vf = exp(-(fog.y > 1.5 ? d * d : d));\n"
        "  gl_Position = vec4((p.xy / size * 2.0 - 1.0) * w, (p.z * 2.0 - 1.0) * w, w); }\n"));
    glAttachShader(g_prog, shader(GL_FRAGMENT_SHADER,
        "precision mediump float; uniform sampler2D s; uniform float ref; uniform vec3 fogcolor;\n"
        "varying vec4 vc; varying highp vec2 vt; varying float vf;\n" /* mediump UVs swim on Mali */
        "void main() { vec4 o = texture2D(s, vt) * vc; if (o.a < ref) discard; gl_FragColor = vec4(mix(fogcolor, o.rgb, vf), o.a); }\n"));
    glBindAttribLocation(g_prog, 0, "p"), glBindAttribLocation(g_prog, 1, "c"), glBindAttribLocation(g_prog, 2, "t");
    glLinkProgram(g_prog);
    GLint ok = 0;
    glGetProgramiv(g_prog, GL_LINK_STATUS, &ok);
    if (!ok && !g_nogl) { char log[1024] = ""; glGetProgramInfoLog(g_prog, sizeof log, NULL, log); hle_fatal(log); }
    glUseProgram(g_prog);
    u_size = glGetUniformLocation(g_prog, "size"), u_ref = glGetUniformLocation(g_prog, "ref");
    u_fog = glGetUniformLocation(g_prog, "fog"), u_fogcolor = glGetUniformLocation(g_prog, "fogcolor");
    for (int i = 0; i < 3; i++) glEnableVertexAttribArray(i);
    static const uint32_t white = 0xFFFFFFFFu;
    glGenTextures(1, &g_white);
    glBindTexture(GL_TEXTURE_2D, g_white);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, &white);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glGenFramebuffers(1, &g_fbo), glGenTextures(1, &g_color), glGenRenderbuffers(1, &g_depth);
    g_scale = render_scale();
    glGenTextures(1, &g_locktex);
    glBindTexture(GL_TEXTURE_2D, g_locktex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    g_fb = hle_va(hle_alloc(2048 * 480 * 2)); /* the largest mode */
    g_lock = hle_va(hle_alloc(0x18));
    for (int i = 1; i < NTEX; i++) glGenTextures(1, &g_tex[i].gl);    /* talloc must not wait for the GPU side */
    if (!g_nogl) glq_start(hle_screen_sdl_window());
}

static void set_mode(uint32_t index) {
    if (!g_fb) gl_init();
    if (index < 1 || index > NMODES) index = 1;
    W = g_modes[index].w, H = g_modes[index].h;
    memset(hle_ptr(g_fb), 0, W * H * 2);
    /* what dx7z's lockwindow returns: pixels, pitch, format (4 = 565), w, h */
    MEM32(g_lock) = g_fb; MEM32(g_lock + 4) = W * 2; MEM32(g_lock + 8) = 4;
    MEM32(g_lock + 12) = W; MEM32(g_lock + 16) = H;
    glBindTexture(GL_TEXTURE_2D, g_color);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, W * g_scale, H * g_scale, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindRenderbuffer(GL_RENDERBUFFER, g_depth);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT16, W * g_scale, H * g_scale);
    glBindFramebuffer(GL_FRAMEBUFFER, g_fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g_color, 0);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, g_depth);
    glViewport(0, 0, W * g_scale, H * g_scale);
    glUniform2f(u_size, (float)W, (float)H);
    glEnable(GL_SCISSOR_TEST), glScissor(0, 0, W * g_scale, H * g_scale);
    glEnable(GL_DEPTH_TEST);
    STATE(0x1D) = g_lock;
    STATE(0x41) = STATE(0x42) = 1; STATE(0x07) = 1, STATE(0x28) = 3, STATE(0x39) = 1, STATE(0x0A) = 1, STATE(0x38) = 0;
    for (uint32_t id = 0; id < 0x40; id++) if (id == 0x0A || id == 0x28 || id == 0x38 || id == 0x39) apply_state(id, STATE(id));
}

static void clear(void) {
    flush();
    glDepthMask(1);
    if (g_window == 3) glClear(GL_DEPTH_BUFFER_BIT);
    else {
        uint32_t c = STATE(3);
        glClearColor((c >> 16 & 255) / 255.0f, (c >> 8 & 255) / 255.0f, (c & 255) / 255.0f, 1);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    }
    glDepthMask(STATE(0x39) != 0);
}

/* The game wrote pixels through lockwindow (movies, loading screens): they
 * replace the picture.  ponytail: a lock over a 3D frame would lose it; read
 * the target back in lockwindow when a game screen needs that. */
static void unlock(void) {
    static uint32_t *out;
    if (!out) out = malloc(2048 * 480 * 4);
    const uint16_t *s = hle_ptr(g_fb);
    for (int i = 0; i < W * H; i++)
        out[i] = rgba((s[i] >> 11) * 255 / 31, (s[i] >> 5 & 63) * 255 / 63, (s[i] & 31) * 255 / 31, 255);
    flush();
    glBindTexture(GL_TEXTURE_2D, g_scale > 1 ? g_locktex : g_color);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, W, H, 0, GL_RGBA, GL_UNSIGNED_BYTE, out);
    if (g_scale > 1) {                       /* a larger target: draw the picture over it */
        vertex q[4] = { { 0, 0, 0, 1, { 255, 255, 255, 255 }, 0, 0 }, { (float)W, 0, 0, 1, { 255, 255, 255, 255 }, 1, 0 },
                        { 0, (float)H, 0, 1, { 255, 255, 255, 255 }, 0, 1 }, { (float)W, (float)H, 0, 1, { 255, 255, 255, 255 }, 1, 1 } };
        glDisable(GL_SCISSOR_TEST), glDisable(GL_DEPTH_TEST), glDisable(GL_BLEND);
        glUniform1f(u_ref, 0);
        glUniform2f(u_fog, 0, 1);
        glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, sizeof(vertex), &q->x);
        glVertexAttribPointer(1, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(vertex), q->color);
        glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(vertex), &q->u);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        glEnable(GL_SCISSOR_TEST), glEnable(GL_DEPTH_TEST);
        apply_state(0x0A, STATE(0x0A));
        apply_state(0x24, STATE(0x24));
        apply_fog();
    }
    bind_texture();
    if (g_window == 1) present();           /* the front buffer: visible at once */
}

static void readrect(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t dst) {
    if (!w || !h || x + w > (uint32_t)W || y + h > (uint32_t)H || !dst) return;
    flush();
    uint32_t s = g_scale;
    uint8_t *px = malloc(w * s * h * s * 4);
    glReadPixels(x * s, y * s, w * s, h * s, GL_RGBA, GL_UNSIGNED_BYTE, px);
    for (uint32_t i = 0; i < w * h; i++) {
        const uint8_t *p = px + 4 * (i / w * s * w * s + i % w * s);
        MEM16(dst + 2 * i) = (uint16_t)((p[0] >> 3) << 11 | (p[1] >> 2) << 5 | p[2] >> 3);
    }
    free(px);
}

static uint32_t about(void) {
    static uint32_t va;
    if (va) return va;
    nfs_wide();                  /* before the mode table is built */
    va = hle_va(hle_alloc(0xD0));
    /* values dx7z writes when no card has been probed (dx7z.dll 0x60001000) */
    MEM32(va) = 0x44334437;          /* "7D3D" */
    MEM32(va + 4) = 0xD0;
    MEM32(va + 0x0C) = 0x2F;         /* flags */
    MEM32(va + 0x10) = 8;  MEM32(va + 0x14) = 0x100; MEM32(va + 0x18) = 1;
    MEM32(va + 0x1C) = 8;  MEM32(va + 0x20) = 0x100; MEM32(va + 0x24) = 1;
    /* texture formats the card takes, by THRASH type: all seven (tupdate) */
    uint32_t formats = hle_va(hle_alloc(0x40 * 4));
    for (int i = 1; i <= 7; i++) MEM32(formats + 4 * i) = 1;
    MEM32(va + 0x2C) = 0x10; MEM32(va + 0x30) = formats;
    MEM32(va + 0x34) = 4;    MEM32(va + 0x38) = hle_va(hle_alloc(0x40));
    uint32_t modes = hle_va(hle_alloc(0x28 * (NMODES + 1)));
    for (int i = 1; i <= NMODES; i++) {
        uint32_t m = modes + 0x28 * i;
        MEM32(m) = g_modes[i].w; MEM32(m + 4) = g_modes[i].h; MEM32(m + 8) = 16;
        MEM32(m + 0x10) = 1; MEM32(m + 0x14) = 3; MEM32(m + 0x18) = 3;
    }
    MEM32(va + 0x3C) = NMODES; MEM32(va + 0x40) = modes;
    /* video memory in bytes (Porsche.exe 0x44eab9 -> 0x619794).  The game
     * offers only modes whose buffers leave 1.5 MB of it (0x44e819): with 0
     * here its resolution list was empty and the race got a 0x0 view. */
    MEM32(va + 0x70) = 32u << 20;
    MEM32(va + 0x7C) = 7;            /* DirectX 7 */
    return va;
}

/* ---- the exports ---- */
static uint32_t answer(const char *name) {
    static pthread_t first;              /* the render list has one writer */
    if (!first) first = pthread_self();
    else if (!pthread_equal(first, pthread_self())) {
        static int said;
        if (!said++) fprintf(stderr, "[thrash] %s from a second thread\n", name);
    }
    const char *n = name + sizeof "_THRASH_" - 1;
#define IS(f) (!strncmp(n, f "@", sizeof f))
    if (IS("about")) return about();
    if (IS("getstate")) return STATE(A32(0));
    if (IS("setvideomode")) { set_mode(A32(0)); return 1; }
    if (!g_fb) { if (IS("setstate")) STATE(A32(0)) = A32(1); return 1; } /* no context yet */
    if (IS("drawtrimesh")) mesh(3, A32(0), A32(1), A32(2));
    else if (IS("drawquadmesh")) mesh(4, A32(0), A32(1), A32(2));
    else if (IS("drawlinemesh")) lines(A32(0), A32(1), A32(2));
    else if (IS("drawtri")) triangle(A32(0), A32(1), A32(2));
    else if (IS("drawquad")) triangle(A32(0), A32(1), A32(2)), triangle(A32(0), A32(2), A32(3));
    else if (IS("setstate")) {
        uint32_t id = A32(0), v = A32(1);
        if (id == 0x13 && v) {
            /* dx7z copies the 8-dword vertex descriptor here (the game's may
             * be a local): +0x18 is the stride mesh indices step by */
            static uint32_t seen;
            if (g_stride != MEM32(v + 0x18) && seen++ < 8) {
                fprintf(stderr, "[thrash] vertex descriptor:");
                for (int i = 0; i < 8; i++) fprintf(stderr, " %X", MEM32(v + 4 * i));
                fputc('\n', stderr);
            }
            g_stride = MEM32(v + 0x18);
        }
        if (STATE(id) != v) { flush(); STATE(id) = v; if (id < 0x10000) apply_state(id, v); }
    }
    else if (IS("settexture")) {
        unsigned t = A32(0) ? tex_of(A32(0)) : 0;
        if (t != g_cur) { flush(); g_cur = t; bind_texture(); }
    }
    else if (IS("talloc")) return talloc(A32(0), A32(1), A32(2));
    else if (IS("tupdate")) { tupdate(A32(0), A32(1), A32(2)); return A32(0); }
    else if (IS("tfree")) { unsigned t = tex_of(A32(0)); if (t) flush(), g_tex[t].handle = 0, g_cur = g_cur == t ? 0 : g_cur; }
    else if (IS("treset")) { flush(); for (int i = 1; i < NTEX; i++) g_tex[i].handle = 0; g_cur = 0; bind_texture(); }
    else if (IS("window")) { flush(); g_window = (int)A32(0); }
    else if (IS("clip")) { flush(); glScissor(A32(0) * g_scale, A32(1) * g_scale, (int)(A32(2) - A32(0)) * g_scale, (int)(A32(3) - A32(1)) * g_scale); }
    else if (IS("clearwindow")) clear();
    else if (IS("flushwindow") || IS("sync")) flush();
    else if (IS("lockwindow")) return g_lock;
    else if (IS("unlockwindow")) { unlock(); input_script_tick(); }
    else if (IS("readrect")) readrect(A32(0), A32(1), A32(2), A32(3), A32(4));
    else if (IS("pageflip")) {
        if (!(g_frame++ % 600)) totals();
        present();
    }
#undef IS
    return 1u; /* the rest: not used so far (first call of each is logged) */
}
#define X(id, name, argc) static void t_##id(void) { trace(name, argc); RET(answer(name), argc); }
#include "thrash_exports.h"
#undef X

static void forward(const char *name) {
    for (const win32hle_shim *t = win32hle_module; t->name; t++)
        if (!strcmp(t->name, name)) { t->fn(); return; }
}
static void k_LoadLibraryA(void) {
    if (strstr(ASTR(0), "drivers\\dx7z")) RET(THRASH_MODULE, 1);
    forward("LoadLibraryA");
}
static void k_GetProcAddress(void) {
    if (A32(0) == THRASH_MODULE) RET(hle_resolve(ASTR(1)), 2);
    forward("GetProcAddress");
}

const win32hle_shim nfs_thrash[] = {
    { "LoadLibraryA", k_LoadLibraryA }, { "GetProcAddress", k_GetProcAddress },
#define X(id, name, argc) { name, t_##id },
#include "thrash_exports.h"
#undef X
    { 0, 0 },
};
