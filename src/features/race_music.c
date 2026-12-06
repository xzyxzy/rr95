#include "race_music.h"
#include "ps1_music.h"
#include "hq_music.h"
#include "skip_music_silence.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>

typedef struct Chunk Chunk;
typedef struct RmSample RmSample;
typedef struct RmEnvPoint RmEnvPoint;
typedef struct RmEnv RmEnv;
typedef struct RmProgram RmProgram;
typedef struct RmEvent RmEvent;
typedef struct RmVoice RmVoice;
enum { kOutRate = RR_RACE_AUDIO_RATE };

enum { kSamplesPerTick = 184 };

enum { kAttackSamples = 88 };
enum { kReleaseSamples = 1323 };
enum { kCutSamples = 176 };

enum { kEnvSlewMax = 2048 };

#define kMasterGain (0.40f)

enum { kMaxVoices = 16 };
enum { kMaxSamples = 32 };
enum { kMaxPrograms = 16 };
enum { kMaxProgSamples = 8 };
enum { kMaxEnvPoints = 16 };
enum { kMixBlock = 512 };

#define kNoCut (0xFFFFFFFFu)

static uint16_t RdBE16(const uint8_t* p) {
    return (uint16_t)(((uint16_t)(p[0]) << 8) | p[1]);
}

static uint32_t RdBE32(const uint8_t* p) {
    return ((uint32_t)(p[0]) << 24) | ((uint32_t)(p[1]) << 16) |
           ((uint32_t)(p[2]) << 8) | (uint32_t)(p[3]);
}

static int32_t RdBE32s(const uint8_t* p) {
    return (int32_t)(RdBE32(p));
}

static uint32_t Tag(const char* s) {
    return ((uint32_t)((uint8_t)(s[0])) << 24) |
           ((uint32_t)((uint8_t)(s[1])) << 16) |
           ((uint32_t)((uint8_t)(s[2])) << 8) |
           (uint32_t)((uint8_t)(s[3]));
}

static double RdExtended(const uint8_t* p) {
    const int32_t nExp = (int32_t)(RdBE16(p) & 0x7FFF);
    uint64_t qwMant = 0;
    for (int i = 0; i < 8; ++i) {
        qwMant = (qwMant << 8) | p[2 + i];
    }
    if (nExp == 0 && qwMant == 0) {
        return 0.0;
    }
    const double flValue = ldexp((double)(qwMant), nExp - 16383 - 63);
    return (RdBE16(p) & 0x8000) ? -flValue : flValue;
}

struct Chunk {
    uint32_t       dwId;
    uint32_t       dwSub;
    const uint8_t* pBody;
    uint32_t       cbBody;
};

static bool IsGroup(uint32_t dwId) {
    return dwId == Tag("FORM") || dwId == Tag("LIST") ||
           dwId == Tag("CAT ") || dwId == Tag("PROP");
}

static bool NextChunk(const uint8_t** pCursor, const uint8_t* pEnd, Chunk* pOut) {
    const uint8_t* p = *pCursor;
    size_t remaining = (size_t)(pEnd - p);
    if (remaining < 8) return false;
    const uint32_t dwId = RdBE32(p);
    const uint32_t cbSize = RdBE32(p + 4);
    if (cbSize > remaining - 8) return false;
    size_t padded = (size_t)cbSize + (cbSize & 1u);
    if (padded > remaining - 8 || (IsGroup(dwId) && cbSize < 4)) return false;
    pOut->dwId = dwId;
    if (IsGroup(dwId) && cbSize >= 4) {
        pOut->dwSub = RdBE32(p + 8);
        pOut->pBody = p + 12;
        pOut->cbBody = cbSize - 4;
    } else {
        pOut->dwSub = 0;
        pOut->pBody = p + 8;
        pOut->cbBody = cbSize;
    }
    const uint32_t cbAdvance = cbSize + (cbSize & 1);
    *pCursor = p + 8 + cbAdvance;
    return true;
}

/* Validate the complete IFF tree before parsing, including ignored DSP chunks.
 * Compare lengths before pointer arithmetic and cap recursion/allocations. */
static bool valid_chunks(const uint8_t *p, const uint8_t *end, unsigned depth)
{
    if (depth > 16) return false;
    while (p < end) {
        Chunk chunk;
        if (!NextChunk(&p, end, &chunk)) return false;
        if (IsGroup(chunk.dwId) && !valid_chunks(chunk.pBody, chunk.pBody + chunk.cbBody, depth + 1))
            return false;
    }
    return p == end;
}

struct RmSample {
    const int16_t* pPcm;
    int32_t        nFrames;
    double         flRate;
    int32_t        nBase;
    int32_t        nDetune;
    int32_t        nLow;
    int32_t        nHigh;
    int32_t        nLoopStart;
    int32_t        nLoopEnd;
    bool           bLooped;
};

struct RmEnvPoint {
    double flTime;
    float  flLevel;
};

struct RmEnv {
    RmEnvPoint pts[kMaxEnvPoints];
    int32_t    nCount;
    int32_t    nSustain;
    int32_t    nJump;
    double     flRelease;
    bool       bValid;
};

struct RmProgram {
    int32_t nSamples[kMaxProgSamples];
    int32_t nSampleCount;
    RmEnv   env;
};

struct RmEvent {
    uint32_t dwTick;
    uint32_t order;
    uint32_t dwDurTicks;
    uint32_t dwCutTick;
    uint8_t  bChan;
    uint8_t  bNote;
    uint8_t  bVel;
    int16_t  nSample;
};

struct RmVoice {
    const RmSample* pSample;
    const RmEnv*    pEnv;
    uint64_t        qwStep;
    int32_t         nAge;
    int32_t         nTotal;
    int32_t         nOwnTotal;
    float           flGain;
    int32_t         nAttack;
    int32_t         nOwnFade;
    int32_t         nClipFade;
    int32_t         nOff;
    float           flHeld;
    bool            bActive;
};

struct RR3DOSong {
    int16_t*  pPcmPool;
    RmSample  samples[kMaxSamples];
    int32_t   nSampleCount;
    RmProgram programs[kMaxPrograms];
    int32_t   nProgramCount;
    RmEvent*  pEvents;
    int32_t   nEventCount;
    uint32_t  dwLoopTicks;
    int32_t   nSamplesPerTick;
    int32_t   nLoopSamples;

    int64_t   qwCursor;
    int32_t   nEventIdx;
    RmVoice   voices[kMaxVoices];
};

static int32_t FindMarker(const uint8_t* p, uint32_t cb, uint32_t dwWantId) {
    if (cb < 2) {
        return -1;
    }
    const uint32_t cCount = RdBE16(p);
    uint32_t off = 2;
    for (uint32_t i = 0; i < cCount; ++i) {
        if (off + 7 > cb) {
            break;
        }
        const uint32_t dwId = RdBE16(p + off);
        const int32_t nPos = (int32_t)(RdBE32(p + off + 2));
        if (dwId == dwWantId) {
            return nPos;
        }
        off += 7 + p[off + 6];
        off += off & 1;
    }
    return -1;
}

static bool ParseAiff(const uint8_t* p, uint32_t cb, RmSample* pOut,
               const uint8_t** ppRaw, uint32_t* pcbRaw) {
    const uint8_t* pCur = p;
    const uint8_t* pEnd = p + cb;
    const uint8_t* pMark = NULL;
    uint32_t cbMark = 0;
    uint32_t dwBegId = 0;
    uint32_t dwEndId = 0;
    bool bHaveComm = false;

    memset(pOut, 0, sizeof(*pOut));
    pOut->nHigh = 127;
    *ppRaw = NULL;
    *pcbRaw = 0;

    Chunk ch;
    while (NextChunk(&pCur, pEnd, &ch)) {
        if (ch.dwId == Tag("COMM") && ch.cbBody >= 18) {
            if (RdBE16(ch.pBody) != 1 || RdBE16(ch.pBody + 6) != 16) return false;
            pOut->nFrames = (int32_t)(RdBE32(ch.pBody + 2));
            pOut->flRate = RdExtended(ch.pBody + 8);
            if (!isfinite(pOut->flRate) || pOut->flRate < 100 || pOut->flRate > 100000) return false;
            bHaveComm = true;
        } else if (ch.dwId == Tag("MARK")) {
            pMark = ch.pBody;
            cbMark = ch.cbBody;
        } else if (ch.dwId == Tag("INST") && ch.cbBody >= 14) {
            pOut->nBase = ch.pBody[0];
            pOut->nDetune = (int8_t)(ch.pBody[1]);
            pOut->nLow = ch.pBody[2];
            pOut->nHigh = ch.pBody[3];

            pOut->bLooped = (RdBE16(ch.pBody + 8) == 1);
            dwBegId = RdBE16(ch.pBody + 10);
            dwEndId = RdBE16(ch.pBody + 12);
        } else if (ch.dwId == Tag("SSND") && ch.cbBody >= 8) {
            uint32_t offset = RdBE32(ch.pBody);
            if (offset > ch.cbBody - 8) return false;
            *ppRaw = ch.pBody + 8 + offset;
            *pcbRaw = ch.cbBody - 8 - offset;
        }
    }
    if (!bHaveComm || *ppRaw == NULL || pOut->nFrames <= 1) {
        return false;
    }

    if ((uint32_t)(pOut->nFrames) > *pcbRaw / 2) {
        pOut->nFrames = (int32_t)(*pcbRaw / 2);
    }
    if (pOut->nFrames <= 1 || pOut->nBase > 127 || pOut->nHigh > 127 || pOut->nLow > pOut->nHigh) {
        return false;
    }

    pOut->nLoopStart = 0;
    pOut->nLoopEnd = pOut->nFrames;
    if (pMark != NULL) {
        const int32_t nBeg = FindMarker(pMark, cbMark, dwBegId);
        const int32_t nEnd = FindMarker(pMark, cbMark, dwEndId);
        if (nBeg >= 0) {
            pOut->nLoopStart = nBeg;
        }
        if (nEnd >= 0) {
            pOut->nLoopEnd = nEnd;
        }
    }
    if (pOut->nLoopEnd > pOut->nFrames - 1) {
        pOut->nLoopEnd = pOut->nFrames - 1;
    }
    if (pOut->nLoopStart >= pOut->nLoopEnd) {
        pOut->bLooped = false;
    }
    return true;
}

static void ParseEnvelope(const uint8_t* p, uint32_t cb, RmEnv* pOut) {
    const uint8_t* pCur = p;
    const uint8_t* pEnd = p + cb;
    int32_t head[10] = {0};
    bool bHaveHead = false;

    Chunk ch;
    while (NextChunk(&pCur, pEnd, &ch)) {
        if (ch.dwId == Tag("FORM") && ch.dwSub == Tag("ENVL")) {
            const uint8_t* pInner = ch.pBody;
            const uint8_t* pInnerEnd = ch.pBody + ch.cbBody;
            Chunk in;
            while (NextChunk(&pInner, pInnerEnd, &in)) {
                if (in.dwId == Tag("ENVH") && in.cbBody >= 40) {
                    for (int i = 0; i < 10; ++i) {
                        head[i] = RdBE32s(in.pBody + i * 4);
                    }
                    bHaveHead = true;
                } else if (in.dwId == Tag("PNTS")) {
                    const uint32_t cPts = in.cbBody / 8;
                    for (uint32_t i = 0; i < cPts && pOut->nCount < kMaxEnvPoints; ++i) {
                        const uint32_t dwMs = RdBE32(in.pBody + i * 8);
                        const int32_t nLvl = RdBE32s(in.pBody + i * 8 + 4);
                        pOut->pts[pOut->nCount].flTime = dwMs / 1000.0;
                        pOut->pts[pOut->nCount].flLevel =
                            (float)(nLvl) / 32767.0f;
                        ++pOut->nCount;
                    }
                }
            }
        }
    }
    if (pOut->nCount < 2 || pOut->nCount > kMaxEnvPoints) {
        pOut->nCount = 0;
        return;
    }
    for (int i = 0; i < pOut->nCount; ++i) {
        if (pOut->pts[i].flTime > 3600 || pOut->pts[i].flLevel < 0 || pOut->pts[i].flLevel > 1 ||
            (i && pOut->pts[i].flTime < pOut->pts[i - 1].flTime)) {
            pOut->nCount = 0;
            return;
        }
    }

    pOut->nSustain = -1;
    pOut->nJump = pOut->nCount - 1;
    if (bHaveHead) {
        if (head[1] >= 0 && head[1] < pOut->nCount) {
            pOut->nSustain = head[1];
        }
        if (head[9] >= 0 && head[9] < pOut->nCount) {
            pOut->nJump = head[9];
        }
    }

    pOut->flRelease = pOut->pts[pOut->nCount - 1].flTime - pOut->pts[pOut->nJump].flTime;
    if (pOut->flRelease < 0.0) {
        pOut->flRelease = 0.0;
    }
    pOut->bValid = true;
}

static void FindEnvelope(const uint8_t* p, uint32_t cb, RmEnv* pOut) {
    const uint8_t* pCur = p;
    const uint8_t* pEnd = p + cb;
    Chunk ch;
    while (NextChunk(&pCur, pEnd, &ch)) {
        if (ch.dwId != Tag("FORM")) {
            continue;
        }
        if (ch.dwSub == Tag("ATNV")) {
            ParseEnvelope(ch.pBody, ch.cbBody, pOut);
            if (pOut->bValid) {
                return;
            }
        }
        FindEnvelope(ch.pBody, ch.cbBody, pOut);
        if (pOut->bValid) {
            return;
        }
    }
}

static bool ParseProgram(const Chunk* pForm, RR3DOSong* pSong) {
    RmProgram prog;
    RmProgram *pProg = &prog;
    memset(&prog, 0, sizeof(prog));
    pProg->env.nSustain = -1;

    int32_t nNum = pSong->nProgramCount;
    const uint8_t* pCur = pForm->pBody;
    const uint8_t* pEnd = pForm->pBody + pForm->cbBody;
    Chunk ch;
    while (NextChunk(&pCur, pEnd, &ch)) {
        if (ch.dwId == Tag("SPAt") && ch.cbBody >= 1) {
            nNum = ch.pBody[0];
        } else if (ch.dwId == Tag("SPSR")) {
            for (uint32_t i = 0;
                 i < ch.cbBody && pProg->nSampleCount < kMaxProgSamples; ++i) {
                pProg->nSamples[pProg->nSampleCount++] = ch.pBody[i];
            }
        }
    }
    FindEnvelope(pForm->pBody, pForm->cbBody, &pProg->env);

    if (nNum < 0 || nNum >= kMaxPrograms || !prog.nSampleCount) return false;
    pSong->programs[nNum] = prog;
    if (nNum + 1 > pSong->nProgramCount) {
        pSong->nProgramCount = nNum + 1;
    }
    return true;
}

static bool ParseScon(const uint8_t* p, uint32_t cb, RR3DOSong* pSong) {
    const uint8_t* pCur = p;
    Chunk top;
    if (!NextChunk(&pCur, p + cb, &top) || top.dwId != Tag("FORM") ||
        top.dwSub != Tag("SCOR")) {
        return false;
    }

    const uint8_t* pRaw[kMaxSamples];
    uint32_t cbRaw[kMaxSamples];
    memset(pRaw, 0, sizeof(pRaw));
    memset(cbRaw, 0, sizeof(cbRaw));

    pCur = top.pBody;
    const uint8_t* pEnd = top.pBody + top.cbBody;
    Chunk ch;
    while (NextChunk(&pCur, pEnd, &ch)) {
        if (ch.dwId != Tag("FORM")) {
            continue;
        }
        if (ch.dwSub == Tag("SPrg")) {
            if (!ParseProgram(&ch, pSong)) return false;
        } else if (ch.dwSub == Tag("MSMP")) {
            const uint8_t* pIn = ch.pBody;
            const uint8_t* pInEnd = ch.pBody + ch.cbBody;
            Chunk aiff;
            while (NextChunk(&pIn, pInEnd, &aiff)) {
                if (aiff.dwId != Tag("FORM") || aiff.dwSub != Tag("AIFF") ||
                    pSong->nSampleCount >= kMaxSamples) {
                    continue;
                }
                const int32_t n = pSong->nSampleCount;
                if (!ParseAiff(aiff.pBody, aiff.cbBody, &pSong->samples[n], &pRaw[n], &cbRaw[n]))
                    return false;
                ++pSong->nSampleCount;
            }
        }
    }
    if (pSong->nSampleCount == 0 || pSong->nProgramCount == 0) {
        return false;
    }

    for (int i = 0; i < pSong->nProgramCount; ++i) {
        for (int j = 0; j < pSong->programs[i].nSampleCount; ++j)
            if (pSong->programs[i].nSamples[j] >= pSong->nSampleCount) return false;
    }
    int32_t nTotal = 0;
    for (int32_t i = 0; i < pSong->nSampleCount; ++i) {
        if (pSong->samples[i].nFrames > 4 * 1024 * 1024 - nTotal) return false;
        nTotal += pSong->samples[i].nFrames;
    }
    pSong->pPcmPool = (int16_t*)(malloc(
        (size_t)(nTotal) * sizeof(int16_t)));
    if (pSong->pPcmPool == NULL) {
        return false;
    }
    int32_t nAt = 0;
    for (int32_t i = 0; i < pSong->nSampleCount; ++i) {
        RmSample* pSample = &pSong->samples[i];
        int16_t* pDst = pSong->pPcmPool + nAt;
        for (int32_t f = 0; f < pSample->nFrames; ++f) {
            pDst[f] = (int16_t)(RdBE16(pRaw[i] + f * 2));
        }
        pSample->pPcm = pDst;
        nAt += pSample->nFrames;
    }
    return true;
}

static uint32_t ReadVlq(const uint8_t** pp, const uint8_t* pEnd, bool* pbOk) {
    uint32_t dwVal = 0;
    for (int i = 0; i < 4; ++i) {
        if (*pp >= pEnd) {
            *pbOk = false;
            return 0;
        }
        const uint8_t b = *(*pp)++;
        dwVal = (dwVal << 7) | (b & 0x7F);
        if ((b & 0x80) == 0) {
            return dwVal;
        }
    }
    *pbOk = false;
    return dwVal;
}

static bool PushEvent(RmEvent** ppEvents, int32_t* pnCount, int32_t* pnCap,
               const RmEvent* pEvent) {
    if (*pnCount >= 65536) return false;
    if (*pnCount == *pnCap) {
        const int32_t nNew = (*pnCap == 0) ? 1024 : (*pnCap * 2);
        RmEvent* pGrown = (RmEvent*)(realloc(
            *ppEvents, (size_t)(nNew) * sizeof(RmEvent)));
        if (pGrown == NULL) {
            return false;
        }
        *ppEvents = pGrown;
        *pnCap = nNew;
    }
    (*ppEvents)[*pnCount] = *pEvent;
    (*ppEvents)[*pnCount].order = (uint32_t)*pnCount;
    ++*pnCount;
    return true;
}

static uint32_t ParseTrack(const uint8_t* p, uint32_t cb, RmEvent** ppEvents,
                           int32_t* pnCount, int32_t* pnCap) {
    const uint8_t *cur = p, *end = p + cb;
    uint32_t tick = 0;
    int status = -1;
    while (cur < end) {
        if (*cur == 0xff) return tick;
        bool ok = true;
        uint32_t delta = ReadVlq(&cur, end, &ok);
        if (!ok || cur >= end || delta > UINT32_MAX - 1 - tick) return UINT32_MAX;
        tick += delta;
        if (*cur == 0xff) return tick;
        if (*cur & 0x80) status = *cur++;
        if (status < 0 || (status >> 4) != 9 || end - cur < 2) return UINT32_MAX;
        RmEvent event = {0};
        event.dwTick = tick;
        event.dwCutTick = kNoCut;
        event.bChan = (uint8_t)(status & 15);
        event.bNote = *cur++;
        event.bVel = *cur++;
        event.dwDurTicks = ReadVlq(&cur, end, &ok);
        event.nSample = -1;
        if (!ok || event.bNote > 127 || event.bVel > 127 || !PushEvent(ppEvents, pnCount, pnCap, &event))
            return UINT32_MAX;
    }
    return UINT32_MAX;
}

static int32_t PickSample(const RR3DOSong* pSong, const RmProgram* pProg, uint8_t bNote) {
    for (int32_t i = 0; i < pProg->nSampleCount; ++i) {
        const int32_t n = pProg->nSamples[i];
        if (n < 0 || n >= pSong->nSampleCount) {
            continue;
        }
        if (bNote >= pSong->samples[n].nLow && bNote <= pSong->samples[n].nHigh) {
            return n;
        }
    }
    return (pProg->nSampleCount > 0) ? pProg->nSamples[0] : -1;
}

static void ResolveEvents(RR3DOSong* pSong) {
    int32_t nLast[16 * kMaxSamples];
    for (size_t i = 0; i < sizeof(nLast) / sizeof(nLast[0]); ++i) {
        nLast[i] = -1;
    }
    for (int32_t i = 0; i < pSong->nEventCount; ++i) {
        RmEvent* pEvent = &pSong->pEvents[i];
        if (pEvent->bChan >= pSong->nProgramCount) {
            continue;
        }
        pEvent->nSample = (int16_t)(
            PickSample(pSong, &pSong->programs[pEvent->bChan], pEvent->bNote));
        if (pEvent->nSample < 0) {
            continue;
        }
        const int32_t nKey = pEvent->bChan * kMaxSamples + pEvent->nSample;
        if (nLast[nKey] >= 0) {
            pSong->pEvents[nLast[nKey]].dwCutTick = pEvent->dwTick;
        }
        nLast[nKey] = i;
    }
}

static int compare_events(const void *a, const void *b)
{
    const RmEvent *x = a, *y = b;
    if (x->dwTick != y->dwTick) return x->dwTick < y->dwTick ? -1 : 1;
    return x->order < y->order ? -1 : x->order > y->order;
}

static bool ParseEams(const uint8_t* p, uint32_t cb, RR3DOSong* pSong) {
    const uint8_t* pCur = p;
    Chunk top;
    if (!NextChunk(&pCur, p + cb, &top) || top.dwId != Tag("FORM") ||
        top.dwSub != Tag("EAMS")) {
        return false;
    }

    RmEvent* pEvents = NULL;
    int32_t nCount = 0;
    int32_t nCap = 0;
    uint32_t dwNominal = 240;

    pCur = top.pBody;
    const uint8_t* pEnd = top.pBody + top.cbBody;
    Chunk ch;
    while (NextChunk(&pCur, pEnd, &ch)) {
        if (ch.dwId == Tag("GInf") && ch.cbBody >= 4) {
            const uint32_t dw = RdBE32(ch.pBody);
            if (dw != 0) {
                dwNominal = dw;
            }
        } else if (ch.dwId == Tag("FORM") && ch.dwSub == Tag("EAMT")) {
            const uint8_t* pIn = ch.pBody;
            const uint8_t* pInEnd = ch.pBody + ch.cbBody;
            Chunk in;
            while (NextChunk(&pIn, pInEnd, &in)) {
                if (in.dwId != Tag("TDat")) {
                    continue;
                }
                const uint32_t dwEnd =
                    ParseTrack(in.pBody, in.cbBody, &pEvents, &nCount, &nCap);
                if (dwEnd == UINT32_MAX) { free(pEvents); return false; }
                if (dwEnd > pSong->dwLoopTicks) {
                    pSong->dwLoopTicks = dwEnd;
                }
            }
        }
    }
    if (nCount == 0 || pSong->dwLoopTicks == 0) {
        free(pEvents);
        return false;
    }

    qsort(pEvents, (size_t)nCount, sizeof *pEvents, compare_events);

    pSong->nSamplesPerTick =
        (int32_t)((kOutRate + dwNominal / 2) / dwNominal);
    if (pSong->nSamplesPerTick < 1) {
        pSong->nSamplesPerTick = 1;
    }
    if (pSong->dwLoopTicks > (uint32_t)(INT_MAX / 4 / pSong->nSamplesPerTick)) {
        free(pEvents);
        return false;
    }
    for (int i = 0; i < nCount; ++i) {
        if (pEvents[i].dwDurTicks > (uint32_t)(INT_MAX / 4 / pSong->nSamplesPerTick) ||
            pEvents[i].bChan >= pSong->nProgramCount || !pSong->programs[pEvents[i].bChan].nSampleCount) {
            free(pEvents);
            return false;
        }
    }
    pSong->pEvents = pEvents;
    pSong->nEventCount = nCount;
    pSong->nLoopSamples =
        (int32_t)(pSong->dwLoopTicks) * pSong->nSamplesPerTick;
    return true;
}

static int32_t EnvHoldCount(const RmEnv* pEnv) {
    return (pEnv->nSustain >= 0) ? pEnv->nSustain : (pEnv->nCount - 1);
}

static float EnvHoldLevel(const RmEnv* pEnv, double flT) {
    const int32_t nLast = EnvHoldCount(pEnv);
    if (flT <= 0.0) {
        return pEnv->pts[0].flLevel;
    }
    for (int32_t i = 1; i <= nLast; ++i) {
        const double t0 = pEnv->pts[i - 1].flTime;
        const double t1 = pEnv->pts[i].flTime;
        if (flT <= t1) {
            const double f = (t1 > t0) ? (flT - t0) / (t1 - t0) : 1.0;
            const float l0 = pEnv->pts[i - 1].flLevel;
            const float l1 = pEnv->pts[i].flLevel;
            return (float)(l0 + (l1 - l0) * f);
        }
    }
    return pEnv->pts[nLast].flLevel;
}

static float EnvGain(const RmVoice* pVoice, int32_t nAge) {
    const RmEnv* pEnv = pVoice->pEnv;
    if (nAge < pVoice->nOff) {
        return EnvHoldLevel(pEnv, (double)(nAge) / kOutRate);
    }
    const int32_t nRelease = pVoice->nOwnTotal - pVoice->nOff;
    if (nRelease <= 1) {
        return 0.0f;
    }
    const float f = (float)(nAge - pVoice->nOff) /
                    (float)(nRelease - 1);
    return pVoice->flHeld * (1.0f - f);
}

static void StartVoice(RR3DOSong* pSong, const RmEvent* pEvent) {
    if (pEvent->nSample < 0 || pEvent->bChan >= pSong->nProgramCount) {
        return;
    }
    const RmSample* pSample = &pSong->samples[pEvent->nSample];
    if (pSample->pPcm == NULL || pSample->nFrames < 2) {
        return;
    }

    int32_t nSlot = -1;
    for (int32_t i = 0; i < kMaxVoices; ++i) {
        if (!pSong->voices[i].bActive) {
            nSlot = i;
            break;
        }
    }
    if (nSlot < 0) {
        return;
    }

    RmVoice* pVoice = &pSong->voices[nSlot];
    memset(pVoice, 0, sizeof(*pVoice));
    pVoice->pSample = pSample;
    pVoice->pEnv = (pSample->bLooped && pSong->programs[pEvent->bChan].env.bValid)
                 ? &pSong->programs[pEvent->bChan].env
                 : NULL;
    pVoice->flGain = (float)(pEvent->bVel) / 127.0f;

    const double flCents =
        (double)(pEvent->bNote - pSample->nBase) * 100.0 + pSample->nDetune;
    const double flStep = pow(2.0, flCents / 1200.0) * pSample->flRate / kOutRate;
    pVoice->qwStep = (uint64_t)(flStep * 4294967296.0 + 0.5);

    const int32_t nDurSamples =
        (int32_t)(pEvent->dwDurTicks) * pSong->nSamplesPerTick;
    pVoice->nOff = -1;
    if (pSample->bLooped) {
        if (pVoice->pEnv != NULL) {

            const RmEnv* pEnv = pVoice->pEnv;
            pVoice->nOwnTotal = (int32_t)(
                ((double)(nDurSamples) / kOutRate + pEnv->flRelease +
                 (double)(kEnvSlewMax) / kOutRate) * kOutRate);
            if (pVoice->nOwnTotal < 1) {
                pVoice->nOwnTotal = 1;
            }
        } else {

            pVoice->nOwnTotal = nDurSamples + kReleaseSamples;
        }
    } else {

        double length = (pSample->nFrames - 2) / flStep;
        pVoice->nOwnTotal = length > INT_MAX / 2 ? INT_MAX / 2 : (int32_t)length;
    }
    if (pVoice->nOwnTotal < 1) {
        pVoice->nOwnTotal = 1;
    }

    if (pEvent->dwCutTick != kNoCut) {
        int32_t nStop = (int32_t)(pEvent->dwCutTick - pEvent->dwTick) *
                        pSong->nSamplesPerTick;
        if (nStop < 1) {
            nStop = 1;
        }
        if (pVoice->nOwnTotal > nStop) {
            pVoice->nOwnFade = (kCutSamples < nStop) ? kCutSamples : nStop;
            const int32_t nCapped = nStop + pVoice->nOwnFade;
            if (nCapped < pVoice->nOwnTotal) {
                pVoice->nOwnTotal = nCapped;
            }
        }
    }
    if (pVoice->nOwnFade == 0 && pVoice->pEnv == NULL) {
        pVoice->nOwnFade = (kReleaseSamples < pVoice->nOwnTotal) ? kReleaseSamples : pVoice->nOwnTotal;
    }
    pVoice->nAttack = (kAttackSamples < pVoice->nOwnTotal) ? kAttackSamples : pVoice->nOwnTotal;

    if (pVoice->pEnv != NULL) {
        pVoice->nOff = (nDurSamples < pVoice->nOwnTotal) ? nDurSamples : pVoice->nOwnTotal;
        if (pVoice->nOff < 1) {
            pVoice->nOff = 1;
        }
        pVoice->flHeld = EnvHoldLevel(pVoice->pEnv,
                                (double)(pVoice->nOff - 1) / kOutRate);
    }

    const int64_t qwStart =
        (int64_t)(pEvent->dwTick) * pSong->nSamplesPerTick;
    const int64_t qwRoom = pSong->nLoopSamples - qwStart;
    pVoice->nTotal = pVoice->nOwnTotal;
    if (qwRoom > 0 && pVoice->nTotal > qwRoom) {
        pVoice->nTotal = (int32_t)(qwRoom);
        pVoice->nClipFade = (kCutSamples < pVoice->nTotal) ? kCutSamples : pVoice->nTotal;
    }
    pVoice->bActive = (pVoice->nTotal > 0);
}

static void RenderVoice(RmVoice* pVoice, float* pAcc, int32_t nFrames) {
    const RmSample* pSample = pVoice->pSample;
    const uint64_t qwLoopStart = (uint64_t)(pSample->nLoopStart) << 32;
    const uint64_t qwLoopEnd = (uint64_t)(pSample->nLoopEnd) << 32;
    const uint64_t qwSpan = qwLoopEnd - qwLoopStart;

    for (int32_t i = 0; i < nFrames && pVoice->bActive; ++i) {
        const int32_t nAge = pVoice->nAge;

        uint64_t qwPhase = (uint64_t)(nAge) * pVoice->qwStep;
        if (pSample->bLooped && qwSpan > 0 && qwPhase >= qwLoopEnd) {
            qwPhase = qwLoopStart + (qwPhase - qwLoopStart) % qwSpan;
        }
        uint64_t index = qwPhase >> 32;
        int32_t i0 = index >= (uint32_t)pSample->nFrames ? pSample->nFrames - 1 : (int32_t)index;
        const int32_t i1 = (i0 + 1 < pSample->nFrames) ? (i0 + 1) : (pSample->nFrames - 1);
        const float f = (float)((uint32_t)(qwPhase)) *
                        (1.0f / 4294967296.0f);

        const float flSample = ((float)(pSample->pPcm[i0]) * (1.0f - f) +
                                (float)(pSample->pPcm[i1]) * f) *
                               (1.0f / 32768.0f);

        float flAmp = pVoice->flGain;
        if (pVoice->pEnv != NULL) {
            flAmp *= EnvGain(pVoice, nAge);
        }
        if (pVoice->nAttack > 1 && nAge < pVoice->nAttack) {
            flAmp *= (float)(nAge) / (float)(pVoice->nAttack - 1);
        }
        if (pVoice->nOwnFade > 1 && nAge >= pVoice->nOwnTotal - pVoice->nOwnFade) {
            flAmp *= (float)(pVoice->nOwnTotal - 1 - nAge) /
                     (float)(pVoice->nOwnFade - 1);
        }
        if (pVoice->nClipFade > 1 && nAge >= pVoice->nTotal - pVoice->nClipFade) {
            flAmp *= (float)(pVoice->nTotal - 1 - nAge) /
                     (float)(pVoice->nClipFade - 1);
        }

        pAcc[i] += flSample * flAmp;

        if (++pVoice->nAge >= pVoice->nTotal) {
            pVoice->bActive = false;
        }
    }
}

static uint8_t* ReadWholeFile(const char* pszPath, uint32_t* pcbOut) {
    FILE* pFile = fopen(pszPath, "rb");
    if (pFile == NULL) {
        return NULL;
    }
    if (fseek(pFile, 0, SEEK_END)) { fclose(pFile); return NULL; }
    const long nSize = ftell(pFile);
    if (fseek(pFile, 0, SEEK_SET) || nSize <= 0 || nSize > 4 * 1024 * 1024) {
        fclose(pFile);
        return NULL;
    }
    uint8_t* pBuf = (uint8_t*)(malloc((size_t)(nSize)));
    if (pBuf == NULL) {
        fclose(pFile);
        return NULL;
    }
    const size_t cbRead = fread(pBuf, 1, (size_t)(nSize), pFile);
    fclose(pFile);
    if (cbRead != (size_t)(nSize)) {
        free(pBuf);
        return NULL;
    }
    *pcbOut = (uint32_t)(nSize);
    return pBuf;
}

RR3DOSong* rr95_3do_load_memory(const void* pScon, uint32_t cbScon,
                                         const void* pEams, uint32_t cbEams) {
    if (pScon == NULL || pEams == NULL || cbScon < 12 || cbEams < 12 ||
        cbScon > 4u * 1024 * 1024 || cbEams > 4u * 1024 * 1024 ||
        !valid_chunks(pScon, (const uint8_t *)pScon + cbScon, 0) ||
        !valid_chunks(pEams, (const uint8_t *)pEams + cbEams, 0)) {
        return NULL;
    }
    RR3DOSong* pSong =
        (RR3DOSong*)(calloc(1, sizeof(RR3DOSong)));
    if (pSong == NULL) {
        return NULL;
    }
    if (!ParseScon((const uint8_t*)(pScon), cbScon, pSong) ||
        !ParseEams((const uint8_t*)(pEams), cbEams, pSong)) {
        rr95_3do_free(pSong);
        return NULL;
    }
    ResolveEvents(pSong);
    rr95_3do_rewind(pSong);
    return pSong;
}

RR3DOSong* rr95_3do_load(const char* pszSconPath, const char* pszEamsPath) {
    if (pszSconPath == NULL || pszEamsPath == NULL) {
        return NULL;
    }
    uint32_t cbScon = 0;
    uint32_t cbEams = 0;
    uint8_t* pScon = ReadWholeFile(pszSconPath, &cbScon);
    uint8_t* pEams = ReadWholeFile(pszEamsPath, &cbEams);
    RR3DOSong* pSong = NULL;
    if (pScon != NULL && pEams != NULL) {
        pSong = rr95_3do_load_memory(pScon, cbScon, pEams, cbEams);
    }
    free(pScon);
    free(pEams);
    return pSong;
}

void rr95_3do_free(RR3DOSong* pSong) {
    if (pSong == NULL) {
        return;
    }
    free(pSong->pPcmPool);
    free(pSong->pEvents);
    free(pSong);
}

void rr95_3do_rewind(RR3DOSong* pSong) {
    if (pSong == NULL) {
        return;
    }
    pSong->qwCursor = 0;
    pSong->nEventIdx = 0;
    for (int32_t i = 0; i < kMaxVoices; ++i) {
        pSong->voices[i].bActive = false;
    }
}

int rr95_3do_loop_frames(const RR3DOSong* pSong) {
    return (pSong != NULL) ? pSong->nLoopSamples : 0;
}

void rr95_3do_render(RR3DOSong* pSong, int16_t* pDest, int nFrames) {
    if (pDest == NULL || nFrames <= 0) {
        return;
    }
    if (pSong == NULL || pSong->nLoopSamples <= 0) {
        memset(pDest, 0, (size_t)(nFrames) * 2 * sizeof(int16_t));
        return;
    }

    float acc[kMixBlock];
    int nDone = 0;
    while (nDone < nFrames) {

        while (pSong->nEventIdx < pSong->nEventCount) {
            const RmEvent* pEvent = &pSong->pEvents[pSong->nEventIdx];
            const int64_t qwAt =
                (int64_t)(pEvent->dwTick) * pSong->nSamplesPerTick;
            if (qwAt > pSong->qwCursor) {
                break;
            }
            StartVoice(pSong, pEvent);
            ++pSong->nEventIdx;
        }

        int32_t nRun = nFrames - nDone;
        if (nRun > kMixBlock) {
            nRun = kMixBlock;
        }
        if (pSong->nEventIdx < pSong->nEventCount) {
            const int64_t qwNext =
                (int64_t)(pSong->pEvents[pSong->nEventIdx].dwTick) *
                pSong->nSamplesPerTick;
            const int64_t qwGap = qwNext - pSong->qwCursor;
            if (qwGap < nRun) {
                nRun = (int32_t)(qwGap);
            }
        }
        const int64_t qwToLoop = pSong->nLoopSamples - pSong->qwCursor;
        if (qwToLoop < nRun) {
            nRun = (int32_t)(qwToLoop);
        }

        if (nRun <= 0) {

            rr95_3do_rewind(pSong);
            continue;
        }

        memset(acc, 0, (size_t)(nRun) * sizeof(float));
        for (int32_t i = 0; i < kMaxVoices; ++i) {
            if (pSong->voices[i].bActive) {
                RenderVoice(&pSong->voices[i], acc, nRun);
            }
        }

        int16_t* pOut = pDest + (size_t)(nDone) * 2;
        for (int32_t i = 0; i < nRun; ++i) {
            float flValue = acc[i] * kMasterGain;
            if (flValue > 1.0f) {
                flValue = 1.0f;
            } else if (flValue < -1.0f) {
                flValue = -1.0f;
            }

            const int16_t nOut = (int16_t)(flValue * 32767.0f);
            pOut[i * 2] = nOut;
            pOut[i * 2 + 1] = nOut;
        }

        pSong->qwCursor += nRun;
        nDone += nRun;
    }
}

/* The feature owns the bank, selection and race lifecycle. Output shares the
 * existing SDL mixer; the reference's separate DirectSound device is not used. */
#include "../common/byte_order.h"
#include "../compat/race_music_bridge.h"
#include "../settings/feature_flags.h"
#include "../settings/settings_schema.h"
#include "../shim/shim.h"
#include "MIXERUI.H"

enum { MIXER_ROW_MASTER = 0, MIXER_ROW_EFFECTS = 3, MIXER_ROW_GAME_MUSIC = 4, MIXER_LEVEL = 4, MIXER_MUTED = 5 };

static const char *const song_names[] = {"City", "Highway", "Medley", "Napa", "Canyon"};
static const float song_gains[] = {1.965f, 1.826f, 1.621f, 1.845f, 1.670f};
static RRSettings *music_store;
static char music_directory[MAX_PATH];
static bool music_enabled, lock_ready, playing, paused;
static int music_choice, loaded_course = -1;
static uint32_t fade_left, fade_total;
static float playback_gain;
static RR3DOSong *current_song;
static RRPS1Song *current_ps1_song;
static bool ps1_mode;
static RRMixer *music_mixer;
static CRITICAL_SECTION music_lock;
static struct {
    const int16_t *pcm;
    uint32_t cursor, sound_at, music_at, end;
    float gain;
    bool paused;
} lead;

static char custom_directory[MAX_PATH];

/* The native MIDI thread and HUD read this without taking the audio lock. */
static volatile LONG lead_ms = -1;

enum { BAND_SONG_COUNT = 14 };
static const char *const band_names[BAND_SONG_COUNT] = {
    "HB_Trip", "HB_Pass", "MM_Dino", "P_Pansy", "P_Jessie", "P_Bridge", "SG_Rusty",
    "SG_Outsh", "SG_Kicks", "SG_Super", "SD_Train", "SD_Duel", "T_Teeth", "T_Auto"
};
enum { BAND_RING_FRAMES = 65536, BAND_REFILL_FRAMES = 4096 };
typedef struct BandSong {
    uint8_t *file;
    const uint8_t *data;
    RRMP3Stream *stream;
    int16_t *pcm;
    uint32_t frames, rate, buffered;
    uint16_t channels, bits;
    bool filling, trim_pending;
    int index;
    uint32_t start;
    struct BandSong *retired;
} BandSong;
static char band_directory[MAX_PATH];
static BandSong *band_current, *band_next, *band_retired;
static uint64_t band_position;
static uint32_t band_seed, band_generation;
static int band_last = -1;
static int now_source = -1, now_song = -1, race_course = -1;
static uint32_t now_serial, course_frames, loop_frames;
static bool track_ended, repeat_track;
static RRMusicOrder playlist_order;
static bool band_mode, band_active, band_want_next, band_skip;
static int band_force = -1;
static bool band_bad[BAND_SONG_COUNT];
/* The menu probes live files. The CD controls use a snapshot taken during race loading. */
static bool catalog_ready, race_discs[RR_RACE_MUSIC_COUNT], race_bands[BAND_SONG_COUNT];
static int band_source = RR_RACE_MUSIC_BAND;
static bool race_custom[BAND_SONG_COUNT];
static bool* active_bands(void) { return band_source == RR_RACE_MUSIC_CUSTOM ? race_custom : race_bands; }
static struct {
    enum { ENTRY_IDLE, ENTRY_QUEUED, ENTRY_LOADING, ENTRY_DONE } state;
    uint32_t generation;
    int index;
    bool bad[BAND_SONG_COUNT];
    BandSong *ready;
} band_entry;
static HANDLE band_thread, band_wake;
static volatile LONG band_quit;
static struct { int source, song; uint32_t position_ms; } resume = {-1, -1, 0}, midi_resume = {-1, -1, 0};

static char custom_files[BAND_SONG_COUNT][MAX_PATH];

static int custom_name_cmp(const void* a, const void* b) { return _stricmp((const char*)a, (const char*)b); }

static void custom_scan(void)
{
    char names[64][MAX_PATH];
    char pattern[MAX_PATH];
    int count = 0;
    if (custom_directory[0] && snprintf(pattern, sizeof pattern, "%s/*", custom_directory) < (int)sizeof pattern) {
        WIN32_FIND_DATAA data;
        HANDLE find = FindFirstFileA(pattern, &data);
        if (find != INVALID_HANDLE_VALUE) {
            do {
                const char* dot = strrchr(data.cFileName, '.');
                if ((data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || !dot || count >= 64) continue;
                if (_stricmp(dot, ".mp3") && _stricmp(dot, ".wav")) continue;
                snprintf(names[count++], MAX_PATH, "%s", data.cFileName);
            } while (FindNextFileA(find, &data));
            FindClose(find);
        }
    }
    qsort(names, (size_t)count, MAX_PATH, custom_name_cmp);
    for (int i = 0; i < BAND_SONG_COUNT; ++i) {
        custom_files[i][0] = 0;
        if (i >= count) continue;
        size_t dir = strlen(custom_directory), name = strlen(names[i]);
        if (dir + 1 + name >= MAX_PATH) continue;   /* path too long: skip this file */
        memcpy(custom_files[i], custom_directory, dir);
        custom_files[i][dir] = '/';
        memcpy(custom_files[i] + dir + 1, names[i], name + 1);
    }
}

bool rr95_custom_song_title(int index, char* title, size_t size)
{
    if (!title || !size || index < 0 || index >= BAND_SONG_COUNT || !custom_files[index][0]) return false;
    const char* name = custom_files[index];
    const char* slash = strrchr(name, '/'), * back = strrchr(name, '\\');
    if (back && (!slash || back > slash)) slash = back;
    if (slash) name = slash + 1;
    snprintf(title, size, "%s", name);
    char* dot = strrchr(title, '.');
    if (dot) *dot = 0;
    /* Drop an ordering prefix such as "01_" or "02 - ". */
    char* start = title;
    while (*start >= '0' && *start <= '9') ++start;
    if (start != title && (*start == '_' || *start == '-' || *start == ' ')) {
        while (*start == '_' || *start == '-' || *start == ' ') ++start;
        memmove(title, start, strlen(start) + 1);
    }
    /* The LCD font has no underscore. */
    for (char* p = title; *p; ++p) if (*p == '_') *p = ' ';
    return title[0] != 0;
}

bool rr95_race_music_startup(RRSettings *settings, const char *exe_folder)
{
    rr95_race_music_shutdown();
    if (!settings || !exe_folder) return false;
    int length = snprintf(music_directory, sizeof music_directory, "%s/rr95data/3DO/MUSIC", exe_folder);
    if (length < 0 || length >= (int)sizeof music_directory) return false;
    length = snprintf(custom_directory, sizeof custom_directory, "%s/rr95data/custom", exe_folder);
    if (length < 0 || length >= (int)sizeof custom_directory) return false;
    music_store = settings;
    RRSettingsKey *key = NULL;
    RRStatus status = rr_settings_open_key(settings, RR_SCHEMA_KEY, true, &key);
    uint32_t enabled = 1, choice = 0;
    if (status == RR_OK) {
        RRStatus found = rr_feature_value_get(key, "RR95RaceMusic", &enabled, true);
        if (found == RR_ERROR_NOT_FOUND) status = rr_feature_value_put(key, "RR95RaceMusic", enabled, true);
        else if (found != RR_OK) status = found;
        if (status == RR_OK) {
            found = rr_feature_value_get(key, "RR95RaceMusicSource", &choice, false);
            if (found == RR_ERROR_NOT_FOUND) status = rr_feature_value_put(key, "RR95RaceMusicSource", choice, false);
            else if (found != RR_OK) status = found;
        }
        rr_settings_close_key(key);
    }
    if (enabled > 1 || choice >= RR_RACE_MUSIC_COUNT || status != RR_OK || rr_settings_flush(settings) != RR_OK ||
        !rr95_ps1_music_startup(settings, exe_folder)) return false;
    InitializeCriticalSection(&music_lock);
    lock_ready = true;
    music_enabled = enabled != 0;
    playlist_order = RR_MUSIC_NORMAL;
    repeat_track = false;
    music_choice = (int)choice;
    return true;
}

bool rr95_race_music_enabled(void) { return music_enabled; }
int rr95_race_music_choice(void) { return music_choice; }

bool rr95_race_music_available(void)
{
    if (!music_enabled) return false;
    const char *extensions[] = {"SCON", "eams"};
    for (unsigned course = 0; course < sizeof song_names / sizeof song_names[0]; ++course) {
        for (unsigned i = 0; i < 2; ++i) {
            char path[MAX_PATH];
            int length = snprintf(path, sizeof path, "%s/%s.%s", music_directory, song_names[course], extensions[i]);
            if (length < 0 || length >= (int)sizeof path) return false;
            FILE *file = fopen(path, "rb");
            if (!file) return false;
            fclose(file);
        }
    }
    return true;
}

void rr95_race_music_game_folder(const char *folder)
{
    catalog_ready = false;
    int length = folder ? snprintf(band_directory, sizeof band_directory, "%s/Audio/Music", folder) : -1;
    if (length < 0 || length >= (int)sizeof band_directory) band_directory[0] = 0;
}

static bool band_path_for(int source, int index, const char* ext, char* path, size_t size)
{
    if (index < 0 || index >= BAND_SONG_COUNT) return false;
    if (source == RR_RACE_MUSIC_CUSTOM) {
        if (!custom_files[index][0]) return false;
        int n = snprintf(path, size, "%s", custom_files[index]);
        return n >= 0 && n < (int)size;
    }
    int length = snprintf(path, size, "%s/%s.%s", band_directory, band_names[index], ext);
    return band_directory[0] && length >= 0 && length < (int)size;
}

static bool band_path(int index, char* path, size_t size)
{
    return band_path_for(band_source, index, band_source == RR_RACE_MUSIC_CUSTOM ? "wav" : "RRA", path, size);
}

static bool file_exists(const char* path)
{
    DWORD a = GetFileAttributesA(path);
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

static int band_present(bool present[BAND_SONG_COUNT], int source)
{
    int count = 0;
    if (source == RR_RACE_MUSIC_CUSTOM) custom_scan();
    for (int i = 0; i < BAND_SONG_COUNT; ++i) {
        char path[MAX_PATH];
        if (source == RR_RACE_MUSIC_CUSTOM)
            present[i] = custom_files[i][0] != 0;
        else
            present[i] = rr95_hq_music_present(band_names[i]) ||
            (band_path_for(source, i, "RRA", path, sizeof path) && file_exists(path));
        count += present[i];
    }
    return count;
}

static void race_catalog_refresh(void)
{
    bool bands[BAND_SONG_COUNT], custom[BAND_SONG_COUNT];
    bool has_band = band_present(bands, RR_RACE_MUSIC_BAND) > 0;
    bool has_custom = band_present(custom, RR_RACE_MUSIC_CUSTOM) > 0;
    bool has_3do = rr95_race_music_available();
    bool has_ps1 = rr95_ps1_music_enabled() && rr95_ps1_music_available();
    EnterCriticalSection(&music_lock);
    memcpy(race_bands, bands, sizeof bands);
    memcpy(race_custom, custom, sizeof custom);
    race_discs[RR_RACE_MUSIC_PC_MIDI] = true;
    race_discs[RR_RACE_MUSIC_3DO] = has_3do;
    race_discs[RR_RACE_MUSIC_PS1] = has_ps1;
    race_discs[RR_RACE_MUSIC_BAND] = has_band;
    race_discs[RR_RACE_MUSIC_CUSTOM] = has_custom;
    catalog_ready = true;
    LeaveCriticalSection(&music_lock);
}

bool rr95_race_disc_available(int source)
{
    if (!music_enabled || source < 0 || source >= RR_RACE_MUSIC_COUNT) return false;
    if (!catalog_ready) race_catalog_refresh();
    return race_discs[source];
}

bool rr95_band_songs_available(void)
{
    bool present[BAND_SONG_COUNT];
    return music_enabled && band_present(present, RR_RACE_MUSIC_BAND) > 0;
}

bool rr95_custom_songs_available(void)
{
    bool present[BAND_SONG_COUNT];
    return music_enabled && band_present(present, RR_RACE_MUSIC_CUSTOM) > 0;
}

int rr95_band_song_pick(int avoid, const bool *present, int count, uint32_t *seed)
{
    int choices = 0, last = -1;
    for (int i = 0; i < count; ++i) {
        if (!present[i]) continue;
        ++choices;
        last = i;
    }
    if (!choices) return -1;
    if (choices == 1) return last;
    if (avoid >= 0 && avoid < count && present[avoid]) --choices;
    uint32_t x = *seed ? *seed : 0x9e3779b9u;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *seed = x;
    int skip = (int)(x % (uint32_t)choices);
    for (int i = 0; i < count; ++i) {
        if (!present[i] || i == avoid) continue;
        if (!skip--) return i;
    }
    return last;
}

static uint8_t *band_read(const char *path, uint32_t *size)
{
    FILE *stream = fopen(path, "rb");
    if (!stream) return NULL;
    uint8_t *bytes = NULL;
    long length = fseek(stream, 0, SEEK_END) ? -1 : ftell(stream);
    if (length > 0 && length <= 64L * 1024 * 1024 && !fseek(stream, 0, SEEK_SET) &&
        (bytes = malloc((size_t)length)) != NULL && fread(bytes, 1, (size_t)length, stream) != (size_t)length) {
        free(bytes);
        bytes = NULL;
    }
    fclose(stream);
    if (bytes) *size = (uint32_t)length;
    return bytes;
}

static BandSong *band_load_wave(int index, uint32_t start_ms);

static uint32_t band_ring_fill(BandSong *song, uint32_t first, uint32_t count)
{
    uint32_t done = 0;
    while (done < count) {
        uint32_t at = (first + done) % BAND_RING_FRAMES, run = BAND_RING_FRAMES - at;
        if (run > count - done) run = count - done;
        uint32_t read = rr_mp3_stream_read(song->stream, song->pcm + (size_t)at * song->channels, run);
        done += read;
        if (read != run) break;
    }
    return done;
}

static uint32_t band_frame_at(uint32_t ms, uint32_t rate) { return (uint32_t)((uint64_t)ms * rate / 1000); }

/* Seek before buffering; a start past the end, or a failed seek, plays from the beginning. */
static void band_seek(BandSong *song)
{
    if (song->start && (song->start >= song->frames || !rr_mp3_stream_seek(song->stream, song->start))) {
        song->start = 0;
        rr_mp3_stream_seek(song->stream, 0);
    }
    song->buffered = song->start;
}

static BandSong* band_load(int index, uint32_t initial, bool first_in_race, uint32_t start_ms)
{
    if (index < 0 || index >= BAND_SONG_COUNT) return NULL;

    RRMP3Stream* stream = NULL;
    if (band_source == RR_RACE_MUSIC_BAND) {
        stream = rr95_hq_music_open(band_names[index]);
    }
    else if (band_source == RR_RACE_MUSIC_CUSTOM) {
        const char* file = custom_files[index];
        const char* dot = strrchr(file, '.');
        if (dot && !_stricmp(dot, ".mp3")) stream = rr95_mp3_open_path(file,0);
    }

    if (stream) {
        RRSoundFormat format = rr_mp3_stream_format(stream);
        BandSong* hq = calloc(1, sizeof * hq);
        if (hq) {
            hq->stream = stream;
            hq->trim_pending = first_in_race && rr95_music_silence_enabled();
            bool ready = hq->trim_pending || rr95_music_silence_prepare(stream);
            hq->frames = rr_mp3_stream_frames(stream);
            hq->rate = format.rate;
            hq->channels = format.channels;
            hq->bits = 16;
            hq->index = index;
            hq->start = band_frame_at(start_ms, format.rate);
            hq->pcm = malloc(BAND_RING_FRAMES * hq->channels * sizeof * hq->pcm);
            if (!hq->trim_pending) band_seek(hq);
            uint32_t left = hq->frames - hq->buffered;
            uint32_t wanted = hq->trim_pending ? 1 : left < initial ? left : initial;
            bool filled = ready && hq->pcm && band_ring_fill(hq, hq->buffered, wanted) == wanted;
            if (filled) hq->buffered += wanted;
            if (filled && !rr_mp3_stream_failed(stream)) return hq;
            free(hq->pcm);
            free(hq);
        }
        rr_mp3_stream_close(stream);
        shim_log("race music: MP3 for band song %s could not be buffered, trying the WAV file", band_names[index]);
    }
    return band_load_wave(index, start_ms);
}

static BandSong *band_load_wave(int index, uint32_t start_ms)
{
    char path[MAX_PATH];
    if (!band_path(index, path, sizeof path)) return NULL;
    uint32_t size = 0;
    uint8_t *file = band_read(path, &size);
    if (!file) return NULL;
    BandSong *song = NULL;
    const uint8_t *fmt = NULL, *data = NULL;
    uint32_t data_bytes = 0;
    if (size >= 12 && !memcmp(file, "RIFF", 4) && !memcmp(file + 8, "WAVE", 4)) {
        for (uint32_t at = 12; at + 8 <= size;) {
            uint32_t length = rr_le32(file + at + 4);
            if (length > size - at - 8) length = size - at - 8;
            if (!memcmp(file + at, "fmt ", 4) && length >= 16) fmt = file + at + 8;
            if (!memcmp(file + at, "data", 4)) {
                data = file + at + 8;
                data_bytes = length;
            }
            at += 8 + length + (length & 1);
        }
    }
    if (fmt && data && rr_le16(fmt) == 1) {
        uint16_t channels = (uint16_t)rr_le16(fmt + 2), bits = (uint16_t)rr_le16(fmt + 14);
        uint32_t rate = rr_le32(fmt + 4), frame = channels * (bits / 8u);
        if ((channels == 1 || channels == 2) && (bits == 8 || bits == 16) && rate >= 4000 && rate <= 96000 &&
            data_bytes >= frame && (song = calloc(1, sizeof *song)) != NULL) {
            song->file = file;
            RRMusicSpan span = rr95_music_silence_pcm((RRSoundFormat){rate, channels, bits}, data_bytes / frame, data);
            song->data = data + (size_t)span.first * frame;
            song->frames = span.end - span.first;
            song->rate = rate;
            song->channels = channels;
            song->bits = bits;
            song->index = index;
            song->start = band_frame_at(start_ms, rate);
            if (song->start >= song->frames) song->start = 0;
            file = NULL;
        }
    }
    free(file);
    return song;
}

static void band_free(BandSong *song)
{
    while (song) {
        BandSong *next = song->retired;
        rr_mp3_stream_close(song->stream);
        free(song->pcm);
        free(song->file);
        free(song);
        song = next;
    }
}

static void band_retire(BandSong *song)
{
    if (!song) return;
    song->retired = band_retired;
    band_retired = song;
}

static void band_cancel_entry_locked(void)
{
    if (band_entry.state == ENTRY_IDLE) return;
    ++band_entry.generation;
    band_entry.state = ENTRY_IDLE;
    if (band_entry.ready) {
        band_retire(band_entry.ready);
        band_entry.ready = NULL;
        SetEvent(band_wake);
    }
}

void rr95_band_cancel_entry(void)
{
    if (!lock_ready) return;
    EnterCriticalSection(&music_lock);
    band_cancel_entry_locked();
    LeaveCriticalSection(&music_lock);
}

/* The refill worker retains its song until publication, even after stop. */
static BandSong *band_collect_retired(void)
{
    BandSong *dead = NULL;
    BandSong **link = &band_retired;
    while (*link) {
        BandSong *song = *link;
        if (song->filling) { link = &song->retired; continue; }
        *link = song->retired;
        song->retired = dead;
        dead = song;
    }
    return dead;
}

static int band_sample(const BandSong *song, uint32_t frame, unsigned channel)
{
    if (song->channels == 1) channel = 0;
    if (song->stream) return song->pcm[(frame % BAND_RING_FRAMES) * song->channels + channel];
    size_t at = (size_t)frame * song->channels + channel;
    if (song->bits == 8) return (song->data[at] - 128) * 256;
    return (int16_t)(song->data[at * 2] | song->data[at * 2 + 1] << 8);
}

static void band_wake_worker(void)
{
    band_want_next = true;
    if (band_wake) SetEvent(band_wake);
}

static void band_render(int16_t *out, uint32_t frames)
{
    bool refill_needed = false;
    for (uint32_t f = 0; f < frames; ++f) {
        if (band_skip && band_next) {
            band_retire(band_current);
            band_current = NULL;
            band_skip = false;
        }
        BandSong *song = band_current;
        if (song && band_position >> 16 >= song->frames) {
            band_retire(song);
            band_current = song = NULL;
            if (!band_next) {
                if (playlist_order == RR_MUSIC_SHUFFLE_ALL && !repeat_track && !band_skip)
                    track_ended = true;
                else band_wake_worker();
            }
        }
        if (!song && band_next) {
            band_current = song = band_next;
            band_next = NULL;
            band_position = 0;
            band_last = song->index;
            now_song = song->index;
            ++now_serial;
            band_wake_worker();
        }
        if (!song || song->trim_pending) {
            out[f * 2] = out[f * 2 + 1] = 0;
            continue;
        }
        uint32_t index = (uint32_t)(band_position >> 16), fraction = (uint32_t)(band_position & 0xffff);
        uint32_t after = index + 1 < song->frames ? index + 1 : index;
        if (song->stream && after >= song->buffered) {
            refill_needed = true;
            out[f * 2] = out[f * 2 + 1] = 0;
            continue; /* Resume at this sample once lookahead is available. */
        }
        if (song->stream && song->buffered < song->frames && song->buffered > index &&
            song->buffered - index < BAND_RING_FRAMES / 2) refill_needed = true;
        for (unsigned channel = 0; channel < 2; ++channel) {
            int a = band_sample(song, index, channel), b = band_sample(song, after, channel);
            out[f * 2 + channel] = (int16_t)(a + (int)(((int64_t)(b - a) * fraction) >> 16));
        }
        band_position += ((uint64_t)song->rate << 16) / kOutRate;
    }
    if (refill_needed && band_wake) SetEvent(band_wake);
}

/* A race starting on Band can finish trimming its first HQ stream on the worker.
 * Mid-race entries are trimmed and primed before they become band_current. */
static void band_prepare_first(BandSong *song)
{
    bool ok = rr95_music_silence_prepare(song->stream);
    uint32_t frames = rr_mp3_stream_frames(song->stream), start = song->start;
    if (ok && start && (start >= frames || !rr_mp3_stream_seek(song->stream, start))) {
        start = 0;
        ok = rr_mp3_stream_seek(song->stream, 0);
    }
    uint32_t n = frames - start < BAND_REFILL_FRAMES ? frames - start : BAND_REFILL_FRAMES;
    ok = ok && n && band_ring_fill(song, start, n) == n && !rr_mp3_stream_failed(song->stream);
    BandSong *original = ok ? NULL : band_load_wave(song->index, (uint32_t)((uint64_t)start * 1000 / song->rate));
    EnterCriticalSection(&music_lock);
    if (band_current == song && band_active) {
        if (ok) {
            song->frames = frames;
            song->start = start;
            song->buffered = start + n;
            song->trim_pending = false;
            band_position = (uint64_t)start << 16;
        } else {
            band_current = original;
            if (original) band_position = (uint64_t)original->start << 16;
            if (!original) {
                band_bad[song->index] = true;
                if (playlist_order == RR_MUSIC_SHUFFLE_ALL && !repeat_track && !band_skip) track_ended = true;
            }
            original = NULL;
            band_retire(song);
        }
        band_wake_worker();
    }
    song->filling = false;
    BandSong *dead = band_collect_retired();
    LeaveCriticalSection(&music_lock);
    band_free(original);
    band_free(dead);
}

static DWORD WINAPI band_worker(LPVOID unused)
{
    (void)unused;
    int16_t pcm[BAND_REFILL_FRAMES * 2];
    while (WaitForSingleObject(band_wake, INFINITE) == WAIT_OBJECT_0 && !band_quit) {
        bool present[BAND_SONG_COUNT];
        EnterCriticalSection(&music_lock);
        memcpy(present, active_bands(), sizeof present);
        BandSong *dead = band_collect_retired();
        if (band_entry.state == ENTRY_QUEUED) {
            int index = band_entry.index;
            if (band_entry.bad[index]) {
                for (int i = 0; i < BAND_SONG_COUNT; ++i) present[i] &= !band_entry.bad[i];
                index = rr95_band_song_pick(band_last, present, BAND_SONG_COUNT, &band_seed);
            }
            uint32_t ticket = band_entry.generation;
            band_entry.state = index < 0 ? ENTRY_DONE : ENTRY_LOADING;
            LeaveCriticalSection(&music_lock);
            band_free(dead);
            if (index < 0) continue;
            BandSong *prepared = band_load(index, BAND_REFILL_FRAMES, false, 0);
            EnterCriticalSection(&music_lock);
            if (ticket == band_entry.generation) {
                if (prepared) {
                    band_entry.ready = prepared;
                    prepared = NULL;
                    band_entry.state = ENTRY_DONE;
                } else {
                    band_entry.bad[index] = true;
                    band_entry.state = ENTRY_QUEUED;
                    SetEvent(band_wake);
                }
            }
            LeaveCriticalSection(&music_lock);
            band_free(prepared);
            continue;
        }
        BandSong *refill = NULL;
        uint32_t count = 0, end = 0;
        BandSong *current = band_active ? band_current : NULL;
        if (current && current->trim_pending) {
            current->filling = true;
            LeaveCriticalSection(&music_lock);
            band_free(dead);
            band_prepare_first(current);
            continue;
        }
        if (current && current->stream && current->buffered < current->frames) {
            uint32_t position = (uint32_t)(band_position >> 16);
            uint32_t ahead = current->buffered > position ? current->buffered - position : 0;
            uint32_t low = band_want_next && !band_next ? BAND_RING_FRAMES - BAND_REFILL_FRAMES : BAND_RING_FRAMES / 2;
            if (ahead < low) {
                refill = current;
                count = BAND_RING_FRAMES - ahead;
            }
        }
        BandSong *next = band_active ? band_next : NULL;
        if (!refill && next && next->stream && next->buffered < next->frames && next->buffered < BAND_RING_FRAMES) {
            refill = next;
            count = BAND_RING_FRAMES - next->buffered;
        }
        if (refill) {
            if (count > BAND_REFILL_FRAMES) count = BAND_REFILL_FRAMES;
            if (count > refill->frames - refill->buffered) count = refill->frames - refill->buffered;
            end = refill->buffered;
            refill->filling = true;
        }
        for (int i = 0; i < BAND_SONG_COUNT; ++i) {
            if (band_bad[i]) present[i] = false;
        }
        int current_index = band_current ? band_current->index : band_last;
        int index = -1;
        if (!count && band_active && band_want_next && !band_next &&
            (band_skip || repeat_track || playlist_order != RR_MUSIC_SHUFFLE_ALL)) {
            if (band_force >= 0 && band_force < BAND_SONG_COUNT && present[band_force]) index = band_force;
            else if (repeat_track && current_index >= 0 && present[current_index]) index = current_index;
            else if (playlist_order == RR_MUSIC_NORMAL) {
                for (int n = 1; n <= BAND_SONG_COUNT; ++n) {
                    int candidate = (current_index + n) % BAND_SONG_COUNT;
                    if (present[candidate]) { index = candidate; break; }
                }
            } else index = rr95_band_song_pick(current_index, present, BAND_SONG_COUNT, &band_seed);
        }
        uint32_t generation = band_generation;
        LeaveCriticalSection(&music_lock);
        band_free(dead);
        if (count) {
            uint32_t read = rr_mp3_stream_read(refill->stream, pcm, count);
            bool failed = rr_mp3_stream_failed(refill->stream);
            EnterCriticalSection(&music_lock);
            if ((band_current == refill || band_next == refill) && band_active) {
                uint32_t offset = end % BAND_RING_FRAMES, first = BAND_RING_FRAMES - offset;
                if (first > read) first = read;
                memcpy(refill->pcm + offset * refill->channels, pcm, first * refill->channels * sizeof *pcm);
                memcpy(refill->pcm, pcm + first * refill->channels, (read - first) * refill->channels * sizeof *pcm);
                refill->buffered += read;
                if (failed || read != count) refill->frames = refill->buffered;
                SetEvent(band_wake);
            }
            refill->filling = false;
            dead = band_collect_retired();
            LeaveCriticalSection(&music_lock);
            band_free(dead);
            continue;
        }
        if (index < 0) continue;
        BandSong *song = band_load(index, BAND_REFILL_FRAMES, false, 0);
        bool queued = false, skipped = false;
        EnterCriticalSection(&music_lock);
        if (song && generation == band_generation && band_active && !band_next) {
            band_next = song;
            band_force = -1;
            band_want_next = false;
            queued = true;
            SetEvent(band_wake);
        } else if (!song && generation == band_generation && band_active) {
            band_bad[index] = true;
            skipped = true;
            SetEvent(band_wake);
        }
        LeaveCriticalSection(&music_lock);
        if (queued) shim_log("race music: band song %s queued next", band_names[index]);
        else band_free(song);
        if (skipped) shim_log("race music: band song %s could not be read, skipped for this race", band_names[index]);
    }
    return 0;
}

static bool save_choice(int choice)
{
    RRSettingsKey *key = NULL;
    if (rr_settings_open_key(music_store, RR_SCHEMA_KEY, true, &key) != RR_OK) return false;
    uint32_t previous = (uint32_t)music_choice;
    RRStatus status = rr_feature_value_get(key, "RR95RaceMusicSource", &previous, false);
    if (status == RR_OK) status = rr_feature_value_put(key, "RR95RaceMusicSource", (uint32_t)choice, false);
    if (status == RR_OK) status = rr_settings_flush(music_store);
    if (status != RR_OK) rr_feature_value_put(key, "RR95RaceMusicSource", previous, false);
    else music_choice = choice;
    rr_settings_close_key(key);
    return status == RR_OK;
}

bool rr95_race_music_select(int choice)
{
    if (!music_enabled || !music_store || choice < RR_RACE_MUSIC_PC_MIDI || choice >= RR_RACE_MUSIC_COUNT ||
        (choice == RR_RACE_MUSIC_3DO && !rr95_race_music_available()) ||
        (choice == RR_RACE_MUSIC_PS1 && !rr95_ps1_music_available()) ||
        (choice == RR_RACE_MUSIC_BAND && !rr95_band_songs_available()) ||
        (choice == RR_RACE_MUSIC_CUSTOM && !rr95_custom_songs_available())
        ) return false;
    return save_choice(choice);
}

bool rr95_race_music_remember_playing(void)
{
    int disc;
    return music_enabled && rr95_race_music_now(&disc, NULL, NULL, NULL) && disc >= 0 && save_choice(disc);
}

static float soft_clip(float value)
{
    float magnitude = fabsf(value);
    if (magnitude <= 0.75f) return value;
    float shaped = 0.75f + 0.25f * tanhf((magnitude - 0.75f) / 0.25f);
    return value < 0 ? -shaped : shaped;
}

/* Return the prefix of this block in which the new song must not advance. */
static uint32_t mix_lead(float *stereo, uint32_t frames)
{
    if (!lead.pcm) return 0;
    if (lead.paused) return frames;
    uint32_t wait = lead.cursor < lead.music_at ? lead.music_at - lead.cursor : 0;
    uint32_t n = lead.end - lead.cursor;
    if (n > frames) n = frames;
    uint32_t silent = lead.cursor < lead.sound_at ? lead.sound_at - lead.cursor : 0;
    if (silent < n) {
        const int16_t *src = lead.pcm + (size_t)(lead.cursor + silent - lead.sound_at) * 2;
        for (uint32_t i = silent * 2; i < n * 2; ++i) stereo[i] += *src++ * lead.gain;
    }
    lead.cursor += n;
    if (lead.cursor == lead.end) lead.pcm = NULL;
    InterlockedExchange(&lead_ms, lead.pcm ? (LONG)((uint64_t)lead.cursor * 1000 / kOutRate) : -1);
    return wait < frames ? wait : frames;
}

static void music_mix(void *user, float *stereo, uint32_t frames)
{
    (void)user;
    EnterCriticalSection(&music_lock);
    int16_t samples[kMixBlock * 2];
    uint32_t done = mix_lead(stereo, frames);
    while (playing && !paused && done < frames) {
        uint32_t count = frames - done;
        if (count > kMixBlock) count = kMixBlock;
        if (fade_total && count > fade_left) count = fade_left;
        if (!count) { playing = false; break; }
        if (band_mode) band_render(samples, count);
        else if (ps1_mode) rr95_ps1_render(current_ps1_song, samples, (int)count);
        else rr95_3do_render(current_song, samples, (int)count);
        for (uint32_t i = 0; i < count; ++i) {
            float gain = playback_gain;
            if (fade_total) gain *= (float)fade_left-- / (float)fade_total;
            /* Retain the reference output's gain, soft knee and PCM quantization. */
            for (unsigned channel = 0; channel < 2; ++channel) {
                float value = soft_clip(samples[i * 2 + channel] * (gain / 32768.0f));
                int16_t pcm = (int16_t)(value * 32767.0f);
                stereo[(done + i) * 2 + channel] += pcm / 32768.0f;
            }
        }
        done += count;
        if (!band_mode && loop_frames) {
            course_frames += count;
            if (course_frames >= loop_frames) {
                course_frames %= loop_frames;
                if (!fade_total) track_ended = true;
            }
        }
        if (fade_total && !fade_left) playing = false;
    }
    LeaveCriticalSection(&music_lock);
}

static void stop_locked(void)
{
    band_cancel_entry_locked();
    playing = paused = track_ended = false;
    course_frames = loop_frames = 0;
    fade_left = fade_total = 0;
    band_retire(band_current);
    band_retire(band_next);
    band_current = band_next = NULL;
    band_mode = band_active = band_want_next = ps1_mode = band_skip = false;
    band_force = -1;
    ++band_generation;
    now_source = now_song = -1;
}

void rr95_race_music_stop(void)
{
    if (!lock_ready) return;
    EnterCriticalSection(&music_lock);
    stop_locked();
    BandSong *dead = band_collect_retired();
    LeaveCriticalSection(&music_lock);
    band_free(dead);
}

static float music_level(void)
{
    unsigned level = g_aMixerRows[MIXER_ROW_GAME_MUSIC][MIXER_LEVEL] *
                     g_aMixerRows[MIXER_ROW_MASTER][MIXER_LEVEL] / 100;
    return level > 100 ? 1.0f : level / 100.0f;
}

static bool music_muted(void)
{
    return (BYTE)g_aMixerRows[MIXER_ROW_MASTER][MIXER_MUTED] || (BYTE)g_aMixerRows[MIXER_ROW_GAME_MUSIC][MIXER_MUTED];
}

static bool music_output(void)
{
    if (!music_mixer) {
        music_mixer = shim_audio_mixer();
        if (!music_mixer) return false;
        rr_mixer_set_generator(music_mixer, music_mix, NULL);
    }
    return true;
}

bool rr95_race_music_lead_in(const int16_t *pcm, uint32_t frames, unsigned delay_ms, unsigned music_ms)
{
    uint64_t delay = ((uint64_t)delay_ms * kOutRate + 999) / 1000;
    uint64_t at = ((uint64_t)music_ms * kOutRate + 999) / 1000;
    if (!lock_ready || !pcm || !frames || at > frames || delay + frames > UINT32_MAX || !music_output()) return false;
    unsigned level = g_aMixerRows[MIXER_ROW_MASTER][MIXER_LEVEL] * g_aMixerRows[MIXER_ROW_EFFECTS][MIXER_LEVEL];
    bool muted = (BYTE)g_aMixerRows[MIXER_ROW_MASTER][MIXER_MUTED] || (BYTE)g_aMixerRows[MIXER_ROW_EFFECTS][MIXER_MUTED];
    EnterCriticalSection(&music_lock);
    stop_locked();
    lead.pcm = pcm;
    lead.cursor = 0;
    lead.sound_at = (uint32_t)delay;
    lead.music_at = lead.sound_at + (uint32_t)at;
    lead.end = lead.sound_at + frames;
    lead.gain = muted ? 0 : (level > 10000 ? 10000 : level) / (10000.0f * 32768.0f);
    lead.paused = false;
    InterlockedExchange(&lead_ms, 0);
    LeaveCriticalSection(&music_lock);
    return true;
}

int rr95_race_music_lead_ms(void) { return (int)InterlockedCompareExchange(&lead_ms, 0, 0); }

void rr95_race_music_cancel_lead(void)
{
    if (!lock_ready) return;
    EnterCriticalSection(&music_lock);
    lead.pcm = NULL;
    InterlockedExchange(&lead_ms, -1);
    LeaveCriticalSection(&music_lock);
}

static void note_now(int source, int song)
{
    if (lock_ready) EnterCriticalSection(&music_lock);
    now_source = source;
    now_song = song;
    ++now_serial;
    if (lock_ready) LeaveCriticalSection(&music_lock);
}

static bool band_output(void)
{
    if (!music_output()) return false;
    if (!band_wake) band_wake = CreateEventA(NULL, FALSE, FALSE, NULL);
    if (band_wake && !band_thread) {
        band_quit = 0;
        band_thread = CreateThread(NULL, 0, band_worker, NULL, 0, NULL);
    }
    return band_thread != NULL;
}

static void band_publish(BandSong *song, const bool bad[BAND_SONG_COUNT])
{
    int index = song->index;
    EnterCriticalSection(&music_lock);
    stop_locked();
    band_mode = band_active = band_want_next = true;
    memcpy(band_bad, bad, sizeof band_bad);
    band_current = song;
    band_position = (uint64_t)song->start << 16;
    band_last = index;
    playback_gain = music_level();
    playing = true;
    now_source = band_source;
    now_song = index;
    ++now_serial;
    uint32_t frames = song->frames, rate = song->rate;
    float gain = playback_gain;
    LeaveCriticalSection(&music_lock);
    SetEvent(band_wake);
    shim_log("race music: band song %s, %u frames at %u Hz, gain %.3f", band_names[index], frames, rate, gain);
}

static int band_start(int want, uint32_t initial, uint32_t start_ms)
{
    bool present[BAND_SONG_COUNT];
    memcpy(present, active_bands(), sizeof present);
    if (!race_discs[band_source]) {
        shim_log("race music: no band songs in %s, using PC MIDI", band_directory);
        return 0;
    }
    if (music_muted()) {
        shim_log("race music: game music is muted, so the band songs stay off");
        note_now(band_source, want >= 0 && want < BAND_SONG_COUNT && present[want] ? want : 0);
        return 1;
    }
    EnterCriticalSection(&music_lock);
    if (!band_seed) band_seed = GetTickCount() ^ GetCurrentProcessId() << 16;
    LeaveCriticalSection(&music_lock);
    bool bad[BAND_SONG_COUNT] = {false};
    BandSong *song = NULL;
    int index = -1;
    while (!song) {
        EnterCriticalSection(&music_lock);
        bool wanted = want >= 0 && want < BAND_SONG_COUNT && present[want];
        if (wanted) index = want;
        else index = rr95_band_song_pick(band_last, present, BAND_SONG_COUNT, &band_seed);
        want = -1;
        LeaveCriticalSection(&music_lock);
        if (index < 0) {
            shim_log("race music: no band song could be read, using PC MIDI");
            return 0;
        }
        song = band_load(index, initial, true, wanted ? start_ms : 0);
        if (!song) {
            shim_log("race music: band song %s could not be read, skipped for this race", band_names[index]);
            bad[index] = true;
            present[index] = false;
        }
    }
    if (!band_output()) {
        band_free(song);
        shim_log("race music: band output unavailable, using PC MIDI");
        return 0;
    }
    band_publish(song, bad);
    return 1;
}

static uint32_t skip_frames(uint32_t ms, uint32_t loop)
{
    uint64_t frames = (uint64_t)ms * kOutRate / 1000;
    return loop && frames < loop ? (uint32_t)frames : 0;
}

/* Nothing mixes the song until playing is set, so the skip renders outside the lock. */
static void skip_render(void *song, bool ps1, uint32_t frames)
{
    int16_t scratch[kMixBlock * 2];
    for (uint32_t done = 0; done < frames;) {
        int count = frames - done < kMixBlock ? (int)(frames - done) : kMixBlock;
        if (ps1) rr95_ps1_render(song, scratch, count);
        else rr95_3do_render(song, scratch, count);
        done += (uint32_t)count;
    }
}

static int ps1_start(int course, uint32_t start_ms)
{
    const char *name = rr95_ps1_music_name(course);
    if (!name || !rr95_ps1_music_available()) {
        shim_log("race music: PS1 music disabled, incomplete or course %d unsupported, using PC MIDI", course);
        return 0;
    }
    RRPS1Song *loaded = rr95_ps1_music_load(course);
    if (!loaded) {
        shim_log("race music: invalid PS1 %s.SEQ or RACE_V22.VH/.VB, using PC MIDI", name);
        return 0;
    }
    EnterCriticalSection(&music_lock);
    RRPS1Song *previous = current_ps1_song;
    current_ps1_song = loaded;
    LeaveCriticalSection(&music_lock);
    rr95_ps1_free(previous);
    if (music_muted()) {
        shim_log("race music: game music is muted, so PS1 %s stays off", name);
        note_now(RR_RACE_MUSIC_PS1, course);
        return 1;
    }
    if (!music_output()) {
        shim_log("race music: SDL audio unavailable, using PC MIDI");
        return 0;
    }
    EnterCriticalSection(&music_lock);
    rr95_ps1_rewind(current_ps1_song);
    uint32_t skip = skip_frames(start_ms, (uint32_t)rr95_ps1_loop_frames(current_ps1_song));
    LeaveCriticalSection(&music_lock);
    skip_render(current_ps1_song, true, skip);
    EnterCriticalSection(&music_lock);
    playback_gain = music_level();
    loop_frames = (uint32_t)rr95_ps1_loop_frames(current_ps1_song);
    course_frames = skip;
    ps1_mode = playing = true;
    now_source = RR_RACE_MUSIC_PS1;
    now_song = course;
    ++now_serial;
    LeaveCriticalSection(&music_lock);
    shim_log("race music: PS1 %s.SEQ, shared RACE_V22 bank, %d frames per loop, gain %.3f", name,
             rr95_ps1_loop_frames(current_ps1_song), playback_gain);
    return 1;
}

static int tdo_start(int course, uint32_t start_ms)
{
    if (course < 0 || course >= 5) {
        shim_log("race music: no 3DO song for course %d, using PC MIDI", course);
        return 0;
    }
    if (!rr95_race_music_available()) {
        shim_log("race music: incomplete 3DO music files in %s, using PC MIDI", music_directory);
        return 0;
    }
    if (!current_song || loaded_course != course) {
        char bank[MAX_PATH], sequence[MAX_PATH];
        int a = snprintf(bank, sizeof bank, "%s/%s.SCON", music_directory, song_names[course]);
        int b = snprintf(sequence, sizeof sequence, "%s/%s.eams", music_directory, song_names[course]);
        RR3DOSong *loaded = a >= 0 && a < (int)sizeof bank && b >= 0 && b < (int)sizeof sequence
                          ? rr95_3do_load(bank, sequence) : NULL;
        if (!loaded) {
            shim_log("race music: missing or invalid %s.SCON/.eams in %s, using PC MIDI", song_names[course], music_directory);
            return 0;
        }
        EnterCriticalSection(&music_lock);
        RR3DOSong *previous = current_song;
        current_song = loaded;
        loaded_course = course;
        LeaveCriticalSection(&music_lock);
        rr95_3do_free(previous);
    }
    if (music_muted()) {
        shim_log("race music: game music is muted, so 3DO %s stays off", song_names[course]);
        note_now(RR_RACE_MUSIC_3DO, course);
        return 1;
    }
    if (!music_output()) {
        shim_log("race music: SDL audio unavailable, using PC MIDI");
        return 0;
    }
    float factor = music_level();
    EnterCriticalSection(&music_lock);
    rr95_3do_rewind(current_song);
    uint32_t skip = skip_frames(start_ms, (uint32_t)rr95_3do_loop_frames(current_song));
    LeaveCriticalSection(&music_lock);
    skip_render(current_song, false, skip);
    EnterCriticalSection(&music_lock);
    loop_frames = (uint32_t)rr95_3do_loop_frames(current_song);
    course_frames = skip;
    playback_gain = song_gains[course] * factor;
    playing = true;
    now_source = RR_RACE_MUSIC_3DO;
    now_song = course;
    ++now_serial;
    LeaveCriticalSection(&music_lock);
    shim_log("race music: 3DO %s, %d frames per loop, gain %.3f", song_names[course],
             rr95_3do_loop_frames(current_song), playback_gain);
    return 1;
}

static int start_source(int source, int song, uint32_t initial, uint32_t start_ms)
{
    if (source == RR_RACE_MUSIC_PS1) return ps1_start(song, start_ms);
    if (source == RR_RACE_MUSIC_3DO) return tdo_start(song, start_ms);
    if (rr95_music_is_band(source)) {
        EnterCriticalSection(&music_lock);
        band_source = source;
        LeaveCriticalSection(&music_lock);
        return band_start(song, initial, start_ms);
    }   return 0;
}

void rr95_race_music_pick_up(int source, int song, uint32_t position_ms)
{
    resume.source = source;
    resume.song = song;
    resume.position_ms = position_ms;
}

bool rr95_race_music_midi_pick_up(int *song, uint32_t *position_ms)
{
    if (midi_resume.source < 0) return false;
    *song = midi_resume.song;
    *position_ms = midi_resume.position_ms;
    midi_resume.source = -1;
    return true;
}

static bool resume_valid(int source, int song)
{
    if (rr95_music_is_band(source)) return song >= 0 && song < BAND_SONG_COUNT && (source == RR_RACE_MUSIC_CUSTOM ? race_custom : race_bands)[song];
    if (source == RR_RACE_MUSIC_PC_MIDI) return song >= 0 && song <= 5;
    return song >= 0 && song < 5;
}

int rr95_race_music_start(int course)
{
    rr95_race_music_cancel_lead();
    rr95_race_music_stop();
    race_course = course;
    midi_resume.source = -1;
    int want = resume.source, song = resume.song;
    uint32_t position = resume.position_ms;
    resume.source = -1;
    if (!music_enabled) return 0;
    race_catalog_refresh();
    if (want >= 0 && (want != music_choice || !resume_valid(want, song))) {
        shim_log("race music: saved disc %d song %d is not on the selected disc, starting as usual", want, song);
        want = -1;
    }
    if (want == RR_RACE_MUSIC_PC_MIDI) {
        midi_resume.source = want;
        midi_resume.song = song;
        midi_resume.position_ms = position;
        note_now(RR_RACE_MUSIC_PC_MIDI, song);
        shim_log("race music: resuming PC MIDI song %d at %u ms", song, position);
        return 0;
    }
    if (want >= 0) {
        int handled = start_source(want, song, BAND_RING_FRAMES, position);
        if (handled) {
            shim_log("race music: resumed disc %d song %d at %u ms", want, song, position);
            return handled;
        }
        shim_log("race music: saved disc %d song %d could not start, starting as usual", want, song);
    }
    int index = rr95_music_is_band(music_choice) ? -1 : course;
    int handled = music_choice ? start_source(music_choice, index, BAND_RING_FRAMES, 0) : 0;
    if (!handled) note_now(RR_RACE_MUSIC_PC_MIDI, course);
    return handled;
}

static bool band_skip_to(int song)
{
    EnterCriticalSection(&music_lock);
    bool live = band_mode && band_active && playing && band_thread && band_wake;
    if (live) {
        band_retire(band_next);
        band_next = NULL;
        band_force = song;
        band_skip = band_want_next = true;
        ++band_generation;
    }
    LeaveCriticalSection(&music_lock);
    if (live) {
        SetEvent(band_wake);
        shim_log("race music: band song %d requested, the current song plays until it is ready", song);
    }
    return live;
}

static RRMusicPlay band_request_entry(int *song, void (*stop_midi)(void))
{
    if (!rr95_race_disc_available(band_source)) return RR_MUSIC_FAILED;
    EnterCriticalSection(&music_lock);
    band_cancel_entry_locked();
    if (!band_seed) band_seed = GetTickCount() ^ GetCurrentProcessId() << 16;
    if (*song < 0 || *song >= BAND_SONG_COUNT || !active_bands()[*song])
        *song = rr95_band_song_pick(band_last, active_bands(), BAND_SONG_COUNT, &band_seed);
    LeaveCriticalSection(&music_lock);
    if (*song < 0) return RR_MUSIC_FAILED;
    if (music_muted()) {
        if (stop_midi) stop_midi();
        rr95_race_music_stop();
        note_now(band_source, *song);
        return RR_MUSIC_ACCEPTED;
    }
    if (!band_output()) return RR_MUSIC_FAILED;
    EnterCriticalSection(&music_lock);
    memset(band_entry.bad, 0, sizeof band_entry.bad);
    band_entry.index = *song;
    band_entry.state = ENTRY_QUEUED;
    LeaveCriticalSection(&music_lock);
    SetEvent(band_wake);
    return RR_MUSIC_LOADING;
}

RRMusicPlay rr95_band_finish_entry(void (*stop_midi)(void))
{
    if (!lock_ready) return RR_MUSIC_FAILED;
    bool bad[BAND_SONG_COUNT];
    EnterCriticalSection(&music_lock);
    if (band_entry.state != ENTRY_DONE) {
        RRMusicPlay result = band_entry.state == ENTRY_IDLE ? RR_MUSIC_FAILED : RR_MUSIC_LOADING;
        LeaveCriticalSection(&music_lock);
        return result;
    }
    BandSong *song = band_entry.ready;
    memcpy(bad, band_entry.bad, sizeof bad);
    band_entry.ready = NULL;
    band_entry.state = ENTRY_IDLE;
    LeaveCriticalSection(&music_lock);
    if (!song) {
        shim_log("race music: no playable band song, keeping the current disc");
        return RR_MUSIC_FAILED;
    }
    /* Native MIDI teardown can call rr95_race_music_stop. Claim the song first. */
    if (stop_midi) stop_midi();
    if (music_muted()) {
        rr95_race_music_stop();
        note_now(band_source, song->index);
        band_free(song);
    } else band_publish(song, bad);
    return RR_MUSIC_ACCEPTED;
}

RRMusicPlay rr95_race_music_play(int source, int* song, void (*stop_midi)(void))
{
    if (!lock_ready || !music_enabled || !song) return RR_MUSIC_FAILED;
    if (rr95_music_is_band(source)) {
        if (band_active && band_source != source) {
            if (stop_midi) stop_midi();
            rr95_race_music_stop();
        }
        if (band_source == source && band_skip_to(*song)) return RR_MUSIC_ACCEPTED;
        EnterCriticalSection(&music_lock);
        band_source = source;
        LeaveCriticalSection(&music_lock);
        return band_request_entry(song, stop_midi);
    }
    if (stop_midi) stop_midi();
    rr95_race_music_stop();
    return start_source(source, *song, BAND_REFILL_FRAMES * 2, 0) ? RR_MUSIC_ACCEPTED : RR_MUSIC_FAILED;
}

void rr95_race_music_note_midi(int song) { note_now(RR_RACE_MUSIC_PC_MIDI, song); }
int rr95_race_music_course(void) { return race_course; }

void rr95_race_music_order(RRMusicOrder order, bool repeat)
{
    if (!lock_ready) return;
    EnterCriticalSection(&music_lock);
    playlist_order = order;
    repeat_track = repeat;
    if (band_active && !band_skip) {
        band_retire(band_next);
        band_next = NULL;
        ++band_generation;
        band_wake_worker();
    }
    LeaveCriticalSection(&music_lock);
}

bool rr95_race_music_now(int *source, int *song, uint32_t *serial, RRMusicClock *clock)
{
    if (!lock_ready) return false;
    EnterCriticalSection(&music_lock);
    if (source) *source = now_source;
    if (song) *song = now_song;
    if (serial) *serial = now_serial;
    if (clock) {
        clock->elapsed_ms = band_mode && band_current ?
            (uint32_t)((band_position >> 16) * 1000 / band_current->rate) :
            (uint32_t)((uint64_t)course_frames * 1000 / kOutRate);
        clock->ended = track_ended;
        track_ended = false;
    }
    LeaveCriticalSection(&music_lock);
    return true;
}

int rr95_band_songs_present(int source, bool* present, int count)
{
    bool all[BAND_SONG_COUNT] = { false };
    int found = 0;
    if (rr95_music_is_band(source)) {
        if (lock_ready && catalog_ready) {
            EnterCriticalSection(&music_lock);
            memcpy(all, source == RR_RACE_MUSIC_CUSTOM ? race_custom : race_bands, sizeof all);
            if (band_active && band_source == source)
                for (int i = 0; i < BAND_SONG_COUNT; ++i) all[i] = all[i] && !band_bad[i];
            LeaveCriticalSection(&music_lock);
        }
        else band_present(all, source);
    }
    for (int i = 0; i < BAND_SONG_COUNT; ++i) found += all[i];
    for (int i = 0; i < count; ++i) present[i] = i < BAND_SONG_COUNT && all[i];
    return found;
}

uint32_t rr95_band_song_length_ms(void)
{
    uint32_t ms = 0;
    if (!lock_ready) return 0;
    EnterCriticalSection(&music_lock);
    if (band_mode && band_current && band_current->rate)
        ms = (uint32_t)((uint64_t)band_current->frames * 1000 / band_current->rate);
    LeaveCriticalSection(&music_lock);
    return ms;
}

const char *rr95_band_song_file(int index)
{
    return index >= 0 && index < BAND_SONG_COUNT ? band_names[index] : NULL;
}

int rr95_race_music_pause(void)
{
    if (!lock_ready) return 0;
    EnterCriticalSection(&music_lock);
    int handled = playing;
    if (handled) paused = true;
    if (lead.pcm) lead.paused = true;
    LeaveCriticalSection(&music_lock);
    return handled;
}

int rr95_race_music_resume(void)
{
    if (!lock_ready) return 0;
    EnterCriticalSection(&music_lock);
    int handled = playing;
    if (handled) paused = false;
    if (lead.pcm) lead.paused = false;
    LeaveCriticalSection(&music_lock);
    return handled;
}

void rr95_race_music_fade(void)
{
    if (!lock_ready) return;
    EnterCriticalSection(&music_lock);
    if (paused) playing = paused = false;
    else if (playing) fade_left = fade_total = kOutRate * 600 / 1000;
    LeaveCriticalSection(&music_lock);
}

void rr95_race_music_shutdown(void)
{
    rr95_race_music_cancel_lead();
    if (music_mixer) rr_mixer_set_generator(music_mixer, NULL, NULL);
    music_mixer = NULL;
    rr95_race_music_stop();
    if (band_thread) {
        band_quit = 1;
        SetEvent(band_wake);
        WaitForSingleObject(band_thread, INFINITE);
        CloseHandle(band_thread);
        band_thread = NULL;
    }
    if (band_wake) CloseHandle(band_wake);
    band_wake = NULL;
    rr95_3do_free(current_song);
    rr95_ps1_free(current_ps1_song);
    current_ps1_song = NULL;
    rr95_ps1_music_shutdown();
    current_song = NULL;
    loaded_course = -1;
    if (lock_ready) DeleteCriticalSection(&music_lock);
    lock_ready = music_enabled = catalog_ready = false;
    music_store = NULL;
}
