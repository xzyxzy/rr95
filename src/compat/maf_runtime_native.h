#ifndef RR95_COMPAT_MAF_RUNTIME_NATIVE_H
#define RR95_COMPAT_MAF_RUNTIME_NATIVE_H

#include <stddef.h>
#include <stdint.h>
#include <windows.h>

struct ResidencyChunk;

enum RR95MafLookup { RR95_MAF_ENTRY, RR95_MAF_LEAF, RR95_MAF_GROUP_LEAF, RR95_MAF_GROUP_ITEM };

int rr95_maf_image_sizes(int family, DWORD *decoded, DWORD *packed);
int rr95_maf_read_image(int family, void *buffer, size_t capacity, size_t *written);
void rr95_maf_load_root(void);
void rr95_maf_release_root(void);
void rr95_maf_init_streams(const struct ResidencyChunk *course);
void rr95_maf_shutdown_streams(void);
int rr95_maf_load_bank_sync(int family, int bank);
void rr95_maf_post_request(int family, int bank, int kind);
void rr95_maf_drain_requests(void);

/* On the game thread, reserve ready banks through world and queue submission.
 * Do not start a new race or tear down the archive inside a render scope. */
void rr95_maf_render_begin(void);
void rr95_maf_render_end(void);
uint64_t rr95_maf_render_epoch(void);
/* Zero unless this art's bank is resident and held by the current borrow. */
uint64_t rr95_maf_borrow_version(DWORD packed);

/* Lookups borrow until replacement/teardown, or until the end of a render scope. */
void *rr95_maf_lookup(DWORD packed, DWORD table, enum RR95MafLookup kind, DWORD group, DWORD leaf, DWORD item);
int rr95_maf_resident_family(unsigned bank);

#endif
