#include "../compat/fixed_math.h"
#include "../compat/widescreen_bridge.h"
#include "../compat/race_pause_bridge.h"
#include "../compat/race_resolution_bridge.h"
#include "../compat/odometer_bridge.h"
#include "../compat/opponents_bridge.h"
#include "../compat/native_120hz_bridge.h"
#include <windows.h>
// Declared ahead of HUDDRAW.H so cl 10 keeps retail's register order for the inset sums.
extern HPEN g_ahNeedlePenByRes[2];
#include "HUDDRAW.H"
#include "HUDSTATE.H"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern BYTE g_bHiRes, g_bOpponentList, g_bInset, g_bGamePaused, g_bRaceMessageIsPinned;
extern BYTE g_bKeyCommandsUnlocked, g_bHudDebugInfoEnabled;
extern signed char g_bMiniDash, g_bChatState, g_bOpponentListScroll;
extern int g_anNitroParams[6], g_nNearestRiderGap, g_nCountdownRemaining;
extern signed char g_abNetPaceCorrections[RACER_SLOT_COUNT];
extern HGDIOBJ g_pFontBadlocMedium, g_pFontGapArrow, g_pFontNewCourier, g_pFontChat, g_pFontBadlocSmall;
// The odometer format is DIALDRAW's pooled literal; declaring an array for it here changes RenderHUD's code.
extern char g_szIntFormat[], g_szHudRaceMessage[256], g_szChatLog[512], g_szChatDraftText[60];
extern char **g_pLocaleStrings;
extern BYTE g_bPlayerFinishOrder, g_bPlayerFinishPlace;
extern struct Rider *g_pNearestRider;
extern int g_anRacerNameLocaleIds[RACER_SLOT_COUNT], g_nNitroCharge;
void UpdateTachometerReading(void);
void UpdatePlaceReading(void);
char *GetPlayerDisplayName(void);
char *__fastcall FormatFraction(const char *pszFormat, int nValue, int nScale);
char IsMetricUnits(void);
void __fastcall GetSinCosForAngle(DWORD dwAngle, int *pSin, int *pCos);
// Named parameters retain the standings loop's register order with the period SDK.
void __fastcall DrawTextShadow(HDC hDc, const char *pszText, RECT *pRect, UINT nFormat, COLORREF color);

// These three enum declarations also retain cl 10's ordering of the inline
// needle results versus g_dwInsetX, and of the inset/chat test in RenderHUD.
enum {
    HUD_DASH_HIDDEN = 2,
    HUD_WHITE = 0xffffff,
    HUD_YELLOW = 0xffff
};
#define HUD_RED 0x10e7
#define HUD_GREEN 0x1ca328
#define HUD_PALE_BLUE 0xffaf93
#define HUD_DARK_GRAY 0x404040
#define HUD_NEEDLE_COLOR 0x81172
#define HUD_FINISHED 0x10
#define HUD_NITRO_ACTIVE 0x20
#define HUD_NAME_LIMIT 39
enum {
    HUD_MESSAGE_FORMAT = DT_CENTER | DT_WORDBREAK | DT_EXPANDTABS | DT_NOPREFIX | DT_PATH_ELLIPSIS,
    HUD_PANEL_FORMAT = DT_WORDBREAK | DT_EXPANDTABS | DT_NOPREFIX | DT_PATH_ELLIPSIS,
    HUD_MEASURE_FORMAT = DT_CALCRECT | DT_WORDBREAK | DT_EXPANDTABS | DT_NOPREFIX | DT_PATH_ELLIPSIS
};

// One placed HUD item: a DrawText format and rect, a gauge's vertical flag and
// origin, or a needle's pivot (left, top) and 16.16 radii (right, bottom).
typedef struct HudLayoutItem {
    UINT nFormat; // 0x00
    RECT rect; // 0x04
} HudLayoutItem;

typedef struct HudLayout {
    HudLayoutItem playerName; // 0x00
    HudLayoutItem opponentName; // 0x14
    HudLayoutItem opponentGap; // 0x28
    HudLayoutItem tachometer; // 0x3c
    HudLayoutItem speedometer; // 0x50, also the mini dash's numeric speed
    HudLayoutItem place; // 0x64
    HudLayoutItem odometer; // 0x78
    HudLayoutItem nitro; // 0x8c
    HudLayoutItem riderHealth; // 0xa0
    HudLayoutItem bikeHealth; // 0xb4
    HudLayoutItem opponentHealth; // 0xc8
} HudLayout;
STATIC_ASSERT(sizeof(HudLayout) == 0xdc, HudLayoutSize);

// One network standings row; bRacer is permuted by the sort, the other fields stay by slot.
typedef struct HudStanding {
    BYTE bRacer; // 0x00
    int nGap; // 0x04
    char *pszName; // 0x08
} HudStanding;
#if defined(_WIN64)
STATIC_ASSERT(sizeof(HudStanding) == 0x10 && offsetof(HudStanding, pszName) == 0x08, HudStandingSize);
#else
STATIC_ASSERT(sizeof(HudStanding) == 0x0c, HudStandingSize);
#endif

// ReadVideoSettings @ 0x00448b90 clamps this signed byte to 0..2; RenderHUD sizes the chat panel by it.
// GLOBAL: ROADRASH 0x00474f48
signed char g_bChatState = 2;

// Indexed by mini-dash mode plus twice the high-resolution flag.
// GLOBAL: ROADRASH 0x00474f50
HudLayout g_aHudLayout[4] = {
    {
        {0x8002, {0, 222, 86, 240}}, {0x8000, {236, 222, 320, 240}}, {0, {214, 195, 320, 240}},
        {0, {194, 220, 0x120000, 0x0c0000}}, {0, {124, 224, 0x160000, 0x120000}},
        {1, {10, 199, 320, 240}}, {2, {0, 225, 174, 240}}, {0, {137, 187, 0, 0}},
        {1, {66, 211, 0, 0}}, {0, {146, 190, 0, 0}}, {1, {228, 211, 0, 0}}
    },
    {
        {0x8002, {0, 202, 79, 240}}, {0x8000, {239, 202, 320, 240}}, {0, {286, 216, 320, 240}},
        {0, {0, 0, 0, 0}}, {2, {0, 218, 120, 240}},
        {1, {0, 202, 320, 240}}, {2, {0, 218, 212, 240}}, {0, {134, 232, 0, 0}},
        {0, {47, 220, 0, 0}}, {0, {143, 220, 0, 0}}, {0, {239, 220, 0, 0}}
    },
    {
        {0x8002, {0, 446, 168, 480}}, {0x8000, {472, 446, 640, 480}}, {0, {436, 394, 640, 480}},
        {0, {388, 441, 0x1c0000, 0x140000}}, {0, {250, 449, 0x2c0000, 0x1c0000}},
        {1, {16, 399, 640, 480}}, {2, {0, 452, 345, 480}}, {0, {271, 374, 0, 0}},
        {1, {134, 424, 0, 0}}, {0, {292, 380, 0, 0}}, {1, {456, 424, 0, 0}}
    },
    {
        {0x8002, {0, 404, 158, 480}}, {0x8000, {478, 404, 640, 480}}, {0, {570, 432, 640, 480}},
        {0, {0, 0, 0, 0}}, {2, {0, 436, 240, 480}},
        {1, {0, 404, 640, 480}}, {2, {0, 436, 424, 480}}, {0, {268, 464, 0, 0}},
        {0, {94, 440, 0, 0}}, {0, {286, 440, 0, 0}}, {0, {478, 440, 0, 0}}
    }
};
// GLOBAL: ROADRASH 0x004752c0
char g_szOpponentListSelfFormat[] = "        %s";
extern int g_nShadowOffset;

// UpdateRaceHUD @ 0x00446880 -- __cdecl; updates the five display groups before the full-dash tachometer.
// FUNCTION: ROADRASH 0x00446880
void UpdateRaceHUD(void)
{
    UpdatePlayerStatus();
    UpdateOpponentStatus();
    UpdateOdometerReading();
    UpdateNitroGauge();
    UpdateSpeedoReading();
    if (!g_bMiniDash) UpdateTachometerReading();
}

// UpdateTachometerReading @ 0x004468b0 -- __cdecl; full-dash needle from racer->nRpm, reached by a tail jump.
// The angle is adjusted once, not masked modulo 4096.
// FUNCTION: ROADRASH 0x004468b0
void UpdateTachometerReading(void)
{
    g_nTachoNeedleAngle = g_pPlayerRacer->nRpm / 44;
    g_nTachoNeedleAngle -= 1024;
    if (g_nTachoNeedleAngle < 0) g_nTachoNeedleAngle += 4096;
}

// UpdateSpeedoReading @ 0x004468e0 -- __cdecl; full-dash angle or mini-dash numeric speed.
// The speed is a sum of three signed shifts scaled in wrapping int arithmetic; VC4 folds the scales
// into retail's masks. A floating conversion changes negative values and the wrap-around.
// FUNCTION: ROADRASH 0x004468e0
void UpdateSpeedoReading(void)
{
    if (!g_bMiniDash) {
        g_nSpeedReading = ((g_pPlayerRacer->nSpeed >> 12) + (g_pPlayerRacer->nSpeed >> 7) +
                        (g_pPlayerRacer->nSpeed >> 9)) * 2048 / 200;
        g_nSpeedReading -= 1024;
        if (g_nSpeedReading < 0) g_nSpeedReading += 4096;
    } else {
        if (IsMetricUnits())
            g_nSpeedReading = ((g_pPlayerRacer->nSpeed >> 12) + (g_pPlayerRacer->nSpeed >> 7) +
                            (g_pPlayerRacer->nSpeed >> 9)) * 16 / 10;
        else
            g_nSpeedReading = (g_pPlayerRacer->nSpeed >> 12) + (g_pPlayerRacer->nSpeed >> 7) +
                           (g_pPlayerRacer->nSpeed >> 9);
        if (g_nSpeedReading < 0) g_nSpeedReading = 0;
        g_HudGaugeState.nSpeedoReading2 = (g_pPlayerRacer->nVelForward >> 12) + (g_pPlayerRacer->nVelForward >> 7) +
                       (g_pPlayerRacer->nVelForward >> 9);
    }
}

// UpdateNitroGauge @ 0x004469d0 -- __cdecl; steps the gauge blink while the charge is low and nitro is off.
// Division by 256 rounds toward zero, and the byte counter may wrap before its upper-bound test.
// FUNCTION: ROADRASH 0x004469d0
void UpdateNitroGauge(void)
{
    if (rr95_native120_drawing()) return; if (g_anNitroParams[4] > 0) {
        if (g_nNitroCharge / 256 < g_anNitroParams[2] && !(g_pPlayerRacer->bFlags & HUD_NITRO_ACTIVE)) {
            ++g_HudGaugeState.bNitroGauge;
            if (g_anNitroParams[3] < (int)g_HudGaugeState.bNitroGauge) g_HudGaugeState.bNitroGauge = 0;
        } else g_HudGaugeState.bNitroGauge = (BYTE)g_anNitroParams[3];
    }
}

// UpdateOdometerReading @ 0x00446a40 -- __cdecl; derives a byte indicator from racer->nDrawZ.
// FUNCTION: ROADRASH 0x00446a40
void UpdateOdometerReading(void)
{
    if (IsMetricUnits()) g_HudGaugeState.bOdometer = (BYTE)(((g_pPlayerRacer->nDrawZ >> 5) - 400) / 165);
    else g_HudGaugeState.bOdometer = (BYTE)(((g_pPlayerRacer->nDrawZ >> 8) - 50) / 33); rr95_distance_record(g_pPlayerRacer->nDrawZ, IsMetricUnits());
}

// UpdatePlayerStatus @ 0x00446a80 -- __cdecl; both health bars and the name, then the finish-position tail jump.
// FUNCTION: ROADRASH 0x00446a80
void UpdatePlayerStatus(void)
{
    CalculateRiderHealthBar();
    CalculateBikeHealthBar();
    CopyHudPlayerName();
    UpdatePlaceReading();
}

// UpdatePlaceReading @ 0x00446aa0 -- __cdecl; publishes place+1 once finished, else the live position byte.
// FUNCTION: ROADRASH 0x00446aa0
void UpdatePlaceReading(void)
{
    if (g_pPlayerRacer->pRider->bFlags & HUD_FINISHED) {
        g_bPlayerFinishPlace = g_bPlayerFinishOrder + 1;
        g_HudGaugeState.bPlace = g_bPlayerFinishOrder + 1;
    } else g_HudGaugeState.bPlace = *(BYTE *)&g_pPlayerRacer->pRider->nPlace;
}

// CopyHudPlayerName @ 0x00446ae0 -- __cdecl; copies at most 39 bytes and leaves byte 39 untouched.
// FUNCTION: ROADRASH 0x00446ae0
void CopyHudPlayerName(void)
{
    strncpy(g_szLocalPlayerName, GetHudPlayerName(), HUD_NAME_LIMIT);
}

// CalculateRiderHealthBar @ 0x00446b00 -- __cdecl; nonzero health maps to a wrapped byte, without clamping.
// A maximum of one retains the retail divide-by-zero behavior.
// FUNCTION: ROADRASH 0x00446b00
void CalculateRiderHealthBar(void)
{
    struct RiderStats *pStats = g_pPlayerRacer->pRider->pStats;
    int nHealth = pStats->nHealth;

    if (nHealth) g_HudGaugeState.bRiderHealthBar = (BYTE)(((nHealth * 2 - 2) * 15) / (pStats->nHealthMax - 1)) + 1;
    else g_HudGaugeState.bRiderHealthBar = 0;
}

// CalculateBikeHealthBar @ 0x00446b40 -- __cdecl; mirrors the rider scale over the bike's
// nBikeHealth and nBikeHealthMax.
// FUNCTION: ROADRASH 0x00446b40
void CalculateBikeHealthBar(void)
{
    if (g_pPlayerRacer->nBikeHealth)
        g_HudGaugeState.bBikeHealthBarLen = (BYTE)(((g_pPlayerRacer->nBikeHealth * 2 - 2) * 15) /
                              (g_pPlayerRacer->nBikeHealthMax - 1)) + 1;
    else g_HudGaugeState.bBikeHealthBarLen = 0;
}

// UpdateOpponentStatus @ 0x00446b80 -- __cdecl.
// FUNCTION: ROADRASH 0x00446b80
void UpdateOpponentStatus(void)
{
    struct Rider *pRider = g_pNearestRider;
    char *pszName;
    int nHealth;

    if (pRider) {
        pszName = LookupRacerName(pRider);
        strncpy(g_szRivalName, pszName, HUD_NAME_LIMIT);
        nHealth = pRider->pStats->nHealth;
        if (nHealth) g_HudGaugeState.bOpponentHealthBar = (BYTE)(((nHealth * 2 - 2) * 15) /
                                        (pRider->pStats->nHealthMax - 1)) + 1;
        else g_HudGaugeState.bOpponentHealthBar = 0;
    } else {
        g_szRivalName[0] = 0;
        g_HudGaugeState.bOpponentHealthBar = 0;
    }
}

// LookupRacerName @ 0x00446bf0 -- __fastcall(ECX = rider); remote bike slots use the network-name table.
// FUNCTION: ROADRASH 0x00446bf0
char *__fastcall LookupRacerName(struct Rider *pRider)
{
    struct Racer *pBike = pRider->pBike;

    if (RACER_IS_REMOTE(pBike)) return GetRacerName(pBike->bSlot);
    return rr95_opponents_dash_name(pRider, g_pLocaleStrings[g_anRacerNameLocaleIds[pRider->pSpec->bBikerId]]);
}

// Retail inlines this assembly at both needle sites: the high dword of a signed 32 by 32 product.
#pragma warning(disable:4035)
#pragma warning(default:4035)

// RenderHUD @ 0x00446c30 -- __cdecl, AL = 1; dashboard gauges by BltFast, then text and needles by GDI.
// Every text rect lives in the shared layout table: it is offset by the inset plus the shadow,
// DrawTextShadow takes the shadow back, and the inset is removed after the draw. The opponent gap
// is printed through the first FormatFraction pointer, which shares the second call's buffer.
// Network races add the standings panel, the chat log and the chat line being typed.
// FUNCTION: ROADRASH 0x00446c30
BYTE RenderHUD(void)
{
    HudLayout *pLayout;
    HDC hDc;
    HGDIOBJ hOldFont, hOldPen;
    char *pszFraction, *pszArrow;
    COLORREF dwGapColor, dwBackColor, dwTextColor;
    // nLength before nHeight keeps the chat-rectangle subtraction in retail order.
    int nArrowY, nSin, nCos, nPen, j, nFirst, nLength, nRacer, nDistance, nHeight, nPlayer, nLast, i;
    BYTE bCompact, bChat;
    RECT arrowRect, messageRect, textRect, measureRect;
    HudStanding standings[NETWORK_CLIENT_COUNT];
    char szText[40], szLine[80];

    if (g_dwRaceLoopActive) {
        pLayout = &g_aHudLayout[g_bMiniDash + g_bHiRes * 2];
        RestoreLostSurface(g_pBackBufferDDSurface);
        if (g_bMiniDash != HUD_DASH_HIDDEN) {
            DrawHudElement(g_HudGaugeState.bRiderHealthBar, pLayout->riderHealth.rect.left, pLayout->riderHealth.rect.top,
                           (char)pLayout->riderHealth.nFormat);
            DrawHudElement(g_HudGaugeState.bBikeHealthBarLen, pLayout->bikeHealth.rect.left, pLayout->bikeHealth.rect.top,
                           (char)pLayout->bikeHealth.nFormat);
            if (!g_bMiniDash || g_szRivalName[0])
                DrawHudElement(g_HudGaugeState.bOpponentHealthBar, pLayout->opponentHealth.rect.left,
                               pLayout->opponentHealth.rect.top, (char)pLayout->opponentHealth.nFormat);
            if (!g_bMiniDash) RenderHudOverlay();
            if (g_anNitroParams[4] > 0)
                DrawHudBar(g_HudGaugeState.bNitroGauge, pLayout->nitro.rect.left, pLayout->nitro.rect.top);
        }
        if (!IDirectDrawSurface_GetDC(g_pBackBufferDDSurface, &hDc)) {
            rr95_race_hud_dc(hDc); g_nShadowOffset = g_bHiRes + 1;
            SetBkColor(hDc, 0);
            SetTextColor(hDc, HUD_WHITE);
            hOldFont = SelectObject(hDc, g_pFontBadlocSmall);
            SetBkMode(hDc, TRANSPARENT);
            if (g_bMiniDash != HUD_DASH_HIDDEN) {
                pszFraction = FormatFraction("%02d%c%d", rr95_distance_shown(rr95_distance_ridden(), g_pPlayerRacer->pRider->nFinishDistance, IsMetricUnits()), 10);
                OffsetRect(&pLayout->odometer.rect, g_dwInsetX + g_nShadowOffset,
                           g_dwInsetY + g_nShadowOffset);
                DrawTextShadow(hDc, pszFraction, &pLayout->odometer.rect,
                               pLayout->odometer.nFormat, HUD_WHITE);
                OffsetRect(&pLayout->odometer.rect, -g_dwInsetX, -g_dwInsetY);
                sprintf(szText, g_szIntFormat, g_HudGaugeState.bPlace);
                OffsetRect(&pLayout->place.rect, g_dwInsetX + g_nShadowOffset,
                           g_dwInsetY + g_nShadowOffset);
                DrawTextShadow(hDc, szText, &pLayout->place.rect, pLayout->place.nFormat, HUD_WHITE);
                OffsetRect(&pLayout->place.rect, -g_dwInsetX, -g_dwInsetY);
                OffsetRect(&pLayout->playerName.rect, g_dwInsetX + g_nShadowOffset,
                           g_dwInsetY + g_nShadowOffset);
                DrawTextShadow(hDc, g_szLocalPlayerName, &pLayout->playerName.rect, pLayout->playerName.nFormat,
                               g_bKeyCommandsUnlocked ? HUD_YELLOW : HUD_WHITE);
                OffsetRect(&pLayout->playerName.rect, -g_dwInsetX, -g_dwInsetY);
                if (g_szRivalName[0]) {
                    arrowRect = pLayout->opponentGap.rect;
                    OffsetRect(&pLayout->opponentName.rect, g_dwInsetX + g_nShadowOffset,
                               g_dwInsetY + g_nShadowOffset);
                    DrawTextShadow(hDc, g_szRivalName, &pLayout->opponentName.rect,
                                   pLayout->opponentName.nFormat, HUD_WHITE);
                    OffsetRect(&pLayout->opponentName.rect, -g_dwInsetX, -g_dwInsetY);
                    FormatFraction("%d%c%03d",
                                   (abs(g_nNearestRiderGap) * 1000 >> 4) / (IsMetricUnits() ? 3279 : 5280), 1000);
                    SelectObject(hDc, g_pFontGapArrow);
                    // Symbol-font gap arrows, drawn in white: 0xea for a positive gap, 0xe9 otherwise.
                    if (g_nNearestRiderGap > 0) {
                        dwGapColor = HUD_GREEN;
                        // STRING: ROADRASH 0x0047531c
                        pszArrow = "\xea";
                        nArrowY = g_bHiRes ? 11 : 5;
                    } else {
                        dwGapColor = HUD_RED;
                        // STRING: ROADRASH 0x00475318
                        pszArrow = "\xe9";
                        nArrowY = g_bHiRes ? 9 : 3;
                    }
                    OffsetRect(&arrowRect, g_dwInsetX - (g_bHiRes ? 12 : 9), g_dwInsetY + nArrowY);
                    DrawTextShadow(hDc, pszArrow, &arrowRect, 0, HUD_WHITE);
                    SelectObject(hDc, g_pFontBadlocSmall);
                    OffsetRect(&pLayout->opponentGap.rect, g_dwInsetX + g_nShadowOffset,
                               g_dwInsetY + g_nShadowOffset);
                    DrawTextShadow(hDc, pszFraction, &pLayout->opponentGap.rect, pLayout->opponentGap.nFormat,
                                   dwGapColor);
                    OffsetRect(&pLayout->opponentGap.rect, -g_dwInsetX, -g_dwInsetY);
                }
                if (g_bMiniDash) {
                    if (g_bHudDebugInfoEnabled) sprintf(szText, "%d:%d", g_nSpeedReading, g_HudGaugeState.nSpeedoReading2);
                    else sprintf(szText, g_szIntFormat, g_nSpeedReading);
                    OffsetRect(&pLayout->speedometer.rect, g_dwInsetX + g_nShadowOffset,
                               g_dwInsetY + g_nShadowOffset);
                    DrawTextShadow(hDc, szText, &pLayout->speedometer.rect, pLayout->speedometer.nFormat,
                                   HUD_WHITE);
                    OffsetRect(&pLayout->speedometer.rect, -g_dwInsetX, -g_dwInsetY);
                } else {
                    nPen = g_bHiRes;
                    if (!g_ahNeedlePenByRes[nPen])
                        g_ahNeedlePenByRes[nPen] = CreatePen(PS_SOLID, nPen + 2, HUD_NEEDLE_COLOR);
                    hOldPen = SelectObject(hDc, g_ahNeedlePenByRes[g_bHiRes]);
                    GetSinCosForAngle(g_nSpeedReading, &nSin, &nCos);
                    MoveToEx(hDc, pLayout->speedometer.rect.left + g_dwInsetX,
                             pLayout->speedometer.rect.top + g_dwInsetY, NULL);
                    LineTo(hDc, pLayout->speedometer.rect.left + g_dwInsetX +
                                    MulHigh(nSin, pLayout->speedometer.rect.right),
                           pLayout->speedometer.rect.top -
                               MulHigh(nCos, pLayout->speedometer.rect.bottom) + g_dwInsetY);
                    GetSinCosForAngle(g_nTachoNeedleAngle, &nSin, &nCos);
                    MoveToEx(hDc, pLayout->tachometer.rect.left + g_dwInsetX,
                             pLayout->tachometer.rect.top + g_dwInsetY, NULL);
                    LineTo(hDc, pLayout->tachometer.rect.left +
                                    MulHigh(nSin, pLayout->tachometer.rect.right) + g_dwInsetX,
                           pLayout->tachometer.rect.top -
                               MulHigh(nCos, pLayout->tachometer.rect.bottom) + g_dwInsetY);
                    SelectObject(hDc, hOldPen);
                }
            }
            if (g_bGamePaused || g_nCountdownRemaining || g_bRaceMessageIsPinned) {
                messageRect.top = g_dwInsetY;
                messageRect.right = rr95_race_native_px(g_dwScreenWidth);
                messageRect.left = 0;
                messageRect.bottom = g_dwInsetY + rr95_race_native_px(g_dwScreenHeight);
                if (!g_bGamePaused && !g_bRaceMessageIsPinned) {
                    SelectObject(hDc, g_pFontBadlocMedium);
                    sprintf(g_szHudRaceMessage, g_szIntFormat, g_nCountdownRemaining / 60 + 1);
                }
                if (g_dwInsetX && !rr95_wide_active()) messageRect.right = 640;
                messageRect.top += 0x78 >> (1 - g_bHiRes);
                if (!rr95_race_pause_draw(hDc, &messageRect, HUD_MESSAGE_FORMAT, HUD_WHITE)) DrawTextShadow(hDc, g_szHudRaceMessage, &messageRect, HUD_MESSAGE_FORMAT, HUD_WHITE);
            }
            if (g_bHasJoinedNetwork | g_bIsNetworkHost) {
                bChat = g_bChatState;
                dwBackColor = HUD_PALE_BLUE;
                dwTextColor = 0;
                bCompact = !g_bHiRes && !g_bInset;
                if (g_bInset | g_bOpponentList) {
                    nLast = GetNetworkClientCount() - 1;
                    standings[0].nGap = 0;
                    standings[0].bRacer = 0;
                    for (i = 1; i < NETWORK_CLIENT_COUNT; i++) {
                        standings[i].bRacer = (BYTE)i;
                        if (g_apRacers.apBikes[i] && RACER_IS_REMOTE(g_apRacers.apBikes[i])) {
                            standings[i].nGap = g_pPlayerRacer->pRider->nFinishDistance -
                                                g_apRacers.apBikes[i]->pRider->nFinishDistance;
                            standings[i].pszName = GetRacerName(g_apRacers.apBikes[i]->bSlot);
                        }
                    }
                    for (i = 0; i <= nLast; i++)
                        for (j = 0; j <= nLast; j++)
                            if (standings[standings[i].bRacer].nGap > standings[standings[j].bRacer].nGap) {
                                standings[i].bRacer ^= standings[j].bRacer;
                                standings[j].bRacer ^= standings[i].bRacer;
                                standings[i].bRacer ^= standings[j].bRacer;
                            }
                    textRect.left = 0;
                    textRect.top = 0;
                    textRect.right = 320;
                    textRect.bottom = 60;
                    if (g_bInset) {
                        FillRect(hDc, &textRect, GetStockObject(BLACK_BRUSH));
                        SetBkColor(hDc, 0);
                    } else SetBkColor(hDc, HUD_PALE_BLUE);
                    SetBkMode(hDc, OPAQUE);
                    SelectObject(hDc, g_pFontNewCourier);
                    if (nLast < 4) nFirst = 0;
                    else if (!g_bOpponentListScroll) {
                        for (i = 0; i <= nLast; i++)
                            if (!standings[i].bRacer) nPlayer = i;
                        if (nPlayer < 3) {
                            nFirst = 0;
                            nLast = 3;
                        } else if (nLast == nPlayer) nFirst = nLast - 3;
                        else {
                            nFirst = nPlayer - 2;
                            nLast = nPlayer + 1;
                        }
                    } else if (g_bOpponentListScroll == 1) nFirst = nLast - 3;
                    else {
                        nFirst = 0;
                        nLast = 3;
                    }
                    for (i = nFirst; i <= nLast; i++) {
                        nRacer = standings[i].bRacer;
                        if (nRacer) {
                            nDistance = (standings[nRacer].nGap * 1000 >> 4) /
                                        (IsMetricUnits() ? 3279 : 5280);
                            if (nDistance >= 0) {
                                if (g_bHudDebugInfoEnabled)
                                    sprintf(szLine, " +%s %3dK %d %d",
                                            FormatFraction("%d%c%03d", nDistance, 1000),
                                            g_abNetPaceCorrections[nRacer],
                                            g_apRacers.apBikes[nRacer]->nZ,
                                            g_apRacers.apBikes[nRacer]->pRider->nFinishDistance);
                                else
                                    sprintf(szLine, " +%s %s",
                                            FormatFraction("%d%c%03d", nDistance, 1000),
                                            standings[nRacer].pszName);
                            } else if (g_bHudDebugInfoEnabled)
                                sprintf(szLine, " -%s %3dK %d %d", FormatFraction("%d%c%03d", -nDistance, 1000),
                                        g_abNetPaceCorrections[nRacer],
                                        g_apRacers.apBikes[nRacer]->nZ,
                                        g_apRacers.apBikes[nRacer]->pRider->nFinishDistance);
                            else
                                sprintf(szLine, " -%s %s", FormatFraction("%d%c%03d", -nDistance, 1000),
                                        standings[nRacer].pszName);
                            if (IsNetworkClientRacing(g_apRacers.apBikes[nRacer]->bSlot))
                                SetTextColor(hDc, g_bInset ? HUD_PALE_BLUE : 0);
                            else SetTextColor(hDc, HUD_GREEN);
                        } else {
                            if (g_bHudDebugInfoEnabled)
                                sprintf(szLine, "        %3dK %d %d", g_abNetPaceCorrections[0],
                                        g_pPlayerRacer->nZ,
                                        g_pPlayerRacer->pRider->nFinishDistance);
                            else sprintf(szLine, g_szOpponentListSelfFormat, GetPlayerDisplayName());
                            SetTextColor(hDc, HUD_RED);
                        }
                        DrawText(hDc, szLine, -1, &textRect, HUD_PANEL_FORMAT);
                        textRect.top += bCompact ? 11 : 15;
                    }
                    if (bCompact) bChat = 0;
                }
                if (g_bInset | bChat) {
                    nLength = strlen(g_szChatLog) - 1;
                    if (g_bInset) {
                        textRect.top = 376;
                        textRect.right = 640;
                        textRect.bottom = 480;
                        g_nShadowOffset = 2;
                        textRect.left = 0;
                        dwBackColor = 0;
                        dwTextColor = HUD_YELLOW;
                        FillRect(hDc, &textRect, GetStockObject(BLACK_BRUSH));
                        textRect.bottom -= 15;
                    } else if (g_bHiRes) {
                        textRect.left = rr95_race_native_px(g_dwScreenWidth) / 2;
                        textRect.top = g_bHiRes - 1;
                        textRect.right = rr95_race_native_px(g_dwScreenWidth);
                        textRect.bottom = g_bChatState == 2 ? 92 : 47;
                    } else {
                        textRect.left = 0;
                        textRect.top = 0;
                        textRect.right = rr95_race_native_px(g_dwScreenWidth);
                        textRect.bottom = g_bChatState == 2 ? 41 : 21;
                    }
                    SetBkMode(hDc, OPAQUE);
                    SetBkColor(hDc, dwBackColor);
                    SelectObject(hDc, g_pFontChat);
                    SetTextColor(hDc, dwTextColor);
                    textRect.left += 4;
                    measureRect = textRect;
                    nHeight = DrawText(hDc, g_szChatLog, nLength, &measureRect, HUD_MEASURE_FORMAT);
                    if (nHeight > textRect.bottom)
                        textRect.top += textRect.bottom - g_nShadowOffset - nHeight;
                    DrawText(hDc, g_szChatLog, nLength, &textRect, HUD_PANEL_FORMAT);
                }
                if (g_szChatDraftText[0]) {
                    SetBkMode(hDc, OPAQUE);
                    SetBkColor(hDc, HUD_DARK_GRAY);
                    SelectObject(hDc, g_pFontChat);
                    SetTextColor(hDc, HUD_PALE_BLUE);
                    if (g_bInset) {
                        textRect.top = 465;
                        textRect.left = 0;
                        textRect.right = 640;
                        textRect.bottom = 480;
                    } else if (g_bHiRes) {
                        if (g_bChatState == 2) textRect.top = 90;
                        else textRect.top = g_bChatState == 1 ? 45 : 0;
                        textRect.left = rr95_race_native_px(g_dwScreenWidth) / 2;
                        textRect.right = rr95_race_native_px(g_dwScreenWidth);
                        textRect.bottom = textRect.top + 15;
                    } else {
                        if (g_bChatState == 2) textRect.top = 40;
                        else textRect.top = g_bChatState == 1 ? 20 : 0;
                        textRect.left = 0;
                        textRect.right = rr95_race_native_px(g_dwScreenWidth);
                        textRect.bottom = textRect.top + 11;
                    }
                    FillRect(hDc, &textRect, GetStockObject(DKGRAY_BRUSH));
                    textRect.left += g_nShadowOffset * 2;
                    textRect.right -= g_nShadowOffset * 2;
                    DrawText(hDc, g_szChatDraftText, -1, &textRect, HUD_PANEL_FORMAT);
                }
            }
            SelectObject(hDc, hOldFont);
            IDirectDrawSurface_ReleaseDC(g_pBackBufferDDSurface, hDc);
        }
    }
    return 1;
}

// DrawTextShadow @ 0x00447b20 -- __fastcall(ECX = DC, EDX = text), stack = rect, format, color, RET 12.
// Draws black at the rect, then moves the rect up and left by the shadow offset and draws in color.
// FUNCTION: ROADRASH 0x00447b20
void __fastcall DrawTextShadow(HDC hDc, const char *pszText, RECT *pRect, UINT nFormat, COLORREF dwColor)
{
    SetTextColor(hDc, 0);
    DrawText(hDc, pszText, -1, pRect, nFormat);
    OffsetRect(pRect, -g_nShadowOffset, -g_nShadowOffset);
    SetTextColor(hDc, dwColor);
    DrawText(hDc, pszText, -1, pRect, nFormat);
}
