#ifndef RR_HELLOFRAME_H
#define RR_HELLOFRAME_H

// The hello frame InitializeNetworkInfo builds in g_abHelloFrame.
#pragma pack(push, 1)
struct HelloFrame {
    BYTE bType;             // 0x00, NETWORK_FRAME_HELLO
    BYTE abUnused01[2];     // 0x01, zero where other frames carry bTick and bSequence; never read
    char cRole;             // 0x03, 'S' for the server, else 'R'
    DWORD dwId;             // 0x04
    BYTE bStatus;           // 0x08, XMIT_STATUS_*
    char szCopyright[0x41]; // 0x09
    WORD wChecksum;         // 0x4a, the CRC-16 trailer SendNetworkPacket appends on TAPI
};
#pragma pack(pop)

#endif
