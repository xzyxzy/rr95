#ifndef RR_SESSIONMSG_H
#define RR_SESSIONMSG_H

#include "SESSIONROSTER.H"

// The tags of the session messages DispatchNetworkMessage routes. Tag 6 is never sent.
#define MESSAGE_CHAT 1
#define MESSAGE_TEXT 2
#define MESSAGE_RIDER_INFO 3
#define MESSAGE_TRACK_VOTE 4
#define MESSAGE_RIDER_UNREADY 5
#define MESSAGE_JOIN 7
#define MESSAGE_RACE_RESULT 8
#define MESSAGE_RIDER_LEAVE 9
#define MESSAGE_RACE_FINISH 10
#define MESSAGE_RACE_COMMAND 11
#define MESSAGE_RACE_SYNC 12

#pragma pack(push, 1)
// One client's slot in g_abSessionRoster, a copy of its player record (RECORDS.H) whose bytes 6 and 7
// the session uses for itself.
struct SessionSlot {
    BYTE bClient;     /* 0x00, PLAYER_CLIENT */
    BYTE bCharacter;  /* 0x01, PLAYER_CHARACTER */
    BYTE bLevel;      /* 0x02, PLAYER_LEVEL */
    BYTE bCoursesWon; /* 0x03, PLAYER_COURSES_WON */
    BYTE bBike;       /* 0x04, PLAYER_BIKE */
    BYTE bCourse;     /* 0x05, PLAYER_COURSE, the client's track vote */
    BYTE bFinished;   /* 0x06, SESSION_FINISHED */
    BYTE bActive;     /* 0x07, SESSION_ACTIVE */
    DWORD dwCash;     /* 0x08, PLAYER_CASH */
    char szName[20];  /* 0x0c, PLAYER_NAME */
};

// MESSAGE_CHAT and MESSAGE_TEXT: a byte and then a NUL-terminated text, sized to the text. Only chat sets
// the byte.
struct ChatMessage {
    BYTE bClient;  /* 0x00 */
    char szText[1]; /* 0x01 */
};

// MESSAGE_RIDER_INFO, which CreateRiderDataPacket sends.
struct RiderInfoMessage {
    BYTE bClient;    /* 0x00 */
    BYTE bCharacter; /* 0x01 */
    BYTE bCourse;    /* 0x02 */
    BYTE bLevel;     /* 0x03 */
    char szName[20]; /* 0x04 */
};
#pragma pack(pop)

#define SESSION_SLOTS ((struct SessionSlot *)g_abSessionRoster)

#endif
