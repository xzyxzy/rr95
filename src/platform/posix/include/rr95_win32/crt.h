#ifndef RR95_WIN32_CRT_H
#define RR95_WIN32_CRT_H

#pragma GCC system_header

#include <limits.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <alloca.h>
#include <time.h>

#ifdef __cplusplus
extern "C" {
#endif

#define _MAX_PATH 260
#define _MAX_DRIVE 3
#define _MAX_DIR 256
#define _MAX_FNAME 256
#define _MAX_EXT 256

#define _O_RDONLY O_RDONLY
#define _O_WRONLY O_WRONLY
#define _O_RDWR O_RDWR
#define _O_APPEND O_APPEND
#define _O_CREAT O_CREAT
#define _O_TRUNC O_TRUNC
#define _O_EXCL O_EXCL
#define _O_BINARY 0
#define _O_TEXT 0
#ifndef O_BINARY
#define O_BINARY 0
#endif
#ifndef O_TEXT
#define O_TEXT 0
#endif
#define _S_IREAD S_IRUSR
#define _S_IWRITE S_IWUSR
#define _S_IFDIR S_IFDIR
#define _S_IFREG S_IFREG
#define _SH_DENYNO 0x40
#define _SH_DENYRW 0x10
#define _SH_DENYWR 0x20
#define _SH_DENYRD 0x30
#define _A_NORMAL 0x00
#define _A_RDONLY 0x01
#define _A_HIDDEN 0x02
#define _A_SYSTEM 0x04
#define _A_SUBDIR 0x10
#define _A_ARCH 0x20

extern int __argc;
extern char **__argv;

#define _stricmp strcasecmp
#define _strnicmp strncasecmp
#define _strcmpi strcasecmp
#define stricmp strcasecmp
#define strnicmp strncasecmp
#define strcmpi strcasecmp
#define _strdup strdup
#define _snprintf snprintf
#define _vsnprintf vsnprintf
#define _alloca alloca
#define _fileno fileno
#define _isatty isatty
#define _getpid getpid
#define _unlink(p) rr95_posix_unlink(p)
#define _rmdir(p) rr95_posix_rmdir(p)
#define _chdir(p) rr95_posix_chdir(p)
#define _getcwd(b, n) rr95_posix_getcwd(b, n)
#define _mkdir(p) rr95_posix_mkdir(p, 0777)
#define _access(p, m) rr95_posix_access(p, m)
#define _open(...) rr95_posix_open(__VA_ARGS__)
#define _sopen(p, f, s, ...) rr95_posix_open(p, f, ##__VA_ARGS__)
#define _close close
#define _read read
#define _write write
#define _lseek lseek
#define _dup dup
#define _tell(fd) lseek(fd, 0, SEEK_CUR)
#define _putenv putenv
#define _strupr rr95_strupr
#define _strlwr rr95_strlwr
#define strupr rr95_strupr
#define strlwr rr95_strlwr
#define _itoa rr95_itoa
#define _ltoa rr95_itoa
#define _ultoa rr95_ultoa
#define _splitpath rr95_splitpath
#define _makepath rr95_makepath
#define _fullpath rr95_fullpath
/* The Windows C library's generator: the same sequence for a seed and the same 15-bit range. */
#undef RAND_MAX
#define RAND_MAX 0x7fff
#define rand rr95_rand
#define srand rr95_srand
#define _filelength rr95_filelength
#define _filelengthi64 rr95_filelength64
#define _lseeki64 lseek
#define _telli64(fd) lseek(fd, 0, SEEK_CUR)
#define _findfirst rr95_findfirst
#define _findnext rr95_findnext
#define _findclose rr95_findclose

struct _finddata_t {
    unsigned attrib;
    time_t time_create;
    time_t time_access;
    time_t time_write;
    uint32_t size;
    char name[260];
};

char *rr95_strupr(char *text);
char *rr95_strlwr(char *text);
char *rr95_itoa(long value, char *buffer, int radix);
char *rr95_ultoa(unsigned long value, char *buffer, int radix);
void rr95_splitpath(const char *path, char *drive, char *dir, char *fname, char *ext);
void rr95_makepath(char *path, const char *drive, const char *dir, const char *fname, const char *ext);
char *rr95_fullpath(char *out, const char *path, size_t size);
int rr95_rand(void);
void rr95_srand(unsigned int seed);
long rr95_filelength(int fd);
long long rr95_filelength64(int fd);
intptr_t rr95_findfirst(const char *pattern, struct _finddata_t *data);
int rr95_findnext(intptr_t handle, struct _finddata_t *data);
int rr95_findclose(intptr_t handle);

FILE *rr95_posix_fopen(const char *path, const char *mode);
FILE *rr95_posix_freopen(const char *path, const char *mode, FILE *stream);
int rr95_posix_open(const char *path, int flags, ...);
int rr95_posix_access(const char *path, int mode);
int rr95_posix_remove(const char *path);
int rr95_posix_rename(const char *from, const char *to);
int rr95_posix_link(const char *from, const char *to);
int rr95_posix_unlink(const char *path);
int rr95_posix_rmdir(const char *path);
int rr95_posix_mkdir(const char *path, mode_t mode);
int rr95_posix_chdir(const char *path);
char *rr95_posix_getcwd(char *buffer, size_t size);
int rr95_posix_stat(const char *path, struct stat *out);

#ifndef RR95_POSIX_PATHS_IMPLEMENTATION
#define fopen rr95_posix_fopen
#define freopen rr95_posix_freopen
#define open rr95_posix_open
#define access rr95_posix_access
#define remove rr95_posix_remove
#define rename rr95_posix_rename
#define link rr95_posix_link
#define unlink rr95_posix_unlink
#define rmdir rr95_posix_rmdir
#define chdir rr95_posix_chdir
#define getcwd rr95_posix_getcwd
#define mkdir rr95_posix_mkdir
#define stat(p, s) rr95_posix_stat(p, s)
#define SDL_LoadPNG rr95_posix_SDL_LoadPNG
#define SDL_SavePNG rr95_posix_SDL_SavePNG
#define SDL_LoadBMP rr95_posix_SDL_LoadBMP
#define SDL_SaveBMP rr95_posix_SDL_SaveBMP
#define SDL_LoadWAV rr95_posix_SDL_LoadWAV
#define SDL_LoadFile rr95_posix_SDL_LoadFile
#define SDL_IOFromFile rr95_posix_SDL_IOFromFile
#define SDL_GetPathInfo rr95_posix_SDL_GetPathInfo
#define SDL_CreateDirectory rr95_posix_SDL_CreateDirectory
#define SDL_RemovePath rr95_posix_SDL_RemovePath
#endif

#ifdef __cplusplus
}
#endif

#endif
