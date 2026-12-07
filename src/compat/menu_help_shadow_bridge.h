#ifndef RR95_MENU_HELP_SHADOW_BRIDGE_H
#define RR95_MENU_HELP_SHADOW_BRIDGE_H

struct tagRECT;
int rr95_menu_help_shadow_height(void *window, int y, int height);
void rr95_menu_help_shadow_draw(void *window, const struct tagRECT *rect);

#endif
