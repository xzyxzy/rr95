#include "bike_menu_order.h"
#include "../settings/feature_flags.h"
#include "../settings/settings_schema.h"
#include <windows.h>
#include <string.h>
#include "FRONTEND.H"

void shim_log(const char *format, ...);

enum { BIKES = 5, SLOTS = 6, NAV_LINKS = 6 };

typedef struct Shop {
    const char *name, *setting;
    int screen;
    MenuControl *controls;
    DWORD order[BIKES];
} Shop;

static const Shop shops[RR_BIKE_SHOP_COUNT] = {
    {"Rat", "RR95BikeMenuOrderRat", MENU_SCREEN_RAT, g_ratShowroomControls, {100, 96, 98, 97, 99}},
    {"Sport", "RR95BikeMenuOrderSport", MENU_SCREEN_SPORT, g_sportShowroomControls, {103, 104, 102, 105, 101}},
    {"Super", "RR95BikeMenuOrderSuper", MENU_SCREEN_SUPER, g_superShowroomControls, {107, 110, 106, 108, 109}},
};

static MenuControl shipped[RR_BIKE_SHOP_COUNT][SLOTS];
static int shipped_focus[RR_BIKE_SHOP_COUNT];
static bool captured;
static RRBikeMenuOrder current[RR_BIKE_SHOP_COUNT];

static bool arrange(const Shop *shop, RRBikeMenuOrder choice)
{
    MenuControl grid[SLOTS];
    int record_at[SLOTS];
    MenuControl *controls = shop->controls;
    memcpy(grid, controls, sizeof grid);
    if (grid[BIKES].dwCtrlId != 90) return false;
    record_at[BIKES] = BIKES;
    for (int slot = 0; slot < BIKES; ++slot) {
        DWORD id = shop->order[choice == RR_BIKE_MENU_ORDER_RIGHT_TO_LEFT ? BIKES - 1 - slot : slot];
        int record = 0;
        while (record < BIKES && grid[record].dwCtrlId != id) ++record;
        if (record == BIKES) return false;
        record_at[slot] = record;
    }
    for (int slot = 0; slot < SLOTS; ++slot)
        for (int link = 0; link < NAV_LINKS; ++link)
            if (grid[slot].abNav[link] >= SLOTS) return false;
    for (int slot = 0; slot < SLOTS; ++slot) {
        MenuControl *control = &controls[record_at[slot]];
        control->nX = grid[slot].nX;
        control->nY = grid[slot].nY;
        control->nW = grid[slot].nW;
        for (int link = 0; link < NAV_LINKS; ++link) control->abNav[link] = (BYTE)record_at[grid[slot].abNav[link]];
    }
    MenuScreenState *screen = &g_aMenuScreens[shop->screen];
    if (screen->nFocus >= 0 && screen->nFocus < SLOTS) screen->nFocus = record_at[screen->nFocus];
    return true;
}

static RRStatus load(RRSettingsKey *key, const Shop *shop, RRBikeMenuOrder *choice)
{
    uint32_t stored = 0;
    RRStatus found = rr_feature_choice_get(key, shop->setting, RR_BIKE_MENU_ORDER_COUNT, &stored);
    *choice = RR_BIKE_MENU_ORDER_ORIGINAL;
    if (found == RR_ERROR_NOT_FOUND) return rr_feature_value_put(key, shop->setting, RR_BIKE_MENU_ORDER_ORIGINAL, false);
    if (found == RR_OK) *choice = (RRBikeMenuOrder)stored;
    else shim_log("bike shops: unreadable %s menu order, using the original order", shop->name);
    return RR_OK;
}

bool rr95_bike_menu_order_startup(RRSettings *settings)
{
    if (!captured) {
        for (int i = 0; i < RR_BIKE_SHOP_COUNT; ++i) {
            memcpy(shipped[i], shops[i].controls, sizeof shipped[i]);
            shipped_focus[i] = g_aMenuScreens[shops[i].screen].nFocus;
        }
        captured = true;
    }
    RRBikeMenuOrder choice[RR_BIKE_SHOP_COUNT];
    for (int i = 0; i < RR_BIKE_SHOP_COUNT; ++i) {
        memcpy(shops[i].controls, shipped[i], sizeof shipped[i]);
        g_aMenuScreens[shops[i].screen].nFocus = shipped_focus[i];
        current[i] = choice[i] = RR_BIKE_MENU_ORDER_ORIGINAL;
    }
    if (!settings) return false;
    RRSettingsKey *key = NULL;
    RRStatus status = rr_settings_open_key(settings, RR_SCHEMA_KEY, true, &key);
    if (status != RR_OK) return false;
    for (int i = 0; i < RR_BIKE_SHOP_COUNT && status == RR_OK; ++i) status = load(key, &shops[i], &choice[i]);
    rr_settings_close_key(key);
    if (status != RR_OK || rr_settings_flush(settings) != RR_OK) return false;
    for (int i = 0; i < RR_BIKE_SHOP_COUNT; ++i) {
        if (choice[i] == RR_BIKE_MENU_ORDER_ORIGINAL) continue;
        const char *way = choice[i] == RR_BIKE_MENU_ORDER_LEFT_TO_RIGHT ? "left to right" : "right to left";
        if (arrange(&shops[i], choice[i])) {
            current[i] = choice[i];
            shim_log("bike shops: %s menu lists the bikes %s as they stand in the picture", shops[i].name, way);
        } else {
            shim_log("bike shops: %s menu not as expected, left in its original order", shops[i].name);
        }
    }
    return true;
}

RRBikeMenuOrder rr95_bike_menu_order_choice(RRBikeShop shop)
{
    return shop >= 0 && shop < RR_BIKE_SHOP_COUNT ? current[shop] : RR_BIKE_MENU_ORDER_ORIGINAL;
}
