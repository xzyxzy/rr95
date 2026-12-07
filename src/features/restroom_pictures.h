#ifndef RR95_RESTROOM_PICTURES_H
#define RR95_RESTROOM_PICTURES_H

#include "rr95/settings.h"
#include "../compat/restroom_pictures_bridge.h"
#include <stdbool.h>

bool rr95_restroom_pictures_startup(RRSettings *settings, const char *art_folder);
bool rr95_restroom_pictures_enabled(void);
int rr95_restroom_pictures_offered(void);

#endif
