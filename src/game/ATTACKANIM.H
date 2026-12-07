#ifndef RR_ATTACKANIM_H
#define RR_ATTACKANIM_H

// The combat row labels at 0x004644f8..0x00464548 are offsets within the fallback image at 0x00464430.
enum {
    ATTACK_WEAPON_COUNT = 4,
    ATTACK_LEFT_PRIMARY = 50,
    ATTACK_LEFT_BACKHAND = 54,
    ATTACK_RIGHT_PRIMARY = 58,
    ATTACK_RIGHT_BACKHAND = 62,
    ATTACK_STOLEN = 66,
    ANIMATION_MAP_WORDS = 74
};

extern int g_anRiderAnimMap[ANIMATION_MAP_WORDS];

#endif
