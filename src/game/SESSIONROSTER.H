#ifndef RR_SESSIONROSTER_H
#define RR_SESSIONROSTER_H

// A network session has NETWORK_CLIENT_COUNT client slots. The session roster, g_abSessionRoster, gives
// each client a SESSION_STRIDE slot holding a copy of its player record (RECORDS.H): byte SESSION_FINISHED
// is set once that client has finished the race, and byte SESSION_ACTIVE while it is in the session.
// After the slots come an int at SESSION_PENDING_ACKS, the acknowledgments a departing player waits
// for, and the quick chat row pointer. Macros only, on purpose: NETXMIT.H and RACEWIRE.H include this
// header in place of an enum constant, which keeps their units' declaration count.
#define NETWORK_CLIENT_COUNT 8
#define SESSION_STRIDE 0x20
#define SESSION_FINISHED 6
#define SESSION_ACTIVE 7
#define SESSION_PENDING_ACKS (NETWORK_CLIENT_COUNT * SESSION_STRIDE)
#define SESSION_ROSTER_SIZE (SESSION_PENDING_ACKS + 8)
#define g_nSessionPendingAcks (*(int *)(g_abSessionRoster + SESSION_PENDING_ACKS))

// The race has RACER_SLOT_COUNT racer slots, which the clients own between them: RACEWIRE.H's racer
// roster, g_apRacers, holds that many bikes and as many riders.
#define RACER_SLOT_COUNT 16

#ifndef STATIC_ASSERT
#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
#define STATIC_ASSERT(cond, name) _Static_assert(cond, #name)
#else
#define STATIC_ASSERT(cond, name) typedef char name[(cond) ? 1 : -1]
#endif
#endif

#endif
