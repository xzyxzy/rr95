#include "../src/platform/sdl3/platform_sdl3.h"
#include <SDL3/SDL.h>
#include <stdio.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s (%s)\n", __FILE__, __LINE__, #x, SDL_GetError()); ++failures; } } while (0)
static int failures;
static SDL_JoystickID selected;
typedef struct Probe { Uint16 low, high; unsigned calls; } Probe;

/* Only our synthetic pad is selected, even when a real controller is connected. */
SDL_JoystickID *__wrap_SDL_GetGamepads(int *count)
{
    SDL_JoystickID *ids = SDL_calloc(2, sizeof *ids);
    if (ids) ids[0] = selected;
    if (count) *count = ids && selected ? 1 : 0;
    return ids;
}
static bool SDLCALL capture(void *user, Uint16 low, Uint16 high)
{
    Probe *probe = user;
    probe->low = low; probe->high = high; ++probe->calls;
    return true;
}
static SDL_JoystickID attach(Probe *probe, const char *type, bool supports_rumble)
{
    SDL_VirtualJoystickDesc desc;
    SDL_INIT_INTERFACE(&desc);
    desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
    desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
    desc.nbuttons = SDL_GAMEPAD_BUTTON_MISC1;
    desc.name = "Vibration test pad";
    desc.userdata = probe;
    desc.Rumble = supports_rumble ? capture : NULL;
    SDL_JoystickID id = SDL_AttachVirtualJoystick(&desc);
    CHECK(id != 0);
    if (id) {
        char guid[33], mapping[512];
        SDL_GUIDToString(SDL_GetJoystickGUIDForID(id), guid, sizeof guid);
        snprintf(mapping, sizeof mapping, "%s,Vibration test pad,a:b0,b:b1,x:b2,y:b3,back:b4,start:b6,leftshoulder:b9,rightshoulder:b10,leftx:a0,lefty:a1,rightx:a2,righty:a3,lefttrigger:a4,righttrigger:a5,type:%s,", guid, type);
        CHECK(SDL_SetGamepadMapping(id, mapping));
    }
    return id;
}
int main(void)
{
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "offscreen");
    const RRPlatformApi *api = rr_platform_sdl3();
    RRPlatform *platform = NULL;
    RRPlatformDesc desc = {""};
    CHECK(api->initialize(&desc, &platform) == RR_OK);
    if (!platform) return 1;
    CHECK(api->pad_rumble(NULL, 1, 1, 1, 100) == RR_ERROR_ARGUMENT);
    CHECK(api->pad_rumble(platform, 0, 1, 1, 100) == RR_ERROR_ARGUMENT);
    RRPadState pad;
    Probe xbox = {0}, ps5 = {0}, unsupported = {0};
    selected = attach(&xbox, "xboxone", true);
    SDL_JoystickID xbox_id = selected;
    CHECK(api->pad_state(platform, &pad) == RR_OK && pad.connected && pad.id == selected && pad.type == RR_PAD_TYPE_XBOX);
    CHECK(api->pad_rumble(platform, selected, 42000, 50000, 1000) == RR_OK);
    CHECK(xbox.low == 42000 && xbox.high == 50000);
    unsigned before = xbox.calls;
    CHECK(api->pad_rumble(platform, selected + 1000, 60000, 60000, 2000) == RR_ERROR_NOT_FOUND);
    CHECK(xbox.calls == before);
    CHECK(api->pad_rumble(platform, selected, 0, 0, 0) == RR_OK);
    CHECK(!xbox.low && !xbox.high);
    CHECK(api->pad_rumble(platform, selected, 16000, 16000, 1000) == RR_OK);
    selected = attach(&ps5, "ps5", true);
    SDL_JoystickID ps5_id = selected;
    CHECK(api->pad_state(platform, &pad) == RR_OK && pad.connected && pad.id == selected && pad.type == RR_PAD_TYPE_PS5);
    CHECK(!xbox.low && !xbox.high);
    CHECK(api->pad_rumble(platform, xbox_id, 60000, 60000, 2000) == RR_ERROR_NOT_FOUND);
    CHECK(api->pad_rumble(platform, selected, 60000, 60000, 50) == RR_OK);
    CHECK(ps5.low == 60000 && ps5.high == 60000);
    for (unsigned i = 0; i < 100 && (ps5.low || ps5.high); ++i) { SDL_Delay(5); SDL_UpdateJoysticks(); }
    CHECK(!ps5.low && !ps5.high);
    CHECK(SDL_DetachVirtualJoystick(ps5_id));
    CHECK(api->pad_rumble(platform, ps5_id, 60000, 60000, 2000) == RR_ERROR_NOT_FOUND);
    selected = attach(&unsupported, "xboxone", false);
    SDL_JoystickID unsupported_id = selected;
    CHECK(api->pad_state(platform, &pad) == RR_OK && pad.connected && pad.id == selected);
    CHECK(api->pad_rumble(platform, selected, 60000, 60000, 2000) == RR_ERROR_UNSUPPORTED);
    CHECK(!unsupported.calls);
    CHECK(SDL_DetachVirtualJoystick(unsupported_id));
    selected = xbox_id;
    CHECK(api->pad_state(platform, &pad) == RR_OK && pad.connected && pad.id == xbox_id);
    CHECK(api->pad_rumble(platform, xbox_id, 60000, 60000, 2000) == RR_OK);
    api->shutdown(platform);
    CHECK(!xbox.low && !xbox.high);
    puts("SDL3 rumble on virtual Xbox and PS5 pads, expiry, stop, hotplug, unsupported pads and shutdown checked.");
    return failures ? 1 : 0;
}
