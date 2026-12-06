#ifndef RR95_COMPAT_ARCHIVE_NATIVE_H
#define RR95_COMPAT_ARCHIVE_NATIVE_H

#include <stddef.h>
#include "../game/ARCHIVE.H"

/* RSC files always store a 16-byte directory header and 32-byte entries.
 * Runtime ResourceDirectory/ResourceEntry objects contain native pointers. */
enum { RR95_ARCHIVE_HEADER_BYTES = 48, RR95_DIRECTORY_HEADER_BYTES = 16,
       RR95_DIRECTORY_ENTRY_BYTES = 32 };

struct ResourceDirectory *rr95_decode_archive_directory(const void *data, size_t size, size_t archive_size);
void *__fastcall LoadIndexedArchive(const char *path, int mode, char prefer_vxd, DWORD *count);
void *__fastcall OpenIndexedArchive(const char *path, int mode, char prefer_vxd);
struct IndexedArchive *__fastcall OpenAndLinkArchive(const char *path, int mode, char prefer_vxd);
int __fastcall CloseAndUnlinkArchive(struct IndexedArchive *archive);
struct IndexedArchive *__fastcall LoadPreparedArchive(const char *path, BYTE prefer_vxd);
void __fastcall SortEntriesByOffset(struct ResourceEntry **entries, int count);
DWORD __fastcall FreeAssetCache(void *archive);
DWORD __fastcall ReleaseIndexedArchive(struct IndexedArchive *archive);
void __fastcall PreloadRequestTableChunks(struct ResourceDirectory *directory);
DWORD *__fastcall LoadTaggedChunk(DWORD tag, int id, DWORD flags);
DWORD *__fastcall GetChunkCachedPayload(struct ResourceEntry *entry);
struct ResourceEntry *__fastcall FindResourceEntry(DWORD tag, int id, struct IndexedArchive **archive,
                                                   struct ResourceDirectory **directory);
struct ResourceEntry *__fastcall FindEntryInDirectory(struct ResourceDirectory *directory, int tag, int id);
/* Borrow a validated resident entry from this prepared archive only. */
enum { RR95_ARCHIVE_ENTRY_MISSING = 3 };
struct ResourceEntry *rr95_archive_prepared_entry(struct IndexedArchive *archive, DWORD tag, int id);
DWORD *__fastcall LoadTaggedChunkIntoBuffer(DWORD tag, int id, DWORD **buffer);
int __fastcall ReadChunkPayloadBytes(struct IndexedArchive *archive, struct ResourceEntry *entry,
                                     DWORD **buffer, char new_buffer);
struct ArchiveSlot *__fastcall AcquireArchiveIoSlot(struct IndexedArchive *archive, struct ArchiveSlot **slot);
int __fastcall GrowArchiveSlotArray(struct IndexedArchive *archive);
int __fastcall ExplodeAssetBlockIntoBuffer(struct IndexedArchive *archive, struct ResourceEntry *entry,
                                           DWORD **buffer, char new_buffer);
int __fastcall SeekResource(DWORD tag, int id);
void *__fastcall OpenMappedFile(const char *path, HANDLE *file, HANDLE *mapping);
void __fastcall CloseMappedFile(const void *view, HANDLE file, HANDLE mapping);
DWORD *__fastcall ReadArchiveFile(const char *path, struct ArchiveImage *image, char prefer_vxd);
void __fastcall ReleaseArchiveFile(struct ArchiveImage *image);
DWORD *__fastcall GetFamilyChunkHeader(int family);

/* FAM reads are scoped to the supplied archive. The caller serializes its I/O.
 * Return zero on success; a failed read never publishes a decoded extent. */
int rr95_archive_family_sizes(struct IndexedArchive *archive, int family, DWORD *decoded, DWORD *packed);
int rr95_archive_read_family(struct IndexedArchive *archive, int family,
                             void *buffer, size_t capacity, size_t *written);

#endif
