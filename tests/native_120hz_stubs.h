#ifndef RR95_TEST_NATIVE_120HZ_STUBS_H
#define RR95_TEST_NATIVE_120HZ_STUBS_H

#include "../src/compat/native_120hz_bridge.h"

bool rr95_native120_active(void) { return false; }
bool rr95_native120_legacy_tick(void) { return true; }
bool rr95_native120_drawing(void) { return false; }
bool rr95_native120_capture_lean(void *entity, int angle, int input)
{ (void)entity; (void)angle; (void)input; return false; }

#ifdef RR95_NATIVE120_STUB_STATE_MACHINE
struct Rider;
void __fastcall UpdateRacerStateMachine(struct Rider *rider);
void rr95_native120_state_machine(void *rider) { UpdateRacerStateMachine(rider); }
#endif

#endif
