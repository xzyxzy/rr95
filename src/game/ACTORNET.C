#include "ACTORNET.H"
#include "RECORDS.H"

// FindEntityByShortId @ 0x00441660 -- __fastcall(CX = roadside id, EDX = output pointer).
// Unlike the light lookup, retail assumes that the first link is at least the tail sentinel.
// FUNCTION: ROADRASH 0x00441660
int __fastcall FindEntityByShortId(short nId, BYTE **ppEntity)
{
    struct HazardActor *pEntity = (struct HazardActor *)g_pEntityList->pHead->pNext;
    DWORD dwMask = ACTOR_ROADSIDE;

    while (pEntity->pNext) {
        if ((pEntity->dwKind & dwMask) && (short)pEntity->wId == nId) {
            *ppEntity = (BYTE *)pEntity;
            return 0;
        }
        pEntity = (struct HazardActor *)pEntity->pNext;
    }
    return 1;
}

// ApplyHazardPacket @ 0x004416a0 -- __fastcall(ECX = tag-8 record).
// The id shares its word with a low-nibble direction; the final velocity word is signed.
// FUNCTION: ROADRASH 0x004416a0
void __fastcall ApplyHazardPacket(const struct HazardReplicationPacket *pRecord)
{
    struct HazardActor *pEntity;

    if (!FindEntityByShortId(pRecord->wId, (BYTE **)&pEntity)) {
        pEntity->nLane = pRecord->nLane;
        pEntity->nZ = pRecord->nPosition;
        pEntity->nKind = pRecord->bKind;
        pEntity->nState = pRecord->bState;
        pEntity->nTriggerZ = pRecord->nTriggerZ;
        pEntity->nDirection = pRecord->wDirection;
        pEntity->nSpeed = pRecord->nSpeed;
    }
}
