#pragma once
#include "Utilities.h"
#include "GameThread.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwctype>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "MinHook.h"






/*
	Gives killers new Memento Mori animations while the game runs, no game file is replaced.

	The game picks every animation from a table: each row (e.g. "Kill") is a list of montages, each montage has a list
	of tags. The montage that shares the most tags with the player wins, the first one if several share the same number.
	The mod puts the montages of the config file at the front of the killer's and the survivors' "Kill" rows.

	A killer always has their ID as a tag (e.g. "Chuckles"). A cosmetic has no tag in the game, so the mod makes one:
	a hook adds it to the killer's tags while the killer wears that cosmetic, and only its montages carry it.

	The user's own config file is read first, then the ones that packs bring along in the folder "MementoMoriAddons".

	There's no list of killers in here. IDs, cosmetics and animation tables all come from the game's own data, so
	characters that a mod adds work like the game's.
*/
class MementoMoriAddons
{
private:
	/* DBD 6.7.2 values, verified against the game executable. */
	static constexpr DWORD SupportedGameTimestamp = 0x6421DFAC;
	static constexpr uintptr_t FMemoryReallocRva = 0x528FA20;
	static constexpr uintptr_t FMemoryFreeRva = 0x5280AC0;

	/* DBDPlayer.GetAnimTags is a virtual function of an interface: the interface's place in the player, its slot in the vtable. */
	static constexpr size_t AnimTagsInterfaceOffset = 0x0570;
	static constexpr size_t AnimTagsVtableSlot = 2;

	static constexpr LONG RootSetFlag = 1 << 30;   // EInternalObjectFlags::RootSet, garbage collection skips the object.

	static inline const ULONGLONG updateIntervalMs = 500;
	static inline const std::wstring survivorTablePath = L"/Game/Characters/Campers/Common/CamperAnimationMappings.CamperAnimationMappings";
	static inline const std::wstring victorTablePath = L"/Game/Characters/Slashers/Animations/MontageMappings/Slasher022_Twin_AnimMappings.Slasher022_Twin_AnimMappings";
	static inline const std::string cosmeticTagPrefix = "MementoMori_";
	static inline const std::vector<std::wstring> mementoMoriRowNames = { L"Kill", L"Kill_Male", L"Kill_Female" };   // The Cenobite has the last two.

	static inline const char* configTemplate =
		"# MementoMoriAddons.ini\r\n"
		"# This file maps cosmetics or killers to custom Memento Mori animations.\r\n"
		"# Lines starting with #, ; or // are comments.\r\n"
		"#\r\n"
		"# Each section is a cosmetic ID (TR_Body009) or a killer ID (Chuckles) or a numeric killer ID (268435456).\r\n"
		"# A killer ID applies to all of that killer's cosmetics.\r\n"
		"#\r\n"
		"# killer = the killer's animation\r\n"
		"# male   = the animation of a male survivor\r\n"
		"# female = the animation of a female survivor\r\n"
		"#\r\n"
		"# An animation that isn't listed stays the game's own. With only one of male and female, both use it.\r\n"
		"#\r\n"
		"# [TR_Body009]\r\n"
		"# killer = /Game/MyMod/AM_MyMori\r\n"
		"# male   = /Game/MyMod/AM_M_MyMori\r\n"
		"# female = /Game/MyMod/AM_F_MyMori\r\n"
		"#\r\n"
		"# [268435456]\r\n"
		"# killer = /Game/MyMod/AM_MyMori\r\n";

	/* Whose animation a line names. Victor is the Twins' brother, he has a table of his own. */
	enum class Role
	{
		Killer,
		Male,
		Female,
		Victor
	};

	/* One line of a section: "male = path", or with a row and a tag "male.HookCamper+AnimTag_BrotherAttached = path". */
	struct Animation
	{
		std::wstring key;                      // As in the config file, for the log.
		Role role = Role::Killer;
		std::wstring rowName;                  // Empty: the Memento Mori.
		std::wstring extraTagName;             // Empty: for every player.
		SDK::FName extraTag;
		std::wstring path;
	};

	/* One section of a config file. */
	struct Entry
	{
		std::string line;                      // For the log: "6", or "6 of MyPack.ini".
		std::wstring fileName;                 // Empty: the user's own config file.
		std::wstring sectionName;
		std::wstring ownTagName;               // A tag that the killer's Blueprint gives already, instead of one made by the mod.
		std::vector<Animation> animations;

		/* Known once the game's tables are loaded. */
		const SDK::FCharacterDescription* killer = nullptr;
		SDK::UDataTable* killerTable = nullptr;
		std::string killerId;                  // As in the character table, e.g. "Chuckles".
		SDK::FName killerTag;

		bool isCosmetic = false;
		SDK::FName cosmeticName;
		SDK::FName cosmeticTag;

		bool isApplied = false;
		const void* lastLoggedPlayer = nullptr;
	};

	struct Mapping
	{
		SDK::FName animationPath;
		std::vector<SDK::FName> tags;
		bool isGameAnimation = false;          // The game's own choice, for players who keep it.
	};

	/* The engine's TArray. The SDK's one can't grow and keeps its fields private. */
	template <typename T>
	struct RawArray
	{
		T* data = nullptr;
		int32_t count = 0;
		int32_t capacity = 0;
	};

	using ReallocMemory_t = void*(__fastcall*)(void* memory, size_t size, uint32_t alignment);
	using FreeMemory_t = void(__fastcall*)(void* memory);
	using GetAnimTags_t = void(__fastcall*)(void* animTagsInterface, RawArray<SDK::FName>* outTags);

	static inline std::filesystem::path configFilePath;
	static inline std::vector<Entry> entries;
	static inline std::vector<SDK::FName> killerTags;   // Of every killer in the game's character tables.
	static inline GetAnimTags_t originalGetAnimTags = nullptr;
	static inline bool isApplied = false;
	static inline bool isTagHookEnabled = false;
	static inline bool isReadingCosmetics = false;
	static inline bool hasLoggedWaitingForTables = false;

	static std::string WideToUtf8(const std::wstring& value);
	static std::wstring Utf8ToWide(const std::string& value);
	static std::wstring ToLower(std::wstring value);
	static std::wstring Trim(const std::wstring& value);

	static bool IsSupportedGameVersion();
	static bool FindContentPath(HMODULE module, std::filesystem::path& outContentPath);
	static bool EnsureConfigFileExists(const std::filesystem::path& configPath, bool& outCreated);
	static bool ReadConfigFile(const std::filesystem::path& configPath, std::string& outContent);
	static void ReadPackConfigFiles(const std::filesystem::path& folderPath);
	static void ParseConfigFile(const std::string& content, const std::wstring& fileName);
	static bool ParseSection(const std::wstring& line, const std::string& lineName, Entry& outEntry);
	static void ParseLine(const std::wstring& line, const std::string& lineName, Entry& entry);
	static bool ParseKey(const std::wstring& key, Animation& outAnimation);
	static bool NormalizeAnimationPath(const std::wstring& value, std::wstring& outPath);
	static void RemoveEmptyEntries();

	static void* ReallocMemory(void* memory, size_t size);
	static void FreeMemory(void* memory);
	static SDK::FName MakeName(const std::wstring& value);
	static SDK::UObject* LoadObject(const std::wstring& objectPath);
	static void KeepLoaded(SDK::UObject* object);
	static bool ContainsName(const RawArray<SDK::FName>& names, const SDK::FName& name);
	static uint8_t* FindRow(SDK::UDataTable* table, const SDK::FName& rowName);

	static std::vector<SDK::UDataTable*> FindTables(const char* rowStructName);
	static const SDK::FCharacterDescription* FindKiller(const std::vector<SDK::UDataTable*>& characterTables, const std::string& killerId);
	static const SDK::FCharacterDescription* FindKiller(const std::vector<SDK::UDataTable*>& characterTables, int32_t characterIndex);
	static void FindKillerTags(const std::vector<SDK::UDataTable*>& characterTables);
	static const SDK::FCustomizationItemData* FindCosmetic(const std::vector<SDK::UDataTable*>& cosmeticTables, const SDK::FName& cosmeticName);
	static bool IsNumber(const std::string& value);
	static bool ResolveSection(const std::vector<SDK::UDataTable*>& characterTables, const std::vector<SDK::UDataTable*>& cosmeticTables, Entry& entry);
	static bool ResolveKillerTable(Entry& entry);
	static void ResolveAnimations(Entry& entry);
	static std::wstring FindAnimation(const Entry& entry, Role role, const std::wstring& rowName, const std::vector<SDK::FName>& tags);
	static std::string DescribeAnimation(const Entry& entry, Role role);

	static const RawArray<SDK::FName>& GetTags(const SDK::FAnimationMapping& mapping);
	static bool HasCosmeticTag(const RawArray<SDK::FName>& tags);
	static bool HasTag(const std::vector<SDK::FName>& tags, const SDK::FName& tag);
	static bool IsSameTagSet(const std::vector<SDK::FName>& tags, const std::vector<SDK::FName>& otherTags);
	static bool IsForKiller(const SDK::FName& killerTag, const std::vector<SDK::FName>& tags);
	static void AddTagSet(const SDK::FName& killerTag, Role role, std::vector<SDK::FName> tags, std::vector<std::vector<SDK::FName>>& outTagSets);
	static void AddRowTagSets(const SDK::FName& killerTag, Role role, const std::vector<Mapping>& gameMappings, std::vector<std::vector<SDK::FName>>& outTagSets);
	static std::vector<std::vector<SDK::FName>> CreateTagSets(const Entry& entry, Role role, const std::wstring& rowName, const std::vector<Mapping>& gameMappings);
	static std::vector<Mapping> ReadMappings(const RawArray<SDK::FAnimationMapping>& rowMappings, bool withCosmetics);
	static const Mapping* FindBestMapping(const std::vector<Mapping>& mappings, const std::vector<SDK::FName>& tags);
	static void KeepOtherPlayers(const Entry& entry, Role role, const RawArray<SDK::FAnimationMapping>& rowMappings, const std::vector<Mapping>& gameMappings, std::vector<Mapping>& mappings);
	static std::vector<Mapping> CreateMappings(const Entry& entry, Role role, const std::wstring& rowName, const RawArray<SDK::FAnimationMapping>& rowMappings);
	static bool FillMapping(const Mapping& mapping, SDK::FAnimationMapping& outMapping);
	static bool InsertMappings(RawArray<SDK::FAnimationMapping>& rowMappings, const std::vector<Mapping>& mappings);
	static SDK::UDataTable* LoadTable(const std::wstring& tablePath);
	static bool ApplyRow(const Entry& entry, SDK::UDataTable* table, Role role, const std::wstring& tableRowName, const std::wstring& rowName);
	static bool ApplyAnimations(const Entry& entry, SDK::UDataTable* table, Role role);
	static void ApplyEntry(Entry& entry);

	static bool HasAppliedCosmetic();
	static bool InstallTagHook();
	static void __fastcall HookGetAnimTags(void* animTagsInterface, RawArray<SDK::FName>* outTags);
	static void AddCosmeticTags(SDK::AActor* player, RawArray<SDK::FName>* tags);
	static void Update();


public:
	static void Init(HMODULE module);
};
