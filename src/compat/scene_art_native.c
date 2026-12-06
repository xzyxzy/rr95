#include "scene_art_native.h"
#include "maf_runtime_native.h"
#include "ANIMCHAN.H"
#include "ANIMREC.H"
#include "DYNFRAME.H"
#include "RECORDS.H"
#include "RENDERREC.H"
#include <stdlib.h>
#include <string.h>

int rr95_hazard_art_current(struct HazardActor *actor)
{
    uint64_t version = rr95_maf_borrow_version(actor->dwArt);
    if (actor->qwArtVersion != version || actor->dwAnimArt != actor->dwArt || (!version && actor->bAnimReady)) {
        actor->qwArtVersion = version;
        actor->dwAnimArt = actor->dwArt;
        actor->bAnimReady = 0;
        memset(actor->apSequences, 0, sizeof(actor->apSequences));
        AnimChannel *anim = (AnimChannel *)&actor->dwAnimCans;
        *anim = (AnimChannel){.ppSequences = (AnimFrame **)actor->apSequences, .bSeq = 0xff, .bNextSeq = 0xff};
        *(AnimChannel *)&actor->pDrawCans = (AnimChannel){.bSeq = 0xff, .bNextSeq = 0xff};
        actor->pSpriteShape = NULL;
    }
    return version != 0;
}

void rr95_hazard_draw_snapshot(struct HazardActor *actor)
{
    actor->pDrawCans = actor->dwAnimCans;
    actor->pDrawAnim = actor->dwAnimAnim;
    if (!actor->pDrawFrame) actor->pDrawFrame = actor->pAnimFrame;
}

enum { COLLISION_ART_BUCKETS = 64, BOX_INTS = 4, BOXES_KNOWN = 4 };

struct CollisionArt {
    struct CollisionArt *next;
    void *owner;
    int hazard;
    int *boxes;
    unsigned capacity;
    int data[3];
};

static struct CollisionArt *cache[COLLISION_ART_BUCKETS];

static struct CollisionArt *collision_art(void *owner, int hazard)
{
    size_t bucket = ((uintptr_t)owner >> 4) & (COLLISION_ART_BUCKETS - 1);
    struct CollisionArt *art;
    for (art = cache[bucket]; art; art = art->next)
        if (art->owner == owner) return art;
    art = calloc(1, sizeof(*art));
    if (!art) return NULL;
    art->next = cache[bucket];
    art->owner = owner;
    art->hazard = hazard;
    return cache[bucket] = art;
}

void rr95_scene_copy_collision(struct RoadTile *tile, unsigned index, int hazard,
                               struct SceneryList *list, const struct ShapeFrame *frame)
{
    unsigned count = (unsigned)frame->nBoxCount;
    if (!count || count > UINT8_MAX || !frame->pBoxes || (hazard && index >= 2)) return;
    void *owner = hazard ? (void *)&tile->aHazard[index] : &tile->scenery;
    struct CollisionArt *art = collision_art(owner, hazard);
    if (!art) return;
    size_t bytes = (size_t)count * BOX_INTS * sizeof(int);
    if (count > art->capacity) {
        int *boxes = realloc(art->boxes, bytes);
        if (!boxes) return;
        art->boxes = boxes;
        art->capacity = count;
    }
    memcpy(art->boxes, frame->pBoxes, bytes);
    list->bBoxCount = (BYTE)count;
    list->pBoxes = art->boxes;
    list->bFlags |= BOXES_KNOWN;
    const struct DynamicFrame *image = (const struct DynamicFrame *)frame->pSource;
    if (!hazard && image && image->dwMagic == DYNAMIC_FRAME_MAGIC) {
        list->dwFrameFlags = image->dwFlags;
        memcpy(art->data, image->adwFrameData, sizeof(art->data));
        list->pFrameData = art->data;
    }
}

void rr95_scene_clear_collision(void)
{
    for (unsigned i = 0; i < COLLISION_ART_BUCKETS; ++i) {
        while (cache[i]) {
            struct CollisionArt *art = cache[i];
            cache[i] = art->next;
            if (art->hazard) {
                struct TileHazard *hazard = art->owner;
                if (hazard->pBoxes == art->boxes) {
                    hazard->pBoxes = NULL;
                    hazard->bBoxCount = 0;
                    hazard->bFlags &= ~BOXES_KNOWN;
                }
            } else {
                struct SceneryList *scenery = art->owner;
                if (scenery->pBoxes == art->boxes) {
                    scenery->pBoxes = NULL;
                    scenery->bBoxCount = 0;
                    scenery->bFlags &= ~BOXES_KNOWN;
                }
                if (scenery->pFrameData == art->data) scenery->pFrameData = NULL;
            }
            free(art->boxes);
            free(art);
        }
    }
}
