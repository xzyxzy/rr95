#ifndef SCREENFLOW_H
#define SCREENFLOW_H

#include "MENUINPUT.H"
#include "SCREENSTATE.H"

// Additional screen ids used by the transition, separate from the input unit's
// declarations: MSVC 4.0's register tie-breaks depend on declaration order.
enum {
    MENU_SCREEN_MAIN = 9,
    MENU_SCREEN_MANO = 11,
    MENU_SCREEN_CHARACTERS = 14,
    MENU_SCREEN_OLLEYS = 20,
    MENU_SCREEN_BIKE = 24,
    MENU_SCREEN_KLUB = 25,
    MENU_SCREEN_SCHMOOZE = 26,
    MENU_SCREEN_RESULT_MESSAGE = 33,
    MENU_SCREEN_RESULTS = 34
};

#endif
