#ifndef RR95_UPSTREAM_DECLARATIONS_H
#define RR95_UPSTREAM_DECLARATIONS_H

#include <windows.h>
#include <ddraw.h>
#include <time.h>

/* Declarations omitted by the VC2 matching source but required by modern C compilers.
 * Keep record tags opaque so this does not change the imported headers' include order. */
struct AnimShape;
struct ArchiveImage;
struct AudioEvent;
struct BikerFileSlot;
struct BikerFrame;
struct CollisionBox;
struct EdgeBlock;
struct Entity;
struct EntityTemplate;
struct EventRecord;
struct MenuControl;
struct ObjList;
struct PooledAlloc;
struct Racer;
struct RacerSpec;
struct RenderNode;
struct RenderSlot;
struct ResourceDirectory;
struct RoadTile;
struct ShapeFrame;
struct SoundEffect;
struct TileHazard;
struct TileView;
struct TrafficVehicle;

char *__fastcall BuildAssetPath(const char *pszDirectory, const char *pszName, const char *pszExtension);
DWORD __fastcall LoadBitmapToSurface(const char *pszPath, int nWidth, int nHeight, LPDIRECTDRAWSURFACE pSurface);
char __fastcall CreateOffscreenSurfaces(DDSURFACEDESC *pDesc, int nScale, BYTE bDoubleBuffer);
DWORD __fastcall PlayVideoClip(const char *pszVideo, int nVariants, DWORD dwFlags);
void __fastcall StopMusicThread(char bShutdownDevice);
BOOL CALLBACK DialupWarningDialogProc(HWND hWnd, UINT nMsg, WPARAM wParam, LPARAM lParam);

void __fastcall BroadcastNetworkMessage(int nExcluded, DWORD dwTag, const void *pData, DWORD dwSize);
int __fastcall ProcessNetworkMessage(int nClient, const void *pData, DWORD dwTag, DWORD dwSize, DWORD dwFlags);
int __fastcall LoadRacerPositionData(struct Entity *pEntity, struct RacerSpec *pState);
void __fastcall SyncRacerState(struct Racer *pBike);
void __fastcall SendCopAnnouncement(DWORD dwValue);
struct Racer *__fastcall FindRacerInProximity(struct Racer *pRacer, char bAhead, int nRange);
char __fastcall HasRaceInvitation(struct Racer *pRacer);
int __fastcall AbsDifference(int nA, int nB);
void __fastcall SetRandomSeed(unsigned int nSeed);
int __fastcall SeededRandomStub(int *pSeed);

struct Entity *__fastcall AllocateEntity(struct ObjList *pPool, struct EntityTemplate *pTemplate,
                                         int nLane, int nOffset, struct RoadTile *pOwner);
struct Entity *__fastcall CreateEntity(struct ObjList *pPool, struct EntityTemplate *pTemplate,
                                       int nLane, int nOffset, struct RoadTile *pOwner);
void __fastcall ProcessTrafficZoneRecord(struct EventRecord *pRecord, struct RoadTile *pTile);
int __fastcall GetSurfaceHeightAtOffset(struct RoadTile *pTile, int nLane, int nZ);
void __fastcall HandleTileHazardCollision(struct Entity *pEntity, struct TileHazard *pHazard,
                                         struct CollisionBox *pBounds);
void __fastcall SetTrafficSpacing(signed char bValue);
DWORD __fastcall GetTrafficVehicleFlags(char bType);
void __fastcall UpdateTrafficVehicle(struct TrafficVehicle *pEntity);
void __fastcall UpdatePassiveEntityMotion(struct Entity *pRacer);

void __fastcall DispatchRoadsideByTileType(struct TileView *pView, int nSide);
void __fastcall EmitForkInnerSides(struct RenderSlot *pSlot);
void __fastcall EmitBuildingFront(struct TileView *pView, int nSide);
void __fastcall EmitBuildingRoof(struct TileView *pView, int nSide);
void __fastcall EmitCrossStreetSpriteRun(struct TileView *pView, int nSide);
void __fastcall EmitEdgeBlockQuads(struct EdgeBlock *pBlock);
void __fastcall EmitEdgeFacePair(struct TileView *pView, int nSide, int nSource);
void __fastcall EmitHillBands(struct TileView *pView, int nPairs, int nSide);
void __fastcall EmitHillEdgeSpriteRun(struct TileView *pView, int nSide);
void __fastcall EmitHillMedianFace(struct TileView *pViewA, struct TileView *pViewB);
void __fastcall EmitRoadEdgeTileRun(struct TileView *pView, int nSide);
void __fastcall EmitRoadShoulderStrip(struct TileView *pView, int nSide);
void __fastcall EmitRoadsideFlatQuad(struct TileView *pView, int nSide);
void __fastcall EmitRoadsideWallRun(struct TileView *pView, int nSide);
void __fastcall EmitTunnelArchQuads(struct TileView *pView);
void __fastcall EmitTunnelPortalQuads(struct TileView *pView);
struct RenderNode *__fastcall FindHillBandLodClamped(struct TileView *pView, int nSide, POINT *pCorners,
                                                    int nSlot, int nMinSize);
int __fastcall GetSideStripCount(struct TileView *pView);
void __fastcall FixupDataPointers(struct AnimShape *pChunk);
struct ShapeFrame *__fastcall SelectShapeFrameRecord(struct AnimShape *pShape, int nFrame);

extern BYTE g_bPoolArenaEnabled;
DWORD *__fastcall PoolAlloc(unsigned int nBytes);
void __fastcall PoolFree(void *pAllocation);
DWORD __fastcall AllocPooledBuffer(DWORD dwSize, BYTE bFlags, DWORD **ppBuffer, struct PooledAlloc *pRecord);
void __fastcall FreePooledBuffer(struct PooledAlloc *pRecord);
void __fastcall ResetPooledAlloc(struct PooledAlloc *pRecord);
BYTE *__fastcall GetArchiveBlockAddress(const void *pBase, DWORD dwOffset);
void __fastcall PreloadRequestTableChunks(struct ResourceDirectory *pDirectory);
void *__fastcall OpenMappedFile(const char *pszPath, HANDLE *phFile, HANDLE *phMapping);
void __fastcall CloseMappedFile(const void *pView, HANDLE hFile, HANDLE hMapping);
#if defined(_WIN64)
DWORD *__fastcall ReadArchiveFile(const char *pszPath, struct ArchiveImage *pImage, char bPreferVxd);
#else
DWORD *__fastcall ReadArchiveFile(const char *pszPath, DWORD dwImage, char bPreferVxd);
#endif
void __fastcall ReleaseArchiveFile(struct ArchiveImage *pImage);
DWORD __fastcall FreeAssetCache(void *pArchiveNode);
int __fastcall SeekResource(DWORD dwTag, int nId);
void *__fastcall GetMafLeaf(DWORD dwEntry, DWORD dwTable, DWORD dwLeaf);
DWORD *__fastcall LoadMafFamilyChunk(int nFamily, DWORD **ppBuffer);
void __fastcall AllocMafScratchBuffer(char bAllocate);
unsigned __stdcall MafStreamThread(void *pParam);
int __fastcall ReadBikerSpriteFile(const char *pszName, struct BikerFileSlot *pAllocation,
                                  struct BikerFrame *pFrames, int nCount);
DWORD __fastcall crc32(BYTE *pBytes, DWORD *pnSize, DWORD *pdwCrc);
int __fastcall explode(DWORD (__fastcall *pfnRead)(void *, DWORD *, DWORD *),
                       void (__fastcall *pfnWrite)(void *, DWORD *, DWORD *),
                       void *pWorkspace, DWORD *pContext);
int __fastcall implode(DWORD (__fastcall *pfnRead)(void *, DWORD *, DWORD *),
                       void (__fastcall *pfnWrite)(void *, DWORD *, DWORD *),
                       void *pWorkspace, DWORD *pContext, DWORD *pType, DWORD *pDictSize);

void __fastcall ApplyEngineAudio(struct Racer *pRacer);
void __fastcall RouteAudioStream(struct Entity *pRacer, int nChannel);
void __fastcall ControlCarEngineStream(struct Entity *pRacer, int nChannel);
void __fastcall CalculateAudioProperties(struct Racer *pRacer, struct AudioEvent *pEvent,
                                         int *pFrequency, int *pVolume, int *pPan);
int __fastcall CheckAudioStreamStatus(struct SoundEffect *pTrack);
void __fastcall ControlAudioStream(struct SoundEffect *pTrack, int nFrequency, int nVolume, int nPan);
void __fastcall PlayAudioStream(struct SoundEffect *pTrack, int nVolume, int nPan, int nFrequency, DWORD dwFlags);

int __fastcall SubmitChatText(struct MenuControl *pControl);
BYTE __fastcall TranslateControlId(DWORD dwId);
void __fastcall BuildStatusLineText(DWORD dwFlags);
void __fastcall DrawDialogText(HWND hWnd, char *pszText, UINT nFormat, DWORD dwFlags);
void __fastcall DrawTextWithEffects(HWND hWnd, HDC hDc, COLORREF color, char *pszText);
int __fastcall BikeTypeToModelNameId(BYTE bType);
char *__fastcall FormatWeight(int nWeight);
void __fastcall RefreshDialogFocus(HWND hWnd);

#endif
