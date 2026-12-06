#ifndef RR95_ANIMATION_ARCHIVE_NATIVE_H
#define RR95_ANIMATION_ARCHIVE_NATIVE_H

#include "ANIMCHAN.H"

struct IndexedArchive;
struct ResourceEntry;

/* Returned views are owned by a prepared archive entry. */
void *rr95_animation_entry(struct ResourceEntry *entry);
void *rr95_archive_animation(struct IndexedArchive *archive, DWORD tag, int id);
int rr95_bind_racer_animation_pairs(struct IndexedArchive *archive,
                                    AnimChunkPair bodies[2], AnimChunkPair shadows[2]);

#endif
