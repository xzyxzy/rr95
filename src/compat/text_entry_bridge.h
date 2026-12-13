#ifndef RR95_TEXT_ENTRY_BRIDGE_H
#define RR95_TEXT_ENTRY_BRIDGE_H

#ifdef _WIN32
/* Windows keeps text input on and reads typed characters from key messages. */
#define rr95_text_entry(on) ((void)0)
#else
#include <stdbool.h>

void rr95_text_entry(int on);
bool rr95_text_entry_open(void);
#endif

#endif
