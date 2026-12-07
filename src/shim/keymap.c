#include "keymap.h"

#include <string.h>

typedef struct KeyEntry {
    uint8_t key;
    uint8_t vk;
    uint16_t scancode;
} KeyEntry;

#define E 0x100

static const KeyEntry entries[] = {
    {RR_KEY_A, 'A', 0x1e}, {RR_KEY_B, 'B', 0x30}, {RR_KEY_C, 'C', 0x2e}, {RR_KEY_D, 'D', 0x20},
    {RR_KEY_E, 'E', 0x12}, {RR_KEY_F, 'F', 0x21}, {RR_KEY_G, 'G', 0x22}, {RR_KEY_H, 'H', 0x23},
    {RR_KEY_I, 'I', 0x17}, {RR_KEY_J, 'J', 0x24}, {RR_KEY_K, 'K', 0x25}, {RR_KEY_L, 'L', 0x26},
    {RR_KEY_M, 'M', 0x32}, {RR_KEY_N, 'N', 0x31}, {RR_KEY_O, 'O', 0x18}, {RR_KEY_P, 'P', 0x19},
    {RR_KEY_Q, 'Q', 0x10}, {RR_KEY_R, 'R', 0x13}, {RR_KEY_S, 'S', 0x1f}, {RR_KEY_T, 'T', 0x14},
    {RR_KEY_U, 'U', 0x16}, {RR_KEY_V, 'V', 0x2f}, {RR_KEY_W, 'W', 0x11}, {RR_KEY_X, 'X', 0x2d},
    {RR_KEY_Y, 'Y', 0x15}, {RR_KEY_Z, 'Z', 0x2c},
    {RR_KEY_1, '1', 0x02}, {RR_KEY_2, '2', 0x03}, {RR_KEY_3, '3', 0x04}, {RR_KEY_4, '4', 0x05},
    {RR_KEY_5, '5', 0x06}, {RR_KEY_6, '6', 0x07}, {RR_KEY_7, '7', 0x08}, {RR_KEY_8, '8', 0x09},
    {RR_KEY_9, '9', 0x0a}, {RR_KEY_0, '0', 0x0b},
    {RR_KEY_RETURN, 0x0d, 0x1c}, {RR_KEY_ESCAPE, 0x1b, 0x01}, {RR_KEY_BACKSPACE, 0x08, 0x0e},
    {RR_KEY_TAB, 0x09, 0x0f}, {RR_KEY_SPACE, 0x20, 0x39}, {RR_KEY_MINUS, 0xbd, 0x0c},
    {RR_KEY_EQUALS, 0xbb, 0x0d}, {RR_KEY_LEFT_BRACKET, 0xdb, 0x1a},
    {RR_KEY_RIGHT_BRACKET, 0xdd, 0x1b}, {RR_KEY_BACKSLASH, 0xdc, 0x2b},
    {RR_KEY_NON_US_HASH, 0xdc, 0x2b}, {RR_KEY_SEMICOLON, 0xba, 0x27},
    {RR_KEY_APOSTROPHE, 0xde, 0x28}, {RR_KEY_GRAVE, 0xc0, 0x29}, {RR_KEY_COMMA, 0xbc, 0x33},
    {RR_KEY_PERIOD, 0xbe, 0x34}, {RR_KEY_SLASH, 0xbf, 0x35}, {RR_KEY_CAPS_LOCK, 0x14, 0x3a},
    {RR_KEY_F1, 0x70, 0x3b}, {RR_KEY_F2, 0x71, 0x3c}, {RR_KEY_F3, 0x72, 0x3d},
    {RR_KEY_F4, 0x73, 0x3e}, {RR_KEY_F5, 0x74, 0x3f}, {RR_KEY_F6, 0x75, 0x40},
    {RR_KEY_F7, 0x76, 0x41}, {RR_KEY_F8, 0x77, 0x42}, {RR_KEY_F9, 0x78, 0x43},
    {RR_KEY_F10, 0x79, 0x44}, {RR_KEY_F11, 0x7a, 0x57}, {RR_KEY_F12, 0x7b, 0x58},
    {RR_KEY_PRINT_SCREEN, 0x2c, E | 0x37}, {RR_KEY_SCROLL_LOCK, 0x91, 0x46},
    {RR_KEY_PAUSE, 0x13, 0x45}, {RR_KEY_INSERT, 0x2d, E | 0x52}, {RR_KEY_HOME, 0x24, E | 0x47},
    {RR_KEY_PAGE_UP, 0x21, E | 0x49}, {RR_KEY_DELETE, 0x2e, E | 0x53},
    {RR_KEY_END, 0x23, E | 0x4f}, {RR_KEY_PAGE_DOWN, 0x22, E | 0x51},
    {RR_KEY_RIGHT, 0x27, E | 0x4d}, {RR_KEY_LEFT, 0x25, E | 0x4b},
    {RR_KEY_DOWN, 0x28, E | 0x50}, {RR_KEY_UP, 0x26, E | 0x48},
    {RR_KEY_NUM_LOCK, 0x90, E | 0x45}, {RR_KEY_KP_DIVIDE, 0x6f, E | 0x35},
    {RR_KEY_KP_MULTIPLY, 0x6a, 0x37}, {RR_KEY_KP_MINUS, 0x6d, 0x4a},
    {RR_KEY_KP_PLUS, 0x6b, 0x4e}, {RR_KEY_KP_ENTER, 0x0d, E | 0x1c},
    {RR_KEY_KP_1, 0x61, 0x4f}, {RR_KEY_KP_2, 0x62, 0x50}, {RR_KEY_KP_3, 0x63, 0x51},
    {RR_KEY_KP_4, 0x64, 0x4b}, {RR_KEY_KP_5, 0x65, 0x4c}, {RR_KEY_KP_6, 0x66, 0x4d},
    {RR_KEY_KP_7, 0x67, 0x47}, {RR_KEY_KP_8, 0x68, 0x48}, {RR_KEY_KP_9, 0x69, 0x49},
    {RR_KEY_KP_0, 0x60, 0x52}, {RR_KEY_KP_PERIOD, 0x6e, 0x53},
    {RR_KEY_NON_US_BACKSLASH, 0xe2, 0x56}, {RR_KEY_APPLICATION, 0x5d, E | 0x5d},
    {RR_KEY_LEFT_CTRL, 0xa2, 0x1d}, {RR_KEY_LEFT_SHIFT, 0xa0, 0x2a},
    {RR_KEY_LEFT_ALT, 0xa4, 0x38}, {RR_KEY_LEFT_GUI, 0x5b, E | 0x5b},
    {RR_KEY_RIGHT_CTRL, 0xa3, E | 0x1d}, {RR_KEY_RIGHT_SHIFT, 0xa1, 0x36},
    {RR_KEY_RIGHT_ALT, 0xa5, E | 0x38}, {RR_KEY_RIGHT_GUI, 0x5c, E | 0x5c},
};

static const KeyEntry *lookup(RRKey key)
{
    for (size_t i = 0; i < sizeof entries / sizeof entries[0]; ++i) {
        if (entries[i].key == key) {
            return &entries[i];
        }
    }
    return NULL;
}

uint8_t rr_key_to_vk(RRKey key)
{
    const KeyEntry *entry = lookup(key);
    return entry ? entry->vk : 0;
}

uint16_t rr_key_to_scancode(RRKey key)
{
    const KeyEntry *entry = lookup(key);
    return entry ? entry->scancode : 0;
}

void rr_keyboard_to_vk_state(const RRKeyboardState *state, uint8_t vk_state[256])
{
    memset(vk_state, 0, 256);
    for (int key = 0; key < RR_KEY_COUNT; ++key) {
        if (state->pressed[key]) {
            uint8_t vk = rr_key_to_vk((RRKey)key);
            if (vk) {
                vk_state[vk] |= 0x80;
            }
        }
    }
    if (vk_state[0xa0] & 0x80 || vk_state[0xa1] & 0x80) vk_state[0x10] |= 0x80;
    if (vk_state[0xa2] & 0x80 || vk_state[0xa3] & 0x80) vk_state[0x11] |= 0x80;
    if (vk_state[0xa4] & 0x80 || vk_state[0xa5] & 0x80) vk_state[0x12] |= 0x80;
    if (state->modifiers & RR_MOD_CAPS_LOCK) vk_state[0x14] |= 0x01;
    if (state->modifiers & RR_MOD_NUM_LOCK) vk_state[0x90] |= 0x01;
}
