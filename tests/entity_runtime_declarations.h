#ifndef RR95_TEST_ENTITY_RUNTIME_DECLARATIONS_H
#define RR95_TEST_ENTITY_RUNTIME_DECLARATIONS_H

#include <windows.h>
struct HazardActor;
/* The selected-function view removes this earlier definition, but the
 * imported template initializer still needs its declaration to compile. */
void __fastcall HandleHazardActorImpact(struct HazardActor *actor);

#endif
