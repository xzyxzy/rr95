#include "../src/features/symmetric_steering.h"
#include "../src/compat/symmetric_steering_bridge.h"
#include "../src/settings/feature_flags.h"
#include "../src/shim/pad_map.h"
#include <windows.h>
#include <mmsystem.h>
#include "RECORDS.H"
#include "AISTEER.H"
#include "BIKECONTROL.H"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

BYTE g_aControlBindings[40];
BYTE g_bDemoMode;
int g_nJoyThrottleAxis, g_nJoySteerAxis;
struct Racer *g_pPlayerRacer;
static int failures, steered, steer_input;

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)
char __fastcall ProcessJoystickInput(int control, JOYINFOEX *info);
void __fastcall ApplyRacerSteering(struct Racer *bike, int direction, int lean);
void __fastcall ResetAxis(int control) { (void)control; CHECK(false); }
void __fastcall IntegrateBikeLeanAngle(struct Racer *bike, Angle angle, int input)
{
    (void)bike;
    steer_input = input;
    steered = (int)angle >> ANGLE_BYTE_SHIFT;
}

static int steer(int stick)
{
    JOYINFOEX info;
    memset(&info, 0, sizeof info);
    info.dwXpos = rr_joy_axis(stick, RR_PAD_LEFT_DEADZONE);
    info.dwYpos = RR_JOY_AXIS_CENTER;
    int direction = ProcessJoystickInput(2, &info) ? STEER_LEFT : ProcessJoystickInput(9, &info) ? STEER_RIGHT : STEER_NONE;
    steered = 0x7fff;
    ApplyRacerSteering(NULL, direction, 0);
    CHECK(steered != 0x7fff && steer_input == 0);
    if (steered > 32) steered = 32;
    if (steered < -32) steered = -32;
    return steered;
}

static bool reload(const char *path, int value)
{
    RRSettings *settings = NULL;
    bool ok = rr_settings_open(path, &settings) == RR_OK;
    if (ok && value >= 0) ok = rr_feature_flag_save(settings, "RR95SymmetricSteering", value != 0);
    ok = ok && rr95_symmetric_steering_startup(settings);
    if (settings) ok = rr_settings_close(settings) == RR_OK && ok;
    return ok;
}

static void table(const char *label)
{
    printf("%s: stick %%, left, right\n", label);
    for (int percent = 20; percent <= 100; percent += 10) {
        int stick = percent * 32767 / 100;
        printf("  %3d%% %4d %4d\n", percent, steer(-stick), steer(stick));
    }
}

int main(int argc, char **argv)
{
    const char *path = argc > 1 ? argv[1] : "symmetric-steering-test.ini";
    remove(path);
    g_aControlBindings[2 * 2] = 0x28;
    g_aControlBindings[9 * 2] = 0x26;
    CHECK(reload(path, -1) && rr95_symmetric_steering_enabled());
    table("on");
    int worst = 0, mirrored = 0, samples = 0;
    for (int stick = 0; stick <= 32767; stick += 64) {
        int left = steer(-stick), right = steer(stick);
        CHECK(left <= 0 && right >= 0);
        if (abs(left + right) > worst) worst = abs(left + right);
        mirrored += left == -right;
        ++samples;
    }
    CHECK(worst <= 1 && mirrored * 100 >= samples * 95);
    CHECK(steer(0) == 0 && steer(7848) == 0 && steer(-7848) == 0);
    CHECK(steer(7849) == 1 && steer(-7849) == -1);
    CHECK(steer(16384) == 12 && steer(-16384) == -12);
    CHECK(steer(32767) == 32 && steer(-32768) == -32);
    CHECK(rr95_symmetric_steering_value(0, 1234) == 1234);
    CHECK(rr95_symmetric_steering_value(9, 0x1000) == 0 && rr95_symmetric_steering_value(2, 0x6fff) == 25600);
    printf("on: %d of %d stick positions mirror exactly, worst difference %d\n", mirrored, samples, worst);

    CHECK(reload(path, 0) && !rr95_symmetric_steering_enabled());
    table("off");
    CHECK(steer(7849) == 9 && steer(-7849) == -1);
    CHECK(steer(16384) == 20 && steer(-16384) == -12);
    CHECK(steer(25600) == 32 && steer(-25600) == -24);
    CHECK(steer(32767) == 32 && steer(-32768) == -32);
    CHECK(rr95_symmetric_steering_value(9, 0x1000) == 0x1000 && rr95_symmetric_steering_value(2, 0x6fff) == 0x6fff);

    CHECK(reload(path, -1) && !rr95_symmetric_steering_enabled());
    CHECK(reload(path, 1) && rr95_symmetric_steering_enabled());
    remove(path);
    puts("Default-on mirrored stick steering, the original uneven steering when off, and the saved switch checked.");
    return failures ? 1 : 0;
}
