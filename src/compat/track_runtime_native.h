#ifndef RR95_COMPAT_TRACK_RUNTIME_NATIVE_H
#define RR95_COMPAT_TRACK_RUNTIME_NATIVE_H

#include <stddef.h>
#include <windows.h>

struct TileNode;
struct PathChunk;
struct TileTypeState;

enum { RR95_FORK_SPAN_TILES = 81 };
#define RR95_NONEMPTY_TRACK_CHUNK(chunk) ((chunk) && (chunk)->nCount > 0 ? (chunk) : NULL)

const signed char *rr95_track_path_pair(const struct PathChunk *path, int position);
const BYTE *rr95_track_sprite_pair(const struct TileTypeState *state);
int rr95_track_validate_forks(const struct TileNode *root);
DWORD rr95_track_setup_walks(struct TileNode *root);
struct TileNode *__fastcall SearchTrackSegmentTree(struct TileNode *start, int id);
void rr95_track_release_nodes(const struct TileNode *root);
void rr95_track_reset_traversal(void);
void rr95_track_setup_failed(DWORD status);

int __fastcall ReleaseGameResources(int status);
void __fastcall ReleaseForkSnapshot(struct TileNode *node);

#endif
