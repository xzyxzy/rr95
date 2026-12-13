#ifndef _INC_TCHAR
#define _INC_TCHAR

#include <windows.h>

#define _T(x) x
#define _TEXT(x) x
#define _tcslen strlen
#define _tcscpy strcpy
#define _tcscmp strcmp
#define _tcsicmp strcasecmp
#define _stprintf sprintf
#define _sntprintf snprintf

#endif
