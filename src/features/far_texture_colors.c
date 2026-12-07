#include "far_texture_colors.h"
#include "../settings/feature_flags.h"

#include <stdlib.h>
#include <string.h>

static bool enabled = true;

bool rr95_far_texture_colors_startup(RRSettings *settings)
{
    enabled = true;
    return rr_feature_flag_load_default(settings, "RR95FarTextureColors", true, &enabled);
}

bool rr95_far_texture_colors_enabled(void) { return enabled; }

static long distance2(const unsigned char *palette, int index, const long *rgb)
{
    long r = palette[index * 4] - rgb[0], g = palette[index * 4 + 1] - rgb[1], b = palette[index * 4 + 2] - rgb[2];
    return r * r + g * g + b * b;
}

static void record_change(RRFarTextureRecord *record, const unsigned char *pixel, unsigned char value)
{
    size_t offset;

    if (!record || record->failed) return;
    if (!record->base || pixel < record->base || (size_t)(pixel - record->base) >= record->size) {
        record->failed = true;
        return;
    }
    offset = (size_t)(pixel - record->base);
    if (record->count == record->capacity) {
        uint32_t capacity = record->capacity ? record->capacity * 2 : 256;
        uint32_t *offsets = capacity > record->capacity ? realloc(record->offsets, capacity * sizeof *offsets) : NULL;
        uint8_t *values;
        if (offsets) record->offsets = offsets;
        values = offsets ? realloc(record->values, capacity) : NULL;
        if (!values) {
            record->failed = true;
            return;
        }
        record->values = values;
        record->capacity = capacity;
    }
    record->offsets[record->count] = (uint32_t)offset;
    record->values[record->count++] = value;
}

unsigned rr_far_texture_rebuild(unsigned char *const *levels, int count, int width, int height, bool transparent,
                                const unsigned char *palette, RRFarTextureMode mode)
{
    return rr_far_texture_rebuild_recorded(levels, count, width, height, transparent, palette, mode, NULL);
}

unsigned rr_far_texture_rebuild_recorded(unsigned char *const *levels, int count, int width, int height,
                                         bool transparent, const unsigned char *palette, RRFarTextureMode mode,
                                         RRFarTextureRecord *record)
{
    bool used[256] = {false};
    unsigned char colors[256];
    int ncolors = 0, i, m;
    unsigned changed = 0;
    const unsigned char *full;

    if (!levels || !palette || count < 2 || count > RR_FAR_TEXTURE_MAX_LEVELS) return 0;
    if (width < 1 || width > 1024 || height < 1 || height > 1024 || (width & (width - 1))) return 0;
    if ((width >> (count - 1)) < 1) return 0;
    for (i = 0; i < count; ++i)
        if (!levels[i]) return 0;
    full = levels[0];
    for (i = 0; i < width * height; ++i) used[full[i]] = true;
    if (transparent) used[0] = false;
    for (i = 0; i < 256; ++i)
        if (used[i]) colors[ncolors++] = (unsigned char)i;
    if (!ncolors) return 0;

    for (m = 1; m < count; ++m) {
        int step = 1 << m, w = width >> m, h = (height + step - 1) >> m, x, y;
        unsigned char *level = levels[m];
        for (y = 0; y < h; ++y) {
            int top = y * step, bottom = top + step < height ? top + step : height;
            for (x = 0; x < w; ++x) {
                int left = x * step, right = left + step, sy, sx, best = 0, n = 0;
                unsigned char stored = level[y * w + x];
                long sum[3] = {0, 0, 0}, rgb[3], best_distance = -1;
                if (transparent && !stored) continue;
                if (mode == RR_FAR_TEXTURE_STRAYS && used[stored]) continue;
                for (sy = top; sy < bottom; ++sy) {
                    const unsigned char *row = full + sy * width;
                    for (sx = left; sx < right; ++sx) {
                        unsigned char c = row[sx];
                        if (transparent && !c) continue;
                        sum[0] += palette[c * 4];
                        sum[1] += palette[c * 4 + 1];
                        sum[2] += palette[c * 4 + 2];
                        ++n;
                    }
                }
                if (!n) continue;
                for (i = 0; i < 3; ++i) rgb[i] = (sum[i] + n / 2) / n;
                if (mode == RR_FAR_TEXTURE_STRAYS &&
                    distance2(palette, stored, rgb) <= (long)RR_FAR_TEXTURE_THRESHOLD * RR_FAR_TEXTURE_THRESHOLD)
                    continue;
                for (i = 0; i < ncolors; ++i) {
                    long d = distance2(palette, colors[i], rgb);
                    if (best_distance < 0 || d < best_distance) best_distance = d, best = colors[i];
                }
                if (best != stored) {
                    level[y * w + x] = (unsigned char)best;
                    record_change(record, level + y * w + x, (unsigned char)best);
                    ++changed;
                }
            }
        }
    }
    return changed;
}

static const uint32_t P1 = 2654435761u, P2 = 2246822519u, P3 = 3266489917u, P5 = 374761393u;
static const unsigned char MAGIC[8] = {'R', 'R', '9', '5', 'F', 'T', 'C', 0};
enum { FORMAT = 1, HEADER = 24, ENTRY_HEAD = 28, TRAILER = 8, MAX_ENTRIES = 1 << 16 };

static uint32_t rotl32(uint32_t x, int r) { return x << r | x >> (32 - r); }

static uint32_t get32(const unsigned char *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static uint64_t get64(const unsigned char *p) { return (uint64_t)get32(p) | (uint64_t)get32(p + 4) << 32; }

static void hash_stripes(uint32_t v[4], const unsigned char *p, size_t n)
{
    for (; n >= 16; n -= 16, p += 16) {
        v[0] = rotl32(v[0] + get32(p) * P2, 13) * P1;
        v[1] = rotl32(v[1] + get32(p + 4) * P2, 13) * P1;
        v[2] = rotl32(v[2] + get32(p + 8) * P2, 13) * P1;
        v[3] = rotl32(v[3] + get32(p + 12) * P2, 13) * P1;
    }
}

uint64_t rr_far_texture_key(const unsigned char *palette, const void *data, size_t size)
{
    const unsigned char *bytes = data, *tail;
    uint32_t v[4] = {P1 + P2, P2, 0, 0u - P1}, a, b;
    uint64_t length = (uint64_t)size + (palette ? 1024 : 0);
    size_t whole = size & ~(size_t)15, i;

    if (palette) hash_stripes(v, palette, 1024);
    if (bytes) hash_stripes(v, bytes, whole);
    a = rotl32(v[0], 1) + rotl32(v[1], 7) + rotl32(v[2], 12) + rotl32(v[3], 18) + (uint32_t)length;
    b = (v[0] ^ rotl32(v[1], 11) ^ rotl32(v[2], 19) ^ rotl32(v[3], 27)) + (uint32_t)length * P5 +
        (uint32_t)(length >> 32) * P3;
    tail = bytes ? bytes + whole : NULL;
    for (i = 0; tail && i < size - whole; ++i) {
        a = rotl32(a + tail[i] * P5, 11) * P1;
        b = rotl32(b ^ tail[i] * P3, 15) * P2;
    }
    a ^= a >> 15, a *= P2, a ^= a >> 13, a *= P3, a ^= a >> 16;
    b ^= b >> 16, b *= 0x85ebca6bu, b ^= b >> 13, b *= 0xc2b2ae35u, b ^= b >> 16;
    return (uint64_t)a << 32 | (b ^ a);
}

void rr_far_texture_record_free(RRFarTextureRecord *record)
{
    if (!record) return;
    free(record->offsets);
    free(record->values);
    record->offsets = NULL;
    record->values = NULL;
    record->count = record->capacity = 0;
}

static void entry_free(RRFarTextureEntry *entry)
{
    free(entry->offsets);
    free(entry->values);
    memset(entry, 0, sizeof *entry);
}

void rr_far_texture_cache_clear(RRFarTextureCache *cache)
{
    uint32_t i;

    if (!cache) return;
    for (i = 0; i < cache->count; ++i) entry_free(&cache->entries[i]);
    free(cache->entries);
    memset(cache, 0, sizeof *cache);
}

static RRFarTextureEntry *family_entry(const RRFarTextureCache *cache, uint32_t family)
{
    uint32_t i;

    for (i = 0; cache && i < cache->count; ++i)
        if (cache->entries[i].family == family) return &cache->entries[i];
    return NULL;
}

const RRFarTextureEntry *rr_far_texture_cache_find(const RRFarTextureCache *cache, uint32_t family, uint32_t size,
                                                   uint64_t key)
{
    const RRFarTextureEntry *entry = family_entry(cache, family);
    return entry && entry->size == size && entry->key == key ? entry : NULL;
}

static bool put_entry(RRFarTextureCache *cache, RRFarTextureEntry *entry)
{
    RRFarTextureEntry *old = family_entry(cache, entry->family);

    if (old) {
        entry_free(old);
        *old = *entry;
        return true;
    }
    if (cache->count >= MAX_ENTRIES) return false;
    if (cache->count == cache->capacity) {
        uint32_t capacity = cache->capacity ? cache->capacity * 2 : 64;
        RRFarTextureEntry *entries = realloc(cache->entries, capacity * sizeof *entries);
        if (!entries) return false;
        cache->entries = entries;
        cache->capacity = capacity;
    }
    cache->entries[cache->count++] = *entry;
    return true;
}

typedef struct Change {
    uint32_t offset, order;
    uint8_t value;
} Change;

static int by_offset(const void *a, const void *b)
{
    const Change *x = a, *y = b;
    if (x->offset != y->offset) return x->offset < y->offset ? -1 : 1;
    return x->order < y->order ? -1 : x->order > y->order;
}

bool rr_far_texture_cache_store(RRFarTextureCache *cache, uint32_t family, uint32_t size, uint64_t key,
                                uint32_t images, RRFarTextureRecord *record)
{
    RRFarTextureEntry entry = {family, size, images, 0, key, NULL, NULL};
    Change *changes;
    uint32_t i, n;

    if (!cache || !record || record->failed || record->size != size) return false;
    n = record->count;
    if (n) {
        changes = malloc(n * sizeof *changes);
        entry.offsets = malloc(n * sizeof *entry.offsets);
        entry.values = malloc(n);
        if (!changes || !entry.offsets || !entry.values) {
            free(changes);
            entry_free(&entry);
            return false;
        }
        for (i = 0; i < n; ++i) {
            changes[i].offset = record->offsets[i];
            changes[i].order = i;
            changes[i].value = record->values[i];
        }
        qsort(changes, n, sizeof *changes, by_offset);
        for (i = 0; i < n; ++i) {
            if (entry.count && entry.offsets[entry.count - 1] == changes[i].offset) --entry.count;
            entry.offsets[entry.count] = changes[i].offset;
            entry.values[entry.count++] = changes[i].value;
        }
        free(changes);
    }
    if (!put_entry(cache, &entry)) {
        entry_free(&entry);
        return false;
    }
    return true;
}

void rr_far_texture_cache_apply(const RRFarTextureEntry *entry, unsigned char *data, size_t size)
{
    uint32_t i;

    if (!entry || !data || entry->size != size) return;
    for (i = 0; i < entry->count; ++i)
        if (entry->offsets[i] < size) data[entry->offsets[i]] = entry->values[i];
}

typedef struct Buffer {
    unsigned char *data;
    size_t length, capacity;
    bool failed;
} Buffer;

static void put_bytes(Buffer *buffer, const void *bytes, size_t n)
{
    if (buffer->failed) return;
    if (buffer->length + n > buffer->capacity) {
        size_t capacity = buffer->capacity ? buffer->capacity : 4096;
        unsigned char *data;
        while (capacity < buffer->length + n) capacity *= 2;
        data = realloc(buffer->data, capacity);
        if (!data) {
            buffer->failed = true;
            return;
        }
        buffer->data = data;
        buffer->capacity = capacity;
    }
    memcpy(buffer->data + buffer->length, bytes, n);
    buffer->length += n;
}

static void put32(Buffer *buffer, uint32_t value)
{
    unsigned char b[4] = {(unsigned char)value, (unsigned char)(value >> 8), (unsigned char)(value >> 16),
                          (unsigned char)(value >> 24)};
    put_bytes(buffer, b, 4);
}

static void put64(Buffer *buffer, uint64_t value)
{
    put32(buffer, (uint32_t)value);
    put32(buffer, (uint32_t)(value >> 32));
}

static void put_varint(Buffer *buffer, uint32_t value)
{
    unsigned char b[5];
    size_t n = 0;

    do {
        b[n] = (unsigned char)(value & 0x7f);
        value >>= 7;
        if (value) b[n] |= 0x80;
        ++n;
    } while (value);
    put_bytes(buffer, b, n);
}

bool rr_far_texture_cache_encode(const RRFarTextureCache *cache, unsigned char **bytes, size_t *length)
{
    Buffer buffer = {NULL, 0, 0, false};
    uint32_t i, j;

    if (!cache || !bytes || !length) return false;
    put_bytes(&buffer, MAGIC, sizeof MAGIC);
    put32(&buffer, FORMAT);
    put32(&buffer, RR_FAR_TEXTURE_ALGORITHM);
    put32(&buffer, RR_FAR_TEXTURE_THRESHOLD);
    put32(&buffer, cache->count);
    for (i = 0; i < cache->count; ++i) {
        const RRFarTextureEntry *entry = &cache->entries[i];
        size_t start;
        uint32_t previous = 0, payload;
        put32(&buffer, entry->family);
        put32(&buffer, entry->size);
        put64(&buffer, entry->key);
        put32(&buffer, entry->images);
        put32(&buffer, entry->count);
        put32(&buffer, 0);
        start = buffer.length;
        for (j = 0; j < entry->count; ++j) {
            put_varint(&buffer, entry->offsets[j] - previous);
            put_bytes(&buffer, &entry->values[j], 1);
            previous = entry->offsets[j];
        }
        if (!buffer.failed) {
            unsigned char *at = buffer.data + start - 4;
            payload = (uint32_t)(buffer.length - start);
            at[0] = (unsigned char)payload;
            at[1] = (unsigned char)(payload >> 8);
            at[2] = (unsigned char)(payload >> 16);
            at[3] = (unsigned char)(payload >> 24);
        }
    }
    if (!buffer.failed) put64(&buffer, rr_far_texture_key(NULL, buffer.data, buffer.length));
    if (buffer.failed) {
        free(buffer.data);
        return false;
    }
    *bytes = buffer.data;
    *length = buffer.length;
    return true;
}

static bool read_varint(const unsigned char **p, const unsigned char *end, uint32_t *value)
{
    uint32_t result = 0;
    int shift;

    for (shift = 0; shift < 35 && *p < end; shift += 7) {
        unsigned char b = *(*p)++;
        if (shift == 28 && (b & 0x70)) return false;
        result |= (uint32_t)(b & 0x7f) << shift;
        if (!(b & 0x80)) {
            *value = result;
            return true;
        }
    }
    return false;
}

static bool parse_entry(RRFarTextureCache *cache, const unsigned char **at, const unsigned char *end)
{
    RRFarTextureEntry entry;
    const unsigned char *p = *at, *payload_end;
    uint32_t payload, previous = 0, j;

    if ((size_t)(end - p) < ENTRY_HEAD) return false;
    memset(&entry, 0, sizeof entry);
    entry.family = get32(p);
    entry.size = get32(p + 4);
    entry.key = get64(p + 8);
    entry.images = get32(p + 16);
    entry.count = get32(p + 20);
    payload = get32(p + 24);
    p += ENTRY_HEAD;
    if (payload > (size_t)(end - p) || entry.count > entry.size || entry.count > payload / 2) return false;
    if (family_entry(cache, entry.family)) return false;
    payload_end = p + payload;
    if (entry.count) {
        entry.offsets = malloc(entry.count * sizeof *entry.offsets);
        entry.values = malloc(entry.count);
        if (!entry.offsets || !entry.values) {
            entry_free(&entry);
            return false;
        }
    }
    for (j = 0; j < entry.count; ++j) {
        uint32_t delta;
        if (!read_varint(&p, payload_end, &delta) || p >= payload_end || (j && !delta) ||
            delta >= entry.size - previous) {
            entry_free(&entry);
            return false;
        }
        previous += delta;
        entry.offsets[j] = previous;
        entry.values[j] = *p++;
    }
    if (p != payload_end || !put_entry(cache, &entry)) {
        entry_free(&entry);
        return false;
    }
    *at = p;
    return true;
}

bool rr_far_texture_cache_parse(RRFarTextureCache *cache, const unsigned char *bytes, size_t length)
{
    RRFarTextureCache parsed = {NULL, 0, 0};
    const unsigned char *p, *end;
    uint32_t count, i;

    if (!cache) return false;
    rr_far_texture_cache_clear(cache);
    if (!bytes || length < HEADER + TRAILER || memcmp(bytes, MAGIC, sizeof MAGIC)) return false;
    end = bytes + length - TRAILER;
    if (get64(end) != rr_far_texture_key(NULL, bytes, length - TRAILER)) return false;
    count = get32(bytes + 20);
    if (get32(bytes + 8) != FORMAT || get32(bytes + 12) != RR_FAR_TEXTURE_ALGORITHM ||
        get32(bytes + 16) != RR_FAR_TEXTURE_THRESHOLD || count > MAX_ENTRIES)
        return false;
    p = bytes + HEADER;
    for (i = 0; i < count; ++i)
        if (!parse_entry(&parsed, &p, end)) {
            rr_far_texture_cache_clear(&parsed);
            return false;
        }
    if (p != end) {
        rr_far_texture_cache_clear(&parsed);
        return false;
    }
    *cache = parsed;
    return true;
}
