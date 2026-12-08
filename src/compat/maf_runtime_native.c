#include "maf_runtime_native.h"
#include "archive_native.h"
#include "far_texture_colors_bridge.h"
#include "maf_family_native.h"
#include "sprite_wire.h"
#include "MAFREQ.H"
#include "MAFSTREAM.H"
#define RR_RESIDENCY_RECORDS_ONLY
#include "TRACKREC.H"
struct HazardActor;
#include "HAZARDANIM.H"
#include <limits.h>
#include <process.h>
#include <stdlib.h>

_Static_assert(MAF_STREAM_BANKS == RR95_MAF_FAMILY_BANKS, "MAF bank count");

extern void *g_pFamiliesArchive;
extern DWORD g_dwMafFamilyChunkCount, g_dwMafArchiveMode;
extern DWORD g_adwMafBankSize[MAF_STREAM_BANKS];

enum { MAF_REQUEST_PREPARE = 1, LOAD_OK = 0, LOAD_BUSY = 1, LOAD_FAILED = 2 };

struct MafStreamBank {
    void *image;
    size_t capacity;
    volatile LONG busy;
    int family;
    uint64_t version;
};

/* The game thread owns lifecycle and the queue. Dispatch lends the I/O lock,
 * and for a load the bank lock, to the worker with one pending request per wake. */
static struct {
    void *root_image;
    uint64_t root_version;
    struct MafStreamBank banks[MAF_STREAM_BANKS];
    unsigned count;
    HANDLE wake, worker;
    volatile LONG running, io_busy;
    struct MafRequest pending, queue[MAF_REQUEST_COUNT];
    unsigned first, queued;
} stream;

static _Thread_local struct {
    unsigned depth, reserved;
    uint64_t epoch, root_version, versions[MAF_STREAM_BANKS];
} render;

static int take(volatile LONG *lock)
{
    return InterlockedCompareExchange(lock, 1, 0) == 0;
}

static void release(volatile LONG *lock)
{
    InterlockedExchange(lock, 0);
}

int rr95_maf_image_sizes(int family, DWORD *decoded, DWORD *packed)
{
    int result;
    *decoded = *packed = 0;
    if (!take(&stream.io_busy)) return ERROR_BUSY;
    result = rr95_archive_family_sizes(g_pFamiliesArchive, family, decoded, packed);
    release(&stream.io_busy);
    return result;
}

int rr95_maf_read_image(int family, void *buffer, size_t capacity, size_t *written)
{
    int result;
    *written = 0;
    if (!take(&stream.io_busy)) return ERROR_BUSY;
    result = rr95_archive_read_family(g_pFamiliesArchive, family, buffer, capacity, written);
    release(&stream.io_busy);
    return result;
}

void rr95_maf_release_root(void)
{
    rr95_maf_drop_root();
    if (stream.root_image) ++stream.root_version;
    free(stream.root_image);
    stream.root_image = NULL;
}

void rr95_maf_load_root(void)
{
    DWORD size, packed;
    size_t written;
    void *image;
    rr95_maf_release_root();
    if (g_dwMafFamilyChunkCount > INT_MAX ||
        rr95_maf_image_sizes((int)g_dwMafFamilyChunkCount, &size, &packed)) return;
    image = malloc(size);
    if (!image) return;
    if (rr95_maf_read_image((int)g_dwMafFamilyChunkCount, image, size, &written) ||
        !rr95_maf_bind_root(image, written)) {
        free(image);
        return;
    }
    rr95_far_texture_colors_maf_family((int)g_dwMafFamilyChunkCount, rr95_maf_root_family());
    stream.root_image = image;
    ++stream.root_version;
}

static struct MafStreamBank *find_bank(unsigned bank)
{
    return bank < stream.count && stream.banks[bank].image ? &stream.banks[bank] : NULL;
}

void rr95_maf_render_begin(void)
{
    unsigned bank;
    int changed = !render.epoch || render.root_version != stream.root_version;
    if (render.depth++) return;
    render.root_version = stream.root_version;
    for (bank = 0; bank < MAF_STREAM_BANKS; ++bank) {
        struct MafStreamBank *view = find_bank(bank);
        uint64_t version = 0;
        if (view && take(&view->busy)) {
            if (view->family < 0) release(&view->busy);
            else {
                render.reserved |= 1u << bank;
                version = view->version;
            }
        }
        /* Busy banks stay unresolvable throughout this frame. If one was
         * cached in a bucket, invalidate it before projecting that bucket. */
        if (render.versions[bank] != version) changed = 1;
        render.versions[bank] = version;
    }
    if (changed) ++render.epoch;
}

void rr95_maf_render_end(void)
{
    unsigned bank;
    if (!render.depth || --render.depth) return;
    for (bank = 0; bank < MAF_STREAM_BANKS; ++bank)
        if (render.reserved & (1u << bank)) release(&stream.banks[bank].busy);
    render.reserved = 0;
}

uint64_t rr95_maf_render_epoch(void)
{
    return render.epoch;
}

uint64_t rr95_maf_borrow_version(DWORD packed)
{
    unsigned bank = (packed & MAF_ENTRY_BANK_MASK) >> MAF_ENTRY_BANK_SHIFT;
    return bank < MAF_STREAM_BANKS && (render.reserved & (1u << bank)) ? render.versions[bank] : 0;
}

static int take_lookup(struct MafStreamBank *view, unsigned bank)
{
    if (!view) return 0;
    return render.depth ? (render.reserved & (1u << bank)) != 0 : take(&view->busy);
}

static void release_lookup(struct MafStreamBank *view)
{
    if (!render.depth) release(&view->busy);
}

/* Both locks are held. Keep the bank's image address stable, but do not let
 * its old sidecar point into bytes being overwritten by a new family. */
static int load_locked(unsigned bank, int family)
{
    struct MafStreamBank *target = &stream.banks[bank];
    size_t written;
    if (target->family == family) return LOAD_OK;
    ++target->version;
    target->family = -1;
    rr95_maf_drop_bank(bank);
    if (rr95_archive_read_family(g_pFamiliesArchive, family, target->image, target->capacity, &written) ||
        !rr95_maf_bind_bank(bank, target->image, written)) return LOAD_FAILED;
    rr95_far_texture_colors_maf_family(family, rr95_maf_bank_family(bank));
    target->family = family;
    return LOAD_OK;
}

static unsigned __stdcall stream_worker(void *unused)
{
    (void)unused;
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    while (WaitForSingleObject(stream.wake, INFINITE) == WAIT_OBJECT_0 &&
           InterlockedCompareExchange(&stream.running, 1, 1)) {
        struct MafRequest request = stream.pending;
        unsigned bank = (unsigned)request.nBank;
        if (request.nKind == MAF_REQUEST_LOAD) {
            load_locked(bank, request.nFamily);
            release(&stream.banks[bank].busy);
        } else {
            DWORD decoded, packed;
            /* A prepare is just a read-ahead; it cannot evict a resident family. */
            rr95_archive_family_sizes(g_pFamiliesArchive, request.nFamily, &decoded, &packed);
        }
        release(&stream.io_busy);
    }
    return 0;
}

void rr95_maf_shutdown_streams(void)
{
    unsigned i;
    InterlockedExchange(&stream.running, 0);
    if (stream.worker) {
        SetEvent(stream.wake);
        WaitForSingleObject(stream.worker, INFINITE);
        CloseHandle(stream.worker);
        stream.worker = NULL;
    }
    if (stream.wake) {
        CloseHandle(stream.wake);
        stream.wake = NULL;
    }
    for (i = 0; i < MAF_STREAM_BANKS; ++i) {
        struct MafStreamBank *bank = &stream.banks[i];
        rr95_maf_drop_bank(i);
        free(bank->image);
        bank->image = NULL;
        bank->capacity = 0;
        bank->family = -1;
        release(&bank->busy);
    }
    stream.count = stream.first = stream.queued = 0;
    release(&stream.io_busy);
    if (!g_dwMafArchiveMode) rr95_maf_release_root();
}

void rr95_maf_init_streams(const struct ResidencyChunk *course)
{
    unsigned i, active = 0;
    rr95_maf_shutdown_streams();
    if (!course || !g_pFamiliesArchive) return;
    stream.count = course->bStreamCount > MAF_STREAM_BANKS ? MAF_STREAM_BANKS : course->bStreamCount;
    for (i = 0; i < stream.count; ++i) {
        struct MafStreamBank *bank = &stream.banks[i];
        bank->capacity = g_adwMafBankSize[i];
        if (!bank->capacity) continue;
        if (bank->capacity > INT_MAX || !(bank->image = malloc(bank->capacity))) goto failed;
        ++active;
    }
    if (!g_dwMafArchiveMode) rr95_maf_load_root();
    if (!active) return;
    stream.wake = CreateEventW(NULL, FALSE, FALSE, NULL);
    if (!stream.wake) goto failed;
    InterlockedExchange(&stream.running, 1);
    stream.worker = (HANDLE)_beginthreadex(NULL, 0, stream_worker, NULL, 0, NULL);
    if (stream.worker) return;
 failed:
    rr95_maf_shutdown_streams();
}

int rr95_maf_load_bank_sync(int family, int bank)
{
    struct MafStreamBank *target = find_bank((unsigned)bank);
    int result;
    if (!target || (unsigned)family > UINT16_MAX) return LOAD_FAILED;
    if (!take(&stream.io_busy)) return LOAD_BUSY;
    if (take(&target->busy)) {
        result = load_locked((unsigned)bank, family);
        release(&target->busy);
    } else result = LOAD_BUSY;
    release(&stream.io_busy);
    return result;
}

void rr95_maf_post_request(int family, int bank, int kind)
{
    if (!stream.worker || !find_bank((unsigned)bank) || (unsigned)family > UINT16_MAX ||
        (kind != MAF_REQUEST_LOAD && kind != MAF_REQUEST_PREPARE) ||
        rr95_maf_resident_family((unsigned)bank) == family) return;
    /* Keep the newest requests when the queue fills. The pending request is
     * separate, so a later post cannot change the worker's current load. */
    if (stream.queued == MAF_REQUEST_COUNT) {
        stream.first = (stream.first + 1) % MAF_REQUEST_COUNT;
        --stream.queued;
    }
    stream.queue[(stream.first + stream.queued++) % MAF_REQUEST_COUNT] = (struct MafRequest){family, bank, kind};
}

void rr95_maf_drain_requests(void)
{
    struct MafRequest request;
    struct MafStreamBank *bank;
    if (!stream.queued || !take(&stream.io_busy)) return;
    request = stream.queue[stream.first];
    bank = &stream.banks[request.nBank];
    if (!take(&bank->busy)) { release(&stream.io_busy); return; }
    /* A prepare only probes the bank, as retail does. Holding it through the
     * header read would hide the resident family from the next render scope. */
    if (request.nKind != MAF_REQUEST_LOAD) release(&bank->busy);
    stream.first = (stream.first + 1) % MAF_REQUEST_COUNT;
    --stream.queued;
    if (bank->family != request.nFamily) {
        stream.pending = request;
        if (SetEvent(stream.wake)) return; /* The worker releases what it was lent. */
    }
    if (request.nKind == MAF_REQUEST_LOAD) release(&bank->busy);
    release(&stream.io_busy);
}

int rr95_maf_resident_family(unsigned bank)
{
    struct MafStreamBank *target = find_bank(bank);
    int family;
    if (!take_lookup(target, bank)) return -1;
    family = target->family;
    release_lookup(target);
    return family;
}

static int valid_voice_cue(unsigned bank, const void *result)
{
    const RR95MafFamily *family = rr95_maf_bank_family(bank);
    uintptr_t address = (uintptr_t)result, base = (uintptr_t)family->image;
    const BYTE *cue;
    if (!result || address < base || address % _Alignof(struct HazardVoiceCue)) return 0;
    cue = rr95_sprite_span(family->image, family->image_size, address - base, sizeof(struct HazardVoiceCue));
    return cue && rr95_sprite_u32(cue) == 0x464f524d &&
           rr95_sprite_u32(cue + sizeof(DWORD)) == sizeof(struct HazardVoiceCue);
}

void *rr95_maf_lookup(DWORD packed, DWORD table, enum RR95MafLookup kind, DWORD group, DWORD leaf, DWORD item)
{
    unsigned bank = (packed & MAF_ENTRY_BANK_MASK) >> MAF_ENTRY_BANK_SHIFT;
    unsigned entry = packed & MAF_ENTRY_INDEX_MASK;
    struct MafStreamBank *target = find_bank(bank);
    void *result = NULL;
    if (!take_lookup(target, bank)) return NULL;
    switch (kind) {
    case RR95_MAF_ENTRY: result = rr95_maf_bank_entry(bank, table, entry); break;
    case RR95_MAF_LEAF:
        result = rr95_maf_bank_leaf(bank, table, entry, leaf);
        if (table == MAF_TABLE_HAZARD && (leaf == HAZARD_LEAF_FALL_CUE || leaf == HAZARD_LEAF_GESTURE_CUE) &&
            !valid_voice_cue(bank, result)) result = NULL;
        break;
    case RR95_MAF_GROUP_LEAF: result = rr95_maf_bank_group_leaf(bank, table, entry, group, leaf); break;
    case RR95_MAF_GROUP_ITEM: result = rr95_maf_bank_group_leaf_item(bank, table, entry, group, leaf, item); break;
    }
    release_lookup(target);
    return result;
}
