#include "GameApi.h"






bool GameApi::IsSupportedVersion()
{
	const uint8_t* moduleBase = reinterpret_cast<const uint8_t*>(GetModuleHandle(nullptr));
	const IMAGE_DOS_HEADER* dosHeader = reinterpret_cast<const IMAGE_DOS_HEADER*>(moduleBase);
	const IMAGE_NT_HEADERS* ntHeaders = reinterpret_cast<const IMAGE_NT_HEADERS*>(moduleBase + dosHeader->e_lfanew);

	return ntHeaders->FileHeader.TimeDateStamp == SupportedGameTimestamp;
}

/* The mod is in DeadByDaylight\Binaries\ASI Mods and the game in DeadByDaylight\Binaries\Win64: both are two folders below DeadByDaylight. */
bool GameApi::FindContentFolder(HMODULE module, std::filesystem::path& outFolderPath)
{
	const HMODULE fileModules[] = { module, nullptr };
	for (HMODULE fileModule : fileModules)
	{
		std::vector<wchar_t> fileName(32768);
		const DWORD length = GetModuleFileNameW(fileModule, fileName.data(), static_cast<DWORD>(fileName.size()));
		if (length == 0 || length >= fileName.size())
			continue;

		const std::filesystem::path filePath(std::wstring(fileName.data(), length));
		const std::filesystem::path folderPath = filePath.parent_path().parent_path().parent_path() / L"Content";

		std::error_code errorCode;
		if (std::filesystem::is_directory(folderPath, errorCode))
		{
			outFolderPath = folderPath;
			return true;
		}
	}

	return false;
}

bool GameApi::InstallHook(void* target, void* hook, void** outOriginal)
{
	const MH_STATUS status = MH_Initialize();
	return (status == MH_OK || status == MH_ERROR_ALREADY_INITIALIZED) && MH_CreateHook(target, hook, outOriginal) == MH_OK && MH_EnableHook(target) == MH_OK;
}

void* GameApi::ReallocMemory(void* memory, size_t size)
{
	return GetFunction<ReallocMemory_t>(FMemoryReallocRva)(memory, size, 0);
}

void GameApi::FreeMemory(void* memory)
{
	GetFunction<FreeMemory_t>(FMemoryFreeRva)(memory);
}

bool GameApi::ReadFile(const std::wstring& path, std::vector<uint8_t>& outData)
{
	RawArray<uint8_t> data;
	const bool isRead = GetFunction<LoadFileToArray_t>(LoadFileToArrayRva)(&data, path.c_str(), 0);
	if (isRead && data.data != nullptr)
		outData.assign(data.data, data.data + data.count);

	if (data.data != nullptr)
		FreeMemory(data.data);

	return isRead && outData.empty() == false;
}

bool GameApi::HasFile(const std::wstring& path)
{
	RawArray<const wchar_t> name;
	name.data = path.c_str();
	name.count = static_cast<int32_t>(path.size()) + 1;
	name.capacity = name.count;

	return GetFunction<FileExists_t>(FileExistsRva)(&name);
}

std::vector<SDK::FName> GameApi::GetWornCosmetics(SDK::AActor* actor)
{
	std::vector<SDK::FName> cosmetics;
	SDK::UActorComponent* component = actor->GetComponentByClass(SDK::UCustomizedSkeletalMesh::StaticClass());
	if (component == nullptr)
		return cosmetics;

	const SDK::TArray<SDK::FName> items = static_cast<SDK::UCustomizedSkeletalMesh*>(component)->GetCurrentCustomizationItems();
	const RawArray<SDK::FName>& names = reinterpret_cast<const RawArray<SDK::FName>&>(items);
	if (names.data != nullptr)
	{
		cosmetics.assign(names.data, names.data + names.count);
		FreeMemory(names.data);
	}

	return cosmetics;
}
