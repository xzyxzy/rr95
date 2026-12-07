#include <windows.h>
#include "RENDERREC.H"
#include "RENDERNODE.H"
#include "../src/features/building_end_faces.h"
#include "../src/compat/building_end_faces_bridge.h"
#include "../src/settings/feature_flags.h"

#include <stdio.h>
#include <string.h>

static int failures, pushes, spans[32][4];
static struct RenderNode pushed[32];

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)

struct RenderNode *__fastcall PushAxisAlignedNode(struct RenderNode *pTemplate, int *pSpan)
{
    (void)pTemplate;
    if (pushes < 32) memcpy(spans[pushes], pSpan, sizeof spans[0]);
    return &pushed[pushes++ % 32];
}

struct RenderNode *__fastcall EmitFlatColorQuad(POINT *pCorners, BYTE bColor)
{
    (void)pCorners;
    (void)bColor;
    return NULL;
}

static bool reload(const char *path, int value)
{
    RRSettings *settings = NULL;
    bool ok = rr_settings_open(path, &settings) == RR_OK;
    if (ok && value >= 0) ok = rr_feature_flag_save(settings, "RR95TiledBuildingEnds", value != 0);
    ok = ok && rr95_building_end_faces_startup(settings);
    if (settings) ok = rr_settings_close(settings) == RR_OK && ok;
    return ok;
}

static bool covers(int left, int width, int copies)
{
    int i, at = left;
    if (pushes != copies) return false;
    for (i = 0; i < copies; ++i) {
        if (spans[i][1] != at || spans[i][0] != 0x100000 || spans[i][2] != 0x400000) return false;
        at += spans[i][3];
    }
    return at == left + width;
}

static void face(int left, int width, int height)
{
    int span[4] = {0x100000, left, 0x400000, width};
    pushes = 0;
    rr95_building_end_face(NULL, span, height);
    CHECK(span[1] == left && span[3] == width);
}

int main(int argc, char **argv)
{
    const char *path = argc > 1 ? argv[1] : "building-end-faces-test.ini";
    remove(path);
    CHECK(reload(path, -1) && rr95_building_end_faces_enabled());

    CHECK(rr95_building_end_face_copies(0) == 1);
    CHECK(rr95_building_end_face_copies(383) == 1);
    CHECK(rr95_building_end_face_copies(384) == 2);
    CHECK(rr95_building_end_face_copies(480) == 2);
    CHECK(rr95_building_end_face_copies(560) == 2);
    CHECK(rr95_building_end_face_copies(640) == 3);
    CHECK(rr95_building_end_face_copies(800) == 3);
    CHECK(rr95_building_end_face_copies(1040) == 4);
    CHECK(rr95_building_end_face_copies(1200) == 5);
    CHECK(rr95_building_end_face_copies(1440) == 6);
    CHECK(rr95_building_end_face_copies(100000) == 16);

    face(0x2000000, 0x1234567, 1040);
    CHECK(covers(0x2000000, 0x1234567, 4));
    face(0x2000000, -0x1234567, 800);
    CHECK(covers(0x2000000, -0x1234567, 3));
    CHECK(spans[0][3] < 0 && spans[1][3] < 0 && spans[2][3] < 0);
    face(0x2000000, 0x10000, 300);
    CHECK(covers(0x2000000, 0x10000, 1));

    CHECK(reload(path, 0) && !rr95_building_end_faces_enabled());
    face(0x2000000, 0x1234567, 1040);
    CHECK(covers(0x2000000, 0x1234567, 1));

    CHECK(reload(path, -1) && !rr95_building_end_faces_enabled());
    CHECK(reload(path, 1) && rr95_building_end_faces_enabled());
    remove(path);
    puts("End walls repeat once per 256 units of height with no gap or overlap, one stretched copy when off.");
    return failures ? 1 : 0;
}
