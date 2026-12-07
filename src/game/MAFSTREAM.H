#ifndef RR_MAFSTREAM_H
#define RR_MAFSTREAM_H

#include <windows.h>

// A macro rather than an enum: declared as an enum here, it moves GetMafEntry and eight other
// functions.
#define MAF_STREAM_BANKS 4
// A MAF stream request's kind for a bank load.
#define MAF_REQUEST_LOAD 3
// A packed MAF entry byte: the bank in bits 6 and 7, the entry within its table in bits 0 to 5.
#define MAF_ENTRY_BANK_MASK 0xc0
#define MAF_ENTRY_BANK_SHIFT 6
#define MAF_ENTRY_INDEX_MASK 0x3f
// The value TryAcquireMafLock stores in a bank lock or the loader lock to take it.
#define MAF_LOCK_HELD 1

#endif
