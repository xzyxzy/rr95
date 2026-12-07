#ifndef RR95_DISTANCE_HAZE_BRIDGE_H
#define RR95_DISTANCE_HAZE_BRIDGE_H

struct RenderNode;
extern struct RenderNode *g_pRenderPoolFirstEmptySlot;

enum { RR95_HAZE_SKY_INDEX = 3 };

typedef struct RRHazeRecord {
    unsigned char *frame;
    long pitch, width, rows, top, bottom;
    unsigned char *step, *written;
    unsigned char *low, *fraction;
} RRHazeRecord;

/*
 * Where the quad being drawn sits between two haze levels, for a record with low and fraction: a
 * pixel at cell column x and row y gets low and at + dx * x + dy * y clamped to 0..255.
 */
typedef struct RRHazeRamp {
    unsigned char low;
    float at, dx, dy;
} RRHazeRamp;

extern RRHazeRecord *rr95_haze_record;
extern unsigned char rr95_haze_mark;
extern const unsigned char *rr95_haze_lut;
extern RRHazeRamp rr95_haze_ramp;

/* Only a hazed span can extend the band. Nearer spans and shadows can only cover an existing mark. */
static inline long rr95_haze_cell(const unsigned char *destination, long count, int marking, long *room)
{
    RRHazeRecord *record = rr95_haze_record;
    long offset = (long)(destination - record->frame), x, y;
    *room = 0;
    if (offset < 0 || count <= 0) return -1;
    y = offset / record->pitch;
    x = offset % record->pitch;
    if (y >= record->rows || x >= record->width) return -1;
    if (!marking && (y < record->top || y >= record->bottom)) return -1;
    if (y < record->top) record->top = y;
    if (y >= record->bottom) record->bottom = y + 1;
    *room = record->width - x < count ? record->width - x : count;
    return y * record->width + x;
}

static inline float rr95_haze_ramp_start(long cell)
{
    const RRHazeRamp *ramp = &rr95_haze_ramp;
    long width = rr95_haze_record->width;
    return ramp->at + ramp->dx * (float)(cell % width) + ramp->dy * (float)(cell / width);
}

static inline void rr95_haze_blend_one(long cell, float at)
{
    RRHazeRecord *record = rr95_haze_record;
    record->low[cell] = rr95_haze_ramp.low;
    record->fraction[cell] = at <= 0 ? 0 : at >= 255 ? 255 : (unsigned char)(at + 0.5f);
}

static inline void rr95_haze_blend(long cell, long count)
{
    float at;
    long i;
    if (!rr95_haze_record->fraction || count <= 0) return;
    at = rr95_haze_ramp_start(cell);
    for (i = 0; i < count; ++i, at += rr95_haze_ramp.dx) rr95_haze_blend_one(cell + i, at);
}

static inline unsigned char rr95_haze_mark_for(unsigned char color)
{
    return color && color != RR95_HAZE_SKY_INDEX ? rr95_haze_mark : 0;
}

int rr95_distance_haze_active(void);
void rr95_distance_haze_depth(const void *cursor, int depth);
unsigned rr95_distance_haze_node(const void *node, unsigned long pixc);
/*
 * For the 32-bit picture: ramp notes each flushed piece's corners and depth; at, as its quad is drawn,
 * sets rr95_haze_ramp. A piece's near end is the edge it shares with the next nearer slot's piece
 * (its far end, the one it shares with the next farther), else its shape decides.
 */
void rr95_distance_haze_ramp(const void *node, unsigned long pixc, const void *queue, const int corners[8]);
void rr95_distance_haze_at(const void *queue);
void rr95_distance_haze_flushed(const void *base);
void rr95_distance_haze_quad(unsigned step);
void rr95_distance_haze_raster(void);
void rr95_distance_haze_end(void);

#endif
