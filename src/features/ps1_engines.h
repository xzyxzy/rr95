#ifndef RR95_PS1_ENGINES_H
#define RR95_PS1_ENGINES_H

#include <rr95/settings.h>
#include <stdbool.h>

typedef struct RRPS1EngineRpm { int note, speed; } RRPS1EngineRpm;
typedef struct RRPS1EngineSpatial { int doppler, volume, pan; } RRPS1EngineSpatial;
int rr95_ps1_engine_rpm(RRPS1EngineRpm *rpm, int speed, int rise, int gear, int gear_floor);
RRPS1EngineSpatial rr95_ps1_engine_spatial(int dz, int dx, int velocity, int camera_speed, int angle);
int rr95_ps1_engine_car_note(int velocity, int doppler);
bool rr95_ps1_engines_startup(RRSettings *settings, const char *exe_folder);
void rr95_ps1_engines_shutdown(void);
bool rr95_ps1_engines_enabled(void);
bool rr95_ps1_engines_available(void);
bool rr95_ps1_engines_select(bool enabled);
void rr95_ps1_engines_begin(void);
void rr95_ps1_engines_stop(void);
void rr95_ps1_engines_gate(bool audible);
void rr95_ps1_engines_pause(bool paused);
bool rr95_ps1_engines_service(void);
int rr95_ps1_engines_range(void);

#endif
