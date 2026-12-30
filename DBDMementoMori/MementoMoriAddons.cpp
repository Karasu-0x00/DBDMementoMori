#include "MementoMoriAddons.h"






std::string MementoMoriAddons::WideToUtf8(const std::wstring& value)
{
	if (value.empty())
		return std::string();

	const int length = WideCharToMultiByte(CP_UTF8, 0, value.data(), static_cast<int>(value.size()), nullptr, 0, nullptr, nullptr);
	std::string result(static_cast<size_t>(length), '\0');
	WideCharToMultiByte(CP_UTF8, 0, value.data(), static_cast<int>(value.size()), result.data(), length, nullptr, nullptr);

	return result;
}

std::wstring MementoMoriAddons::Utf8ToWide(const std::string& value)
{
	if (value.empty())
		return std::wstring();

	const int length = MultiByteToWideChar(CP_UTF8, 0, value.data(), static_cast<int>(value.size()), nullptr, 0);
	std::wstring result(static_cast<size_t>(length), L'\0');
	MultiByteToWideChar(CP_UTF8, 0, value.data(), static_cast<int>(value.size()), result.data(), length);

	return result;
}

std::wstring MementoMoriAddons::ToLower(std::wstring value)
{
	for (wchar_t& character : value)
		character = static_cast<wchar_t>(std::towlower(character));

	return value;
}

std::wstring MementoMoriAddons::Trim(const std::wstring& value)
{
	const size_t start = value.find_first_not_of(L" \t\r");
	if (start == std::wstring::npos)
		return std::wstring();

	return value.substr(start, value.find_last_not_of(L" \t\r") - start + 1);
}




/* The mod calls the game's functions by address, in another version of the game something else is there. */
bool MementoMoriAddons::IsSupportedGameVersion()
{
	const uint8_t* moduleBase = reinterpret_cast<const uint8_t*>(GetModuleHandle(nullptr));
	const IMAGE_DOS_HEADER* dosHeader = reinterpret_cast<const IMAGE_DOS_HEADER*>(moduleBase);
	const IMAGE_NT_HEADERS* ntHeaders = reinterpret_cast<const IMAGE_NT_HEADERS*>(moduleBase + dosHeader->e_lfanew);

	return ntHeaders->FileHeader.TimeDateStamp == SupportedGameTimestamp;
}

/* The mod is in DeadByDaylight\Binaries\ASI Mods and the game in DeadByDaylight\Binaries\Win64: both are two folders below DeadByDaylight. */
bool MementoMoriAddons::FindContentPath(HMODULE module, std::filesystem::path& outContentPath)
{
	const HMODULE fileModules[] = { module, nullptr };
	for (HMODULE fileModule : fileModules)
	{
		std::vector<wchar_t> fileName(32768);
		const DWORD length = GetModuleFileNameW(fileModule, fileName.data(), static_cast<DWORD>(fileName.size()));
		if (length == 0 || length >= fileName.size())
			continue;

		const std::filesystem::path filePath(std::wstring(fileName.data(), length));
		const std::filesystem::path contentPath = filePath.parent_path().parent_path().parent_path() / L"Content";

		std::error_code errorCode;
		if (std::filesystem::is_directory(contentPath, errorCode))
		{
			outContentPath = contentPath;
			return true;
		}
	}

	return false;
}

bool MementoMoriAddons::EnsureConfigFileExists(const std::filesystem::path& configPath, bool& outCreated)
{
	outCreated = false;

	std::error_code errorCode;
	if (std::filesystem::exists(configPath, errorCode))
		return true;

	std::ofstream file(configPath, std::ios::binary);
	if (file.is_open() == false)
	{
		printf("[DBDMementoMori] Couldn't create config file \"%s\"\n", WideToUtf8(configPath.wstring()).c_str());
		return false;
	}

	file << configTemplate;
	file.close();
	if (file.fail())
	{
		printf("[DBDMementoMori] Couldn't write the default config file \"%s\"\n", WideToUtf8(configPath.wstring()).c_str());
		return false;
	}

	outCreated = true;
	return true;
}

bool MementoMoriAddons::ReadConfigFile(const std::filesystem::path& configPath, std::string& outContent)
{
	std::ifstream file(configPath, std::ios::binary);
	if (file.is_open() == false)
	{
		printf("[DBDMementoMori] Couldn't open config file \"%s\"\n", WideToUtf8(configPath.wstring()).c_str());
		return false;
	}

	outContent.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
	if (file.bad())
	{
		printf("[DBDMementoMori] Couldn't read config file \"%s\"\n", WideToUtf8(configPath.wstring()).c_str());
		return false;
	}

	/* Notepad may save the file with a UTF-8 byte order mark. */
	if (outContent.compare(0, 3, "\xEF\xBB\xBF") == 0)
		outContent.erase(0, 3);

	return true;
}

/* A pack brings its own file, so it never has to touch the user's. */
void MementoMoriAddons::ReadPackConfigFiles(const std::filesystem::path& folderPath)
{
	std::vector<std::filesystem::path> filePaths;

	std::error_code errorCode;
	for (const std::filesystem::directory_entry& file : std::filesystem::directory_iterator(folderPath, errorCode))
	{
		if (ToLower(file.path().extension().wstring()) == L".ini")
			filePaths.push_back(file.path());
	}

	std::sort(filePaths.begin(), filePaths.end());
	for (const std::filesystem::path& filePath : filePaths)
	{
		std::string content;
		if (ReadConfigFile(filePath, content) == false)
			continue;

		printf("[DBDMementoMori] Reading \"%s\" of a pack\n", WideToUtf8(filePath.filename().wstring()).c_str());
		ParseConfigFile(content, filePath.filename().wstring());
	}
}

void MementoMoriAddons::ParseConfigFile(const std::string& content, const std::wstring& fileName)
{
	std::istringstream stream(content);
	std::string rawLine;
	int lineNumber = 0;

	/* The lines of a section that was ignored are ignored without a message of their own. */
	bool isInsideEntry = false;
	bool isInsideIgnoredSection = false;

	while (std::getline(stream, rawLine))
	{
		lineNumber++;
		const std::string lineName = std::to_string(lineNumber) + (fileName.empty() ? std::string() : " of " + WideToUtf8(fileName));

		const std::wstring line = Trim(Utf8ToWide(rawLine));
		if (line.empty() || line[0] == L'#' || line[0] == L';' || line.compare(0, 2, L"//") == 0)
			continue;

		if (line[0] != L'[')
		{
			if (isInsideEntry)
				ParseLine(line, lineName, entries.back());
			else if (isInsideIgnoredSection == false)
				printf("[DBDMementoMori] Line %s: ignoring \"%s\", it isn't below a [section]\n", lineName.c_str(), WideToUtf8(line).c_str());

			continue;
		}

		isInsideEntry = false;
		isInsideIgnoredSection = true;

		Entry entry;
		if (ParseSection(line, lineName, entry) == false)
			continue;

		entry.fileName = fileName;
		entries.push_back(std::move(entry));
		isInsideEntry = true;
	}
}

bool MementoMoriAddons::ParseSection(const std::wstring& line, const std::string& lineName, Entry& outEntry)
{
	const std::wstring name = line.back() == L']' ? Trim(line.substr(1, line.size() - 2)) : std::wstring();
	if (name.empty())
	{
		printf("[DBDMementoMori] Line %s: ignoring \"%s\", a section looks like [TR_Body009]\n", lineName.c_str(), WideToUtf8(line).c_str());
		return false;
	}

	outEntry.line = lineName;
	outEntry.sectionName = name;
	return true;
}

void MementoMoriAddons::ParseLine(const std::wstring& line, const std::string& lineName, Entry& entry)
{
	const size_t separator = line.find(L'=');
	const std::wstring key = Trim(line.substr(0, separator));
	const std::wstring value = separator == std::wstring::npos ? std::wstring() : Trim(line.substr(separator + 1));

	if (ToLower(key) == L"tag" && value.empty() == false)
	{
		entry.ownTagName = value;
		return;
	}

	Animation animation;
	if (separator == std::wstring::npos || ParseKey(key, animation) == false)
	{
		printf("[DBDMementoMori] Line %s: ignoring \"%s\", expected \"killer =\", \"male =\" or \"female =\"\n", lineName.c_str(), WideToUtf8(line).c_str());
		return;
	}

	for (const Animation& otherAnimation : entry.animations)
	{
		if (ToLower(otherAnimation.key) == ToLower(key))
		{
			printf("[DBDMementoMori] Line %s: ignoring duplicate \"%s\" of [%s]\n", lineName.c_str(), WideToUtf8(key).c_str(), WideToUtf8(entry.sectionName).c_str());
			return;
		}
	}

	if (NormalizeAnimationPath(value, animation.path) == false)
	{
		printf("[DBDMementoMori] Line %s: ignoring \"%s\", a path looks like /Game/MyMod/AM_MyMori\n", lineName.c_str(), WideToUtf8(value).c_str());
		return;
	}

	entry.animations.push_back(std::move(animation));
}

/* "male", "male.HookCamper", "male+AnimTag_BrotherAttached" or "male.HookCamper+AnimTag_BrotherAttached". */
bool MementoMoriAddons::ParseKey(const std::wstring& key, Animation& outAnimation)
{
	const size_t tagStart = key.find(L'+');
	const size_t rowStart = key.substr(0, tagStart).find(L'.');
	const std::wstring roleName = ToLower(Trim(key.substr(0, (std::min)(rowStart, tagStart))));

	if (roleName == L"killer")
		outAnimation.role = Role::Killer;
	else if (roleName == L"male")
		outAnimation.role = Role::Male;
	else if (roleName == L"female")
		outAnimation.role = Role::Female;
	else if (roleName == L"victor")
		outAnimation.role = Role::Victor;
	else
		return false;

	if (tagStart != std::wstring::npos)
		outAnimation.extraTagName = Trim(key.substr(tagStart + 1));

	if (rowStart != std::wstring::npos)
		outAnimation.rowName = Trim(key.substr(rowStart + 1, tagStart == std::wstring::npos ? tagStart : tagStart - rowStart - 1));

	outAnimation.key = key;
	return (tagStart == std::wstring::npos || outAnimation.extraTagName.empty() == false) && (rowStart == std::wstring::npos || outAnimation.rowName.empty() == false);
}

/* Accepts /Game/X/Y, /Game/X/Y.Y and FModel's DeadByDaylight/Content/X/Y.uasset, the result is always /Game/X/Y.Y. */
bool MementoMoriAddons::NormalizeAnimationPath(const std::wstring& value, std::wstring& outPath)
{
	std::wstring path = value;
	for (wchar_t& character : path)
	{
		if (character == L'\\')
			character = L'/';
	}

	const std::wstring fModelPrefix = L"deadbydaylight/content/";
	const size_t prefixStart = path.empty() == false && path[0] == L'/' ? 1 : 0;
	if (ToLower(path).compare(prefixStart, fModelPrefix.size(), fModelPrefix) == 0)
		path = L"/Game/" + path.substr(prefixStart + fModelPrefix.size());

	const std::wstring extension = L".uasset";
	if (path.size() > extension.size() && ToLower(path.substr(path.size() - extension.size())) == extension)
		path.resize(path.size() - extension.size());

	if (ToLower(path).compare(0, 6, L"/game/") != 0)
		return false;

	const std::wstring assetName = path.substr(path.find_last_of(L'/') + 1);
	if (assetName.empty() || assetName[0] == L'.')
		return false;

	outPath = assetName.find(L'.') == std::wstring::npos ? path + L"." + assetName : path;
	return true;
}

void MementoMoriAddons::RemoveEmptyEntries()
{
	std::vector<Entry> usedEntries;
	for (Entry& entry : entries)
	{
		if (entry.animations.empty())
		{
			printf("[DBDMementoMori] Line %s: ignoring [%s], it has no animations\n", entry.line.c_str(), WideToUtf8(entry.sectionName).c_str());
			continue;
		}

		printf("[DBDMementoMori] Line %s: section [%s]\n", entry.line.c_str(), WideToUtf8(entry.sectionName).c_str());
		usedEntries.push_back(std::move(entry));
	}

	entries = std::move(usedEntries);
}




/* The game frees and grows its arrays with its own allocator, so memory that ends up in one has to come from there too. */
void* MementoMoriAddons::ReallocMemory(void* memory, size_t size)
{
	const uintptr_t moduleBase = reinterpret_cast<uintptr_t>(GetModuleHandle(nullptr));
	return reinterpret_cast<ReallocMemory_t>(moduleBase + FMemoryReallocRva)(memory, size, 0);
}

void MementoMoriAddons::FreeMemory(void* memory)
{
	const uintptr_t moduleBase = reinterpret_cast<uintptr_t>(GetModuleHandle(nullptr));
	reinterpret_cast<FreeMemory_t>(moduleBase + FMemoryFreeRva)(memory);
}

SDK::FName MementoMoriAddons::MakeName(const std::wstring& value)
{
	return SDK::UKismetStringLibrary::Conv_StringToName(SDK::FString(value.c_str()));
}

SDK::UObject* MementoMoriAddons::LoadObject(const std::wstring& objectPath)
{
	SDK::TSoftObjectPtr<SDK::UObject> softObject{};
	softObject.ObjectID.AssetPathName = MakeName(objectPath);

	return SDK::UKismetSystemLibrary::LoadAsset_Blocking(softObject);
}

/* The game drops an unused table between matches and reads it from the pak again, without the added montages. */
void MementoMoriAddons::KeepLoaded(SDK::UObject* object)
{
	SDK::TUObjectArray* objects = SDK::UObject::GObjects.GetTypedPtr();
	SDK::FUObjectItem* chunk = objects->GetDecrytedObjPtr()[object->Index / SDK::TUObjectArray::ElementsPerChunk];
	SDK::FUObjectItem& item = chunk[object->Index % SDK::TUObjectArray::ElementsPerChunk];

	if (item.Object == object)
		InterlockedOr(reinterpret_cast<volatile LONG*>(item.Pad_8), RootSetFlag);
}

bool MementoMoriAddons::ContainsName(const RawArray<SDK::FName>& names, const SDK::FName& name)
{
	for (int32_t index = 0; index < names.count; index++)
	{
		if (names.data[index] == name)
			return true;
	}

	return false;
}

uint8_t* MementoMoriAddons::FindRow(SDK::UDataTable* table, const SDK::FName& rowName)
{
	for (auto& row : table->RowMap)
	{
		if (row.Key() == rowName)
			return row.Value();
	}

	return nullptr;
}




std::vector<SDK::UDataTable*> MementoMoriAddons::FindTables(const char* rowStructName)
{
	std::vector<SDK::UDataTable*> tables;
	for (int index = 0; index < SDK::UObject::GObjects->Num(); index++)
	{
		SDK::UObject* object = SDK::UObject::GObjects->GetByIndex(index);
		if (object == nullptr || object->IsA(SDK::UDataTable::StaticClass()) == false)
			continue;

		SDK::UDataTable* table = static_cast<SDK::UDataTable*>(object);
		if (table->RowStruct != nullptr && table->RowStruct->GetName() == rowStructName)
			tables.push_back(table);
	}

	return tables;
}

const SDK::FCharacterDescription* MementoMoriAddons::FindKiller(const std::vector<SDK::UDataTable*>& characterTables, const std::string& killerId)
{
	for (SDK::UDataTable* table : characterTables)
	{
		for (auto& row : table->RowMap)
		{
			const SDK::FCharacterDescription* character = reinterpret_cast<const SDK::FCharacterDescription*>(row.Value());
			if (character->Role == SDK::EPlayerRole::VE_Slasher && _stricmp(character->CharacterId.ToString().c_str(), killerId.c_str()) == 0)
				return character;
		}
	}

	return nullptr;
}

const SDK::FCharacterDescription* MementoMoriAddons::FindKiller(const std::vector<SDK::UDataTable*>& characterTables, int32_t characterIndex)
{
	for (SDK::UDataTable* table : characterTables)
	{
		for (auto& row : table->RowMap)
		{
			const SDK::FCharacterDescription* character = reinterpret_cast<const SDK::FCharacterDescription*>(row.Value());
			if (character->Role == SDK::EPlayerRole::VE_Slasher && character->CharacterIndex == characterIndex)
				return character;
		}
	}

	return nullptr;
}

void MementoMoriAddons::FindKillerTags(const std::vector<SDK::UDataTable*>& characterTables)
{
	for (SDK::UDataTable* table : characterTables)
	{
		for (auto& row : table->RowMap)
		{
			const SDK::FCharacterDescription* character = reinterpret_cast<const SDK::FCharacterDescription*>(row.Value());
			if (character->Role != SDK::EPlayerRole::VE_Slasher)
				continue;

			const SDK::FName killerTag = MakeName(Utf8ToWide(character->CharacterId.ToString()));
			if (killerTag.IsNone() == false && HasTag(killerTags, killerTag) == false)
				killerTags.push_back(killerTag);
		}
	}
}

const SDK::FCustomizationItemData* MementoMoriAddons::FindCosmetic(const std::vector<SDK::UDataTable*>& cosmeticTables, const SDK::FName& cosmeticName)
{
	for (SDK::UDataTable* table : cosmeticTables)
	{
		if (uint8_t* row = FindRow(table, cosmeticName))
			return reinterpret_cast<const SDK::FCustomizationItemData*>(row);
	}

	return nullptr;
}

bool MementoMoriAddons::IsNumber(const std::string& value)
{
	return value.empty() == false && value.size() <= 10 && value.find_first_not_of("0123456789") == std::string::npos;
}

/* Finds the killer of a section: by number, by ID, or by one of their cosmetics. */
bool MementoMoriAddons::ResolveSection(const std::vector<SDK::UDataTable*>& characterTables, const std::vector<SDK::UDataTable*>& cosmeticTables, Entry& entry)
{
	const std::string sectionName = WideToUtf8(entry.sectionName);

	entry.killer = FindKiller(characterTables, sectionName);
	if (entry.killer == nullptr && IsNumber(sectionName))
		entry.killer = FindKiller(characterTables, static_cast<int32_t>(std::strtoll(sectionName.c_str(), nullptr, 10)));

	if (entry.killer == nullptr)
	{
		entry.cosmeticName = MakeName(entry.sectionName);

		const SDK::FCustomizationItemData* cosmetic = FindCosmetic(cosmeticTables, entry.cosmeticName);
		if (cosmetic == nullptr)
		{
			printf("[DBDMementoMori] Line %s: ignoring [%s], the game has no killer or cosmetic with this ID, is it spelled right?\n", entry.line.c_str(), sectionName.c_str());
			return false;
		}

		entry.killer = FindKiller(characterTables, cosmetic->AssociatedCharacter);
		if (entry.killer == nullptr)
		{
			printf("[DBDMementoMori] Line %s: ignoring [%s], it isn't a killer's cosmetic (character ID %d)\n", entry.line.c_str(), sectionName.c_str(), cosmetic->AssociatedCharacter);
			return false;
		}

		entry.isCosmetic = true;
		entry.cosmeticTag = MakeName(entry.ownTagName.empty() ? Utf8ToWide(cosmeticTagPrefix) + entry.sectionName : entry.ownTagName);
	}

	entry.killerId = entry.killer->CharacterId.ToString();
	entry.killerTag = MakeName(Utf8ToWide(entry.killerId));

	/*
		[Chuckles] and [268435456] are the same killer. The entries above this one are resolved already.
		The same section in two files is fine: the upper one wins, and the other one may have lines that it lacks.
	*/
	for (const Entry& otherEntry : entries)
	{
		if (&otherEntry == &entry)
			break;

		if (otherEntry.fileName == entry.fileName && otherEntry.killer == entry.killer && otherEntry.isCosmetic == entry.isCosmetic && otherEntry.cosmeticName == entry.cosmeticName)
		{
			printf("[DBDMementoMori] Line %s: ignoring [%s], line %s is the same\n", entry.line.c_str(), sectionName.c_str(), otherEntry.line.c_str());
			return false;
		}
	}

	printf("[DBDMementoMori] Line %s: [%s] is %s \"%s\" (%d)\n", entry.line.c_str(), sectionName.c_str(), entry.isCosmetic ? "a cosmetic of" : "killer",
		entry.killerId.c_str(), entry.killer->CharacterIndex);
	return true;
}

/* Every killer's Blueprint names the table with their animations. */
bool MementoMoriAddons::ResolveKillerTable(Entry& entry)
{
	SDK::UClass* killerClass = SDK::UKismetSystemLibrary::LoadClassAsset_Blocking(entry.killer->GamePawn);
	if (killerClass == nullptr || killerClass->ClassDefaultObject == nullptr || killerClass->ClassDefaultObject->IsA(SDK::ADBDPlayer::StaticClass()) == false)
	{
		printf("[DBDMementoMori] Line %s: couldn't load the Blueprint of killer \"%s\"\n", entry.line.c_str(), entry.killerId.c_str());
		return false;
	}

	const SDK::ADBDPlayer* killerDefaults = static_cast<SDK::ADBDPlayer*>(killerClass->ClassDefaultObject);

	/* The game gives a killer the tag of the character that the Blueprint names, a copied Blueprint may still name the old one. */
	if (killerDefaults->_characterIndex != entry.killer->CharacterIndex)
		printf("[DBDMementoMori] Line %s: the Blueprint of killer \"%s\" has \"_characterIndex\" %d instead of %d, the game won't pick this Memento Mori\n", entry.line.c_str(),
			entry.killerId.c_str(), killerDefaults->_characterIndex, entry.killer->CharacterIndex);

	const SDK::UMontagePlayer* montagePlayer = killerDefaults->_montagePlayer;
	entry.killerTable = montagePlayer != nullptr ? montagePlayer->_playerSpecificMappingsTable : nullptr;
	if (entry.killerTable == nullptr)
	{
		printf("[DBDMementoMori] Line %s: the Blueprint of killer \"%s\" has no animation table\n", entry.line.c_str(), entry.killerId.c_str());
		return false;
	}

	KeepLoaded(entry.killerTable);
	return true;
}

/* Drops the animations that the game can't load: its own is better than a player who doesn't move. */
void MementoMoriAddons::ResolveAnimations(Entry& entry)
{
	std::vector<Animation> usableAnimations;
	for (Animation& animation : entry.animations)
	{
		if (animation.extraTagName.empty() == false)
			animation.extraTag = MakeName(animation.extraTagName);

		SDK::UObject* object = LoadObject(animation.path);
		if (object != nullptr && object->IsA(SDK::UAnimMontage::StaticClass()))
		{
			usableAnimations.push_back(std::move(animation));
			continue;
		}

		printf("[DBDMementoMori] Line %s: ignoring the %s animation \"%s\", %s\n", entry.line.c_str(), WideToUtf8(animation.key).c_str(), WideToUtf8(animation.path).c_str(),
			object == nullptr ? "the game has no such file" : "it isn't an Animation Montage");
	}

	entry.animations = std::move(usableAnimations);
}

/* The path for a player with these tags. An animation with an extra tag is only for players who have it, and goes before the one for everybody. */
std::wstring MementoMoriAddons::FindAnimation(const Entry& entry, Role role, const std::wstring& rowName, const std::vector<SDK::FName>& tags)
{
	const std::wstring lowerRowName = ToLower(rowName);

	std::wstring path;
	for (const Animation& animation : entry.animations)
	{
		if (animation.role != role || ToLower(animation.rowName) != lowerRowName)
			continue;

		if (animation.extraTagName.empty())
			path = animation.path;
		else if (std::find(tags.begin(), tags.end(), animation.extraTag) != tags.end())
			return animation.path;
	}

	return path;
}

std::string MementoMoriAddons::DescribeAnimation(const Entry& entry, Role role)
{
	std::wstring path = FindAnimation(entry, role, std::wstring(), {});
	if (path.empty() && role != Role::Killer)
		path = FindAnimation(entry, role == Role::Male ? Role::Female : Role::Male, std::wstring(), {});

	return path.empty() ? "the game's own" : WideToUtf8(path);
}




const MementoMoriAddons::RawArray<SDK::FName>& MementoMoriAddons::GetTags(const SDK::FAnimationMapping& mapping)
{
	return reinterpret_cast<const RawArray<SDK::FName>&>(mapping.Tags);
}

bool MementoMoriAddons::HasCosmeticTag(const RawArray<SDK::FName>& tags)
{
	for (const Entry& entry : entries)
	{
		if (entry.isCosmetic && ContainsName(tags, entry.cosmeticTag))
			return true;
	}

	return false;
}

bool MementoMoriAddons::HasTag(const std::vector<SDK::FName>& tags, const SDK::FName& tag)
{
	return std::find(tags.begin(), tags.end(), tag) != tags.end();
}

bool MementoMoriAddons::IsSameTagSet(const std::vector<SDK::FName>& tags, const std::vector<SDK::FName>& otherTags)
{
	return tags.size() == otherTags.size() && std::all_of(otherTags.begin(), otherTags.end(), [&tags](const SDK::FName& tag) { return HasTag(tags, tag); });
}

/* A row holds the animations of several killers. The ones without a killer's tag are for every killer. */
bool MementoMoriAddons::IsForKiller(const SDK::FName& killerTag, const std::vector<SDK::FName>& tags)
{
	return HasTag(tags, killerTag) || std::none_of(tags.begin(), tags.end(), [](const SDK::FName& tag) { return HasTag(killerTags, tag); });
}

/*
	Every tag set carries the killer's tag and no other killer's: several killers may share one mapping. A set for survivors is for
	a man or a woman. Without a killer's tag (None) it's a survivor who does something alone.
*/
void MementoMoriAddons::AddTagSet(const SDK::FName& killerTag, Role role, std::vector<SDK::FName> tags, std::vector<std::vector<SDK::FName>>& outTagSets)
{
	const SDK::FName maleTag = MakeName(L"AnimTag_Male");
	const SDK::FName femaleTag = MakeName(L"AnimTag_Female");

	if (role == Role::Male && HasTag(tags, maleTag) == HasTag(tags, femaleTag))
	{
		tags.erase(std::remove_if(tags.begin(), tags.end(), [&](const SDK::FName& tag) { return tag == maleTag || tag == femaleTag; }), tags.end());
		for (const SDK::FName& genderTag : { maleTag, femaleTag })
		{
			std::vector<SDK::FName> genderTags = tags;
			genderTags.push_back(genderTag);
			AddTagSet(killerTag, role, std::move(genderTags), outTagSets);
		}

		return;
	}

	tags.erase(std::remove_if(tags.begin(), tags.end(), [](const SDK::FName& tag) { return HasTag(killerTags, tag); }), tags.end());
	if (killerTag.IsNone() == false)
		tags.push_back(killerTag);

	const bool isKnown = std::any_of(outTagSets.begin(), outTagSets.end(), [&tags](const std::vector<SDK::FName>& tagSet) { return IsSameTagSet(tagSet, tags); });
	if (isKnown == false)
		outTagSets.push_back(std::move(tags));
}

/* The tags that the game tells players of this killer apart by in this row, e.g. one for each side of the Dredge. */
void MementoMoriAddons::AddRowTagSets(const SDK::FName& killerTag, Role role, const std::vector<Mapping>& gameMappings, std::vector<std::vector<SDK::FName>>& outTagSets)
{
	for (const Mapping& mapping : gameMappings)
	{
		if (IsForKiller(killerTag, mapping.tags))
			AddTagSet(killerTag, role, mapping.tags, outTagSets);
	}
}

/* The players that a new animation is for: with no other tags, with the extra tags of the config file, and with the game's. */
std::vector<std::vector<SDK::FName>> MementoMoriAddons::CreateTagSets(const Entry& entry, Role role, const std::wstring& rowName, const std::vector<Mapping>& gameMappings)
{
	std::vector<std::vector<SDK::FName>> tagSets;
	AddTagSet(entry.killerTag, role, {}, tagSets);

	for (const Animation& animation : entry.animations)
	{
		const Role tableRole = animation.role == Role::Female ? Role::Male : animation.role;
		if (tableRole == role && animation.extraTagName.empty() == false && ToLower(animation.rowName) == ToLower(rowName))
			AddTagSet(entry.killerTag, role, { animation.extraTag }, tagSets);
	}

	AddRowTagSets(entry.killerTag, role, gameMappings, tagSets);
	return tagSets;
}

/* Without the ones for our cosmetics it's what players see who wear none of them. */
std::vector<MementoMoriAddons::Mapping> MementoMoriAddons::ReadMappings(const RawArray<SDK::FAnimationMapping>& rowMappings, bool withCosmetics)
{
	std::vector<Mapping> mappings;
	for (int32_t index = 0; index < rowMappings.count; index++)
	{
		const RawArray<SDK::FName>& tags = GetTags(rowMappings.data[index]);
		if (withCosmetics || HasCosmeticTag(tags) == false)
			mappings.push_back({ rowMappings.data[index].MontageAsset.ObjectID.AssetPathName, std::vector<SDK::FName>(tags.data, tags.data + tags.count), true });
	}

	return mappings;
}

/*
	What the game plays for a player with these tags. Its rule: the mapping that shares the most tags with the player,
	of several the one with the fewest other tags, of several the first one.
*/
const MementoMoriAddons::Mapping* MementoMoriAddons::FindBestMapping(const std::vector<Mapping>& mappings, const std::vector<SDK::FName>& tags)
{
	const Mapping* bestMapping = nullptr;
	int64_t bestSharedCount = 0;

	for (const Mapping& mapping : mappings)
	{
		const int64_t sharedCount = std::count_if(tags.begin(), tags.end(), [&mapping](const SDK::FName& tag) { return HasTag(mapping.tags, tag); });
		if (bestMapping != nullptr && (sharedCount < bestSharedCount || (sharedCount == bestSharedCount && mapping.tags.size() >= bestMapping->tags.size())))
			continue;

		bestMapping = &mapping;
		bestSharedCount = sharedCount;
	}

	return bestMapping;
}

/*
	The other killers, and survivors who do something alone, keep the animation they had. A new one would win for them too where the
	game's mappings share as little with them as ours does. For those players the game's choice goes in by name.
	Such a mapping can in turn win for somebody else, so everyone is checked again until nothing changes.
*/
void MementoMoriAddons::KeepOtherPlayers(const Entry& entry, Role role, const RawArray<SDK::FAnimationMapping>& rowMappings, const std::vector<Mapping>& gameMappings, std::vector<Mapping>& mappings)
{
	std::vector<std::vector<SDK::FName>> players;
	std::vector<SDK::FName> otherKillerTags = killerTags;
	otherKillerTags.push_back(SDK::FName());

	for (const SDK::FName& killerTag : otherKillerTags)
	{
		if (killerTag == entry.killerTag)
			continue;

		AddTagSet(killerTag, role, {}, players);
		AddRowTagSets(killerTag, role, gameMappings, players);
	}

	/* The row as InsertMappings will leave it. */
	std::vector<Mapping> newRow = ReadMappings(rowMappings, true);
	std::copy_if(mappings.begin(), mappings.end(), std::back_inserter(newRow), [](const Mapping& mapping) { return mapping.isGameAnimation; });
	std::vector<Mapping> newAnimations;
	std::copy_if(mappings.begin(), mappings.end(), std::back_inserter(newAnimations), [](const Mapping& mapping) { return mapping.isGameAnimation == false; });
	newRow.insert(newRow.begin(), newAnimations.begin(), newAnimations.end());

	bool isChanged = true;
	while (isChanged)
	{
		isChanged = false;
		for (auto player = players.begin(); player != players.end();)
		{
			const Mapping* gameMapping = FindBestMapping(gameMappings, *player);
			const Mapping* newMapping = FindBestMapping(newRow, *player);
			if (gameMapping == nullptr || newMapping == nullptr || newMapping->animationPath == gameMapping->animationPath)
			{
				++player;
				continue;
			}

			/* Nothing can beat a mapping with exactly the player's tags, so this player is done. */
			const Mapping keptMapping = { gameMapping->animationPath, *player, true };
			newRow.push_back(keptMapping);
			mappings.push_back(keptMapping);
			player = players.erase(player);
			isChanged = true;
		}
	}
}

/*
	A new animation needs the game's tags as well, or it would lose to the game's own. But then it can also win for players who
	don't wear the cosmetic: most of the game's mappings don't name the killer. So the game's choice for them goes in too, by name.
*/
std::vector<MementoMoriAddons::Mapping> MementoMoriAddons::CreateMappings(const Entry& entry, Role role, const std::wstring& rowName, const RawArray<SDK::FAnimationMapping>& rowMappings)
{
	const SDK::FName femaleTag = MakeName(L"AnimTag_Female");
	const std::vector<Mapping> gameMappings = ReadMappings(rowMappings, false);

	std::vector<Mapping> mappings;
	bool hasNewAnimation = false;

	for (std::vector<SDK::FName>& tags : CreateTagSets(entry, role, rowName, gameMappings))
	{
		const bool isFemale = HasTag(tags, femaleTag);
		std::wstring animationPath = FindAnimation(entry, role == Role::Male && isFemale ? Role::Female : role, rowName, tags);

		/* With only one of male and female, both use it. */
		if (animationPath.empty() && role == Role::Male)
			animationPath = FindAnimation(entry, isFemale ? Role::Male : Role::Female, rowName, tags);

		if (entry.isCosmetic || animationPath.empty())
		{
			const Mapping* gameMapping = FindBestMapping(gameMappings, tags);
			if (gameMapping != nullptr && IsSameTagSet(gameMapping->tags, tags) == false)
				mappings.push_back({ gameMapping->animationPath, tags, true });
		}

		if (animationPath.empty())
			continue;

		if (entry.isCosmetic)
			tags.push_back(entry.cosmeticTag);

		mappings.push_back({ MakeName(animationPath), std::move(tags), false });
		hasNewAnimation = true;
	}

	if (hasNewAnimation == false)
		return std::vector<Mapping>();

	KeepOtherPlayers(entry, role, rowMappings, gameMappings, mappings);
	return mappings;
}

/* outMapping has to be a copy of one of the game's mappings: that brings the vtable of the struct. */
bool MementoMoriAddons::FillMapping(const Mapping& mapping, SDK::FAnimationMapping& outMapping)
{
	RawArray<SDK::FName> tags;
	if (mapping.tags.empty() == false)
	{
		tags.data = static_cast<SDK::FName*>(ReallocMemory(nullptr, mapping.tags.size() * sizeof(SDK::FName)));
		if (tags.data == nullptr)
			return false;

		tags.capacity = static_cast<int32_t>(mapping.tags.size());
		for (const SDK::FName& tag : mapping.tags)
			tags.data[tags.count++] = tag;
	}

	outMapping.MontageAsset = {};
	outMapping.MontageAsset.ObjectID.AssetPathName = mapping.animationPath;
	std::memcpy(&outMapping.Tags, &tags, sizeof(tags));
	outMapping._montage = nullptr;
	outMapping._loadAttempted = false;

	return true;
}

/*
	Puts the new animations in front of the game's own, so they win when all else is equal. The game's choice for the players
	who keep it goes to the end: there it loses every tie.
*/
bool MementoMoriAddons::InsertMappings(RawArray<SDK::FAnimationMapping>& rowMappings, const std::vector<Mapping>& mappings)
{
	static_assert(sizeof(RawArray<SDK::FAnimationMapping>) == sizeof(SDK::FAnimationMappingRow::Mappings));

	if (rowMappings.data == nullptr || rowMappings.count <= 0)
		return false;

	const size_t totalCount = mappings.size() + static_cast<size_t>(rowMappings.count);
	SDK::FAnimationMapping* newData = static_cast<SDK::FAnimationMapping*>(ReallocMemory(nullptr, totalCount * sizeof(SDK::FAnimationMapping)));
	if (newData == nullptr)
		return false;

	const size_t frontCount = static_cast<size_t>(std::count_if(mappings.begin(), mappings.end(), [](const Mapping& mapping) { return mapping.isGameAnimation == false; }));
	size_t frontIndex = 0;
	size_t endIndex = frontCount + static_cast<size_t>(rowMappings.count);

	for (const Mapping& mapping : mappings)
	{
		SDK::FAnimationMapping* newMapping = newData + (mapping.isGameAnimation ? endIndex++ : frontIndex++);
		std::memcpy(static_cast<void*>(newMapping), rowMappings.data, sizeof(SDK::FAnimationMapping));
		if (FillMapping(mapping, *newMapping) == false)
			return false;
	}

	std::memcpy(static_cast<void*>(newData + frontCount), rowMappings.data, static_cast<size_t>(rowMappings.count) * sizeof(SDK::FAnimationMapping));

	/* The old memory isn't freed on purpose, the game may still hold a pointer to one of its mappings. It's a few KB, once. */
	rowMappings.data = newData;
	rowMappings.count = static_cast<int32_t>(totalCount);
	rowMappings.capacity = static_cast<int32_t>(totalCount);
	return true;
}

SDK::UDataTable* MementoMoriAddons::LoadTable(const std::wstring& tablePath)
{
	SDK::UObject* table = LoadObject(tablePath);
	if (table == nullptr || table->IsA(SDK::UDataTable::StaticClass()) == false)
		return nullptr;

	KeepLoaded(table);
	return static_cast<SDK::UDataTable*>(table);
}

/* rowName is the row of the config file: empty for the Memento Mori, which has a name of its own in the table. */
bool MementoMoriAddons::ApplyRow(const Entry& entry, SDK::UDataTable* table, Role role, const std::wstring& tableRowName, const std::wstring& rowName)
{
	SDK::FAnimationMappingRow* row = reinterpret_cast<SDK::FAnimationMappingRow*>(FindRow(table, MakeName(tableRowName)));
	if (row == nullptr)
	{
		if (rowName.empty() == false)
			printf("[DBDMementoMori] Line %s: table \"%s\" has no row \"%s\"\n", entry.line.c_str(), table->GetName().c_str(), WideToUtf8(tableRowName).c_str());

		return false;
	}

	RawArray<SDK::FAnimationMapping>& rowMappings = reinterpret_cast<RawArray<SDK::FAnimationMapping>&>(row->Mappings);
	const std::vector<Mapping> mappings = CreateMappings(entry, role, rowName, rowMappings);
	if (mappings.empty())
		return false;

	if (InsertMappings(rowMappings, mappings))
		return true;

	printf("[DBDMementoMori] Line %s: couldn't change row \"%s\" of table \"%s\"\n", entry.line.c_str(), WideToUtf8(tableRowName).c_str(), table->GetName().c_str());
	return false;
}

/* Role::Male stands for all survivors here, they share one table. Returns whether at least one row got the animations. */
bool MementoMoriAddons::ApplyAnimations(const Entry& entry, SDK::UDataTable* table, Role role)
{
	std::vector<std::wstring> rowNames;
	for (const Animation& animation : entry.animations)
	{
		const Role tableRole = animation.role == Role::Female ? Role::Male : animation.role;
		if (tableRole == role && std::find(rowNames.begin(), rowNames.end(), animation.rowName) == rowNames.end())
			rowNames.push_back(animation.rowName);
	}

	bool isChanged = false;
	for (const std::wstring& rowName : rowNames)
	{
		if (rowName.empty() == false)
		{
			isChanged |= ApplyRow(entry, table, role, rowName, rowName);
			continue;
		}

		/* The survivors' table has all of the rows, the killer's table tells which of them this killer uses. */
		for (const std::wstring& mementoMoriRowName : mementoMoriRowNames)
		{
			if (FindRow(entry.killerTable, MakeName(mementoMoriRowName)) != nullptr)
				isChanged |= ApplyRow(entry, table, role, mementoMoriRowName, rowName);
		}
	}

	return isChanged;
}

void MementoMoriAddons::ApplyEntry(Entry& entry)
{
	ResolveAnimations(entry);

	SDK::UDataTable* survivorTable = LoadTable(survivorTablePath);
	if (survivorTable == nullptr)
	{
		printf("[DBDMementoMori] Line %s: couldn't load the survivors' animation table\n", entry.line.c_str());
		return;
	}

	entry.isApplied = ApplyAnimations(entry, entry.killerTable, Role::Killer);
	entry.isApplied |= ApplyAnimations(entry, survivorTable, Role::Male);

	const bool hasVictor = std::any_of(entry.animations.begin(), entry.animations.end(), [](const Animation& animation) { return animation.role == Role::Victor; });
	if (hasVictor)
	{
		SDK::UDataTable* victorTable = LoadTable(victorTablePath);
		if (victorTable == nullptr || ApplyAnimations(entry, victorTable, Role::Victor) == false)
			printf("[DBDMementoMori] Line %s: couldn't change Victor's animation table\n", entry.line.c_str());
	}

	const std::string sectionName = WideToUtf8(entry.sectionName);
	if (entry.isApplied == false)
	{
		printf("[DBDMementoMori] Line %s: [%s] has no animation to use, it keeps the game's Memento Mori\n", entry.line.c_str(), sectionName.c_str());
		return;
	}

	printf("[DBDMementoMori] Line %s: [%s] has a new Memento Mori (killer \"%s\", male \"%s\", female \"%s\")\n", entry.line.c_str(), sectionName.c_str(),
		DescribeAnimation(entry, Role::Killer).c_str(), DescribeAnimation(entry, Role::Male).c_str(), DescribeAnimation(entry, Role::Female).c_str());
}




/* Only cosmetics without a tag of their own need the hook. */
bool MementoMoriAddons::HasAppliedCosmetic()
{
	for (const Entry& entry : entries)
	{
		if (entry.isCosmetic && entry.isApplied && entry.ownTagName.empty())
			return true;
	}

	return false;
}

/*
	Every montage is chosen by the tags that DBDPlayer.GetAnimTags returns. The Blueprint event GetCharacterCustomAnimTags
	would be easier to use, but the game only asks it of Blueprints that implement it and its own killers don't.
*/
bool MementoMoriAddons::InstallTagHook()
{
	SDK::ASlasherPlayer* defaultKiller = SDK::ASlasherPlayer::GetDefaultObj();
	if (defaultKiller == nullptr)
	{
		printf("[DBDMementoMori] Couldn't resolve the SlasherPlayer default object, cosmetics keep the game's Memento Mori\n");
		return false;
	}

	void** vtable = *reinterpret_cast<void***>(reinterpret_cast<uint8_t*>(defaultKiller) + AnimTagsInterfaceOffset);
	void* target = vtable[AnimTagsVtableSlot];

	const MH_STATUS initStatus = MH_Initialize();
	const bool isHooked =
		(initStatus == MH_OK || initStatus == MH_ERROR_ALREADY_INITIALIZED) &&
		MH_CreateHook(target, reinterpret_cast<void*>(&HookGetAnimTags), reinterpret_cast<void**>(&originalGetAnimTags)) == MH_OK &&
		MH_EnableHook(target) == MH_OK;

	if (isHooked == false)
	{
		printf("[DBDMementoMori] Failed to hook DBDPlayer::GetAnimTags at 0x%p (MH_Initialize: %d), cosmetics keep the game's Memento Mori\n", target, static_cast<int>(initStatus));
		return false;
	}

	printf("[DBDMementoMori] Hooked DBDPlayer::GetAnimTags at 0x%p, killers get a tag for the cosmetics they wear\n", target);
	return true;
}

void __fastcall MementoMoriAddons::HookGetAnimTags(void* animTagsInterface, RawArray<SDK::FName>* outTags)
{
	originalGetAnimTags(animTagsInterface, outTags);

	if (animTagsInterface == nullptr || outTags == nullptr)
		return;

	/* Reading the cosmetics calls the game again, which may ask for the tags on its way. */
	if (isTagHookEnabled == false || isReadingCosmetics || GameThread::IsCurrentThread() == false)
		return;

	isReadingCosmetics = true;
	__try
	{
		AddCosmeticTags(reinterpret_cast<SDK::AActor*>(static_cast<uint8_t*>(animTagsInterface) - AnimTagsInterfaceOffset), outTags);
	}
	__except (EXCEPTION_EXECUTE_HANDLER)
	{
		isTagHookEnabled = false;
		printf("[DBDMementoMori] Exception 0x%08lX while reading a killer's cosmetics, cosmetics keep the game's Memento Mori from now on\n", GetExceptionCode());
		fflush(stdout);
	}
	isReadingCosmetics = false;
}

void MementoMoriAddons::AddCosmeticTags(SDK::AActor* player, RawArray<SDK::FName>* tags)
{
	SDK::UActorComponent* component = player->GetComponentByClass(SDK::UCustomizedSkeletalMesh::StaticClass());
	if (component == nullptr)
		return;

	const SDK::TArray<SDK::FName> cosmeticNames = static_cast<SDK::UCustomizedSkeletalMesh*>(component)->GetCurrentCustomizationItems();
	const RawArray<SDK::FName>& cosmetics = reinterpret_cast<const RawArray<SDK::FName>&>(cosmeticNames);

	for (Entry& entry : entries)
	{
		if (entry.isCosmetic == false || entry.isApplied == false || entry.ownTagName.empty() == false)
			continue;

		if (ContainsName(cosmetics, entry.cosmeticName) == false || ContainsName(*tags, entry.cosmeticTag))
			continue;

		if (tags->count >= tags->capacity)
		{
			const int32_t newCapacity = tags->count + 1;
			void* newData = ReallocMemory(tags->data, static_cast<size_t>(newCapacity) * sizeof(SDK::FName));
			if (newData == nullptr)
				break;

			tags->data = static_cast<SDK::FName*>(newData);
			tags->capacity = newCapacity;
		}

		tags->data[tags->count++] = entry.cosmeticTag;

		if (entry.lastLoggedPlayer != player)
		{
			entry.lastLoggedPlayer = player;
			printf("[DBDMementoMori] %s wears \"%s\", using the Memento Mori of line %s\n", player->GetName().c_str(), WideToUtf8(entry.sectionName).c_str(), entry.line.c_str());
			fflush(stdout);
		}
	}

	if (cosmetics.data != nullptr)
		FreeMemory(cosmetics.data);
}

/* Runs on the game thread. */
void MementoMoriAddons::Update()
{
	if (isApplied)
		return;

	const std::vector<SDK::UDataTable*> characterTables = FindTables("CharacterDescription");
	const std::vector<SDK::UDataTable*> cosmeticTables = FindTables("CustomizationItemData");
	if (characterTables.empty() || cosmeticTables.empty())
	{
		if (hasLoggedWaitingForTables == false)
		{
			hasLoggedWaitingForTables = true;
			printf("[DBDMementoMori] Waiting for the game to load its characters and cosmetics...\n");
			fflush(stdout);
		}
		return;
	}

	/* Set before the work: after an exception a second try would add everything again. */
	isApplied = true;
	const ULONGLONG startTick = GetTickCount64();
	FindKillerTags(characterTables);

	for (Entry& entry : entries)
	{
		if (ResolveSection(characterTables, cosmeticTables, entry) == false)
			entry.killer = nullptr;
	}

	/* Every entry goes to the front of the rows, so the last one comes first: of two worn cosmetics the upper section wins. */
	for (auto entry = entries.rbegin(); entry != entries.rend(); ++entry)
	{
		if (entry->killer != nullptr && ResolveKillerTable(*entry))
			ApplyEntry(*entry);
	}

	if (HasAppliedCosmetic())
		isTagHookEnabled = InstallTagHook();

	printf("[DBDMementoMori] Done in %llu ms\n", GetTickCount64() - startTick);
	fflush(stdout);
}




void MementoMoriAddons::Init(HMODULE module)
{
	if (IsSupportedGameVersion() == false)
	{
		printf("[DBDMementoMori] The game isn't version 6.7.2, nothing to do\n");
		fflush(stdout);
		return;
	}

	/* First of all: DeadByDaylight.log doesn't record anything earlier, and the messages about the config file belong in it. */
	while (Utilities::Game::IsInitialized() == false)
		Sleep(10);

	printf("[DBDMementoMori] Game is initialized, starting initialization sequence...\n");

	std::filesystem::path contentPath;
	if (FindContentPath(module, contentPath) == false)
	{
		printf("[DBDMementoMori] Couldn't find the game's Content folder from the ASI module location, nothing to do\n");
		fflush(stdout);
		return;
	}

	configFilePath = contentPath / L"MementoMoriAddons.ini";
	printf("[DBDMementoMori] Config file: %s\n", WideToUtf8(configFilePath.wstring()).c_str());

	bool isCreated = false;
	std::string content;
	if (EnsureConfigFileExists(configFilePath, isCreated) == false || ReadConfigFile(configFilePath, content) == false)
	{
		printf("[DBDMementoMori] Couldn't access the config file, nothing to do\n");
		fflush(stdout);
		return;
	}

	printf("[DBDMementoMori] %s config file\n", isCreated ? "Created default" : "Reading existing");
	ParseConfigFile(content, std::wstring());
	ReadPackConfigFiles(contentPath / L"MementoMoriAddons");
	RemoveEmptyEntries();
	printf("[DBDMementoMori] Parsed %zu section(s)\n", entries.size());
	fflush(stdout);

	if (entries.empty())
	{
		printf("[DBDMementoMori] No Memento Moris to add, nothing to do\n");
		fflush(stdout);
		return;
	}

	printf("[DBDMementoMori] Hooking the game thread...\n");
	fflush(stdout);
	if (GameThread::Install(Update, updateIntervalMs) == false)
	{
		printf("[DBDMementoMori] Couldn't hook the game thread, no Memento Mori will be added\n");
		fflush(stdout);
		return;
	}

	fflush(stdout);
	GameThread::KeepInstalled();
}
