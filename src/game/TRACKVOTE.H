#ifndef RR_TRACKVOTE_H
#define RR_TRACKVOTE_H

// MESSAGE_TRACK_VOTE: the host's pick of the course, and the seed every client races with.
#pragma pack(push, 1)
struct TrackVotePacket {
    int nSeed;    /* 0x00 */
    BYTE bCourse; /* 0x04 */
    BYTE bLevel;  /* 0x05 */
};
#pragma pack(pop)

#endif
