#if defined(_WIN64)
#include "../compat/entity_records_native.h"
#endif
#ifndef RR_RECORDS_H
#define RR_RECORDS_H

// Headings and leans are binary angles, not 16.16 numbers: ANGLE_FULL_TURN is one turn, and a wrapped
// angle lies in -ANGLE_HALF_TURN..ANGLE_HALF_TURN. The top 8 of the 24 bits count 256ths of a turn, the
// byte angles ComputeVectorAngle returns and the position packets carry: a byte angle times
// ANGLE_BYTE_STEP, or shifted left ANGLE_BYTE_SHIFT, is a binary angle. ANGLE_TO_SINE_INDEX drops the
// low 12 bits, leaving the 4096-step index that GetSinCosForAngle and GetSineForAngle mask with 0xfff.
#define ANGLE_FULL_TURN 0x1000000
#define ANGLE_HALF_TURN 0x800000
#define ANGLE_BYTE_STEP 0x10000
#define ANGLE_BYTE_SHIFT 16
#define ANGLE_TO_SINE_INDEX(nAngle) (((nAngle) << 4) >> 16)

// The player record, g_abLocalPlayer: 32 bytes the save file stores and each session roster slot
// copies, kept as bytes. These are its slots. The level counts from 0 to LAST_LEVEL, the course from 1
// to COURSE_COUNT, and bit n - 1 of PLAYER_COURSES_WON is set once course n is won at this level.
// MENU.H repeats these: one header for both moves ResolveCollision, among many others.
#define PLAYER_CLIENT 0
#define PLAYER_CHARACTER 1
#define PLAYER_LEVEL 2
#define PLAYER_COURSES_WON 3
#define PLAYER_BIKE 4
#define PLAYER_COURSE 5
#define PLAYER_FINISH_PLACE 6
#define PLAYER_CASH 8
#define PLAYER_NAME 12
// A bike driven by another machine in a network race, whose nRacerKind is -1.
#define RACER_IS_REMOTE(pBike) ((pBike)->nRacerKind == -1)
// The racer slots below the cop's, which is always the last in use.
#define RACERS_BELOW_COP (g_nMaxRacerCount - 1)
#define LEVEL_COUNT 5
#define LAST_LEVEL (LEVEL_COUNT - 1)
#define COURSE_COUNT 5
#define ALL_COURSES_WON ((1 << COURSE_COUNT) - 1)

// What memcpy moves between an entity's position snapshots: nZ through pTile and its nPrev, nDraw and nAnchor copies.
#if defined(_WIN64)
#define ENTITY_POSITION_BYTES sizeof(RR95EntityPosition)
#else
#define ENTITY_POSITION_BYTES 20
#endif
// What memcpy moves from an entity's animation state to its draw copy: dwAnimCans through abAnimPad89.
#if defined(_WIN64)
#define ENTITY_ANIM_BYTES sizeof(AnimChannel)
#else
#define ENTITY_ANIM_BYTES 28
#endif
// What memcpy moves from a TrafficLightSet's zone to a vehicle: nStartZ through bVisible.
#define LIGHT_ZONE_BYTES 12

// The entity an entity callback takes or a typed link holds. RR_RECORDS_RACERS_ONLY units have no Entity record, and naming its
// tag in a parameter list would declare a new one there, so they see BYTE *.
#ifdef RR_RECORDS_RACERS_ONLY
#define ENTITY_ARG BYTE *
#else
#define ENTITY_ARG struct Entity *
#endif

#if defined(_WIN64)
#define ENTITY_BASE_FIELDS \
    BYTE *pNext;             /* 0x000 */ \
    BYTE *pPrev;             /* 0x004 */ \
    void *pPool;             /* 0x008 */ \
    int nWakeFrame;          /* 0x00c */ \
    int nLastFrame;          /* 0x010 */ \
    int nInterval;           /* 0x014 */ \
    int nElapsed;            /* 0x018 */ \
    int nZ;                  /* 0x01c */ \
    int nRise;               /* 0x020 */ \
    int nHeight;             /* 0x024 */ \
    int nLane;               /* 0x028 */ \
    BYTE *pTile;             /* 0x02c */ \
    int nPrevZ;              /* 0x030 */ \
    int nPrevRise;           /* 0x034 */ \
    int nPrevHeight;         /* 0x038 */ \
    int nPrevLane;           /* 0x03c */ \
    BYTE *pPrevTile;         /* 0x040 */ \
    int nDrawZ;              /* 0x044 */ \
    int nDrawRise;           /* 0x048 */ \
    int nDrawHeight;         /* 0x04c */ \
    int nDrawLane;           /* 0x050 */ \
    BYTE *pDrawTile;         /* 0x054 */ \
    int nPitch;              /* 0x058, the third angle with nHeading and nLean; always 0 */ \
    int nHeading;            /* 0x05c */ \
    int nLean;               /* 0x060 */ \
    int nDrawPitch;          /* 0x064, UpdateRenderList's copy of nPitch; never read */ \
    int nDrawHeading;        /* 0x068 */ \
    int nDrawLean;           /* 0x06c */ \
    void *dwAnimCans;        /* 0x070 */ \
    void *dwAnimAnim;        /* 0x074 */ \
    AnimFrame **ppAnimSequences;   /* 0x078 */ \
    AnimFrame *pAnimFrame;        /* 0x07c */ \
    BYTE bAnimSeq;           /* 0x080 */ \
    signed char bAnimFrame;  /* 0x081 */ \
    BYTE bAnimNextSeq;       /* 0x082 */ \
    BYTE bAnimPad83;         /* 0x083 */ \
    DWORD dwAnimDeadline;    /* 0x084 */ \
    BYTE bAnimLoops;         /* 0x088 */ \
    BYTE abAnimPad89[7];     /* 0x089 */ \
    void *pDrawCans;         /* 0x08c */ \
    void *pDrawAnim;         /* 0x090 */ \
    AnimFrame **ppDrawSequences;   /* 0x094 */ \
    AnimFrame *pDrawFrame;        /* 0x098 */ \
    BYTE bDrawSeq;           /* 0x09c */ \
    signed char bDrawFrame;  /* 0x09d */ \
    BYTE bDrawNextSeq;       /* 0x09e */ \
    BYTE bDrawPad9F;         /* 0x09f */ \
    DWORD dwDrawDeadline;    /* 0x0a0 */ \
    BYTE bDrawLoops;         /* 0x0a4 */ \
    BYTE abDrawPadA5[7];     /* 0x0a5 */ \
    void *pSpriteShape;      /* 0x0a8, SPRITESTATE.H's struct SpriteState starts here */ \
    WORD *pShapePalette;       /* 0x0ac, copied into the sprite shape's dwPlut when nonzero */ \
    int nAnchorX;            /* 0x0b0 */ \
    int nAnchorY;            /* 0x0b4 */ \
    DWORD dwSpriteFlags;     /* 0x0b8 */ \
    int nSpriteAngle;        /* 0x0bc */ \
    BYTE bFlags;             /* 0x0c0 */ \
    BYTE abPadC1[3];         /* 0x0c1 */ \
    DWORD dwKind;            /* 0x0c4 */ \
    int nDopplerScale;       /* 0x0c8 */ \
    int nAudioVolume;        /* 0x0cc */ \
    int nViewAngle;          /* 0x0d0 */ \
    int nAudioPan;           /* 0x0d4 */ \
    int bAudioBehind;        /* 0x0d8 */ \
    void (__fastcall *pfnDraw)(BYTE *, void *);   /* 0x0dc, the entity and a TileView */ \
    void (__fastcall *pfnUpdate)(ENTITY_ARG);     /* 0x0e0 */ \
    void (__fastcall *pfnMove)(ENTITY_ARG);       /* 0x0e4 */ \
    void (__fastcall *pfnLeave)(ENTITY_ARG, int); /* 0x0e8, the entity and a reason */
#else
#define ENTITY_BASE_FIELDS \
    BYTE *pNext;             /* 0x000 */ \
    BYTE *pPrev;             /* 0x004 */ \
    void *pPool;             /* 0x008 */ \
    int nWakeFrame;          /* 0x00c */ \
    int nLastFrame;          /* 0x010 */ \
    int nInterval;           /* 0x014 */ \
    int nElapsed;            /* 0x018 */ \
    int nZ;                  /* 0x01c */ \
    int nRise;               /* 0x020 */ \
    int nHeight;             /* 0x024 */ \
    int nLane;               /* 0x028 */ \
    BYTE *pTile;             /* 0x02c */ \
    int nPrevZ;              /* 0x030 */ \
    int nPrevRise;           /* 0x034 */ \
    int nPrevHeight;         /* 0x038 */ \
    int nPrevLane;           /* 0x03c */ \
    BYTE *pPrevTile;         /* 0x040 */ \
    int nDrawZ;              /* 0x044 */ \
    int nDrawRise;           /* 0x048 */ \
    int nDrawHeight;         /* 0x04c */ \
    int nDrawLane;           /* 0x050 */ \
    BYTE *pDrawTile;         /* 0x054 */ \
    int nPitch;              /* 0x058, the third angle with nHeading and nLean; always 0 */ \
    int nHeading;            /* 0x05c */ \
    int nLean;               /* 0x060 */ \
    int nDrawPitch;          /* 0x064, UpdateRenderList's copy of nPitch; never read */ \
    int nDrawHeading;        /* 0x068 */ \
    int nDrawLean;           /* 0x06c */ \
    DWORD dwAnimCans;        /* 0x070 */ \
    DWORD dwAnimAnim;        /* 0x074 */ \
    DWORD ppAnimSequences;   /* 0x078 */ \
    DWORD pAnimFrame;        /* 0x07c */ \
    BYTE bAnimSeq;           /* 0x080 */ \
    signed char bAnimFrame;  /* 0x081 */ \
    BYTE bAnimNextSeq;       /* 0x082 */ \
    BYTE bAnimPad83;         /* 0x083 */ \
    DWORD dwAnimDeadline;    /* 0x084 */ \
    BYTE bAnimLoops;         /* 0x088 */ \
    BYTE abAnimPad89[3];     /* 0x089 */ \
    void *pDrawCans;         /* 0x08c */ \
    void *pDrawAnim;         /* 0x090 */ \
    DWORD ppDrawSequences;   /* 0x094 */ \
    DWORD pDrawFrame;        /* 0x098 */ \
    BYTE bDrawSeq;           /* 0x09c */ \
    signed char bDrawFrame;  /* 0x09d */ \
    BYTE bDrawNextSeq;       /* 0x09e */ \
    BYTE bDrawPad9F;         /* 0x09f */ \
    DWORD dwDrawDeadline;    /* 0x0a0 */ \
    BYTE bDrawLoops;         /* 0x0a4 */ \
    BYTE abDrawPadA5[3];     /* 0x0a5 */ \
    void *pSpriteShape;      /* 0x0a8, SPRITESTATE.H's struct SpriteState starts here */ \
    DWORD dwShapePlut;       /* 0x0ac, copied into the sprite shape's dwPlut when nonzero */ \
    int nAnchorX;            /* 0x0b0 */ \
    int nAnchorY;            /* 0x0b4 */ \
    DWORD dwSpriteFlags;     /* 0x0b8 */ \
    int nSpriteAngle;        /* 0x0bc */ \
    BYTE bFlags;             /* 0x0c0 */ \
    BYTE abPadC1[3];         /* 0x0c1 */ \
    DWORD dwKind;            /* 0x0c4 */ \
    int nDopplerScale;       /* 0x0c8 */ \
    int nAudioVolume;        /* 0x0cc */ \
    int nViewAngle;          /* 0x0d0 */ \
    int nAudioPan;           /* 0x0d4 */ \
    int bAudioBehind;        /* 0x0d8 */ \
    void (__fastcall *pfnDraw)(BYTE *, void *);   /* 0x0dc, the entity and a TileView */ \
    void (__fastcall *pfnUpdate)(ENTITY_ARG);     /* 0x0e0 */ \
    void (__fastcall *pfnMove)(ENTITY_ARG);       /* 0x0e4 */ \
    void (__fastcall *pfnLeave)(ENTITY_ARG, int); /* 0x0e8, the entity and a reason */
#endif

#define ENTITY_BODY_FIELDS \
    int nSpeed;             /* 0x0ec */ \
    int nLateralSpeed;      /* 0x0f0 */ \
    int nVerticalSpeed;     /* 0x0f4 */ \
    DWORD dwUnusedF8;       /* 0x0f8, cleared by CreateEntity, never read */ \
    int nRiseSmooth;        /* 0x0fc */ \
    int nRiseSmoothDelta;   /* 0x100 */ \
    int nHeldLateralSpeed;  /* 0x104 */ \
    int nVelForward;        /* 0x108 */ \
    int nVelLateral;        /* 0x10c */ \
    int nVelVertical;       /* 0x110 */ \
    int nDriveForce;        /* 0x114 */ \
    int nSteerForce;        /* 0x118 */ \
    int nVerticalAccel;     /* 0x11c */ \
    DWORD dwUnused120;      /* 0x120, cleared at spawn and when a rider is thrown, never read */ \
    BYTE *pHazard;          /* 0x124 */ \
    int nTravelHeading;     /* 0x128 */ \
    int nStepRise;          /* 0x12c */ \
    int nStepTurn;          /* 0x130 */ \
    int nStepFromZ;         /* 0x134 */ \
    int nStepToZ;           /* 0x138 */ \
    BYTE *pStepFromTile;    /* 0x13c */ \
    BYTE *pStepToTile;      /* 0x140 */ \
    ENTITY_ARG pPartner;    /* 0x144 */ \
    int nGrip;              /* 0x148 */ \
    int nSlideGrip;         /* 0x14c */ \
    int nAirDrag;           /* 0x150 */ \
    int nRollDrag;          /* 0x154 */ \
    int nSurfaceDrag;       /* 0x158 */ \
    int nResistance;        /* 0x15c */ \
    int nGroundContact;     /* 0x160 */ \
    signed char bSkid;      /* 0x164 */ \
    BYTE abPad165[3];       /* 0x165 */ \
    int nBounceSpeed;       /* 0x168 */ \
    int nContactSlack;      /* 0x16c */ \
    int nBounceScale;       /* 0x170 */ \
    int nHalfWidth;         /* 0x174 */ \
    int nHalfLength;        /* 0x178 */ \
    int nHalfHeight;        /* 0x17c */ \
    int nImpulseScale;      /* 0x180 */ \
    int nImpulseForward;    /* 0x184 */ \
    int nImpulseLateral;    /* 0x188 */ \
    int nImpulseVertical;   /* 0x18c */ \
    int nOtherMass;         /* 0x190 */ \
    int nMass;              /* 0x194 */ \
    DWORD dwUnused198;      /* 0x198, cleared at spawn and when a rider is thrown, never read */ \
    BYTE bContactSides;     /* 0x19c */ \
    BYTE abPad19D[3];       /* 0x19d */ \
    ENTITY_ARG pCollider;   /* 0x1a0 */ \
    void (__fastcall *pfnCollide)(ENTITY_ARG); /* 0x1a4 */ \
    DWORD adwUnusedTuning[2]; /* 0x1a8, the template's last tuning pair: 1, 1 for racers, else 0, 0; never read */ \
    DWORD dwUnused1B0;      /* 0x1b0, cleared by CreateEntity, never read */ \
    int nGravity;           /* 0x1b4 */ \
    int nRiseLimit;         /* 0x1b8 */ \
    BYTE bBikeClass;        /* 0x1bc */ \
    BYTE abPad1BD[3];       /* 0x1bd */

// The five words from nZ through pTile, which nPrevZ and nDrawZ repeat.
#if defined(_WIN64)
#define ENTITY_POSITION_BYTES sizeof(RR95EntityPosition)
#else
#define ENTITY_POSITION_BYTES 20
#endif

// dwKind of a bike and of its rider.
#define ENTITY_KIND_BIKE 0x04
#define ENTITY_KIND_RIDER 0x08
// A TrafficLightSet's apLights.
#define LIGHTS_PER_SET 4

#ifndef RR_RECORDS_RACERS_ONLY
struct Entity {
    ENTITY_BASE_FIELDS
    ENTITY_BODY_FIELDS
};

#endif

// Units that only inspect the shared entity fields need not declare the racer tails.
#ifndef RR_RECORDS_ENTITY_ONLY
struct Racer {
    ENTITY_BASE_FIELDS
    ENTITY_BODY_FIELDS
    int nStoredZ;            /* 0x1c0 */
    int nUnused1C4;          /* 0x1c4, first word of the SPEC handling block, 0x1c4..0x2f3; 0 in every chunk; never read */
    int nUnused1C8;          /* 0x1c8, 0 in every SPEC chunk; never read */
    int aanGear[7][4];       /* 0x1cc */
    int nGear;               /* 0x23c */
    int nDriveLevel;         /* 0x240 */
    BYTE bDriveCut;          /* 0x244 */
    BYTE abPad245[3];        /* 0x245 */
    int nUnusedIdleRpm;      /* 0x248, 20000 in every SPEC chunk; LoadRacerSpecs sets it and nRpm to the idle 0x2000; never read */
    int nUnused24C;          /* 0x24c, 45000 in every SPEC chunk; never read */
    int nThrottlePower;      /* 0x250 */
    int nThrottleRiseTime;   /* 0x254 */
    int nThrottleFallTime;   /* 0x258 */
    int nBrakeSteerScale;    /* 0x25c */
    int nThrottleMax;        /* 0x260 */
    int nThrottleRiseStep;   /* 0x264 */
    int nThrottleFallStep;   /* 0x268 */
    int nBrakePower;         /* 0x26c */
    int nBrakeFallTime;      /* 0x270 */
    int nBrakeRiseTime;      /* 0x274 */
    BYTE bSteerFlags;        /* 0x278 */
    BYTE abPad279[3];        /* 0x279 */
    int nBrakeMax;           /* 0x27c */
    int nBrakeFallStep;      /* 0x280 */
    int nBrakeRiseStep;      /* 0x284 */
    int nSteerLean;          /* 0x288 */
    int nPrevSteerLean;      /* 0x28c */
    int nFullLeanGripNeed;   /* 0x290 */
    int nGripScale;          /* 0x294 */
    int nGripLossTimer;      /* 0x298 */
    int nLeanLimit;          /* 0x29c */
    int nLeanInTime;         /* 0x2a0 */
    int nLeanOutTime;        /* 0x2a4 */
    int nLeanInStep;         /* 0x2a8 */
    int nLeanOutStep;        /* 0x2ac */
    int nLeanToLateral;      /* 0x2b0 */
    int nUnused2B4;          /* 0x2b4, 0x10000 in every SPEC chunk; never read */
    int nHeadingScale;       /* 0x2b8 */
    int nHeadingScaleSlide;  /* 0x2bc */
    int nUnused2C0;          /* 0x2c0, 1024 in every SPEC chunk; never read */
    int nUnused2C4;          /* 0x2c4, 20 in every SPEC chunk, and LoadRacerSpecs stores 20 again; never read */
    int nUnused2C8;          /* 0x2c8, 0 in every SPEC chunk; never read */
    int nUnused2CC;          /* 0x2cc, 0 in every SPEC chunk; never read */
    int nLeanGainWith;       /* 0x2d0 */
    int nLeanGainAgainst;    /* 0x2d4 */
    int nImpactRoll;         /* 0x2d8 */
    int nRpm;                /* 0x2dc */
    int nEngineLevel;        /* 0x2e0 */
    int nUnused2E4;          /* 0x2e4, 127 in every SPEC chunk; never read */
    int nRpmSpeed;           /* 0x2e8 */
    int nBikeHealthMax;      /* 0x2ec */
    int nBikeHealth;         /* 0x2f0 */
    int nMountState;         /* 0x2f4 */
    int nThrowReason;        /* 0x2f8 */
    struct Rider *pRider;    /* 0x2fc */
    BYTE bInWorld;           /* 0x300 */
    BYTE abPad301[3];        /* 0x301 */
    void *pCourseNode;       /* 0x304, TILENODE.H's struct TileNode */
    int nCourseOffset;       /* 0x308 */
    int nPaceTicks;          /* 0x30c */
    int nPaceDistance;       /* 0x310 */
    int nHiddenSpeed;        /* 0x314 */
    int nRejoinDelay;        /* 0x318 */
    void (__fastcall *pfnSavedDraw)(BYTE *, void *); /* 0x31c */
    void (__fastcall *pfnSavedUpdate)(ENTITY_ARG);   /* 0x320 */
    int nRacerKind;          /* 0x324 */
    signed char bSlot;       /* 0x328 */
    BYTE abPad329[3];        /* 0x329 */
};

struct Rider {
    ENTITY_BASE_FIELDS
    ENTITY_BODY_FIELDS
    BYTE abPad1C0[4];                /* 0x1c0 */
    struct Racer *pBike;             /* 0x1c4 */
    int nWeapon;                     /* 0x1c8 */
    DWORD dwWeaponGuard;             /* 0x1cc */
    DWORD dwHitGuard;                /* 0x1d0 */
    int nAttack;                     /* 0x1d4 */
    struct RacerSpec *pSpec;         /* 0x1d8 */
    struct RacerSpec *pOwnedSpec;    /* 0x1dc */
    struct RiderStats *pStats;       /* 0x1e0 */
    struct RiderStats *pOwnedStats;  /* 0x1e4 */
    BYTE bContactSeq;                /* 0x1e8 */
    BYTE bContactFrame;              /* 0x1e9 */
    BYTE abPad1EA[2];                /* 0x1ea */
    int nContactTile;                /* 0x1ec */
    DWORD dwContactTime;             /* 0x1f0 */
    int nPlaceRefresh;               /* 0x1f4 */
    int nFinishDistance;             /* 0x1f8 */
    int nPlace;                      /* 0x1fc */
    void (__fastcall *pfnSavedDraw)(BYTE *, void *); /* 0x200 */
    void (__fastcall *pfnSavedUpdate)(ENTITY_ARG);   /* 0x204 */
};

// An attitude table holds ATTITUDE_WORDS ints for each of ATTITUDE_BIKERS biker ids.
#define ATTITUDE_BIKERS 10
#define ATTITUDE_WORDS 3
// A pointer into aanAttitude reaches the same word of aanAttitudeGoal this many ints on.
#define ATTITUDE_TO_GOAL (ATTITUDE_BIKERS * ATTITUDE_WORDS)

// RACER_SPEC_BYTES (RACERSPEC.H) long.
// anAttitude and anAttitudeGoal hold a row of three ints for each biker. ATTITUDE_ROW moves a spec pointer
// by a byte offset of rows, so that [0..2] of either table name that biker's row.
#define ATTITUDE_ROW_BYTES 12
#define ATTITUDE_ROW(pSpec, nOffset) ((struct RacerSpec *)((BYTE *)(pSpec) + (nOffset)))
struct RacerSpec {
    int aanAttitude[ATTITUDE_BIKERS][ATTITUDE_WORDS];     /* 0x000, by bBikerId */
    int aanAttitudeGoal[ATTITUDE_BIKERS][ATTITUDE_WORDS]; /* 0x078 */
    int aanAttitudeDelta[5][ATTITUDE_WORDS];              /* 0x0f0 */
    int anAttitudeStep[ATTITUDE_WORDS];                   /* 0x12c */
    int anStateTicks[10];       /* 0x138 */
    int nState;                 /* 0x160 */
    BYTE bUnused164;            /* 0x164, cleared with each new state and at the start line, never read */
    signed char bBikerId;       /* 0x165 */
    BYTE abPad166[2];           /* 0x166 */
    struct Racer *pTarget;      /* 0x168 */
    struct Racer *pAhead;       /* 0x16c */
    struct Racer *pBehind;      /* 0x170 */
    int nTargetGrade;           /* 0x174 */
    int nAheadGrade;            /* 0x178 */
    int nBehindGrade;           /* 0x17c */
    ENTITY_ARG pObstacle;       /* 0x180 */
    int nUnused184;             /* 0x184 */
    int nBehaviorTicks;         /* 0x188 */
    signed char bLaneMode;      /* 0x18c */
    BYTE abPad18D[3];           /* 0x18d */
    int nRoadX;                 /* 0x190 */
    int nTargetLateral;         /* 0x194 */
    int nTargetForward;         /* 0x198 */
    int nTargetSpeed;           /* 0x19c */
    int nMinSpeed;              /* 0x1a0 */
    int nMaxSpeed;              /* 0x1a4 */
    int anMinSpeedByLevel[LEVEL_COUNT]; /* 0x1a8 */
    int anMaxSpeedByLevel[LEVEL_COUNT]; /* 0x1bc */
    signed char bKickOdds;      /* 0x1d0 */
    signed char bBackhandOdds;  /* 0x1d1 */
    BYTE abPad1D2[2];           /* 0x1d2 */
    int nAttackRange;           /* 0x1d4 */
    int nSnapLateral;           /* 0x1d8 */
    int nSnapForward;           /* 0x1dc */
    int nSnapSpeed;             /* 0x1e0 */
    int nSnapLateralSpeed;      /* 0x1e4 */
    int nSnapVerticalSpeed;     /* 0x1e8 */
    int nSnapRise;              /* 0x1ec */
    int nSnapPitch;             /* 0x1f0, restored into a remote racer's nPitch; nothing sets it, so it is 0 */
    int nSnapHeading;           /* 0x1f4 */
    int nSnapLean;              /* 0x1f8 */
    int nSnapTrackPos;          /* 0x1fc */
    int nSnapSegmentId;         /* 0x200 */
};

struct RiderStats {
    BYTE *pSprite;           /* 0x000 */
    BYTE bUnused04;          /* 0x004, 0 or 1 in the image table; never read */
    BYTE bBikeType;          /* 0x005 */
    BYTE abPad06[2];         /* 0x006 */
    int nHeight;             /* 0x008 */
    int nWeight;             /* 0x00c */
    DWORD dwFinishFrame;     /* 0x010 */
    BYTE bUnused14;          /* 0x014, 1 to 9 in the image table; never read */
    BYTE bUnused15;          /* 0x015, 8 to 255 in the image table; never read */
    BYTE abPad16[2];         /* 0x016 */
    int anWeaponByLevel[LEVEL_COUNT]; /* 0x018 */
    int nUnusedWeapon;       /* 0x02c, equal to anWeaponByLevel in all sixteen rows; never read */
    int nHitStrength;        /* 0x030 */
    int nHealthMax;          /* 0x034 */
    int nHealthCap;          /* 0x038 */
    int nHealth;             /* 0x03c */
};

#ifndef RR_RECORDS_RACERS_ONLY
struct TrafficVehicle {
    ENTITY_BASE_FIELDS
    ENTITY_BODY_FIELDS
    int nStoredZ;           /* 0x1c0 */
    int nCruiseSpeed;       /* 0x1c4 */
    BYTE bUnusedRandomA;    /* 0x1c8, a random byte drawn at spawn; never read */
    BYTE bUnusedRandomB;    /* 0x1c9, a random byte drawn at spawn; never read */
    BYTE bUnusedRandomC;    /* 0x1ca, a random byte drawn at spawn; never read */
    BYTE abPad1CB;          /* 0x1cb */
    DWORD dwDirection;      /* 0x1cc */
    int nZoneStartZ;        /* 0x1d0 */
    int nZoneEndZ;          /* 0x1d4 */
    BYTE bZoneKind;         /* 0x1d8 */
    BYTE bZoneLanes;        /* 0x1d9 */
    BYTE bZoneDensity;      /* 0x1da */
    BYTE bZoneVisible;      /* 0x1db */
    int nSteerLateral;      /* 0x1dc */
    int nSteerForward;      /* 0x1e0 */
    DWORD dwUnused1E4;      /* 0x1e4 */
    signed char bLane;      /* 0x1e8 */
    BYTE abPad1E9[3];       /* 0x1e9 */
    struct TrafficLight *pLight; /* 0x1ec */
    struct Entity *pLeader; /* 0x1f0 */
    BYTE bHit;              /* 0x1f4 */
    BYTE abPad1F5[3];       /* 0x1f5 */
    int nStallTimer;        /* 0x1f8 */
    BYTE bArtType;          /* 0x1fc */
    BYTE abPad1FD[3];       /* 0x1fd */
    int nSnapshotDue;       /* 0x200 */
    DWORD dwSnapshotRetry;  /* 0x204 */
    int nNetId;             /* 0x208 */
    int nNetAge;            /* 0x20c */
};

struct HazardActor {
    ENTITY_BASE_FIELDS
    ENTITY_BODY_FIELDS
    DWORD dwUnused1C0;        /* 0x1c0 */
    WORD wId;                 /* 0x1c4 */
    BYTE abPad1C6[2];         /* 0x1c6 */
    int nAnchorZ;             /* 0x1c8 */
    int nAnchorRise;          /* 0x1cc */
    int nAnchorHeight;        /* 0x1d0 */
    int nAnchorLane;          /* 0x1d4 */
    BYTE *pAnchorTile;        /* 0x1d8 */
    DWORD dwArt;              /* 0x1dc */
    BYTE bAnimReady;          /* 0x1e0 */
    BYTE abPad1E1[3];         /* 0x1e1 */
    int nKind;                /* 0x1e4 */
    int nState;               /* 0x1e8 */
    int nDirection;           /* 0x1ec */
    int nActorHeading;        /* 0x1f0 */
    int nWalkSpeed;           /* 0x1f4 */
    int nTriggerZ;            /* 0x1f8 */
    signed char bLane;        /* 0x1fc */
    BYTE bUnusedJustSpawned; /* 0x1fd, 1 from spawn until the first update of a standing actor; never read */
    BYTE abPad1FE[2];         /* 0x1fe */
    DWORD dwVoiceFrame;       /* 0x200 */
#if defined(_WIN64)
    DWORD dwAnimArt;        /* 0x204 */
#else
    DWORD dwUnused204;        /* 0x204 */
#endif
    void *apSequences[7];     /* 0x208 */
#if defined(_WIN64)
    AnimFrame abWalkFrames[6];   /* 0x224 */
    AnimFrame abStandFrames[1];   /* 0x29c */
    AnimFrame abShakeFrames[2];   /* 0x2b0 */
    AnimFrame abFallFrames[6];   /* 0x2d8 */
    AnimFrame abAttackFrames[2];  /* 0x350 */
    AnimFrame abRunFrames[6];    /* 0x378 */
    AnimFrame abFlagFrames[6]; ULONGLONG qwArtVersion;   /* 0x3f0 */
#else
    BYTE abWalkFrames[120];   /* 0x224 */
    BYTE abStandFrames[20];   /* 0x29c */
    BYTE abShakeFrames[40];   /* 0x2b0 */
    BYTE abFallFrames[120];   /* 0x2d8 */
    BYTE abAttackFrames[40];  /* 0x350 */
    BYTE abRunFrames[120];    /* 0x378 */
    BYTE abFlagFrames[120];   /* 0x3f0 */
#endif
};

struct TrafficLight {
    ENTITY_BASE_FIELDS
    struct TrafficLightSet *pSet; /* 0x0ec */
    int nPhase;         /* 0x0f0 */
    int nPhaseTime;     /* 0x0f4 */
    DWORD dwLightKind;  /* 0x0f8 */
    BYTE bSpan;         /* 0x0fc */
    BYTE abPadFD[3];    /* 0x0fd */
    int nNetDirty;      /* 0x100 */
    WORD wId;           /* 0x104 */
    BYTE abPad106[2];   /* 0x106 */
};

#define LIGHTS_PER_SET 4

struct TrafficLightSet {
    ENTITY_BASE_FIELDS
    struct TrafficLight *apLights[LIGHTS_PER_SET]; /* 0x0ec */
    int anPhaseFrames[3];  /* 0x0fc */
    int nStartZ;           /* 0x108 */
    int nEndZ;             /* 0x10c */
    BYTE bKind;            /* 0x110 */
    BYTE bLanes;           /* 0x111 */
    BYTE bDensity;         /* 0x112 */
    BYTE bVisible;         /* 0x113 */
};

#endif

#endif // RR_RECORDS_ENTITY_ONLY
#endif
