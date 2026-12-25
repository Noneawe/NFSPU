/* The GL calls of a picture, recorded by the game thread and run by a render
 * thread, so the Mali driver gets its own core.  Included by thrash.c after the
 * entry points: once the context is set up, glq_start() swaps the gl* pointers
 * for recorders.  A list is handed over per picture; the game may be at most
 * one picture ahead.  NFS_GLTHREAD=0 keeps the direct calls. */
#include <pthread.h>

enum { Q_BIND, Q_PARAM, Q_TEX, Q_U1, Q_U2, Q_U3, Q_DRAW, Q_ENABLE, Q_DISABLE, Q_BLEND, Q_DFUNC, Q_DMASK, Q_SCISSOR,
       Q_VIEWPORT, Q_CLEAR, Q_CCOLOR, Q_FBO, Q_RBO, Q_RBSTORE, Q_FBTEX, Q_FBRB, Q_READ, Q_SWAP };
typedef struct { uint32_t op, bytes; int32_t a[6]; float f[4]; void *out; } cmd;
typedef struct { uint8_t *p; size_t n, cap; } cmdlist;

#define REAL(n) static __typeof__(gl##n) real_##n;
#define Q_FUNCS(F) F(BindTexture) F(TexParameteri) F(TexImage2D) F(Uniform1f) F(Uniform2f) F(Uniform3f) \
    F(VertexAttribPointer) F(DrawArrays) F(Enable) F(Disable) F(BlendFunc) F(DepthFunc) F(DepthMask) F(Scissor) \
    F(Viewport) F(Clear) F(ClearColor) F(BindFramebuffer) F(BindRenderbuffer) F(RenderbufferStorage) \
    F(FramebufferTexture2D) F(FramebufferRenderbuffer) F(ReadPixels)
Q_FUNCS(REAL)

static cmdlist q_rec, q_run;             /* being recorded; being run */
static pthread_mutex_t q_mx = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t q_cv = PTHREAD_COND_INITIALIZER;
static int q_on, q_busy, q_quit;
static pthread_t q_thread;
static SDL_Window *q_win;
static SDL_GLContext q_ctx;
static uint64_t q_ns_wait, q_ns_busy, q_ns_swap;   /* wait: game thread; the others: render thread */

static cmd *q_add(uint32_t op, size_t payload) {
    size_t need = (sizeof(cmd) + payload + 15) & ~(size_t)15;
    if (q_rec.n + need > q_rec.cap) {
        q_rec.cap = (q_rec.n + need) * 2;
        if (!(q_rec.p = realloc(q_rec.p, q_rec.cap))) hle_fatal("render list: out of memory");
    }
    cmd *c = (cmd *)(q_rec.p + q_rec.n);
    q_rec.n += need;
    c->op = op, c->bytes = (uint32_t)need;
    return c;
}

static void q_exec(const cmd *c) {
    const int32_t *a = c->a;
    const void *data = c + 1;
    switch (c->op) {
    case Q_BIND: real_BindTexture(a[0], a[1]); break;
    case Q_PARAM: real_TexParameteri(a[0], a[1], a[2]); break;
    case Q_TEX: real_TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, a[0], a[1], 0, GL_RGBA, GL_UNSIGNED_BYTE, a[2] ? data : NULL); break;
    case Q_U1: real_Uniform1f(a[0], c->f[0]); break;
    case Q_U2: real_Uniform2f(a[0], c->f[0], c->f[1]); break;
    case Q_U3: real_Uniform3f(a[0], c->f[0], c->f[1], c->f[2]); break;
    case Q_DRAW: {
        const vertex *v = data;
        real_VertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, sizeof(vertex), &v->x);
        real_VertexAttribPointer(1, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(vertex), v->color);
        real_VertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(vertex), &v->u);
        real_DrawArrays(a[0], 0, a[1]);
        break;
    }
    case Q_ENABLE: real_Enable(a[0]); break;
    case Q_DISABLE: real_Disable(a[0]); break;
    case Q_BLEND: real_BlendFunc(a[0], a[1]); break;
    case Q_DFUNC: real_DepthFunc(a[0]); break;
    case Q_DMASK: real_DepthMask((GLboolean)a[0]); break;
    case Q_SCISSOR: real_Scissor(a[0], a[1], a[2], a[3]); break;
    case Q_VIEWPORT: real_Viewport(a[0], a[1], a[2], a[3]); break;
    case Q_CLEAR: real_Clear(a[0]); break;
    case Q_CCOLOR: real_ClearColor(c->f[0], c->f[1], c->f[2], c->f[3]); break;
    case Q_FBO: real_BindFramebuffer(a[0], a[1]); break;
    case Q_RBO: real_BindRenderbuffer(a[0], a[1]); break;
    case Q_RBSTORE: real_RenderbufferStorage(a[0], a[1], a[2], a[3]); break;
    case Q_FBTEX: real_FramebufferTexture2D(a[0], a[1], a[2], a[3], a[4]); break;
    case Q_FBRB: real_FramebufferRenderbuffer(a[0], a[1], a[2], a[3]); break;
    case Q_READ: real_ReadPixels(a[0], a[1], a[2], a[3], GL_RGBA, GL_UNSIGNED_BYTE, c->out); break;
    case Q_SWAP: {
        uint64_t t0 = hle_mono_ns();
        SDL_GL_SwapWindow(q_win);
        q_ns_swap += hle_mono_ns() - t0;
        break;
    }
    }
}

static void *q_main(void *arg) {
    (void)arg;
    if (SDL_GL_MakeCurrent(q_win, q_ctx)) hle_fatal(SDL_GetError());
    pthread_mutex_lock(&q_mx);
    for (;;) {
        while (!q_busy && !q_quit) pthread_cond_wait(&q_cv, &q_mx);
        if (!q_busy) break;
        pthread_mutex_unlock(&q_mx);
        uint64_t t0 = hle_mono_ns();
        for (size_t o = 0; o < q_run.n; o += ((cmd *)(q_run.p + o))->bytes) q_exec((cmd *)(q_run.p + o));
        q_ns_busy += hle_mono_ns() - t0;
        pthread_mutex_lock(&q_mx);
        q_busy = 0;
        pthread_cond_signal(&q_cv);
    }
    pthread_mutex_unlock(&q_mx);
    SDL_GL_MakeCurrent(q_win, NULL);
    return NULL;
}

/* Hand the recorded list to the render thread, after it finished the last one.
 * sync: and wait for this one.  The guest's lock is let go while waiting, so
 * its other threads (sound) run on. */
static void q_submit(int sync) {
    uint64_t t0 = hle_mono_ns();
    hle_block_begin();
    pthread_mutex_lock(&q_mx);
    while (q_busy) pthread_cond_wait(&q_cv, &q_mx);
    cmdlist t = q_run;
    q_run = q_rec, q_rec = t, q_rec.n = 0;
    q_busy = 1;
    pthread_cond_signal(&q_cv);
    while (sync && q_busy) pthread_cond_wait(&q_cv, &q_mx);
    pthread_mutex_unlock(&q_mx);
    hle_block_end();
    q_ns_wait += hle_mono_ns() - t0;
}

#define CMD(op, ...) do { cmd *c_ = q_add(op, 0); int32_t v_[6] = { __VA_ARGS__ }; memcpy(c_->a, v_, sizeof v_); } while (0)
static void r_BindTexture(GLenum t, GLuint n) { CMD(Q_BIND, t, n); }
static void r_TexParameteri(GLenum t, GLenum p, GLint v) { CMD(Q_PARAM, t, p, v); }
static void r_TexImage2D(GLenum t, GLint l, GLint f, GLsizei w, GLsizei h, GLint b, GLenum df, GLenum dt, const void *d) {
    (void)t, (void)l, (void)f, (void)b, (void)df, (void)dt;
    size_t n = d ? (size_t)w * h * 4 : 0;
    cmd *c = q_add(Q_TEX, n);
    c->a[0] = w, c->a[1] = h, c->a[2] = d != NULL;
    if (n) memcpy(c + 1, d, n);
}
static void r_Uniform1f(GLint u, float x) { cmd *c = q_add(Q_U1, 0); c->a[0] = u, c->f[0] = x; }
static void r_Uniform2f(GLint u, float x, float y) { cmd *c = q_add(Q_U2, 0); c->a[0] = u, c->f[0] = x, c->f[1] = y; }
static void r_Uniform3f(GLint u, float x, float y, float z) {
    cmd *c = q_add(Q_U3, 0); c->a[0] = u, c->f[0] = x, c->f[1] = y, c->f[2] = z;
}
/* thrash.c's draws are all client arrays of vertex, attribute 0 at its start */
static const void *q_verts;
static void r_VertexAttribPointer(GLuint i, GLint n, GLenum t, GLboolean norm, GLsizei stride, const void *p) {
    (void)n, (void)t, (void)norm, (void)stride;
    if (!i) q_verts = p;
}
static void r_DrawArrays(GLenum mode, GLint first, GLsizei count) {
    (void)first;
    cmd *c = q_add(Q_DRAW, count * sizeof(vertex));
    c->a[0] = mode, c->a[1] = count;
    memcpy(c + 1, q_verts, count * sizeof(vertex));
}
static void r_Enable(GLenum x) { CMD(Q_ENABLE, x); }
static void r_Disable(GLenum x) { CMD(Q_DISABLE, x); }
static void r_BlendFunc(GLenum s, GLenum d) { CMD(Q_BLEND, s, d); }
static void r_DepthFunc(GLenum f) { CMD(Q_DFUNC, f); }
static void r_DepthMask(GLboolean m) { CMD(Q_DMASK, m); }
static void r_Scissor(GLint x, GLint y, GLsizei w, GLsizei h) { CMD(Q_SCISSOR, x, y, w, h); }
static void r_Viewport(GLint x, GLint y, GLsizei w, GLsizei h) { CMD(Q_VIEWPORT, x, y, w, h); }
static void r_Clear(GLbitfield m) { CMD(Q_CLEAR, m); }
static void r_ClearColor(float r, float g, float b, float a) {
    cmd *c = q_add(Q_CCOLOR, 0); c->f[0] = r, c->f[1] = g, c->f[2] = b, c->f[3] = a;
}
static void r_BindFramebuffer(GLenum t, GLuint n) { CMD(Q_FBO, t, n); }
static void r_BindRenderbuffer(GLenum t, GLuint n) { CMD(Q_RBO, t, n); }
static void r_RenderbufferStorage(GLenum t, GLenum f, GLsizei w, GLsizei h) { CMD(Q_RBSTORE, t, f, w, h); }
static void r_FramebufferTexture2D(GLenum t, GLenum a, GLenum tt, GLuint n, GLint l) { CMD(Q_FBTEX, t, a, tt, n, l); }
static void r_FramebufferRenderbuffer(GLenum t, GLenum a, GLenum rt, GLuint n) { CMD(Q_FBRB, t, a, rt, n); }
static void r_ReadPixels(GLint x, GLint y, GLsizei w, GLsizei h, GLenum f, GLenum t, void *out) {
    (void)f, (void)t;
    cmd *c = q_add(Q_READ, 0);
    c->a[0] = x, c->a[1] = y, c->a[2] = w, c->a[3] = h, c->out = out;
    q_submit(1);
}

static void q_swap(SDL_Window *w) {
    if (!q_on) { SDL_GL_SwapWindow(w); return; }
    q_add(Q_SWAP, 0);
    q_submit(0);
}

/* at exit: nothing may be inside the driver when the process goes */
static void q_stop(void) {
    if (!q_on || pthread_equal(pthread_self(), q_thread)) return;
    pthread_mutex_lock(&q_mx);
    q_quit = 1;
    pthread_cond_broadcast(&q_cv);
    pthread_mutex_unlock(&q_mx);
    struct timespec end;
    clock_gettime(CLOCK_REALTIME, &end);
    end.tv_sec += 2;                     /* a driver that hangs must not keep the screen */
#ifdef __ANDROID__
    pthread_join(q_thread, NULL);        /* bionic has no timed join */
#else
    pthread_timedjoin_np(q_thread, NULL, &end);
#endif
}

static void q_on_exit(int code) { (void)code; q_stop(); }

static void glq_start(SDL_Window *w) {
    const char *e = getenv("NFS_GLTHREAD");
    if (e && !atoi(e)) return;
    q_win = w, q_ctx = SDL_GL_GetCurrentContext();
    SDL_GL_MakeCurrent(w, NULL);
#define SWAP_IN(n) real_##n = gl##n, gl##n = r_##n;
    Q_FUNCS(SWAP_IN)
    q_on = 1;
    if (pthread_create(&q_thread, NULL, q_main, NULL)) hle_fatal("render thread");
    atexit(q_stop);
    hle_on_exit = q_on_exit;             /* ExitProcess leaves through _exit */
}
