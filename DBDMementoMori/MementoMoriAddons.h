#pragma once
#include "AudioEvents.h"
#include "GameApi.h"
#include "GameThread.h"
#include "Log.h"
#include "Readme.h"
#include "SoundBanks.h"
#include "Text.h"
#include "Utilities.h"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "MinHook.h"






/*
	Gives killers new Memento Mori animations and new sounds while the game runs, no game file is replaced.

	The game picks every animation from a table: each row (e.g. "Kill") is a list of montages, each montage has a list
	of tags. The montage that shares the most tags with the player wins, the first one if several share the same number.
	The mod puts the montages of the config file at the front of the killer's and the survivors' "Kill" rows.

	A killer always has their ID as a tag (e.g. "Chuckles"). A cosmetic has no tag in the game, so the mod makes one:
	a hook adds it to the killer's tags while the killer wears that cosmetic, and only its montages carry it.

	The sounds are the work of two other classes: SoundBanks brings new ones into the game, AudioEvents plays them instead of
	the game's. This class reads their lines and finds out which killer they are for.

	Every .ini file in the folder "MementoMoriAddons" is read, in alphabetical order.

	There's no list of killers in here. IDs, cosmetics and animation tables all come from the game's own data, so
	characters that a mod adds work like the game's.
*/
class MementoMoriAddons
{
private:
	/* DBDPlayer.GetAnimTags is a virtual function of an interface: the interface's place in the player, its slot in the vtable. */
	static constexpr size_t AnimTagsInterfaceOffset = 0x0570;
	static constexpr size_t AnimTagsVtableSlot = 2;

	static constexpr int32_t FirstKillerIndex = 268435456;   /* The CharacterIndex of the killer with the sound bank KLR_01. */
	static constexpr LONG RootSetFlag = 1 << 30;   /* EInternalObjectFlags::RootSet, garbage collection skips the object. */

	static inline const ULONGLONG updateIntervalMs = 500;
	static inline const std::wstring survivorTablePath = L"/Game/Characters/Campers/Common/CamperAnimationMappings.CamperAnimationMappings";
	static inline const std::wstring victorTablePath = L"/Game/Characters/Slashers/Animations/MontageMappings/Slasher022_Twin_AnimMappings.Slasher022_Twin_AnimMappings";
	static inline const std::string cosmeticTagPrefix = "MementoMori_";
	static inline const std::vector<std::wstring> mementoMoriRowNames = { L"Kill", L"Kill_Male", L"Kill_Female" };   /* The Cenobite has the last two. */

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
		std::wstring key;                      /* As in the config file, for the log. */
		Role role = Role::Killer;
		std::wstring rowName;                  /* Empty: the Memento Mori. */
		std::wstring extraTagName;             /* Empty: for every player. */
		SDK::FName extraTag;
		std::wstring path;
	};

	/* A line "AudioEvent_X = AudioEvent_Y". */
	struct SoundLine
	{
		std::string line;                      /* For the log: "8 of MyPack.ini". */
		std::string name;
		std::string newName;
	};

	/* One section of a config file. */
	struct Entry
	{
		std::string line;                      /* For the log: "6 of MyPack.ini". */
		std::wstring fileName;
		std::wstring sectionName;
		std::wstring ownTagName;               /* A tag that the killer's Blueprint gives already, instead of one made by the mod. */
		std::vector<Animation> animations;
		std::vector<size_t> soundBanks;        /* Their numbers in SoundBanks. */
		std::vector<SoundLine> soundLines;

		/* The section is the name of one of the game's sound banks. It has no killer. */
		bool isSoundBank = false;

		/* Known once the game's tables are loaded. */
		const SDK::FCharacterDescription* killer = nullptr;
		SDK::UDataTable* killerTable = nullptr;
		std::string killerId;                  /* As in the character table, e.g. "Chuckles". */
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
		bool isGameAnimation = false;          /* The game's own choice, for players who keep it. */
	};

	template <typename T>
	using RawArray = GameApi::RawArray<T>;

	using GetAnimTags_t = void(__fastcall*)(void* animTagsInterface, RawArray<SDK::FName>* outTags);

	static inline std::vector<Entry> entries;
	static inline std::vector<SDK::FName> killerTags;   /* Of every killer in the game's character tables. */
	static inline GetAnimTags_t originalGetAnimTags = nullptr;
	static inline bool isApplied = false;
	static inline bool isTagHookEnabled = false;
	static inline bool isReadingCosmetics = false;
	static inline bool hasLoggedWaitingForTables = false;

	static bool ReadConfigFile(const std::filesystem::path& configPath, std::string& outContent);
	static void ReadConfigFiles(const std::filesystem::path& folderPath);
	static void ReadOldConfigFile(const std::filesystem::path& configPath);
	static void ParseConfigFile(const std::string& content, const std::wstring& fileName);
	static bool ParseSection(const std::wstring& line, const std::string& lineName, Entry& outEntry);
	static void ParseLine(const std::wstring& line, const std::string& lineName, Entry& entry);
	static void ParseAnimationLine(Animation& animation, const std::wstring& value, const std::string& lineName, Entry& entry);
	static void ParseSoundLine(const std::wstring& key, const std::wstring& value, const std::string& lineName, Entry& entry);
	static bool IsAudioEventName(const std::string& value);
	static bool ParseKey(const std::wstring& key, Animation& outAnimation);
	static bool NormalizeAnimationPath(const std::wstring& value, std::wstring& outPath);
	static void RemoveEmptyEntries();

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

	static void FindSoundBankSections();
	static std::wstring GetSoundBankName(const Entry& entry);
	static void ResolveSoundBanks(const Entry& entry);
	static std::string FindProblem(const Entry& entry, const SoundLine& soundLine);
	static void ResolveSoundLines(const Entry& entry);

	static bool HasAppliedCosmetic();
	static bool InstallTagHook();
	static void __fastcall HookGetAnimTags(void* animTagsInterface, RawArray<SDK::FName>* outTags);
	static void AddCosmeticTags(SDK::AActor* player, RawArray<SDK::FName>* tags);
	static void ReadConfig(HMODULE module);
	static void Update();


public:
	static void Init(HMODULE module);
};
