// kernel32 critical sections on the Vita's lightweight mutexes.
//
// A Win32 critical section is recursive (the owning thread may enter it
// again) and needs no kernel call when it is free; SceKernelLwMutex with the
// recursive attribute is the same object. The mutex's work area must stay
// where it was created, so the CRITICAL_SECTION holds a pointer to one.

#include <windows.h>

#include <malloc.h>
#include <stdlib.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/kernel/processmgr.h>

void WINAPI InitializeCriticalSection(LPCRITICAL_SECTION cs)
{
	SceKernelLwMutexWork* work = (SceKernelLwMutexWork*)memalign(8, sizeof(SceKernelLwMutexWork));
	sceKernelCreateLwMutex(work, "nolf_cs", SCE_KERNEL_MUTEX_ATTR_RECURSIVE, 0, NULL);
	cs->impl = work;
}

void WINAPI DeleteCriticalSection(LPCRITICAL_SECTION cs)
{
	SceKernelLwMutexWork* work = (SceKernelLwMutexWork*)cs->impl;
	if (!work)
		return;
	sceKernelDeleteLwMutex(work);
	free(work);
	cs->impl = NULL;
}

void WINAPI EnterCriticalSection(LPCRITICAL_SECTION cs)
{
	sceKernelLockLwMutex((SceKernelLwMutexWork*)cs->impl, 1, NULL);
}

void WINAPI LeaveCriticalSection(LPCRITICAL_SECTION cs)
{
	sceKernelUnlockLwMutex((SceKernelLwMutexWork*)cs->impl, 1);
}

// --- Kernel objects: events, threads and files (windows.h).
//
// A handle points to one object, with a reference count: CloseHandle drops
// the caller's reference, a running thread holds one on its own handle
// until it returns. An event is manual or auto reset; a thread's handle is
// signalled when the thread has returned, as on Windows. All waits share
// one lock and one list of waiters, so a wait on several objects
// (WaitForMultipleObjects) and PulseEvent are exact: these objects are few
// and rarely signalled, so the shared lock costs nothing that matters.

#include <pthread.h>

#include "win32_internal.h"

namespace
{
enum KType
{
	kEvent = 0x45564E54,  // "EVNT"
	kThread = 0x54485244, // "THRD"
};

struct KObject
{
	KType type;
	int refs;
	bool signaled;
	bool manual;
	unsigned pulses; // PulseEvent count: a waiter that saw it change wakes
	LPTHREAD_START_ROUTINE start;
	void* param;
	DWORD exitCode;
};

// Not a pthread condition variable: under load its broadcast was lost now
// and then, and the loading screen waited for ever on an event already set.
// Every waiting thread has its own kernel semaphore, on a list guarded by one
// lock: a signal between the unlock and the wait stays counted.
struct Mutex
{
	SceKernelLwMutexWork work;
	Mutex() { sceKernelCreateLwMutex(&work, "win32_sync", 0, 0, NULL); }
} __attribute__((aligned(8)));
Mutex& TheLock() { static Mutex m; return m; }
Mutex& g_LockInit = TheLock(); // made before main, with one thread
void Lock() { sceKernelLockLwMutex(&TheLock().work, 1, NULL); }
void Unlock() { sceKernelUnlockLwMutex(&TheLock().work, 1); }

struct Waiter
{
	SceUID sema;
	bool waiting;
	Waiter* next;
};
Waiter* g_Waiters; // never freed: as many as threads ever waited at once

// With the lock held
void WakeAll()
{
	for (Waiter* w = g_Waiters; w; w = w->next)
		if (w->waiting)
		{
			w->waiting = false;
			sceKernelSignalSema(w->sema, 1);
		}
}

// With the lock held, which it drops while it sleeps. False on time out.
bool Sleep1(SceUInt32* timeout_us)
{
	static Waiter* s_Free; // linked through the word after each waiter
	Waiter* w = s_Free;
	if (w)
	{
		s_Free = *(Waiter**)&w[1];
	}
	else
	{
		w = (Waiter*)calloc(1, sizeof(Waiter) + sizeof(Waiter*));
		w->sema = sceKernelCreateSema("win32_wait", 0, 0, 1, NULL);
		w->next = g_Waiters;
		g_Waiters = w;
	}
	w->waiting = true;
	Unlock();
	int r = sceKernelWaitSema(w->sema, 1, timeout_us);
	Lock();
	if (r < 0 && !w->waiting) // signalled just after the time out
		r = sceKernelPollSema(w->sema, 1);
	w->waiting = false;
	*(Waiter**)&w[1] = s_Free;
	s_Free = w;
	return r >= 0;
}

KObject* NewObject(KType type, bool manual, bool signaled)
{
	KObject* o = (KObject*)calloc(1, sizeof(KObject));
	if (!o)
		return NULL;
	o->type = type;
	o->refs = 1;
	o->manual = manual;
	o->signaled = signaled;
	return o;
}

KObject* AsObject(HANDLE h)
{
	KObject* o = (KObject*)h;
	if (!o || o == (KObject*)INVALID_HANDLE_VALUE || (o->type != kEvent && o->type != kThread))
		return NULL;
	return o;
}

// With the lock held
void ReleaseLocked(KObject* o)
{
	if (--o->refs > 0)
		return;
	o->type = (KType)0;
	free(o);
}

void* ThreadMain(void* arg)
{
	KObject* o = (KObject*)arg;
	DWORD code = o->start(o->param);
	Lock();
	o->exitCode = code;
	o->signaled = true;
	WakeAll();
	ReleaseLocked(o);
	Unlock();
	return NULL;
}

// Wait until one of the objects (or all, if all) is signalled. With the lock
// held. Returns WAIT_OBJECT_0 + index, WAIT_TIMEOUT or WAIT_FAILED.
DWORD WaitLocked(DWORD count, KObject* const* objs, bool all, DWORD timeout_ms)
{
	SceUInt64 until = sceKernelGetProcessTimeWide() + (SceUInt64)timeout_ms * 1000;
	unsigned pulses[64];
	for (DWORD i = 0; i < count; ++i)
		pulses[i] = objs[i]->pulses;
	for (;;)
	{
		if (all)
		{
			DWORD ready = 0;
			for (DWORD i = 0; i < count; ++i)
				if (objs[i]->signaled)
					++ready;
			if (ready == count)
			{
				for (DWORD i = 0; i < count; ++i)
					if (objs[i]->type == kEvent && !objs[i]->manual)
						objs[i]->signaled = false;
				return WAIT_OBJECT_0;
			}
		}
		else
		{
			for (DWORD i = 0; i < count; ++i)
			{
				if (objs[i]->signaled || objs[i]->pulses != pulses[i])
				{
					if (objs[i]->signaled && objs[i]->type == kEvent && !objs[i]->manual)
						objs[i]->signaled = false;
					return WAIT_OBJECT_0 + i;
				}
			}
		}
		if (timeout_ms == 0)
			return WAIT_TIMEOUT;
		if (timeout_ms == INFINITE)
			Sleep1(NULL);
		else
		{
			SceUInt64 now = sceKernelGetProcessTimeWide();
			SceUInt32 left = now < until ? (SceUInt32)(until - now > 0x7fffffff ? 0x7fffffff : until - now) : 0;
			if (!left || (!Sleep1(&left) && sceKernelGetProcessTimeWide() >= until))
				timeout_ms = 0; // one last look, then time out
		}
	}
}
} // namespace

HANDLE WINAPI CreateEventA(LPSECURITY_ATTRIBUTES, BOOL manual_reset, BOOL initial_state, LPCSTR)
{
	KObject* o = NewObject(kEvent, manual_reset != FALSE, initial_state != FALSE);
	if (!o)
		nolf_set_last_error(ERROR_NOT_ENOUGH_MEMORY);
	return (HANDLE)o;
}

static BOOL SetEventState(HANDLE h, int op)
{
	KObject* o = AsObject(h);
	if (!o || o->type != kEvent)
	{
		nolf_set_last_error(ERROR_INVALID_HANDLE);
		return FALSE;
	}
	Lock();
	if (op == 0)
		o->signaled = false;
	else if (op == 1)
	{
		o->signaled = true;
		WakeAll();
	}
	else
	{
		// PulseEvent: wake every waiter there is now and leave the event
		// reset (Windows wakes only one for an auto-reset event; the
		// engine pulses only its manual one, lthread.cpp)
		++o->pulses;
		o->signaled = false;
		WakeAll();
	}
	Unlock();
	return TRUE;
}

BOOL WINAPI SetEvent(HANDLE h)
{
	return SetEventState(h, 1);
}

BOOL WINAPI ResetEvent(HANDLE h)
{
	return SetEventState(h, 0);
}

BOOL WINAPI PulseEvent(HANDLE h)
{
	return SetEventState(h, 2);
}

DWORD WINAPI WaitForSingleObject(HANDLE h, DWORD timeout_ms)
{
	return WaitForMultipleObjects(1, &h, FALSE, timeout_ms);
}

DWORD WINAPI WaitForMultipleObjects(DWORD count, const HANDLE* handles, BOOL wait_all, DWORD timeout_ms)
{
	KObject* objs[64];
	if (count == 0 || count > 64)
	{
		nolf_set_last_error(ERROR_INVALID_PARAMETER);
		return WAIT_FAILED;
	}
	for (DWORD i = 0; i < count; ++i)
	{
		objs[i] = AsObject(handles[i]);
		if (!objs[i])
		{
			nolf_set_last_error(ERROR_INVALID_HANDLE);
			return WAIT_FAILED;
		}
	}
	Lock();
	DWORD r = WaitLocked(count, objs, wait_all != FALSE, timeout_ms);
	Unlock();
	return r;
}

HANDLE WINAPI CreateThread(LPSECURITY_ATTRIBUTES, SIZE_T stack, LPTHREAD_START_ROUTINE start, LPVOID param, DWORD flags, LPDWORD thread_id)
{
	if (flags & 0x4) // CREATE_SUSPENDED: no caller of the game uses it
		nolf_log("CreateThread: CREATE_SUSPENDED is not supported, the thread starts now");
	KObject* o = NewObject(kThread, true, false);
	if (!o)
	{
		nolf_set_last_error(ERROR_NOT_ENOUGH_MEMORY);
		return NULL;
	}
	o->start = start;
	o->param = param;
	o->refs = 2; // the caller's handle and the running thread
	pthread_attr_t attr;
	pthread_attr_init(&attr);
	// Windows' default stack is 1 MB
	pthread_attr_setstacksize(&attr, stack ? stack : 1024 * 1024);
	pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
	pthread_t t;
	int err = pthread_create(&t, &attr, ThreadMain, o);
	pthread_attr_destroy(&attr);
	if (err)
	{
		free(o);
		nolf_set_last_error(ERROR_NOT_ENOUGH_MEMORY);
		return NULL;
	}
	if (thread_id)
		*thread_id = (DWORD)(uintptr_t)o;
	return (HANDLE)o;
}

BOOL WINAPI CloseHandle(HANDLE h)
{
	if (nolf_is_file_handle(h))
		return nolf_close_file_handle(h);
	KObject* o = AsObject(h);
	if (!o)
	{
		nolf_set_last_error(ERROR_INVALID_HANDLE);
		return FALSE;
	}
	Lock();
	ReleaseLocked(o);
	Unlock();
	return TRUE;
}

extern "C" BOOL nolf_gdi_delete(HANDLE h);
BOOL WINAPI DeleteObject(HANDLE h)
{
	// GDI refuses a kernel object: windows.h
	return nolf_gdi_delete(h);
}
