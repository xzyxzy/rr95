#ifndef RR95_UNITS_H
#define RR95_UNITS_H

#include <stdbool.h>
#include <rr95/settings.h>

typedef enum RRUnits {
    RR_UNITS_AUTO, RR_UNITS_METRIC, RR_UNITS_IMPERIAL, RR_UNITS_COUNT
} RRUnits;

typedef enum RRUnitsText {
    RR_UNITS_MENU, RR_UNITS_LABEL, RR_UNITS_HELP, RR_UNITS_ERROR
} RRUnitsText;

bool rr95_units_startup(RRSettings *settings);
RRUnits rr95_units_choice(void);
bool rr95_units_select(RRUnits choice);
char *rr95_units_name(RRUnits choice);
char *rr95_units_text(RRUnitsText text);

#endif
