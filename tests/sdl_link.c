#include <stdio.h>
#include <SDL3/SDL_version.h>
#include <SDL3/SDL_scancode.h>
#include "rr95/keycodes.h"

_Static_assert((int)RR_KEY_A == (int)SDL_SCANCODE_A, "USB HID alphabet mapping");
_Static_assert((int)RR_KEY_RETURN == (int)SDL_SCANCODE_RETURN, "Return mapping");
_Static_assert((int)RR_KEY_KP_ENTER == (int)SDL_SCANCODE_KP_ENTER, "Keypad mapping");
_Static_assert((int)RR_KEY_RIGHT == (int)SDL_SCANCODE_RIGHT, "Arrow mapping");
_Static_assert((int)RR_KEY_LEFT_SHIFT == (int)SDL_SCANCODE_LSHIFT, "Modifier mapping");
_Static_assert((int)RR_KEY_RIGHT_ALT == (int)SDL_SCANCODE_RALT, "Right Alt mapping");

int main(void)
{
    int version = SDL_GetVersion();
    if (version < SDL_VERSIONNUM(3, 4, 20) || version >= SDL_VERSIONNUM(4, 0, 0)) {
        fprintf(stderr, "Unexpected SDL runtime version: %d\n", version);
        return 1;
    }
    printf("SDL3 DLL loaded: version %d; physical key contracts match SDL.\n", version);
    return 0;
}
