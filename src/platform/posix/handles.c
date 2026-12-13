#include "internal.h"

#include <dirent.h>

#include <errno.h>
#include <sched.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include "system_alloc.h"

static pthread_mutex_t wait_mutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t wait_cond;
static pthread_once_t wait_once = PTHREAD_ONCE_INIT;

static void wait_setup(void)
{
    pthread_condattr_t attributes;
    pthread_condattr_init(&attributes);
    pthread_condattr_setclock(&attributes, CLOCK_MONOTONIC);
    pthread_cond_init(&wait_cond, &attributes);
    pthread_condattr_destroy(&attributes);
}

void rr95_wait_lock(void)
{
    pthread_once(&wait_once, wait_setup);
    pthread_mutex_lock(&wait_mutex);
}

void rr95_wait_unlock(void)
{
    pthread_mutex_unlock(&wait_mutex);
}

void rr95_wait_broadcast(void)
{
    pthread_cond_broadcast(&wait_cond);
}

bool rr95_wait_timed(uint64_t deadline_ns)
{
    if (deadline_ns == UINT64_MAX) {
        pthread_cond_wait(&wait_cond, &wait_mutex);
        return true;
    }
    struct timespec until = {(time_t)(deadline_ns / 1000000000u), (long)(deadline_ns % 1000000000u)};
    return pthread_cond_timedwait(&wait_cond, &wait_mutex, &until) != ETIMEDOUT;
}

uint64_t rr95_monotonic_ns(void)
{
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (uint64_t)now.tv_sec * 1000000000u + (uint64_t)now.tv_nsec;
}

static long live_objects;

void *rr95_object_new(size_t size, RRObjectType type, void (*destroy)(RRObject *))
{
    RRObject *object = calloc(1, size);
    if (!object) {
        SetLastError(ERROR_NOT_ENOUGH_MEMORY);
        return NULL;
    }
    object->magic = RR95_OBJECT_MAGIC;
    object->type = type;
    object->references = 1;
    object->destroy = destroy;
    __atomic_add_fetch(&live_objects, 1, __ATOMIC_SEQ_CST);
    return object;
}

RRObject *rr95_object_any(HANDLE handle)
{
    RRObject *object = (RRObject *)handle;
    if (!object || handle == INVALID_HANDLE_VALUE || handle == RR95_CURRENT_THREAD ||
        (uintptr_t)handle < 0x10000 || object->magic != RR95_OBJECT_MAGIC) {
        return NULL;
    }
    return object;
}

RRObject *rr95_object_from(HANDLE handle, RRObjectType type)
{
    RRObject *object = rr95_object_any(handle);
    return object && object->type == type ? object : NULL;
}

void rr95_object_retain(RRObject *object)
{
    __atomic_add_fetch(&object->references, 1, __ATOMIC_SEQ_CST);
}

void rr95_object_release(RRObject *object)
{
    if (__atomic_sub_fetch(&object->references, 1, __ATOMIC_SEQ_CST) == 0) {
        object->magic = 0;
        if (object->destroy) object->destroy(object);
        free(object);
        __atomic_sub_fetch(&live_objects, 1, __ATOMIC_SEQ_CST);
    }
}

/* Kernel objects still alive plus open file descriptors: what a Windows handle count covers. */
BOOL WINAPI GetProcessHandleCount(HANDLE process, PDWORD count)
{
    if (!count || (process != RR95_CURRENT_PROCESS && process != GetCurrentProcess())) {
        SetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }
    DWORD files = 0;
    DIR *folder = opendir("/proc/self/fd");
    if (folder) {
        int own = dirfd(folder);
        for (struct dirent *entry; (entry = readdir(folder));) {
            if (entry->d_name[0] != '.' && atoi(entry->d_name) != own) ++files;
        }
        closedir(folder);
    }
    *count = (DWORD)__atomic_load_n(&live_objects, __ATOMIC_SEQ_CST) + files;
    return TRUE;
}

BOOL WINAPI CloseHandle(HANDLE handle)
{
    if (handle == RR95_CURRENT_THREAD || handle == RR95_CURRENT_PROCESS) return TRUE;
    RRObject *object = rr95_object_any(handle);
    if (!object) {
        SetLastError(ERROR_INVALID_HANDLE);
        return FALSE;
    }
    rr95_object_release(object);
    return TRUE;
}

BOOL WINAPI DuplicateHandle(HANDLE source_process, HANDLE source, HANDLE target_process, LPHANDLE target,
                            DWORD access, BOOL inherit, DWORD options)
{
    (void)source_process;
    (void)target_process;
    (void)access;
    (void)inherit;
    (void)options;
    if (!target) {
        SetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }
    if (source == RR95_CURRENT_THREAD) {
        *target = OpenThread(THREAD_ALL_ACCESS, FALSE, GetCurrentThreadId());
        return *target != NULL;
    }
    RRObject *object = rr95_object_any(source);
    if (!object) {
        SetLastError(ERROR_INVALID_HANDLE);
        return FALSE;
    }
    rr95_object_retain(object);
    *target = object;
    return TRUE;
}

typedef struct NamedObject {
    char name[128];
    RRObject *object;
    struct NamedObject *next;
} NamedObject;

static NamedObject *named_objects;
static pthread_mutex_t named_mutex = PTHREAD_MUTEX_INITIALIZER;

static bool retain_live(RRObject *object)
{
    __typeof__(object->references) count = __atomic_load_n(&object->references, __ATOMIC_SEQ_CST);
    while (count > 0) {
        if (__atomic_compare_exchange_n(&object->references, &count, count + 1, false, __ATOMIC_SEQ_CST,
                                        __ATOMIC_SEQ_CST)) {
            return true;
        }
    }
    return false;
}

/* Returns a retained object, or NULL; an object being destroyed counts as gone. */
static RRObject *find_named(const char *name, RRObjectType type, bool *wrong_type)
{
    *wrong_type = false;
    for (NamedObject *entry = named_objects; entry; entry = entry->next) {
        if (!strcmp(entry->name, name) && entry->object->references > 0) {
            if (entry->object->type != type) {
                *wrong_type = true;
                return NULL;
            }
            return retain_live(entry->object) ? entry->object : NULL;
        }
    }
    return NULL;
}

/* Under named_mutex: an existing object of the name, or NULL with *stop set when the name
 * belongs to another kind of object. */
static RRObject *open_named(const char *name, RRObjectType type, bool *stop)
{
    bool wrong_type;
    RRObject *existing = find_named(name, type, &wrong_type);
    *stop = existing || wrong_type;
    if (*stop) SetLastError(wrong_type ? ERROR_INVALID_HANDLE : ERROR_ALREADY_EXISTS);
    return existing;
}

static void forget_named(RRObject *object)
{
    pthread_mutex_lock(&named_mutex);
    for (NamedObject **link = &named_objects; *link; link = &(*link)->next) {
        if ((*link)->object == object) {
            NamedObject *gone = *link;
            *link = gone->next;
            free(gone);
            break;
        }
    }
    pthread_mutex_unlock(&named_mutex);
}

static void remember_named(const char *name, RRObject *object)
{
    NamedObject *entry = calloc(1, sizeof *entry);
    if (!entry) return;
    snprintf(entry->name, sizeof entry->name, "%s", name);
    entry->object = object;
    entry->next = named_objects;
    named_objects = entry;
}

typedef struct RREvent {
    RRObject base;
    bool manual;
    bool set;
    bool named;
} RREvent;

static bool event_signaled(RRObject *object)
{
    return ((RREvent *)object)->set;
}

static void event_acquire(RRObject *object)
{
    RREvent *event = (RREvent *)object;
    if (!event->manual) event->set = false;
}

static void event_destroy(RRObject *object)
{
    if (((RREvent *)object)->named) forget_named(object);
}

static HANDLE create_event(BOOL manual_reset, BOOL initial_state, const char *name)
{
    if (name && *name) {
        pthread_mutex_lock(&named_mutex);
        bool wrong_type;
        RRObject *existing = find_named(name, RR_OBJECT_EVENT, &wrong_type);
        if (existing || wrong_type) {
            pthread_mutex_unlock(&named_mutex);
            SetLastError(wrong_type ? ERROR_INVALID_HANDLE : ERROR_ALREADY_EXISTS);
            return existing;
        }
        pthread_mutex_unlock(&named_mutex);
    }
    RREvent *event = rr95_object_new(sizeof *event, RR_OBJECT_EVENT, event_destroy);
    if (!event) return NULL;
    event->base.signaled = event_signaled;
    event->base.acquire = event_acquire;
    event->manual = manual_reset != FALSE;
    event->set = initial_state != FALSE;
    if (name && *name) {
        pthread_mutex_lock(&named_mutex);
        event->named = true;
        remember_named(name, &event->base);
        pthread_mutex_unlock(&named_mutex);
    }
    SetLastError(ERROR_SUCCESS);
    return event;
}

RR95_WEAK HANDLE WINAPI CreateEventA(LPSECURITY_ATTRIBUTES security, BOOL manual_reset, BOOL initial_state,
                                     LPCSTR name)
{
    (void)security;
    return create_event(manual_reset, initial_state, name);
}

HANDLE WINAPI rr95_native_CreateEventA(LPSECURITY_ATTRIBUTES security, BOOL manual_reset, BOOL initial_state,
                                       LPCSTR name);
HANDLE WINAPI rr95_native_CreateEventA(LPSECURITY_ATTRIBUTES security, BOOL manual_reset, BOOL initial_state,
                                       LPCSTR name)
{
    (void)security;
    return create_event(manual_reset, initial_state, name);
}

HANDLE WINAPI CreateEventW(LPSECURITY_ATTRIBUTES security, BOOL manual_reset, BOOL initial_state, LPCWSTR name)
{
    (void)security;
    char narrow[128] = "";
    if (name) rr95_wide_to_acp(name, -1, narrow, sizeof narrow);
    return create_event(manual_reset, initial_state, name ? narrow : NULL);
}

static RREvent *event_from(HANDLE handle)
{
    RREvent *event = (RREvent *)rr95_object_from(handle, RR_OBJECT_EVENT);
    if (!event) SetLastError(ERROR_INVALID_HANDLE);
    return event;
}

BOOL WINAPI SetEvent(HANDLE handle)
{
    RREvent *event = event_from(handle);
    if (!event) return FALSE;
    rr95_wait_lock();
    event->set = true;
    rr95_wait_broadcast();
    rr95_wait_unlock();
    return TRUE;
}

BOOL WINAPI ResetEvent(HANDLE handle)
{
    RREvent *event = event_from(handle);
    if (!event) return FALSE;
    rr95_wait_lock();
    event->set = false;
    rr95_wait_unlock();
    return TRUE;
}

BOOL WINAPI PulseEvent(HANDLE handle)
{
    RREvent *event = event_from(handle);
    if (!event) return FALSE;
    rr95_wait_lock();
    event->set = true;
    rr95_wait_broadcast();
    rr95_wait_unlock();
    sched_yield();
    rr95_wait_lock();
    event->set = false;
    rr95_wait_unlock();
    return TRUE;
}

typedef struct RRSemaphore {
    RRObject base;
    LONG count;
    LONG maximum;
    bool named;
} RRSemaphore;

static void semaphore_destroy(RRObject *object)
{
    if (((RRSemaphore *)object)->named) forget_named(object);
}

static bool semaphore_signaled(RRObject *object)
{
    return ((RRSemaphore *)object)->count > 0;
}

static void semaphore_acquire(RRObject *object)
{
    --((RRSemaphore *)object)->count;
}

static HANDLE create_semaphore(LONG initial_count, LONG maximum_count, const char *name)
{
    if (maximum_count <= 0 || initial_count < 0 || initial_count > maximum_count) {
        SetLastError(ERROR_INVALID_PARAMETER);
        return NULL;
    }
    bool named = name && *name;
    if (named) {
        pthread_mutex_lock(&named_mutex);
        bool stop;
        RRObject *existing = open_named(name, RR_OBJECT_SEMAPHORE, &stop);
        if (stop) {
            pthread_mutex_unlock(&named_mutex);
            return existing;
        }
    }
    RRSemaphore *semaphore = rr95_object_new(sizeof *semaphore, RR_OBJECT_SEMAPHORE, semaphore_destroy);
    if (semaphore) {
        semaphore->base.signaled = semaphore_signaled;
        semaphore->base.acquire = semaphore_acquire;
        semaphore->count = initial_count;
        semaphore->maximum = maximum_count;
        if (named) {
            semaphore->named = true;
            remember_named(name, &semaphore->base);
        }
    }
    if (named) pthread_mutex_unlock(&named_mutex);
    if (semaphore) SetLastError(ERROR_SUCCESS);
    return semaphore;
}

RR95_WEAK HANDLE WINAPI CreateSemaphoreA(LPSECURITY_ATTRIBUTES security, LONG initial_count, LONG maximum_count,
                                         LPCSTR name)
{
    (void)security;
    return create_semaphore(initial_count, maximum_count, name);
}

HANDLE WINAPI rr95_native_CreateSemaphoreA(LPSECURITY_ATTRIBUTES security, LONG initial_count, LONG maximum_count,
                                           LPCSTR name);
HANDLE WINAPI rr95_native_CreateSemaphoreA(LPSECURITY_ATTRIBUTES security, LONG initial_count, LONG maximum_count,
                                           LPCSTR name)
{
    (void)security;
    return create_semaphore(initial_count, maximum_count, name);
}

BOOL WINAPI ReleaseSemaphore(HANDLE handle, LONG release_count, LPLONG previous_count)
{
    RRSemaphore *semaphore = (RRSemaphore *)rr95_object_from(handle, RR_OBJECT_SEMAPHORE);
    if (!semaphore) {
        SetLastError(ERROR_INVALID_HANDLE);
        return FALSE;
    }
    rr95_wait_lock();
    if (release_count <= 0 || semaphore->count > semaphore->maximum - release_count) {
        rr95_wait_unlock();
        SetLastError(ERROR_TOO_MANY_POSTS);
        return FALSE;
    }
    if (previous_count) *previous_count = semaphore->count;
    semaphore->count += release_count;
    rr95_wait_broadcast();
    rr95_wait_unlock();
    return TRUE;
}

typedef struct RRMutex {
    RRObject base;
    DWORD owner;
    unsigned depth;
    bool named;
} RRMutex;

static void mutex_destroy(RRObject *object)
{
    if (((RRMutex *)object)->named) forget_named(object);
}

static bool mutex_signaled(RRObject *object)
{
    RRMutex *mutex = (RRMutex *)object;
    return !mutex->depth || mutex->owner == GetCurrentThreadId();
}

static void mutex_acquire(RRObject *object)
{
    RRMutex *mutex = (RRMutex *)object;
    mutex->owner = GetCurrentThreadId();
    ++mutex->depth;
}

HANDLE WINAPI CreateMutexA(LPSECURITY_ATTRIBUTES security, BOOL initial_owner, LPCSTR name)
{
    (void)security;
    bool named = name && *name;
    if (named) {
        pthread_mutex_lock(&named_mutex);
        bool stop;
        RRObject *existing = open_named(name, RR_OBJECT_MUTEX, &stop);
        if (stop) {
            pthread_mutex_unlock(&named_mutex);
            return existing;
        }
    }
    RRMutex *mutex = rr95_object_new(sizeof *mutex, RR_OBJECT_MUTEX, mutex_destroy);
    if (mutex) {
        mutex->base.signaled = mutex_signaled;
        mutex->base.acquire = mutex_acquire;
        if (initial_owner) {
            mutex->owner = GetCurrentThreadId();
            mutex->depth = 1;
        }
        if (named) {
            mutex->named = true;
            remember_named(name, &mutex->base);
        }
    }
    if (named) pthread_mutex_unlock(&named_mutex);
    if (mutex) SetLastError(ERROR_SUCCESS);
    return mutex;
}

BOOL WINAPI ReleaseMutex(HANDLE handle)
{
    RRMutex *mutex = (RRMutex *)rr95_object_from(handle, RR_OBJECT_MUTEX);
    if (!mutex) {
        SetLastError(ERROR_INVALID_HANDLE);
        return FALSE;
    }
    rr95_wait_lock();
    if (!mutex->depth || mutex->owner != GetCurrentThreadId()) {
        rr95_wait_unlock();
        SetLastError(ERROR_NOT_OWNER);
        return FALSE;
    }
    if (!--mutex->depth) {
        mutex->owner = 0;
        rr95_wait_broadcast();
    }
    rr95_wait_unlock();
    return TRUE;
}

static uint64_t deadline_after(DWORD milliseconds)
{
    if (milliseconds == INFINITE) return UINT64_MAX;
    return rr95_monotonic_ns() + (uint64_t)milliseconds * 1000000u;
}

static DWORD wait_objects(DWORD count, const HANDLE *handles, BOOL wait_all, DWORD milliseconds)
{
    if (!count || count > MAXIMUM_WAIT_OBJECTS || !handles) {
        SetLastError(ERROR_INVALID_PARAMETER);
        return WAIT_FAILED;
    }
    RRObject *objects[MAXIMUM_WAIT_OBJECTS];
    for (DWORD i = 0; i < count; ++i) {
        objects[i] = rr95_object_any(handles[i]);
        if (!objects[i] || !objects[i]->signaled) {
            SetLastError(ERROR_INVALID_HANDLE);
            return WAIT_FAILED;
        }
    }
    uint64_t deadline = deadline_after(milliseconds);
    rr95_wait_lock();
    for (;;) {
        if (wait_all) {
            bool all = true;
            for (DWORD i = 0; i < count && all; ++i) all = objects[i]->signaled(objects[i]);
            if (all) {
                for (DWORD i = 0; i < count; ++i) {
                    if (objects[i]->acquire) objects[i]->acquire(objects[i]);
                }
                rr95_wait_unlock();
                return WAIT_OBJECT_0;
            }
        } else {
            for (DWORD i = 0; i < count; ++i) {
                if (objects[i]->signaled(objects[i])) {
                    if (objects[i]->acquire) objects[i]->acquire(objects[i]);
                    rr95_wait_unlock();
                    return WAIT_OBJECT_0 + i;
                }
            }
        }
        if (!milliseconds || (deadline != UINT64_MAX && rr95_monotonic_ns() >= deadline)) {
            rr95_wait_unlock();
            return WAIT_TIMEOUT;
        }
        rr95_wait_timed(deadline);
    }
}

DWORD WINAPI rr95_native_WaitForSingleObject(HANDLE handle, DWORD milliseconds);
DWORD WINAPI rr95_native_WaitForSingleObject(HANDLE handle, DWORD milliseconds)
{
    if (handle == RR95_CURRENT_THREAD || handle == RR95_CURRENT_PROCESS) {
        if (milliseconds == INFINITE) {
            for (;;) pause();
        }
        Sleep(milliseconds);
        return WAIT_TIMEOUT;
    }
    return wait_objects(1, &handle, FALSE, milliseconds);
}

RR95_WEAK DWORD WINAPI WaitForSingleObject(HANDLE handle, DWORD milliseconds)
{
    return rr95_native_WaitForSingleObject(handle, milliseconds);
}

DWORD WINAPI WaitForSingleObjectEx(HANDLE handle, DWORD milliseconds, BOOL alertable)
{
    (void)alertable;
    return WaitForSingleObject(handle, milliseconds);
}

DWORD WINAPI WaitForMultipleObjects(DWORD count, const HANDLE *handles, BOOL wait_all, DWORD milliseconds)
{
    return wait_objects(count, handles, wait_all, milliseconds);
}

static pthread_mutex_t *section_mutex(LPCRITICAL_SECTION section)
{
    pthread_mutex_t *mutex = __atomic_load_n((pthread_mutex_t **)&section->DebugInfo, __ATOMIC_ACQUIRE);
    if (mutex) return mutex;
    pthread_mutex_t *created = malloc(sizeof *created);
    if (!created) abort();
    pthread_mutexattr_t attributes;
    pthread_mutexattr_init(&attributes);
    pthread_mutexattr_settype(&attributes, PTHREAD_MUTEX_RECURSIVE);
    pthread_mutex_init(created, &attributes);
    pthread_mutexattr_destroy(&attributes);
    void *expected = NULL;
    if (__atomic_compare_exchange_n(&section->DebugInfo, &expected, created, false, __ATOMIC_ACQ_REL,
                                    __ATOMIC_ACQUIRE)) {
        return created;
    }
    pthread_mutex_destroy(created);
    free(created);
    return expected;
}

void WINAPI InitializeCriticalSection(LPCRITICAL_SECTION section)
{
    memset(section, 0, sizeof *section);
    section_mutex(section);
}

BOOL WINAPI InitializeCriticalSectionAndSpinCount(LPCRITICAL_SECTION section, DWORD spin_count)
{
    (void)spin_count;
    InitializeCriticalSection(section);
    return TRUE;
}

void WINAPI EnterCriticalSection(LPCRITICAL_SECTION section)
{
    pthread_mutex_lock(section_mutex(section));
    ++section->RecursionCount;
}

BOOL WINAPI TryEnterCriticalSection(LPCRITICAL_SECTION section)
{
    if (pthread_mutex_trylock(section_mutex(section))) return FALSE;
    ++section->RecursionCount;
    return TRUE;
}

void WINAPI LeaveCriticalSection(LPCRITICAL_SECTION section)
{
    --section->RecursionCount;
    pthread_mutex_unlock(section_mutex(section));
}

void WINAPI DeleteCriticalSection(LPCRITICAL_SECTION section)
{
    pthread_mutex_t *mutex = section->DebugInfo;
    if (mutex) {
        pthread_mutex_destroy(mutex);
        free(mutex);
    }
    section->DebugInfo = NULL;
}

static pthread_rwlock_t *srw_lock(PSRWLOCK lock)
{
    pthread_rwlock_t *rw = __atomic_load_n((pthread_rwlock_t **)&lock->Ptr, __ATOMIC_ACQUIRE);
    if (rw) return rw;
    pthread_rwlock_t *created = malloc(sizeof *created);
    if (!created) abort();
    pthread_rwlock_init(created, NULL);
    void *expected = NULL;
    if (__atomic_compare_exchange_n(&lock->Ptr, &expected, created, false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) {
        return created;
    }
    pthread_rwlock_destroy(created);
    free(created);
    return expected;
}

void WINAPI InitializeSRWLock(PSRWLOCK lock)
{
    lock->Ptr = NULL;
}

void WINAPI AcquireSRWLockExclusive(PSRWLOCK lock)
{
    pthread_rwlock_wrlock(srw_lock(lock));
}

void WINAPI AcquireSRWLockShared(PSRWLOCK lock)
{
    pthread_rwlock_rdlock(srw_lock(lock));
}

void WINAPI ReleaseSRWLockExclusive(PSRWLOCK lock)
{
    pthread_rwlock_unlock(srw_lock(lock));
}

void WINAPI ReleaseSRWLockShared(PSRWLOCK lock)
{
    pthread_rwlock_unlock(srw_lock(lock));
}

BOOLEAN WINAPI TryAcquireSRWLockExclusive(PSRWLOCK lock)
{
    return pthread_rwlock_trywrlock(srw_lock(lock)) == 0;
}

typedef struct Condition {
    pthread_cond_t cond;
} Condition;

static pthread_cond_t *condition(PCONDITION_VARIABLE variable)
{
    pthread_cond_t *cond = __atomic_load_n((pthread_cond_t **)&variable->Ptr, __ATOMIC_ACQUIRE);
    if (cond) return cond;
    pthread_cond_t *created = malloc(sizeof *created);
    if (!created) abort();
    pthread_condattr_t attributes;
    pthread_condattr_init(&attributes);
    pthread_condattr_setclock(&attributes, CLOCK_MONOTONIC);
    pthread_cond_init(created, &attributes);
    pthread_condattr_destroy(&attributes);
    void *expected = NULL;
    if (__atomic_compare_exchange_n(&variable->Ptr, &expected, created, false, __ATOMIC_ACQ_REL,
                                    __ATOMIC_ACQUIRE)) {
        return created;
    }
    pthread_cond_destroy(created);
    free(created);
    return expected;
}

void WINAPI InitializeConditionVariable(PCONDITION_VARIABLE variable)
{
    variable->Ptr = NULL;
}

BOOL WINAPI SleepConditionVariableCS(PCONDITION_VARIABLE variable, PCRITICAL_SECTION section, DWORD milliseconds)
{
    pthread_cond_t *cond = condition(variable);
    pthread_mutex_t *mutex = section_mutex(section);
    LONG depth = section->RecursionCount;
    section->RecursionCount = 0;
    int result;
    if (milliseconds == INFINITE) {
        result = pthread_cond_wait(cond, mutex);
    } else {
        uint64_t deadline = deadline_after(milliseconds);
        struct timespec until = {(time_t)(deadline / 1000000000u), (long)(deadline % 1000000000u)};
        result = pthread_cond_timedwait(cond, mutex, &until);
    }
    section->RecursionCount = depth;
    if (result == ETIMEDOUT) {
        SetLastError(ERROR_TIMEOUT);
        return FALSE;
    }
    return TRUE;
}

BOOL WINAPI SleepConditionVariableSRW(PCONDITION_VARIABLE variable, PSRWLOCK lock, DWORD milliseconds, ULONG flags)
{
    (void)flags;
    ReleaseSRWLockExclusive(lock);
    Sleep(milliseconds == INFINITE ? 1 : (milliseconds < 1 ? 0 : 1));
    (void)variable;
    AcquireSRWLockExclusive(lock);
    return TRUE;
}

void WINAPI WakeConditionVariable(PCONDITION_VARIABLE variable)
{
    pthread_cond_signal(condition(variable));
}

void WINAPI WakeAllConditionVariable(PCONDITION_VARIABLE variable)
{
    pthread_cond_broadcast(condition(variable));
}

static pthread_mutex_t once_mutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_t once_owner;
static int once_depth;

void WINAPI InitOnceInitialize(PINIT_ONCE once)
{
    once->Ptr = NULL;
}

BOOL WINAPI InitOnceExecuteOnce(PINIT_ONCE once, PINIT_ONCE_FN function, PVOID parameter, LPVOID *context)
{
    void *done = (void *)(uintptr_t)1;
    if (__atomic_load_n(&once->Ptr, __ATOMIC_ACQUIRE) == done) return TRUE;
    bool nested = once_depth && pthread_equal(once_owner, pthread_self());
    if (!nested) pthread_mutex_lock(&once_mutex);
    ++once_depth;
    once_owner = pthread_self();
    BOOL ok = TRUE;
    if (__atomic_load_n(&once->Ptr, __ATOMIC_ACQUIRE) != done) {
        ok = function(once, parameter, context);
        if (ok) __atomic_store_n(&once->Ptr, done, __ATOMIC_RELEASE);
    }
    --once_depth;
    if (!nested) pthread_mutex_unlock(&once_mutex);
    return ok;
}
