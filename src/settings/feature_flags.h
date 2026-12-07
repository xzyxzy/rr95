#ifndef RR95_FEATURE_FLAGS_H
#define RR95_FEATURE_FLAGS_H

#include "rr95/settings.h"
#include <stdbool.h>

bool rr_feature_flag_load(RRSettings *settings, const char *name, bool *value);
bool rr_feature_flag_load_default(RRSettings *settings, const char *name, bool fallback, bool *value);
bool rr_feature_flag_save(RRSettings *settings, const char *name, bool value);
RRStatus rr_feature_flag_read(RRSettingsKey *key, const char *name, uint8_t *value);
RRStatus rr_feature_value_get(RRSettingsKey *key, const char *name, uint32_t *value, bool flag);
RRStatus rr_feature_value_put(RRSettingsKey *key, const char *name, uint32_t value, bool flag);
RRStatus rr_feature_choice_get(RRSettingsKey *key, const char *name, uint32_t count, uint32_t *value);

#endif
