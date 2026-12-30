#pragma once
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

#include "Windows.h"
#include "SDK.hpp"
#include "MinHook.h"






/* What the mod needs from the game and what the SDK doesn't have: memory, files, hooks. */
class GameApi
{
private:
	/* DBD 6.7.2 values, verified against the game executable. */
	static constexpr DWORD SupportedGameTimestamp = 0x6421DFAC;
	static constexpr uintptr_t FMemoryReallocRva = 0x528FA20;
	static constexpr uintptr_t FMemoryFreeRva = 0x5280AC0;
	static constexpr uintptr_t LoadFileToArrayRva = 0x5350AE0;
	static constexpr uintptr_t FileExistsRva = 0x5346120;


public:
	/* The engine's TArray and FString. The SDK's one can't grow and keeps its fields private. */
	template <typename T>
	struct RawArray
	{
		T* data = nullptr;
		int32_t count = 0;
		int32_t capacity = 0;
	};


private:
	using ReallocMemory_t = void*(__fastcall*)(void* memory, size_t size, uint32_t alignment);
	using FreeMemory_t = void(__fastcall*)(void* memory);
	using LoadFileToArray_t = bool(__fastcall*)(RawArray<uint8_t>* outData, const wchar_t* path, uint32_t flags);
	using FileExists_t = bool(__fastcall*)(const RawArray<const wchar_t>* path);


public:
	/* Paths for ReadFile and HasFile start with this. */
	static inline const std::wstring contentPath = L"../../../DeadByDaylight/Content/";

	/* The mod calls the game's functions by address, in another version of the game something else is there. */
	static bool IsSupportedVersion();

	/* The folder on the disk. */
	static bool FindContentFolder(HMODULE module, std::filesystem::path& outFolderPath);

	template <typename T>
	static T GetFunction(uintptr_t rva)
	{
		return reinterpret_cast<T>(reinterpret_cast<uintptr_t>(GetModuleHandle(nullptr)) + rva);
	}

	static bool InstallHook(void* target, void* hook, void** outOriginal);

	/* The game frees and grows its arrays with its own allocator, so memory that ends up in one has to come from there too. */
	static void* ReallocMemory(void* memory, size_t size);
	static void FreeMemory(void* memory);

	/* They go through the game's file system, so they find what is in the paks. */
	static bool ReadFile(const std::wstring& path, std::vector<uint8_t>& outData);
	static bool HasFile(const std::wstring& path);

	/* Everything the player or menu character wears. Game thread only. */
	static std::vector<SDK::FName> GetWornCosmetics(SDK::AActor* actor);
};
