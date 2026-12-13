#ifndef RR95_FONTBAKE_CORE_H
#define RR95_FONTBAKE_CORE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "../../src/compat/gdi_fonts.h"

typedef struct BakeRecord {
    GdiFontKey key;
    uint8_t *data;
    size_t size;
} BakeRecord;

/* Renders every character of one font with this PC's GDI and returns its record. */
bool fontbake_record(const GdiFontKey *key, BakeRecord *out, char *error, size_t error_size);
/* Checks the record by drawing strings with GDI and comparing them with the record's glyphs. */
/* Characters that make GDI lay out and draw a string another way (overhangs dropped, fallback spacing).
 * No game string uses them, so the baked data does not model that path. */
bool fontbake_other_path(uint8_t c);
bool fontbake_verify(const BakeRecord *record, int strings, char *error, size_t error_size);
bool fontbake_pack(uint8_t **file, size_t *size);
bool fontbake_write(const BakeRecord *records, size_t count, uint8_t **file, size_t *size);
/* Reads the records of an existing baked file. */
bool fontbake_read(const uint8_t *file, size_t size, BakeRecord **records, size_t *count);
void fontbake_free(BakeRecord *records, size_t count);

#endif
