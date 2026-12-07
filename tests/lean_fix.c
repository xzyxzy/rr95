#include "../src/features/lean_fix.h"
#include "../src/compat/lean_fix_bridge.h"
#include "../src/settings/feature_flags.h"
#include <windows.h>
#include "RECORDS.H"
#include "BIKECONTROL.H"
#include "native_120hz_stubs.h"

#include <stdio.h>
#include <string.h>

static int failures, sine;

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)
int __fastcall GetSineForAngle(DWORD angle) { (void)angle; return sine; }

static int lean_after(int target, int start, int input)
{
    struct Racer bike;
    memset(&bike, 0, sizeof bike);
    bike.nSpeed = 256;
    bike.nLeanToLateral = 256;
    bike.nLeanLimit = 100000;
    bike.nLeanInStep = 100;
    bike.nLeanOutStep = 100;
    bike.nElapsed = 1;
    bike.nLeanGainWith = 512;
    bike.nLeanGainAgainst = 128;
    bike.nSteerLean = start;
    sine = target * 256;
    IntegrateBikeLeanAngle(&bike, 0x100, input);
    CHECK(bike.nPrevSteerLean == start);
    return bike.nSteerLean;
}

static bool reload(const char *path, int value)
{
    RRSettings *settings = NULL;
    bool ok = rr_settings_open(path, &settings) == RR_OK;
    if (ok && value >= 0) ok = rr_feature_flag_save(settings, "RR95LeanFix", value != 0);
    ok = ok && rr95_lean_fix_startup(settings);
    if (settings) ok = rr_settings_close(settings) == RR_OK && ok;
    return ok;
}

int main(int argc, char **argv)
{
    const char *path = argc > 1 ? argv[1] : "lean-fix-test.ini";
    remove(path);
    CHECK(reload(path, -1) && rr95_lean_fix_enabled());

    CHECK(lean_after(10000, 0, 1) == 200);
    CHECK(lean_after(-10000, 0, -1) == -200);
    CHECK(lean_after(10000, 0, -1) == 50);
    CHECK(lean_after(-10000, 0, 1) == -50);
    CHECK(lean_after(10000, 0, 0) == 100);
    CHECK(lean_after(-10000, 0, 0) == -100);
    CHECK(lean_after(150, 100, 1) == 150);
    CHECK(lean_after(-150, -100, -1) == -150);

    CHECK(reload(path, 0) && !rr95_lean_fix_enabled());
    CHECK(lean_after(10000, 0, 1) == 300);
    CHECK(lean_after(-10000, 0, -1) == -300);
    CHECK(lean_after(10000, 0, -1) == 50);
    CHECK(lean_after(-10000, 0, 1) == -50);
    CHECK(lean_after(10000, 0, 0) == 100);
    CHECK(lean_after(-10000, 0, 0) == -100);
    CHECK(lean_after(150, 100, 1) == 150);
    CHECK(lean_after(-150, -100, -1) == -150);

    CHECK(reload(path, -1) && !rr95_lean_fix_enabled());
    CHECK(reload(path, 1) && rr95_lean_fix_enabled());
    remove(path);
    puts("Default-on single lean step, the original double step when off, and the saved switch checked.");
    return failures ? 1 : 0;
}
