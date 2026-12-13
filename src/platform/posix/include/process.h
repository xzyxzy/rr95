#ifndef _INC_PROCESS
#define _INC_PROCESS

#include <windows.h>

RR95_EXTERN_C_BEGIN

typedef unsigned (__stdcall *_beginthreadex_proc_type)(void *);
typedef void (__cdecl *_beginthread_proc_type)(void *);

uintptr_t _beginthreadex(void *security, unsigned stack_size, _beginthreadex_proc_type start, void *argument,
                         unsigned flags, unsigned *thread_id);
void _endthreadex(unsigned code);
uintptr_t _beginthread(_beginthread_proc_type start, unsigned stack_size, void *argument);
void _endthread(void);

RR95_EXTERN_C_END

#endif
