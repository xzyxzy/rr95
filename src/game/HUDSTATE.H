#ifndef HUDSTATE_H
#define HUDSTATE_H

#include "RACEWIRE.H"

extern char g_szLocalPlayerName[40], g_szRivalName[40];
extern int g_nTachoNeedleAngle, g_nSpeedReading;
// Retail packs the gauge bytes one after another, so they share one record.
struct HudGauges {
    int nSpeedoReading2;
    BYTE bPlace, bOdometer, bNitroGauge, bRiderHealthBar, bBikeHealthBarLen, bOpponentHealthBar;
    BYTE abUnused0a[6];
};
extern struct HudGauges g_HudGaugeState;
char *GetHudPlayerName(void);
char *__fastcall GetRacerName(int nClient);
void UpdateSpeedoReading(void);
void UpdateNitroGauge(void);
void UpdateOdometerReading(void);
void UpdatePlayerStatus(void);
void CopyHudPlayerName(void);
void CalculateRiderHealthBar(void);
void CalculateBikeHealthBar(void);
void UpdateOpponentStatus(void);
char *__fastcall LookupRacerName(struct Rider *pRider);

#endif
