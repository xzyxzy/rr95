#ifndef RR95_COMPAT_TRACK_RUNTIME_NATIVE_H
#define RR95_COMPAT_TRACK_RUNTIME_NATIVE_H

#include <windows.h>

struct TileNode;
struct PathChunk;
struct TileTypeState;

enum { RR95_FORK_SPAN_TILES = 81 };
#define RR95_NONEMPTY_TRACK_CHUNK(chunk) ((chunk) && (chunk)->nCount > 0 ? (chunk) : NULL)

signed char *rr95_track_path_pair(struct PathChunk *path, int position);
BYTE *rr95_track_sprite_pair(const struct TileTypeState *state);
int rr95_track_validate_forks(const struct TileNode *root);
void rr95_track_release_nodes(const struct TileNode *root);
void rr95_track_reset_traversal(void);
void rr95_track_allocation_failed(void);

int __fastcall ReleaseGameResources(int status);
void __fastcall ReleaseForkSnapshot(struct TileNode *node);

#endif
