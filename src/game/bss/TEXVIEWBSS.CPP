// TEXVIEW.C's uninitialized globals, in retail's order.
extern "C" {
#include "../TEXTURE.H"
#include <stdlib.h>
#include <conio.h>
#include "../DYNFRAME.H"

// GLOBAL: ROADRASH 0x00482bf8
TextureRow g_aTextureRightEdge[TEXTURE_ROW_COUNT];
// GLOBAL: ROADRASH 0x00484278
TextureSpanFn g_pfnTextureSpan;
}
