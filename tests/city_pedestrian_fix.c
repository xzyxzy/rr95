#include "../src/features/city_pedestrian_fix.h"
#include "../src/settings/feature_flags.h"
#include "NEARBYNET.H"
#include "TRAFFICVIEW.H"
#include "ANIMLOOK.H"
#include "ANIMREC.H"
#include "DYNFRAME.H"

#include <stdio.h>
#include <string.h>

static int failures;
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)

static struct RenderNode node;
static struct DynamicFrame image = {.dwMagic = DYNAMIC_FRAME_MAGIC, .nRight = 27, .nBottom = 63,
                                     .nWidth = 32, .nHeight = 64};
static struct ShapeFrame cel = {.pNode = &node, .pSource = (DWORD *)&image, .nWidth = 83, .nHeight = 92};
static AnimFrame pose;
static struct Entity actor = {.dwKind = NEARBY_HAZARD, .pDrawFrame = (DWORD)&pose};

void __fastcall ComputeRacerViewAngles(struct Entity *entity, int *angles, struct TileView *view)
{ (void)entity; (void)view; memset(angles, 0, 3 * sizeof *angles); }
int rr95_taunt_yaw(void *entity, const void *frame, int yaw) { (void)entity; (void)frame; return yaw; }
struct ShapeFrame *__fastcall ResolveAnimFrameCel(AnimChunkPair *art, int group, int frame, DWORD *flags)
{ (void)art; (void)group; (void)frame; *flags = SPRITE_MIRROR_X; return &cel; }

static bool selected(void)
{
    SelectRacerAnimFrame(&actor, NULL);
    return actor.pSpriteShape == &node;
}

int main(int argc, char **argv)
{
    const char *path = argc > 1 ? argv[1] : "city-pedestrian-fix-test.ini";
    RRSettings *store = NULL;
    remove(path);
    CHECK(rr_settings_open(path, &store) == RR_OK && rr95_city_pedestrian_fix_startup(store));
    memcpy(image.adwFrameData, "BMN1DS00", 8);
    CHECK(selected() && actor.nAnchorX == 13 && actor.nAnchorY == 63);
    CHECK(!cel.pAnchor && actor.dwSpriteFlags == SPRITE_MIRROR_X);

    /* A fall pose uses the same canvas but a wider, shorter crop. */
    memcpy(image.adwFrameData, "BMN1DS12", 8);
    image.nWidth = 64;
    image.nLeft = 3; image.nRight = 58; image.nTop = 1; image.nBottom = 20;
    CHECK(selected() && actor.nAnchorX == 27 && actor.nAnchorY == 19);
    POINT authored = {17, 9};
    cel.pAnchor = &authored;
    CHECK(selected() && actor.nAnchorX == 17 && actor.nAnchorY == 9);
    cel.pAnchor = NULL;

    actor.dwKind = NEARBY_TRAFFIC;
    CHECK(!selected());
    actor.dwKind = NEARBY_HAZARD;
    memcpy(image.adwFrameData, "BCHW100", 8);
    CHECK(!selected());
    memcpy(image.adwFrameData, "BMN1DS12", 8);
    image.nRight = image.nWidth;
    CHECK(!selected());
    image.nRight = 58;
    cel.pNode = NULL;
    CHECK(!selected() && actor.nAnchorX == 17 && actor.nAnchorY == 9);
    cel.pNode = &node;
    cel.pSource = NULL;
    CHECK(!selected());
    cel.pSource = (DWORD *)&image;
    image.dwMagic = 0;
    CHECK(!selected());
    image.dwMagic = DYNAMIC_FRAME_MAGIC;

    CHECK(rr_feature_flag_save(store, "RR95CityPedestrianFix", false));
    CHECK(rr_settings_close(store) == RR_OK && rr_settings_open(path, &store) == RR_OK);
    CHECK(rr95_city_pedestrian_fix_startup(store) && !selected());
    cel.pAnchor = &authored;
    CHECK(selected() && actor.nAnchorX == 17 && actor.nAnchorY == 9);
    CHECK(rr_settings_close(store) == RR_OK);
    remove(path);
    return failures ? 1 : 0;
}
