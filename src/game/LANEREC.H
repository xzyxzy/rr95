#ifndef RR_LANEREC_H
#define RR_LANEREC_H

// One run of an RLAN lane stream: the lane count on each side at both ends, stepped per tile.
struct LaneRecord {
    int nStart;       /* 0x000, first tile */
    int nEnd;         /* 0x004, last tile */
    BYTE abStart[2];  /* 0x008, left and right lane counts at nStart */
    BYTE abEnd[2];    /* 0x00a, left and right lane counts at nEnd */
    int anStep[2];    /* 0x00c, left and right 16.16 steps per tile */
};

// An RLAN chunk: one segment's lane runs.
struct LaneChunk {
    DWORD dwTag;                    /* 0x000 */
    int nSize;                      /* 0x004 */
    int nCount;                     /* 0x008 */
    int nUnused0C;                  /* 0x00c */
    struct LaneRecord aRecords[1];  /* 0x010 */
};

#endif
