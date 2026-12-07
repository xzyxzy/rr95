#ifndef RACESELECT_H
#define RACESELECT_H

// RACEFADE.C's two-byte selection: the racer index, then the course index in the byte after it.
extern char g_abRaceSelection[2];
#define g_bSelectedRacerIndex g_abRaceSelection[0]
#define g_bCurrentCourseIndex g_abRaceSelection[1]

#endif
