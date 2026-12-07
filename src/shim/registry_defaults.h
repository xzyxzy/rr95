#ifndef RR95_REGISTRY_DEFAULTS_H
#define RR95_REGISTRY_DEFAULTS_H

#include "rr95/settings.h"

#ifdef __cplusplus
extern "C" {
#endif

#define RR95_GAME_KEY "HKEY_LOCAL_MACHINE\\SOFTWARE\\Electronic Arts\\RoadRash 95"

/* Rewrites Path to the data folder and adds any missing installer value. */
RRStatus rr95_seed_registry_defaults(RRSettings *settings, const char *data_directory);

#ifdef __cplusplus
}
#endif

#endif
