#include "TRAFFICART.H"
#include "RACESELECT.H"
#include "animation_archive_native.h"
#include "archive_native.h"
#include <stdio.h>
#include <string.h>

extern BYTE g_bHiResCars, g_bPreferVxdAllocation;
extern char *g_CourseDataNames[];
extern DWORD g_nResourceOpenError;
char *__fastcall BuildAssetPath(const char *, const char *, const char *);

AnimChunkPair g_aTrafficArtRecords[15];

void ClearTrafficArtSlots(void)
{
    memset(g_aTrafficArtRecords, 0, sizeof(g_aTrafficArtRecords));
    memset(g_aTrafficAnimFrames, 0, sizeof(g_aTrafficAnimFrames));
    memset(g_adwTrafficTypeFlags, 0, sizeof(g_adwTrafficTypeFlags));
    g_nTrafficTypeCount = 0;
    if (g_pTrafficArchive) FreeAssetCache(g_pTrafficArchive);
    g_pTrafficArchive = NULL;
}

void LoadCourseTrafficArt(void)
{
    static const int *const ids[] = {g_TrafficAnimRequestCars, g_TrafficAnimRequestCar1,
                                    (const int *)g_TrafficAnimRequestCar2[0]};
    ClearTrafficArtSlots();
    const char *course = g_CourseDataNames[(signed char)g_bCurrentCourseIndex];
    const char *path = g_bHiResCars ? BuildAssetPath("Data/Cars/Hi", course, ".CAR") : NULL;
    if (!path) path = BuildAssetPath("Data/Cars/", course, ".CAR");
    if (!path) return;
    struct IndexedArchive *archive = LoadPreparedArchive(path, g_bPreferVxdAllocation);
    if (!archive) return;
    g_pTrafficArchive = archive;

    int next_cans = 1, type = 0;
    void *previous_cans = NULL;
    for (; type < (int)(sizeof(g_aTrafficArtRecords) / sizeof(*g_aTrafficArtRecords)); ++type) {
        void *shape = rr95_archive_animation(archive, ANIM_TAG_ANIM, type + 1);
        if (!shape) {
            if (g_nResourceOpenError != RR95_ARCHIVE_ENTRY_MISSING) goto failed;
            break;
        }
        void *cans = rr95_archive_animation(archive, ANIM_TAG_CANS, next_cans);
        if (cans) {
            previous_cans = cans;
            ++next_cans;
        } else {
            if (g_nResourceOpenError != RR95_ARCHIVE_ENTRY_MISSING || !previous_cans) goto failed;
            cans = previous_cans;
        }
        AnimChunkPair *pair = &g_aTrafficArtRecords[type];
        *pair = (AnimChunkPair){cans, shape};
        for (unsigned seq = 0; seq < sizeof(ids) / sizeof(*ids); ++seq) {
            AnimFrame *frame = g_apTrafficAnimSlots[type][seq];
            if (!BuildAnimTableFromIdList(pair, ids[seq], frame, 1)) *frame = (AnimFrame){.nGroup = -1};
        }
        ResolveAnimFrameCel(pair, 0, 0, &g_adwTrafficTypeFlags[type]);
    }
    g_nTrafficTypeCount = (char)type;
    return;
 failed:
    fprintf(stderr, "rr95: traffic animation %d could not be bound\n", type + 1);
    ClearTrafficArtSlots();
}
