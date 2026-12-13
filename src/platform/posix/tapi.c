#include "internal.h"

#include <tapi.h>
#include "system_alloc.h"

/* There is no telephony on this platform; every line call reports that no driver exists,
 * the same answer Windows gives on a PC without a modem. */

LONG WINAPI lineInitialize(LPHLINEAPP app, HINSTANCE instance, LINECALLBACK callback, LPCSTR name, LPDWORD devices)
{
    (void)instance, (void)callback, (void)name;
    if (app) *app = NULL;
    if (devices) *devices = 0;
    return (LONG)LINEERR_NODRIVER;
}

LONG WINAPI lineShutdown(HLINEAPP app)
{
    (void)app;
    return (LONG)LINEERR_NODRIVER;
}

LONG WINAPI lineNegotiateAPIVersion(HLINEAPP app, DWORD device, DWORD low, DWORD high, LPDWORD version,
                                    LPLINEEXTENSIONID extension)
{
    (void)app, (void)device, (void)low, (void)high, (void)extension;
    if (version) *version = 0;
    return (LONG)LINEERR_NODRIVER;
}

LONG WINAPI lineGetDevCapsA(HLINEAPP app, DWORD device, DWORD api_version, DWORD ext_version, LPLINEDEVCAPS caps)
{
    (void)app, (void)device, (void)api_version, (void)ext_version, (void)caps;
    return (LONG)LINEERR_NODRIVER;
}

LONG WINAPI lineGetAddressCapsA(HLINEAPP app, DWORD device, DWORD address, DWORD api_version, DWORD ext_version,
                                LPLINEADDRESSCAPS caps)
{
    (void)app, (void)device, (void)address, (void)api_version, (void)ext_version, (void)caps;
    return (LONG)LINEERR_NODRIVER;
}

LONG WINAPI lineGetAddressStatusA(HLINE line, DWORD address, LPLINEADDRESSSTATUS status)
{
    (void)line, (void)address, (void)status;
    return (LONG)LINEERR_NODRIVER;
}

LONG WINAPI lineGetCallStatus(HCALL call, LPLINECALLSTATUS status)
{
    (void)call, (void)status;
    return (LONG)LINEERR_NODRIVER;
}

LONG WINAPI lineGetCountryA(DWORD country, DWORD api_version, LPLINECOUNTRYLIST list)
{
    (void)country, (void)api_version, (void)list;
    return (LONG)LINEERR_NODRIVER;
}

LONG WINAPI lineGetIconA(DWORD device, LPCSTR device_class, LPHICON icon)
{
    (void)device, (void)device_class;
    if (icon) *icon = NULL;
    return (LONG)LINEERR_NODRIVER;
}

LONG WINAPI lineGetIDA(HLINE line, DWORD address, HCALL call, DWORD select, LPVARSTRING id, LPCSTR device_class)
{
    (void)line, (void)address, (void)call, (void)select, (void)id, (void)device_class;
    return (LONG)LINEERR_NODRIVER;
}

LONG WINAPI lineGetTranslateCapsA(HLINEAPP app, DWORD api_version, LPLINETRANSLATECAPS caps)
{
    (void)app, (void)api_version, (void)caps;
    return (LONG)LINEERR_NODRIVER;
}

LONG WINAPI lineOpenA(HLINEAPP app, DWORD device, LPHLINE line, DWORD api_version, DWORD ext_version,
                      DWORD_PTR instance, DWORD privileges, DWORD media_modes, LPLINECALLPARAMS const params)
{
    (void)app, (void)device, (void)api_version, (void)ext_version, (void)instance, (void)privileges;
    (void)media_modes, (void)params;
    if (line) *line = NULL;
    return (LONG)LINEERR_NODRIVER;
}

LONG WINAPI lineClose(HLINE line)
{
    (void)line;
    return (LONG)LINEERR_NODRIVER;
}

LONG WINAPI lineMakeCallA(HLINE line, LPHCALL call, LPCSTR address, DWORD country, LPLINECALLPARAMS const params)
{
    (void)line, (void)address, (void)country, (void)params;
    if (call) *call = NULL;
    return (LONG)LINEERR_NODRIVER;
}

LONG WINAPI lineDialA(HCALL call, LPCSTR address, DWORD country)
{
    (void)call, (void)address, (void)country;
    return (LONG)LINEERR_NODRIVER;
}

LONG WINAPI lineAnswer(HCALL call, LPCSTR user_info, DWORD size)
{
    (void)call, (void)user_info, (void)size;
    return (LONG)LINEERR_NODRIVER;
}

LONG WINAPI lineDrop(HCALL call, LPCSTR user_info, DWORD size)
{
    (void)call, (void)user_info, (void)size;
    return (LONG)LINEERR_NODRIVER;
}

LONG WINAPI lineDeallocateCall(HCALL call)
{
    (void)call;
    return (LONG)LINEERR_NODRIVER;
}

LONG WINAPI lineSetCurrentLocation(HLINEAPP app, DWORD location)
{
    (void)app, (void)location;
    return (LONG)LINEERR_NODRIVER;
}

LONG WINAPI lineSetDevConfigA(DWORD device, LPVOID const config, DWORD size, LPCSTR device_class)
{
    (void)device, (void)config, (void)size, (void)device_class;
    return (LONG)LINEERR_NODRIVER;
}

LONG WINAPI lineSetStatusMessages(HLINE line, DWORD line_states, DWORD address_states)
{
    (void)line, (void)line_states, (void)address_states;
    return (LONG)LINEERR_NODRIVER;
}

LONG WINAPI lineTranslateAddressA(HLINEAPP app, DWORD device, DWORD api_version, LPCSTR address, DWORD card,
                                  DWORD options, LPLINETRANSLATEOUTPUT output)
{
    (void)app, (void)device, (void)api_version, (void)address, (void)card, (void)options, (void)output;
    return (LONG)LINEERR_NODRIVER;
}

LONG WINAPI lineTranslateDialogA(HLINEAPP app, DWORD device, DWORD api_version, HWND owner, LPCSTR address)
{
    (void)app, (void)device, (void)api_version, (void)owner, (void)address;
    return (LONG)LINEERR_NODRIVER;
}
