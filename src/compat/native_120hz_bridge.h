#ifndef RR95_NATIVE_120HZ_BRIDGE_H
#define RR95_NATIVE_120HZ_BRIDGE_H

#include <stdbool.h>
#include <stdint.h>

typedef enum RRNative120Channel {
    RR120_SPEED, RR120_DRIVE, RR120_LEAN, RR120_LANE, RR120_FORWARD,
    RR120_VERTICAL, RR120_RISE, RR120_SMOOTH, RR120_GRIP, RR120_BALANCE,
    RR120_PACE, RR120_REJOIN, RR120_CHANNEL_COUNT
} RRNative120Channel;

bool rr95_native120_loop(void);
bool rr95_native120_active(void);
bool rr95_native120_managed(void);
void rr95_native120_prepare_legacy_frame(void);
bool rr95_native120_legacy_tick(void);
bool rr95_native120_drawing(void);
double rr95_native120_time(void);
void rr95_native120_enter_step(uint64_t step, bool legacy_tick);
void rr95_native120_begin_behavior(void *entity);
void rr95_native120_begin_motion(void *entity);
void rr95_native120_end_motion(void *entity);
void rr95_native120_forget(void *entity);
int rr95_native120_delta(void *entity, RRNative120Channel channel, int value);
int rr95_native120_forward(void *entity, int original, int acceleration, int scale);
int rr95_native120_hidden_forward(void *entity, int speed);
int rr95_native120_pace_speed(void *entity);
int rr95_native120_curve_speed(int curve, int gain, int elapsed);
int rr95_native120_lean_rate(int value);
int rr95_native120_rough_lean(void *entity, int lean, int coefficient);
void rr95_native120_clear(void *entity, RRNative120Channel channel);
bool rr95_native120_vertical(void *entity);
bool rr95_native120_capture_throttle(void *entity, int target);
bool rr95_native120_capture_brake(void *entity, int target);
bool rr95_native120_capture_lean(void *entity, int angle, int input);
void rr95_native120_entities(void);
bool rr95_native120_updated(void *entity, uint32_t original_frame);
void rr95_native120_contact(void *entity, void *other);
bool rr95_native120_contact_effects(void *entity, void *other);
void rr95_native120_contact_end(void *entity, void *other);
void rr95_native120_collision_metadata(void *tile);
void rr95_native120_prepare_hazard(void *entity);
bool rr95_native120_hazard_ready(void *entity);
void rr95_native120_state_machine(void *rider);
void rr95_native120_camera(void);
void rr95_native120_view_angle(void *entity, int angle);
void rr95_native120_draw_begin(void);
void rr95_native120_draw_end(void);

#endif
