// Minimal Win32 shim so NetLink/Inbound build natively on Linux for the
// loopback test (tools/netlink_loopback). Only what those two files use.
#ifndef KC_WIN_SHIM_H
#define KC_WIN_SHIM_H
#include <pthread.h>
#include <time.h>
#include <unistd.h>
#include <stdio.h>
#include <stdarg.h>
typedef unsigned long DWORD;
typedef long LONG;
typedef void* LPVOID;
typedef void* HANDLE;
typedef int BOOL;
typedef long long LONGLONG;
#define WINAPI
#define INFINITE 0xFFFFFFFFul
#define WAIT_OBJECT_0 0ul
#define __int64 long long
typedef union { struct { DWORD LowPart; LONG HighPart; } u; LONGLONG QuadPart; } LARGE_INTEGER;
typedef struct { pthread_mutex_t m; } CRITICAL_SECTION;
inline void InitializeCriticalSection(CRITICAL_SECTION* c) {
    pthread_mutexattr_t a; pthread_mutexattr_init(&a);
    pthread_mutexattr_settype(&a, PTHREAD_MUTEX_RECURSIVE);
    pthread_mutex_init(&c->m, &a); pthread_mutexattr_destroy(&a); }
inline void DeleteCriticalSection(CRITICAL_SECTION* c) { pthread_mutex_destroy(&c->m); }
inline void EnterCriticalSection(CRITICAL_SECTION* c) { pthread_mutex_lock(&c->m); }
inline void LeaveCriticalSection(CRITICAL_SECTION* c) { pthread_mutex_unlock(&c->m); }
inline LONG InterlockedExchange(volatile LONG* t, LONG v) { return __sync_lock_test_and_set(t, v); }
inline LONG InterlockedIncrement(volatile LONG* t) { return __sync_add_and_fetch(t, 1); }
inline DWORD GetTickCount() { timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts);
    return (DWORD)(ts.tv_sec * 1000ull + ts.tv_nsec / 1000000ull); }
inline void Sleep(DWORD ms) { usleep(ms * 1000); }
inline BOOL QueryPerformanceFrequency(LARGE_INTEGER* f) { f->QuadPart = 1000000000ll; return 1; }
inline BOOL QueryPerformanceCounter(LARGE_INTEGER* c) { timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts);
    c->QuadPart = ts.tv_sec * 1000000000ll + ts.tv_nsec; return 1; }
inline void OutputDebugStringA(const char*) {}
#define _snprintf snprintf
typedef DWORD (*LPTHREAD_START_ROUTINE)(LPVOID);
struct KcThread { pthread_t t; LPTHREAD_START_ROUTINE fn; LPVOID arg; };
inline void* kcThreadMain(void* p) { KcThread* k = (KcThread*)p; k->fn(k->arg); return 0; }
inline HANDLE CreateThread(void*, int, LPTHREAD_START_ROUTINE fn, LPVOID arg, int, void*) {
    KcThread* k = new KcThread; k->fn = fn; k->arg = arg;
    if (pthread_create(&k->t, 0, kcThreadMain, k) != 0) { delete k; return 0; }
    return (HANDLE)k; }
inline DWORD WaitForSingleObject(HANDLE h, DWORD) { pthread_join(((KcThread*)h)->t, 0); return WAIT_OBJECT_0; }
inline BOOL CloseHandle(HANDLE h) { delete (KcThread*)h; return 1; }
#endif
