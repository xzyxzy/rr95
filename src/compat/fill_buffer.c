#include "POLYGON.H"
#include "distance_haze_bridge.h"
#include "../renderer/twin_target.h"
#include <stdint.h>
#include <string.h>

void __fastcall FillBuffer(int count, BYTE color, BYTE *destination)
{
    if (rr95_haze_record && count > 0) {
        BYTE mark = rr95_haze_mark_for(color);
        long room, cell = rr95_haze_cell(destination, count, mark, &room);
        if (cell >= 0) {
            memset(rr95_haze_record->step + cell, mark, (size_t)room);
            if (mark) {
                memset(rr95_haze_record->written + cell, color, (size_t)room);
                rr95_haze_blend(cell, room);
            }
        }
    } else if (rr95_haze_lut && count > 0) {
        color = rr95_haze_lut[color];
    }
    if (!count) return;
    memset(destination, color, (uint32_t)count);
    if (!rr_twin_target.twin) return;
    uint32_t *twin = rr_twin_run(destination, (uint32_t)count);
    if (twin) {
        uint32_t pixel = RR_TWIN_PIXEL(rr_twin_target.lut, color, RR_TWIN_TAG_ROAD);
        for (uint32_t i = 0; i < (uint32_t)count; ++i) twin[i] = pixel;
        return;
    }
    for (uint32_t i = 0; i < (uint32_t)count; ++i) {
        uint32_t *one = rr_twin_at(destination + i);
        if (one) *one = RR_TWIN_PIXEL(rr_twin_target.lut, color, RR_TWIN_TAG_SYNC);
    }
}
