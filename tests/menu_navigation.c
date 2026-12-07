#include "../src/features/menu_navigation.h"
#include "../src/compat/menu_navigation_bridge.h"
#include "../src/settings/feature_flags.h"
#include <windows.h>
#include "MENUINPUT.H"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

static int failures, logs;

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)
void shim_log(const char *format, ...) { (void)format; ++logs; }
void shim_trace(const char *format, ...) { (void)format; }

static void place(MenuControl *c, DWORD id, int x, int y, int w, int h, int left, int right)
{
    memset(c, 0, sizeof *c);
    c->dwCtrlId = id;
    c->nX = x;
    c->nY = y;
    c->nW = w;
    c->nH = h;
    c->abNav[0] = (BYTE)left;
    c->abNav[1] = (BYTE)right;
    c->abNav[2] = 7;
    c->abNav[3] = 9;
    c->bEnabled = 1;
}

static void klub(MenuControl c[7])
{
    place(&c[0], 52, 80, 420, 200, 30, 1, 1);
    place(&c[1], 6, 360, 420, 200, 30, 0, 0);
    place(&c[2], 54, 80, 450, 200, 30, 3, 3);
    place(&c[3], 56, 360, 450, 200, 30, 2, 2);
    place(&c[4], 0, 0, 420, 80, 60, 0, 0);
    place(&c[5], 0, 280, 420, 80, 60, 0, 0);
    place(&c[6], 0, 560, 420, 80, 60, 0, 0);
}

static void tracks(MenuControl c[6])
{
    place(&c[0], 16, 0, 420, 213, 30, 4, 2);
    place(&c[1], 17, 0, 450, 213, 30, 5, 3);
    place(&c[2], 18, 213, 420, 213, 30, 0, 4);
    place(&c[3], 19, 213, 450, 213, 30, 1, 5);
    place(&c[4], 20, 426, 420, 214, 30, 2, 0);
    place(&c[5], 7, 426, 450, 214, 30, 3, 0);
}

static void walk(const MenuControl *c, int start, int side, int steps, int *out)
{
    int at = start;
    for (int i = 0; i < steps; ++i) {
        do at = c[at].abNav[side]; while (!c[at].bEnabled);
        out[i] = at;
    }
}

static bool reload(const char *path, int value)
{
    RRSettings *settings = NULL;
    bool ok = rr_settings_open(path, &settings) == RR_OK;
    if (ok && value >= 0) ok = rr_feature_flag_save(settings, "RR95MenuNavigation", value != 0);
    ok = ok && rr95_menu_nav_startup(settings);
    if (settings) ok = rr_settings_close(settings) == RR_OK && ok;
    return ok;
}

static void pad_pace(void)
{
    int counter=0, posts=0;
    for (uint64_t t=10000;t<12000;t+=10) {
        rr95_menu_nav_joy_tick_at(&counter,VK_RIGHT,0,t);
        posts+=counter==1;
    }
    CHECK(posts==26);
    printf("%s: a 2 s pad hold moves %d times\n",rr95_menu_nav_enabled()?"on":"off",posts);
    counter=0;
    rr95_menu_nav_joy_tick_at(&counter,VK_RIGHT,0,12010);CHECK(counter==1);
    rr95_menu_nav_joy_tick_at(&counter,VK_RIGHT,0,12259);CHECK(counter==2);
    rr95_menu_nav_joy_tick_at(&counter,VK_RIGHT,0,12260);CHECK(counter==1);
    rr95_menu_nav_joy_tick_at(&counter,VK_RIGHT,0,12329);CHECK(counter==2);
    rr95_menu_nav_joy_tick_at(&counter,VK_RIGHT,0,12330);CHECK(counter==1);
    rr95_menu_nav_joy_tick_at(&counter,VK_LEFT,0,12331);CHECK(counter==1);
    rr95_menu_nav_joy_tick_at(&counter,VK_RIGHT,0,12332);CHECK(counter==1);
    rr95_menu_nav_joy_tick_at(&counter,VK_LEFT,0,12333);CHECK(counter==1);
    for (uint64_t t=13000;t<14000;t+=40) {
        rr95_menu_nav_joy_tick_at(&counter,0,0,t);CHECK(counter==0);
        rr95_menu_nav_joy_tick_at(&counter,VK_LEFT,0,t+5);CHECK(counter==1);
        rr95_menu_nav_joy_tick_at(&counter,VK_LEFT,0,t+10);CHECK(counter==2);
    }
    int vertical=0;counter=0;
    rr95_menu_nav_joy_tick_at(&counter,VK_LEFT,0,20000);CHECK(counter==1);
    rr95_menu_nav_joy_tick_at(&vertical,VK_DOWN,1,20030);CHECK(vertical==1);
    rr95_menu_nav_joy_tick_at(&counter,VK_LEFT,0,20249);CHECK(counter==2);
    rr95_menu_nav_joy_tick_at(&vertical,VK_DOWN,1,20250);CHECK(vertical==2);
    rr95_menu_nav_joy_tick_at(&counter,VK_LEFT,0,20250);CHECK(counter==1);
    rr95_menu_nav_joy_tick_at(&vertical,VK_DOWN,1,20280);CHECK(vertical==1);
    rr95_menu_nav_joy_tick_at(&vertical,VK_UP,1,20281);CHECK(vertical==1);
    rr95_menu_nav_joy_tick_at(&counter,VK_LEFT,0,50000);CHECK(counter==1);
    rr95_menu_nav_joy_tick_at(&counter,VK_LEFT,0,50000);CHECK(counter==2);
    counter=0;
    rr95_menu_nav_joy_tick_at(&counter,VK_LEFT,0,50001);CHECK(counter==1);
}

int main(int argc, char **argv)
{
    const char *path = argc > 1 ? argv[1] : "menu-navigation-test.ini";
    remove(path);
    CHECK(reload(path, -1) && !rr95_menu_nav_enabled());
    CHECK(reload(path, 1) && rr95_menu_nav_enabled());
    CHECK(reload(path, -1) && rr95_menu_nav_enabled());

    MenuControl c[9];
    int seen[8];
    klub(c);
    CHECK(rr95_menu_nav_ring(c, 7) == 4);
    walk(c, 0, 1, 5, seen);
    CHECK(seen[0] == 1 && seen[1] == 2 && seen[2] == 3 && seen[3] == 0 && seen[4] == 1);
    walk(c, 0, 0, 5, seen);
    CHECK(seen[0] == 3 && seen[1] == 2 && seen[2] == 1 && seen[3] == 0 && seen[4] == 3);
    CHECK(c[0].abNav[2] == 7 && c[0].abNav[3] == 9 && c[4].abNav[0] == 0 && c[4].abNav[1] == 0);
    c[2].bEnabled = 0;
    walk(c, 1, 1, 2, seen);
    CHECK(seen[0] == 3 && seen[1] == 0);

    tracks(c);
    CHECK(rr95_menu_nav_ring(c, 6) == 6);
    walk(c, 0, 1, 7, seen);
    CHECK(seen[0] == 2 && seen[1] == 4 && seen[2] == 1 && seen[3] == 3 && seen[4] == 5 && seen[5] == 0 && seen[6] == 2);
    walk(c, 0, 0, 6, seen);
    CHECK(seen[0] == 5 && seen[1] == 3 && seen[2] == 1 && seen[3] == 4 && seen[4] == 2 && seen[5] == 0);

    for (int i = 0; i < 4; ++i) place(&c[i], 2 + i, i * 160, 420, 160, 60, (i + 3) % 4, (i + 1) % 4);
    CHECK(rr95_menu_nav_ring(c, 4) == 0);
    for (int i = 0; i < 6; ++i) place(&c[i], 70 + i, 0, 100 + i * 30, 200, 30, i, i);
    CHECK(rr95_menu_nav_ring(c, 6) == 0 && c[3].abNav[0] == 3 && c[3].abNav[1] == 3);
    CHECK(rr95_menu_nav_ring(NULL, 0) == 0);

    logs = 0;
    klub(c);
    rr95_menu_nav_screen(25, c, 7);
    rr95_menu_nav_screen(25, c, 7);
    CHECK(logs == 1 && c[1].abNav[1] == 2);

    const intptr_t repeat = (intptr_t)1 << 30;
    CHECK(!rr95_menu_nav_drop_at(WM_KEYDOWN, VK_RIGHT, 0, 0, 1000));
    CHECK(rr95_menu_nav_drop_at(WM_KEYDOWN, VK_RIGHT, repeat, 0, 1100));
    CHECK(rr95_menu_nav_drop_at(WM_KEYDOWN, VK_RIGHT, repeat, 0, 1249));
    CHECK(!rr95_menu_nav_drop_at(WM_KEYDOWN, VK_RIGHT, repeat, 0, 1250));
    CHECK(rr95_menu_nav_drop_at(WM_KEYDOWN, VK_LEFT, repeat, 0, 1400));
    CHECK(!rr95_menu_nav_drop_at(WM_KEYDOWN, VK_LEFT, 0, 0, 1410));
    CHECK(rr95_menu_nav_drop_at(WM_KEYDOWN, VK_NUMPAD6, repeat, 0, 1500));
    CHECK(!rr95_menu_nav_drop_at(WM_KEYDOWN, VK_RIGHT, repeat, 1, 1520));
    CHECK(!rr95_menu_nav_drop_at(WM_KEYDOWN, VK_RETURN, repeat, 0, 1530));
    CHECK(!rr95_menu_nav_drop_at(WM_KEYUP, VK_RIGHT, repeat, 0, 1540));
    int passed = 0;
    for (uint64_t t = 2000; t < 4000; t += 33) passed += !rr95_menu_nav_drop_at(WM_KEYDOWN, VK_DOWN, repeat, 0, t);
    CHECK(passed == 8);
    printf("on: a 2 s hold with repeats every 33 ms moves %d times\n", passed);
    pad_pace();

    CHECK(reload(path, 0) && !rr95_menu_nav_enabled());
    klub(c);
    CHECK(rr95_menu_nav_ring(c, 7) == 0 && c[1].abNav[1] == 0 && c[3].abNav[1] == 2);
    passed = 0;
    for (uint64_t t = 5000; t < 7000; t += 33) passed += !rr95_menu_nav_drop_at(WM_KEYDOWN, VK_DOWN, repeat, 0, t);
    CHECK(passed == 61);
    printf("off: the same hold moves %d times\n", passed);
    pad_pace();

    CHECK(reload(path, -1) && !rr95_menu_nav_enabled());
    CHECK(reload(path, 1) && rr95_menu_nav_enabled());
    remove(path);
    puts("Reading-order rings, unchanged keyboard pace, immediate pad taps/reversals and 70 ms held pad repeats with the switch on/off checked.");
    return failures ? 1 : 0;
}
