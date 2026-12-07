// The C runtime's strings, data and functions in the retail image.
// STRING: ROADRASH 0x0047819c
// "\0"

// STRING: ROADRASH 0x004781a0
// L"\0"

// GLOBAL: ROADRASH 0x004626f0
// ___lookuptable

// GLOBAL: ROADRASH 0x00463000
// ___xc_a

// GLOBAL: ROADRASH 0x00463008
// ___xc_z

// GLOBAL: ROADRASH 0x0046300c
// ___xi_a

// GLOBAL: ROADRASH 0x00463018
// ___xi_z

// The ctype.h macros in CHEATS.C and ROSTERUI.C give the PDB typed records for LIBCMT's _pctype and
// __mb_cur_max under these C names; LIBCMT's own objects carry only the publics __pctype and ___mb_cur_max.
// GLOBAL: ROADRASH 0x00477ae8
// _pctype

// GLOBAL: ROADRASH 0x00477cf4
// __mb_cur_max

// GLOBAL: ROADRASH 0x00477cf8
// ___decimal_point

// GLOBAL: ROADRASH 0x00477d00
// __umaskval

// GLOBAL: ROADRASH 0x00477d04
// __osver

// GLOBAL: ROADRASH 0x00477d08
// __winver

// GLOBAL: ROADRASH 0x00477d0c
// __winmajor

// GLOBAL: ROADRASH 0x00477d10
// __winminor

// GLOBAL: ROADRASH 0x00477d14
// __argc

// GLOBAL: ROADRASH 0x00477d18
// __argv

// GLOBAL: ROADRASH 0x00477d20
// __environ

// GLOBAL: ROADRASH 0x00477d24
// ___initenv

// GLOBAL: ROADRASH 0x00477d28
// __wenviron

// GLOBAL: ROADRASH 0x00477d30
// __pgmptr

// GLOBAL: ROADRASH 0x00477d38
// __exitflag

// PERSPQUAD's double divide adds an S_GDATA32 record named _adjust_fdiv to the PDB.
// The public symbol remains __adjust_fdiv at the same address; reccmp uses the data record's name.
// GLOBAL: ROADRASH 0x00477eac
// _adjust_fdiv

// GLOBAL: ROADRASH 0x00477eb0
// __FPinit

// GLOBAL: ROADRASH 0x00477eb8
// __FPmtterm

// GLOBAL: ROADRASH 0x00477ec0
// _iob

// GLOBAL: ROADRASH 0x00478140
// __cflush

// GLOBAL: ROADRASH 0x00478144
// __NLG_Destination

// GLOBAL: ROADRASH 0x00478154
// __aenvptr

// GLOBAL: ROADRASH 0x00478160
// ___error_mode

// GLOBAL: ROADRASH 0x00478164
// ___app_type

// GLOBAL: ROADRASH 0x0047816c
// __newmode

// GLOBAL: ROADRASH 0x00478188
// ___nullstring

// GLOBAL: ROADRASH 0x0047818c
// ___wnullstring

// GLOBAL: ROADRASH 0x00478190
// ___tlsindex

// GLOBAL: ROADRASH 0x004781a8
// __locktable

// GLOBAL: ROADRASH 0x00478268
// __stdbuf

// GLOBAL: ROADRASH 0x00478270
// ___badioinfo

// GLOBAL: ROADRASH 0x00478468
// __cfltcvt_tab

// GLOBAL: ROADRASH 0x00478488
// ___lc_handle

// GLOBAL: ROADRASH 0x004784a0
// ___lc_codepage

// GLOBAL: ROADRASH 0x004787e8
// __sys_errlist

// GLOBAL: ROADRASH 0x00478898
// __sys_nerr

// GLOBAL: ROADRASH 0x004788a0
// __XcptActTab

// GLOBAL: ROADRASH 0x00478918
// __First_FPE_Indx

// GLOBAL: ROADRASH 0x0047891c
// __Num_FPE

// GLOBAL: ROADRASH 0x00478930
// __mbctype

// GLOBAL: ROADRASH 0x00478a34
// ___mbcodepage

// GLOBAL: ROADRASH 0x00478a38
// ___mblcid

// GLOBAL: ROADRASH 0x00478a40
// ___mbulinfo

// GLOBAL: ROADRASH 0x00478e38
// __adbgmsg

// GLOBAL: ROADRASH 0x00478f10
// __commode

// GLOBAL: ROADRASH 0x00478f1c
// ?__pInconsistency@@3P6AXXZA

// GLOBAL: ROADRASH 0x00478f30
// __timezone

// GLOBAL: ROADRASH 0x00478f34
// __daylight

// GLOBAL: ROADRASH 0x00478f98
// __days

// GLOBAL: ROADRASH 0x00479048
// __fmode

// GLOBAL: ROADRASH 0x0049e6a0
// ?_pnhHeap@@3P6AHI@ZA

// GLOBAL: ROADRASH 0x004c80a8
// __nhandle

// GLOBAL: ROADRASH 0x004c80b0
// ___pioinfo

// GLOBAL: ROADRASH 0x004c81b0
// __crtheap

// GLOBAL: ROADRASH 0x004c81b4
// __acmdln

// GLOBAL: ROADRASH 0x004c81b8
// __nstream

// GLOBAL: ROADRASH 0x004c81bc
// ___piob

// GLOBAL: ROADRASH 0x004c91c0
// ___onexitend

// GLOBAL: ROADRASH 0x004c91c4
// ___onexitbegin

// LIBRARY: ROADRASH 0x00455d90
// _free

// LIBRARY: ROADRASH 0x00455db0
// _malloc

// LIBRARY: ROADRASH 0x00455dd0
// __nh_malloc

// LIBRARY: ROADRASH 0x00455e10
// __heap_alloc

// LIBRARY: ROADRASH 0x00455e30
// _sprintf

// LIBRARY: ROADRASH 0x00455ea0
// _srand

// LIBRARY: ROADRASH 0x00455eb0
// _rand

// LIBRARY: ROADRASH 0x00455ee0
// __isctype

// LIBRARY: ROADRASH 0x00455f80
// __cinit

// LIBRARY: ROADRASH 0x00455fb0
// _exit

// LIBRARY: ROADRASH 0x00455fd0
// __exit

// LIBRARY: ROADRASH 0x00456080
// __lockexit

// LIBRARY: ROADRASH 0x00456090
// __unlockexit

// LIBRARY: ROADRASH 0x004560c0
// _puts

// LIBRARY: ROADRASH 0x00456160
// __fwrite_lk

// LIBRARY: ROADRASH 0x004562e0
// _strtol

// LIBRARY: ROADRASH 0x0045654c
// __ftol

// adj_fdiv.obj, the runtime's FDIV workaround routines, has no caller in the
// game; the Makefile pulls it with -INCLUDE:__adj_fdiv_m32 (CRT_PULL).
// LIBRARY: ROADRASH 0x00456580
// _fdiv_main_routine

// LIBRARY: ROADRASH 0x00456697
// __adj_fdiv_r

// LIBRARY: ROADRASH 0x00456b36
// __fdivp_sti_st

// LIBRARY: ROADRASH 0x00456b49
// __fdivrp_sti_st

// LIBRARY: ROADRASH 0x00456b5c
// __adj_fdiv_m32

// LIBRARY: ROADRASH 0x00456ba8
// __adj_fdiv_m64

// LIBRARY: ROADRASH 0x00456bf4
// __adj_fdiv_m16i

// LIBRARY: ROADRASH 0x00456c28
// __adj_fdiv_m32i

// LIBRARY: ROADRASH 0x00456c5c
// __adj_fdivr_m32

// LIBRARY: ROADRASH 0x00456ca8
// __adj_fdivr_m64

// LIBRARY: ROADRASH 0x00456cf4
// __adj_fdivr_m16i

// LIBRARY: ROADRASH 0x00456d28
// __adj_fdivr_m32i

// LIBRARY: ROADRASH 0x00456d5c
// __safe_fdiv

// LIBRARY: ROADRASH 0x00456d71
// __safe_fdivr

// LIBRARY: ROADRASH 0x00456d86
// __fprem_common

// LIBRARY: ROADRASH 0x00456f8c
// __adj_fprem

// LIBRARY: ROADRASH 0x0045703e
// __fprem1_common

// LIBRARY: ROADRASH 0x00457244
// __adj_fprem1

// LIBRARY: ROADRASH 0x004572f9
// __safe_fprem

// LIBRARY: ROADRASH 0x004572ff
// __safe_fprem1

// LIBRARY: ROADRASH 0x00457305
// __adj_fpatan

// LIBRARY: ROADRASH 0x00457308
// __adj_fptan

// LIBRARY: ROADRASH 0x00457310
// __fpmath

// LIBRARY: ROADRASH 0x00457330
// __fpclear

// LIBRARY: ROADRASH 0x00457340
// __cfltcvt_init

// LIBRARY: ROADRASH 0x00457380
// _strcspn

// LIBRARY: ROADRASH 0x004573c0
// __strnicmp

// LIBRARY: ROADRASH 0x00457490
// _realloc

// LIBRARY: ROADRASH 0x00457500
// __alldiv

// LIBRARY: ROADRASH 0x004575b0
// _strncmp

// LIBRARY: ROADRASH 0x004575f0
// _fclose

// LIBRARY: ROADRASH 0x00457630
// __fclose_lk

// LIBRARY: ROADRASH 0x00457690
// __fsopen

// LIBRARY: ROADRASH 0x004576d0
// _fopen

// LIBRARY: ROADRASH 0x004576f0
// _strpbrk

// LIBRARY: ROADRASH 0x00457730
// _strrchr

// LIBRARY: ROADRASH 0x00457760
// _fread

// LIBRARY: ROADRASH 0x004577a0
// __fread_lk

// LIBRARY: ROADRASH 0x004578f0
// _fprintf

// LIBRARY: ROADRASH 0x00457940
// ___initstdio

// LIBRARY: ROADRASH 0x00457a10
// ___endstdio

// LIBRARY: ROADRASH 0x00457a30
// _sscanf

// LIBRARY: ROADRASH 0x00457a80
// _getenv

// LIBRARY: ROADRASH 0x00457ab0
// __getenv_lk

// LIBRARY: ROADRASH 0x00457b50
// _strerror

// LIBRARY: ROADRASH 0x00457bc0
// _vsprintf

// LIBRARY: ROADRASH 0x00457c30
// _strchr

// LIBRARY: ROADRASH 0x00457c50
// _strncpy

// LIBRARY: ROADRASH 0x00457c80
// ??2@YAPAXI@Z

// LIBRARY: ROADRASH 0x00457c90
// ??3@YAXPAX@Z

// LIBRARY: ROADRASH 0x00457ca0
// __global_unwind2

// LIBRARY: ROADRASH 0x00457ce2
// __local_unwind2

// LIBRARY: ROADRASH 0x00457d4a
// __abnormal_termination

// LIBRARY: ROADRASH 0x00457d6d
// __NLG_Notify1

// LIBRARY: ROADRASH 0x00457d76
// __NLG_Notify

// LIBRARY: ROADRASH 0x00457d90
// ?_JumpToContinuation@@YGXPAXPAUEHRegistrationNode@@@Z

// LIBRARY: ROADRASH 0x00457dd0
// ?_CallMemberFunction0@@YGXPAX0@Z

// LIBRARY: ROADRASH 0x00457de0
// ?_CallMemberFunction1@@YGXPAX00@Z

// LIBRARY: ROADRASH 0x00457df0
// ?_CallMemberFunction2@@YGXPAX00H@Z

// LIBRARY: ROADRASH 0x00457e00
// ?_UnwindNestedFrames@@YGXPAUEHRegistrationNode@@PAUEHExceptionRecord@@@Z

// LIBRARY: ROADRASH 0x00457e60
// ___CxxFrameHandler

// LIBRARY: ROADRASH 0x00457ea0
// ?_CallCatchBlock2@@YAPAXPAUEHRegistrationNode@@PBU_s_FuncInfo@@PAXHK@Z

// LIBRARY: ROADRASH 0x00457f40
// ?_CallSETranslator@@YAHPAUEHExceptionRecord@@PAUEHRegistrationNode@@PAX2PBU_s_FuncInfo@@H1@Z

// LIBRARY: ROADRASH 0x00458090
// _memmove

// LIBRARY: ROADRASH 0x004581e0
// _time

// LIBRARY: ROADRASH 0x00458240
// __beginthreadex

// LIBRARY: ROADRASH 0x00458380
// __endthreadex

// LIBRARY: ROADRASH 0x00458560
// __amsg_exit

// LIBRARY: ROADRASH 0x00458590
// __heap_init

// LIBRARY: ROADRASH 0x004585b0
// __callnewh

// LIBRARY: ROADRASH 0x004585f0
// __flsbuf

// LIBRARY: ROADRASH 0x00458740
// __output

// LIBRARY: ROADRASH 0x00459230
// __mtinit

// LIBRARY: ROADRASH 0x00459290
// __initptd

// LIBRARY: ROADRASH 0x004592b0
// __getptd

// LIBRARY: ROADRASH 0x00459320
// __freeptd

// LIBRARY: ROADRASH 0x004593d0
// ___crtGetStringTypeA

// LIBRARY: ROADRASH 0x00459500
// __mtinitlocks

// LIBRARY: ROADRASH 0x00459530
// __lock

// LIBRARY: ROADRASH 0x004595a0
// __unlock

// LIBRARY: ROADRASH 0x004595c0
// __lock_file

// LIBRARY: ROADRASH 0x00459600
// __lock_file2

// LIBRARY: ROADRASH 0x00459630
// __unlock_file

// LIBRARY: ROADRASH 0x00459670
// __unlock_file2

// LIBRARY: ROADRASH 0x004596a0
// __stbuf

// LIBRARY: ROADRASH 0x00459740
// __ftbuf

// LIBRARY: ROADRASH 0x00459780
// __lseek

// LIBRARY: ROADRASH 0x00459800
// __lseek_lk

// LIBRARY: ROADRASH 0x00459890
// __ioinit

// LIBRARY: ROADRASH 0x00459a70
// __dosmaperr

// LIBRARY: ROADRASH 0x00459af0
// __errno

// LIBRARY: ROADRASH 0x00459b00
// ___doserrno

// LIBRARY: ROADRASH 0x00459b10
// __write

// LIBRARY: ROADRASH 0x00459b90
// __write_lk

// LIBRARY: ROADRASH 0x00459d90
// __fflush_lk

// LIBRARY: ROADRASH 0x00459dd0
// __flush

// LIBRARY: ROADRASH 0x00459e40
// __flushall

// LIBRARY: ROADRASH 0x00459f10
// _toupper

// LIBRARY: ROADRASH 0x00459f60
// __toupper_lk

// LIBRARY: ROADRASH 0x0045a050
// __setdefaultprecision

// LIBRARY: ROADRASH 0x0045a070
// __ms_p5_test_fdiv

// LIBRARY: ROADRASH 0x0045a0c0
// __ms_p5_mp_test_fdiv

// LIBRARY: ROADRASH 0x0045a1e0
// __forcdecpt

// LIBRARY: ROADRASH 0x0045a250
// __cropzeros

// LIBRARY: ROADRASH 0x0045a2b0
// __positive

// LIBRARY: ROADRASH 0x0045a2d0
// __fassign

// LIBRARY: ROADRASH 0x0045a320
// __cftoe

// LIBRARY: ROADRASH 0x0045a490
// __cftof

// LIBRARY: ROADRASH 0x0045a5c0
// __cftog

// LIBRARY: ROADRASH 0x0045a670
// __cfltcvt

// LIBRARY: ROADRASH 0x0045a710
// _tolower

// LIBRARY: ROADRASH 0x0045a760
// __tolower_lk

// LIBRARY: ROADRASH 0x0045a850
// __close

// LIBRARY: ROADRASH 0x0045a8c0
// __close_lk

// LIBRARY: ROADRASH 0x0045a950
// __freebuf

// LIBRARY: ROADRASH 0x0045a990
// __openfile

// LIBRARY: ROADRASH 0x0045aba0
// __getstream

// LIBRARY: ROADRASH 0x0045ac90
// __filbuf

// LIBRARY: ROADRASH 0x0045ad90
// __read

// LIBRARY: ROADRASH 0x0045ae10
// __read_lk

// LIBRARY: ROADRASH 0x0045b040
// _calloc

// LIBRARY: ROADRASH 0x0045b0a0
// __fcloseall

// LIBRARY: ROADRASH 0x0045b140
// __input

// LIBRARY: ROADRASH 0x0045bea0
// __mbsnbicoll

// LIBRARY: ROADRASH 0x0045bee0
// ___wtomb_environ

// LIBRARY: ROADRASH 0x0045bf70
// ___InternalCxxFrameHandler

// LIBRARY: ROADRASH 0x0045c450
// ___FrameUnwindToState

// LIBRARY: ROADRASH 0x0045c9e0
// __CallSettingFrame@12

// LIBRARY: ROADRASH 0x0045ca30
// ___loctotime_t

// LIBRARY: ROADRASH 0x0045cb10
// __XcptFilter

// LIBRARY: ROADRASH 0x0045cc98
// __except_handler3

// LIBRARY: ROADRASH 0x0045cd55
// __seh_longjmp_unwind@4

// LIBRARY: ROADRASH 0x0045cd70
// __ismbblead

// LIBRARY: ROADRASH 0x0045cdd0
// __setenvp

// LIBRARY: ROADRASH 0x0045ceb0
// __setargv

// LIBRARY: ROADRASH 0x0045d130
// ___crtGetEnvironmentStringsA

// LIBRARY: ROADRASH 0x0045d2d0
// __setmbcp

// LIBRARY: ROADRASH 0x0045d5e0
// ___initmbctable

// LIBRARY: ROADRASH 0x0045d5f0
// __FF_MSGBANNER

// LIBRARY: ROADRASH 0x0045d630
// __NMSG_WRITE

// LIBRARY: ROADRASH 0x0045d820
// __getbuf

// LIBRARY: ROADRASH 0x0045d870
// __isatty

// LIBRARY: ROADRASH 0x0045d8a0
// _wctomb

// LIBRARY: ROADRASH 0x0045d8d0
// __wctomb_lk

// LIBRARY: ROADRASH 0x0045d970
// __aulldiv

// LIBRARY: ROADRASH 0x0045d9e0
// __aullrem

// LIBRARY: ROADRASH 0x0045da60
// __alloc_osfhnd

// LIBRARY: ROADRASH 0x0045dbb0
// __set_osfhnd

// LIBRARY: ROADRASH 0x0045dc60
// __free_osfhnd

// LIBRARY: ROADRASH 0x0045dd00
// __get_osfhandle

// LIBRARY: ROADRASH 0x0045dd50
// __lock_fhandle

// LIBRARY: ROADRASH 0x0045ddc0
// __unlock_fhandle

// LIBRARY: ROADRASH 0x0045ddf0
// __commit

// LIBRARY: ROADRASH 0x0045dea0
// ___crtLCMapStringA

// LIBRARY: ROADRASH 0x0045e100
// __control87

// LIBRARY: ROADRASH 0x0045e140
// __controlfp

// LIBRARY: ROADRASH 0x0045e2a0
// __fptrap

// LIBRARY: ROADRASH 0x0045e2b0
// __ZeroTail

// LIBRARY: ROADRASH 0x0045e320
// __IncMan

// LIBRARY: ROADRASH 0x0045e390
// __RoundMan

// LIBRARY: ROADRASH 0x0045e440
// __CopyMan

// LIBRARY: ROADRASH 0x0045e460
// __FillZeroMan

// LIBRARY: ROADRASH 0x0045e470
// __IsZeroMan

// LIBRARY: ROADRASH 0x0045e490
// __ShrMan

// LIBRARY: ROADRASH 0x0045e540
// __ld12cvt

// LIBRARY: ROADRASH 0x0045e710
// __ld12tod

// LIBRARY: ROADRASH 0x0045e730
// __ld12tof

// LIBRARY: ROADRASH 0x0045e750
// __atodbl

// LIBRARY: ROADRASH 0x0045e790
// __atoflt

// LIBRARY: ROADRASH 0x0045e7d0
// __fptostr

// LIBRARY: ROADRASH 0x0045e860
// __fltout2

// LIBRARY: ROADRASH 0x0045e8f0
// ___dtold

// LIBRARY: ROADRASH 0x0045e9b0
// __open

// LIBRARY: ROADRASH 0x0045e9d0
// __sopen

// LIBRARY: ROADRASH 0x0045ee30
// __allmul

// LIBRARY: ROADRASH 0x0045ee70
// _mbtowc

// LIBRARY: ROADRASH 0x0045eeb0
// __mbtowc_lk

// LIBRARY: ROADRASH 0x0045efc0
// _isspace

// LIBRARY: ROADRASH 0x0045eff0
// __ungetc_lk

// LIBRARY: ROADRASH 0x0045f080
// ___crtCompareStringA

// LIBRARY: ROADRASH 0x0045f3a0
// ___crtsetenv

// LIBRARY: ROADRASH 0x0045f6f0
// ?__CxxUnhandledExceptionFilter@@YGJPAU_EXCEPTION_POINTERS@@@Z

// LIBRARY: ROADRASH 0x0045f750
// ?__CxxRestoreUnhandledExceptionFilter@@YAXXZ

// LIBRARY: ROADRASH 0x0045f760
// ?terminate@@YAXXZ

// LIBRARY: ROADRASH 0x0045f7e0
// ?_inconsistency@@YAXXZ

// LIBRARY: ROADRASH 0x0045f860
// ?_ValidateRead@@YAHPBXI@Z

// LIBRARY: ROADRASH 0x0045f880
// ?_ValidateWrite@@YAHPAXI@Z

// LIBRARY: ROADRASH 0x0045f8a0
// ?_ValidateExecute@@YAHP6GHXZ@Z

// LIBRARY: ROADRASH 0x0045f8c0
// ___tzset

// LIBRARY: ROADRASH 0x0045fb80
// __isindst

// LIBRARY: ROADRASH 0x0045fc50
// ___crtMessageBoxA

// LIBRARY: ROADRASH 0x0045fcf0
// _abort

// LIBRARY: ROADRASH 0x0045fd10
// _raise

// LIBRARY: ROADRASH 0x0045ff30
// _strncat

// LIBRARY: ROADRASH 0x0045ff70
// ___addl

// LIBRARY: ROADRASH 0x0045ffa0
// ___add_12

// LIBRARY: ROADRASH 0x00460010
// ___shl_12

// LIBRARY: ROADRASH 0x00460050
// ___shr_12

// LIBRARY: ROADRASH 0x00460090
// ___mtold12

// LIBRARY: ROADRASH 0x00460180
// ___strgtold12

// LIBRARY: ROADRASH 0x004608d0
// _$I10_OUTPUT

// LIBRARY: ROADRASH 0x00460c70
// __chsize_lk

// LIBRARY: ROADRASH 0x00460db0
// __mbschr

// LIBRARY: ROADRASH 0x00460e70
// __strdup

// LIBRARY: ROADRASH 0x00460ea0
// __onexit

// LIBRARY: ROADRASH 0x00460f30
// _atexit

// LIBRARY: ROADRASH 0x00460f90
// _atol

// LIBRARY: ROADRASH 0x00461040
// ___ld12mul

// LIBRARY: ROADRASH 0x004612f0
// ___multtenpow12

// LIBRARY: ROADRASH 0x00461370
// __setmode_lk

// LIBRARY: ROADRASH 0x004613e0
// __chkstk

// LIBRARY: ROADRASH 0x00461410
// _strlen

// LIBRARY: ROADRASH 0x00461490
// _strcpy

// LIBRARY: ROADRASH 0x00461498
// _strcat

// LIBRARY: ROADRASH 0x00461580
// __msize

// LIBRARY: ROADRASH 0x004615a0
// _filelength

// LIBRARY: ROADRASH 0x00461640
// _access
