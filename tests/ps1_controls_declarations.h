#ifndef RR95_PS1_TEST_DECLARATIONS_H
#define RR95_PS1_TEST_DECLARATIONS_H

struct Racer;
char __fastcall IsAttackAnimRightSide(struct Racer *bike);
char __fastcall IsAttackAnimLeftSide(struct Racer *bike);
void __fastcall ApplyAttitudeDelta(struct Racer *bike, struct Racer *other, int event);

#endif
