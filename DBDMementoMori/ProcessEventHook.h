#pragma once
// A ProcessEvent hook that survives other mods. Many ASIs hook UObject::ProcessEvent with their own MinHook copy.
//
//   Install()  hooks under the shared lock Local\DBD_ProcessEventHook, so each copy chains onto the one before it.
//   Watch()    for the first minute: if our detour gets no calls for 2 s and a walk of the chain shows it is missing
//              (another mod hooked in the same milliseconds without the lock), puts it back in front.
//
// Call both from the ASI's own thread. `calls` is a counter the detour raises on every call.
#include <windows.h>
#include <cstdint>
#include <cstring>
#include "MinHook.h"

namespace ProcessEventHook
{
	using LogFn = void (*)(const char*, ...);

	struct Lock
	{
		HANDLE m = CreateMutexW(nullptr, FALSE, L"Local\\DBD_ProcessEventHook");
		Lock() { if (m) WaitForSingleObject(m, 10000); }
		~Lock() { if (m) { ReleaseMutex(m); CloseHandle(m); } }
	};

	inline bool Install(void* pe, void* detour, void** original)
	{
		Lock lock;
		const MH_STATUS init = MH_Initialize();
		return (init == MH_OK || init == MH_ERROR_ALREADY_INITIALIZED) && MH_CreateHook(pe, detour, original) == MH_OK && MH_EnableHook(pe) == MH_OK;
	}

	inline void* AllocNear(void* target, size_t size)
	{
		const uintptr_t t = reinterpret_cast<uintptr_t>(target) & ~uintptr_t(0xFFFF);
		for (uintptr_t d = 0x10000; d < 0x70000000; d += 0x10000)
			for (const uintptr_t at : { t - d, t + d })
				if (void* p = VirtualAlloc(reinterpret_cast<void*>(at), size, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE)) return p;
		return nullptr;
	}

	// Is `detour` in the MinHook chain at ProcessEvent? Each hook is a relay (FF 25 0 <detour>) and, for a hook that
	// copied another hook's E9, a 14-byte trampoline right before its relay (FF 25 0 <next relay>). 1 yes, 0 no
	// (walked to the end), -1 unknown layout.
	inline int ChainHasRaw(void* pe, void* detour)
	{
		static const uint8_t absJmp[6] = { 0xFF, 0x25, 0, 0, 0, 0 };
		const uint8_t* code = static_cast<const uint8_t*>(pe);
		if (code[0] != 0xE9) return -1;
		const uint8_t* r = code + 5 + *reinterpret_cast<const int32_t*>(code + 1);
		for (int i = 0; i < 32; i++)
		{
			if (r >= code && r < code + 32) return 0;                       // jumped back into ProcessEvent: the end
			if (memcmp(r, absJmp, 6) != 0) return -1;
			if (*reinterpret_cast<void* const*>(r + 6) == detour) return 1;
			const uint8_t* t = r - 14;
			if (memcmp(t, absJmp, 6) != 0) return 0;                        // innermost hook: its trampoline is code
			r = *reinterpret_cast<const uint8_t* const*>(t + 6);
		}
		return -1;
	}

	inline int ChainHas(void* pe, void* detour)
	{
		__try { return ChainHasRaw(pe, detour); }
		__except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
	}

	// Puts `detour` in front of whatever is at ProcessEvent now: a jump stub near it, one atomic 8-byte write of the E9.
	inline bool Rechain(void* pe, void* detour, void** original, LogFn log)
	{
		uint8_t* code = static_cast<uint8_t*>(pe);
		if (reinterpret_cast<uintptr_t>(code) % 8 != 0 || code[0] != 0xE9) { log("rechain: ProcessEvent doesn't start with a jump"); return false; }
		uint8_t* front = code + 5 + *reinterpret_cast<int32_t*>(code + 1);             // the current first hook
		uint8_t* stub = static_cast<uint8_t*>(AllocNear(pe, 0x1000));
		if (!stub) { log("rechain: no memory near ProcessEvent"); return false; }
		stub[0] = 0xFF; stub[1] = 0x25; *reinterpret_cast<int32_t*>(stub + 2) = 0;       // jmp [rip]
		*reinterpret_cast<void**>(stub + 6) = detour;
		const int64_t rel = int64_t(reinterpret_cast<intptr_t>(stub)) - int64_t(reinterpret_cast<intptr_t>(code + 5));
		if (rel < INT32_MIN || rel > INT32_MAX) { log("rechain: stub out of jump range"); return false; }
		*original = front;                                                              // the detour isn't called yet: safe
		DWORD old = 0;
		if (!VirtualProtect(code, 8, PAGE_EXECUTE_READWRITE, &old)) { log("rechain: VirtualProtect failed"); return false; }
		uint8_t next[8]; memcpy(next, code, 8);
		next[0] = 0xE9; *reinterpret_cast<int32_t*>(next + 1) = int32_t(rel);
		InterlockedExchange64(reinterpret_cast<volatile LONG64*>(code), *reinterpret_cast<LONG64*>(next));
		VirtualProtect(code, 8, old, &old);
		FlushInstructionCache(GetCurrentProcess(), code, 8);
		log("rechain: our ProcessEvent hook had been cut out of the chain (a mod hooked without the shared lock): back in front of %p", front);
		return true;
	}

	inline void Watch(void* pe, void* detour, void** original, const volatile LONG64& calls, LogFn log)
	{
		int healed = 0;
		for (int i = 0; i < 30 && healed < 3; i++)
		{
			const LONG64 before = calls;
			Sleep(2000);
			if (calls != before || ChainHas(pe, detour) != 0) continue;
			Lock lock;
			if (!Rechain(pe, detour, original, log)) return;
			healed++;
		}
	}
}
