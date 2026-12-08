/* Native RSC archive runtime. Disk offsets and directory bytes stay 32-bit;
 * cache pointers and list links live only in separately allocated objects. */
#include "archive_native.h"
#include "codec_workspace.h"
#include <fcntl.h>
#include <io.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct IndexedArchive *g_pIndexedArchiveList;
extern DWORD g_nResourceOpenError;
extern int g_nArchivePageTouch;
extern DWORD g_aFamilyHeaderScratch[4];
DWORD *__fastcall PoolAlloc(unsigned int size);
void __fastcall PoolFree(void *allocation);
DWORD __fastcall AllocPooledBuffer(DWORD size, BYTE flags, DWORD **buffer, struct PooledAlloc *record);
void __fastcall FreePooledBuffer(struct PooledAlloc *record);
DWORD GetArchiveBlockPrefixSize(void);
int __fastcall explode(DWORD (__fastcall *read)(void *, DWORD *, DWORD *),
                       void (__fastcall *write)(void *, DWORD *, DWORD *), void *workspace, DWORD *context);
DWORD __fastcall crc32(BYTE *data, DWORD *size, DWORD *crc);

struct ArchiveDecode {
    const BYTE *input;
    BYTE *output;
    DWORD remaining, capacity, written, crc;
    int overflow;
};

static DWORD __fastcall decode_read(void *buffer, DWORD *size, DWORD *opaque)
{
    struct ArchiveDecode *context = (struct ArchiveDecode *)opaque;
    if (*size > context->remaining) *size = context->remaining;
    if (*size) memcpy(buffer, context->input, *size);
    context->input += *size; context->remaining -= *size;
    return *size;
}

static void __fastcall decode_write(void *buffer, DWORD *size, DWORD *opaque)
{
    struct ArchiveDecode *context = (struct ArchiveDecode *)opaque;
    if (context->overflow || *size > context->capacity - context->written) {
        context->overflow = 1; return;
    }
    if (*size) memcpy(context->output + context->written, buffer, *size);
    context->crc = crc32(buffer, size, &context->crc);
    context->written += *size;
}

static int decode_block(BYTE *input, DWORD size, DWORD crc, void *output, DWORD capacity)
{
    struct ArchiveDecode context = {input, output, size, capacity, 0, 0xffffffffu, 0};
    /* PoolFree deliberately does nothing in arena mode; scratch must be reclaimable. */
    void *workspace = calloc(1, RR95_HUFFMAN_WORKSPACE_SIZE);
    int result;
    if (!workspace) return 1;
    result = explode(decode_read, decode_write, workspace, (DWORD *)&context);
    free(workspace);
    if (!result && (context.overflow || context.written != capacity)) result = 4;
    if (!result && ~context.crc != crc) result = 3;
    return result;
}

enum { ALLOCATION_FAILED = 1, INVALID_ARCHIVE = 2, ENTRY_MISSING = RR95_ARCHIVE_ENTRY_MISSING,
       READ_FAILED = 4, CACHE_MISS = 5, NO_SLOT = 6,
       PAYLOAD_OWNED = 1, PAYLOAD_RESIDENT = 2, PAYLOAD_PRELOAD = 0x100 };

static DWORD read_u32(const BYTE *data)
{
    return (DWORD)data[0] | (DWORD)data[1] << 8 | (DWORD)data[2] << 16 | (DWORD)data[3] << 24;
}

static int in_range(size_t offset, size_t size, size_t total)
{
    return offset <= total && size <= total - offset;
}

static int file_read(int handle, DWORD offset, void *buffer, DWORD size)
{
    return _lseeki64(handle, offset, SEEK_SET) == offset &&
           _read(handle, buffer, size) == (int)size;
}

struct ResourceDirectory *rr95_decode_archive_directory(const void *data, size_t size, size_t archive_size)
{
    const BYTE *disk = data;
    struct ResourceDirectory *directory;
    size_t count, bytes, i;
    g_nResourceOpenError = INVALID_ARCHIVE;
    if (!disk || size < RR95_DIRECTORY_HEADER_BYTES) return NULL;
    count = read_u32(disk + 8);
    if (count > INT_MAX || count > (size - RR95_DIRECTORY_HEADER_BYTES) / RR95_DIRECTORY_ENTRY_BYTES)
        return NULL;
    if (count > (UINT_MAX - sizeof(*directory)) / sizeof(struct ResourceEntry)) return NULL;
    /* Validate every fixed-width entry before allocating or publishing anything. */
    for (i = 0; i < count; ++i) {
        const BYTE *entry = disk + RR95_DIRECTORY_HEADER_BYTES + i * RR95_DIRECTORY_ENTRY_BYTES;
        DWORD offset = read_u32(entry + 8), length = read_u32(entry + 12);
        if (offset > INT_MAX || length > INT_MAX || !in_range(offset, length, archive_size)) return NULL;
        if (i) {
            int32_t tag = (int32_t)read_u32(entry), previous_tag = (int32_t)read_u32(entry - 32);
            int32_t id = (int32_t)read_u32(entry + 4), previous_id = (int32_t)read_u32(entry - 28);
            if (tag < previous_tag || (tag == previous_tag && id <= previous_id)) return NULL;
        }
    }
    bytes = offsetof(struct ResourceDirectory, aEntries) + (count ? count : 1) * sizeof(struct ResourceEntry);
    directory = (struct ResourceDirectory *)PoolAlloc((unsigned)bytes);
    if (!directory) { g_nResourceOpenError = ALLOCATION_FAILED; return NULL; }
    memset(directory, 0, bytes);
    directory->adwHead[0] = read_u32(disk);
    directory->adwHead[1] = read_u32(disk + 4);
    directory->nCount = (int)count;
    for (i = 0; i < count; ++i) {
        const BYTE *entry = disk + RR95_DIRECTORY_HEADER_BYTES + i * RR95_DIRECTORY_ENTRY_BYTES;
        struct ResourceEntry *native = &directory->aEntries[i];
        native->nTag = (int32_t)read_u32(entry);
        native->nId = (int32_t)read_u32(entry + 4);
        native->nOffset = (int)read_u32(entry + 8);
        native->nSize = (int)read_u32(entry + 12);
        native->dwFlags = read_u32(entry + 16) & ~(PAYLOAD_OWNED | PAYLOAD_RESIDENT);
        native->adwTail[0] = read_u32(entry + 24);
        native->adwTail[1] = read_u32(entry + 28);
    }
    g_nResourceOpenError = 0;
    return directory;
}

static DWORD *read_whole_file(const char *path, struct ArchiveImage *image, BYTE prefer_vxd, DWORD *size)
{
    int handle = _open(path, _O_RDONLY | _O_BINARY);
    __int64 length;
    memset(image, 0, sizeof(*image));
    if (handle < 0) { g_nResourceOpenError = READ_FAILED; return NULL; }
    length = _filelengthi64(handle);
    if (length < RR95_ARCHIVE_HEADER_BYTES || length > INT_MAX) {
        _close(handle); g_nResourceOpenError = INVALID_ARCHIVE; return NULL;
    }
    AllocPooledBuffer((DWORD)length, prefer_vxd, (DWORD **)&image->pImage, &image->pool);
    if (!image->pImage) {
        _close(handle); g_nResourceOpenError = ALLOCATION_FAILED; return NULL;
    }
    if (!file_read(handle, 0, image->pImage, (DWORD)length)) {
        _close(handle); FreePooledBuffer(&image->pool); image->pImage = NULL;
        g_nResourceOpenError = READ_FAILED; return NULL;
    }
    _close(handle);
    image->pCursor = image->pImage;
    if (size) *size = (DWORD)length;
    return (DWORD *)image->pImage;
}

static void *open_mapped_file(const char *path, HANDLE *file, HANDLE *mapping,
                              LONGLONG minimum, DWORD *length)
{
    LARGE_INTEGER size;
    void *view;
    *file = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_FLAG_RANDOM_ACCESS, NULL);
    *mapping = NULL;
    if (*file == INVALID_HANDLE_VALUE) return NULL;
    if (!GetFileSizeEx(*file, &size) || size.QuadPart < minimum || size.QuadPart > INT_MAX) {
        CloseHandle(*file); *file = INVALID_HANDLE_VALUE; return NULL;
    }
    *mapping = CreateFileMappingA(*file, NULL, PAGE_READONLY, 0, 0, NULL);
    view = *mapping ? MapViewOfFile(*mapping, FILE_MAP_READ, 0, 0, 0) : NULL;
    if (!view) {
        if (*mapping) CloseHandle(*mapping);
        CloseHandle(*file); *mapping = NULL; *file = INVALID_HANDLE_VALUE;
    } else if (length) {
        *length = (DWORD)size.QuadPart;
    }
    return view;
}

void *__fastcall OpenMappedFile(const char *path, HANDLE *file, HANDLE *mapping)
{
    return open_mapped_file(path, file, mapping, 1, NULL);
}

void __fastcall CloseMappedFile(const void *view, HANDLE file, HANDLE mapping)
{
    if (!view) return;
    UnmapViewOfFile(view);
    CloseHandle(mapping);
    CloseHandle(file);
}

DWORD *__fastcall ReadArchiveFile(const char *path, struct ArchiveImage *image, char prefer_vxd)
{
    return read_whole_file(path, image, (BYTE)prefer_vxd, NULL);
}

void __fastcall ReleaseArchiveFile(struct ArchiveImage *image)
{
    FreePooledBuffer(&image->pool);
    image->pImage = image->pCursor = NULL;
}

struct IndexedArchive *__fastcall OpenAndLinkArchive(const char *path, int mode, char prefer_vxd)
{
    struct IndexedArchive *archive;
    struct ArchiveSlot *slot;
    g_nResourceOpenError = INVALID_ARCHIVE;
    if (!path || mode < 0 || mode > ARCHIVE_BACKING_MEMORY) return NULL;
    archive = (struct IndexedArchive *)PoolAlloc(sizeof(*archive));
    if (!archive) { g_nResourceOpenError = ALLOCATION_FAILED; return NULL; }
    memset(archive, 0, sizeof(*archive));
    slot = (struct ArchiveSlot *)PoolAlloc(sizeof(*slot));
    if (!slot) { PoolFree(archive); g_nResourceOpenError = ALLOCATION_FAILED; return NULL; }
    memset(slot, 0, sizeof(*slot));
    slot->nHandle = -1;
    archive->pSlots = slot;
    archive->nSlots = 1;
    slot->dwBacking = (DWORD)mode;
    if (mode == ARCHIVE_BACKING_MAPPED) {
        slot->image.pImage = open_mapped_file(path, &slot->image.hFile, &slot->image.hMapping,
                                             RR95_ARCHIVE_HEADER_BYTES, &slot->dwFileSize);
        slot->image.pCursor = slot->image.pImage;
    } else if (mode == ARCHIVE_BACKING_MEMORY) {
        read_whole_file(path, &slot->image, (BYTE)prefer_vxd, &slot->dwFileSize);
    } else {
        __int64 length;
        slot->nHandle = _open(path, _O_RDONLY | _O_BINARY);
        length = slot->nHandle < 0 ? -1 : _filelengthi64(slot->nHandle);
        if (length >= RR95_ARCHIVE_HEADER_BYTES && length <= INT_MAX) {
            slot->dwFileSize = (DWORD)length;
            slot->dw28 = 0x800;
        } else if (slot->nHandle >= 0) { _close(slot->nHandle); slot->nHandle = -1; }
    }
    if (!slot->dwFileSize) {
        PoolFree(slot); PoolFree(archive);
        if (!g_nResourceOpenError) g_nResourceOpenError = READ_FAILED;
        return NULL;
    }
    slot->dwState = ARCHIVE_SLOT_READY;
    archive->pNext = g_pIndexedArchiveList;
    if (archive->pNext) archive->pNext->pPrev = archive;
    g_pIndexedArchiveList = archive;
    g_nResourceOpenError = 0;
    return archive;
}

int __fastcall CloseAndUnlinkArchive(struct IndexedArchive *archive)
{
    int i;
    struct ArchiveSlot *slot = archive->pSlots;
    if (!slot) return 0;
    if (slot) {
        if (slot->dwBacking == ARCHIVE_BACKING_FILE) {
            for (i = 0; i < archive->nSlots; ++i)
                if (slot[i].nHandle >= 0) _close(slot[i].nHandle);
        } else if (slot->dwBacking == ARCHIVE_BACKING_MAPPED) {
            CloseMappedFile(slot->image.pImage, slot->image.hFile, slot->image.hMapping);
        } else ReleaseArchiveFile(&slot->image);
        PoolFree(slot);
        archive->pSlots = NULL;
    }
    if (archive->pPrev) archive->pPrev->pNext = archive->pNext;
    else g_pIndexedArchiveList = archive->pNext;
    if (archive->pNext) archive->pNext->pPrev = archive->pPrev;
    archive->pPrev = archive->pNext = NULL;
    return 0;
}

DWORD __fastcall ReleaseIndexedArchive(struct IndexedArchive *archive)
{
    struct ResourceDirectory *directory;
    int i;
    if (!archive) return g_nResourceOpenError = INVALID_ARCHIVE;
#if defined(_WIN64)
    /* Derived records may borrow bytes from any entry in this archive. */
    for (directory = archive->pDirectory; directory; directory = directory->pNext) {
        for (i = 0; i < directory->nCount; ++i) {
            struct ResourceEntry *entry = &directory->aEntries[i];
            if (entry->pReleaseDerived) entry->pReleaseDerived(entry->pDerived);
        }
    }
#endif
    CloseAndUnlinkArchive(archive);
    directory = archive->pDirectory;
    while (directory) {
        struct ResourceDirectory *next = directory->pNext;
        for (i = 0; i < directory->nCount; ++i)
            if (directory->aEntries[i].dwFlags & PAYLOAD_OWNED) PoolFree(directory->aEntries[i].pPayload);
        PoolFree(directory);
        directory = next;
    }
    FreePooledBuffer(&archive->pool);
    PoolFree(archive);
    return g_nResourceOpenError = 0;
}

DWORD __fastcall FreeAssetCache(void *archive) { return ReleaseIndexedArchive(archive); }

static void abandon_archive(struct IndexedArchive *archive, DWORD error)
{
    ReleaseIndexedArchive(archive);
    g_nResourceOpenError = error;
}

static struct ResourceDirectory *load_directory(struct ArchiveSlot *slot)
{
    BYTE header[RR95_ARCHIVE_HEADER_BYTES];
    const BYTE *data;
    BYTE *temporary = NULL;
    DWORD offset, size;
    struct ResourceDirectory *directory;
    if (slot->dwBacking == ARCHIVE_BACKING_FILE) {
        if (!file_read(slot->nHandle, 0, header, sizeof(header))) {
            g_nResourceOpenError = READ_FAILED; return NULL;
        }
        data = header;
    } else data = slot->image.pImage;
    if (read_u32(data + 8) != 1 && read_u32(data + 8) != 2) {
        g_nResourceOpenError = INVALID_ARCHIVE; return NULL;
    }
    offset = read_u32(data + 16); size = read_u32(data + 20);
    if (offset < RR95_ARCHIVE_HEADER_BYTES || !in_range(offset, size, slot->dwFileSize)) {
        g_nResourceOpenError = INVALID_ARCHIVE; return NULL;
    }
    if (slot->dwBacking == ARCHIVE_BACKING_FILE) {
        if (size < RR95_DIRECTORY_HEADER_BYTES) { g_nResourceOpenError = INVALID_ARCHIVE; return NULL; }
        temporary = (BYTE *)malloc(size);
        if (!temporary) { g_nResourceOpenError = ALLOCATION_FAILED; return NULL; }
        if (!file_read(slot->nHandle, offset, temporary, size)) {
            free(temporary); g_nResourceOpenError = READ_FAILED; return NULL;
        }
        slot->nFileOffset = (int)(offset + size);
        data = temporary;
    } else data = slot->image.pImage + offset;
    directory = rr95_decode_archive_directory(data, size, slot->dwFileSize);
    free(temporary);
    return directory;
}

void *__fastcall LoadIndexedArchive(const char *path, int mode, char prefer_vxd, DWORD *count)
{
    struct IndexedArchive *archive;
    int i;
    if (!count) { g_nResourceOpenError = INVALID_ARCHIVE; return NULL; }
    *count = 0;
    archive = OpenAndLinkArchive(path, mode, prefer_vxd);
    if (!archive) return NULL;
    archive->pDirectory = load_directory(archive->pSlots);
    if (!archive->pDirectory) { abandon_archive(archive, g_nResourceOpenError); return NULL; }
    archive->dwFlags = 1;
    PreloadRequestTableChunks(archive->pDirectory);
    for (i = 0; i < archive->pDirectory->nCount; ++i) {
        struct ResourceEntry *entry = &archive->pDirectory->aEntries[i];
        if ((entry->dwFlags & PAYLOAD_PRELOAD) && !entry->pPayload) {
            abandon_archive(archive, g_nResourceOpenError); return NULL;
        }
    }
    *count = (DWORD)archive->pDirectory->nCount;
    return archive;
}

void *__fastcall OpenIndexedArchive(const char *path, int mode, char prefer_vxd)
{
    DWORD count;
    return LoadIndexedArchive(path, mode, prefer_vxd, &count);
}

struct IndexedArchive *__fastcall LoadPreparedArchive(const char *path, BYTE prefer_vxd)
{
    struct IndexedArchive *archive = OpenAndLinkArchive(path, ARCHIVE_BACKING_FILE, (char)prefer_vxd);
    BYTE *image;
    DWORD prefix, version;
    struct ArchiveSlot snapshot = {0};
    int i;
    if (!archive) return NULL;
    AllocPooledBuffer(archive->pSlots->dwFileSize, prefer_vxd, &archive->pImage, &archive->pool);
    image = (BYTE *)archive->pImage;
    if (!image) { abandon_archive(archive, ALLOCATION_FAILED); return NULL; }
    if (!file_read(archive->pSlots->nHandle, 0, image, archive->pSlots->dwFileSize)) {
        abandon_archive(archive, READ_FAILED); return NULL;
    }
    prefix = GetArchiveBlockPrefixSize(); version = read_u32(image + 8);
    if (!((version == 1 && prefix == 16) || (version == 2 && prefix == 8))) {
        abandon_archive(archive, INVALID_ARCHIVE); return NULL;
    }
    /* The same bounds-checked decoder is used for prepared and streaming archives. */
    snapshot.dwBacking = ARCHIVE_BACKING_MEMORY;
    snapshot.dwFileSize = archive->pSlots->dwFileSize;
    snapshot.image.pImage = image;
    archive->pDirectory = load_directory(&snapshot);
    if (!archive->pDirectory) { abandon_archive(archive, g_nResourceOpenError); return NULL; }
    archive->dwFlags = 1;
    for (i = 0; i < archive->pDirectory->nCount; ++i) {
        struct ResourceEntry *entry = &archive->pDirectory->aEntries[i];
        entry->pPayload = image + entry->nOffset;
        entry->dwFlags = PAYLOAD_RESIDENT;
    }
    return archive;
}

void __fastcall SortEntriesByOffset(struct ResourceEntry **entries, int count)
{
    int gap, i;
    for (gap = count / 2; gap > 0; gap /= 2) {
        for (i = gap; i < count; ++i) {
            struct ResourceEntry *entry = entries[i];
            int j = i;
            while (j >= gap && entries[j - gap]->nOffset > entry->nOffset) {
                entries[j] = entries[j - gap]; j -= gap;
            }
            entries[j] = entry;
        }
    }
}

struct ResourceEntry *__fastcall FindEntryInDirectory(struct ResourceDirectory *directory, int tag, int id)
{
    int low = 0, high;
    if (!directory) return NULL;
    high = directory->nCount - 1;
    while (low <= high) {
        int middle = low + (high - low) / 2;
        struct ResourceEntry *entry = &directory->aEntries[middle];
        if (entry->nTag == tag && entry->nId == id) return entry;
        if (tag < entry->nTag || (tag == entry->nTag && id < entry->nId)) high = middle - 1;
        else low = middle + 1;
    }
    return NULL;
}

struct ResourceEntry *rr95_archive_prepared_entry(struct IndexedArchive *archive, DWORD tag, int id)
{
    struct ResourceDirectory *directory;
    size_t size;
    if (!archive || !archive->pImage || !archive->pSlots || archive->nSlots < 1) {
        g_nResourceOpenError = INVALID_ARCHIVE;
        return NULL;
    }
    size = archive->pSlots[0].dwFileSize;
    for (directory = archive->pDirectory; directory; directory = directory->pNext) {
        struct ResourceEntry *entry = FindEntryInDirectory(directory, (int)tag, id);
        if (!entry) continue;
        if (entry->nOffset < 0 || entry->nSize <= 0 ||
            !in_range((size_t)entry->nOffset, (size_t)entry->nSize, size) ||
            entry->pPayload != (BYTE *)archive->pImage + entry->nOffset) {
            g_nResourceOpenError = INVALID_ARCHIVE;
            return NULL;
        }
        g_nResourceOpenError = 0;
        return entry;
    }
    g_nResourceOpenError = ENTRY_MISSING;
    return NULL;
}

struct ResourceEntry *__fastcall FindResourceEntry(DWORD tag, int id, struct IndexedArchive **owner,
                                                   struct ResourceDirectory **owner_directory)
{
    struct IndexedArchive *archive;
    *owner = NULL; *owner_directory = NULL;
    for (archive = g_pIndexedArchiveList; archive; archive = archive->pNext) {
        struct ResourceDirectory *directory;
        for (directory = archive->pDirectory; directory; directory = directory->pNext) {
            struct ResourceEntry *entry = FindEntryInDirectory(directory, (int)tag, id);
            if (entry) { *owner = archive; *owner_directory = directory; return entry; }
        }
    }
    g_nResourceOpenError = ENTRY_MISSING;
    return NULL;
}

static struct ArchiveSlot *ready_archive_slot(struct IndexedArchive *archive)
{
    int i;
    for (i = 0; i < archive->nSlots; ++i)
        if (archive->pSlots[i].dwState == ARCHIVE_SLOT_READY) return &archive->pSlots[i];
    return NULL;
}

struct ArchiveSlot *__fastcall AcquireArchiveIoSlot(struct IndexedArchive *archive, struct ArchiveSlot **out)
{
    *out = ready_archive_slot(archive);
    if (*out || GrowArchiveSlotArray(archive)) return *out;
    return *out = &archive->pSlots[archive->nSlots - 1];
}

int __fastcall GrowArchiveSlotArray(struct IndexedArchive *archive)
{
    struct ArchiveSlot *slots, added;
    size_t bytes;
    if (archive->nSlots < 1 || (unsigned)archive->nSlots >= UINT_MAX / sizeof(*slots) - 1)
        return (int)(g_nResourceOpenError = NO_SLOT);
    added = archive->pSlots[0];
    if (added.dwBacking == ARCHIVE_BACKING_FILE) {
        added.nHandle = _dup(added.nHandle);
        if (added.nHandle < 0) return (int)(g_nResourceOpenError = READ_FAILED);
    }
    bytes = (size_t)(archive->nSlots + 1) * sizeof(*slots);
    slots = (struct ArchiveSlot *)PoolAlloc((unsigned)bytes);
    if (!slots) {
        if (added.dwBacking == ARCHIVE_BACKING_FILE) _close(added.nHandle);
        return (int)(g_nResourceOpenError = ALLOCATION_FAILED);
    }
    memcpy(slots, archive->pSlots, archive->nSlots * sizeof(*slots));
    added.dwState = ARCHIVE_SLOT_READY;
    slots[archive->nSlots] = added;
    PoolFree(archive->pSlots);
    archive->pSlots = slots;
    ++archive->nSlots;
    return (int)(g_nResourceOpenError = 0);
}

static int read_entry_slice(struct ArchiveSlot *slot, const struct ResourceEntry *entry,
                            DWORD offset, void *buffer, DWORD size)
{
    DWORD position;
    if (entry->nOffset < 0 || entry->nSize < 0 ||
        !in_range(offset, size, (size_t)entry->nSize) ||
        !in_range((size_t)entry->nOffset, (size_t)entry->nSize, slot->dwFileSize))
        return INVALID_ARCHIVE;
    position = (DWORD)entry->nOffset + offset;
    if (slot->dwBacking == ARCHIVE_BACKING_FILE) {
        if (!file_read(slot->nHandle, position, buffer, size)) return READ_FAILED;
        slot->nFileOffset = (int)(position + size);
    } else {
        slot->image.nViewOffset = (int)position;
        slot->image.pCursor = slot->image.pImage + position;
        if (size) memcpy(buffer, slot->image.pCursor, size);
    }
    return 0;
}

static int read_entry(struct IndexedArchive *archive, struct ResourceEntry *entry, void *buffer, DWORD size)
{
    struct ArchiveSlot *slot;
    if (!AcquireArchiveIoSlot(archive, &slot)) return (int)g_nResourceOpenError;
    return (int)(g_nResourceOpenError = (DWORD)read_entry_slice(slot, entry, 0, buffer, size));
}

struct FamilyBlock {
    struct ResourceEntry *entry;
    struct ArchiveSlot *slot;
    DWORD decoded, packed, crc, compressed;
};

static int family_block(struct IndexedArchive *archive, int family, struct FamilyBlock *block)
{
    struct ResourceDirectory *directory;
    BYTE header[16];
    int error;
    if (!archive || family < 0) return ENTRY_MISSING;
    for (directory = archive->pDirectory; directory; directory = directory->pNext) {
        block->entry = FindEntryInDirectory(directory, 0x46414d20, family);
        if (block->entry) break;
    }
    if (!directory) return ENTRY_MISSING;
    block->slot = ready_archive_slot(archive);
    if (!block->slot) return NO_SLOT;
    error = read_entry_slice(block->slot, block->entry, 0, header, sizeof(header));
    if (error) return error;
    block->decoded = read_u32(header);
    block->packed = read_u32(header + 4);
    block->crc = read_u32(header + 8);
    block->compressed = read_u32(header + 12);
    if (block->decoded < sizeof(DWORD) || block->decoded > INT_MAX || !block->packed ||
        block->packed > (DWORD)block->entry->nSize - sizeof(header) ||
        (!block->compressed && block->packed != block->decoded)) return INVALID_ARCHIVE;
    return 0;
}

int rr95_archive_family_sizes(struct IndexedArchive *archive, int family, DWORD *decoded, DWORD *packed)
{
    struct FamilyBlock block;
    int error;
    *decoded = *packed = 0;
    error = family_block(archive, family, &block);
    if (!error) { *decoded = block.decoded; *packed = block.packed; }
    return error;
}

int rr95_archive_read_family(struct IndexedArchive *archive, int family,
                             void *buffer, size_t capacity, size_t *written)
{
    struct FamilyBlock block;
    BYTE *packed;
    int error;
    *written = 0;
    error = family_block(archive, family, &block);
    if (error) return error;
    if (!buffer || block.decoded > capacity) return ERROR_INSUFFICIENT_BUFFER;
    if (block.compressed) {
        packed = malloc(block.packed);
        if (!packed) return ALLOCATION_FAILED;
        error = read_entry_slice(block.slot, block.entry, 16, packed, block.packed);
        if (!error) error = decode_block(packed, block.packed, block.crc, buffer, block.decoded);
        free(packed);
    } else {
        error = read_entry_slice(block.slot, block.entry, 16, buffer, block.packed);
    }
    if (!error) *written = block.decoded;
    return error;
}

int __fastcall ReadChunkPayloadBytes(struct IndexedArchive *archive, struct ResourceEntry *entry,
                                     DWORD **buffer, char new_buffer)
{
    (void)new_buffer;
    return read_entry(archive, entry, *buffer, (DWORD)entry->nSize);
}

DWORD *__fastcall GetChunkCachedPayload(struct ResourceEntry *entry) { return entry->pPayload; }

DWORD *__fastcall LoadTaggedChunk(DWORD tag, int id, DWORD flags)
{
    struct IndexedArchive *archive;
    struct ResourceDirectory *directory;
    struct ResourceEntry *entry = FindResourceEntry(tag, id, &archive, &directory);
    DWORD *buffer;
    if (!entry) return NULL;
    if (entry->pPayload) return entry->pPayload;
    if (flags & 0x10) { g_nResourceOpenError = CACHE_MISS; return NULL; }
    buffer = PoolAlloc(entry->nSize ? (unsigned)entry->nSize : 1);
    if (!buffer) { g_nResourceOpenError = ALLOCATION_FAILED; return NULL; }
    if (ReadChunkPayloadBytes(archive, entry, &buffer, 1)) { PoolFree(buffer); return NULL; }
    entry->pPayload = buffer; entry->dwFlags |= PAYLOAD_OWNED;
    return buffer;
}

void __fastcall PreloadRequestTableChunks(struct ResourceDirectory *directory)
{
    int i;
    for (i = 0; i < directory->nCount; ++i) {
        struct ResourceEntry *entry = &directory->aEntries[i];
        if (entry->dwFlags & PAYLOAD_PRELOAD) LoadTaggedChunk((DWORD)entry->nTag, entry->nId, 0);
    }
}

int __fastcall ExplodeAssetBlockIntoBuffer(struct IndexedArchive *archive, struct ResourceEntry *entry,
                                           DWORD **buffer, char new_buffer)
{
    BYTE *block;
    DWORD unpacked, packed, crc, compressed;
    int result;
    if (entry->nSize < 16) return (int)(g_nResourceOpenError = INVALID_ARCHIVE);
    block = (BYTE *)malloc((size_t)entry->nSize);
    if (!block) return (int)(g_nResourceOpenError = ALLOCATION_FAILED);
    result = read_entry(archive, entry, block, (DWORD)entry->nSize);
    if (result) { free(block); return result; }
    unpacked = read_u32(block); packed = read_u32(block + 4);
    crc = read_u32(block + 8); compressed = read_u32(block + 12);
    if (unpacked > INT_MAX || packed > (DWORD)entry->nSize - 16 || (!compressed && packed != unpacked)) {
        free(block); return (int)(g_nResourceOpenError = INVALID_ARCHIVE);
    }
    if (new_buffer && unpacked > (DWORD)entry->nSize) {
        DWORD *larger = PoolAlloc(unpacked);
        if (!larger) { free(block); return (int)(g_nResourceOpenError = ALLOCATION_FAILED); }
        PoolFree(*buffer); *buffer = larger;
    }
    if (compressed) result = decode_block(block + 16, packed, crc, *buffer, unpacked);
    else { if (packed) memcpy(*buffer, block + 16, packed); result = 0; }
    free(block);
    return (int)(g_nResourceOpenError = (DWORD)result);
}

DWORD *__fastcall LoadTaggedChunkIntoBuffer(DWORD tag, int id, DWORD **buffer)
{
    struct IndexedArchive *archive;
    struct ResourceDirectory *directory;
    struct ResourceEntry *entry = FindResourceEntry(tag, id, &archive, &directory);
    char allocated;
    if (!entry || !buffer) return NULL;
    allocated = *buffer == NULL;
    if (allocated) {
        *buffer = PoolAlloc(entry->nSize ? (unsigned)entry->nSize : 1);
        if (!*buffer) { g_nResourceOpenError = ALLOCATION_FAILED; return NULL; }
    }
    if (entry->pPayload) memcpy(*buffer, entry->pPayload, entry->nSize);
    else if (ExplodeAssetBlockIntoBuffer(archive, entry, buffer, allocated)) {
        if (allocated) { PoolFree(*buffer); *buffer = NULL; }
        return NULL;
    }
    return *buffer;
}

int __fastcall SeekResource(DWORD tag, int id)
{
    struct IndexedArchive *archive;
    struct ResourceDirectory *directory;
    struct ArchiveSlot *slot;
    struct ResourceEntry *entry = FindResourceEntry(tag, id, &archive, &directory);
    if (!entry) return (int)g_nResourceOpenError;
    if (!AcquireArchiveIoSlot(archive, &slot)) return (int)g_nResourceOpenError;
    if (!in_range((size_t)entry->nOffset, (size_t)entry->nSize, slot->dwFileSize))
        return (int)(g_nResourceOpenError = INVALID_ARCHIVE);
    if (slot->dwBacking == ARCHIVE_BACKING_FILE) {
        if (_lseeki64(slot->nHandle, entry->nOffset, SEEK_SET) != entry->nOffset)
            return (int)(g_nResourceOpenError = READ_FAILED);
        slot->nFileOffset = entry->nOffset;
    } else {
        slot->image.nViewOffset = entry->nOffset;
        slot->image.pCursor = slot->image.pImage + entry->nOffset;
        if (entry->nSize) g_nArchivePageTouch = *(char *)slot->image.pCursor;
    }
    return (int)(g_nResourceOpenError = 0);
}

DWORD *__fastcall GetFamilyChunkHeader(int family)
{
    struct IndexedArchive *archive;
    struct ResourceDirectory *directory;
    struct ResourceEntry *entry = FindResourceEntry(0x46414d20, family, &archive, &directory);
    struct ArchiveSlot *slot;
    if (!entry || entry->nSize < 16 || !AcquireArchiveIoSlot(archive, &slot)) return NULL;
    if (slot->dwBacking == ARCHIVE_BACKING_FILE)
        return read_entry(archive, entry, g_aFamilyHeaderScratch, 16) ? NULL : g_aFamilyHeaderScratch;
    if (!in_range((size_t)entry->nOffset, 16, slot->dwFileSize)) return NULL;
    slot->image.nViewOffset = entry->nOffset;
    slot->image.pCursor = slot->image.pImage + entry->nOffset;
    return (DWORD *)slot->image.pCursor;
}
