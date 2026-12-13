#ifndef RR95_POSIX_SYSTEM_ALLOC_H
#define RR95_POSIX_SYSTEM_ALLOC_H

#include <stddef.h>

/* Windows system DLLs allocate from their own heaps, never through a program's C library, so
 * a program that replaces or counts malloc sees none of their allocations. These do the same.
 * Include last, after every system header. */
void *rr95_system_malloc(size_t size);
void *rr95_system_calloc(size_t count, size_t size);
void *rr95_system_realloc(void *memory, size_t size);
void rr95_system_free(void *memory);

#define malloc rr95_system_malloc
#define calloc rr95_system_calloc
#define realloc rr95_system_realloc
#define free rr95_system_free

#endif
