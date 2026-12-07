#include "menu_navigation.h"
#include "../settings/feature_flags.h"
#include "../shim/shim.h"
#include <windows.h>
#include "MENUINPUT.H"

enum { REPEAT_MS = 250, PAD_HOLD_MS = 250, PAD_REPEAT_MS = 70, MAX_RING = 32, SCREEN_LIMIT = 64 };

static bool enabled, logged[SCREEN_LIMIT], have_last;
static uint64_t key_due;
static RRMenuRepeat joy_repeat[2];

bool rr95_menu_nav_startup(RRSettings *settings)
{
    enabled = false;
    have_last = false;
    joy_repeat[0] = joy_repeat[1] = (RRMenuRepeat){0};
    return rr_feature_flag_load_default(settings, "RR95MenuNavigation", false, &enabled);
}

bool rr95_menu_nav_enabled(void) { return enabled; }

static bool reads_before(const MenuControl *a, const MenuControl *b)
{
    return a->nY != b->nY ? a->nY < b->nY : a->nX < b->nX;
}

int rr95_menu_nav_ring(void *pointer, int count)
{
    MenuControl *controls = pointer;
    int order[MAX_RING], n = 0, rows = 0, run = 0;
    bool wide = false;
    if (!enabled || !controls || count < 2 || count > MAX_RING) return 0;
    for (int i = 0; i < count; ++i) {
        const MenuControl *c = &controls[i];
        if (c->dwCtrlId && c->nW > 0 && c->nH > 0 && c->nX < 640 && c->nY < 480) order[n++] = i;
    }
    for (int i = 1; i < n; ++i)
        for (int j = i; j > 0 && reads_before(&controls[order[j]], &controls[order[j - 1]]); --j) {
            int swap = order[j];
            order[j] = order[j - 1];
            order[j - 1] = swap;
        }
    for (int i = 0; i < n; ++i) {
        if (!i || controls[order[i]].nY != controls[order[i - 1]].nY) {
            ++rows;
            run = 1;
        } else if (++run == 2) {
            wide = true;
        }
    }
    if (rows < 2 || !wide) return 0;
    for (int k = 0; k < n; ++k) {
        MenuControl *c = &controls[order[k]];
        c->abNav[0] = (BYTE)order[(k + n - 1) % n];
        c->abNav[1] = (BYTE)order[(k + 1) % n];
    }
    return n;
}

void rr95_menu_nav_screen(int screen, void *controls, int count)
{
    int ringed = rr95_menu_nav_ring(controls, count);
    if (ringed && screen >= 0 && screen < SCREEN_LIMIT && !logged[screen]) {
        logged[screen] = true;
        shim_log("menus: Left and Right walk all %d buttons of screen %d in reading order", ringed, screen);
    }
}

static bool arrow(uintptr_t key)
{
    return (key >= VK_LEFT && key <= VK_DOWN) || key == VK_NUMPAD2 || key == VK_NUMPAD4 || key == VK_NUMPAD6 ||
           key == VK_NUMPAD8;
}

int rr95_menu_nav_drop_at(unsigned message, uintptr_t key, intptr_t lparam, int cursor, uint64_t now_ms)
{
    if (!enabled || message != WM_KEYDOWN || cursor || !arrow(key)) return 0;
    bool repeat = (lparam & (1 << 30)) && have_last;
    if (repeat && now_ms < key_due) return 1;
    key_due = repeat && now_ms < key_due + REPEAT_MS ? key_due + REPEAT_MS : now_ms + REPEAT_MS;
    have_last = true;
    return 0;
}

int rr95_menu_nav_drop(unsigned message, uintptr_t key, intptr_t lparam, int cursor)
{
    return rr95_menu_nav_drop_at(message, key, lparam, cursor, GetTickCount64());
}

bool rr95_menu_nav_repeat_at(RRMenuRepeat *repeat, int direction, uint64_t now_ms)
{
    if (!direction) {
        *repeat = (RRMenuRepeat){0};
    } else if (direction != repeat->direction) {
        repeat->direction = direction;
        repeat->due = now_ms + PAD_HOLD_MS;
        return true;
    } else if (now_ms >= repeat->due) {
        repeat->due = now_ms < repeat->due + PAD_REPEAT_MS ? repeat->due + PAD_REPEAT_MS : now_ms + PAD_REPEAT_MS;
        return true;
    }
    return false;
}

void rr95_menu_nav_joy_tick_at(int *counter, int direction, int axis, uint64_t now_ms)
{
    axis &= 1;
    if (!*counter) joy_repeat[axis] = (RRMenuRepeat){0};
    bool step = rr95_menu_nav_repeat_at(&joy_repeat[axis], direction, now_ms);
    *counter = !direction ? 0 : step ? 1 : 2;
    if (step) shim_trace("pad menu: axis %d key %d at %llu ms", axis, direction, (unsigned long long)now_ms);
}

void rr95_menu_nav_joy_tick(int *counter, int direction, int axis)
{
    rr95_menu_nav_joy_tick_at(counter, direction, axis, GetTickCount64());
}
