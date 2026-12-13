#include "internal.h"

#include <commctrl.h>
#include <commdlg.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "system_alloc.h"
#include "../../compat/text_entry_bridge.h"

static volatile int text_entry;

void rr95_text_entry(int on)
{
    text_entry = on != 0;
}

bool rr95_text_entry_open(void)
{
    return text_entry != 0;
}

RR95_WEAK BOOL WINAPI SetRect(LPRECT rect, int left, int top, int right, int bottom)
{
    if (!rect) return FALSE;
    rect->left = left;
    rect->top = top;
    rect->right = right;
    rect->bottom = bottom;
    return TRUE;
}

RR95_WEAK BOOL WINAPI SetRectEmpty(LPRECT rect)
{
    return SetRect(rect, 0, 0, 0, 0);
}

RR95_WEAK BOOL WINAPI CopyRect(LPRECT out, const RECT *rect)
{
    if (!out || !rect) return FALSE;
    *out = *rect;
    return TRUE;
}

RR95_WEAK BOOL WINAPI IsRectEmpty(const RECT *rect)
{
    return !rect || rect->right <= rect->left || rect->bottom <= rect->top;
}

RR95_WEAK BOOL WINAPI EqualRect(const RECT *a, const RECT *b)
{
    return a && b && a->left == b->left && a->top == b->top && a->right == b->right && a->bottom == b->bottom;
}

RR95_WEAK BOOL WINAPI PtInRect(const RECT *rect, POINT point)
{
    return rect && point.x >= rect->left && point.x < rect->right && point.y >= rect->top && point.y < rect->bottom;
}

RR95_WEAK BOOL WINAPI OffsetRect(LPRECT rect, int dx, int dy)
{
    if (!rect) return FALSE;
    rect->left += dx;
    rect->right += dx;
    rect->top += dy;
    rect->bottom += dy;
    return TRUE;
}

RR95_WEAK BOOL WINAPI InflateRect(LPRECT rect, int dx, int dy)
{
    if (!rect) return FALSE;
    rect->left -= dx;
    rect->right += dx;
    rect->top -= dy;
    rect->bottom += dy;
    return TRUE;
}

RR95_WEAK BOOL WINAPI IntersectRect(LPRECT out, const RECT *a, const RECT *b)
{
    if (!out || !a || !b) return FALSE;
    RECT result = {a->left > b->left ? a->left : b->left, a->top > b->top ? a->top : b->top,
                   a->right < b->right ? a->right : b->right, a->bottom < b->bottom ? a->bottom : b->bottom};
    if (IsRectEmpty(&result)) {
        SetRectEmpty(out);
        return FALSE;
    }
    *out = result;
    return TRUE;
}

RR95_WEAK BOOL WINAPI UnionRect(LPRECT out, const RECT *a, const RECT *b)
{
    if (!out || !a || !b) return FALSE;
    if (IsRectEmpty(a)) {
        if (IsRectEmpty(b)) {
            SetRectEmpty(out);
            return FALSE;
        }
        *out = *b;
        return TRUE;
    }
    if (IsRectEmpty(b)) {
        *out = *a;
        return TRUE;
    }
    out->left = a->left < b->left ? a->left : b->left;
    out->top = a->top < b->top ? a->top : b->top;
    out->right = a->right > b->right ? a->right : b->right;
    out->bottom = a->bottom > b->bottom ? a->bottom : b->bottom;
    return TRUE;
}

RR95_WEAK BOOL WINAPI SubtractRect(LPRECT out, const RECT *a, const RECT *b)
{
    if (!out || !a || !b) return FALSE;
    RECT inside;
    *out = *a;
    if (!IntersectRect(&inside, a, b)) return !IsRectEmpty(out);
    if (inside.top == a->top && inside.bottom == a->bottom) {
        if (inside.left == a->left) out->left = inside.right;
        else if (inside.right == a->right) out->right = inside.left;
    } else if (inside.left == a->left && inside.right == a->right) {
        if (inside.top == a->top) out->top = inside.bottom;
        else if (inside.bottom == a->bottom) out->bottom = inside.top;
    }
    return !IsRectEmpty(out);
}

BOOL WINAPI MessageBeep(UINT type)
{
    (void)type;
    return TRUE;
}

UINT WINAPI RegisterWindowMessageA(LPCSTR name)
{
    static char names[64][64];
    static UINT count;
    static pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;
    if (!name || !*name) return 0;
    pthread_mutex_lock(&mutex);
    for (UINT i = 0; i < count; ++i) {
        if (!strcasecmp(names[i], name)) {
            pthread_mutex_unlock(&mutex);
            return 0xc000 + i;
        }
    }
    UINT message = 0;
    if (count < 64) {
        snprintf(names[count], sizeof names[count], "%s", name);
        message = 0xc000 + count++;
    }
    pthread_mutex_unlock(&mutex);
    return message;
}

int WINAPI ToAscii(UINT key, UINT scan, const BYTE *state, LPWORD out, UINT flags)
{
    (void)scan;
    (void)flags;
    bool shift = state && ((state[VK_SHIFT] | state[VK_LSHIFT] | state[VK_RSHIFT]) & 0x80);
    bool caps = state && (state[VK_CAPITAL] & 1);
    bool control = state && ((state[VK_CONTROL] | state[VK_LCONTROL] | state[VK_RCONTROL]) & 0x80);
    int c = 0;
    if (key >= 'A' && key <= 'Z') {
        c = (shift != caps) ? (int)key : (int)key + 32;
        if (control) c = (int)key - 'A' + 1;
    } else if (key >= '0' && key <= '9') {
        static const char shifted[] = ")!@#$%^&*(";
        c = shift ? shifted[key - '0'] : (int)key;
    } else if (key >= VK_NUMPAD0 && key <= VK_NUMPAD9) {
        c = '0' + (int)(key - VK_NUMPAD0);
    } else {
        switch (key) {
        case VK_SPACE: c = ' '; break;
        case VK_RETURN: c = '\r'; break;
        case VK_BACK: c = '\b'; break;
        case VK_TAB: c = '\t'; break;
        case VK_ESCAPE: c = 0x1b; break;
        case VK_MULTIPLY: c = '*'; break;
        case VK_ADD: c = '+'; break;
        case VK_SUBTRACT: c = '-'; break;
        case VK_DECIMAL: c = '.'; break;
        case VK_DIVIDE: c = '/'; break;
        case VK_OEM_1: c = shift ? ':' : ';'; break;
        case VK_OEM_PLUS: c = shift ? '+' : '='; break;
        case VK_OEM_COMMA: c = shift ? '<' : ','; break;
        case VK_OEM_MINUS: c = shift ? '_' : '-'; break;
        case VK_OEM_PERIOD: c = shift ? '>' : '.'; break;
        case VK_OEM_2: c = shift ? '?' : '/'; break;
        case VK_OEM_3: c = shift ? '~' : '`'; break;
        case VK_OEM_4: c = shift ? '{' : '['; break;
        case VK_OEM_5: c = shift ? '|' : '\\'; break;
        case VK_OEM_6: c = shift ? '}' : ']'; break;
        case VK_OEM_7: c = shift ? '"' : '\''; break;
        default: c = 0;
        }
    }
    if (!c || !out) return 0;
    *out = (WORD)c;
    return 1;
}

BOOL WINAPI GetKeyboardLayoutNameA(LPSTR name)
{
    if (!name) return FALSE;
    strcpy(name, "00000409");
    return TRUE;
}

SHORT WINAPI GetKeyState(int key)
{
    BYTE state[256];
    GetKeyboardState(state);
    return (SHORT)((state[key & 0xff] & 0x80 ? 0x8000 : 0) | (state[key & 0xff] & 1));
}

SHORT WINAPI GetAsyncKeyState(int key)
{
    return GetKeyState(key);
}

UINT WINAPI MapVirtualKeyA(UINT code, UINT type)
{
    if (type == MAPVK_VK_TO_CHAR) {
        BYTE state[256] = {0};
        WORD out = 0;
        return ToAscii(code, 0, state, &out, 0) ? out : 0;
    }
    return code;
}

int WINAPI GetKeyNameTextA(LONG lparam, LPSTR buffer, int size)
{
    if (!buffer || size <= 0) return 0;
    snprintf(buffer, (size_t)size, "Key %ld", (long)((lparam >> 16) & 0xff));
    return (int)strlen(buffer);
}

static int resource_handle;

HICON WINAPI LoadIconA(HINSTANCE instance, LPCSTR name)
{
    (void)instance;
    (void)name;
    return (HICON)&resource_handle;
}

HCURSOR WINAPI LoadCursorA(HINSTANCE instance, LPCSTR name)
{
    (void)instance;
    (void)name;
    return (HCURSOR)&resource_handle;
}

HANDLE WINAPI LoadImageA(HINSTANCE instance, LPCSTR name, UINT type, int cx, int cy, UINT flags)
{
    (void)instance;
    (void)name;
    (void)type;
    (void)cx;
    (void)cy;
    (void)flags;
    return &resource_handle;
}

HBITMAP WINAPI LoadBitmapA(HINSTANCE instance, LPCSTR name)
{
    (void)instance;
    (void)name;
    SetLastError(ERROR_RESOURCE_NAME_NOT_FOUND);
    return NULL;
}

BOOL WINAPI DestroyIcon(HICON icon)
{
    (void)icon;
    return TRUE;
}

BOOL WINAPI DestroyCursor(HCURSOR cursor)
{
    (void)cursor;
    return TRUE;
}

HMENU WINAPI LoadMenuA(HINSTANCE instance, LPCSTR name)
{
    (void)instance;
    (void)name;
    return NULL;
}

BOOL WINAPI DestroyMenu(HMENU menu)
{
    (void)menu;
    return TRUE;
}

HMENU WINAPI GetSystemMenu(HWND hwnd, BOOL revert)
{
    (void)hwnd;
    (void)revert;
    return NULL;
}

int WINAPI wvsprintfA(LPSTR buffer, LPCSTR format, va_list args)
{
    int written = vsnprintf(buffer, 1025, format, args);
    return written < 0 ? 0 : written > 1024 ? 1024 : written;
}

int WINAPI wsprintfA(LPSTR buffer, LPCSTR format, ...)
{
    va_list args;
    va_start(args, format);
    int written = wvsprintfA(buffer, format, args);
    va_end(args);
    return written;
}

int WINAPI GetSystemMetrics(int index)
{
    switch (index) {
    case SM_CXSCREEN:
    case SM_CXFULLSCREEN: return 1280;
    case SM_CYSCREEN:
    case SM_CYFULLSCREEN: return 800;
    case SM_CXICON:
    case SM_CYICON:
    case SM_CXCURSOR:
    case SM_CYCURSOR: return 32;
    case SM_CXSMICON:
    case SM_CYSMICON: return 16;
    case SM_MOUSEPRESENT:
    case SM_CMONITORS: return 1;
    default: return 0;
    }
}

DWORD WINAPI GetSysColor(int index)
{
    (void)index;
    return RGB(192, 192, 192);
}

UINT WINAPI GetDoubleClickTime(void)
{
    return 500;
}

void WINAPI InitCommonControls(void)
{
}

BOOL WINAPI SystemParametersInfoW(UINT action, UINT param, PVOID data, UINT flags)
{
    (void)param;
    (void)flags;
    switch (action) {
    case SPI_GETSCREENSAVEACTIVE:
        if (data) *(BOOL *)data = FALSE;
        return TRUE;
    case SPI_SETSCREENSAVEACTIVE: return TRUE;
    case SPI_GETWORKAREA:
        if (data) SetRect(data, 0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN));
        return TRUE;
    case SPI_GETFONTSMOOTHING:
        if (data) *(BOOL *)data = TRUE;
        return TRUE;
    default: return FALSE;
    }
}

RR95_WEAK BOOL WINAPI SystemParametersInfoA(UINT action, UINT param, PVOID data, UINT flags)
{
    return SystemParametersInfoW(action, param, data, flags);
}

#define NOT_HERE(result)                          \
    do {                                          \
        SetLastError(ERROR_CALL_NOT_IMPLEMENTED); \
        return result;                            \
    } while (0)

/* The window, message and dialog functions belong to the shim. These weak versions only let
 * tests that never create a window link without it. */
/* Windows made by these fallbacks: just an owner thread for posted messages and an enabled
 * flag. Handles from anywhere else are unknown here, as they would be to user32. */
typedef struct FallbackWindow {
    DWORD thread;
    bool disabled;
    struct FallbackWindow *next;
} FallbackWindow;

static pthread_mutex_t window_mutex = PTHREAD_MUTEX_INITIALIZER;
static FallbackWindow *fallback_windows;

static FallbackWindow *find_window(HWND hwnd)
{
    for (FallbackWindow *window = fallback_windows; window; window = window->next) {
        if ((HWND)window == hwnd) return window;
    }
    return NULL;
}

RR95_WEAK BOOL WINAPI IsWindow(HWND hwnd)
{
    pthread_mutex_lock(&window_mutex);
    bool known = hwnd && find_window(hwnd);
    pthread_mutex_unlock(&window_mutex);
    return known;
}

RR95_WEAK BOOL WINAPI IsWindowEnabled(HWND hwnd)
{
    pthread_mutex_lock(&window_mutex);
    FallbackWindow *window = hwnd ? find_window(hwnd) : NULL;
    bool enabled = window && !window->disabled;
    pthread_mutex_unlock(&window_mutex);
    return enabled;
}

RR95_WEAK LRESULT WINAPI DefWindowProcA(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam)
{
    (void)hwnd, (void)message, (void)wparam, (void)lparam;
    return 0;
}

RR95_WEAK ATOM WINAPI RegisterClassA(const WNDCLASSA *wc)
{
    (void)wc;
    NOT_HERE(0);
}

RR95_WEAK HWND WINAPI CreateWindowExA(DWORD ex_style, LPCSTR class_name, LPCSTR title, DWORD style, int x, int y,
                                      int width, int height, HWND parent, HMENU menu, HINSTANCE instance,
                                      LPVOID parameter)
{
    (void)ex_style, (void)class_name, (void)title, (void)x, (void)y, (void)width, (void)height;
    (void)parent, (void)menu, (void)instance, (void)parameter;
    FallbackWindow *window = calloc(1, sizeof *window);
    if (!window) {
        SetLastError(ERROR_NOT_ENOUGH_MEMORY);
        return NULL;
    }
    window->thread = GetCurrentThreadId();
    window->disabled = (style & WS_DISABLED) != 0;
    pthread_mutex_lock(&window_mutex);
    window->next = fallback_windows;
    fallback_windows = window;
    pthread_mutex_unlock(&window_mutex);
    return (HWND)window;
}

RR95_WEAK BOOL WINAPI DestroyWindow(HWND hwnd)
{
    pthread_mutex_lock(&window_mutex);
    for (FallbackWindow **link = &fallback_windows; *link; link = &(*link)->next) {
        if ((HWND)*link == hwnd) {
            FallbackWindow *gone = *link;
            *link = gone->next;
            pthread_mutex_unlock(&window_mutex);
            free(gone);
            return TRUE;
        }
    }
    pthread_mutex_unlock(&window_mutex);
    SetLastError(ERROR_INVALID_WINDOW_HANDLE);
    return FALSE;
}

RR95_WEAK BOOL WINAPI ShowWindow(HWND hwnd, int command)
{
    (void)hwnd, (void)command;
    return FALSE;
}

RR95_WEAK BOOL WINAPI UpdateWindow(HWND hwnd)
{
    (void)hwnd;
    return FALSE;
}

RR95_WEAK BOOL WINAPI InvalidateRect(HWND hwnd, const RECT *rect, BOOL erase)
{
    (void)hwnd, (void)rect, (void)erase;
    return FALSE;
}

RR95_WEAK int WINAPI GetUpdateRgn(HWND hwnd, HRGN region, BOOL erase)
{
    (void)hwnd, (void)region, (void)erase;
    return 0;
}

RR95_WEAK HDC WINAPI BeginPaint(HWND hwnd, LPPAINTSTRUCT paint)
{
    (void)hwnd;
    if (paint) memset(paint, 0, sizeof *paint);
    return NULL;
}

RR95_WEAK BOOL WINAPI EndPaint(HWND hwnd, const PAINTSTRUCT *paint)
{
    (void)hwnd, (void)paint;
    return TRUE;
}

RR95_WEAK BOOL WINAPI MoveWindow(HWND hwnd, int x, int y, int width, int height, BOOL repaint)
{
    (void)hwnd, (void)x, (void)y, (void)width, (void)height, (void)repaint;
    NOT_HERE(FALSE);
}

RR95_WEAK BOOL WINAPI GetWindowRect(HWND hwnd, LPRECT rect)
{
    (void)hwnd;
    if (rect) SetRectEmpty(rect);
    NOT_HERE(FALSE);
}

RR95_WEAK HWND WINAPI GetParent(HWND hwnd)
{
    (void)hwnd;
    return NULL;
}

RR95_WEAK BOOL WINAPI EnableWindow(HWND hwnd, BOOL enable)
{
    pthread_mutex_lock(&window_mutex);
    FallbackWindow *window = hwnd ? find_window(hwnd) : NULL;
    bool was_disabled = window && window->disabled;
    if (window) window->disabled = !enable;
    pthread_mutex_unlock(&window_mutex);
    return was_disabled;
}

RR95_WEAK HWND WINAPI SetFocus(HWND hwnd)
{
    (void)hwnd;
    return NULL;
}

RR95_WEAK HWND WINAPI GetFocus(void)
{
    return NULL;
}

RR95_WEAK BOOL WINAPI SetWindowTextA(HWND hwnd, LPCSTR text)
{
    (void)hwnd, (void)text;
    return FALSE;
}

RR95_WEAK WORD WINAPI GetWindowWord(HWND hwnd, int index)
{
    (void)hwnd, (void)index;
    return 0;
}

RR95_WEAK WORD WINAPI SetWindowWord(HWND hwnd, int index, WORD value)
{
    (void)hwnd, (void)index, (void)value;
    return 0;
}

RR95_WEAK HWND WINAPI GetDlgItem(HWND dialog, int id)
{
    (void)dialog, (void)id;
    return NULL;
}

RR95_WEAK LRESULT WINAPI SendDlgItemMessageA(HWND dialog, int id, UINT message, WPARAM wparam, LPARAM lparam)
{
    (void)dialog, (void)id, (void)message, (void)wparam, (void)lparam;
    return 0;
}

RR95_WEAK BOOL WINAPI CheckDlgButton(HWND dialog, int id, UINT check)
{
    (void)dialog, (void)id, (void)check;
    return FALSE;
}

RR95_WEAK BOOL WINAPI CheckRadioButton(HWND dialog, int first, int last, int check)
{
    (void)dialog, (void)first, (void)last, (void)check;
    return FALSE;
}

RR95_WEAK UINT WINAPI IsDlgButtonChecked(HWND dialog, int id)
{
    (void)dialog, (void)id;
    return 0;
}

RR95_WEAK UINT WINAPI GetDlgItemInt(HWND dialog, int id, BOOL *translated, BOOL is_signed)
{
    (void)dialog, (void)id, (void)is_signed;
    if (translated) *translated = FALSE;
    return 0;
}

RR95_WEAK BOOL WINAPI SetDlgItemInt(HWND dialog, int id, UINT value, BOOL is_signed)
{
    (void)dialog, (void)id, (void)value, (void)is_signed;
    return FALSE;
}

RR95_WEAK INT_PTR WINAPI DialogBoxParamA(HINSTANCE instance, LPCSTR name, HWND parent, DLGPROC proc, LPARAM parameter)
{
    (void)instance, (void)name, (void)parent, (void)proc, (void)parameter;
    NOT_HERE(-1);
}

RR95_WEAK BOOL WINAPI EndDialog(HWND dialog, INT_PTR result)
{
    (void)dialog, (void)result;
    return FALSE;
}

static pthread_mutex_t queue_mutex;
static pthread_cond_t queue_cond;

/* user32 timers: WM_TIMER is made when the owning thread looks at an empty queue. */
typedef struct FallbackTimer {
    HWND hwnd;
    UINT_PTR id;
    UINT period;
    TIMERPROC proc;
    DWORD thread;
    uint64_t due;
    struct FallbackTimer *next;
} FallbackTimer;

static FallbackTimer *fallback_timers;
static UINT_PTR next_timer_id = 0x7f00;

static uint64_t now_ms(void)
{
    return rr95_monotonic_ns() / 1000000u;
}

RR95_WEAK UINT_PTR WINAPI SetTimer(HWND hwnd, UINT_PTR id, UINT elapse, TIMERPROC proc)
{
    DWORD thread = GetCurrentThreadId();
    if (hwnd) {
        pthread_mutex_lock(&window_mutex);
        FallbackWindow *window = find_window(hwnd);
        thread = window ? window->thread : 0;
        pthread_mutex_unlock(&window_mutex);
        if (!thread) {
            SetLastError(ERROR_INVALID_WINDOW_HANDLE);
            return 0;
        }
    }
    if (elapse < USER_TIMER_MINIMUM) elapse = USER_TIMER_MINIMUM;
    pthread_mutex_lock(&queue_mutex);
    FallbackTimer *timer = NULL;
    for (FallbackTimer *each = fallback_timers; each; each = each->next) {
        if (each->hwnd == hwnd && each->id == id && (hwnd || each->thread == thread)) timer = each;
    }
    if (!timer) {
        timer = calloc(1, sizeof *timer);
        if (!timer) {
            pthread_mutex_unlock(&queue_mutex);
            SetLastError(ERROR_NOT_ENOUGH_MEMORY);
            return 0;
        }
        timer->hwnd = hwnd;
        timer->id = hwnd ? id : next_timer_id++;
        timer->next = fallback_timers;
        fallback_timers = timer;
    }
    timer->period = elapse;
    timer->proc = proc;
    timer->thread = thread;
    timer->due = now_ms() + elapse;
    UINT_PTR result = hwnd ? id : timer->id;
    pthread_cond_broadcast(&queue_cond);
    pthread_mutex_unlock(&queue_mutex);
    return result ? result : 1;
}

RR95_WEAK BOOL WINAPI KillTimer(HWND hwnd, UINT_PTR id)
{
    DWORD thread = GetCurrentThreadId();
    pthread_mutex_lock(&queue_mutex);
    for (FallbackTimer **link = &fallback_timers; *link; link = &(*link)->next) {
        FallbackTimer *timer = *link;
        if (timer->hwnd == hwnd && timer->id == id && (hwnd || timer->thread == thread)) {
            *link = timer->next;
            free(timer);
            pthread_mutex_unlock(&queue_mutex);
            return TRUE;
        }
    }
    pthread_mutex_unlock(&queue_mutex);
    return FALSE;
}

RR95_WEAK int WINAPI ShowCursor(BOOL show)
{
    static int count;
    return show ? ++count : --count;
}

RR95_WEAK HCURSOR WINAPI SetCursor(HCURSOR cursor)
{
    (void)cursor;
    return NULL;
}

RR95_WEAK BOOL WINAPI GetCursorPos(LPPOINT point)
{
    if (!point) return FALSE;
    point->x = point->y = 0;
    return TRUE;
}

RR95_WEAK BOOL WINAPI GetKeyboardState(PBYTE state)
{
    if (!state) return FALSE;
    memset(state, 0, 256);
    return TRUE;
}

RR95_WEAK HHOOK WINAPI SetWindowsHookExA(int id, HOOKPROC proc, HINSTANCE instance, DWORD thread)
{
    (void)id, (void)proc, (void)instance, (void)thread;
    NOT_HERE(NULL);
}

RR95_WEAK BOOL WINAPI UnhookWindowsHookEx(HHOOK hook)
{
    (void)hook;
    return FALSE;
}

RR95_WEAK LRESULT WINAPI CallNextHookEx(HHOOK hook, int code, WPARAM wparam, LPARAM lparam)
{
    (void)hook, (void)code, (void)wparam, (void)lparam;
    return 0;
}

RR95_WEAK int WINAPI MessageBoxA(HWND hwnd, LPCSTR text, LPCSTR caption, UINT type)
{
    (void)hwnd;
    fprintf(stderr, "rr95: message box \"%s\": %s\n", caption ? caption : "", text ? text : "");
    switch (type & MB_TYPEMASK) {
    case MB_YESNO:
    case MB_YESNOCANCEL: return IDNO;
    case MB_RETRYCANCEL:
    case MB_OKCANCEL: return IDCANCEL;
    default: return IDOK;
    }
}

/* Thread message queues, as user32 keeps them, for programs that post without windows. */
typedef struct QueuedMessage {
    DWORD thread;
    MSG message;
    struct QueuedMessage *next;
} QueuedMessage;

static pthread_mutex_t queue_mutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t queue_cond = PTHREAD_COND_INITIALIZER;
static QueuedMessage *queue_head, **queue_tail = &queue_head;

static BOOL post_to(DWORD thread, HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam)
{
    QueuedMessage *entry = calloc(1, sizeof *entry);
    if (!entry) {
        SetLastError(ERROR_NOT_ENOUGH_MEMORY);
        return FALSE;
    }
    entry->thread = thread;
    entry->message.hwnd = hwnd;
    entry->message.message = message;
    entry->message.wParam = wparam;
    entry->message.lParam = lparam;
    entry->message.time = GetTickCount();
    pthread_mutex_lock(&queue_mutex);
    *queue_tail = entry;
    queue_tail = &entry->next;
    pthread_cond_broadcast(&queue_cond);
    pthread_mutex_unlock(&queue_mutex);
    return TRUE;
}

static bool take_message(LPMSG msg, HWND hwnd, UINT first, UINT last, bool remove)
{
    DWORD self = GetCurrentThreadId();
    for (QueuedMessage **link = &queue_head; *link; link = &(*link)->next) {
        QueuedMessage *entry = *link;
        UINT id = entry->message.message;
        if (entry->thread != self || (hwnd && entry->message.hwnd != hwnd)) continue;
        if ((first || last) && (id < first || id > last)) continue;
        if (msg) *msg = entry->message;
        if (remove) {
            *link = entry->next;
            if (queue_tail == &entry->next) queue_tail = link;
            free(entry);
        }
        return true;
    }
    if ((first || last) && (WM_TIMER < first || WM_TIMER > last)) return false;
    uint64_t now = now_ms();
    for (FallbackTimer *timer = fallback_timers; timer; timer = timer->next) {
        if (timer->thread != self || (hwnd && timer->hwnd != hwnd) || timer->due > now) continue;
        if (msg) {
            memset(msg, 0, sizeof *msg);
            msg->hwnd = timer->hwnd;
            msg->message = WM_TIMER;
            msg->wParam = timer->id;
            msg->lParam = (LPARAM)timer->proc;
            msg->time = (DWORD)now;
        }
        if (remove) timer->due = now + timer->period;
        return true;
    }
    return false;
}

/* How long GetMessage may sleep before this thread's next timer is due. */
static uint64_t next_timer_wait(void)
{
    DWORD self = GetCurrentThreadId();
    uint64_t now = now_ms(), wait = 1000;
    for (FallbackTimer *timer = fallback_timers; timer; timer = timer->next) {
        if (timer->thread != self) continue;
        uint64_t left = timer->due > now ? timer->due - now : 0;
        if (left < wait) wait = left;
    }
    return wait;
}

RR95_WEAK BOOL WINAPI PeekMessageA(LPMSG msg, HWND hwnd, UINT first, UINT last, UINT flags)
{
    pthread_mutex_lock(&queue_mutex);
    bool found = take_message(msg, hwnd, first, last, flags & PM_REMOVE);
    pthread_mutex_unlock(&queue_mutex);
    return found;
}

RR95_WEAK BOOL WINAPI GetMessageA(LPMSG msg, HWND hwnd, UINT first, UINT last)
{
    pthread_mutex_lock(&queue_mutex);
    while (!take_message(msg, hwnd, first, last, true)) {
        struct timespec until;
        clock_gettime(CLOCK_REALTIME, &until);
        uint64_t wait = next_timer_wait() + 1;
        until.tv_sec += (time_t)(wait / 1000u);
        until.tv_nsec += (long)(wait % 1000u) * 1000000L;
        if (until.tv_nsec >= 1000000000L) {
            until.tv_nsec -= 1000000000L;
            ++until.tv_sec;
        }
        pthread_cond_timedwait(&queue_cond, &queue_mutex, &until);
    }
    pthread_mutex_unlock(&queue_mutex);
    return msg && msg->message != WM_QUIT;
}

RR95_WEAK BOOL WINAPI TranslateMessage(const MSG *msg)
{
    (void)msg;
    return FALSE;
}

RR95_WEAK LRESULT WINAPI DispatchMessageA(const MSG *msg)
{
    if (msg && msg->message == WM_TIMER && msg->lParam) {
        ((TIMERPROC)msg->lParam)(msg->hwnd, WM_TIMER, (UINT_PTR)msg->wParam, msg->time);
    }
    return 0;
}

RR95_WEAK BOOL WINAPI PostMessageA(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam)
{
    if (!hwnd) return post_to(GetCurrentThreadId(), NULL, message, wparam, lparam);
    pthread_mutex_lock(&window_mutex);
    FallbackWindow *window = find_window(hwnd);
    DWORD thread = window ? window->thread : 0;
    pthread_mutex_unlock(&window_mutex);
    if (!thread) {
        SetLastError(ERROR_INVALID_WINDOW_HANDLE);
        return FALSE;
    }
    return post_to(thread, hwnd, message, wparam, lparam);
}

RR95_WEAK BOOL WINAPI PostThreadMessageA(DWORD thread, UINT message, WPARAM wparam, LPARAM lparam)
{
    if (!thread) {
        SetLastError(ERROR_INVALID_THREAD_ID);
        return FALSE;
    }
    return post_to(thread, NULL, message, wparam, lparam);
}

RR95_WEAK void WINAPI PostQuitMessage(int code)
{
    post_to(GetCurrentThreadId(), NULL, WM_QUIT, (WPARAM)code, 0);
}

RR95_WEAK LRESULT WINAPI SendMessageA(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam)
{
    (void)hwnd, (void)message, (void)wparam, (void)lparam;
    return 0;
}

RR95_WEAK BOOL WINAPI GetOpenFileNameA(LPOPENFILENAMEA dialog)
{
    (void)dialog;
    return FALSE;
}

RR95_WEAK BOOL WINAPI GetSaveFileNameA(LPOPENFILENAMEA dialog)
{
    (void)dialog;
    return FALSE;
}

DWORD WINAPI CommDlgExtendedError(void)
{
    return 0;
}
