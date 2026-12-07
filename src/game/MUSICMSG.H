#ifndef RR_MUSICMSG_H
#define RR_MUSICMSG_H

// The music thread's messages: g_auMusicMessageIds[MUSIC_MSG_*] holds each one's registered id
// (MUSICTHREAD.C).
enum {
    MUSIC_MSG_STOP = 0,
    MUSIC_MSG_PLAY = 1,
    MUSIC_MSG_NEW_SONG = 2,
    MUSIC_MSG_VOLUME = 3,
    MUSIC_MSG_SONG_DONE = 4,
    MUSIC_MSG_TERMINATE = 5,
    MUSIC_MSG_SLIDERS = 6, // registered as "Thread Ended"
    MUSIC_MSG_MUTE_BOXES = 7, // registered as "Update real time control"
    MUSIC_MSG_SUSPEND_READ = 8, // registered as "Update Mute"
    MUSIC_MSG_RESUME_READ = 9 // registered as "Suspend Read"; StartMusicThread posts it
};

#endif
