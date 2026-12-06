#include "cans_native.h"
#include "sprite_wire.h"
#include "ANIMLOOK.H"
#include "ANIMREC.H"
#include <stdlib.h>

enum { CANS_VIEW = 0x63616e73, CHUNK_ATTR = 0x41545452, CHUNK_ACTN = 0x4143544e, CHUNK_HEAD = 12 };

struct RR95CansGroup {
    struct AnimGroup *group;
    DWORD *flags;
};

struct RR95Cans {
    DWORD tag;
    int count;
    struct AnimEntry *entries;
    struct RR95CansGroup groups[];
};

_Static_assert(offsetof(struct AnimGroup, aCels) == 16 && sizeof(struct AnimCel) == 28 &&
               sizeof(struct AnimEntry) == 16, "CANS scalars are the original wire records");

struct RR95Cans *rr95_cans_decode(const void *data, size_t bytes)
{
    const BYTE *wire = data;
    const BYTE *flags = NULL, *entries = NULL;
    size_t flag_bytes = 0, entry_bytes = 0;
    if (!wire || ((uintptr_t)wire & 3) || bytes < CHUNK_HEAD || rr95_sprite_u32(wire) != ANIM_TAG_CANS) return NULL;
    size_t primary = rr95_sprite_u32(wire + 4);
    DWORD version = rr95_sprite_u32(wire + 8);
    size_t group_offset = version == 1 ? 48 : 16;
    if (version < 1 || version > 4 || primary < group_offset || primary > bytes || (primary & 3)) return NULL;
    unsigned count = rr95_sprite_u32(wire + group_offset - 4);
    if (!count || count > (primary - group_offset) / offsetof(struct AnimGroup, aCels)) return NULL;
    for (size_t offset = primary; !entries; ) {
        const BYTE *chunk = rr95_sprite_span(wire, bytes, offset, CHUNK_HEAD);
        if (!chunk) return NULL;
        size_t length = rr95_sprite_u32(chunk + 4);
        if (length < CHUNK_HEAD || length > bytes - offset || (length & 3)) return NULL;
        switch (rr95_sprite_u32(chunk)) {
        case CHUNK_ATTR:
            if (flags || rr95_sprite_u32(chunk + 8) != count) return NULL;
            flags = chunk + CHUNK_HEAD;
            flag_bytes = length - CHUNK_HEAD;
            break;
        case CHUNK_ACTN:
            if (rr95_sprite_u32(chunk + 8) != count) return NULL;
            entries = chunk + CHUNK_HEAD;
            entry_bytes = length - CHUNK_HEAD;
            break;
        }
        offset += length;
    }
    if (!flags || count > entry_bytes / sizeof(struct AnimEntry)) return NULL;

    struct RR95Cans *view = malloc(sizeof(*view) + (size_t)count * sizeof(*view->groups));
    if (!view) return NULL;
    view->tag = CANS_VIEW;
    view->count = (int)count;
    view->entries = (struct AnimEntry *)entries;
    for (unsigned i = 0; i < count; ++i) {
        size_t head = offsetof(struct AnimGroup, aCels);
        const BYTE *group = rr95_sprite_span(wire, primary, group_offset, head);
        if (!group || rr95_sprite_u32(group) != i + 1 || flag_bytes < sizeof(DWORD)) goto failed;
        unsigned cels = rr95_sprite_u32(group + 4), nflags = rr95_sprite_u32(flags);
        if (!cels || cels > (primary - group_offset - head) / sizeof(struct AnimCel) ||
            nflags < cels || nflags > (flag_bytes - sizeof(DWORD)) / sizeof(DWORD)) goto failed;
        view->groups[i] = (struct RR95CansGroup){(struct AnimGroup *)group, (DWORD *)flags};
        group_offset += head + (size_t)cels * sizeof(struct AnimCel);
        size_t flag_size = (nflags + 1u) * sizeof(DWORD);
        flags += flag_size;
        flag_bytes -= flag_size;
    }
    return view;
 failed:
    free(view);
    return NULL;
}

static struct RR95Cans *cans_view(const void *value)
{
    const struct RR95Cans *view = value;
    return view && view->tag == CANS_VIEW ? (struct RR95Cans *)value : NULL;
}

int rr95_cans_group_count(const void *value)
{
    struct RR95Cans *view = cans_view(value);
    return view ? view->count : 0;
}

static struct RR95CansGroup *group_entry(const AnimChunkPair *chunks, int index)
{
    struct RR95Cans *view = chunks ? cans_view(chunks->pCans) : NULL;
    return view && (unsigned)index < (unsigned)view->count ? &view->groups[index] : NULL;
}

struct AnimGroup *__fastcall FindAnimGroupByIndex(AnimChunkPair *chunks, int index)
{
    struct RR95CansGroup *entry = group_entry(chunks, index);
    return entry ? entry->group : NULL;
}

DWORD *__fastcall FindAnimFlagListByIndex(AnimChunkPair *chunks, int index)
{
    struct RR95CansGroup *entry = group_entry(chunks, index);
    return entry ? entry->flags : NULL;
}

DWORD __fastcall GetAnimFrameFlags(AnimChunkPair *chunks, int index, int frame)
{
    const DWORD *flags = FindAnimFlagListByIndex(chunks, index);
    return flags && (unsigned)frame < flags[0] ? flags[1 + frame] : 0;
}

struct AnimEntry *__fastcall GetAnimEntryTableBase(AnimChunkPair *chunks, int index)
{
    struct RR95Cans *view = chunks ? cans_view(chunks->pCans) : NULL;
    return view && (unsigned)index < (unsigned)view->count ? view->entries + index : NULL;
}

int __fastcall FindAnimEntryById(AnimChunkPair *chunks, int id, int start)
{
    struct RR95Cans *view = chunks ? cans_view(chunks->pCans) : NULL;
    if (!view || start < 0) return -1;
    for (int i = start; i < view->count; ++i)
        if (view->entries[i].nId == id) return i;
    return -1;
}

struct AnimCel *__fastcall GetAnimFrameRecord(AnimChunkPair *chunks, int index, int frame)
{
    struct AnimGroup *group = FindAnimGroupByIndex(chunks, index);
    if (!group || (unsigned)frame >= (unsigned)group->nCelCount) return NULL;
    return (struct AnimCel *)((BYTE *)group + offsetof(struct AnimGroup, aCels) + (size_t)frame * sizeof(struct AnimCel));
}
