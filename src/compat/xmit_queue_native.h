#ifndef RR95_XMIT_QUEUE_NATIVE_H
#define RR95_XMIT_QUEUE_NATIVE_H

#include <windows.h>

/* NETXMIT.H hides struct XmitQueueEntry from C++ units, so the C++ owner of
 * g_adwSendQueueRings sizes it from this copy; NETXMIT.H checks they agree. */
typedef struct RR95XmitQueueSlot {
    void *pPacket;
    void (__fastcall *pfnComplete)(int, const void *);
    DWORD dwTag, dwSize, dwFlags;
} RR95XmitQueueSlot;

#define RR95_XMIT_QUEUE_DWORDS(entries) ((entries) * (sizeof(RR95XmitQueueSlot) / sizeof(DWORD)))

#endif
