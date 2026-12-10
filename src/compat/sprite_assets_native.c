#include "sprite_assets_native.h"
#include <stdint.h>
#include <stdlib.h>

struct SpriteAssetSlot {
    size_t key;
    void *object;
    void (*release)(void *);
};

struct RR95SpriteAssets {
    struct SpriteAssetSlot *slots;
    size_t capacity, count;
};

static struct SpriteAssetSlot *slot_for(struct SpriteAssetSlot *slots, size_t capacity, size_t key)
{
    size_t index = (key * UINT64_C(0x9e3779b97f4a7c15) >> 32) & (capacity - 1);
    while (slots[index].object && slots[index].key != key) index = (index + 1) & (capacity - 1);
    return &slots[index];
}

static int valid_key(size_t offset, enum RR95SpriteAssetKind kind)
{
    return (unsigned)kind < RR95_SPRITE_KIND_COUNT &&
           offset <= (SIZE_MAX - (unsigned)kind) / RR95_SPRITE_KIND_COUNT;
}

void *rr95_sprite_asset_find(const struct RR95SpriteAssets *assets, size_t offset,
                             enum RR95SpriteAssetKind kind)
{
    if (!assets || !assets->capacity || !valid_key(offset, kind)) return NULL;
    return slot_for(assets->slots, assets->capacity, offset * RR95_SPRITE_KIND_COUNT + kind)->object;
}

int rr95_sprite_asset_add(struct RR95SpriteAssets **owner, size_t offset,
                          enum RR95SpriteAssetKind kind, void *object, void (*release)(void *))
{
    struct RR95SpriteAssets *assets = *owner;
    if (!object || !valid_key(offset, kind) || rr95_sprite_asset_find(assets, offset, kind)) return 0;
    if (!assets) {
        *owner = assets = calloc(1, sizeof(*assets));
        if (!assets) return 0;
    }
    if (assets->count >= assets->capacity / 2) {
        size_t capacity = assets->capacity ? assets->capacity * 2 : 16, i;
        struct SpriteAssetSlot *slots;
        if (capacity < assets->capacity || capacity > SIZE_MAX / sizeof(*slots)) return 0;
        slots = calloc(capacity, sizeof(*slots));
        if (!slots) return 0;
        for (i = 0; i < assets->capacity; ++i) {
            struct SpriteAssetSlot *old = &assets->slots[i];
            if (old->object) *slot_for(slots, capacity, old->key) = *old;
        }
        free(assets->slots);
        assets->slots = slots;
        assets->capacity = capacity;
    }
    size_t key = offset * RR95_SPRITE_KIND_COUNT + kind;
    *slot_for(assets->slots, assets->capacity, key) = (struct SpriteAssetSlot){key, object, release};
    ++assets->count;
    return 1;
}

void rr95_sprite_assets_visit(const struct RR95SpriteAssets *assets, enum RR95SpriteAssetKind kind,
                              void (*visit)(void *object, void *context), void *context)
{
    if (!assets || (unsigned)kind >= RR95_SPRITE_KIND_COUNT) return;
    for (size_t i = 0; i < assets->capacity; ++i) {
        const struct SpriteAssetSlot *slot = &assets->slots[i];
        if (slot->object && slot->key % RR95_SPRITE_KIND_COUNT == (size_t)kind) visit(slot->object, context);
    }
}

void rr95_sprite_assets_destroy(struct RR95SpriteAssets *assets)
{
    if (!assets) return;
    for (size_t i = 0; i < assets->capacity; ++i) {
        struct SpriteAssetSlot *slot = &assets->slots[i];
        if (slot->release) slot->release(slot->object);
        else free(slot->object);
    }
    free(assets->slots);
    free(assets);
}
