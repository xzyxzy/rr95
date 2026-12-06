#ifndef RR95_COMPAT_SPRITE_ASSETS_NATIVE_H
#define RR95_COMPAT_SPRITE_ASSETS_NATIVE_H

#include <stddef.h>

struct RR95SpriteAssets;
enum RR95SpriteAssetKind {
    RR95_SPRITE_PGLC, RR95_SPRITE_FRAME, RR95_SPRITE_CEL, RR95_SPRITE_RRAN, RR95_SPRITE_CANS,
    RR95_SPRITE_KIND_COUNT
};

/* One store per family image. Objects stay at a stable address when it grows.
 * On successful insertion the store owns the object; NULL release means free. */
void *rr95_sprite_asset_find(const struct RR95SpriteAssets *assets, size_t offset,
                             enum RR95SpriteAssetKind kind);
int rr95_sprite_asset_add(struct RR95SpriteAssets **assets, size_t offset,
                          enum RR95SpriteAssetKind kind, void *object, void (*release)(void *));
void rr95_sprite_assets_destroy(struct RR95SpriteAssets *assets);
void rr95_sprite_assets_visit(const struct RR95SpriteAssets *assets, enum RR95SpriteAssetKind kind,
                              void (*visit)(void *object, void *context), void *context);

#endif
