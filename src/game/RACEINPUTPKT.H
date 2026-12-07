#ifndef RR_RACEINPUTPKT_H
#define RR_RACEINPUTPKT_H

// The 24-byte tag 14 input record: the queued command flags and whether they are still pending.
#pragma pack(push, 1)
struct RaceInputPacket {
    BYTE bRacer : 4;              // 0x00, low nibble
    BYTE bTag : 4;                // 0x00, high nibble
    DWORD dwFrame;                // 0x01
    DWORD dwInput;                // 0x05
    BYTE bPending;                // 0x09
    BYTE abUnused0A[0x18 - 0x0a]; // 0x0a..0x17
};
#pragma pack(pop)

// g_abNetSendInputRecords's records, one per racer.
#define NET_SEND_INPUT ((struct RaceInputPacket *)g_abNetSendInputRecords)

#endif
