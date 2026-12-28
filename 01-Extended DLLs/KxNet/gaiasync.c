///////////////////////////////////////////////////////////////////////////////
//
// Module Name:
//
//     gaiasync.c
//
// Abstract:
//
//     Implements GetAddrInfoExW for Windows 7.
//
//     Windows 7 has no getaddrinfoex (it was added in Windows 8), but plenty of
//     applications - Qt 6, Chromium based launchers, .NET network stacks - use
//     it, and they fail to load at all if it is missing.
//
//     The lookup is always performed synchronously on the calling thread and
//     the caller supplied OVERLAPPED is completed before this function returns.
//     That is allowed by the contract: the caller only observes
//     WSA_IO_PENDING plus a signalled event (or an invoked completion routine),
//     and doing the work inline can never leave a dangling pointer behind.
//
//     An earlier implementation emulated true asynchrony with a threadpool
//     callback that copied the operation context into its own thread stack and
//     handed the address of that stack copy back to the caller as a
//     "cancel handle". Once the callback returned, the handle pointed to dead
//     stack memory. Applications that cancelled the operation, or that used the
//     handle after completion, then corrupted the thread stack and crashed with
//     an access violation inside kxnet.dll (0xC0000005 with DEP violation,
//     exception information 8). The synchronous implementation removes that
//     whole class of bugs.
//
// Revision History:
//
//     vxiiduu              30-Jun-2026  Initial creation.
//     vxiiduu              06-Nov-2026  Fix typo in comment.
//     KOFA14888            28-Dec-2026  Replace unsound threadpool emulation
//                                       with synchronous completion.
//
///////////////////////////////////////////////////////////////////////////////

#include "buildcfg.h"
#include "kxnetp.h"

KXNETAPI INT WSAAPI Ext_GetAddrInfoExW(
	IN	PCWSTR									Name OPTIONAL,
	IN	PCWSTR									ServiceName OPTIONAL,
	IN	ULONG									Namespace,
	IN	LPGUID									NspGuid OPTIONAL,
	IN	PCADDRINFOEXW							Hints OPTIONAL,
	OUT	PPADDRINFOEXW							AddrInfoResult,
	IN	PTIMEVAL								Timeout OPTIONAL,
	IN	LPOVERLAPPED							Overlapped OPTIONAL,
	IN	LPLOOKUPSERVICE_COMPLETION_ROUTINE		CompletionRoutine OPTIONAL,
	OUT	PHANDLE									CancelHandle OPTIONAL)
{
	INT GaiReturnCode;

	if (AddrInfoResult != NULL) {
		*AddrInfoResult = NULL;
	}

	if (CancelHandle != NULL) {
		*CancelHandle = NULL;
	}

	//
	// Validate parameters.
	//

	if (AddrInfoResult == NULL) {
		SetLastError(WSAEINVAL);
		return WSAEINVAL;
	}

	if (!Name && !ServiceName) {
		SetLastError(WSAHOST_NOT_FOUND);
		return WSAHOST_NOT_FOUND;
	}

	if (Timeout) {
		if (Timeout->tv_sec < 0 ||
			Timeout->tv_usec < 0 ||
			(Timeout->tv_sec == 0 && Timeout->tv_usec == 0)) {

			SetLastError(WSAEINVAL);
			return WSAEINVAL;
		}
	}

	if (Hints) {
		if (Hints->ai_addrlen || Hints->ai_canonname || Hints->ai_addr ||
			Hints->ai_next) {

			SetLastError(WSANO_RECOVERY);
			return WSANO_RECOVERY;
		}

		if (!Name &&
			((Hints->ai_flags & AI_CANONNAME) || (Hints->ai_flags & AI_FQDN))) {

			SetLastError(WSAEINVAL);
			return WSAEINVAL;
		}

		switch (Hints->ai_family) {
		case AF_UNSPEC:
		case AF_INET:
		case AF_INET6:
			break;
		default:
			SetLastError(WSAEAFNOSUPPORT);
			return WSAEAFNOSUPPORT;
		}
	}

	//
	// Non asynchronous use. Just perform the lookup.
	//

	if (!Overlapped && !CompletionRoutine) {
		return GetAddrInfoExW(
			Name,
			ServiceName,
			Namespace,
			NspGuid,
			Hints,
			AddrInfoResult,
			NULL,
			NULL,
			NULL,
			NULL);
	}

	//
	// Asynchronous use. The completion routine and the hEvent member of
	// OVERLAPPED are mutually exclusive, and one of them must be supplied.
	//

	if (!Overlapped) {
		SetLastError(WSAEINVAL);
		return WSAEINVAL;
	}

	unless (!!CompletionRoutine ^ !!Overlapped->hEvent) {
		SetLastError(WSAEINVAL);
		return WSAEINVAL;
	}

	Overlapped->Internal = WSA_IO_PENDING;

	//
	// Perform the lookup now. It is a blocking call, but it only takes as long
	// as the name resolution itself, and it keeps the ownership of every buffer
	// inside this function.
	//

	GaiReturnCode = GetAddrInfoExW(
		Name,
		ServiceName,
		Namespace,
		NspGuid,
		Hints,
		AddrInfoResult,
		NULL,
		NULL,
		NULL,
		NULL);

	KexLogDebugEvent(
		L"GetAddrInfoExW (emulated asynchronous) completed\r\n\r\n"
		L"Name:         %s\r\n"
		L"ServiceName:  %s\r\n"
		L"ReturnCode:   %d\r\n"
		L"Overlapped:   0x%p",
		Name ? Name : L"(null)",
		ServiceName ? ServiceName : L"(null)",
		GaiReturnCode,
		Overlapped);

	//
	// Report the result the same way Windows does: the status code goes into
	// the Internal member, the address of the result pointer goes into Pointer,
	// and then the caller is signalled.
	//

	Overlapped->Internal = (ULONG_PTR) (ULONG) GaiReturnCode;
	Overlapped->Pointer = (PVOID) AddrInfoResult;

	if (CompletionRoutine != NULL) {
		CompletionRoutine(
			(DWORD) (ULONG) GaiReturnCode,
			0,
			Overlapped);
	} else {
		SetEvent(Overlapped->hEvent);
	}

	SetLastError(WSA_IO_PENDING);
	return WSA_IO_PENDING;
}

//
// Cancellation is not supported because the emulated asynchronous operation has
// already completed by the time the caller receives a value to pass here.
//
KXNETAPI INT WSAAPI GetAddrInfoExCancel(
	IN	PHANDLE	Handle)
{
	if (Handle != NULL) {
		*Handle = NULL;
	}

	return WSA_INVALID_HANDLE;
}

KXNETAPI INT WSAAPI GetAddrInfoExOverlappedResult(
	IN	LPOVERLAPPED Overlapped)
{
	if (Overlapped == NULL) {
		return WSAEINVAL;
	}

	ASSERT (Overlapped->Internal <= ULONG_MAX);
	return (INT) Overlapped->Internal;
}
