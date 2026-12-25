#include "win32hle.h"
#include "host.h"
#include <SDL2/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

extern const win32hle_shim nfs_shims[], nfs_thrash[];
extern int hle_joy_present; /* dinput.c */

int main(int argc, char **argv) {
    if (argc < 2) { fprintf(stderr, "usage: %s <Porsche.exe>\n", argv[0]); return 64; }
    /* a launcher that cannot set these itself (Android) */
    if (getenv("NFS_LOG") && freopen(getenv("NFS_LOG"), "w", stderr)) {   /* the game prints to both */
        setvbuf(stderr, NULL, _IOLBF, 0), dup2(2, 1), setvbuf(stdout, NULL, _IOLBF, 0);
    }
    if (getenv("NFS_CWD") && chdir(getenv("NFS_CWD"))) perror("NFS_CWD");
    win32hle_register(nfs_shims); /* first registration wins: ours override */
    win32hle_register(nfs_thrash);
    recomp_host_init();
    hle_joy_present = 1; /* the handheld's stick */
    if (argc > 2) hle_reg_load(argv[2]); /* installer defaults; the game writes back */
    /* permissive: every unanswered import names itself when it is called */
    if (recomp_host_boot_permissive(argv[1])) return 1;
    /* before the game starts: its GetMessage answers WM_QUIT with no event pump */
    SDL_SetHint(SDL_HINT_OPENGL_ES_DRIVER, "1");
    if (SDL_InitSubSystem(SDL_INIT_VIDEO)) return 1; /* video init resets the GL attributes: init first */
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
    hle_screen_gl = getenv("NFS_NOGL") == NULL; /* src/thrash.c draws into the window */
    if (hle_screen_open("NFS Porsche Unleashed", getenv("NFS_FULLSCREEN") != NULL, 0)) return 1;
    return (int)recomp_host_run();
}
