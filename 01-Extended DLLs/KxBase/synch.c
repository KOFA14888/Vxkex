///////////////////////////////////////////////////////////////////////////////
//
// Module Name:
//
//     synch.c
//
// Abstract:
//
//     Contains functions related to thread synchronization.
//
// Author:
//
//     vxiiduu (11-Feb-2022)
//
// Environment:
//
//     Win32 mode.
//
// Revision History:
//
//     vxiiduu              11-Feb-2022  Initial creation.
//
///////////////////////////////////////////////////////////////////////////////

#include "buildcfg.h"
#include "kxbasep.h"

//
// This function is a wrapper around (Kex)RtlWaitOnAddress.
//
KXBASEAPI BOOL WINAPI WaitOnAddress(
	IN	VOLATILE VOID	*Address,
	IN	PVOID			CompareAddress,
	IN	SIZE_T			AddressSize,
	IN	DWORD			Milliseconds OPTIONAL)
{
	NTSTATUS Status;
	PLARGE_INTEGER TimeOutPointer;
	LARGE_INTEGER TimeOut;

	TimeOutPointer = BaseFormatTimeOut(&TimeOut, Milliseconds);

	Status = RtlWaitOnAddress(
		Address,
		CompareAddress,
		AddressSize,
		TimeOutPointer);

	BaseSetLastNTError(Status);
	
	if (NT_SUCCESS(Status) && Status != STATUS_TIMEOUT) {
		return TRUE;
	} else {
		return FALSE;
	}
}

//
// api-ms-win-core-synch-l1-2-0 synchronization barriers.
//
// Windows 7 has no implementation of these, but plenty of modern applications
// (Chromium-based launchers, C++20 code, various game engines) import them from
// api-ms-win-core-synch-l1-2-0.dll. Without them the whole module fails to
// load, so we provide a working implementation on top of manual reset events.
//
// The barrier object is opaque to callers, and its contents must not be
// inspected, therefore we only use the caller supplied address as a key into
// our own table.
//

#define BASE_BARRIER_MAX		64

typedef struct _BASE_BARRIER_ENTRY {
	PVOID	Key;
	HANDLE	Events[2];
	LONG	Index;
	LONG	Count;
	LONG	Threshold;
} BASE_BARRIER_ENTRY;

STATIC SRWLOCK BaseBarrierLock = SRWLOCK_INIT;
STATIC BASE_BARRIER_ENTRY BaseBarrierEntries[BASE_BARRIER_MAX];

STATIC BASE_BARRIER_ENTRY *BaseLookupBarrierLocked(
	IN	PVOID	Key)
{
	LONG Index;

	for (Index = 0; Index < BASE_BARRIER_MAX; Index++) {
		if (BaseBarrierEntries[Index].Key == Key) {
			return &BaseBarrierEntries[Index];
		}
	}

	return NULL;
}

KXBASEAPI BOOL WINAPI InitializeSynchronizationBarrier(
	IN OUT	LPSYNCHRONIZATION_BARRIER	Barrier,
	IN		LONG						ThreadCount,
	IN		LONG						SpinCount)
{
	BASE_BARRIER_ENTRY *Entry;
	LONG Index;

	UNREFERENCED_PARAMETER(SpinCount);

	if (Barrier == NULL || ThreadCount < 1) {
		RtlSetLastWin32Error(ERROR_INVALID_PARAMETER);
		return FALSE;
	}

	AcquireSRWLockExclusive(&BaseBarrierLock);
	Entry = BaseLookupBarrierLocked((PVOID) Barrier);

	if (Entry == NULL) {
		for (Index = 0; Index < BASE_BARRIER_MAX; Index++) {
			if (BaseBarrierEntries[Index].Key == NULL) {
				Entry = &BaseBarrierEntries[Index];
				break;
			}
		}

		if (Entry == NULL) {
			ReleaseSRWLockExclusive(&BaseBarrierLock);
			RtlSetLastWin32Error(ERROR_NOT_ENOUGH_MEMORY);
			return FALSE;
		}

		Entry->Events[0] = CreateEventW(NULL, TRUE, FALSE, NULL);
		Entry->Events[1] = CreateEventW(NULL, TRUE, FALSE, NULL);

		if (Entry->Events[0] == NULL || Entry->Events[1] == NULL) {
			if (Entry->Events[0] != NULL) {
				CloseHandle(Entry->Events[0]);
			}

			if (Entry->Events[1] != NULL) {
				CloseHandle(Entry->Events[1]);
			}

			RtlZeroMemory(Entry, sizeof(BASE_BARRIER_ENTRY));
			ReleaseSRWLockExclusive(&BaseBarrierLock);
			RtlSetLastWin32Error(ERROR_NOT_ENOUGH_MEMORY);
			return FALSE;
		}

		Entry->Key = (PVOID) Barrier;
	}

	Entry->Index = 0;
	Entry->Count = 0;
	Entry->Threshold = ThreadCount;
	ResetEvent(Entry->Events[0]);
	ResetEvent(Entry->Events[1]);
	ReleaseSRWLockExclusive(&BaseBarrierLock);

	return TRUE;
}

KXBASEAPI BOOL WINAPI EnterSynchronizationBarrier(
	IN OUT	LPSYNCHRONIZATION_BARRIER	Barrier,
	IN		ULONG						Flags)
{
	BASE_BARRIER_ENTRY *Entry;
	LONG Index;

	UNREFERENCED_PARAMETER(Flags);

	if (Barrier == NULL) {
		RtlSetLastWin32Error(ERROR_INVALID_PARAMETER);
		return FALSE;
	}

	AcquireSRWLockExclusive(&BaseBarrierLock);
	Entry = BaseLookupBarrierLocked((PVOID) Barrier);

	if (Entry == NULL) {
		//
		// The barrier was never initialized. Behave as if the caller were the
		// only participant instead of blocking forever.
		//

		ReleaseSRWLockExclusive(&BaseBarrierLock);
		return TRUE;
	}

	Index = Entry->Index;
	Entry->Count++;

	if (Entry->Count >= Entry->Threshold) {
		LONG NextIndex;

		NextIndex = Index ^ 1;
		Entry->Count = 0;
		ResetEvent(Entry->Events[NextIndex]);
		Entry->Index = NextIndex;

		ReleaseSRWLockExclusive(&BaseBarrierLock);
		SetEvent(Entry->Events[Index]);
		return TRUE;
	}

	ReleaseSRWLockExclusive(&BaseBarrierLock);
	WaitForSingleObject(Entry->Events[Index], INFINITE);

	return FALSE;
}

KXBASEAPI BOOL WINAPI DeleteSynchronizationBarrier(
	IN OUT	LPSYNCHRONIZATION_BARRIER	Barrier)
{
	BASE_BARRIER_ENTRY *Entry;

	if (Barrier == NULL) {
		RtlSetLastWin32Error(ERROR_INVALID_PARAMETER);
		return FALSE;
	}

	AcquireSRWLockExclusive(&BaseBarrierLock);
	Entry = BaseLookupBarrierLocked((PVOID) Barrier);

	if (Entry == NULL) {
		ReleaseSRWLockExclusive(&BaseBarrierLock);
		return TRUE;
	}

	if (Entry->Events[0] != NULL) {
		CloseHandle(Entry->Events[0]);
	}

	if (Entry->Events[1] != NULL) {
		CloseHandle(Entry->Events[1]);
	}

	RtlZeroMemory(Entry, sizeof(BASE_BARRIER_ENTRY));
	ReleaseSRWLockExclusive(&BaseBarrierLock);

	return TRUE;
}
