#ifndef RR95_PAD_H
#define RR95_PAD_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Positional names, in SDL's gamepad order: SOUTH is A on Xbox and Cross on PlayStation. */
typedef enum RRPadButton {
    RR_PAD_SOUTH,
    RR_PAD_EAST,
    RR_PAD_WEST,
    RR_PAD_NORTH,
    RR_PAD_BACK,
    RR_PAD_GUIDE,
    RR_PAD_START,
    RR_PAD_LEFT_STICK,
    RR_PAD_RIGHT_STICK,
    RR_PAD_LEFT_SHOULDER,
    RR_PAD_RIGHT_SHOULDER,
    RR_PAD_DPAD_UP,
    RR_PAD_DPAD_DOWN,
    RR_PAD_DPAD_LEFT,
    RR_PAD_DPAD_RIGHT,
    RR_PAD_BUTTON_COUNT
} RRPadButton;

/* Sticks run -32768 to 32767 with down and right positive; triggers run 0 to 32767. */
typedef enum RRPadAxis {
    RR_PAD_LEFT_X,
    RR_PAD_LEFT_Y,
    RR_PAD_RIGHT_X,
    RR_PAD_RIGHT_Y,
    RR_PAD_LEFT_TRIGGER,
    RR_PAD_RIGHT_TRIGGER,
    RR_PAD_AXIS_COUNT
} RRPadAxis;

typedef enum RRPadType {
    RR_PAD_TYPE_UNKNOWN,
    RR_PAD_TYPE_XBOX,
    RR_PAD_TYPE_PS3,
    RR_PAD_TYPE_PS4,
    RR_PAD_TYPE_PS5,
    RR_PAD_TYPE_NINTENDO
} RRPadType;

typedef struct RRPadState {
    bool connected;
    RRPadType type;
    uint32_t id;      /* Changes when a different controller becomes the active one. */
    uint32_t buttons; /* Bit n is RRPadButton n. */
    bool capabilities_known;
    uint32_t available_buttons; /* Mapped RRPadButton bits, independent of held state. */
    uint32_t available_axes;    /* Mapped RRPadAxis bits. */
    int16_t axes[RR_PAD_AXIS_COUNT];
    char name[64];
} RRPadState;

#ifdef __cplusplus
}
#endif

#endif
