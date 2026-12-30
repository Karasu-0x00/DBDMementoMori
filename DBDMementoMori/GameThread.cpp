#include "GameThread.h"






BOOL CALLBACK GameThread::CheckWindow(HWND windowHandle, LPARAM searchAddress)
{
	WindowSearch* search = reinterpret_cast<WindowSearch*>(searchAddress);

	DWORD windowProcessId = 0;
	const DWORD windowThreadId = GetWindowThreadProcessId(windowHandle, &windowProcessId);

	char className[64] = {};
	GetClassNameA(windowHandle, className, sizeof(className));
	if (windowProcessId != search->processId || std::strcmp(className, "UnrealWindow") != 0)
		return TRUE;

	search->threadId = windowThreadId;
	return FALSE;
}

DWORD GameThread::FindGameWindowThreadId()
{
	WindowSearch search;
	search.processId = GetCurrentProcessId();
	EnumWindows(CheckWindow, reinterpret_cast<LPARAM>(&search));

	return search.threadId;
}

/* UE runs its game thread on the main thread, the first one created. Thread creation times are only ~15 ms precise. */
DWORD GameThread::FindFirstThreadId()
{
	DWORD bestThreadId = 0;
	ULONGLONG bestCreationTime = ~0ull;

	HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
	if (snapshot == INVALID_HANDLE_VALUE)
		return 0;

	THREADENTRY32 entry{};
	entry.dwSize = sizeof(entry);
	for (BOOL hasEntry = Thread32First(snapshot, &entry); hasEntry; hasEntry = Thread32Next(snapshot, &entry))
	{
		if (entry.th32OwnerProcessID != GetCurrentProcessId())
			continue;

		HANDLE threadHandle = OpenThread(THREAD_QUERY_LIMITED_INFORMATION, FALSE, entry.th32ThreadID);
		if (threadHandle == nullptr)
			continue;

		FILETIME creationTime{}, exitTime{}, kernelTime{}, userTime{};
		if (GetThreadTimes(threadHandle, &creationTime, &exitTime, &kernelTime, &userTime))
		{
			const ULONGLONG time = (static_cast<ULONGLONG>(creationTime.dwHighDateTime) << 32) | creationTime.dwLowDateTime;
			if (time != 0 && time < bestCreationTime)
			{
				bestCreationTime = time;
				bestThreadId = entry.th32ThreadID;
			}
		}

		CloseHandle(threadHandle);
	}

	CloseHandle(snapshot);
	return bestThreadId;
}

DWORD GameThread::FindGameThreadId()
{
	for (int attempt = 0; attempt < 300; attempt++)
	{
		if (DWORD threadId = FindGameWindowThreadId())
		{
			printf("[DBDMementoMori][GameThread] Game thread found via game window: %lu\n", threadId);
			return threadId;
		}

		Sleep(100);
	}

	const DWORD threadId = FindFirstThreadId();
	printf("[DBDMementoMori][GameThread] Game window not found, assuming first thread is the game thread: %lu\n", threadId);
	return threadId;
}

void* GameThread::GetProcessEventAddress()
{
	return reinterpret_cast<void*>(reinterpret_cast<uintptr_t>(GetModuleHandle(nullptr)) + SDK::Offsets::ProcessEvent);
}

void GameThread::LogHookRepair(const char* format, ...)
{
	char message[512] = {};

	va_list arguments;
	va_start(arguments, format);
	vsnprintf(message, sizeof(message), format, arguments);
	va_end(arguments);

	printf("[DBDMementoMori][GameThread] %s\n", message);
	fflush(stdout);
}

int GameThread::LogCallbackException(EXCEPTION_POINTERS* exceptionInfo)
{
	const uintptr_t baseAddress = reinterpret_cast<uintptr_t>(GetModuleHandle(nullptr));
	const uintptr_t crashAddress = reinterpret_cast<uintptr_t>(exceptionInfo->ExceptionRecord->ExceptionAddress);
	printf("[DBDMementoMori][GameThread] Exception 0x%08lX at 0x%llX (module base 0x%llX, offset 0x%llX), continuing in 5 seconds...\n",
		static_cast<unsigned long>(exceptionInfo->ExceptionRecord->ExceptionCode), static_cast<unsigned long long>(crashAddress),
		static_cast<unsigned long long>(baseAddress), static_cast<unsigned long long>(crashAddress - baseAddress));
	fflush(stdout);

	return EXCEPTION_EXECUTE_HANDLER;
}

void GameThread::SafeRunCallback()
{
	__try
	{
		callback();
	}
	__except (LogCallbackException(GetExceptionInformation()))
	{
		nextRunTick = GetTickCount64() + 5000;
	}
}

void __fastcall GameThread::HookProcessEvent(void* object, void* function, void* parms)
{
	processEventCalls = processEventCalls + 1;

	/* The game's call first, so the callback runs between the game's own calls, never in the middle of one. */
	originalProcessEvent(object, function, parms);

	/* Game thread only, and never re-entered by the callback's own ProcessEvent calls. */
	if (isRunning || IsCurrentThread() == false)
		return;

	const ULONGLONG currentTick = GetTickCount64();
	if (currentTick < nextRunTick)
		return;

	nextRunTick = currentTick + intervalMs;

	if (hasLoggedFirstRun == false)
	{
		hasLoggedFirstRun = true;
		printf("[DBDMementoMori][GameThread] Running on the game thread (%lu)\n", gameThreadId);
	}

	isRunning = true;
	SafeRunCallback();
	isRunning = false;
}




bool GameThread::Install(Callback newCallback, ULONGLONG newIntervalMs)
{
	callback = newCallback;
	intervalMs = newIntervalMs;

	gameThreadId = FindGameThreadId();
	if (gameThreadId == 0)
	{
		printf("[DBDMementoMori][GameThread] Couldn't determine the game thread\n");
		return false;
	}

	/*
		Only one mod installs its ProcessEvent hook at a time. Each mod has its own MinHook, so two mods hooking
		at the same moment can both copy the original bytes and the second patch overwrites the first.
		ProcessEventHook takes the mutex that every DBD mod shares, so each hook chains onto the previous one instead.
	*/
	void* processEventAddress = GetProcessEventAddress();
	if (ProcessEventHook::Install(processEventAddress, reinterpret_cast<void*>(&HookProcessEvent), reinterpret_cast<void**>(&originalProcessEvent)) == false)
	{
		printf("[DBDMementoMori][GameThread] Failed to hook ProcessEvent at 0x%p\n", processEventAddress);
		return false;
	}

	printf("[DBDMementoMori][GameThread] ProcessEvent hooked, game thread id %lu\n", gameThreadId);
	return true;
}

void GameThread::KeepInstalled()
{
	ProcessEventHook::Watch(GetProcessEventAddress(), reinterpret_cast<void*>(&HookProcessEvent), reinterpret_cast<void**>(&originalProcessEvent), processEventCalls, LogHookRepair);
}

bool GameThread::IsCurrentThread()
{
	return GetCurrentThreadId() == gameThreadId;
}
