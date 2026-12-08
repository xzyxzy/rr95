#include "anim_fixture.h"
#include "render_template_check.h"
#include "archive_native.h"
#include "TRAFFICART.H"
#include "ANIMREC.H"
#include "RECORDS.H"
#include "RENDERVIEW.H"
#include "texture_span_bounds.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#if defined(_WIN64)
#include "animation_archive_native.h"
#include "cans_native.h"
#include "maf_family_native.h"
#include "rran_native.h"
#include "scene_art_native.h"
#include "texture_image_native.h"
#else
#include "MIPIMAGE.H"
#endif

#define REQUIRE(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); exit(1); } } while (0)

DWORD g_adwReciprocalTable[1024], g_nResourceOpenError, g_aFamilyHeaderScratch[4];
BYTE g_abFloorLog2[257], *g_pTextureLineSource, *g_pTexelSpanDest;
int g_nArchivePageTouch;
BYTE g_bHiResCars = 1, g_bPreferVxdAllocation;
char g_abRaceSelection[2];
char *g_CourseDataNames[] = {"Fixture"};
static char global_path[MAX_PATH], traffic_path[MAX_PATH];
static unsigned pool_live;

void ClearTrafficArtSlots(void);
void __fastcall InitializeTrafficVehicleAnim(AnimChannel *, signed char);
void __fastcall FixupDataPointers(struct AnimShape *);

DWORD *__fastcall PoolAlloc(unsigned bytes)
{
    void *p = VirtualAlloc(NULL, bytes, MEM_RESERVE | MEM_COMMIT | MEM_TOP_DOWN, PAGE_READWRITE);
    if (p) ++pool_live;
    return p;
}

void __fastcall PoolFree(void *p)
{
    if (p) { REQUIRE(pool_live && VirtualFree(p, 0, MEM_RELEASE)); --pool_live; }
}

DWORD __fastcall AllocPooledBuffer(DWORD bytes, BYTE flags, DWORD **buffer, struct PooledAlloc *record)
{
    (void)flags;
    *record = (struct PooledAlloc){.pBuffer = *buffer = PoolAlloc(bytes)};
    return *buffer ? 0 : 1;
}

void __fastcall FreePooledBuffer(struct PooledAlloc *record)
{
    PoolFree(record->pBuffer);
    record->pBuffer = NULL;
}

DWORD GetArchiveBlockPrefixSize(void) { return 8; }

int __fastcall explode(DWORD (__fastcall *read)(void *, DWORD *, DWORD *),
                       void (__fastcall *write)(void *, DWORD *, DWORD *), void *work, DWORD *ctx)
{
    (void)read; (void)write; (void)work; (void)ctx;
    REQUIRE(0 && "fixture entries are not compressed");
    return 1;
}

DWORD __fastcall crc32(BYTE *data, DWORD *size, DWORD *crc)
{
    (void)data; (void)size; (void)crc;
    REQUIRE(0 && "fixture entries are not compressed");
    return 0;
}

char *__fastcall BuildAssetPath(const char *folder, const char *name, const char *extension)
{
    REQUIRE(!strcmp(name, "Fixture") && !strcmp(extension, ".CAR"));
    if (!strcmp(folder, "Data/Cars/Hi")) return NULL;
    REQUIRE(!strcmp(folder, "Data/Cars/"));
    return traffic_path;
}

char __fastcall SetRiderAnimSequence(AnimChannel *channel, char sequence)
{
    channel->bSeq = (BYTE)sequence;
    return 1;
}

char __fastcall SetRiderAnimNext(AnimChannel *channel, char sequence)
{
    channel->bNextSeq = (BYTE)sequence;
    return 1;
}

void __fastcall TickAnimSequenceState(AnimChannel *channel) { REQUIRE(channel->chunks.pAnim); }

static void temp_file(char path[MAX_PATH])
{
    char temp[MAX_PATH];
    DWORD length = GetTempPathA(sizeof(temp), temp);
    REQUIRE(length && length < sizeof(temp) && GetTempFileNameA(temp, "rra", 0, path));
}

static void write_archive(const char *path, int traffic)
{
    enum { DIRECTORY = 56, DATA = 0x180, COUNT_LIMIT = 6, STRIDE = ANIM_TEST_RRAN_BYTES };
    BYTE wire[DATA + COUNT_LIMIT * STRIDE] = {0};
    unsigned shapes = traffic ? 3 : 4, count = traffic ? 4 : 6;
    for (unsigned i = 0; i < count; ++i) {
        size_t offset = DATA + i * STRIDE, entry = DIRECTORY + 16 + i * 32;
        size_t size = i < shapes ? anim_test_shape(wire + offset, traffic && i == 0 ? 12 : 3, traffic) :
                                    anim_test_cans(wire + offset);
        REQUIRE(size <= STRIDE);
        anim_put(wire, entry, i < shapes ? ANIM_TEST_ANIM : ANIM_TEST_CANS);
        anim_put(wire, entry + 4, i < shapes ? i + 1 : i + 1 - shapes);
        anim_put(wire, entry + 8, (DWORD)offset); anim_put(wire, entry + 12, (DWORD)size);
    }
    anim_put(wire, 8, 2); anim_put(wire, 16, DIRECTORY);
    anim_put(wire, 20, 16 + 32 * count); anim_put(wire, 48, 16 + 32 * count);
    anim_put(wire, DIRECTORY, 0x44495220); anim_put(wire, DIRECTORY + 4, 16 + 32 * count);
    anim_put(wire, DIRECTORY + 8, count);
    FILE *file = fopen(path, "wb");
    REQUIRE(file && fwrite(wire, 1, sizeof(wire), file) == sizeof(wire) && !fclose(file));
}

static void check_riders(void)
{
    struct IndexedArchive *archive = LoadPreparedArchive(global_path, 0);
    REQUIRE(archive);
    AnimChunkPair riders[2] = {0}, shadows[2] = {0};
#if defined(_WIN64)
    REQUIRE((uintptr_t)archive->pImage > UINT32_MAX);
    REQUIRE(rr95_bind_racer_animation_pairs(archive, riders, shadows));
    REQUIRE(rr95_archive_animation(archive, ANIM_TAG_ANIM, 1) == riders[0].pAnim);
#else
    for (int i = 0; i < 2; ++i) {
        riders[i] = (AnimChunkPair){LoadTaggedChunk(ANIM_TAG_CANS, i + 1, 8), LoadTaggedChunk(ANIM_TAG_ANIM, i + 1, 8)};
        shadows[i] = (AnimChunkPair){riders[i].pCans, LoadTaggedChunk(ANIM_TAG_ANIM, i + 3, 8)};
        REQUIRE(riders[i].pCans && riders[i].pAnim && shadows[i].pAnim);
        FixupDataPointers(riders[i].pAnim);
        FixupDataPointers(shadows[i].pAnim);
    }
#endif
    for (int i = 0; i < 2; ++i) {
        AnimFrame step;
        DWORD flags;
        REQUIRE(riders[i].pCans == shadows[i].pCans && riders[i].pAnim != shadows[i].pAnim);
        REQUIRE(ResolveAnimVariantSet(&riders[i], (const int[]){ANIM_TEST_CAR, 0x100}, &step));
        REQUIRE(step.nGroup == 0 && step.bTicks == 2 && step.bTransition == 1 && step.pFlagList[0] == 2);
        struct ShapeFrame *body = ResolveAnimFrameCel(&riders[i], step.nGroup, 0, &flags);
        REQUIRE(body && flags == 0x10000000 && body->pNode->nWidth == (int)g_adwReciprocalTable[16]);
        REQUIRE(!pglc_test_template_mismatch(body->pNode, 0));
        struct ShapeFrame *shadow = ResolveAnimFrameCel(&shadows[i], step.nGroup, 1, &flags);
        REQUIRE(shadow && flags == 0x20000000 && shadow->pNode != body->pNode && shadow->nBoxCount == 1);
        REQUIRE(body->pAnchor->x == -3 && body->pAnchor->y == 7 && shadow->pAnchor->y == 9);
        REQUIRE(*body->pSource == ANIM_TEST_RAW + 2 && *shadow->pSource == ANIM_TEST_RAW + 2);
#if defined(_WIN64)
        REQUIRE(body->pNode->pPalette[0] == 0x1234 && body->pNode->dwPaletteCount == 4);
        REQUIRE((uintptr_t)body->pSource > UINT32_MAX);
        REQUIRE(!ResolveAnimFrameCel(&riders[i], 0, 2, &flags));
        REQUIRE(!SelectShapeFrameRecord(riders[i].pAnim, -1));
#else
        REQUIRE(*(const WORD *)body->pNode->dwPlut == 0x1234);
#endif
    }
    REQUIRE(!FreeAssetCache(archive) && !pool_live);
}

static void check_traffic(void)
{
    for (unsigned run = 0; run < 2; ++run) {
        AnimChannel channels[3] = {0};
        LoadCourseTrafficArt();
        REQUIRE(g_pTrafficArchive && g_nTrafficTypeCount == 3);
        for (unsigned i = 0; i < 3; ++i) {
            InitializeTrafficVehicleAnim(&channels[i], (signed char)i);
            REQUIRE(channels[i].chunks.pCans && channels[i].chunks.pCans == channels[0].chunks.pCans);
            REQUIRE(channels[i].ppSequences[0]->nGroup == 0 && g_adwTrafficTypeFlags[i] == 0x10000000);
            struct ShapeFrame *first = SelectShapeFrameRecord(channels[i].chunks.pAnim, 0);
            struct ShapeFrame *last = SelectShapeFrameRecord(channels[i].chunks.pAnim, 2);
            REQUIRE(first && last && first->pSource == last->pSource);
            const struct DynamicFrame *frame = (const struct DynamicFrame *)last->pSource;
            REQUIRE(frame->dwMagic == DYNAMIC_FRAME_MAGIC && *frame->pPixels == 0x20);
        }
        struct ShapeFrame *fourth = SelectShapeFrameRecord(channels[0].chunks.pAnim, 9);
        struct ShapeFrame *twelfth = SelectShapeFrameRecord(channels[0].chunks.pAnim, 11);
        REQUIRE(fourth && twelfth && fourth->pSource == twelfth->pSource);
        REQUIRE(((struct DynamicFrame *)fourth->pSource)->dwFlags & 1);
        REQUIRE(*((struct DynamicFrame *)fourth->pSource)->pPixels == 0x29);
        ClearTrafficArtSlots();
        REQUIRE(!pool_live);
#if defined(_WIN64)
        REQUIRE(!g_pTrafficArchive && !g_nTrafficTypeCount && !g_aTrafficArtRecords[0].pAnim);
#else
        g_pTrafficArchive = NULL; /* The reference leaves its released handle behind. */
#endif
    }
}

#if defined(_WIN64)
static uint64_t bank_version;
uint64_t rr95_maf_borrow_version(DWORD art) { (void)art; return bank_version; }

static void check_compact_mip(void)
{
    enum { MIP = 0x1c, PIXELS = 0x22, TEXELS = 16 };
    BYTE wire[MIP + PIXELS + TEXELS] = {0};
    anim_put(wire, 0, DYNAMIC_FRAME_MAGIC);
    anim_put(wire, 8, 0x00070001); /* 2x8 source rectangle. */
    anim_put(wire, MIP + 4, 2);
    anim_put(wire, MIP + 8, 8);
    anim_put(wire, MIP + 12, 1);
    anim_put(wire, MIP + 28, PIXELS); /* Pixels overlap only unused mask words. */
    memset(wire + MIP + PIXELS, 0xf6, TEXELS);
    struct DynamicFrame *frame = rr95_decode_dynamic_frame(wire, sizeof(wire));
    REQUIRE(frame && frame->pPixels == wire + MIP + PIXELS && frame->pPixels[15] == 0xf6);
    free(frame);
    REQUIRE(!rr95_decode_dynamic_frame(wire, sizeof(wire) - 1));
    pglc_test_put16(wire, 8, 3); /* Requested draw rectangle crosses the stored pitch. */
    REQUIRE(!rr95_decode_dynamic_frame(wire, sizeof(wire)));
    frame = rr95_decode_animation_frame(wire, sizeof(wire));
    REQUIRE(frame && frame->nRight == 1);
    free(frame);
    anim_put(wire, MIP + 28, 31); /* Not allowed to overlap the offset itself. */
    REQUIRE(!rr95_decode_animation_frame(wire, sizeof(wire)));
}

static void check_padded_mips(void)
{
    enum { MIP = 0x1c, FIRST = 0x30, FIRST_BYTES = 42, SECOND = FIRST + FIRST_BYTES, SECOND_BYTES = 13 };
    BYTE wire[MIP + SECOND + SECOND_BYTES] = {0};
    anim_put(wire, 0, DYNAMIC_FRAME_MAGIC);
    anim_put(wire, 4, 0x00010002);
    anim_put(wire, 8, 0x00040009); /* Inclusive overhang on both axes of an 8x4 image. */
    anim_put(wire, MIP + 4, 8);
    anim_put(wire, MIP + 8, 4);
    anim_put(wire, MIP + 12, 2);
    anim_put(wire, MIP + 28, FIRST);
    anim_put(wire, MIP + 40, SECOND);
    wire[MIP + FIRST + FIRST_BYTES - 1] = 0x54;
    wire[MIP + SECOND + SECOND_BYTES - 1] = 0xf3;
    struct DynamicFrame *frame = rr95_decode_animation_frame(wire, sizeof(wire));
    REQUIRE(frame && frame->nLeft == 2 && frame->nTop == 1 && frame->nRight == 9 && frame->nBottom == 4);
    REQUIRE(rr95_texture_level(frame, 0)[frame->nBottom * 8 + frame->nRight] == 0x54);
    REQUIRE(rr95_texture_level(frame, 1)[(frame->nBottom >> 1) * 4 + (frame->nRight >> 1)] == 0xf3);
    free(frame);
    REQUIRE(!rr95_decode_dynamic_frame(wire, sizeof(wire)));

    frame = rr95_decode_animation_frame(wire, sizeof(wire) - 1);
    REQUIRE(frame && frame->nRight == 7 && frame->nBottom == 3);
    free(frame);
    anim_put(wire, MIP + 40, SECOND - 1);
    frame = rr95_decode_animation_frame(wire, sizeof(wire));
    REQUIRE(frame && frame->nRight == 7 && frame->nBottom == 3);
    free(frame);
}

static void check_mip_spans(void)
{
    enum { MIP = 0x1c, MEDIUM = 56, SMALL = MEDIUM + 8, LARGE = SMALL + 2 };
    BYTE wire[MIP + LARGE + 32] = {0};
    anim_put(wire, 0, DYNAMIC_FRAME_MAGIC);
    anim_put(wire, 8, 0x00030007);
    anim_put(wire, MIP + 4, 8); anim_put(wire, MIP + 8, 4); anim_put(wire, MIP + 12, 3);
    anim_put(wire, MIP + 28, LARGE); anim_put(wire, MIP + 40, MEDIUM); anim_put(wire, MIP + 52, SMALL);
    struct DynamicFrame *frame = rr95_decode_dynamic_frame(wire, sizeof(wire));
    REQUIRE(frame && rr95_texture_level(frame, 0) == wire + MIP + LARGE);
    REQUIRE(rr95_texture_level(frame, 1) == wire + MIP + MEDIUM && rr95_texture_level(frame, 2) == wire + MIP + SMALL);
    free(frame);

    anim_put(wire, MIP + 52, MEDIUM); /* Two levels share one adequately backed pixel address. */
    frame = rr95_decode_dynamic_frame(wire, sizeof(wire));
    REQUIRE(frame && rr95_texture_level(frame, 1) == rr95_texture_level(frame, 2));
    free(frame);
    anim_put(wire, MIP + 52, SMALL - 1); /* The middle level is short, not the enclosing payload. */
    REQUIRE(!rr95_decode_dynamic_frame(wire, sizeof(wire)) && !rr95_decode_animation_frame(wire, sizeof(wire)));
    pglc_test_put16(wire, 8, 9);
    REQUIRE(!rr95_decode_animation_frame(wire, sizeof(wire)));

    /* At width five the nominal right edge shifts to column two at level one.
     * A two-byte level cannot back that inclusive coordinate. */
    anim_put(wire, MIP + 4, 5); anim_put(wire, MIP + 8, 2); anim_put(wire, MIP + 12, 2);
    anim_put(wire, MIP + 28, MEDIUM + 2); anim_put(wire, MIP + 40, MEDIUM);
    anim_put(wire, 8, 0x00010004);
    REQUIRE(!rr95_decode_animation_frame(wire, sizeof(wire)));
    pglc_test_put16(wire, 8, 6); /* Clipping to four still cannot fit this level. */
    REQUIRE(!rr95_decode_animation_frame(wire, sizeof(wire)));
    anim_put(wire, MIP + 28, MEDIUM + 3);
    frame = rr95_decode_animation_frame(wire, sizeof(wire));
    REQUIRE(frame && frame->nRight == 4);
    free(frame);
}

static void check_streamed(void)
{
    enum { SHAPE = 32, CANS = SHAPE + ANIM_TEST_RRAN_BYTES, BYTES = 4096 };
    BYTE *image = (BYTE *)PoolAlloc(BYTES);
    REQUIRE(image && (uintptr_t)image > UINT32_MAX);
    anim_put(image, 0, 1); anim_put(image, 4, 8);
    anim_put(image, 8, 3); anim_put(image, 12, SHAPE - 8);
    anim_put(image, 16, 24 - 8); anim_put(image, 20, CANS - 8);
    anim_put(image, 24, 0x4f465354); anim_put(image, 28, SHAPE - 24);
    size_t shape_size = anim_test_shape(image + SHAPE, 12, 1);
    size_t cans_size = anim_test_cans(image + CANS);
    DWORD saved;
    REQUIRE(VirtualProtect(image, BYTES, PAGE_READONLY, &saved));
    RR95MafFamily family = {0};
    REQUIRE(rr95_maf_family_bind(&family, image, BYTES) == RR95_MAF_DECODE_OK);
    AnimChunkPair art = {rr95_maf_family_get_entry(&family, 0, 2), rr95_maf_family_get_entry(&family, 0, 0)};
    REQUIRE(art.pCans && art.pAnim && art.pAnim == rr95_maf_family_get_entry(&family, 0, 1));
    struct ShapeFrame *frame = SelectShapeFrameRecord(art.pAnim, 2);
    REQUIRE(frame && frame->nBoxCount == 1);
    struct RoadTile tile = {0};
    rr95_scene_copy_collision(&tile, 0, 0, &tile.scenery, frame);
    REQUIRE(tile.scenery.pBoxes && tile.scenery.pBoxes != frame->pBoxes);
    REQUIRE(tile.scenery.pFrameData && (DWORD)tile.scenery.pFrameData[0] == 0x456789ab);

    struct HazardActor actor = {0};
    bank_version = 1;
    REQUIRE(rr95_hazard_art_current(&actor));
    actor.dwAnimAnim = art.pAnim;
    actor.dwAnimCans = art.pCans;
    actor.bAnimReady = 1;
    rr95_hazard_draw_snapshot(&actor);
    REQUIRE(actor.pDrawAnim == art.pAnim);
    rr95_maf_family_destroy(&family);
    bank_version = 2;
    REQUIRE(rr95_hazard_art_current(&actor) && !actor.bAnimReady && !actor.pDrawAnim && !actor.dwAnimCans);
    REQUIRE(tile.scenery.pBoxes[0] == -8 && (DWORD)tile.scenery.pFrameData[0] == 0x456789ab);
    rr95_scene_clear_collision();
    REQUIRE(!tile.scenery.pBoxes && !tile.scenery.pFrameData);

    REQUIRE(!rr95_rran_decode(image + SHAPE, shape_size - 1));
    REQUIRE(!rr95_cans_decode(image + CANS, cans_size - 1));
    REQUIRE(VirtualProtect(image, BYTES, PAGE_READWRITE, &saved));
    anim_put(image + SHAPE, 28 + 11 * 28 + 12, UINT32_MAX);
    anim_put(image + SHAPE, 28 + 11 * 28 + 16, 1);
    REQUIRE(rr95_maf_family_bind(&family, image, BYTES) == RR95_MAF_DECODE_CHUNK_REJECTED);
    REQUIRE(!family.tree.root && !family.sprites);
    PoolFree(image);
}
#endif

static void check_city_frame(const char *path)
{
    struct IndexedArchive *archive = LoadPreparedArchive(path, 0);
    REQUIRE(archive);
#if defined(_WIN64)
    struct AnimShape *shape = rr95_archive_animation(archive, ANIM_TAG_ANIM, 2);
    REQUIRE(shape);
#else
    struct AnimShape *shape = (struct AnimShape *)LoadTaggedChunk(ANIM_TAG_ANIM, 2, 8);
    REQUIRE(shape);
    FixupDataPointers(shape);
#endif
    struct ShapeFrame *car = SelectShapeFrameRecord(shape, 9);
    REQUIRE(car && car->pSource);
    const struct DynamicFrame *frame = (const struct DynamicFrame *)car->pSource;
    REQUIRE(frame->dwMagic == DYNAMIC_FRAME_MAGIC && frame->nWidth == 64 && frame->nHeight == 42);
    REQUIRE(frame->nLeft == 0 && frame->nTop == 0 && frame->nRight == 65 && frame->nBottom == 41);
    static const uint32_t stored[] = {0x0eb847a1, 0xb06ef14b, 0x56f9fabe, 0xa5d25d9c, 0xacc7d7c3, 0xd6bd8707};
    static const uint32_t rendered[] = {0x07f8d7d8, 0x7797b307, 0xf1cf2ac6, 0xe8d2fcee, 0xb9bba746, 0x535c73e3};
    static const TextureSpanFn spans[9] = {
        BlitTransparentTextureSpanPitch1, BlitTransparentTextureSpanPitch2, BlitTransparentTextureSpanPitch4,
        BlitTransparentTextureSpanPitch8, BlitTransparentTextureSpanPitch16, BlitTransparentTextureSpanPitch32,
        BlitTransparentTextureSpanPitch64, BlitTransparentTextureSpanPitch128, BlitTransparentTextureSpanPitch256
    };
    REQUIRE(frame->nFrameCount == 6 && (frame->dwFlags & TEXTURE_ZERO_TRANSPARENT));
    for (int i = 0; i < frame->nFrameCount; ++i) {
#if defined(_WIN64)
        BYTE *pixels = rr95_texture_level(frame, i);
#else
        const struct MipImage *mip = (const struct MipImage *)&frame->dwMipBase;
        BYTE *pixels = mip->aFrames[i].pPixels;
#endif
        int pitch = frame->nWidth >> i, width = (frame->nRight >> i) + 1;
        uint32_t raw = 2166136261u, drawn = 2166136261u;
        TextureSpanFn draw = rr95_mip_span(spans, frame->nWidth, frame->nHeight, i);
        REQUIRE(pixels && draw);
        g_pTextureLineSource = pixels;
        for (int y = 0; y <= frame->nBottom >> i; ++y) {
            BYTE row[66] = {0};
            g_pTexelSpanDest = row;
            draw(width, (DWORD)y << 16, 0, 1u << 16, 0);
            for (int x = 0; x < width; ++x) {
                raw = (raw ^ pixels[y * pitch + x]) * 16777619u;
                drawn = (drawn ^ row[x]) * 16777619u;
            }
        }
        printf("CITY.CAR frame 9 mip %d: stored %08lx, rendered %08lx\n", i, (unsigned long)raw, (unsigned long)drawn);
        REQUIRE(raw == stored[i] && drawn == rendered[i]);
    }
    g_pTexelSpanDest = g_pTextureLineSource = NULL;
    REQUIRE(!FreeAssetCache(archive) && !pool_live);
}

int main(int argc, char **argv)
{
    for (unsigned i = 0; i < 1024; ++i) g_adwReciprocalTable[i] = i;
    for (unsigned i = 2; i <= 256; ++i) g_abFloorLog2[i] = 1 + g_abFloorLog2[i / 2];
    if (argc == 2) {
        check_city_frame(argv[1]);
        return 0;
    }
    REQUIRE(argc == 1);
    temp_file(global_path); temp_file(traffic_path);
    write_archive(global_path, 0); write_archive(traffic_path, 1);
    check_riders();
    check_traffic();
#if defined(_WIN64)
    check_compact_mip();
    check_padded_mips();
    check_mip_spans();
    check_streamed();
#endif
    REQUIRE(!pool_live && DeleteFileA(global_path) && DeleteFileA(traffic_path));
    puts("RRAN source sharing, CANS selections, archive reuse and animation teardown passed.");
    return 0;
}
