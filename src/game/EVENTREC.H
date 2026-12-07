#ifndef RR_EVENTREC_H
#define RR_EVENTREC_H

// One RSEC event: a type over an inclusive tile range and three bytes the type gives a meaning.
// Types 0 to 2, a light set: bParam0 the cross street's lanes, bParam1 a traffic setting, bParam2
// nonzero when the lights show. 3, a tunnel: bParam0 its art, a MAF bank (bits 6 and 7) and entry
// (bits 0 to 5) of table 3. 4, a railed section: bParam0 the rail sprite, packed the same way in
// table 6, bParam1 the inset, bParam2 the sides (bits 0 and 1) and the height. 5: bParam1 a traffic
// setting. 6, the finish: bParam0 the one-based level it ends.
struct EventRecord {
    int nStart;      /* 0x000 */
    int nEnd;        /* 0x004 */
    BYTE bType;      /* 0x008 */
    BYTE bParam0;    /* 0x009 */
    BYTE bParam1;    /* 0x00a */
    BYTE bParam2;    /* 0x00b */
};

#endif
