#include "course_assets_native.h"
#include "archive_native.h"
#include "animation_archive_native.h"
#include "cel_native.h"

extern struct RenderNode *g_pDefaultRenderTemplate;
extern DWORD g_nResourceOpenError;

static struct RenderNode *bind_cel(struct ResourceEntry *entry, DWORD flags)
{
    struct RR95Cel *cel = entry->pDerived;
    struct RenderNode *node;
    if (!cel) {
        cel = rr95_cel_decode(entry->pPayload, (size_t)entry->nSize);
        if (!cel) return NULL;
        entry->pDerived = cel;
        entry->pReleaseDerived = rr95_cel_destroy;
    }
    rr95_cel_set_frame_flags(cel, flags);
    node = rr95_cel_node(cel);
    return node ? node : g_pDefaultRenderTemplate;
}

struct RenderNode *rr95_load_roadside_cel(struct IndexedArchive *archive, int id, DWORD flags)
{
    struct ResourceEntry *entry = rr95_archive_prepared_entry(archive, ASSET_TAG_CEL, id);
    return entry ? bind_cel(entry, flags) : NULL;
}

int rr95_load_asset_table(struct IndexedArchive *archive, AssetTableEntry *table, int required)
{
    AssetTableEntry *asset;
    /* Stage every entry before publishing. The caller closes the archive and
     * clears the table on failure, dropping any completed sidecars. */
    for (asset = table; asset->ppDest; ++asset) {
        struct ResourceEntry *entry = rr95_archive_prepared_entry(archive, asset->dwTag, asset->nIndex + 1);
        void *parsed;
        if (!entry) {
            if (!required && g_nResourceOpenError == RR95_ARCHIVE_ENTRY_MISSING) continue;
            return (int)g_nResourceOpenError;
        }
        parsed = entry->pPayload;
        switch (asset->dwTag) {
        case ASSET_TAG_CEL:
            parsed = bind_cel(entry, 0);
            if (!parsed) return (int)(asset - table) + 1;
            break;
        case ASSET_TAG_ANIM:
            parsed = rr95_animation_entry(entry);
            if (!parsed) return ERROR_INVALID_DATA;
            break;
        case ASSET_TAG_PAL:
            if (entry->nSize < 12 + (int)sizeof(WORD)) return ERROR_INVALID_DATA;
            parsed = (BYTE *)parsed + 12;
            break;
        }
        asset->pResource = entry->pPayload;
        asset->pParsed = parsed;
    }
    for (asset = table; asset->ppDest; ++asset) *asset->ppDest = asset->pParsed;
    g_nResourceOpenError = 0;
    return 0;
}

void rr95_clear_asset_table(AssetTableEntry *table)
{
    for (; table->ppDest; ++table) {
        *table->ppDest = NULL;
        table->pParsed = table->pResource = NULL;
    }
}
