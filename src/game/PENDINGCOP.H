#ifndef PENDINGCOP_H
#define PENDINGCOP_H

#include <windows.h>

// Retail packs the three fields at 0x0049763e, 0x0049763f and 0x00497643; nothing refers to the unused bytes.
#pragma pack(push, 1)
struct PendingCopAnnouncement {
    BYTE abUnused00[6];
    BYTE bSource;
    DWORD dwDistance;
    BYTE bCopName;
    BYTE abUnused0c[12];
};
#pragma pack(pop)
extern struct PendingCopAnnouncement g_PendingCopAnnouncement;

#endif
