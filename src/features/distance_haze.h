#ifndef RR95_DISTANCE_HAZE_H
#define RR95_DISTANCE_HAZE_H

#include <stdbool.h>
#include <stdint.h>
#include "rr95/renderer.h"
#include "rr95/settings.h"

typedef enum RRDistanceHaze { RR_DISTANCE_HAZE_OFF, RR_DISTANCE_HAZE_3DO, RR_DISTANCE_HAZE_COUNT } RRDistanceHaze;

enum { RR_HAZE_STEPS = 22, RR_HAZE_SKY = 3, RR_HAZE_NO_DEPTH = -1 };

#define RR_HAZE_CLIFF_WORD UINT32_C(0x0f001f00)

typedef uint8_t RRHazeTables[RR_HAZE_STEPS][256];

bool rr95_distance_haze_startup(RRSettings *settings);
RRDistanceHaze rr95_distance_haze_choice(void);
bool rr95_distance_haze_select(RRDistanceHaze choice);
const char *rr95_distance_haze_word(RRDistanceHaze choice);

int rr95_distance_haze_entry(uint32_t pixc, int depth, int *row, int *column);
int rr95_distance_haze_step(uint32_t pixc, int depth);
bool rr95_distance_haze_level(int step, double *scale, double *add);
void rr95_distance_haze_build(const uint8_t palette[1024], RRHazeTables tables);

bool rr95_distance_haze_begin(const void *surface, uint8_t *origin, long pitch, long width, long rows);
/* The same, with the quad corners' origin at column x and row y of the record. */
bool rr95_distance_haze_begin_at(const void *surface, uint8_t *origin, long pitch, long width, long rows, long x, long y);

/*
 * How the 32-bit picture smooths the haze. The 3DO keeps a piece at one level over a run of slots;
 * here it fades across that run, from the level of the next nearer run (low, 0 for none) at the run's
 * near edge to its own level at the run's far edge, where the 3DO's run ends too. near and far are
 * the fade (0 to 1) at the near and far edge of the piece's own slot. The horizon bands keep their
 * level (near == far == 1). False if the piece is not hazed.
 */
bool rr95_distance_haze_span(uint32_t pixc, int depth, int *low, double *near_alpha, double *far_alpha);

/*
 * The fallback when no neighboring slot shares an edge with a piece: which pair of a quad's opposite
 * edges are the two ends of its slot. Seen in perspective, the other two edges meet at a vanishing
 * point that shrinks the near end onto the far one by the same factor at both ends and in length.
 * For such a piece (across) the fade over the slot is start + dx * x + dy * y, 0 along the near end
 * and 1 along the far one. A level piece has both pairs parallel and of one length (a face toward
 * the camera, or an end seen edge on); other is anything that fits neither.
 */
typedef enum RRHazeShape {
    RR_HAZE_SHAPE_ACROSS,
    RR_HAZE_SHAPE_LEVEL,
    RR_HAZE_SHAPE_OTHER
} RRHazeShape;
RRHazeShape rr95_distance_haze_shape(const double x[4], const double y[4], double *start, double *dx, double *dy);

/* query reports whether races show the 32-bit twin, and the pixels per fixed-point coordinate unit. */
void rr95_distance_haze_full_color(bool (*query)(double *unit));
const RRRaceHaze *rr95_distance_haze_presented(const void *surface);
void rr95_distance_haze_race_startup(void);

#endif
