#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "jpeg_helpers_abi.h"
#include "jpeg/jpeglib.h"
#include "save_dialog_layout.h"

#define REQUIRE(condition) do { \
    if (!(condition)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); exit(1); } \
} while (0)

static void helper_tests(void)
{
    int value, unit;
    JSAMPLE source[3][8], destination[3][8];
    JSAMPROW source_rows[3] = {source[0], source[1], source[2]};
    JSAMPROW destination_rows[3] = {destination[0], destination[1], destination[2]};
    unsigned row, column;
    for (value = -100; value <= 100; ++value) {
        for (unit = 1; unit <= 17; ++unit) {
            long adjusted = (long)value + unit - 1;
            REQUIRE(CeilDivide(value, unit) == adjusted / unit);
            REQUIRE(AlignUp(value, unit) == adjusted - adjusted % unit);
        }
    }
    memset(destination, 0xa5, sizeof(destination));
    for (row = 0; row < 3; ++row) {
        for (column = 0; column < 8; ++column) source[row][column] = (JSAMPLE)(row * 16 + column);
    }
    CopyMemoryBlocks(source_rows, 1, destination_rows, 0, 2, 5);
    for (row = 0; row < 3; ++row) {
        for (column = 0; column < 8; ++column) {
            JSAMPLE expected = row < 2 && column < 5 ? source[row + 1][column] : 0xa5;
            REQUIRE(destination[row][column] == expected);
        }
    }
    CopyMemoryBlocks(source_rows, 0, destination_rows, 0, -1, 8);
    ClearMemoryBlock(destination[2] + 1, 6);
    REQUIRE(destination[2][0] == 0xa5 && destination[2][7] == 0xa5);
    for (column = 1; column < 7; ++column) REQUIRE(destination[2][column] == 0);
    ClearMemoryBlock(destination[2], 0);
    REQUIRE(destination[2][0] == 0xa5);
    REQUIRE(OPENFILENAME_SIZE_VERSION_400 == RR95_SAVE_DIALOG_PREFIX_BYTES);
}

/* A codec/ABI fixture only; this does not exercise game startup or game assets. */
static void codec_tests(void)
{
    struct jpeg_decompress_struct decoder;
    struct jpeg_error_mgr decoder_error;
    JSAMPLE row[8];
    JSAMPROW rows[1] = {row};
    const unsigned char start[] = {0xff, 0xd8};
    unsigned char quantization[69] = {0xff, 0xdb, 0, 0x43, 0};
    const unsigned char frame[] = {0xff, 0xc0, 0, 11, 8, 0, 8, 0, 8, 1, 1, 0x11, 0};
    unsigned char huffman[40] = {0xff, 0xc4, 0, 38, 0, 1, [22] = 0x10, [23] = 1};
    const unsigned char scan[] = {0xff, 0xda, 0, 8, 1, 1, 0, 0, 63, 0};
    const unsigned char end[] = {0x3f, 0xff, 0xd9};
    FILE *file = tmpfile();
    unsigned x;
    REQUIRE(file != NULL);
    /* One grayscale block: DC category zero, AC EOB, then one-bit padding. */
    memset(quantization + 5, 1, 64);
    REQUIRE(fwrite(start, 1, sizeof(start), file) == sizeof(start));
    REQUIRE(fwrite(quantization, 1, sizeof(quantization), file) == sizeof(quantization));
    REQUIRE(fwrite(frame, 1, sizeof(frame), file) == sizeof(frame));
    REQUIRE(fwrite(huffman, 1, sizeof(huffman), file) == sizeof(huffman));
    REQUIRE(fwrite(scan, 1, sizeof(scan), file) == sizeof(scan));
    REQUIRE(fwrite(end, 1, sizeof(end), file) == sizeof(end));
    REQUIRE(fseek(file, 0, SEEK_SET) == 0);

    decoder.err = jpeg_std_error(&decoder_error);
    jpeg_create_decompress(&decoder);
    jpeg_stdio_src(&decoder, file);
    REQUIRE(jpeg_read_header(&decoder, TRUE) == JPEG_HEADER_OK);
    REQUIRE(jpeg_start_decompress(&decoder));
    REQUIRE(decoder.output_width == 8 && decoder.output_height == 8 && decoder.output_components == 1);
    while (decoder.output_scanline < decoder.output_height) {
        memset(row, 0xa5, sizeof(row));
        REQUIRE(jpeg_read_scanlines(&decoder, rows, 1) == 1);
        for (x = 0; x < sizeof(row); ++x) REQUIRE(row[x] == 128);
    }
    REQUIRE(jpeg_finish_decompress(&decoder));
    decoder.unread_marker = JPEG_RST0 + 3;
    REQUIRE(decoder.src->resync_to_restart(&decoder, 3));
    REQUIRE(decoder.unread_marker == 0);
    jpeg_destroy_decompress(&decoder);
    REQUIRE(fclose(file) == 0);
}

int main(void)
{
    helper_tests();
    codec_tests();
    puts("Native JPEG helper ABI, stdio restart callback, baseline decode and save-dialog layout checks passed.");
    return 0;
}
