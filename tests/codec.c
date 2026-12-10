/* Run the retained DCL codec on both pointer widths with guarded allocations.
 * The packed-byte digest is captured from the unchanged x86 implementation. */
#include <inttypes.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/compat/codec_workspace.h"
#include "../src/game/DECODECTX.H"

#define REQUIRE(condition) do { \
    if (!(condition)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); exit(1); } \
} while (0)

typedef DWORD (__fastcall *ReadFn)(void *, DWORD *, DWORD *);
typedef void (__fastcall *WriteFn)(void *, DWORD *, DWORD *);
int __fastcall implode(ReadFn, WriteFn, void *, DWORD *, DWORD *, DWORD *);
int __fastcall explode(ReadFn, WriteFn, void *, DWORD *);
DWORD __fastcall crc32(BYTE *, DWORD *, DWORD *);
int __fastcall CompressBuffer(struct DecodeContext *, DWORD, DWORD);
int __fastcall InitializeDecompressor(struct DecodeContext *, DWORD);
long __fastcall WritePackedAssetBlock(DWORD, void *, DWORD, FILE *);
long __fastcall WriteStoredAssetBlock(DWORD, void *, DWORD, FILE *);

BYTE g_abHuffmanWorkspace[RR95_HUFFMAN_WORKSPACE_SIZE];
DWORD g_dwDecompressReadCount, g_dwDecompressReadWrapPoint;

struct Guarded { BYTE *base, *data; size_t size; };
static unsigned allocation_serial;
static uint64_t packed_digest = UINT64_C(14695981039346656037);

static struct Guarded allocate_guarded(size_t size)
{
    struct Guarded result = {0};
    size_t total = size + 64;
#if defined(__x86_64__)
    unsigned attempt;
    for (attempt = 0; attempt < 64 && !result.base; ++attempt) {
        uintptr_t hint = (uintptr_t)UINT64_C(0x5678000000) + ((uintptr_t)allocation_serial++ << 20);
        result.base = VirtualAlloc((void *)hint, total, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    }
    REQUIRE(result.base && (uintptr_t)result.base > UINT32_MAX);
#else
    result.base = malloc(total);
    REQUIRE(result.base);
    ++allocation_serial;
#endif
    result.data = result.base + 32;
    result.size = size;
    memset(result.base, 0xa5, total);
    memset(result.data, 0, size);
    return result;
}

static void check_guarded(const struct Guarded *buffer)
{
    unsigned i;
    for (i = 0; i < 32; ++i) {
        REQUIRE(buffer->base[i] == 0xa5);
        REQUIRE(buffer->data[buffer->size + i] == 0xa5);
    }
}

static void free_guarded(struct Guarded *buffer)
{
    check_guarded(buffer);
#if defined(__x86_64__)
    REQUIRE(VirtualFree(buffer->base, 0, MEM_RELEASE));
#else
    free(buffer->base);
#endif
    buffer->base = buffer->data = NULL;
}

struct Stream {
    const BYTE *input;
    BYTE *output;
    DWORD size, read, capacity, written, max_read, read_calls, write_calls;
};

static DWORD __fastcall read_stream(void *buffer, DWORD *size, DWORD *opaque)
{
    struct Stream *stream = (struct Stream *)opaque;
    DWORD count = *size;
    ++stream->read_calls;
    if (count > stream->size - stream->read) count = stream->size - stream->read;
    if (count > stream->max_read) count = stream->max_read;
    *size = count;
    memcpy(buffer, stream->input + stream->read, count);
    stream->read += count;
    return count;
}

static void __fastcall write_stream(void *buffer, DWORD *size, DWORD *opaque)
{
    struct Stream *stream = (struct Stream *)opaque;
    REQUIRE(*size <= stream->capacity - stream->written);
    memcpy(stream->output + stream->written, buffer, *size);
    stream->written += *size;
    ++stream->write_calls;
}

static DWORD reference_crc(const BYTE *data, size_t size)
{
    DWORD result = 0xffffffffu;
    size_t i;
    unsigned bit;
    for (i = 0; i < size; ++i) {
        result ^= data[i];
        for (bit = 0; bit < 8; ++bit) result = (result >> 1) ^ (0xedb88320u & (0u - (result & 1u)));
    }
    return ~result;
}

static void digest_bytes(const BYTE *data, size_t size)
{
    size_t i;
    for (i = 0; i < size; ++i) packed_digest = (packed_digest ^ data[i]) * UINT64_C(1099511628211);
}

static void fill_input(BYTE *data, DWORD size, unsigned pattern)
{
    static const char text[] = "Road Rash native codec: 0123456789, binary and ASCII.\r\n";
    uint32_t state = 0x12345678u;
    DWORD i;
    for (i = 0; i < size; ++i) {
        state ^= state << 13; state ^= state >> 17; state ^= state << 5;
        switch (pattern) {
        case 0: data[i] = (BYTE)text[i % (sizeof(text) - 1)]; break;
        case 1: data[i] = (BYTE)(state >> 24); break;
        default: data[i] = (BYTE)((i / 521) ^ (i % 7)); break;
        }
    }
}

static void round_trip(DWORD size, DWORD mode, DWORD dictionary, unsigned pattern)
{
    struct Guarded input = allocate_guarded(size), packed = allocate_guarded(size * 2 + 64);
    struct Guarded output = allocate_guarded(size), encoder = allocate_guarded(RR95_IMPLODE_WORKSPACE_SIZE);
    struct Guarded decoder = allocate_guarded(RR95_HUFFMAN_WORKSPACE_SIZE);
    struct Guarded context = allocate_guarded(sizeof(struct Stream));
    struct Stream *stream = (struct Stream *)context.data;
    DWORD count, crc = 0xffffffffu;
    fill_input(input.data, size, pattern);
    stream->input = input.data; stream->size = size; stream->max_read = 17;
    stream->output = packed.data; stream->capacity = (DWORD)packed.size;
    REQUIRE(implode(read_stream, write_stream, encoder.data, (DWORD *)stream, &mode, &dictionary) == 0);
    REQUIRE(stream->read == size && stream->written >= 5 && stream->write_calls);
    if (size > 17) REQUIRE(stream->read_calls > 1);
    count = stream->written;
    digest_bytes(packed.data, count);
    memset(stream, 0, sizeof(*stream));
    stream->input = packed.data; stream->size = count; stream->max_read = 31;
    stream->output = output.data; stream->capacity = size;
    REQUIRE(explode(read_stream, write_stream, decoder.data, (DWORD *)stream) == 0);
    REQUIRE(stream->written == size && !memcmp(input.data, output.data, size));
    REQUIRE(stream->write_calls && (size < 0x1000 || stream->write_calls > 1));
    REQUIRE(~crc32(input.data, &size, &crc) == reference_crc(input.data, size));
    free_guarded(&context); free_guarded(&decoder); free_guarded(&encoder);
    free_guarded(&output); free_guarded(&packed); free_guarded(&input);
}

static void invalid_headers(void)
{
    struct Guarded state = allocate_guarded(RR95_HUFFMAN_WORKSPACE_SIZE);
    struct Guarded context = allocate_guarded(sizeof(struct Stream));
    struct Stream *stream = (struct Stream *)context.data;
    BYTE input[8] = {0}, output[16];
    DWORD mode = 0, dictionary = 0x200;
    struct Guarded encoder = allocate_guarded(RR95_IMPLODE_WORKSPACE_SIZE);
    stream->input = input; stream->output = output; stream->capacity = sizeof(output);
    stream->max_read = sizeof(input); stream->size = 4;
    REQUIRE(explode(read_stream, write_stream, state.data, (DWORD *)stream) == 3);
    stream->read = 0; stream->size = sizeof(input); input[1] = 3;
    REQUIRE(explode(read_stream, write_stream, state.data, (DWORD *)stream) == 1);
    stream->read = 0; input[1] = 4; input[0] = 2;
    REQUIRE(explode(read_stream, write_stream, state.data, (DWORD *)stream) == 2);
    REQUIRE(!stream->written);
    REQUIRE(implode(read_stream, write_stream, encoder.data, (DWORD *)stream, &mode, &dictionary) == 1);
    mode = 2; dictionary = 0x1000;
    REQUIRE(implode(read_stream, write_stream, encoder.data, (DWORD *)stream, &mode, &dictionary) == 2);
    free_guarded(&encoder); free_guarded(&context); free_guarded(&state);
}

static void wrapper_round_trip(void)
{
    const DWORD size = 32768;
    struct Guarded input = allocate_guarded(size), packed = allocate_guarded(size * 2);
    struct Guarded output = allocate_guarded(size), record = allocate_guarded(sizeof(struct DecodeContext));
    struct DecodeContext *context = (struct DecodeContext *)record.data;
    DWORD count, expected;
    fill_input(input.data, size, 0);
    expected = reference_crc(input.data, size);
    context->pInput = input.data; context->pOutput = packed.data;
    context->dwWritten = size; context->dwOutputSize = (DWORD)packed.size;
    REQUIRE(CompressBuffer(context, 1, 0x1000) == 0);
    REQUIRE(!context->dwWritten && context->dwInputOffset == size && context->dwCrc == expected);
    count = context->dwInputLeft;
    REQUIRE(count > 4 && count < size && context->dwOutputOffset == count);
    memset(context, 0xcc, sizeof(*context));
    context->pInput = packed.data; context->pOutput = output.data;
    context->dwInputLeft = count; context->dwOutputSize = size;
    REQUIRE(InitializeDecompressor(context, expected) == 0);
    REQUIRE(context->dwWritten == size && context->dwOutputOffset == size && context->dwCrc == expected);
    REQUIRE(!memcmp(input.data, output.data, size));
    REQUIRE(!g_dwDecompressReadCount && g_dwDecompressReadWrapPoint == count);
    context->dwInputLeft = count;
    REQUIRE(InitializeDecompressor(context, expected ^ 1) == 3);
    free_guarded(&record); free_guarded(&output); free_guarded(&packed); free_guarded(&input);
}

static void asset_block_format(void)
{
    BYTE input[4096], packed[8192], output[4096];
    struct { DWORD size, packed_size, crc, packed; } header;
    struct DecodeContext context = {0};
    FILE *file;
    long written;
    fill_input(input, sizeof(input), 0);
    REQUIRE(sizeof(header) == 16);
    file = tmpfile(); REQUIRE(file);
    written = WritePackedAssetBlock(0, input, sizeof(input), file);
    REQUIRE(written > 16 && written < (long)sizeof(input));
    rewind(file);
    REQUIRE(fread(&header, sizeof(header), 1, file) == 1);
    REQUIRE(header.size == sizeof(input) && header.packed_size == (DWORD)written - 16);
    REQUIRE(header.crc == reference_crc(input, sizeof(input)) && header.packed == 1);
    REQUIRE(fread(packed, 1, header.packed_size, file) == header.packed_size && fgetc(file) == EOF);
    REQUIRE(!fclose(file));
    context.pInput = packed; context.pOutput = output;
    context.dwInputLeft = header.packed_size; context.dwOutputSize = sizeof(output);
    REQUIRE(InitializeDecompressor(&context, header.crc) == 0 && !memcmp(input, output, sizeof(input)));
    file = tmpfile(); REQUIRE(file);
    REQUIRE(WriteStoredAssetBlock(0, input, sizeof(input), file) == (long)sizeof(input) + 16);
    rewind(file);
    REQUIRE(fread(&header, sizeof(header), 1, file) == 1);
    REQUIRE(header.size == sizeof(input) && header.packed_size == sizeof(input) && !header.crc && !header.packed);
    REQUIRE(fread(output, 1, sizeof(output), file) == sizeof(output) && !memcmp(input, output, sizeof(input)));
    REQUIRE(fgetc(file) == EOF && !fclose(file));
}

int main(void)
{
    static const DWORD sizes[] = {1, 2, 7, 511, 512, 513, 1023, 1024, 4095, 4096, 4097, 8191, 8192, 8193, 32768};
    DWORD mode, dictionary;
    unsigned pattern, i, cases = 0;
    REQUIRE(sizeof(struct DecodeContext) == 2 * sizeof(void *) + 6 * sizeof(DWORD));
    REQUIRE(offsetof(struct DecodeContext, dwInputOffset) == 2 * sizeof(void *));
    for (mode = 0; mode < 2; ++mode) {
        for (dictionary = 0x400; dictionary <= 0x1000; dictionary *= 2) {
            for (pattern = 0; pattern < 3; ++pattern) {
                for (i = 0; i < sizeof(sizes) / sizeof(sizes[0]); ++i) {
                    round_trip(sizes[i], mode, dictionary, pattern);
                    ++cases;
                }
            }
        }
    }
    /* Captured from the retained x86 codec, including all mode/dictionary combinations. */
    REQUIRE(packed_digest == UINT64_C(0xd62afae994fbb3cd));
    printf("DCL packed-byte reference digest: %016" PRIx64 " (%u cases)\n", packed_digest, cases);
    invalid_headers();
    wrapper_round_trip();
    asset_block_format();
    puts("DCL round trips, CRC, errors, guards, callbacks and 16-byte asset headers passed.");
    return 0;
}
