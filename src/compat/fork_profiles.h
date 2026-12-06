#ifndef RR95_COMPAT_FORK_PROFILES_H
#define RR95_COMPAT_FORK_PROFILES_H

#include <windows.h>

struct RingSegment;

/* Native pointer traversal with the retained routine's 32-bit arithmetic. */
void __fastcall rr95_reconcile_fork_profiles(struct RingSegment *segment, DWORD forward);

#endif
