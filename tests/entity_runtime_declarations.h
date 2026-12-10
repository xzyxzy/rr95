#ifndef RR95_TEST_ENTITY_RUNTIME_DECLARATIONS_H
#define RR95_TEST_ENTITY_RUNTIME_DECLARATIONS_H

#include <windows.h>
struct Entity;
struct HazardActor;
/* The selected-function view removes these earlier definitions, but the
 * imported template initializer and scheduler still need their declarations. */
void __fastcall HandleHazardActorImpact(struct HazardActor *actor);
void __fastcall ScheduleEntityPoolReturn(struct Entity *entity);

#endif
