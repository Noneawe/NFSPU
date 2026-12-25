/* The handheld's pad, as the game's keyboard and mouse.
 * Menus: D-pad or a stick moves the pointer (slow at first, faster when held),
 * A clicks, B or Start is Escape, Y types a letter (for the player name).  Race (the minimap is being drawn): see
 * race_keys below; the pause menu gets the menu
 * controls, and holding Select forces them during a race.  Select+Start quits.  The keys are the game's defaults.
 * The left stick is also the game's joystick X and Y axes (hle_joy_x, hle_joy_y). */
#include "input.h"
extern int hle_joy_present, hle_joy_x, hle_joy_y; /* dinput.c */
#include <SDL2/SDL.h>
#include <stdio.h>
#include <stdlib.h>

#define BTN(b) SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_##b)
static float axis(SDL_GameController *pad, SDL_GameControllerAxis a) {
    float v = SDL_GameControllerGetAxis(pad, a) / 32767.0f;
    return v > 0.25f ? (v - 0.25f) / 0.75f : v < -0.25f ? (v + 0.25f) / 0.75f : 0;
}

enum { K_LEFT, K_RIGHT, K_GAS, K_BRAKE, K_HANDBRAKE, K_GEAR_UP, K_GEAR_DOWN, K_CAMERA, K_HORN,
       K_MIRROR, K_LIGHTS, K_HAZARDS, K_SIGNAL_LEFT, K_SIGNAL_RIGHT, K_RESET,
       K_LOOK_LEFT, K_LOOK_RIGHT, K_LOOK_BACK, K_COUNT };
static const SDL_Scancode race_keys[K_COUNT] = {
    SDL_SCANCODE_LEFT, SDL_SCANCODE_RIGHT,              /* left stick */
    SDL_SCANCODE_UP, SDL_SCANCODE_DOWN,                 /* R2, L2 */
    SDL_SCANCODE_SPACE,                                 /* B (bottom) */
    SDL_SCANCODE_A, SDL_SCANCODE_Z,                     /* R1, L1 */
    SDL_SCANCODE_C, SDL_SCANCODE_H,                     /* X (top), A (right) */
    SDL_SCANCODE_F6,                                    /* Y (left); no HUD key: it hides the minimap */
    SDL_SCANCODE_L,                                     /* R3 */
    SDL_SCANCODE_T, SDL_SCANCODE_W, SDL_SCANCODE_E, SDL_SCANCODE_R, /* D-pad up, left, right, down */
    SDL_SCANCODE_Y, SDL_SCANCODE_I, SDL_SCANCODE_B,     /* right stick left, right, down */
};

void pad_tick(int racing) {
    static SDL_GameController *pad;
    static float x = 320, y = 240, held;
    static Uint32 last;
    static int key_was[K_COUNT], click_was;
    static int esc_was, name_was;
    if (!SDL_WasInit(SDL_INIT_GAMECONTROLLER) && SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER)) return;
    SDL_GameControllerUpdate();
    for (int i = 0; !pad && i < SDL_NumJoysticks(); i++)
        if (SDL_IsGameController(i) && (pad = SDL_GameControllerOpen(i)))
            fprintf(stderr, "[pad] %s\n", SDL_GameControllerName(pad));
    Uint32 now = SDL_GetTicks();
    float dt = last ? (now - last) / 1000.0f : 0;
    last = now;
    if (!pad) return;
    if (dt > 0.1f) dt = 0.1f;               /* a slow frame must not throw the pointer */
    if (BTN(BACK) && BTN(START)) exit(0);

    float lx = axis(pad, SDL_CONTROLLER_AXIS_LEFTX), ly = axis(pad, SDL_CONTROLLER_AXIS_LEFTY);
    float rx = axis(pad, SDL_CONTROLLER_AXIS_RIGHTX), ry = axis(pad, SDL_CONTROLLER_AXIS_RIGHTY);
    float dx = BTN(DPAD_RIGHT) - BTN(DPAD_LEFT), dy = BTN(DPAD_DOWN) - BTN(DPAD_UP);

    int drive = racing && !BTN(BACK);
    /* analog steering, for a profile with steering bound to the stick; the arrow keys
     * below steer a profile that still has the keyboard defaults */
    int sx = BTN(BACK) ? 0 : SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_LEFTX);
    int sy = BTN(BACK) ? 0 : SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_LEFTY);
    hle_joy_x = abs(sx) > 2500 ? sx : 0;                /* a resting stick is not exactly 0 */
    hle_joy_y = abs(sy) > 2500 ? sy : 0;

    float mx = 0, my = 0;
    if (!drive) {                               /* squared: fine near the centre */
        mx = dx + lx * SDL_fabsf(lx) + rx * SDL_fabsf(rx);
        my = dy + ly * SDL_fabsf(ly) + ry * SDL_fabsf(ry);
    }
    held = mx || my ? held + dt : 0;
    if (held) {
        float speed = held < 0.3f ? 90 : held < 1.0f ? 90 + (held - 0.3f) * 300 : 300;    /* picture px/s */
        x = SDL_clamp(x + SDL_clamp(mx, -1, 1) * speed * dt, 0, 639);
        y = SDL_clamp(y + SDL_clamp(my, -1, 1) * speed * dt, 0, 479);
        input_motion((int)x, (int)y);
    }

    int click = !drive && BTN(A);
    if (click != click_was) {
        if (click) input_motion((int)x, (int)y);
        input_button((int)x, (int)y, click), click_was = click;
    }

    int want[K_COUNT] = {
        [K_LEFT] = lx < -0.2f, [K_RIGHT] = lx > 0.2f,
        [K_GAS] = axis(pad, SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > 0,
        [K_BRAKE] = axis(pad, SDL_CONTROLLER_AXIS_TRIGGERLEFT) > 0,
        [K_HANDBRAKE] = BTN(B), [K_GEAR_UP] = BTN(RIGHTSHOULDER), [K_GEAR_DOWN] = BTN(LEFTSHOULDER),
        [K_CAMERA] = BTN(X), [K_HORN] = BTN(A), [K_MIRROR] = BTN(Y),
        [K_LIGHTS] = BTN(RIGHTSTICK), [K_HAZARDS] = BTN(DPAD_UP), [K_SIGNAL_LEFT] = BTN(DPAD_LEFT),
        [K_SIGNAL_RIGHT] = BTN(DPAD_RIGHT), [K_RESET] = BTN(DPAD_DOWN),
        [K_LOOK_LEFT] = rx < -0.3f, [K_LOOK_RIGHT] = rx > 0.3f, [K_LOOK_BACK] = ry > 0.5f,
    };
    for (int i = 0; i < K_COUNT; i++) {
        int down = drive && want[i];
        if (down != key_was[i]) input_key(race_keys[i], down), key_was[i] = down;
    }
    /* a new player needs a name and the handheld has no keyboard: Y types one letter */
    int name = !drive && BTN(Y);
    if (name != name_was) input_key(SDL_SCANCODE_N, name), name_was = name;
    int esc = BTN(START) && !BTN(BACK) ? 1 : !drive && BTN(B);
    if (esc != esc_was) input_key(SDL_SCANCODE_ESCAPE, esc), esc_was = esc;
}
