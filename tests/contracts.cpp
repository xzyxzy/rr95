#include <type_traits>
#include "rr95/settings.h"
#include "rr95/renderer.h"
#include "rr95/platform.h"
#include "rr95/keycodes.h"
#include "rr95/status.h"

#if defined(_WINDOWS_) || defined(SDL_MAJOR_VERSION)
#error Public contracts must not include Windows or SDL
#endif

static_assert(std::is_standard_layout<RRPlatformApi>::value, "C platform table");
static_assert(std::is_standard_layout<RRRendererApi>::value, "C renderer table");
static_assert(std::is_standard_layout<RRSurfaceMap>::value, "C surface view");
static_assert(std::is_standard_layout<RREvent>::value, "C event record");
static_assert(sizeof(RRColor) == 4, "Explicit palette channels");

extern "C" int rr95_cpp_contract_checks(void)
{
    return 0;
}
