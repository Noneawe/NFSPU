/* NFS_KEYS="15:Return,20:Down,22.5:click@320x240": inject input at those
 * seconds after the first frame, for unattended runs.  "40:Up/8" holds the
 * key for 8 seconds. */
#include "win32hle.h"
#include "input.h"
#include <SDL2/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void input_key(SDL_Scancode sc, int down) {
    SDL_Event e = { 0 };
    e.type = e.key.type = down ? SDL_KEYDOWN : SDL_KEYUP;
    e.key.state = down ? SDL_PRESSED : SDL_RELEASED;
    e.key.keysym.scancode = sc;
    e.key.keysym.sym = SDL_GetKeyFromScancode(sc);
    SDL_PushEvent(&e);
}

/* script coordinates are 640x480 picture ones; events carry window ones
 * (the picture is letterboxed as thrash.c presents it) */
static void to_window(int *x, int *y) {
    int ww, wh;
    SDL_GetWindowSize(hle_screen_sdl_window(), &ww, &wh);
    int dw = ww, dh = ww * 3 / 4;
    if (dh > wh) dh = wh, dw = wh * 4 / 3;
    *x = (ww - dw) / 2 + *x * dw / 640;
    *y = (wh - dh) / 2 + *y * dh / 480;
}

void input_button(int x, int y, int down) {
    to_window(&x, &y);
    SDL_Event e = { 0 };
    e.type = down ? SDL_MOUSEBUTTONDOWN : SDL_MOUSEBUTTONUP;
    e.button.button = SDL_BUTTON_LEFT;
    e.button.state = down ? SDL_PRESSED : SDL_RELEASED;
    e.button.x = x, e.button.y = y;
    SDL_PushEvent(&e);
}

void input_motion(int x, int y) {
    static int px, py;
    to_window(&x, &y);
    SDL_Event e = { 0 };
    e.type = SDL_MOUSEMOTION;
    e.motion.x = x, e.motion.y = y, e.motion.xrel = x - px, e.motion.yrel = y - py;
    px = x, py = y;
    SDL_PushEvent(&e);
}

/* "pad:dpdown/2": a button or axis of a virtual controller, to test src/pad.c */
static void virtual_pad(const char *what, int down) {
    static SDL_Joystick *j;
    if (!j) {
        SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER);
        j = SDL_JoystickOpen(SDL_JoystickAttachVirtual(SDL_JOYSTICK_TYPE_GAMECONTROLLER,
                                                       SDL_CONTROLLER_AXIS_MAX, SDL_CONTROLLER_BUTTON_MAX, 0));
    }
    SDL_GameControllerButton b = SDL_GameControllerGetButtonFromString(what);
    if (b != SDL_CONTROLLER_BUTTON_INVALID) SDL_JoystickSetVirtualButton(j, b, down);
    else {                                  /* "leftx=0.4": part of the way */
        char name[24];
        float v = 1;
        sscanf(what, "%23[^=]=%f", name, &v);
        SDL_JoystickSetVirtualAxis(j, SDL_GameControllerGetAxisFromString(name), down ? (Sint16)(v * 32767) : 0);
    }
}

void input_script_tick(void) {
    static struct { double at; char what[32]; int state; } step[64];
    static int n = -1;
    static Uint32 t0;
    if (n < 0) {
        const char *s = getenv("NFS_KEYS");
        for (n = 0, t0 = SDL_GetTicks(); s && *s && n < 64; n++) {
            if (sscanf(s, "%lf:%31[^,]", &step[n].at, step[n].what) != 2) break;
            s = strchr(s, ',');
            if (s) s++;
        }
    }
    double now = (SDL_GetTicks() - t0) / 1000.0;
    for (int i = 0; i < n; i++) {
        int x, y, click = sscanf(step[i].what, "click@%dx%d", &x, &y) == 2;
        int phase = step[i].state;
        char *slash = click ? NULL : strchr(step[i].what, '/');
        double hold = slash ? atof(slash + 1) : 0.3;
        if (phase >= (click ? 5 : 2) || now < step[i].at + (click ? 0.3 : hold) * phase) continue;
        step[i].state++;
        if (!phase) fprintf(stderr, "[keys] %.1f %s\n", now, step[i].what);
        if (!click) {
            char name[32];
            snprintf(name, sizeof name, "%.*s", (int)strcspn(step[i].what, "/"), step[i].what);
            if (!strncmp(name, "pad:", 4)) virtual_pad(name + 4, !phase);
            else input_key(SDL_GetScancodeFromName(name), !phase);
        }
        else if (phase < 3) input_motion(x, y);
        else input_button(x, y, phase == 3);
    }
}
