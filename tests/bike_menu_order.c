#include "../src/features/bike_menu_order.h"
#include <windows.h>
#include "FRONTEND.H"

#include <stdio.h>
#include <string.h>

static int failures;
static bool quiet;

#define CHECK(x) do { if (!(x)) { if (!quiet) fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)

enum { SHOPS = 3, BIKES = 5, SLOTS = 6, MODES = RR_BIKE_MENU_ORDER_COUNT };

MenuScreenState g_aMenuScreens[MENU_SCREEN_COUNT];
BYTE g_abLocalPlayer[32];
BYTE g_bUnsavedChanges;
char g_szDynamicText[512];
static char *locale[512];
char **g_pLocaleStrings = locale;
static const char *last_video;

void shim_log(const char *format, ...) { (void)format; }
DWORD __fastcall PlayVideoClip(const char *pszVideo, int nVariants, DWORD dwFlags)
{
    (void)nVariants;
    (void)dwFlags;
    last_video = pszVideo;
    return 0;
}
void __fastcall DrawDialogMessage(int nId, DWORD dwFlags) { (void)nId; (void)dwFlags; }
void __fastcall DrawControlHelpText(MenuControl *pControl) { (void)pControl; }
DWORD __fastcall OnLeaveBikeShowcase(MenuControl *pControl) { (void)pControl; return 0; }

typedef struct Purchase {
    DWORD id;
    const char *video;
    char price[sizeof g_szDynamicText];
    BYTE bike;
    DWORD cash, flags, help, next;
} Purchase;

static MenuControl *const tables[SHOPS] = {g_ratShowroomControls, g_sportShowroomControls, g_superShowroomControls};
static const int screens[SHOPS] = {MENU_SCREEN_RAT, MENU_SCREEN_SPORT, MENU_SCREEN_SUPER};
static const char *const keys[SHOPS] = {"bike_menu_order_rat", "bike_menu_order_sport", "bike_menu_order_super"};
static const char *const words[MODES] = {"original", "left_to_right", "right_to_left"};
static const char *const pictures[SHOPS][BIKES] = {
    {"Rat/Killer", "Rat/Banzai", "Rat/Kamikaze", "Rat/Corsair", "Rat/Perro"},
    {"Sport/Stiletto", "Sport/DMG", "Sport/Kamikaze", "Sport/Perro", "Sport/Diablo"},
    {"Super/Diablo", "Super/Kamikaze", "Super/Banzai", "Super/Stiletto", "Super/Corsair"},
};

static MenuControl shipped[SHOPS][SLOTS];
static int shipped_focus[SHOPS];
static Purchase before[SHOPS][BIKES];

static Purchase buy(MenuControl *control)
{
    Purchase result = {control->dwCtrlId, NULL, "", 0, 0, control->dwDrawFlags, control->dwHelpId,
                       (DWORD)control->nNextScreen};
    last_video = NULL;
    g_szDynamicText[0] = 0;
    memset(g_abLocalPlayer, 0, sizeof g_abLocalPlayer);
    *(DWORD *)(g_abLocalPlayer + PLAYER_CASH) = 1000000;
    CHECK(OnShowroomBikeSelected(control) == MENU_SCREEN_BIKE);
    result.video = last_video;
    snprintf(result.price, sizeof result.price, "%s", g_szDynamicText);
    g_bikeShowcaseControls[0].bEnabled = 1;
    OnBuyBike(&g_bikeShowcaseControls[0]);
    result.bike = g_abLocalPlayer[PLAYER_BIKE];
    result.cash = *(DWORD *)(g_abLocalPlayer + PLAYER_CASH);
    return result;
}

static bool write_ini(const char *path, const char *const value[SHOPS])
{
    FILE *file = fopen(path, "w");
    if (!file) return false;
    fputs("[Features]\n", file);
    for (int shop = 0; shop < SHOPS; ++shop)
        if (value[shop]) fprintf(file, "%s = %s\n", keys[shop], value[shop]);
    return fclose(file) == 0;
}

static bool reload(const char *path, const char *const value[SHOPS])
{
    RRSettings *settings = NULL;
    remove(path);
    bool ok = write_ini(path, value) && rr_settings_open(path, &settings) == RR_OK;
    ok = ok && rr95_bike_menu_order_startup(settings);
    if (settings) ok = rr_settings_close(settings) == RR_OK && ok;
    return ok;
}

static bool file_has(const char *path, const char *text)
{
    static char data[65536];
    FILE *file = fopen(path, "rb");
    if (!file) return false;
    size_t size = fread(data, 1, sizeof data - 1, file);
    fclose(file);
    data[size] = 0;
    return strstr(data, text) != NULL;
}

static int slot_of(const MenuControl *control)
{
    return (control->nY == 450 ? 3 : 0) + (control->nX == 0 ? 0 : control->nX == 213 ? 1 : control->nX == 426 ? 2 : 9);
}

static const char *video_at(int shop, int slot)
{
    for (int record = 0; record < SLOTS; ++record)
        if (slot_of(&tables[shop][record]) == slot) return record < BIKES ? buy(&tables[shop][record]).video : "Showroom";
    return "missing";
}

static void check_walk(int shop, const char *const expected[BIKES])
{
    const MenuControl *controls = tables[shop];
    int focus = g_aMenuScreens[screens[shop]].nFocus;
    CHECK(slot_of(&controls[focus]) == 0);
    for (int slot = 0; slot < BIKES; ++slot) CHECK(!strcmp(video_at(shop, slot), expected[slot]));
    CHECK(!strcmp(video_at(shop, BIKES), "Showroom"));
    int record = focus;
    for (int step = 0; step < SLOTS; ++step) {
        CHECK(slot_of(&controls[record]) == step);
        record = controls[record].abNav[4];
    }
    CHECK(record == focus);
    record = focus;
    for (int step = 0; step < 3; ++step) {
        CHECK(slot_of(&controls[record]) == step);
        CHECK(slot_of(&controls[controls[record].abNav[3]]) == step + 3);
        record = controls[record].abNav[1];
    }
    CHECK(record == focus);
}

static void expected_walk(int shop, RRBikeMenuOrder mode, const char *out[BIKES])
{
    for (int slot = 0; slot < BIKES; ++slot)
        out[slot] = pictures[shop][mode == RR_BIKE_MENU_ORDER_RIGHT_TO_LEFT ? BIKES - 1 - slot : slot];
}

static void check_shop(int shop, RRBikeMenuOrder mode)
{
    CHECK(rr95_bike_menu_order_choice((RRBikeShop)shop) == mode);
    if (mode == RR_BIKE_MENU_ORDER_ORIGINAL) {
        CHECK(!memcmp(shipped[shop], tables[shop], sizeof shipped[shop]));
        CHECK(g_aMenuScreens[screens[shop]].nFocus == shipped_focus[shop]);
    } else {
        const char *walk[BIKES];
        expected_walk(shop, mode, walk);
        check_walk(shop, walk);
    }
    for (int record = 0; record < BIKES; ++record) {
        Purchase a = before[shop][record], b = buy(&tables[shop][record]);
        CHECK(a.id == b.id && a.bike == b.bike && a.cash == b.cash && a.flags == b.flags && a.help == b.help &&
              a.next == b.next);
        CHECK(a.video && b.video && !strcmp(a.video, b.video) && !strcmp(a.price, b.price));
    }
    for (int record = 0; record < SLOTS; ++record) {
        MenuControl a = shipped[shop][record], b = tables[shop][record];
        a.nX = b.nX;
        a.nY = b.nY;
        a.nW = b.nW;
        memcpy(a.abNav, b.abNav, sizeof a.abNav);
        CHECK(!memcmp(&a, &b, sizeof a));
    }
}

static void check_wrong_order_fails(void)
{
    int kept = failures;
    const char *walk[BIKES];
    expected_walk(0, RR_BIKE_MENU_ORDER_RIGHT_TO_LEFT, walk);
    quiet = true;
    check_walk(0, walk);
    quiet = false;
    int caught = failures - kept;
    failures = kept;
    CHECK(caught > 0);
}

int main(int argc, char **argv)
{
    const char *path = argc > 1 ? argv[1] : "bike-menu-order-test.ini";
    static char price[] = "%u";
    for (size_t i = 0; i < sizeof locale / sizeof locale[0]; ++i) locale[i] = price;
    for (int shop = 0; shop < SHOPS; ++shop) {
        memcpy(shipped[shop], tables[shop], sizeof shipped[shop]);
        shipped_focus[shop] = g_aMenuScreens[screens[shop]].nFocus;
        for (int record = 0; record < BIKES; ++record) before[shop][record] = buy(&tables[shop][record]);
    }
    CHECK(before[0][2].bike == 3 && !strcmp(before[0][2].video, "Rat/Killer"));
    CHECK(before[1][0].bike == 10 && !strcmp(before[1][0].video, "Sport/Diablo"));
    CHECK(before[2][4].bike == 8 && !strcmp(before[2][4].video, "Super/Kamikaze"));
    CHECK(before[0][2].price[0] && before[0][2].cash < 1000000);

    const char *const missing[SHOPS] = {NULL, NULL, NULL};
    CHECK(reload(path, missing));
    for (int shop = 0; shop < SHOPS; ++shop) check_shop(shop, RR_BIKE_MENU_ORDER_ORIGINAL);
    CHECK(file_has(path, "bike_menu_order_rat = original"));
    CHECK(file_has(path, "bike_menu_order_sport = original"));
    CHECK(file_has(path, "bike_menu_order_super = original"));

    int combinations = 0;
    for (int rat = 0; rat < MODES; ++rat)
        for (int sport = 0; sport < MODES; ++sport)
            for (int super = 0; super < MODES; ++super) {
                const int mode[SHOPS] = {rat, sport, super};
                const char *const value[SHOPS] = {words[rat], words[sport], words[super]};
                CHECK(reload(path, value));
                for (int shop = 0; shop < SHOPS; ++shop) check_shop(shop, (RRBikeMenuOrder)mode[shop]);
                ++combinations;
            }
    CHECK(combinations == 27);

    const char *const ltr[SHOPS] = {"left_to_right", "left_to_right", "left_to_right"};
    CHECK(reload(path, ltr));
    check_wrong_order_fails();

    const char *const bad[SHOPS] = {"sideways", "right_to_left", "2"};
    CHECK(reload(path, bad));
    check_shop(0, RR_BIKE_MENU_ORDER_ORIGINAL);
    check_shop(1, RR_BIKE_MENU_ORDER_RIGHT_TO_LEFT);
    check_shop(2, RR_BIKE_MENU_ORDER_RIGHT_TO_LEFT);
    CHECK(file_has(path, "bike_menu_order_rat = original"));

    CHECK(reload(path, missing));
    for (int shop = 0; shop < SHOPS; ++shop) check_shop(shop, RR_BIKE_MENU_ORDER_ORIGINAL);
    remove(path);
    printf("%d combinations: original leaves each shop as shipped, left_to_right and right_to_left follow the "
           "picture, and every bike still buys the same bike.\n", combinations);
    return failures ? 1 : 0;
}
