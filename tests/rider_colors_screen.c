#include "../src/features/rider_colors_screen.c"

static int failures, writes;
static bool auto_spin, fail_write;
static uint64_t now;

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)

uint64_t rr95_now_ms(void) { return now; }
bool rr95_rider_colors_auto_spin(void) { return auto_spin; }
bool rr95_rider_colors_set_auto_spin(bool on)
{
    ++writes;
    if (fail_write) return false;
    auto_spin = on;
    return true;
}
const char *rr95_rider_colors_text(RRRiderColorsText text)
{
    switch (text) {
    case RR_RIDER_MOVE: return "Move";
    case RR_RIDER_SELECT: return "Select";
    case RR_RIDER_MOVE_COLOR: return "Move Color";
    case RR_RIDER_TURN: return "Turn";
    case RR_RIDER_HUE: return "Hue";
    case RR_RIDER_SPIN: return "Spin";
    case RR_RIDER_DONE: return "Done";
    case RR_RIDER_DELETE: return "Delete";
    case RR_RIDER_KEEP_EDITING: return "Keep Editing";
    case RR_RIDER_LEAVE: return "Leave";
    case RR_RIDER_CHANGE: return "Change";
    default: return "Save failed";
    }
}
int rr95_rider_colors_spin_delay(int angle) { (void)angle; return RR95_SPIN_STEP_MS; }

static RRLiveryContext stub_context;
const RRLiveryContext *rr95_rider_colors_context(void) { return &stub_context; }
void rr95_rider_colors_preview(const RRLivery *livery, uint8_t out[256])
{
    (void)livery;
    for (int i = 0; i < 256; ++i) out[i] = (uint8_t)i;
}
char **g_pLocaleStrings;
void shim_trace(const char *format, ...) { (void)format; }
bool rr_input_source_controller(void) { return false; }
char *rr_display_text(RRDisplayText id) { (void)id; return ""; }
bool rr95_rider_colors_choose(const RRLivery *livery) { (void)livery; return true; }
bool rr95_rider_colors_slot(int slot, RRLivery *out) { (void)slot; (void)out; return false; }
bool rr95_rider_colors_store_slot(int slot, const RRLivery *livery) { (void)slot; (void)livery; return false; }
bool rr95_rider_colors_clear_slot(int slot) { (void)slot; return false; }
int panel_pad_direction(bool negative, bool positive, int axis)
{
    if (negative != positive) return negative ? -1 : 1;
    return axis <= -PANEL_STICK_THRESHOLD ? -1 : axis >= PANEL_STICK_THRESHOLD ? 1 : 0;
}

double panel_unit = 1;
int panel_u(double value) { return (int)lround(value * panel_unit); }
bool panel_ensure_canvas(int width, int height) { return width > 0 && height > 0; }
int panel_text_width(const char *text, int face, int px) { (void)face; return (int)strlen(text) * px * 9 / 20; }
void panel_text(const char *value, int x0, int y0, int x1, int y1, int face, int px, uint32_t color, UINT format)
{
    (void)value, (void)x0, (void)y0, (void)x1, (void)y1, (void)face, (void)px, (void)color, (void)format;
}
int panel_glyph(const char *name, int x, int y, int height, bool draw)
{
    (void)name, (void)x, (void)y, (void)draw;
    return height;
}
int panel_keycap(int x, int y, const char *label, bool draw)
{
    (void)x, (void)y, (void)draw;
    return (int)strlen(label) * panel_u(8);
}
int panel_arrows(int x, int y, bool draw)
{
    (void)x, (void)y, (void)draw;
    return panel_u(44);
}
int panel_key(int x, int y, PanelKey key, bool pad, RRPadType type, bool draw)
{
    (void)x, (void)y, (void)type, (void)draw;
    if (key == PANEL_KEY_MOVE) return pad ? panel_u(22) : 4 * panel_u(22) + 3 * panel_u(1);
    if (key == PANEL_KEY_TURN || key == PANEL_KEY_ADJUST) return 2 * panel_u(22) + panel_u(2);
    return panel_u(22);
}

static bool close_to(float a, float b)
{
    return fabsf(a - b) < 1e-4f;
}

static const float *helmet(void)
{
    return screen.hsv[RR_LIVERY_HELMET];
}

static void start(bool full, float h, float s, float v, int item)
{
    screen.full = full;
    screen.ask = ASK_NONE;
    screen.open_part = RR_LIVERY_HELMET;
    rr95_livery_original(&screen.draft);
    uint32_t rgb = rr95_livery_hsv_rgb(h, s, v);
    screen.draft.parts[RR_LIVERY_HELMET] = (RRPartPaint){RR_PAINT_COLOR, 0, 0, rgb};
    screen.draft.off = false;
    float *hsv = screen.hsv[RR_LIVERY_HELMET];
    hsv[0] = h, hsv[1] = s, hsv[2] = v;
    screen.hsv_rgb[RR_LIVERY_HELMET] = rgb;
    screen.hsv_known[RR_LIVERY_HELMET] = true;
    screen.item = item;
    screen.sub = 0;
    screen.column = 1;
    memset(&screen.keys, 0, sizeof screen.keys);
    memset(&screen.input, 0, sizeof screen.input);
    screen.glide_item = -1;
    screen.glide_last = 0;
    screen.key_repeat = false;
    screen.grabbed = item == ITEM_SQUARE || item == ITEM_HUE;
    screen.editing = false;
    screen.top_column = 1;
    screen.held = 0;
    screen.hue_dir = 0;
    screen.turn_mouse = 0;
    screen.done = false;
}

static void hold(uint64_t from, uint64_t to)
{
    for (uint64_t t = from; t <= to; t += 8) glide(t);
}

static void taps(void)
{
    start(true, 300, 0.5f, 0.5f, ITEM_SQUARE);
    key(VK_RIGHT);
    CHECK(close_to(helmet()[1], 0.51f) && close_to(helmet()[2], 0.5f));
    key(VK_UP);
    CHECK(close_to(helmet()[2], 0.51f));
    key(VK_LEFT);
    key(VK_DOWN);
    CHECK(close_to(helmet()[1], 0.5f) && close_to(helmet()[2], 0.5f) && screen.item == ITEM_SQUARE);
    const RRPartPaint *paint = &screen.draft.parts[RR_LIVERY_HELMET];
    CHECK(paint->source == RR_PAINT_COLOR && paint->brightness == 0 &&
          paint->rgb == rr95_livery_hsv_rgb(helmet()[0], helmet()[1], helmet()[2]));
    screen.key_repeat = true;
    key(VK_RIGHT);
    key(VK_NUMPAD8);
    screen.key_repeat = false;
    CHECK(close_to(helmet()[1], 0.5f) && close_to(helmet()[2], 0.5f));
    key(VK_NUMPAD6);
    CHECK(close_to(helmet()[1], 0.51f));
    apply_pad((PanelPadStep){0, 1, 0, true}, 0, true);
    CHECK(close_to(helmet()[1], 0.51f));
    apply_pad((PanelPadStep){0, 1, 0, false}, 0, true);
    apply_pad((PanelPadStep){0, 0, -1, false}, 0, true);
    CHECK(close_to(helmet()[1], 0.52f) && close_to(helmet()[2], 0.51f));
    key(VK_OEM_PLUS);
    CHECK(paint->brightness == 0 && close_to(helmet()[0], 302) && close_to(helmet()[1], 0.52f) &&
          screen.item == ITEM_SQUARE);

    start(true, 10, 1, 1, ITEM_HUE);
    key(VK_LEFT);
    CHECK(close_to(helmet()[0], 8) && close_to(helmet()[1], 1) && close_to(helmet()[2], 1));
    start(true, 0, 1, 1, ITEM_HUE);
    key(VK_LEFT);
    CHECK(close_to(helmet()[0], 358));
    start(true, 359.5f, 1, 1, ITEM_HUE);
    key(VK_RIGHT);
    CHECK(close_to(helmet()[0], 360));
    key(VK_RIGHT);
    CHECK(close_to(helmet()[0], 2));
    CHECK(screen.draft.parts[RR_LIVERY_HELMET].rgb == rr95_livery_hsv_rgb(2, 1, 1));
}

static void holds(void)
{
    start(true, 300, 0, 0.5f, ITEM_SQUARE);
    screen.keys.held[screen.keys.count++] = VK_RIGHT;
    hold(1000, 1240);
    CHECK(helmet()[1] == 0);
    hold(1248, 1500);
    float s1 = helmet()[1];
    hold(1508, 1600);
    float s2 = helmet()[1];
    hold(1608, 2400);
    float s3 = helmet()[1];
    hold(2408, 2500);
    float s4 = helmet()[1];
    CHECK(s1 > 0.045f && s1 < 0.06f);
    CHECK(s2 - s1 < s4 - s3);
    CHECK(s4 - s3 > 0.068f && s4 - s3 < 0.076f);
    CHECK(s4 > 0.6f && s4 < 0.8f && close_to(helmet()[2], 0.5f) && close_to(helmet()[0], 300));
    hold(2508, 4000);
    CHECK(helmet()[1] == 1 && screen.item == ITEM_SQUARE);
    screen.keys.count = 0;
    hold(4008, 4100);
    CHECK(helmet()[1] == 1);

    start(true, 300, 0.5f, 0.5f, ITEM_SQUARE);
    screen.keys.held[screen.keys.count++] = VK_LEFT;
    screen.keys.held[screen.keys.count++] = VK_UP;
    hold(1000, 1600);
    CHECK(helmet()[1] < 0.5f && close_to(0.5f - helmet()[1], helmet()[2] - 0.5f));
    screen.keys.blocked = true;
    float s = helmet()[1];
    hold(1608, 1800);
    CHECK(helmet()[1] == s);

    start(true, 100, 0.5f, 0.5f, ITEM_HUE);
    screen.keys.held[screen.keys.count++] = VK_UP;
    hold(1000, 2000);
    CHECK(close_to(helmet()[0], 100) && close_to(helmet()[2], 0.5f));
    screen.keys.held[0] = VK_RIGHT;
    hold(2008, 3000);
    CHECK(helmet()[0] > 175 && helmet()[0] < 185);

    start(false, 300, 0.5f, 0.5f, ITEM_GRID);
    screen.keys.held[screen.keys.count++] = VK_RIGHT;
    hold(1000, 2000);
    CHECK(close_to(helmet()[1], 0.5f));
}

static void sticks(void)
{
    start(true, 300, 0.2f, 0.5f, ITEM_SQUARE);
    screen.input.pad.connected = true;
    screen.input.pad.axes[RR_PAD_LEFT_X] = 32767;
    hold(1000, 1100);
    float full = helmet()[1] - 0.2f;
    CHECK(full > 0.01f && full < 0.04f);
    start(true, 300, 0.2f, 0.5f, ITEM_SQUARE);
    screen.input.pad.connected = true;
    screen.input.pad.axes[RR_PAD_LEFT_X] = 6000 + (32767 - 6000) / 2;
    hold(1000, 1100);
    float half = helmet()[1] - 0.2f;
    CHECK(half > 0 && half < full / 3);
    start(true, 300, 0.2f, 0.5f, ITEM_SQUARE);
    screen.input.pad.connected = true;
    screen.input.pad.axes[RR_PAD_LEFT_X] = 5000;
    screen.input.pad.axes[RR_PAD_LEFT_Y] = 32767;
    hold(1000, 1500);
    CHECK(close_to(helmet()[1], 0.2f) && helmet()[2] < 0.4f);
    start(true, 300, 0.2f, 0.5f, ITEM_SQUARE);
    screen.input.pad.connected = true;
    screen.input.pad.buttons = 1u << RR_PAD_DPAD_UP;
    hold(1000, 1200);
    CHECK(close_to(helmet()[2], 0.5f));
    hold(1208, 1600);
    CHECK(helmet()[2] > 0.5f && close_to(helmet()[1], 0.2f));
}

static void moves(void)
{
    start(true, 300, 0.5f, 1, ITEM_SQUARE);
    screen.grabbed = false;
    key(VK_UP);
    CHECK(screen.item == ITEM_HUE && close_to(helmet()[2], 1));
    key(VK_DOWN);
    CHECK(screen.item == ITEM_SQUARE);
    start(true, 300, 0.5f, 0.0f, ITEM_SQUARE);
    screen.grabbed = false;
    key(VK_DOWN);
    CHECK(screen.item == ITEM_GRID && screen.sub == 1);
    key(VK_DOWN);
    CHECK(screen.item == ITEM_GRID && screen.sub == 17 &&
          screen.draft.parts[RR_LIVERY_HELMET].rgb == rr95_livery_hsv_rgb(300, 0.5f, 0.0f));
    key(VK_RIGHT);
    CHECK(screen.sub == 18);
    key(VK_UP);
    CHECK(screen.item == ITEM_GRID && screen.sub == 2);
    key(VK_UP);
    CHECK(screen.item == ITEM_SQUARE);
    screen.item = ITEM_GRID;
    screen.sub = 15;
    key(VK_RIGHT);
    CHECK(screen.sub == 0);
    screen.sub = 16;
    key(VK_DOWN);
    CHECK(screen.item == ITEM_SAVE);
    start(true, 300, 0.5f, 0.5f, ITEM_PARTS);
    screen.sub = RR_LIVERY_HELMET;
    key(VK_DOWN);
    CHECK(screen.item == ITEM_HUE);
    screen.item = ITEM_PARTS;
    key(VK_RETURN);
    CHECK(screen.item == ITEM_SQUARE && !screen.grabbed);
    key(VK_RETURN);
    CHECK(screen.item == ITEM_SQUARE && screen.grabbed && screen.open_part == RR_LIVERY_HELMET);

    start(true, 300, 0.5f, 0.5f, ITEM_SQUARE);
    screen.draft.parts[RR_LIVERY_HELMET] = (RRPartPaint){RR_PAINT_CURRENT, RR_LIVERY_OWN_ROW, -2, 0};
    screen.hsv_known[RR_LIVERY_HELMET] = false;
    rebuild();
    CHECK(screen.hsv_known[RR_LIVERY_HELMET]);
    key(VK_RIGHT);
    const RRPartPaint *paint = &screen.draft.parts[RR_LIVERY_HELMET];
    CHECK(paint->source == RR_PAINT_COLOR && paint->brightness == 0 &&
          paint->rgb == rr95_livery_hsv_rgb(helmet()[0], helmet()[1], helmet()[2]));
    screen.draft.parts[RR_LIVERY_HELMET].rgb = 0x808080;
    screen.hsv[RR_LIVERY_HELMET][0] = 123;
    rebuild();
    CHECK(close_to(helmet()[0], 123) && helmet()[1] == 0);
    screen.draft.parts[RR_LIVERY_HELMET].rgb = 0x00ff00;
    rebuild();
    CHECK(close_to(helmet()[0], 120) && close_to(helmet()[1], 1));

    start(true, 300, 0.5f, 0.5f, ITEM_SQUARE);
    screen.square_rect = (RECT){100, 100, 201, 151};
    screen.drag_kind = HIT_SQUARE;
    pick_at((POINT){150, 100});
    CHECK(close_to(helmet()[1], 0.5f) && close_to(helmet()[2], 1));
    pick_at((POINT){900, 900});
    CHECK(helmet()[1] == 1 && helmet()[2] == 0);
    screen.hue_rect = (RECT){0, 0, 361, 10};
    screen.drag_kind = HIT_HUE;
    pick_at((POINT){90, 5});
    CHECK(close_to(helmet()[0], 90) && helmet()[1] == 1);
    pick_at((POINT){-50, 5});
    CHECK(helmet()[0] == 0);
    screen.drag_kind = HIT_NONE;
}

static void grab_release(void)
{
    start(true, 300, 0.5f, 0.5f, ITEM_SQUARE);
    screen.grabbed = false;
    uint32_t rgb = screen.draft.parts[RR_LIVERY_HELMET].rgb;
    key(VK_LEFT);
    key(VK_RIGHT);
    CHECK(close_to(helmet()[1], 0.5f) && close_to(helmet()[2], 0.5f) && screen.item == ITEM_SQUARE);
    key(VK_UP);
    CHECK(screen.item == ITEM_HUE && close_to(helmet()[2], 0.5f));
    key(VK_DOWN);
    key(VK_DOWN);
    CHECK(screen.item == ITEM_GRID && close_to(helmet()[2], 0.5f) && screen.draft.parts[RR_LIVERY_HELMET].rgb == rgb);
    key(VK_UP);
    CHECK(screen.item == ITEM_SQUARE && !screen.grabbed);
    screen.keys.held[screen.keys.count++] = VK_RIGHT;
    hold(1000, 2000);
    screen.input.pad.connected = true;
    screen.input.pad.buttons = 1u << RR_PAD_DPAD_UP;
    screen.input.pad.axes[RR_PAD_LEFT_X] = 32767;
    hold(2008, 3000);
    CHECK(close_to(helmet()[1], 0.5f) && close_to(helmet()[2], 0.5f) && screen.draft.parts[RR_LIVERY_HELMET].rgb == rgb);
    memset(&screen.input, 0, sizeof screen.input);
    screen.keys.count = 0;

    key(VK_RETURN);
    CHECK(screen.grabbed && screen.item == ITEM_SQUARE);
    key(VK_UP);
    CHECK(screen.item == ITEM_SQUARE && close_to(helmet()[2], 0.51f));
    key(VK_RETURN);
    CHECK(!screen.grabbed && screen.item == ITEM_SQUARE && !screen.done);
    key(VK_RETURN);
    key(VK_ESCAPE);
    CHECK(!screen.grabbed && screen.item == ITEM_SQUARE && !screen.done);
    key(VK_ESCAPE);
    CHECK(!screen.done && screen.ask == ASK_LEAVE);
    key(VK_ESCAPE);
    screen.opened = screen.draft;
    key(VK_ESCAPE);
    CHECK(screen.done);
    screen.done = false;
    apply_pad((PanelPadStep){1u << RR_PAD_SOUTH, 0, 0, false}, 0, true);
    CHECK(screen.grabbed);
    apply_pad((PanelPadStep){0, 0, -1, false}, 0, true);
    CHECK(screen.item == ITEM_SQUARE && close_to(helmet()[2], 0.52f));
    apply_pad((PanelPadStep){1u << RR_PAD_EAST, 0, 0, false}, 0, true);
    CHECK(!screen.grabbed && !screen.done);
    apply_pad((PanelPadStep){1u << RR_PAD_SOUTH, 0, 0, false}, 0, true);
    apply_pad((PanelPadStep){1u << RR_PAD_SOUTH, 0, 0, false}, 0, true);
    CHECK(!screen.grabbed && !screen.done);
    screen.opened = screen.draft;
    apply_pad((PanelPadStep){1u << RR_PAD_EAST, 0, 0, false}, 0, true);
    CHECK(screen.done);
    screen.done = false;

    start(true, 300, 0.5f, 1, ITEM_SQUARE);
    key(VK_UP);
    key(VK_UP);
    CHECK(screen.item == ITEM_SQUARE && screen.grabbed && close_to(helmet()[2], 1));
    key(VK_TAB);
    CHECK(screen.item == ITEM_GRID && !screen.grabbed);

    start(true, 300, 0.5f, 0.5f, ITEM_PARTS);
    screen.sub = RR_LIVERY_HELMET;
    rgb = screen.draft.parts[RR_LIVERY_HELMET].rgb;
    key(VK_DOWN);
    screen.key_repeat = true;
    key(VK_DOWN);
    CHECK(screen.item == ITEM_SQUARE && !screen.grabbed);
    key(VK_DOWN);
    screen.key_repeat = false;
    CHECK(screen.item == ITEM_GRID && close_to(helmet()[1], 0.5f) && close_to(helmet()[2], 0.5f) &&
          screen.draft.parts[RR_LIVERY_HELMET].rgb == rgb);
    apply_pad((PanelPadStep){0, 0, -1, true}, 0, true);
    CHECK(screen.item == ITEM_SQUARE);
    apply_pad((PanelPadStep){0, 0, -1, true}, 0, true);
    CHECK(screen.item == ITEM_HUE && close_to(helmet()[2], 0.5f));
}

static void hue_adjust(void)
{
    start(true, 1, 0.5f, 0.5f, ITEM_PARTS);
    key(VK_OEM_MINUS);
    CHECK(close_to(helmet()[0], 0));
    key(VK_SUBTRACT);
    CHECK(close_to(helmet()[0], 358) && screen.draft.parts[RR_LIVERY_HELMET].brightness == 0);
    key(VK_ADD);
    CHECK(close_to(helmet()[0], 360) && close_to(helmet()[1], 0.5f) && close_to(helmet()[2], 0.5f));

    start(true, 100, 0.5f, 0.5f, ITEM_PARTS);
    now = 1000;
    CHECK(held_key(WM_KEYDOWN, VK_OEM_PLUS, 0) && close_to(helmet()[0], 102));
    CHECK(held_key(WM_KEYDOWN, VK_OEM_PLUS, (LPARAM)1 << 30) && close_to(helmet()[0], 102));
    hold(1000, 1240);
    CHECK(close_to(helmet()[0], 102));
    hold(1248, 2000);
    float h1 = helmet()[0];
    hold(2008, 3000);
    CHECK(h1 > 170 && h1 < 195 && helmet()[0] == 360);
    CHECK(held_key(WM_KEYUP, VK_OEM_PLUS, 0) && screen.held == 0);
    float h2 = helmet()[0];
    hold(3008, 3500);
    CHECK(helmet()[0] == h2 && screen.draft.parts[RR_LIVERY_HELMET].brightness == 0);

    start(true, 100, 0.5f, 0.5f, ITEM_GRID);
    screen.input.pad.connected = true;
    screen.input.pad.axes[RR_PAD_LEFT_TRIGGER] = 32767;
    now = 1000;
    apply_pad((PanelPadStep){0}, now, true);
    CHECK(close_to(helmet()[0], 98));
    apply_pad((PanelPadStep){0}, now, true);
    CHECK(close_to(helmet()[0], 98));
    hold(1000, 1240);
    CHECK(close_to(helmet()[0], 98));
    hold(1248, 2000);
    CHECK(helmet()[0] < 30 && helmet()[0] > 5 && screen.item == ITEM_GRID);
    screen.input.pad.axes[RR_PAD_LEFT_TRIGGER] = 0;
    apply_pad((PanelPadStep){0}, now, true);
    screen.input.pad.axes[RR_PAD_RIGHT_TRIGGER] = 32767;
    float h3 = helmet()[0];
    apply_pad((PanelPadStep){0}, now, true);
    CHECK(close_to(helmet()[0], h3 + 2));
    memset(&screen.input, 0, sizeof screen.input);
    screen.right_trigger = screen.left_trigger = false;

    start(false, 100, 0.5f, 0.5f, ITEM_PARTS);
    now = 1000;
    CHECK(held_key(WM_KEYDOWN, VK_OEM_PLUS, 0) && close_to(helmet()[0], 102));
    key(VK_ADD);
    key(VK_OEM_MINUS);
    CHECK(close_to(helmet()[0], 102) && screen.draft.parts[RR_LIVERY_HELMET].brightness == 0);
    hold(1000, 2000);
    CHECK(helmet()[0] > 170);
    held_key(WM_KEYUP, VK_OEM_PLUS, 0);
    float h4 = helmet()[0];
    screen.input.pad.connected = true;
    screen.input.pad.axes[RR_PAD_RIGHT_TRIGGER] = 32767;
    apply_pad((PanelPadStep){0}, now, true);
    CHECK(close_to(helmet()[0], h4 + 2) && screen.draft.parts[RR_LIVERY_HELMET].brightness == 0);
    memset(&screen.input, 0, sizeof screen.input);
    screen.right_trigger = screen.left_trigger = false;
    screen.held = 0;
    screen.draft.parts[RR_LIVERY_HELMET].brightness = 2;
    paint_cell(RR_LIVERY_HELMET, 3);
    CHECK(screen.draft.parts[RR_LIVERY_HELMET].brightness == 0 &&
          screen.draft.parts[RR_LIVERY_HELMET].rgb == rr95_livery_swatches[2]);
}

static void plus_n(void)
{
    uint32_t rgb = 0x406080;
    start(true, 0, 0, 0, ITEM_SQUARE);
    screen.draft.parts[RR_LIVERY_HELMET] = (RRPartPaint){RR_PAINT_COLOR, 0, 2, rgb};
    screen.hsv_known[RR_LIVERY_HELMET] = false;
    rebuild();
    uint32_t shown = rr95_livery_true_shade(rgb, 1.5625f);
    CHECK(shown != rgb && screen.hsv_rgb[RR_LIVERY_HELMET] == shown && shown_color(RR_LIVERY_HELMET) == shown);
    CHECK(rr95_livery_hsv_rgb(helmet()[0], helmet()[1], helmet()[2]) == shown);
    CHECK(part_chip(RR_LIVERY_HELMET) == (0xff000000u | shown));
    CHECK(screen.draft.parts[RR_LIVERY_HELMET].brightness == 2);
    key(VK_RIGHT);
    const RRPartPaint *paint = &screen.draft.parts[RR_LIVERY_HELMET];
    CHECK(paint->source == RR_PAINT_COLOR && paint->brightness == 0 &&
          paint->rgb == rr95_livery_hsv_rgb(helmet()[0], helmet()[1], helmet()[2]));
    int r = (paint->rgb >> 16) & 255, g = (paint->rgb >> 8) & 255, b = paint->rgb & 255;
    int sr = (shown >> 16) & 255, sg = (shown >> 8) & 255, sb = shown & 255;
    CHECK(abs(r - sr) <= 4 && abs(g - sg) <= 4 && abs(b - sb) <= 4);

    start(true, 0, 0, 0, ITEM_SQUARE);
    screen.draft.parts[RR_LIVERY_HELMET] = (RRPartPaint){RR_PAINT_COLOR, 0, -1, rgb};
    screen.hsv_known[RR_LIVERY_HELMET] = false;
    rebuild();
    CHECK(screen.hsv_rgb[RR_LIVERY_HELMET] == rr95_livery_true_shade(rgb, 0.8f));
    paint_cell(RR_LIVERY_HELMET, 5);
    CHECK(screen.draft.parts[RR_LIVERY_HELMET].brightness == 0 &&
          screen.draft.parts[RR_LIVERY_HELMET].rgb == rr95_livery_swatches[4]);

    start(true, 0, 0, 0, ITEM_HUE);
    screen.draft.parts[RR_LIVERY_HELMET] = (RRPartPaint){RR_PAINT_COLOR, 0, 3, rgb};
    screen.hsv_known[RR_LIVERY_HELMET] = false;
    rebuild();
    float hue = helmet()[0];
    key(VK_RIGHT);
    CHECK(close_to(helmet()[0], hue + 2) && screen.draft.parts[RR_LIVERY_HELMET].brightness == 0 &&
          screen.draft.parts[RR_LIVERY_HELMET].rgb == rr95_livery_hsv_rgb(helmet()[0], helmet()[1], helmet()[2]));
}

static void turn_repeat(void)
{
    auto_spin = false;
    screen.ask = ASK_NONE;
    memset(&screen.input, 0, sizeof screen.input);
    screen.held = 0;
    screen.turn_mouse = 0;
    screen.turn_dir = 0;
    for (int full = 0; full < 2; ++full) {
        screen.full = full;
        screen.angle = -TURN_STEPS;
        now = 1000;
        CHECK(held_key(WM_KEYDOWN, VK_OEM_6, 0) && screen.angle == -TURN_STEPS + 1);
        CHECK(held_key(WM_KEYDOWN, VK_OEM_6, (LPARAM)1 << 30) && screen.angle == -TURN_STEPS + 1);
        for (now = 1000; now < 1250; now += 8) turn_hold(now);
        CHECK(screen.angle == -TURN_STEPS + 1);
        for (; now <= 1256; now += 8) turn_hold(now);
        CHECK(screen.angle == -TURN_STEPS + 2);
        for (; now < 1360; now += 8) turn_hold(now);
        CHECK(screen.angle == -TURN_STEPS + 2);
        for (; now <= 1376; now += 8) turn_hold(now);
        CHECK(screen.angle == -TURN_STEPS + 3);
        held_key(WM_KEYUP, VK_OEM_6, 0);
        for (; now <= 2000; now += 8) turn_hold(now);
        CHECK(screen.angle == -TURN_STEPS + 3 && screen.turn_dir == 0);

        screen.angle = TURN_STEPS;
        now = 2000;
        screen.turn_mouse = -1;
        turn_press(-1);
        for (; now <= 2500; now += 8) turn_hold(now);
        CHECK(screen.angle == TURN_STEPS - 4);
        screen.turn_mouse = 0;
        turn_hold(now);

        screen.angle = -TURN_STEPS;
        screen.input.pad.connected = true;
        screen.input.pad.buttons = 1u << RR_PAD_RIGHT_SHOULDER;
        now = 3000;
        apply_pad((PanelPadStep){1u << RR_PAD_RIGHT_SHOULDER, 0, 0, false}, now, true);
        for (; now <= 3500; now += 8) turn_hold(now);
        CHECK(screen.angle == -TURN_STEPS + 4);
        screen.input.pad.buttons = 0;
        turn_hold(now);
        screen.angle = TURN_STEPS;
        screen.input.pad.axes[RR_PAD_RIGHT_X] = -32767;
        for (now = 4000; now <= 4500; now += 8) turn_hold(now);
        CHECK(screen.angle == TURN_STEPS - 4);
        memset(&screen.input, 0, sizeof screen.input);
        turn_hold(now);
        CHECK(screen.turn_dir == 0);
    }
}

static void footer_turn(void)
{
    CHECK(panel_ensure_canvas(640, 480));
    panel_unit = 1;
    static const int items[] = {ITEM_USE, ITEM_PRESET, ITEM_OUTFITS, ITEM_RIVAL, ITEM_PARTS, ITEM_STRIPE_SWITCH,
                                ITEM_HUE, ITEM_SQUARE, ITEM_GRID, ITEM_SAVE, ITEM_DONE};
    int checked = 0;
    for (int full = 0; full < 2; ++full)
        for (int pad = 0; pad < 2; ++pad)
            for (size_t i = 0; i < sizeof items / sizeof items[0]; ++i)
                for (int grabbed = 0; grabbed < 2; ++grabbed)
                    for (int outfit = -1; outfit < 1; ++outfit) {
                        screen.full = full;
                        screen.pad_mode = pad;
                        screen.item = items[i];
                        screen.grabbed = grabbed && (items[i] == ITEM_SQUARE || items[i] == ITEM_HUE);
                        screen.editing = grabbed && (items[i] == ITEM_PRESET || items[i] == ITEM_RIVAL ||
                                                     items[i] == ITEM_OUTFITS);
                        screen.slot_used[0] = outfit >= 0;
                        screen.outfit = outfit;
                        screen.ask = ASK_NONE;
                        screen.hit_count = 0;
                        draw_footer(32, 608, 440);
                        CHECK(screen.footer_keys & (1u << PANEL_KEY_TURN));
                        CHECK(screen.footer_keys & (1u << PANEL_KEY_SPIN));
                        CHECK(screen.footer_width <= screen.footer_room);
                        CHECK((screen.footer_keys & (1u << PANEL_KEY_BACK)) != 0);
                        ++checked;
                    }
    CHECK(checked == 2 * 2 * 11 * 2 * 2);
    screen.grabbed = false;
    screen.editing = false;
    screen.slot_used[0] = false;
    screen.outfit = -1;
    screen.pad_mode = false;
}

static void chips(void)
{
    start(true, 300, 0.5f, 0.5f, ITEM_SQUARE);
    screen.grabbed = false;
    const RRPartPaint before = screen.draft.parts[RR_LIVERY_HELMET];
    int seen = 0;
    for (int i = 0; i < 4 && screen.item != ITEM_SAVE && screen.item != ITEM_DONE; ++i) {
        key(VK_DOWN);
        if (screen.item == ITEM_GRID) ++seen;
    }
    CHECK(seen == CHIP_ROWS && (screen.item == ITEM_SAVE || screen.item == ITEM_DONE));
    CHECK(!memcmp(&screen.draft.parts[RR_LIVERY_HELMET], &before, sizeof before));

    start(true, 300, 0.5f, 0.5f, ITEM_SQUARE);
    screen.grabbed = false;
    apply_pad((PanelPadStep){0, 0, 1, false}, 0, true);
    apply_pad((PanelPadStep){0, 1, 0, false}, 0, true);
    apply_pad((PanelPadStep){0, 0, 1, true}, 0, true);
    CHECK(screen.item == ITEM_GRID && screen.sub == grid_columns() + 2 &&
          !memcmp(&screen.draft.parts[RR_LIVERY_HELMET], &before, sizeof before));
    int cell = screen.sub;
    apply_pad((PanelPadStep){1u << RR_PAD_SOUTH, 0, 0, false}, 0, true);
    CHECK(screen.item == ITEM_GRID && screen.sub == cell &&
          screen.draft.parts[RR_LIVERY_HELMET].source == RR_PAINT_COLOR &&
          screen.draft.parts[RR_LIVERY_HELMET].rgb == rr95_livery_swatches[cell - 1]);
    key(VK_LEFT);
    key(VK_RETURN);
    CHECK(screen.draft.parts[RR_LIVERY_HELMET].rgb == rr95_livery_swatches[cell - 2]);
    perform(HIT_CELL, 5);
    CHECK(screen.sub == 5 && screen.draft.parts[RR_LIVERY_HELMET].rgb == rr95_livery_swatches[4]);

    static const int items[] = {ITEM_USE, ITEM_PRESET, ITEM_OUTFITS, ITEM_RIVAL, ITEM_PARTS, ITEM_HUE, ITEM_SQUARE,
                                ITEM_GRID, ITEM_SAVE, ITEM_DONE};
    for (size_t i = 0; i < sizeof items / sizeof items[0]; ++i)
        for (int grabbed = 0; grabbed < 2; ++grabbed) {
            start(true, 300, 0.5f, 0.5f, items[i]);
            screen.grabbed = grabbed && items[i] == ITEM_SQUARE;
            apply_pad((PanelPadStep){1u << RR_PAD_START, 0, 0, false}, 0, true);
            CHECK(screen.item == ITEM_DONE && !screen.grabbed && !screen.done);
        }
}

static void leave(void)
{
    start(true, 300, 0.5f, 0.5f, ITEM_PARTS);
    screen.opened = screen.draft;
    key(VK_ESCAPE);
    CHECK(screen.done && screen.ask == ASK_NONE);

    start(true, 300, 0.5f, 0.5f, ITEM_PARTS);
    screen.opened = screen.draft;
    apply_pad((PanelPadStep){1u << RR_PAD_EAST, 0, 0, false}, 0, true);
    CHECK(screen.done);

    start(true, 300, 0.5f, 0.5f, ITEM_SQUARE);
    screen.opened = screen.draft;
    key(VK_RIGHT);
    RRPartPaint edited = screen.draft.parts[RR_LIVERY_HELMET];
    CHECK(edited.rgb != screen.opened.parts[RR_LIVERY_HELMET].rgb);
    apply_pad((PanelPadStep){1u << RR_PAD_EAST, 0, 0, false}, 0, true);
    CHECK(!screen.grabbed && !screen.done && screen.ask == ASK_NONE);
    apply_pad((PanelPadStep){1u << RR_PAD_EAST, 0, 0, false}, 0, true);
    CHECK(!screen.done && screen.ask == ASK_LEAVE && screen.ask_choice == 0 && screen.ask_count == 2 &&
          screen.ask_ids[0] == CHOICE_CANCEL && screen.ask_ids[1] == CHOICE_LEAVE &&
          !strcmp(screen.ask_labels[0], "Keep Editing") && !strcmp(screen.ask_labels[1], "Leave"));
    apply_pad((PanelPadStep){0, 1, 0, false}, 0, true);
    CHECK(screen.ask == ASK_LEAVE && screen.ask_choice == 1 && !memcmp(&screen.draft.parts[RR_LIVERY_HELMET], &edited, sizeof edited));
    apply_pad((PanelPadStep){0, 1, 0, true}, 0, true);
    CHECK(screen.ask_choice == 1);
    apply_pad((PanelPadStep){0, -1, 0, false}, 0, true);
    CHECK(screen.ask_choice == 0);
    apply_pad((PanelPadStep){0, 0, 1, false}, 0, true);
    CHECK(screen.ask_choice == 1);
    apply_pad((PanelPadStep){0, 0, -1, false}, 0, true);
    CHECK(screen.ask_choice == 0);
    apply_pad((PanelPadStep){1u << RR_PAD_SOUTH, 0, 0, false}, 0, true);
    CHECK(!screen.done && screen.ask == ASK_NONE &&
          !memcmp(&screen.draft.parts[RR_LIVERY_HELMET], &edited, sizeof edited));
    apply_pad((PanelPadStep){1u << RR_PAD_EAST, 0, 0, false}, 0, true);
    CHECK(screen.ask == ASK_LEAVE);
    apply_pad((PanelPadStep){0, 1, 0, false}, 0, true);
    apply_pad((PanelPadStep){1u << RR_PAD_SOUTH, 0, 0, false}, 0, true);
    CHECK(screen.done && screen.ask == ASK_NONE);
    start(true, 300, 0.5f, 0.5f, ITEM_SQUARE);
    screen.opened = screen.draft;
    key(VK_RIGHT);
    apply_pad((PanelPadStep){1u << RR_PAD_EAST, 0, 0, false}, 0, true);
    apply_pad((PanelPadStep){1u << RR_PAD_EAST, 0, 0, false}, 0, true);
    CHECK(screen.ask == ASK_LEAVE);
    apply_pad((PanelPadStep){1u << RR_PAD_SOUTH, 0, 0, false}, 0, true);
    CHECK(screen.ask == ASK_NONE && !screen.done);
    key(VK_ESCAPE);
    CHECK(screen.ask == ASK_LEAVE && !screen.done);
    key(VK_ESCAPE);
    CHECK(screen.ask == ASK_NONE && !screen.done &&
          !memcmp(&screen.draft.parts[RR_LIVERY_HELMET], &edited, sizeof edited));
    perform(HIT_BACK, 0);
    CHECK(screen.ask == ASK_LEAVE);
    key(VK_RIGHT);
    CHECK(screen.ask_choice == 1);
    key(VK_RETURN);
    CHECK(screen.done && screen.ask == ASK_NONE);

    start(false, 300, 0.5f, 0.5f, ITEM_USE);
    screen.opened = screen.draft;
    key(VK_RETURN);
    key(VK_BACK);
    CHECK(screen.ask == ASK_LEAVE && !screen.done);
    answer(1);
    CHECK(screen.done);
    screen.done = false;
}

typedef struct Stop {
    int item, sub;
} Stop;

static void step_vertical(bool pad, int dy)
{
    if (pad) apply_pad((PanelPadStep){0, 0, dy, false}, 0, false);
    else key(dy < 0 ? VK_UP : VK_DOWN);
}

static bool at(Stop stop)
{
    return screen.item == stop.item && (stop.sub < 0 || screen.sub == stop.sub);
}

static void step_across(bool pad, int dx)
{
    if (pad) apply_pad((PanelPadStep){0, dx, 0, false}, 0, false);
    else key(dx < 0 ? VK_LEFT : VK_RIGHT);
}

static void press_accept(bool pad)
{
    if (pad) apply_pad((PanelPadStep){1u << RR_PAD_SOUTH, 0, 0, false}, 0, false);
    else key(VK_RETURN);
}

static void press_back(bool pad)
{
    if (pad) apply_pad((PanelPadStep){1u << RR_PAD_EAST, 0, 0, false}, 0, false);
    else key(VK_ESCAPE);
}

typedef struct Values {
    RRLivery draft;
    int preset, rival, outfit;
    float hsv[3];
} Values;

static Values values(void)
{
    Values v;
    memset(&v, 0, sizeof v);
    v.draft = screen.draft;
    v.preset = screen.preset;
    v.rival = screen.rival;
    v.outfit = screen.outfit;
    memcpy(v.hsv, screen.hsv[RR_LIVERY_HELMET], sizeof v.hsv);
    return v;
}

static bool same_values(const Values *a)
{
    Values b = values();
    return !memcmp(&a->draft, &b.draft, sizeof a->draft) && a->preset == b.preset && a->rival == b.rival &&
           a->outfit == b.outfit && !memcmp(a->hsv, b.hsv, sizeof a->hsv);
}

static void moves_from(bool pad, Stop from, int dx, int dy, Stop to)
{
    enter(from.item);
    if (from.item == ITEM_PARTS) focus(from.item, from.sub);
    if (from.item == ITEM_GRID) move_grid(from.sub);
    Values before = values();
    if (dx) step_across(pad, dx);
    else step_vertical(pad, dy);
    if (!at(to))
        fprintf(stderr, "%s from %d/%d by %d,%d: item %d sub %d\n", pad ? "pad" : "key", from.item, from.sub, dx, dy,
                screen.item, screen.sub);
    CHECK(at(to) && !screen.editing && !screen.grabbed && same_values(&before));
}

static void reach(void)
{
    int columns = grid_columns(), bottom = (CHIP_ROWS - 1) * columns;
    for (int pad = 0; pad < 2; ++pad) {
        start(true, 300, 0.5f, 0.5f, ITEM_USE);
        screen.grabbed = false;
        screen.column = 3;
        const Stop use = {ITEM_USE, -1}, preset = {ITEM_PRESET, -1}, outfits = {ITEM_OUTFITS, -1},
                   rival = {ITEM_RIVAL, -1}, parts = {ITEM_PARTS, RR_LIVERY_HELMET}, hue = {ITEM_HUE, -1},
                   square = {ITEM_SQUARE, -1}, top = {ITEM_GRID, 3}, low = {ITEM_GRID, bottom + 3},
                   save = {ITEM_SAVE, -1}, done = {ITEM_DONE, -1};
        moves_from(pad, use, 1, 0, outfits);
        moves_from(pad, use, -1, 0, use);
        moves_from(pad, use, 0, 1, preset);
        moves_from(pad, use, 0, -1, save);
        moves_from(pad, outfits, -1, 0, use);
        moves_from(pad, outfits, 1, 0, outfits);
        moves_from(pad, outfits, 0, 1, rival);
        moves_from(pad, outfits, 0, -1, done);
        moves_from(pad, preset, 1, 0, rival);
        moves_from(pad, preset, -1, 0, preset);
        moves_from(pad, preset, 0, -1, use);
        moves_from(pad, preset, 0, 1, parts);
        moves_from(pad, parts, 0, -1, preset);
        moves_from(pad, rival, -1, 0, preset);
        moves_from(pad, rival, 1, 0, rival);
        moves_from(pad, rival, 0, -1, outfits);
        moves_from(pad, rival, 0, 1, parts);
        moves_from(pad, parts, 0, -1, rival);
        moves_from(pad, parts, 0, 1, hue);
        moves_from(pad, hue, -1, 0, hue);
        moves_from(pad, hue, 1, 0, hue);
        moves_from(pad, hue, 0, -1, parts);
        moves_from(pad, hue, 0, 1, square);
        moves_from(pad, square, -1, 0, square);
        moves_from(pad, square, 1, 0, square);
        moves_from(pad, square, 0, -1, hue);
        moves_from(pad, square, 0, 1, top);
        moves_from(pad, top, 1, 0, ((Stop){ITEM_GRID, 4}));
        moves_from(pad, top, 0, 1, low);
        moves_from(pad, top, 0, -1, square);
        moves_from(pad, low, 0, -1, top);
        moves_from(pad, low, 0, 1, save);
        moves_from(pad, save, 1, 0, done);
        moves_from(pad, save, 0, 1, use);
        moves_from(pad, save, 0, -1, low);
        moves_from(pad, done, -1, 0, save);
        moves_from(pad, done, 0, 1, outfits);
        moves_from(pad, ((Stop){ITEM_GRID, GRID_CELLS - 1}), 0, 1, done);
        moves_from(pad, done, 0, -1, ((Stop){ITEM_GRID, GRID_CELLS - 1}));
        moves_from(pad, ((Stop){ITEM_GRID, bottom}), -1, 0, ((Stop){ITEM_GRID, GRID_CELLS - 1}));

        moves_from(pad, parts, 1, 0, ((Stop){ITEM_PARTS, RR_LIVERY_STRIPE}));
        screen.draft.stripe_off = false;
        const Stop stripe_parts = {ITEM_PARTS, RR_LIVERY_STRIPE}, stripe = {ITEM_STRIPE_SWITCH, -1};
        moves_from(pad, stripe_parts, 0, 1, stripe);
        moves_from(pad, stripe, -1, 0, stripe);
        moves_from(pad, stripe, 1, 0, stripe);
        moves_from(pad, stripe, 0, 1, hue);
        moves_from(pad, hue, 0, -1, stripe);
        moves_from(pad, stripe, 0, -1, stripe_parts);
        screen.draft.stripe_off = true;
        moves_from(pad, stripe, 0, 1, save);
        moves_from(pad, save, 0, -1, stripe);
        enter(ITEM_STRIPE_SWITCH);
        press_accept(pad);
        CHECK(!screen.draft.stripe_off && screen.item == ITEM_STRIPE_SWITCH);
        focus(ITEM_PARTS, RR_LIVERY_HELMET);
    }
}

static void edit_rows(void)
{
    for (int pad = 0; pad < 2; ++pad) {
        static const int rows[] = {ITEM_PRESET, ITEM_RIVAL, ITEM_OUTFITS};
        for (int r = 0; r < 3; ++r) {
            start(true, 300, 0.5f, 0.5f, ITEM_USE);
            screen.grabbed = false;
            memset(screen.slot_used, 0, sizeof screen.slot_used);
            if (rows[r] == ITEM_OUTFITS) {
                press_accept(pad);
                screen.draft.off = false;
                enter(ITEM_OUTFITS);
                press_accept(pad);
                CHECK(!screen.editing);
                screen.slots[2] = screen.draft;
                screen.slots[2].parts[RR_LIVERY_SUIT] = (RRPartPaint){RR_PAINT_COLOR, 0, 0, 0x123456};
                screen.slot_used[2] = true;
                screen.outfit = -1;
            }
            enter(rows[r]);
            int preset = screen.preset, rival = screen.rival, outfit = screen.outfit;
            press_accept(pad);
            CHECK(screen.editing && screen.item == rows[r]);
            step_vertical(pad, 1);
            step_vertical(pad, -1);
            CHECK(screen.editing && screen.item == rows[r]);
            step_across(pad, 1);
            CHECK(screen.editing && screen.item == rows[r]);
            if (rows[r] == ITEM_PRESET) CHECK(screen.preset == (preset + 1) % PRESET_COUNT);
            if (rows[r] == ITEM_RIVAL) CHECK(screen.rival == (rival + 1) % RIVALS);
            if (rows[r] == ITEM_OUTFITS) CHECK(outfit == -1 && screen.outfit == 2);
            RRLivery changed_to = screen.draft;
            press_accept(pad);
            CHECK(!screen.editing && screen.item == rows[r] && !memcmp(&changed_to, &screen.draft, sizeof changed_to));
            press_accept(pad);
            step_across(pad, -1);
            changed_to = screen.draft;
            press_back(pad);
            CHECK(!screen.editing && screen.item == rows[r] && !screen.done && screen.ask == ASK_NONE &&
                  !memcmp(&changed_to, &screen.draft, sizeof changed_to));
            if (rows[r] == ITEM_PRESET) CHECK(screen.preset == preset);
            if (rows[r] == ITEM_RIVAL) CHECK(screen.rival == rival);
            if (rows[r] == ITEM_OUTFITS) CHECK(screen.outfit == -1);
            press_accept(pad);
            CHECK(screen.editing);
            perform(HIT_ITEM, ITEM_USE);
            CHECK(screen.item == ITEM_USE && !screen.editing);
            memset(screen.slot_used, 0, sizeof screen.slot_used);
        }

        start(true, 300, 0.5f, 0.5f, ITEM_USE);
        screen.grabbed = false;
        Values before = values();
        step_across(pad, -1);
        CHECK(same_values(&before) && screen.item == ITEM_USE);
        press_accept(pad);
        CHECK(screen.draft.off && screen.item == ITEM_USE && !screen.editing);
        press_accept(pad);
        CHECK(!screen.draft.off);

        start(true, 300, 0.5f, 0.5f, ITEM_HUE);
        screen.grabbed = false;
        screen.opened = screen.draft;
        step_across(pad, 1);
        CHECK(close_to(helmet()[0], 300) && !screen.grabbed);
        press_accept(pad);
        CHECK(screen.grabbed && screen.item == ITEM_HUE);
        step_across(pad, 1);
        CHECK(close_to(helmet()[0], 302));
        step_vertical(pad, 1);
        CHECK(screen.item == ITEM_HUE && screen.grabbed && close_to(helmet()[2], 0.5f));
        press_accept(pad);
        CHECK(!screen.grabbed && close_to(helmet()[0], 302));
        press_accept(pad);
        step_across(pad, -1);
        step_across(pad, -1);
        press_back(pad);
        CHECK(!screen.grabbed && close_to(helmet()[0], 298) && screen.ask == ASK_NONE && !screen.done);
        press_back(pad);
        CHECK(screen.ask == ASK_LEAVE && !screen.done);
        press_back(pad);
        CHECK(screen.ask == ASK_NONE && !screen.done);

        start(true, 300, 0.5f, 0.5f, ITEM_SQUARE);
        screen.grabbed = false;
        press_accept(pad);
        step_across(pad, 1);
        press_back(pad);
        CHECK(!screen.grabbed && close_to(helmet()[1], 0.51f) && screen.ask == ASK_NONE);
    }

    start(true, 300, 0.5f, 0.5f, ITEM_USE);
    screen.grabbed = false;
    key(VK_OEM_PLUS);
    CHECK(close_to(helmet()[0], 302) && screen.item == ITEM_USE);
    key(VK_OEM_MINUS);
    CHECK(close_to(helmet()[0], 300));

    start(true, 300, 0.5f, 0.5f, ITEM_USE);
    screen.grabbed = false;
    int preset = screen.preset, rival = screen.rival;
    perform(HIT_RIGHT, ITEM_PRESET);
    CHECK(screen.item == ITEM_PRESET && !screen.editing && screen.preset == (preset + 1) % PRESET_COUNT);
    perform(HIT_LEFT, ITEM_RIVAL);
    CHECK(screen.item == ITEM_RIVAL && !screen.editing && screen.rival == (rival + RIVALS - 1) % RIVALS);
    Values before = values();
    perform(HIT_ITEM, ITEM_PRESET);
    CHECK(screen.item == ITEM_PRESET && !screen.editing && same_values(&before));

    start(true, 300, 0.5f, 0.5f, ITEM_USE);
    screen.grabbed = false;
    screen.draft.off = false;
    screen.opened = screen.draft;
    key(VK_ESCAPE);
    CHECK(screen.done);
    screen.done = false;
}

static int presses_to(int vk, int axis, float end, bool pad, int most)
{
    int count = 0;
    while (helmet()[axis] != end && count < most) {
        if (pad) {
            int dx = vk == VK_LEFT ? -1 : vk == VK_RIGHT ? 1 : 0, dy = vk == VK_UP ? -1 : vk == VK_DOWN ? 1 : 0;
            apply_pad((PanelPadStep){0, dx, dy, false}, 0, false);
        } else {
            key((WPARAM)vk);
        }
        ++count;
    }
    return count;
}

static void dot_follows(void)
{
    int x, y;
    dot_center(&x, &y);
    RECT r = screen.square_rect;
    CHECK(x == track_point(r.left, r.right, helmet()[1]) && y == track_point(r.top, r.bottom, 1 - helmet()[2]));
    CHECK((x == r.left) == (helmet()[1] == 0) && (x == r.right - 1) == (helmet()[1] == 1));
    CHECK((y == r.top) == (helmet()[2] == 1) && (y == r.bottom - 1) == (helmet()[2] == 0));
}

static void edges(void)
{
    static const RECT tracks[] = {{100, 100, 165, 165}, {40, 60, 691, 191}, {7, 9, 1000, 300}};
    for (int pad = 0; pad < 2; ++pad)
        for (size_t t = 0; t < sizeof tracks / sizeof tracks[0]; ++t) {
            start(true, 300, 0.5f, 0.5f, ITEM_SQUARE);
            screen.square_rect = tracks[t];
            CHECK(presses_to(VK_LEFT, 1, 0, pad, 500) == 50);
            dot_follows();
            CHECK(presses_to(VK_UP, 2, 1, pad, 500) == 50);
            dot_follows();
            uint32_t white = screen.draft.parts[RR_LIVERY_HELMET].rgb;
            CHECK(white == 0xffffff);
            key(VK_LEFT);
            key(VK_UP);
            CHECK(helmet()[1] == 0 && helmet()[2] == 1 && screen.draft.parts[RR_LIVERY_HELMET].rgb == white);
            for (int i = 0; i < 100; ++i) {
                key(VK_RIGHT);
                dot_follows();
            }
            CHECK(helmet()[1] == 1);
            CHECK(presses_to(VK_DOWN, 2, 0, pad, 500) == 100);
            dot_follows();
            CHECK(screen.draft.parts[RR_LIVERY_HELMET].rgb == 0);
            CHECK(presses_to(VK_LEFT, 1, 0, pad, 500) == 100);
            CHECK(presses_to(VK_UP, 2, 1, pad, 500) == 100);
            CHECK(presses_to(VK_RIGHT, 1, 1, pad, 500) == 100);
            dot_follows();
        }

    start(true, 300, 0.537f, 0.463f, ITEM_SQUARE);
    CHECK(presses_to(VK_LEFT, 1, 0, false, 500) == 54 && presses_to(VK_DOWN, 2, 0, false, 500) == 47);
    CHECK(presses_to(VK_RIGHT, 1, 1, false, 500) == 100 && presses_to(VK_UP, 2, 1, false, 500) == 100);

    start(true, 0, 1, 1, ITEM_HUE);
    screen.hue_rect = (RECT){60, 0, 341, 10};
    int count = 0;
    while (helmet()[0] != 360 && count < 500) {
        key(VK_RIGHT);
        ++count;
        int x = track_point(screen.hue_rect.left, screen.hue_rect.right, helmet()[0] / 360);
        CHECK((x == screen.hue_rect.right - 1) == (helmet()[0] == 360));
    }
    CHECK(count == 180);
    key(VK_RIGHT);
    CHECK(close_to(helmet()[0], 2));
    count = 0;
    start(true, 360, 1, 1, ITEM_HUE);
    while (helmet()[0] != 0 && count < 500) {
        apply_pad((PanelPadStep){0, -1, 0, false}, 0, false);
        ++count;
    }
    CHECK(count == 180);

    start(true, 300, 0.5f, 0.5f, ITEM_SQUARE);
    screen.square_rect = (RECT){100, 100, 401, 151};
    screen.drag_kind = HIT_SQUARE;
    for (int corner = 0; corner < 4; ++corner) {
        int px = corner & 1 ? 400 : 100, py = corner & 2 ? 150 : 100, x, y;
        pick_at((POINT){px, py});
        dot_center(&x, &y);
        CHECK(x == px && y == py && helmet()[1] == (corner & 1) && helmet()[2] == !(corner & 2));
        pick_at((POINT){px + (corner & 1 ? 30 : -30), py + (corner & 2 ? 30 : -30)});
        dot_center(&x, &y);
        CHECK(x == px && y == py);
    }
    screen.drag_kind = HIT_NONE;
}


uint32_t *panel_canvas;
int panel_width, panel_height;

typedef struct Drawn {
    int x, y, w, h, r;
} Drawn;

static Drawn drawn[16];
static int drawn_count;

static void record(int x, int y, int w, int h, int r)
{
    if (drawn_count < 16) drawn[drawn_count++] = (Drawn){x, y, w, h, r};
}

double panel_rounded_coverage(int px, int py, int x0, int y0, int x1, int y1, int r)
{
    (void)r;
    return px >= x0 && px < x1 && py >= y0 && py < y1 ? 1 : 0;
}

void panel_fill_rounded(int x, int y, int w, int h, int r, uint32_t color)
{
    (void)color;
    record(x, y, w, h, r);
}

void panel_stroke_rounded(int x, int y, int w, int h, int r, int t, uint32_t color, int dash)
{
    (void)t, (void)color, (void)dash;
    record(x, y, w, h, r);
}

static uint32_t canvas_pixels[900 * 420];

static void dot_inside(void)
{
    static const double units[] = {1, 1.5, 2, 2.25, 3};
    static const float spots[][2] = {{0, 1}, {1, 1}, {0, 0}, {1, 0}, {0.5f, 1}, {0.5f, 0}, {0, 0.5f}, {1, 0.5f},
                                     {0.01f, 0.99f}, {0.99f, 0.01f}, {0.5f, 0.5f}};
    static const float corners[][2] = {{0, 1}, {1, 1}, {0, 0}, {1, 0}};
    int checked = 0;
    panel_canvas = canvas_pixels;
    panel_width = 900;
    panel_height = 420;
    for (size_t u = 0; u < sizeof units / sizeof units[0]; ++u) {
        panel_unit = units[u];
        int x0 = 20, y0 = 20, x1 = x0 + U(270), h = U(85), r = U(6), t = rr95_at_least_one(U(1));
        int left = x0 + t, top = y0 + t, right = x1 - t, bottom = y0 + h - t;
        for (int state = 0; state < 3; ++state) {
            int item = state ? ITEM_SQUARE : ITEM_HUE;
            for (size_t k = 0; k < sizeof spots / sizeof spots[0]; ++k) {
                start(true, 300, spots[k][0], spots[k][1], item);
                screen.grabbed = state == 2;
                screen.hit_count = 0;
                drawn_count = 0;
                draw_square(x0, y0, x1, h, true);
                int circles = 0, outer = 0, cx, cy;
                dot_center(&cx, &cy);
                for (int i = 0; i < drawn_count; ++i) {
                    const Drawn *d = &drawn[i];
                    if (d->w != d->h || d->r != d->w / 2 || d->w >= h) continue;
                    ++circles;
                    if (d->r > outer) outer = d->r;
                    bool inside = d->x >= left && d->y >= top && d->x + d->w <= right && d->y + d->h <= bottom;
                    if (!inside)
                        fprintf(stderr, "unit %.2f state %d spot %d: circle %d,%d %dx%d outside %d,%d-%d,%d\n", units[u],
                                state, (int)k, d->x, d->y, d->w, d->h, left, top, right, bottom);
                    CHECK(inside);
                    CHECK(abs(2 * (d->x - cx) + d->w) <= 1 && abs(2 * (d->y - cy) + d->h) <= 1);
                }
                CHECK(circles == (state == 2 ? 4 : 3) && outer >= r - t);
                ++checked;
            }
        }
        start(true, 300, 0.5f, 0.5f, ITEM_HUE);
        drawn_count = 0;
        draw_square(x0, y0, x1, h, true);
        for (int c = 0; c < 4; ++c) {
            memset(canvas_pixels, 0, sizeof canvas_pixels);
            float tint[3] = {1, 0, 1};
            fill_field(x0, y0, x1 - x0, h, r, NULL, tint, square_inset());
            screen.hsv[RR_LIVERY_HELMET][1] = corners[c][0];
            screen.hsv[RR_LIVERY_HELMET][2] = corners[c][1];
            int x, y;
            dot_center(&x, &y);
            uint32_t want = 0xff000000u | rr95_livery_hsv_rgb(300, corners[c][0], corners[c][1]);
            CHECK(canvas_pixels[(size_t)y * panel_width + x] == want);
        }
    }
    CHECK(checked == 5 * 3 * 11);
    panel_canvas = NULL;
    panel_width = panel_height = 0;
    panel_unit = 1;
}

static int tab_order(int *items, int most)
{
    int count = 0, first = screen.item;
    do {
        step_item(1);
        if (count < most) items[count] = screen.item;
        ++count;
    } while (screen.item != first && count < 40);
    return count;
}

static void eight_bit(void)
{
    start(false, 300, 0.5f, 0.5f, ITEM_PARTS);
    screen.sub = RR_LIVERY_HELMET;
    CHECK(item_enabled(ITEM_HUE) && item_enabled(ITEM_SQUARE) && grid_columns() == GRID_CELLS / CHIP_ROWS);
    key(VK_DOWN);
    CHECK(screen.item == ITEM_HUE);
    key(VK_DOWN);
    CHECK(screen.item == ITEM_SQUARE && !screen.grabbed);
    key(VK_DOWN);
    CHECK(screen.item == ITEM_GRID);
    key(VK_UP);
    CHECK(screen.item == ITEM_SQUARE);
    key(VK_RETURN);
    key(VK_LEFT);
    CHECK(screen.grabbed && close_to(helmet()[1], 0.49f));
    const RRPartPaint *paint = &screen.draft.parts[RR_LIVERY_HELMET];
    CHECK(paint->source == RR_PAINT_COLOR && paint->brightness == 0 &&
          paint->rgb == rr95_livery_hsv_rgb(helmet()[0], helmet()[1], helmet()[2]));
    key(VK_ESCAPE);
    CHECK(!screen.grabbed && !screen.done);

    uint32_t rgb = 0x406080;
    screen.draft.parts[RR_LIVERY_HELMET] = (RRPartPaint){RR_PAINT_COLOR, 0, -2, rgb};
    screen.hsv_known[RR_LIVERY_HELMET] = false;
    rebuild();
    CHECK(screen.hsv_rgb[RR_LIVERY_HELMET] == rr95_livery_true_shade(rgb, powf(1.25f, -2.0f)) &&
          screen.draft.parts[RR_LIVERY_HELMET].brightness == -2 && screen.draft.parts[RR_LIVERY_HELMET].rgb == rgb);

    int items[16];
    for (int full = 0; full < 2; ++full) {
        screen.full = full;
        screen.item = ITEM_USE;
        int count = tab_order(items, 16);
        static const int order[] = {ITEM_PRESET, ITEM_OUTFITS, ITEM_RIVAL, ITEM_PARTS, ITEM_HUE, ITEM_SQUARE,
                                    ITEM_GRID, ITEM_SAVE, ITEM_DONE, ITEM_USE};
        CHECK(count == 10);
        for (int i = 0; i < 10 && i < count; ++i) CHECK(items[i] == order[i]);
    }

}

static void grid_wrap(void)
{
    int columns = grid_columns();
    for (int row = 0; row < CHIP_ROWS; ++row) {
        int first = row * columns, last = first + columns - 1;
        CHECK(grid_horizontal(last, 1) == first);
        CHECK(grid_horizontal(first, -1) == last);
        for (int cell = first; cell <= last; ++cell) {
            CHECK(grid_horizontal(cell, 0) == cell);
            CHECK(grid_horizontal(grid_horizontal(cell, 1), -1) == cell);
            CHECK(grid_horizontal(cell, 1) / columns == row);
            CHECK(grid_horizontal(cell, -1) / columns == row);
            int at = cell;
            for (int step = 0; step < columns; ++step) at = grid_horizontal(at, 1);
            CHECK(at == cell);
        }
    }
}

int main(void)
{
    grid_wrap();
    taps();
    holds();
    sticks();
    moves();
    grab_release();
    hue_adjust();
    plus_n();
    turn_repeat();
    footer_turn();
    chips();
    leave();
    eight_bit();
    reach();
    edit_rows();
    edges();
    dot_inside();
    screen.full = false;
    auto_spin = true;
    screen.angle = RR95_SPIN_OPENING;
    screen.spin_direction = -1;
    now = 1000;
    turn(-1);
    CHECK(!auto_spin && writes == 1 && screen.dirty && screen.angle == RR95_SPIN_OPENING - 1);
    screen.dirty = false;
    int angle = screen.angle;
    spin(10000);
    CHECK(screen.angle == angle && !screen.dirty);
    turn(-1);
    CHECK(writes == 1 && screen.angle == angle - 1);
    toggle_spin();
    CHECK(auto_spin && writes == 2 && screen.dirty);
    angle = screen.angle;
    spin(now + RR95_SPIN_STEP_MS);
    CHECK(screen.angle == angle - 1);

    /* Even turning outward at an endpoint turns the sweep off and refreshes its hint. */
    screen.angle = RR95_SPIN_STEPS;
    screen.dirty = false;
    turn(1);
    CHECK(!auto_spin && writes == 3 && screen.angle == RR95_SPIN_STEPS && screen.dirty);
    auto_spin = true;
    set_angle(-100);
    CHECK(!auto_spin && screen.angle == -RR95_SPIN_STEPS && writes == 4);

    auto_spin = true;
    fail_write = true;
    set_angle(0);
    CHECK(auto_spin && !strcmp(screen.status, "Save failed") && screen.dirty && writes == 5);
    puts("Rider colors: grid wrapping, preview rotation and its hold repeat, full-color picker steps, holds, stick, "
         "mouse, square grab and release, hue nudges, the same picker in 8-bit, every move from every row by key and pad, Enter to edit and grab, Esc in and out of edits, edge presses that land on the dot, the dot kept inside the square, Turn in every footer, chips that only apply on A, Start to Done, leaving without saving and saves with +N checked.");
    return failures ? 1 : 0;
}
