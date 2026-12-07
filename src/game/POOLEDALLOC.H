#ifndef RR_POOLEDALLOC_H
#define RR_POOLEDALLOC_H

// The 12-byte allocation record: the buffer, whether the VxD backend holds it, and its VxD token.
struct PooledAlloc {
    DWORD *pBuffer;    // 0x00
    BYTE bVxd;         // 0x04
    BYTE abPad05[3];   // 0x05
    DWORD dwToken;     // 0x08
};

#endif
