#ifndef RR_TRACKCURSOR_H
#define RR_TRACKCURSOR_H

// A road node and a position in it, copied as a pair: a RoadTile's pNode and nNodePosition onto a
// bike's pCourseNode and nCourseOffset.
struct TrackCursor {
    BYTE *pTrack;      // 0x00
    int nPosition;     // 0x04
};

#endif
