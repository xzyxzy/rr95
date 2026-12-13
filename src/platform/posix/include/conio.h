#ifndef _INC_CONIO
#define _INC_CONIO

#include <windows.h>

RR95_EXTERN_C_BEGIN

int _getch(void);
int _kbhit(void);
#define getch _getch
#define kbhit _kbhit

RR95_EXTERN_C_END

#endif
