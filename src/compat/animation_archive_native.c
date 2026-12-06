#include "animation_archive_native.h"
#include "archive_native.h"
#include "cans_native.h"
#include "rran_native.h"
#include "ANIMLOOK.H"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern DWORD g_nResourceOpenError;

void *rr95_animation_entry(struct ResourceEntry *entry)
{
    void *view;
    void (*release)(void *);
    if (!entry) return NULL;
    if (!entry->pPayload || entry->nSize <= 0) {
        g_nResourceOpenError = ERROR_INVALID_DATA;
        return NULL;
    }
    if (entry->pDerived) return entry->pDerived;
    if (entry->nTag == ANIM_TAG_CANS) {
        view = rr95_cans_decode(entry->pPayload, (size_t)entry->nSize);
        release = free;
    } else if (entry->nTag == ANIM_TAG_ANIM) {
        view = rr95_rran_decode(entry->pPayload, (size_t)entry->nSize);
        release = rr95_rran_destroy;
    } else {
        g_nResourceOpenError = ERROR_INVALID_DATA;
        return NULL;
    }
    if (!view) {
        fprintf(stderr, "rr95: animation entry %04lX:%d (%d bytes) could not be decoded\n",
                (unsigned long)entry->nTag, entry->nId, entry->nSize);
        g_nResourceOpenError = ERROR_INVALID_DATA;
        return NULL;
    }
    entry->pDerived = view;
    entry->pReleaseDerived = release;
    return view;
}

void *rr95_archive_animation(struct IndexedArchive *archive, DWORD tag, int id)
{
    return rr95_animation_entry(rr95_archive_prepared_entry(archive, tag, id));
}

int rr95_bind_racer_animation_pairs(struct IndexedArchive *archive,
                                    AnimChunkPair bodies[2], AnimChunkPair shadows[2])
{
    AnimChunkPair staged_bodies[2], staged_shadows[2];
    for (int i = 0; i < 2; ++i) {
        void *cans = rr95_archive_animation(archive, ANIM_TAG_CANS, i + 1);
        if (!cans) return 0;
        void *body = rr95_archive_animation(archive, ANIM_TAG_ANIM, i + 1);
        if (!body) return 0;
        void *shadow = rr95_archive_animation(archive, ANIM_TAG_ANIM, i + 3);
        if (!shadow) return 0;
        staged_bodies[i] = (AnimChunkPair){cans, body};
        staged_shadows[i] = (AnimChunkPair){cans, shadow};
    }
    memcpy(bodies, staged_bodies, sizeof(staged_bodies));
    memcpy(shadows, staged_shadows, sizeof(staged_shadows));
    return 1;
}
