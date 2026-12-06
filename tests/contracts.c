#include <limits.h>
#include <stdio.h>
#include "rr95/status.h"
#include "rr95/keycodes.h"
#include "rr95/platform.h"
#include "rr95/renderer.h"
#include "rr95/settings.h"

#if defined(_WINDOWS_) || defined(SDL_MAJOR_VERSION)
#error Public contracts must not include Windows or SDL
#endif

_Static_assert(CHAR_BIT == 8, "The game uses eight-bit bytes");
#ifndef RR95_EXPECTED_POINTER_SIZE
#error The contract test must specify the configured pointer width
#endif
_Static_assert(sizeof(void *) == RR95_EXPECTED_POINTER_SIZE, "Configured target pointer width");
_Static_assert(sizeof(uint32_t) == 4, "DWORD-sized payloads must retain four bytes");
_Static_assert(sizeof(RRColor) == 4, "Palette entries must have four explicit channels");
_Static_assert(sizeof(bool) == 1, "Physical key state uses byte-sized booleans");
_Static_assert(sizeof(((RRKeyboardState *)0)->pressed) == 256,
               "Physical keyboard snapshot must cover supported HID usages");
_Static_assert(RR_KEY_RIGHT_GUI < RR_KEY_COUNT, "Modifier keys must fit the snapshot");
_Static_assert(RR_MOD_SHIFT == (RR_MOD_LEFT_SHIFT | RR_MOD_RIGHT_SHIFT),
               "Combined modifiers must preserve both physical keys");

int rr95_cpp_contract_checks(void);

int main(void)
{
    if (rr95_cpp_contract_checks() != 0) {
        return 1;
    }
    printf("C/C++ public contracts and %u-bit target layout checks passed.\n",
           (unsigned)(sizeof(void *) * CHAR_BIT));
    return 0;
}
