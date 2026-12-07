#ifndef JUKEBOX_H
#define JUKEBOX_H

#include "RESTROOM.H"

extern MenuControl g_popupSongsHammerbox[3], g_popupSongsMonsterMagnet[2];
extern MenuControl g_popupSongsPaw[4], g_popupSongsSoundgarden[5];
extern MenuControl g_popupSongsSwervedriver[3], g_popupSongsTherapy[3];
extern MenuControl g_popupVideos[3], g_jukeboxControls[9];
extern char *g_apszJukeboxClips[2];
extern char g_szDuelVideoLabel[32], g_szJessieVideoLabel[32];

DWORD __fastcall ApplyJukeboxSong(MenuControl *pControl);
DWORD __fastcall SelectMusicGroup(MenuControl *pControl);
DWORD __fastcall PlayJukeboxVideo(MenuControl *pControl);
DWORD __fastcall OpenVideosPopup(MenuControl *pControl);

#endif
