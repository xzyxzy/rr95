#ifndef RR95_COMPAT_COURSE_ASSETS_NATIVE_H
#define RR95_COMPAT_COURSE_ASSETS_NATIVE_H

#include "ASSETTAB.H"

struct IndexedArchive;
struct RenderNode;

int rr95_load_asset_table(struct IndexedArchive *archive, AssetTableEntry *table, int required);
void rr95_clear_asset_table(AssetTableEntry *table);
struct RenderNode *rr95_load_roadside_cel(struct IndexedArchive *archive, int id, DWORD flags);
void ShutdownGlobalAssets(void);
void FreeCourseData(void);

#endif
