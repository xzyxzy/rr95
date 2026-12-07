#ifndef RR95_GRUDGES_H
#define RR95_GRUDGES_H

#include "rr95/settings.h"
#include <stdbool.h>

enum { RR95_GRUDGE_RIDERS = 8, RR95_GRUDGE_MARKS = 5 };

typedef struct RRGrudge {
    int character;
    int score;
    int marks;
} RRGrudge;

bool rr95_grudges_startup(RRSettings *settings);
bool rr95_grudges_enabled(void);

int rr95_grudge_bound(int step, int level, int place);
int rr95_grudge_marks(int score, int level, int place);
char rr95_grudge_mood(int marks);
int rr95_grudge_place(void);
int rr95_grudge_score(int character);
int rr95_grudges_read(RRGrudge *out, int capacity);

#endif
