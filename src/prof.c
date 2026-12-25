/* NFS_PROF=<file>: sample the program counter on CPU time (no perf on ArkOS).
 * NFS_PROF_AFTER=<seconds> skips loading.  Read with tools/prof.py. */
#define _GNU_SOURCE
#include <fcntl.h>
#include <signal.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/syscall.h>
#include <sys/time.h>
#include <time.h>
#include <ucontext.h>
#include <unistd.h>

static int g_fd;
static time_t g_from;
static char g_maps[512];

/* the libraries' addresses, for tools/prof.py: copied at the first sample,
 * when libmali is loaded (open, read and write are signal safe) */
static void copy_maps(void) {
    static int done;
    if (done) return;
    done = 1;
    int in = open("/proc/self/maps", O_RDONLY), out = open(g_maps, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    char b[4096];
    ssize_t n;
    while ((n = read(in, b, sizeof b)) > 0)
        if (write(out, b, (size_t)n) != n) break;
    close(in), close(out);
}

static void hit(int sig, siginfo_t *si, void *ctx) {
    (void)sig, (void)si;
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    if (t.tv_sec < g_from) return;
    copy_maps();
    const mcontext_t *m = &((ucontext_t *)ctx)->uc_mcontext;
    uint64_t r[3] = { (uint64_t)syscall(SYS_gettid), 0, 0 };
#ifdef __aarch64__
    r[1] = m->pc, r[2] = m->regs[30];
#else
    r[1] = m->gregs[REG_RIP];
#endif
    if (write(g_fd, r, sizeof r) != sizeof r) return;
}

__attribute__((constructor)) static void prof_init(void) {
    const char *path = getenv("NFS_PROF"), *after = getenv("NFS_PROF_AFTER");
    if (!path || (g_fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644)) < 0) return;
    strncpy(g_maps, path, sizeof g_maps - 6), strcat(g_maps, ".maps");
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    g_from = t.tv_sec + (after ? atoi(after) : 0);
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_sigaction = hit, sa.sa_flags = SA_SIGINFO | SA_RESTART;
    sigaction(SIGPROF, &sa, NULL);
    struct itimerval it = { { 0, 4000 }, { 0, 4000 } };
    setitimer(ITIMER_PROF, &it, NULL);
}
