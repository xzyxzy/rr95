#include "internal.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <fnmatch.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/xattr.h>
#include <unistd.h>
#include "system_alloc.h"

DWORD rr95_error_from_errno(int error)
{
    switch (error) {
    case 0: return ERROR_SUCCESS;
    case ENOENT: return ERROR_FILE_NOT_FOUND;
    case ENOTDIR: return ERROR_PATH_NOT_FOUND;
    case EACCES:
    case EPERM:
    case EROFS:
    case EISDIR: return ERROR_ACCESS_DENIED;
    case EEXIST: return ERROR_ALREADY_EXISTS;
    case ENOSPC: return ERROR_DISK_FULL;
    case EMFILE:
    case ENFILE: return ERROR_TOO_MANY_OPEN_FILES;
    case ENAMETOOLONG: return ERROR_FILENAME_EXCED_RANGE;
    case ENOTEMPTY: return ERROR_DIR_NOT_EMPTY;
    case EBUSY: return ERROR_BUSY;
    case ENOMEM: return ERROR_NOT_ENOUGH_MEMORY;
    case EINVAL: return ERROR_INVALID_PARAMETER;
    case EBADF: return ERROR_INVALID_HANDLE;
    case EXDEV: return ERROR_NOT_SAME_DEVICE;
    case EAGAIN: return ERROR_SHARING_VIOLATION;
    default: return ERROR_GEN_FAILURE;
    }
}

void rr95_set_errno_error(int error)
{
    SetLastError(rr95_error_from_errno(error));
}

static void set_missing_error(const char *native)
{
    char parent[4096];
    snprintf(parent, sizeof parent, "%s", native);
    char *slash = strrchr(parent, '/');
    if (slash && slash != parent) {
        *slash = 0;
        struct stat info;
        if (stat(parent, &info) || !S_ISDIR(info.st_mode)) {
            SetLastError(ERROR_PATH_NOT_FOUND);
            return;
        }
    }
    SetLastError(ERROR_FILE_NOT_FOUND);
}

static void set_path_error(const char *native, int error)
{
    if (error == ENOENT) set_missing_error(native);
    else rr95_set_errno_error(error);
}

void rr95_filetime_from_unix(int64_t seconds, long nanoseconds, FILETIME *out)
{
    uint64_t ticks = (uint64_t)(seconds + 11644473600LL) * 10000000u + (uint64_t)nanoseconds / 100u;
    out->dwLowDateTime = (DWORD)ticks;
    out->dwHighDateTime = (DWORD)(ticks >> 32);
}

int64_t rr95_unix_from_filetime(const FILETIME *time)
{
    uint64_t ticks = ((uint64_t)time->dwHighDateTime << 32) | time->dwLowDateTime;
    return (int64_t)(ticks / 10000000u) - 11644473600LL;
}

/* Hidden, system and archive have no POSIX bits, so they live in an extended attribute. */
#define STORED_ATTRIBUTES (FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM | FILE_ATTRIBUTE_ARCHIVE)
#define ATTRIBUTE_XATTR "user.rr95.attributes"

static DWORD attributes_of(const char *native, const struct stat *info)
{
    DWORD attributes = 0;
    if (S_ISDIR(info->st_mode)) attributes |= FILE_ATTRIBUTE_DIRECTORY;
    if (access(native, W_OK) && errno == EACCES) attributes |= FILE_ATTRIBUTE_READONLY;
    uint32_t stored;
    if (getxattr(native, ATTRIBUTE_XATTR, &stored, sizeof stored) == (ssize_t)sizeof stored) {
        attributes |= stored & STORED_ATTRIBUTES;
    } else if (!S_ISDIR(info->st_mode)) {
        attributes |= FILE_ATTRIBUTE_ARCHIVE;
    }
    return attributes ? attributes : FILE_ATTRIBUTE_NORMAL;
}

typedef struct RRFile {
    RRObject base;
    int fd;
    bool directory;
    bool delete_on_close;
    dev_t device;
    ino_t inode;
    unsigned access;
    DWORD share;
    struct RRFile *next_open;
    char path[4096];
} RRFile;

/* Windows share modes between this process's open handles: a handle's share mode limits what
 * later opens, renames and deletes of the same file may do, and the other way round. */
static pthread_mutex_t share_mutex = PTHREAD_MUTEX_INITIALIZER;
static RRFile *open_files;

static unsigned access_bits(DWORD desired)
{
    unsigned bits = 0;
    if (desired & (GENERIC_READ | GENERIC_ALL | GENERIC_EXECUTE | FILE_READ_DATA | FILE_EXECUTE)) {
        bits |= RR95_ACCESS_READ;
    }
    if (desired & (GENERIC_WRITE | GENERIC_ALL | FILE_WRITE_DATA | FILE_APPEND_DATA)) bits |= RR95_ACCESS_WRITE;
    if (desired & (GENERIC_ALL | DELETE)) bits |= RR95_ACCESS_DELETE;
    return bits;
}

static bool share_conflict(dev_t device, ino_t inode, unsigned access, DWORD share)
{
    for (RRFile *file = open_files; file; file = file->next_open) {
        if (file->device != device || file->inode != inode) continue;
        if (((access & RR95_ACCESS_READ) && !(file->share & FILE_SHARE_READ)) ||
            ((access & RR95_ACCESS_WRITE) && !(file->share & FILE_SHARE_WRITE)) ||
            ((access & RR95_ACCESS_DELETE) && !(file->share & FILE_SHARE_DELETE)) ||
            ((file->access & RR95_ACCESS_READ) && !(share & FILE_SHARE_READ)) ||
            ((file->access & RR95_ACCESS_WRITE) && !(share & FILE_SHARE_WRITE)) ||
            ((file->access & RR95_ACCESS_DELETE) && !(share & FILE_SHARE_DELETE))) {
            return true;
        }
    }
    return false;
}

bool rr95_share_permits(const char *native, unsigned access, DWORD share)
{
    struct stat info;
    if (!native || stat(native, &info)) return true;
    pthread_mutex_lock(&share_mutex);
    bool conflict = share_conflict(info.st_dev, info.st_ino, access, share);
    pthread_mutex_unlock(&share_mutex);
    return !conflict;
}

static void file_destroy(RRObject *object)
{
    RRFile *file = (RRFile *)object;
    pthread_mutex_lock(&share_mutex);
    for (RRFile **link = &open_files; *link; link = &(*link)->next_open) {
        if (*link == file) {
            *link = file->next_open;
            break;
        }
    }
    pthread_mutex_unlock(&share_mutex);
    if (file->fd >= 0) close(file->fd);
    if (file->delete_on_close) unlink(file->path);
}

/* Lists a new handle under share_mutex, after its descriptor is open. */
static void list_open_file(RRFile *file, DWORD desired, DWORD share)
{
    struct stat info;
    if (fstat(file->fd, &info)) return;
    file->device = info.st_dev;
    file->inode = info.st_ino;
    file->access = access_bits(desired);
    file->share = share;
    file->next_open = open_files;
    open_files = file;
}

static RRFile *file_from(HANDLE handle)
{
    RRFile *file = (RRFile *)rr95_object_from(handle, RR_OBJECT_FILE);
    if (!file) SetLastError(ERROR_INVALID_HANDLE);
    return file;
}

int rr95_file_descriptor(HANDLE handle);
int rr95_file_descriptor(HANDLE handle)
{
    RRFile *file = (RRFile *)rr95_object_from(handle, RR_OBJECT_FILE);
    return file ? file->fd : -1;
}

static HANDLE open_file(const char *native, DWORD desired, DWORD disposition, DWORD flags, DWORD share);

static HANDLE create_file(const char *native, DWORD desired, DWORD disposition, DWORD flags, DWORD share)
{
    pthread_mutex_lock(&share_mutex);
    struct stat info;
    unsigned wanted = access_bits(desired);
    if (disposition == CREATE_ALWAYS || disposition == TRUNCATE_EXISTING) wanted |= RR95_ACCESS_WRITE;
    if (!stat(native, &info) && share_conflict(info.st_dev, info.st_ino, wanted, share)) {
        pthread_mutex_unlock(&share_mutex);
        SetLastError(ERROR_SHARING_VIOLATION);
        return INVALID_HANDLE_VALUE;
    }
    HANDLE handle = open_file(native, desired, disposition, flags, share);
    pthread_mutex_unlock(&share_mutex);
    return handle;
}

static HANDLE open_file(const char *native, DWORD desired, DWORD disposition, DWORD flags, DWORD share)
{
    struct stat info;
    bool existed = stat(native, &info) == 0;
    if (existed && S_ISDIR(info.st_mode)) {
        if (!(flags & FILE_FLAG_BACKUP_SEMANTICS) || disposition == CREATE_NEW || disposition == CREATE_ALWAYS ||
            disposition == TRUNCATE_EXISTING) {
            SetLastError(ERROR_ACCESS_DENIED);
            return INVALID_HANDLE_VALUE;
        }
        bool writes = desired & (GENERIC_WRITE | GENERIC_ALL | FILE_WRITE_DATA | FILE_APPEND_DATA);
        if (writes && access(native, W_OK)) {
            rr95_set_errno_error(errno);
            return INVALID_HANDLE_VALUE;
        }
        int fd = open(native, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
        if (fd < 0) {
            rr95_set_errno_error(errno);
            return INVALID_HANDLE_VALUE;
        }
        RRFile *file = rr95_object_new(sizeof *file, RR_OBJECT_FILE, file_destroy);
        if (!file) {
            close(fd);
            return INVALID_HANDLE_VALUE;
        }
        file->fd = fd;
        file->directory = true;
        snprintf(file->path, sizeof file->path, "%s", native);
        list_open_file(file, desired, share);
        SetLastError(ERROR_SUCCESS);
        return file;
    }
    bool reads = desired & (GENERIC_READ | GENERIC_ALL | FILE_READ_DATA);
    bool writes = desired & (GENERIC_WRITE | GENERIC_ALL | FILE_WRITE_DATA | FILE_APPEND_DATA | DELETE);
    int mode = reads && writes ? O_RDWR : writes ? O_WRONLY : O_RDONLY;
    if ((desired & FILE_APPEND_DATA) && !(desired & (GENERIC_WRITE | GENERIC_ALL | FILE_WRITE_DATA))) mode |= O_APPEND;
    switch (disposition) {
    case CREATE_NEW: mode |= O_CREAT | O_EXCL; break;
    case CREATE_ALWAYS: mode |= O_CREAT | O_TRUNC; break;
    case OPEN_EXISTING: break;
    case OPEN_ALWAYS: mode |= O_CREAT; break;
    case TRUNCATE_EXISTING: mode |= O_TRUNC; break;
    default:
        SetLastError(ERROR_INVALID_PARAMETER);
        return INVALID_HANDLE_VALUE;
    }
    if ((mode & (O_CREAT | O_TRUNC)) && (mode & O_ACCMODE) == O_RDONLY) mode = (mode & ~O_ACCMODE) | O_RDWR;
    int fd = open(native, mode | O_CLOEXEC, 0666);
    if (fd < 0) {
        int error = errno;
        if (error == EEXIST) SetLastError(ERROR_FILE_EXISTS);
        else set_path_error(native, error);
        return INVALID_HANDLE_VALUE;
    }
    RRFile *file = rr95_object_new(sizeof *file, RR_OBJECT_FILE, file_destroy);
    if (!file) {
        close(fd);
        return INVALID_HANDLE_VALUE;
    }
    file->fd = fd;
    file->delete_on_close = (flags & FILE_FLAG_DELETE_ON_CLOSE) != 0;
    snprintf(file->path, sizeof file->path, "%s", native);
    list_open_file(file, desired | (file->delete_on_close ? DELETE : 0), share);
    SetLastError(existed && (disposition == CREATE_ALWAYS || disposition == OPEN_ALWAYS) ? ERROR_ALREADY_EXISTS
                                                                                       : ERROR_SUCCESS);
    return file;
}

HANDLE WINAPI rr95_native_CreateFileA(LPCSTR path, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES security,
                                      DWORD disposition, DWORD flags, HANDLE template_file);
HANDLE WINAPI rr95_native_CreateFileA(LPCSTR path, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES security,
                                      DWORD disposition, DWORD flags, HANDLE template_file)
{
    (void)security;
    (void)template_file;
    char native[4096];
    if (!path || !rr95_native_path(path, native, sizeof native)) {
        SetLastError(path ? ERROR_PATH_NOT_FOUND : ERROR_INVALID_PARAMETER);
        return INVALID_HANDLE_VALUE;
    }
    return create_file(native, access, disposition, flags, share);
}

RR95_WEAK HANDLE WINAPI CreateFileA(LPCSTR path, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES security,
                                    DWORD disposition, DWORD flags, HANDLE template_file)
{
    return rr95_native_CreateFileA(path, access, share, security, disposition, flags, template_file);
}

static bool narrow_path(LPCWSTR wide, char *out, size_t size)
{
    char utf8[4096];
    if (!wide || !WideCharToMultiByte(CP_UTF8, 0, wide, -1, utf8, sizeof utf8, NULL, NULL)) return false;
    return rr95_native_path(utf8, out, size);
}

HANDLE WINAPI CreateFileW(LPCWSTR path, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES security, DWORD disposition,
                          DWORD flags, HANDLE template_file)
{
    (void)security;
    (void)template_file;
    char native[4096];
    if (!narrow_path(path, native, sizeof native)) {
        SetLastError(ERROR_PATH_NOT_FOUND);
        return INVALID_HANDLE_VALUE;
    }
    return create_file(native, access, disposition, flags, share);
}

BOOL WINAPI ReadFile(HANDLE handle, LPVOID buffer, DWORD bytes, LPDWORD read_count, LPOVERLAPPED overlapped)
{
    RRFile *file = file_from(handle);
    if (read_count) *read_count = 0;
    if (!file) return FALSE;
    if (file->directory) {
        SetLastError(ERROR_ACCESS_DENIED);
        return FALSE;
    }
    size_t done = 0;
    off_t offset = overlapped ? (off_t)(((uint64_t)overlapped->OffsetHigh << 32) | overlapped->Offset) : 0;
    while (done < bytes) {
        ssize_t got = overlapped ? pread(file->fd, (char *)buffer + done, bytes - done, offset + (off_t)done)
                                 : read(file->fd, (char *)buffer + done, bytes - done);
        if (got < 0) {
            if (errno == EINTR) continue;
            rr95_set_errno_error(errno);
            if (read_count) *read_count = (DWORD)done;
            return FALSE;
        }
        if (!got) break;
        done += (size_t)got;
    }
    if (read_count) *read_count = (DWORD)done;
    if (overlapped) {
        overlapped->Internal = 0;
        overlapped->InternalHigh = done;
        if (overlapped->hEvent) SetEvent(overlapped->hEvent);
    }
    return TRUE;
}

BOOL WINAPI WriteFile(HANDLE handle, LPCVOID buffer, DWORD bytes, LPDWORD written, LPOVERLAPPED overlapped)
{
    RRFile *file = file_from(handle);
    if (written) *written = 0;
    if (!file) return FALSE;
    size_t done = 0;
    off_t offset = overlapped ? (off_t)(((uint64_t)overlapped->OffsetHigh << 32) | overlapped->Offset) : 0;
    while (done < bytes) {
        ssize_t put = overlapped ? pwrite(file->fd, (const char *)buffer + done, bytes - done, offset + (off_t)done)
                                 : write(file->fd, (const char *)buffer + done, bytes - done);
        if (put < 0) {
            if (errno == EINTR) continue;
            rr95_set_errno_error(errno);
            if (written) *written = (DWORD)done;
            return FALSE;
        }
        done += (size_t)put;
    }
    if (written) *written = (DWORD)done;
    if (overlapped && overlapped->hEvent) SetEvent(overlapped->hEvent);
    return TRUE;
}

BOOL WINAPI FlushFileBuffers(HANDLE handle)
{
    RRFile *file = file_from(handle);
    if (!file) return FALSE;
    if (fsync(file->fd) && errno != EINVAL) {
        rr95_set_errno_error(errno);
        return FALSE;
    }
    return TRUE;
}

DWORD WINAPI GetFileSize(HANDLE handle, LPDWORD high)
{
    RRFile *file = file_from(handle);
    struct stat info;
    if (!file || fstat(file->fd, &info)) {
        if (file) rr95_set_errno_error(errno);
        return INVALID_FILE_SIZE;
    }
    if (high) *high = (DWORD)((uint64_t)info.st_size >> 32);
    SetLastError(ERROR_SUCCESS);
    return (DWORD)info.st_size;
}

BOOL WINAPI GetFileSizeEx(HANDLE handle, PLARGE_INTEGER size)
{
    RRFile *file = file_from(handle);
    struct stat info;
    if (!file || !size) return FALSE;
    if (fstat(file->fd, &info)) {
        rr95_set_errno_error(errno);
        return FALSE;
    }
    size->QuadPart = (LONGLONG)info.st_size;
    return TRUE;
}

DWORD WINAPI SetFilePointer(HANDLE handle, LONG distance, PLONG distance_high, DWORD method)
{
    RRFile *file = file_from(handle);
    if (!file) return INVALID_SET_FILE_POINTER;
    int64_t move = distance_high ? (int64_t)(((uint64_t)(uint32_t)*distance_high << 32) | (uint32_t)distance)
                                 : (int64_t)distance;
    int whence = method == FILE_CURRENT ? SEEK_CUR : method == FILE_END ? SEEK_END : SEEK_SET;
    off_t position = lseek(file->fd, (off_t)move, whence);
    if (position < 0) {
        rr95_set_errno_error(errno == EINVAL ? EINVAL : errno);
        SetLastError(ERROR_NEGATIVE_SEEK);
        return INVALID_SET_FILE_POINTER;
    }
    if (distance_high) *distance_high = (LONG)((uint64_t)position >> 32);
    SetLastError(ERROR_SUCCESS);
    return (DWORD)position;
}

BOOL WINAPI SetFilePointerEx(HANDLE handle, LARGE_INTEGER distance, PLARGE_INTEGER position, DWORD method)
{
    RRFile *file = file_from(handle);
    if (!file) return FALSE;
    int whence = method == FILE_CURRENT ? SEEK_CUR : method == FILE_END ? SEEK_END : SEEK_SET;
    off_t moved = lseek(file->fd, (off_t)distance.QuadPart, whence);
    if (moved < 0) {
        SetLastError(ERROR_NEGATIVE_SEEK);
        return FALSE;
    }
    if (position) position->QuadPart = (LONGLONG)moved;
    return TRUE;
}

BOOL WINAPI SetEndOfFile(HANDLE handle)
{
    RRFile *file = file_from(handle);
    if (!file) return FALSE;
    off_t position = lseek(file->fd, 0, SEEK_CUR);
    if (position < 0 || ftruncate(file->fd, position)) {
        rr95_set_errno_error(errno);
        return FALSE;
    }
    return TRUE;
}

DWORD WINAPI GetFileType(HANDLE handle)
{
    RRFile *file = (RRFile *)rr95_object_from(handle, RR_OBJECT_FILE);
    struct stat info;
    if (!file || fstat(file->fd, &info)) return FILE_TYPE_UNKNOWN;
    if (S_ISCHR(info.st_mode)) return FILE_TYPE_CHAR;
    if (S_ISFIFO(info.st_mode) || S_ISSOCK(info.st_mode)) return FILE_TYPE_PIPE;
    return FILE_TYPE_DISK;
}

BOOL WINAPI GetFileTime(HANDLE handle, LPFILETIME creation, LPFILETIME access_time, LPFILETIME write_time)
{
    RRFile *file = file_from(handle);
    struct stat info;
    if (!file) return FALSE;
    if (fstat(file->fd, &info)) {
        rr95_set_errno_error(errno);
        return FALSE;
    }
    if (creation) rr95_filetime_from_unix(info.st_ctim.tv_sec, info.st_ctim.tv_nsec, creation);
    if (access_time) rr95_filetime_from_unix(info.st_atim.tv_sec, info.st_atim.tv_nsec, access_time);
    if (write_time) rr95_filetime_from_unix(info.st_mtim.tv_sec, info.st_mtim.tv_nsec, write_time);
    return TRUE;
}

BOOL WINAPI SetFileTime(HANDLE handle, const FILETIME *creation, const FILETIME *access_time, const FILETIME *write_time)
{
    (void)creation;
    RRFile *file = file_from(handle);
    if (!file) return FALSE;
    struct timespec times[2] = {{0, UTIME_OMIT}, {0, UTIME_OMIT}};
    if (access_time) times[0] = (struct timespec){(time_t)rr95_unix_from_filetime(access_time), 0};
    if (write_time) times[1] = (struct timespec){(time_t)rr95_unix_from_filetime(write_time), 0};
    if (futimens(file->fd, times)) {
        rr95_set_errno_error(errno);
        return FALSE;
    }
    return TRUE;
}

BOOL WINAPI GetFileInformationByHandle(HANDLE handle, LPBY_HANDLE_FILE_INFORMATION out)
{
    RRFile *file = file_from(handle);
    struct stat info;
    if (!file || !out) return FALSE;
    if (fstat(file->fd, &info)) {
        rr95_set_errno_error(errno);
        return FALSE;
    }
    memset(out, 0, sizeof *out);
    out->dwFileAttributes = attributes_of(file->path, &info);
    rr95_filetime_from_unix(info.st_ctim.tv_sec, info.st_ctim.tv_nsec, &out->ftCreationTime);
    rr95_filetime_from_unix(info.st_atim.tv_sec, info.st_atim.tv_nsec, &out->ftLastAccessTime);
    rr95_filetime_from_unix(info.st_mtim.tv_sec, info.st_mtim.tv_nsec, &out->ftLastWriteTime);
    out->dwVolumeSerialNumber = (DWORD)info.st_dev;
    out->nFileSizeHigh = (DWORD)((uint64_t)info.st_size >> 32);
    out->nFileSizeLow = (DWORD)info.st_size;
    out->nNumberOfLinks = (DWORD)info.st_nlink;
    out->nFileIndexHigh = (DWORD)((uint64_t)info.st_ino >> 32);
    out->nFileIndexLow = (DWORD)info.st_ino;
    return TRUE;
}

#define NATIVE_OR_FAIL(path, buffer, failure)                                    \
    char buffer[4096];                                                           \
    if (!(path) || !rr95_native_path(path, buffer, sizeof buffer)) {             \
        SetLastError((path) ? ERROR_PATH_NOT_FOUND : ERROR_INVALID_PARAMETER);   \
        return failure;                                                          \
    }

BOOL WINAPI DeleteFileA(LPCSTR path)
{
    NATIVE_OR_FAIL(path, native, FALSE);
    struct stat info;
    if (!stat(native, &info) && S_ISDIR(info.st_mode)) {
        SetLastError(ERROR_ACCESS_DENIED);
        return FALSE;
    }
    if (access(native, W_OK) && errno == EACCES) {
        SetLastError(ERROR_ACCESS_DENIED);
        return FALSE;
    }
    if (!rr95_share_permits(native, RR95_ACCESS_DELETE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE)) {
        SetLastError(ERROR_SHARING_VIOLATION);
        return FALSE;
    }
    if (unlink(native)) {
        set_path_error(native, errno);
        return FALSE;
    }
    return TRUE;
}

BOOL WINAPI DeleteFileW(LPCWSTR path)
{
    char native[4096];
    if (!narrow_path(path, native, sizeof native)) {
        SetLastError(ERROR_PATH_NOT_FOUND);
        return FALSE;
    }
    if (unlink(native)) {
        set_path_error(native, errno);
        return FALSE;
    }
    return TRUE;
}

static bool copy_native(const char *from, const char *to, bool fail_if_exists)
{
    int in = open(from, O_RDONLY | O_CLOEXEC);
    if (in < 0) {
        set_path_error(from, errno);
        return false;
    }
    struct stat info;
    fstat(in, &info);
    int out = open(to, O_WRONLY | O_CREAT | O_CLOEXEC | (fail_if_exists ? O_EXCL : O_TRUNC), info.st_mode & 0777);
    if (out < 0) {
        int error = errno;
        close(in);
        if (error == EEXIST) SetLastError(ERROR_FILE_EXISTS);
        else set_path_error(to, error);
        return false;
    }
    char buffer[65536];
    bool ok = true;
    for (;;) {
        ssize_t got = read(in, buffer, sizeof buffer);
        if (got < 0 && errno == EINTR) continue;
        if (got <= 0) {
            ok = got == 0;
            break;
        }
        for (ssize_t done = 0; done < got;) {
            ssize_t put = write(out, buffer + done, (size_t)(got - done));
            if (put < 0 && errno == EINTR) continue;
            if (put <= 0) {
                ok = false;
                break;
            }
            done += put;
        }
        if (!ok) break;
    }
    if (!ok) rr95_set_errno_error(errno);
    close(in);
    if (close(out)) ok = false;
    return ok;
}

BOOL WINAPI CopyFileA(LPCSTR from, LPCSTR to, BOOL fail_if_exists)
{
    NATIVE_OR_FAIL(from, native_from, FALSE);
    NATIVE_OR_FAIL(to, native_to, FALSE);
    return copy_native(native_from, native_to, fail_if_exists != FALSE);
}

static BOOL move_native(const char *from, const char *to, DWORD flags)
{
    struct stat info;
    if (stat(from, &info)) {
        set_path_error(from, errno);
        return FALSE;
    }
    struct stat existing;
    bool target_exists = !stat(to, &existing);
    if ((flags & MOVEFILE_REPLACE_EXISTING) &&
        (S_ISDIR(info.st_mode) || (target_exists && S_ISDIR(existing.st_mode)))) {
        SetLastError(ERROR_ACCESS_DENIED);
        return FALSE;
    }
    if (target_exists && (flags & MOVEFILE_REPLACE_EXISTING) && access(to, W_OK) && errno == EACCES) {
        SetLastError(ERROR_ACCESS_DENIED);
        return FALSE;
    }
    if (!rr95_share_permits(from, RR95_ACCESS_DELETE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE) ||
        (target_exists && !rr95_share_permits(to, RR95_ACCESS_DELETE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE))) {
        SetLastError(ERROR_SHARING_VIOLATION);
        return FALSE;
    }
    if (!(flags & MOVEFILE_REPLACE_EXISTING)) {
        if (!link(from, to)) {
            unlink(from);
            return TRUE;
        }
        if (errno == EEXIST) {
            SetLastError(ERROR_ALREADY_EXISTS);
            return FALSE;
        }
        struct stat target;
        if (!lstat(to, &target)) {
            SetLastError(ERROR_ALREADY_EXISTS);
            return FALSE;
        }
    }
    if (!rename(from, to)) return TRUE;
    if (errno == EXDEV && (flags & MOVEFILE_COPY_ALLOWED) && !S_ISDIR(info.st_mode)) {
        if (!copy_native(from, to, !(flags & MOVEFILE_REPLACE_EXISTING))) return FALSE;
        unlink(from);
        return TRUE;
    }
    set_path_error(to, errno);
    return FALSE;
}

BOOL WINAPI MoveFileExA(LPCSTR from, LPCSTR to, DWORD flags)
{
    NATIVE_OR_FAIL(from, native_from, FALSE);
    NATIVE_OR_FAIL(to, native_to, FALSE);
    return move_native(native_from, native_to, flags);
}

BOOL WINAPI MoveFileA(LPCSTR from, LPCSTR to)
{
    return MoveFileExA(from, to, MOVEFILE_COPY_ALLOWED);
}

BOOL WINAPI MoveFileExW(LPCWSTR from, LPCWSTR to, DWORD flags)
{
    char native_from[4096], native_to[4096];
    if (!narrow_path(from, native_from, sizeof native_from) || !narrow_path(to, native_to, sizeof native_to)) {
        SetLastError(ERROR_PATH_NOT_FOUND);
        return FALSE;
    }
    return move_native(native_from, native_to, flags);
}

BOOL WINAPI CreateDirectoryA(LPCSTR path, LPSECURITY_ATTRIBUTES security)
{
    (void)security;
    NATIVE_OR_FAIL(path, native, FALSE);
    if (mkdir(native, 0777)) {
        set_path_error(native, errno);
        return FALSE;
    }
    return TRUE;
}

BOOL WINAPI CreateDirectoryW(LPCWSTR path, LPSECURITY_ATTRIBUTES security)
{
    (void)security;
    char native[4096];
    if (!narrow_path(path, native, sizeof native)) {
        SetLastError(ERROR_PATH_NOT_FOUND);
        return FALSE;
    }
    if (mkdir(native, 0777)) {
        set_path_error(native, errno);
        return FALSE;
    }
    return TRUE;
}

BOOL WINAPI RemoveDirectoryA(LPCSTR path)
{
    NATIVE_OR_FAIL(path, native, FALSE);
    if (!rr95_share_permits(native, RR95_ACCESS_DELETE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE)) {
        SetLastError(ERROR_SHARING_VIOLATION);
        return FALSE;
    }
    if (rmdir(native)) {
        set_path_error(native, errno);
        return FALSE;
    }
    return TRUE;
}

static DWORD native_attributes(const char *native)
{
    struct stat info;
    if (stat(native, &info)) {
        set_path_error(native, errno);
        return INVALID_FILE_ATTRIBUTES;
    }
    return attributes_of(native, &info);
}

DWORD WINAPI GetFileAttributesA(LPCSTR path)
{
    NATIVE_OR_FAIL(path, native, INVALID_FILE_ATTRIBUTES);
    return native_attributes(native);
}

DWORD WINAPI GetFileAttributesW(LPCWSTR path)
{
    char native[4096];
    if (!narrow_path(path, native, sizeof native)) {
        SetLastError(ERROR_PATH_NOT_FOUND);
        return INVALID_FILE_ATTRIBUTES;
    }
    return native_attributes(native);
}

BOOL WINAPI GetFileAttributesExA(LPCSTR path, GET_FILEEX_INFO_LEVELS level, LPVOID out)
{
    NATIVE_OR_FAIL(path, native, FALSE);
    if (level != GetFileExInfoStandard || !out) {
        SetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }
    struct stat info;
    if (stat(native, &info)) {
        set_path_error(native, errno);
        return FALSE;
    }
    WIN32_FILE_ATTRIBUTE_DATA *data = out;
    data->dwFileAttributes = attributes_of(native, &info);
    rr95_filetime_from_unix(info.st_ctim.tv_sec, info.st_ctim.tv_nsec, &data->ftCreationTime);
    rr95_filetime_from_unix(info.st_atim.tv_sec, info.st_atim.tv_nsec, &data->ftLastAccessTime);
    rr95_filetime_from_unix(info.st_mtim.tv_sec, info.st_mtim.tv_nsec, &data->ftLastWriteTime);
    data->nFileSizeHigh = S_ISDIR(info.st_mode) ? 0 : (DWORD)((uint64_t)info.st_size >> 32);
    data->nFileSizeLow = S_ISDIR(info.st_mode) ? 0 : (DWORD)info.st_size;
    return TRUE;
}

BOOL WINAPI SetFileAttributesA(LPCSTR path, DWORD attributes)
{
    NATIVE_OR_FAIL(path, native, FALSE);
    struct stat info;
    if (stat(native, &info)) {
        set_path_error(native, errno);
        return FALSE;
    }
    mode_t mode = info.st_mode & 07777;
    mode_t final = attributes & FILE_ATTRIBUTE_READONLY ? mode & ~(mode_t)0222 : mode | S_IWUSR;
    if (chmod(native, mode | S_IWUSR)) {
        rr95_set_errno_error(errno);
        return FALSE;
    }
    uint32_t stored = attributes & STORED_ATTRIBUTES;
    setxattr(native, ATTRIBUTE_XATTR, &stored, sizeof stored, 0);
    if (chmod(native, final)) {
        rr95_set_errno_error(errno);
        return FALSE;
    }
    return TRUE;
}

typedef struct RRFind {
    RRObject base;
    DIR *dir;
    char folder[4096];
    char pattern[512];
    bool wide;
} RRFind;

static void find_destroy(RRObject *object)
{
    RRFind *find = (RRFind *)object;
    if (find->dir) closedir(find->dir);
}

static int fold(int c)
{
    return c >= 'A' && c <= 'Z' ? c + 32 : c;
}

static bool wild_match(const char *pattern, const char *name)
{
    if (!strcmp(pattern, "*") || !strcmp(pattern, "*.*")) return true;
    while (*pattern) {
        if (*pattern == '*') {
            while (*pattern == '*') ++pattern;
            if (!*pattern) return true;
            if (!strcmp(pattern, ".") && !strchr(name, '.')) return true;
            for (const char *p = name; *p; ++p) {
                if (wild_match(pattern, p)) return true;
            }
            return false;
        }
        if (!*name) return !strcmp(pattern, ".");
        if (*pattern != '?' && fold((unsigned char)*pattern) != fold((unsigned char)*name)) return false;
        ++pattern;
        ++name;
    }
    return !*name;
}

int rr95_wild_match(const char *pattern, const char *name);
int rr95_wild_match(const char *pattern, const char *name)
{
    return wild_match(pattern, name);
}

static bool find_next_entry(RRFind *find, struct stat *info, char *name, size_t size)
{
    struct dirent *entry;
    while ((entry = readdir(find->dir))) {
        if (!wild_match(find->pattern, entry->d_name)) continue;
        char full[8192];
        snprintf(full, sizeof full, "%s/%s", find->folder, entry->d_name);
        if (stat(full, info)) continue;
        snprintf(name, size, "%s", entry->d_name);
        return true;
    }
    return false;
}

static void fill_find_data(const char *folder, const char *name, const struct stat *info, WIN32_FIND_DATAA *data)
{
    memset(data, 0, sizeof *data);
    char full[8192];
    snprintf(full, sizeof full, "%s/%s", folder, name);
    data->dwFileAttributes = attributes_of(full, info);
    rr95_filetime_from_unix(info->st_ctim.tv_sec, info->st_ctim.tv_nsec, &data->ftCreationTime);
    rr95_filetime_from_unix(info->st_atim.tv_sec, info->st_atim.tv_nsec, &data->ftLastAccessTime);
    rr95_filetime_from_unix(info->st_mtim.tv_sec, info->st_mtim.tv_nsec, &data->ftLastWriteTime);
    if (!S_ISDIR(info->st_mode)) {
        data->nFileSizeHigh = (DWORD)((uint64_t)info->st_size >> 32);
        data->nFileSizeLow = (DWORD)info->st_size;
    }
    if (!rr95_program_text(name, data->cFileName, sizeof data->cFileName)) {
        snprintf(data->cFileName, sizeof data->cFileName, "%s", name);
    }
}

static HANDLE find_first(const char *pattern_utf8, struct stat *info, char *name, size_t size, RRFind **out)
{
    char text[4096];
    snprintf(text, sizeof text, "%s", pattern_utf8);
    for (char *p = text; *p; ++p) {
        if (*p == '\\') *p = '/';
    }
    char *slash = strrchr(text, '/');
    char *mask = slash ? slash + 1 : text;
    char folder_part[4096];
    if (slash) {
        size_t length = (size_t)(slash - text);
        memcpy(folder_part, text, length);
        folder_part[length] = 0;
        if (!length || (length == 2 && folder_part[1] == ':')) strcat(folder_part, "/");
    } else {
        strcpy(folder_part, ".");
    }
    if (!*mask) {
        SetLastError(ERROR_FILE_NOT_FOUND);
        return INVALID_HANDLE_VALUE;
    }
    RRFind *find = rr95_object_new(sizeof *find, RR_OBJECT_FIND, find_destroy);
    if (!find) return INVALID_HANDLE_VALUE;
    if (!rr95_native_path(folder_part, find->folder, sizeof find->folder)) {
        rr95_object_release(&find->base);
        SetLastError(ERROR_PATH_NOT_FOUND);
        return INVALID_HANDLE_VALUE;
    }
    if (strlen(mask) >= sizeof find->pattern) {
        rr95_object_release(&find->base);
        SetLastError(ERROR_INVALID_NAME);
        return INVALID_HANDLE_VALUE;
    }
    memcpy(find->pattern, mask, strlen(mask) + 1);
    find->dir = opendir(find->folder);
    if (!find->dir) {
        int error = errno;
        rr95_object_release(&find->base);
        SetLastError(error == ENOENT || error == ENOTDIR ? ERROR_PATH_NOT_FOUND : rr95_error_from_errno(error));
        return INVALID_HANDLE_VALUE;
    }
    if (!find_next_entry(find, info, name, size)) {
        rr95_object_release(&find->base);
        SetLastError(ERROR_FILE_NOT_FOUND);
        return INVALID_HANDLE_VALUE;
    }
    *out = find;
    return find;
}

HANDLE WINAPI FindFirstFileA(LPCSTR pattern, LPWIN32_FIND_DATAA data)
{
    char utf8[4096];
    if (!pattern || !data || !rr95_native_utf8(pattern, utf8, sizeof utf8)) {
        SetLastError(ERROR_INVALID_PARAMETER);
        return INVALID_HANDLE_VALUE;
    }
    struct stat info;
    char name[1024];
    RRFind *find = NULL;
    HANDLE handle = find_first(utf8, &info, name, sizeof name, &find);
    if (handle != INVALID_HANDLE_VALUE) fill_find_data(find->folder, name, &info, data);
    return handle;
}

BOOL WINAPI FindNextFileA(HANDLE handle, LPWIN32_FIND_DATAA data)
{
    RRFind *find = (RRFind *)rr95_object_from(handle, RR_OBJECT_FIND);
    if (!find || !data) {
        SetLastError(ERROR_INVALID_HANDLE);
        return FALSE;
    }
    struct stat info;
    char name[1024];
    if (!find_next_entry(find, &info, name, sizeof name)) {
        SetLastError(ERROR_NO_MORE_FILES);
        return FALSE;
    }
    fill_find_data(find->folder, name, &info, data);
    return TRUE;
}

static void wide_find_data(const WIN32_FIND_DATAA *narrow, const char *name, WIN32_FIND_DATAW *data)
{
    memset(data, 0, sizeof *data);
    data->dwFileAttributes = narrow->dwFileAttributes;
    data->ftCreationTime = narrow->ftCreationTime;
    data->ftLastAccessTime = narrow->ftLastAccessTime;
    data->ftLastWriteTime = narrow->ftLastWriteTime;
    data->nFileSizeHigh = narrow->nFileSizeHigh;
    data->nFileSizeLow = narrow->nFileSizeLow;
    MultiByteToWideChar(CP_UTF8, 0, name, -1, data->cFileName, MAX_PATH);
}

HANDLE WINAPI FindFirstFileW(LPCWSTR pattern, LPWIN32_FIND_DATAW data)
{
    char utf8[4096];
    if (!pattern || !data || !WideCharToMultiByte(CP_UTF8, 0, pattern, -1, utf8, sizeof utf8, NULL, NULL)) {
        SetLastError(ERROR_INVALID_PARAMETER);
        return INVALID_HANDLE_VALUE;
    }
    struct stat info;
    char name[1024];
    RRFind *find = NULL;
    HANDLE handle = find_first(utf8, &info, name, sizeof name, &find);
    if (handle != INVALID_HANDLE_VALUE) {
        WIN32_FIND_DATAA narrow;
        fill_find_data(find->folder, name, &info, &narrow);
        wide_find_data(&narrow, name, data);
        find->wide = true;
    }
    return handle;
}

BOOL WINAPI FindNextFileW(HANDLE handle, LPWIN32_FIND_DATAW data)
{
    RRFind *find = (RRFind *)rr95_object_from(handle, RR_OBJECT_FIND);
    if (!find || !data) {
        SetLastError(ERROR_INVALID_HANDLE);
        return FALSE;
    }
    struct stat info;
    char name[1024];
    if (!find_next_entry(find, &info, name, sizeof name)) {
        SetLastError(ERROR_NO_MORE_FILES);
        return FALSE;
    }
    WIN32_FIND_DATAA narrow;
    fill_find_data(find->folder, name, &info, &narrow);
    wide_find_data(&narrow, name, data);
    return TRUE;
}

BOOL WINAPI FindClose(HANDLE handle)
{
    RRFind *find = (RRFind *)rr95_object_from(handle, RR_OBJECT_FIND);
    if (!find) {
        SetLastError(ERROR_INVALID_HANDLE);
        return FALSE;
    }
    rr95_object_release(&find->base);
    return TRUE;
}

static bool current_windows_directory(char *out, size_t size)
{
    char native[4096];
    return getcwd(native, sizeof native) && rr95_windows_path(native, out, size);
}

DWORD WINAPI GetFullPathNameA(LPCSTR path, DWORD size, LPSTR buffer, LPSTR *file_part)
{
    if (!path || !*path) {
        SetLastError(ERROR_INVALID_NAME);
        return 0;
    }
    char work[8192];
    char text[4096];
    snprintf(text, sizeof text, "%s", path);
    for (char *p = text; *p; ++p) {
        if (*p == '/') *p = '\\';
    }
    bool drive = ((text[0] | 0x20) >= 'a' && (text[0] | 0x20) <= 'z') && text[1] == ':';
    if (drive && text[2] == '\\') {
        snprintf(work, sizeof work, "%c:%s", text[0] & ~0x20, text + 2);
    } else if (text[0] == '\\' && text[1] != '\\') {
        snprintf(work, sizeof work, "%c:%s", RR95_DRIVE_LETTER, text);
    } else if (text[0] == '\\' && text[1] == '\\') {
        snprintf(work, sizeof work, "%s", text);
    } else {
        char current[4096];
        if (!current_windows_directory(current, sizeof current)) {
            SetLastError(ERROR_PATH_NOT_FOUND);
            return 0;
        }
        const char *rest = drive ? text + 2 : text;
        size_t length = strlen(current);
        snprintf(work, sizeof work, "%s%s%s", current, length && current[length - 1] == '\\' ? "" : "\\", rest);
    }
    char result[4096];
    size_t used = 0;
    const char *p = work;
    size_t root = 0;
    if (p[0] && p[1] == ':') {
        result[used++] = p[0];
        result[used++] = ':';
        p += 2;
        root = used;
    }
    while (*p) {
        while (*p == '\\') ++p;
        if (!*p) break;
        const char *end = strchr(p, '\\');
        size_t count = end ? (size_t)(end - p) : strlen(p);
        if (count == 1 && p[0] == '.') {
        } else if (count == 2 && p[0] == '.' && p[1] == '.') {
            while (used > root && result[used - 1] != '\\') --used;
            if (used > root) --used;
        } else {
            if (used + count + 2 >= sizeof result) {
                SetLastError(ERROR_FILENAME_EXCED_RANGE);
                return 0;
            }
            result[used++] = '\\';
            memcpy(result + used, p, count);
            used += count;
        }
        p += count;
    }
    bool trailing = strlen(text) && (text[strlen(text) - 1] == '\\');
    if (used == root || trailing) result[used++] = '\\';
    result[used] = 0;
    if (used + 1 > size) return (DWORD)(used + 1);
    memcpy(buffer, result, used + 1);
    if (file_part) {
        char *last = strrchr(buffer, '\\');
        *file_part = last && last[1] ? last + 1 : NULL;
    }
    return (DWORD)used;
}

DWORD WINAPI GetCurrentDirectoryA(DWORD size, LPSTR buffer)
{
    char current[4096];
    if (!current_windows_directory(current, sizeof current)) {
        rr95_set_errno_error(errno);
        return 0;
    }
    size_t length = strlen(current);
    if (!buffer || length + 1 > size) return (DWORD)(length + 1);
    memcpy(buffer, current, length + 1);
    return (DWORD)length;
}

BOOL WINAPI SetCurrentDirectoryA(LPCSTR path)
{
    NATIVE_OR_FAIL(path, native, FALSE);
    if (chdir(native)) {
        set_path_error(native, errno);
        return FALSE;
    }
    return TRUE;
}

DWORD WINAPI GetTempPathA(DWORD size, LPSTR buffer)
{
    const char *folder = getenv("TMPDIR");
    char text[4096];
    if (!rr95_windows_path(folder && *folder ? folder : "/tmp", text, sizeof text - 1)) return 0;
    size_t length = strlen(text);
    if (!length || text[length - 1] != '\\') {
        text[length++] = '\\';
        text[length] = 0;
    }
    if (!buffer || length + 1 > size) return (DWORD)(length + 1);
    memcpy(buffer, text, length + 1);
    return (DWORD)length;
}

UINT WINAPI GetTempFileNameA(LPCSTR path, LPCSTR prefix, UINT unique, LPSTR buffer)
{
    static unsigned counter;
    UINT value = unique ? unique : (UINT)(GetTickCount() + ++counter) & 0xffff;
    snprintf(buffer, MAX_PATH, "%s%s%.3s%04X.tmp", path,
             strlen(path) && path[strlen(path) - 1] == '\\' ? "" : "\\", prefix ? prefix : "", value);
    if (!unique) {
        HANDLE file = CreateFileA(buffer, GENERIC_WRITE, 0, NULL, CREATE_NEW, 0, NULL);
        if (file == INVALID_HANDLE_VALUE) return 0;
        CloseHandle(file);
    }
    return value;
}

UINT WINAPI GetDriveTypeA(LPCSTR root)
{
    if (!root || ((root[0] | 0x20) == (RR95_DRIVE_LETTER | 0x20) && root[1] == ':')) return DRIVE_FIXED;
    if (root[0] == '\\' || root[0] == '/') return DRIVE_FIXED;
    return DRIVE_NO_ROOT_DIR;
}

DWORD WINAPI GetLogicalDrives(void)
{
    return 1u << (RR95_DRIVE_LETTER - 'A');
}

DWORD WINAPI GetLogicalDriveStringsA(DWORD size, LPSTR buffer)
{
    if (size < 5) return 5;
    buffer[0] = RR95_DRIVE_LETTER;
    memcpy(buffer + 1, ":\\\0", 4);
    return 4;
}

BOOL WINAPI GetVolumeInformationA(LPCSTR root, LPSTR name, DWORD name_size, LPDWORD serial, LPDWORD max_component,
                                  LPDWORD flags, LPSTR fs_name, DWORD fs_name_size)
{
    (void)root;
    if (name && name_size) name[0] = 0;
    if (serial) *serial = 0x52523935;
    if (max_component) *max_component = 255;
    if (flags) *flags = 0;
    if (fs_name && fs_name_size) snprintf(fs_name, fs_name_size, "%s", "posix");
    return TRUE;
}

BOOL WINAPI GetDiskFreeSpaceA(LPCSTR root, LPDWORD sectors_per_cluster, LPDWORD bytes_per_sector,
                              LPDWORD free_clusters, LPDWORD total_clusters)
{
    (void)root;
    if (sectors_per_cluster) *sectors_per_cluster = 8;
    if (bytes_per_sector) *bytes_per_sector = 512;
    if (free_clusters) *free_clusters = 0x00ffffff;
    if (total_clusters) *total_clusters = 0x00ffffff;
    return TRUE;
}

UINT WINAPI GetWindowsDirectoryA(LPSTR buffer, UINT size)
{
    return GetTempPathA(size, buffer);
}

UINT WINAPI GetSystemDirectoryA(LPSTR buffer, UINT size)
{
    return GetTempPathA(size, buffer);
}

BOOL WINAPI DeviceIoControl(HANDLE device, DWORD code, LPVOID in, DWORD in_size, LPVOID out, DWORD out_size,
                            LPDWORD returned, LPOVERLAPPED overlapped)
{
    (void)device;
    (void)code;
    (void)in;
    (void)in_size;
    (void)out;
    (void)out_size;
    (void)overlapped;
    if (returned) *returned = 0;
    SetLastError(ERROR_NOT_SUPPORTED);
    return FALSE;
}

BOOL WINAPI GetOverlappedResult(HANDLE file, LPOVERLAPPED overlapped, LPDWORD transferred, BOOL wait)
{
    (void)file;
    (void)wait;
    if (!overlapped) return FALSE;
    if (transferred) *transferred = (DWORD)overlapped->InternalHigh;
    return TRUE;
}

BOOL WINAPI CancelIo(HANDLE file)
{
    (void)file;
    return TRUE;
}

typedef struct RRMapping {
    RRObject base;
    int fd;
    uint64_t size;
    bool writable;
} RRMapping;

typedef struct MappedView {
    void *address;
    size_t length;
    struct MappedView *next;
} MappedView;

static MappedView *views;
static pthread_mutex_t views_mutex = PTHREAD_MUTEX_INITIALIZER;

static void mapping_destroy(RRObject *object)
{
    RRMapping *mapping = (RRMapping *)object;
    if (mapping->fd >= 0) close(mapping->fd);
}

HANDLE WINAPI CreateFileMappingA(HANDLE handle, LPSECURITY_ATTRIBUTES security, DWORD protect, DWORD size_high,
                                 DWORD size_low, LPCSTR name)
{
    (void)security;
    (void)name;
    RRFile *file = file_from(handle);
    if (!file) return NULL;
    struct stat info;
    if (fstat(file->fd, &info)) {
        rr95_set_errno_error(errno);
        return NULL;
    }
    uint64_t size = ((uint64_t)size_high << 32) | size_low;
    if (!size) size = (uint64_t)info.st_size;
    if (!size) {
        SetLastError(ERROR_FILE_INVALID);
        return NULL;
    }
    RRMapping *mapping = rr95_object_new(sizeof *mapping, RR_OBJECT_MAPPING, mapping_destroy);
    if (!mapping) return NULL;
    mapping->fd = dup(file->fd);
    mapping->size = size;
    mapping->writable = (protect & 0xff) == PAGE_READWRITE;
    if (mapping->fd < 0) {
        rr95_object_release(&mapping->base);
        rr95_set_errno_error(errno);
        return NULL;
    }
    return mapping;
}

LPVOID WINAPI MapViewOfFile(HANDLE handle, DWORD access, DWORD offset_high, DWORD offset_low, SIZE_T bytes)
{
    RRMapping *mapping = (RRMapping *)rr95_object_from(handle, RR_OBJECT_MAPPING);
    if (!mapping) {
        SetLastError(ERROR_INVALID_HANDLE);
        return NULL;
    }
    uint64_t offset = ((uint64_t)offset_high << 32) | offset_low;
    if (offset > mapping->size) {
        SetLastError(ERROR_INVALID_PARAMETER);
        return NULL;
    }
    size_t length = bytes ? (size_t)bytes : (size_t)(mapping->size - offset);
    bool write = (access & FILE_MAP_WRITE) && mapping->writable;
    int protection = write ? PROT_READ | PROT_WRITE : PROT_READ;
    int flags = (access & FILE_MAP_COPY) ? MAP_PRIVATE : (write ? MAP_SHARED : MAP_PRIVATE);
    void *address = mmap(NULL, length, protection, flags, mapping->fd, (off_t)offset);
    if (address == MAP_FAILED) {
        rr95_set_errno_error(errno);
        return NULL;
    }
    MappedView *view = malloc(sizeof *view);
    if (!view) {
        munmap(address, length);
        SetLastError(ERROR_NOT_ENOUGH_MEMORY);
        return NULL;
    }
    view->address = address;
    view->length = length;
    pthread_mutex_lock(&views_mutex);
    view->next = views;
    views = view;
    pthread_mutex_unlock(&views_mutex);
    return address;
}

BOOL WINAPI UnmapViewOfFile(LPCVOID address)
{
    pthread_mutex_lock(&views_mutex);
    for (MappedView **link = &views; *link; link = &(*link)->next) {
        if ((*link)->address == address) {
            MappedView *view = *link;
            *link = view->next;
            pthread_mutex_unlock(&views_mutex);
            munmap(view->address, view->length);
            free(view);
            return TRUE;
        }
    }
    pthread_mutex_unlock(&views_mutex);
    SetLastError(ERROR_INVALID_ADDRESS);
    return FALSE;
}
