#ifndef RR_RENDERPOOL_H
#define RR_RENDERPOOL_H

// FlushRenderPool stores RENDER_LIST_END in word 3 (dwPlut) of the last render pool entry it submits, and
// BuildSceneRenderList stops at the entry whose word 3 equals it.
enum { RENDER_LIST_END = 0x40000000 };

#endif
