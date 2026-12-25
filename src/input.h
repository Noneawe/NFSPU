/* SDL events in the 640x480 picture's coordinates (src/input_script.c). */
#include <SDL2/SDL_scancode.h>
void input_key(SDL_Scancode sc, int down);
void input_motion(int x, int y);
void input_button(int x, int y, int down);
void pad_tick(int racing);
void input_script_tick(void);
