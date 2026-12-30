#pragma once
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "Windows.h"
#include <TlHelp32.h>
#include "SDK.hpp"
#include "MinHook.h"
#include "ProcessEventHook.h"

#pragma comment(lib, "user32.lib")






/*
	Runs a callback on Unreal's game thread.

	Game objects are only safe to touch from the game thread, from any other thread the mod races with the engine
	and crashes at random (e.g. while the game is minimized or loading). The callback runs from a UObject::ProcessEvent
	hook, which the game thread calls many times every frame, at most once per interval.
*/
class GameThread
{
public:
	using Callback = void(*)();


private:
	using ProcessEvent_t = void(__fastcall*)(void* object, void* function, void* parms);

	struct WindowSearch
	{
		DWORD processId = 0;
		DWORD threadId = 0;
	};

	static inline ProcessEvent_t originalProcessEvent = nullptr;
	static inline Callback callback = nullptr;
	static inline ULONGLONG intervalMs = 1000;
	static inline ULONGLONG nextRunTick = 0;
	static inline DWORD gameThreadId = 0;
	static inline volatile LONG64 processEventCalls = 0;   // ProcessEventHook::Watch checks that this keeps growing.
	static inline bool isRunning = false;
	static inline bool hasLoggedFirstRun = false;

	static BOOL CALLBACK CheckWindow(HWND windowHandle, LPARAM searchAddress);
	static DWORD FindGameWindowThreadId();                 // Owner of the "UnrealWindow" game window, 0 if there's none yet.
	static DWORD FindFirstThreadId();                      // Fallback: oldest thread of the process.
	static DWORD FindGameThreadId();                       // Tries the window for up to 30 s, then the fallback.

	static void* GetProcessEventAddress();
	static void LogHookRepair(const char* format, ...);
	static int LogCallbackException(EXCEPTION_POINTERS* exceptionInfo);
	static void SafeRunCallback();                         // Callback, survives exceptions.
	static void __fastcall HookProcessEvent(void* object, void* function, void* parms);


public:
	/* Call once, after the game is initialized. Finding the game thread waits for the game window. */
	static bool Install(Callback newCallback, ULONGLONG newIntervalMs);

	/* Puts the hook back if another mod cuts it out. Blocks the calling thread for the first minute after Install. */
	static void KeepInstalled();

	static bool IsCurrentThread();
};
