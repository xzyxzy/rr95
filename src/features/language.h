#ifndef RR95_LANGUAGE_H
#define RR95_LANGUAGE_H

#include <stdbool.h>
#include <stdint.h>
#include <rr95/settings.h>
#include "units.h"

typedef enum RRLanguage {
    RR_LANGUAGE_AUTO, RR_LANGUAGE_ENGLISH, RR_LANGUAGE_GERMAN, RR_LANGUAGE_FRENCH,
    RR_LANGUAGE_ITALIAN, RR_LANGUAGE_SPANISH, RR_LANGUAGE_FINNISH, RR_LANGUAGE_COUNT
} RRLanguage;

typedef enum RRLanguageText {
    RR_LANGUAGE_ROW, RR_LANGUAGE_HELP, RR_LANGUAGE_ERROR
} RRLanguageText;

bool rr95_language_startup(RRSettings *settings, const char *data_directory);
void rr95_language_shutdown(void);
RRLanguage rr95_language_choice(void);
bool rr95_language_available(RRLanguage choice);
bool rr95_language_select(RRLanguage choice);
bool rr95_language_apply(RRLanguage choice, RRUnits units);
char *rr95_language_name(RRLanguage choice);
char *rr95_language_text(RRLanguageText text);

#endif
