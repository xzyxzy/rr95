#ifndef RR95_DISPLAY_SETTINGS_H
#define RR95_DISPLAY_SETTINGS_H

#include <rr95/platform.h>
#include <rr95/settings.h>

typedef struct RRDisplaySettings {
    RRWindowSettings window;
    bool integer_scaling;
} RRDisplaySettings;

enum {
    RR_DISPLAY_SIZE = 1,
    RR_DISPLAY_MODE = 2,
    RR_DISPLAY_MONITOR = 4,
    RR_DISPLAY_SCALING = 8
};

void rr_display_defaults(RRDisplaySettings *out);
bool rr_display_valid(const RRDisplaySettings *settings);
RRStatus rr_display_load(RRSettings *store, RRDisplaySettings *out);
/* Reports absent dimensions before their defaults are added to the settings store. */
RRStatus rr_display_load_initial(RRSettings *store, RRDisplaySettings *out, bool *default_size);
RRStatus rr_display_save(RRSettings *store, const RRDisplaySettings *settings);
void rr_display_override(RRDisplaySettings *settings, const RRDisplaySettings *overrides, unsigned mask);
/* Returns 1 when handled, 0 for another option, -1 for an invalid display option. */
int rr_display_parse_option(int argc, char **argv, int *index, RRDisplaySettings *out, unsigned *mask);
bool rr_display_parse_dimension(const char *text, uint32_t minimum, uint32_t *out);

#endif
