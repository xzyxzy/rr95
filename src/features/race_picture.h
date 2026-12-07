#ifndef RR95_RACE_PICTURE_H
#define RR95_RACE_PICTURE_H

#include <stdbool.h>
#include "rr95/settings.h"

typedef enum RRRacePicture { RR_RACE_PICTURE_CRISP, RR_RACE_PICTURE_SMOOTH, RR_RACE_PICTURE_COUNT } RRRacePicture;

bool rr95_race_picture_startup(RRSettings *settings);
RRRacePicture rr95_race_picture_choice(void);
bool rr95_race_picture_select(RRRacePicture choice);
const char *rr95_race_picture_word(RRRacePicture choice);

#endif
