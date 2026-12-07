#ifndef RR95_COP_FREQUENCY_H
#define RR95_COP_FREQUENCY_H

#include <stdbool.h>
#include <stdint.h>
#include "rr95/settings.h"

typedef enum RRCopFrequency {
    RR_COP_FREQUENCY_NORMAL, RR_COP_FREQUENCY_MORE, RR_COP_FREQUENCY_LOTS, RR_COP_FREQUENCY_OFF,
    RR_COP_FREQUENCY_COUNT
} RRCopFrequency;

typedef enum RRCopFrequencyText {
    RR_COP_FREQUENCY_ROW, RR_COP_FREQUENCY_HELP, RR_COP_FREQUENCY_ERROR, RR_COP_FREQUENCY_NAME
} RRCopFrequencyText;

enum { RR_COP_FREQUENCY_AHEAD_MIN = 0x2000, RR_COP_FREQUENCY_AHEAD_MAX = 0x2800 };

static inline RRCopFrequency rr_cop_frequency_shown(int row)
{
    return row == 0 ? RR_COP_FREQUENCY_OFF : (RRCopFrequency)(row - 1);
}

static inline int rr_cop_frequency_row(RRCopFrequency choice)
{
    return choice == RR_COP_FREQUENCY_OFF ? 0 : (int)choice + 1;
}

uint32_t rr_cop_frequency_interval(RRCopFrequency choice);
bool rr_cop_frequency_refuses(RRCopFrequency choice, bool network);
bool rr_cop_frequency_extra_due(RRCopFrequency choice, uint32_t frame, bool network, bool cop_out, int player_z,
                                int finish_z);
bool rr_cop_frequency_extra_ready(RRCopFrequency choice, uint32_t frame, bool network, bool cop_out, int player_z,
                                  int finish_z, bool road_clear, bool *waiting);
bool rr_cop_frequency_spawn_steps(int player_tile, int far_tile, int *first, int *last);
bool rr_cop_frequency_tile_clear(int branches, int center, int left_edge, int right_edge);
const char *rr95_cop_frequency_name(RRCopFrequency choice);
bool rr95_cop_frequency_startup(RRSettings *settings);
RRCopFrequency rr95_cop_frequency_choice(void);
bool rr95_cop_frequency_select(RRCopFrequency choice);
char *rr95_cop_frequency_text(RRCopFrequencyText text, RRCopFrequency choice);

#endif
