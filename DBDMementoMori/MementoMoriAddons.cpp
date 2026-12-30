#include "MementoMoriAddons.h"






bool MementoMoriAddons::ReadConfigFile(const std::filesystem::path& configPath, std::string& outContent)
{
	std::ifstream file(configPath, std::ios::binary);
	if (file.is_open() == false)
	{
		Log::Write("Couldn't open config file \"%s\"", Text::WideToUtf8(configPath.wstring()).c_str());
		return false;
	}

	outContent.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
	if (file.bad())
	{
		Log::Write("Couldn't read config file \"%s\"", Text::WideToUtf8(configPath.wstring()).c_str());
		return false;
	}

	/* Notepad may save the file with a UTF-8 byte order mark. */
	if (outContent.compare(0, 3, "\xEF\xBB\xBF") == 0)
		outContent.erase(0, 3);

	/* Or as UTF-16, which reads as text with zero bytes in it. */
	if (outContent.find('\0') != std::string::npos || (outContent.empty() == false &&
		MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, outContent.data(), static_cast<int>(outContent.size()), nullptr, 0) == 0))
	{
		Log::Write("Config file \"%s\" isn't UTF-8 text, save it as UTF-8", Text::WideToUtf8(configPath.filename().wstring()).c_str());
		return false;
	}

	return true;
}

/* Every .ini file in the folder is read, whatever its name. So each mod brings its own. */
void MementoMoriAddons::ReadConfigFiles(const std::filesystem::path& folderPath)
{
	std::vector<std::filesystem::path> filePaths;

	std::error_code errorCode;
	for (const std::filesystem::directory_entry& file : std::filesystem::directory_iterator(folderPath, errorCode))
	{
		if (file.is_regular_file(errorCode) && Text::ToLower(file.path().extension().wstring()) == L".ini")
			filePaths.push_back(file.path());
	}

	std::sort(filePaths.begin(), filePaths.end());
	for (const std::filesystem::path& filePath : filePaths)
	{
		std::string content;
		if (ReadConfigFile(filePath, content) == false)
			continue;

		Log::Write("Reading \"%s\"", Text::WideToUtf8(filePath.filename().wstring()).c_str());
		ParseConfigFile(content, filePath.filename().wstring());
	}
}

/* The place of the first version. Who has written lines in there keeps them. */
void MementoMoriAddons::ReadOldConfigFile(const std::filesystem::path& configPath)
{
	std::error_code errorCode;
	std::string content;
	if (std::filesystem::is_regular_file(configPath, errorCode) == false || ReadConfigFile(configPath, content) == false)
		return;

	const size_t entryCount = entries.size();
	const std::wstring fileName = configPath.filename().wstring();
	ParseConfigFile(content, fileName);
	if (entries.size() != entryCount)
		Log::Write("\"%s\" is in the folder Content. It works there, but its place is the folder Content\\MementoMoriAddons now", Text::WideToUtf8(fileName).c_str());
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
		const std::string lineName = std::to_string(lineNumber) + " of " + Text::WideToUtf8(fileName);

		const std::wstring line = Text::Trim(Text::Utf8ToWide(rawLine));
		if (line.empty() || line[0] == L'#' || line[0] == L';' || line.compare(0, 2, L"//") == 0)
			continue;

		if (line[0] != L'[')
		{
			if (isInsideEntry)
				ParseLine(line, lineName, entries.back());
			else if (isInsideIgnoredSection == false)
				Log::Write("Line %s: ignoring \"%s\", it isn't below a [section]", lineName.c_str(), Text::WideToUtf8(line).c_str());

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
	const std::wstring name = line.back() == L']' ? Text::Trim(line.substr(1, line.size() - 2)) : std::wstring();
	if (name.empty())
	{
		Log::Write("Line %s: ignoring \"%s\", a section looks like [TR_Body009]", lineName.c_str(), Text::WideToUtf8(line).c_str());
		return false;
	}

	outEntry.line = lineName;
	outEntry.sectionName = name;
	return true;
}

void MementoMoriAddons::ParseLine(const std::wstring& line, const std::string& lineName, Entry& entry)
{
	const size_t separator = line.find(L'=');
	const std::wstring key = Text::Trim(line.substr(0, separator));
	const std::wstring value = separator == std::wstring::npos ? std::wstring() : Text::Trim(line.substr(separator + 1));
	const std::wstring lowerKey = Text::ToLower(key);

	Animation animation;
	const bool isSoundLine = Text::HasPrefix(key, L"audioevent");
	const bool isKnown = isSoundLine || lowerKey == L"tag" || lowerKey == L"soundbank" || ParseKey(key, animation);
	if (separator == std::wstring::npos || isKnown == false)
	{
		Log::Write("Line %s: ignoring \"%s\", expected \"killer =\", \"male =\", \"female =\", \"victor =\", \"soundbank =\" or \"AudioEvent_... =\"", lineName.c_str(), Text::WideToUtf8(line).c_str());
		return;
	}

	if (value.empty())
	{
		Log::Write("Line %s: ignoring \"%s\", there is nothing after the \"=\"", lineName.c_str(), Text::WideToUtf8(line).c_str());
		return;
	}

	size_t soundBankIndex = 0;
	if (isSoundLine)
		ParseSoundLine(key, value, lineName, entry);
	else if (lowerKey == L"tag")
		entry.ownTagName = value;
	else if (lowerKey != L"soundbank")
		ParseAnimationLine(animation, value, lineName, entry);
	else if (SoundBanks::Add(value, lineName, entry.sectionName, soundBankIndex))
		entry.soundBanks.push_back(soundBankIndex);
}

void MementoMoriAddons::ParseAnimationLine(Animation& animation, const std::wstring& value, const std::string& lineName, Entry& entry)
{
	for (const Animation& otherAnimation : entry.animations)
	{
		if (Text::ToLower(otherAnimation.key) == Text::ToLower(animation.key))
		{
			Log::Write("Line %s: ignoring duplicate \"%s\" of [%s]", lineName.c_str(), Text::WideToUtf8(animation.key).c_str(), Text::WideToUtf8(entry.sectionName).c_str());
			return;
		}
	}

	if (NormalizeAnimationPath(value, animation.path) == false)
	{
		Log::Write("Line %s: ignoring \"%s\", a path looks like /Game/MyMod/AM_MyMori", lineName.c_str(), Text::WideToUtf8(value).c_str());
		return;
	}

	entry.animations.push_back(std::move(animation));
}

void MementoMoriAddons::ParseSoundLine(const std::wstring& key, const std::wstring& value, const std::string& lineName, Entry& entry)
{
	const std::string name = Text::WideToUtf8(key);
	const std::string newName = Text::WideToUtf8(Text::Unquote(value));
	for (const std::string& eventName : { name, newName })
	{
		if (IsAudioEventName(eventName))
			continue;

		Log::Write("Line %s: ignoring \"%s\", %s", lineName.c_str(), eventName.c_str(), eventName.find_first_of("/\\") != std::string::npos ?
			"write only the name of the audio event, not a path" : "the name of an audio event has only letters, numbers and \"_\"");
		return;
	}

	if (AudioEvents::GetId(name) == AudioEvents::GetId(newName))
	{
		Log::Write("Line %s: ignoring \"%s\", both sides are the same audio event", lineName.c_str(), name.c_str());
		return;
	}

	for (const SoundLine& otherLine : entry.soundLines)
	{
		if (AudioEvents::GetId(otherLine.name) == AudioEvents::GetId(name))
		{
			Log::Write("Line %s: ignoring duplicate \"%s\" of [%s]", lineName.c_str(), name.c_str(), Text::WideToUtf8(entry.sectionName).c_str());
			return;
		}
	}

	entry.soundLines.push_back({ lineName, name, newName });
}

bool MementoMoriAddons::IsAudioEventName(const std::string& value)
{
	return value.empty() == false && value.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_") == std::string::npos;
}

/* "male", "male.HookCamper", "male+AnimTag_BrotherAttached" or "male.HookCamper+AnimTag_BrotherAttached". */
bool MementoMoriAddons::ParseKey(const std::wstring& key, Animation& outAnimation)
{
	const size_t tagStart = key.find(L'+');
	const size_t rowStart = key.substr(0, tagStart).find(L'.');
	const std::wstring roleName = Text::ToLower(Text::Trim(key.substr(0, (std::min)(rowStart, tagStart))));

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
		outAnimation.extraTagName = Text::Trim(key.substr(tagStart + 1));

	if (rowStart != std::wstring::npos)
		outAnimation.rowName = Text::Trim(key.substr(rowStart + 1, tagStart == std::wstring::npos ? tagStart : tagStart - rowStart - 1));

	/* A tag name never has a dot or a plus: "male+Tag.Row" is a mistake, not a tag. */
	const bool hasValidTag = tagStart == std::wstring::npos ||
		(outAnimation.extraTagName.empty() == false && outAnimation.extraTagName.find_first_of(L".+") == std::wstring::npos);
	const bool hasValidRow = rowStart == std::wstring::npos || outAnimation.rowName.empty() == false;

	outAnimation.key = key;
	return hasValidTag && hasValidRow;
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
	if (Text::ToLower(path).compare(prefixStart, fModelPrefix.size(), fModelPrefix) == 0)
		path = L"/Game/" + path.substr(prefixStart + fModelPrefix.size());

	const std::wstring extension = L".uasset";
	if (path.size() > extension.size() && Text::ToLower(path.substr(path.size() - extension.size())) == extension)
		path.resize(path.size() - extension.size());

	if (Text::ToLower(path).compare(0, 6, L"/game/") != 0)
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
		if (entry.animations.empty() && entry.soundBanks.empty() && entry.soundLines.empty())
		{
			Log::Write("Line %s: ignoring [%s], it has no lines to use", entry.line.c_str(), Text::WideToUtf8(entry.sectionName).c_str());
			continue;
		}

		Log::Write("Line %s: section [%s]", entry.line.c_str(), Text::WideToUtf8(entry.sectionName).c_str());
		usedEntries.push_back(std::move(entry));
	}

	entries = std::move(usedEntries);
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

			const SDK::FName killerTag = MakeName(Text::Utf8ToWide(character->CharacterId.ToString()));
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
	const std::string sectionName = Text::WideToUtf8(entry.sectionName);

	entry.killer = FindKiller(characterTables, sectionName);
	if (entry.killer == nullptr && IsNumber(sectionName))
		entry.killer = FindKiller(characterTables, static_cast<int32_t>(std::strtoll(sectionName.c_str(), nullptr, 10)));

	if (entry.killer == nullptr)
	{
		entry.cosmeticName = MakeName(entry.sectionName);

		const SDK::FCustomizationItemData* cosmetic = FindCosmetic(cosmeticTables, entry.cosmeticName);
		if (cosmetic == nullptr)
		{
			Log::Write("Line %s: ignoring [%s], the game has no killer or cosmetic with this ID, is it spelled right?", entry.line.c_str(), sectionName.c_str());
			return false;
		}

		entry.killer = FindKiller(characterTables, cosmetic->AssociatedCharacter);
		if (entry.killer == nullptr)
		{
			Log::Write("Line %s: ignoring [%s], it isn't a killer's cosmetic (character ID %d)", entry.line.c_str(), sectionName.c_str(), cosmetic->AssociatedCharacter);
			return false;
		}

		entry.isCosmetic = true;
		entry.cosmeticTag = MakeName(entry.ownTagName.empty() ? Text::Utf8ToWide(cosmeticTagPrefix) + entry.sectionName : entry.ownTagName);
	}

	entry.killerId = entry.killer->CharacterId.ToString();
	entry.killerTag = MakeName(Text::Utf8ToWide(entry.killerId));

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
			Log::Write("Line %s: ignoring [%s] and its lines, the section is already in this file. Write its lines below line %s", entry.line.c_str(), sectionName.c_str(), otherEntry.line.c_str());
			return false;
		}
	}

	Log::Write("Line %s: [%s] is %s \"%s\" (%d)", entry.line.c_str(), sectionName.c_str(), entry.isCosmetic ? "a cosmetic of" : "killer",
		entry.killerId.c_str(), entry.killer->CharacterIndex);
	return true;
}

/* Every killer's Blueprint names the table with their animations. */
bool MementoMoriAddons::ResolveKillerTable(Entry& entry)
{
	SDK::UClass* killerClass = SDK::UKismetSystemLibrary::LoadClassAsset_Blocking(entry.killer->GamePawn);
	if (killerClass == nullptr || killerClass->ClassDefaultObject == nullptr || killerClass->ClassDefaultObject->IsA(SDK::ADBDPlayer::StaticClass()) == false)
	{
		Log::Write("Line %s: couldn't load the Blueprint of killer \"%s\"", entry.line.c_str(), entry.killerId.c_str());
		return false;
	}

	const SDK::ADBDPlayer* killerDefaults = static_cast<SDK::ADBDPlayer*>(killerClass->ClassDefaultObject);

	/* The game gives a killer the tag of the character that the Blueprint names, a copied Blueprint may still name the old one. */
	if (killerDefaults->_characterIndex != entry.killer->CharacterIndex)
		Log::Write("Line %s: the Blueprint of killer \"%s\" has \"_characterIndex\" %d instead of %d, the game won't pick this Memento Mori", entry.line.c_str(),
			entry.killerId.c_str(), killerDefaults->_characterIndex, entry.killer->CharacterIndex);

	const SDK::UMontagePlayer* montagePlayer = killerDefaults->_montagePlayer;
	entry.killerTable = montagePlayer != nullptr ? montagePlayer->_playerSpecificMappingsTable : nullptr;
	if (entry.killerTable == nullptr)
	{
		Log::Write("Line %s: the Blueprint of killer \"%s\" has no animation table", entry.line.c_str(), entry.killerId.c_str());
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

		Log::Write("Line %s: ignoring the \"%s\" animation \"%s\", %s", entry.line.c_str(), Text::WideToUtf8(animation.key).c_str(), Text::WideToUtf8(animation.path).c_str(),
			object == nullptr ? "the game has no such file" : "it isn't an Animation Montage");
	}

	entry.animations = std::move(usableAnimations);
}

/* The path for a player with these tags. An animation with an extra tag is only for players who have it, and goes before the one for everybody. */
std::wstring MementoMoriAddons::FindAnimation(const Entry& entry, Role role, const std::wstring& rowName, const std::vector<SDK::FName>& tags)
{
	const std::wstring lowerRowName = Text::ToLower(rowName);

	std::wstring path;
	for (const Animation& animation : entry.animations)
	{
		if (animation.role != role || Text::ToLower(animation.rowName) != lowerRowName)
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

	return path.empty() ? "the game's own" : Text::WideToUtf8(path);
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
		if (tableRole == role && animation.extraTagName.empty() == false && Text::ToLower(animation.rowName) == Text::ToLower(rowName))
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
		tags.data = static_cast<SDK::FName*>(GameApi::ReallocMemory(nullptr, mapping.tags.size() * sizeof(SDK::FName)));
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
	SDK::FAnimationMapping* newData = static_cast<SDK::FAnimationMapping*>(GameApi::ReallocMemory(nullptr, totalCount * sizeof(SDK::FAnimationMapping)));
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
			Log::Write("Line %s: table \"%s\" has no row \"%s\"", entry.line.c_str(), table->GetName().c_str(), Text::WideToUtf8(tableRowName).c_str());

		return false;
	}

	RawArray<SDK::FAnimationMapping>& rowMappings = reinterpret_cast<RawArray<SDK::FAnimationMapping>&>(row->Mappings);
	const std::vector<Mapping> mappings = CreateMappings(entry, role, rowName, rowMappings);
	if (mappings.empty())
		return false;

	if (InsertMappings(rowMappings, mappings))
		return true;

	Log::Write("Line %s: couldn't change row \"%s\" of table \"%s\"", entry.line.c_str(), Text::WideToUtf8(tableRowName).c_str(), table->GetName().c_str());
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
		Log::Write("Line %s: couldn't load the survivors' animation table", entry.line.c_str());
		return;
	}

	entry.isApplied = ApplyAnimations(entry, entry.killerTable, Role::Killer);
	entry.isApplied |= ApplyAnimations(entry, survivorTable, Role::Male);

	const bool hasVictor = std::any_of(entry.animations.begin(), entry.animations.end(), [](const Animation& animation) { return animation.role == Role::Victor; });
	if (hasVictor)
	{
		SDK::UDataTable* victorTable = LoadTable(victorTablePath);
		if (victorTable == nullptr || ApplyAnimations(entry, victorTable, Role::Victor) == false)
			Log::Write("Line %s: couldn't change Victor's animation table", entry.line.c_str());
	}

	const std::string sectionName = Text::WideToUtf8(entry.sectionName);
	if (entry.isApplied == false)
	{
		Log::Write("Line %s: [%s] has no animation to use, it keeps the game's Memento Mori", entry.line.c_str(), sectionName.c_str());
		return;
	}

	Log::Write("Line %s: [%s] has a new Memento Mori (killer \"%s\", male \"%s\", female \"%s\")", entry.line.c_str(), sectionName.c_str(),
		DescribeAnimation(entry, Role::Killer).c_str(), DescribeAnimation(entry, Role::Male).c_str(), DescribeAnimation(entry, Role::Female).c_str());
}




/* [KLR_01] or [Global_Menu]: for the sound banks that don't belong to a killer of the character table. */
void MementoMoriAddons::FindSoundBankSections()
{
	for (Entry& entry : entries)
	{
		entry.isSoundBank = SoundBanks::IsGameBank(entry.sectionName);
		if (entry.isSoundBank && (entry.animations.empty() == false || entry.soundLines.empty() == false))
			Log::Write("Line %s: [%s] is a sound bank, only its \"soundbank =\" lines are used. The others need the section of a killer or of a cosmetic", entry.line.c_str(), Text::WideToUtf8(entry.sectionName).c_str());
	}
}

/* The game numbers the sound banks of its killers like the killers themselves. */
std::wstring MementoMoriAddons::GetSoundBankName(const Entry& entry)
{
	const int number = entry.killer->CharacterIndex - FirstKillerIndex + 1;
	return (number < 10 ? L"KLR_0" : L"KLR_") + std::to_wstring(number);
}

void MementoMoriAddons::ResolveSoundBanks(const Entry& entry)
{
	if (entry.soundBanks.empty())
		return;

	const std::wstring bankName = GetSoundBankName(entry);
	if (SoundBanks::IsGameBank(bankName) == false)
	{
		Log::Write("Line %s: ignoring the \"soundbank =\" lines of [%s], killer \"%s\" has no sound bank \"%s\". Write them in a section with the name of the killer's sound bank", entry.line.c_str(),
			Text::WideToUtf8(entry.sectionName).c_str(), entry.killerId.c_str(), Text::WideToUtf8(bankName).c_str());
		return;
	}

	for (size_t index : entry.soundBanks)
	{
		if (SoundBanks::IsUsable(index) == false)
			continue;

		SoundBanks::SetBank(index, bankName);
		Log::Write("Line %s: [%s] adds the soundbank \"%s\" to \"%s\"", SoundBanks::GetLine(index).c_str(), Text::WideToUtf8(entry.sectionName).c_str(), SoundBanks::Describe(index).c_str(), Text::WideToUtf8(bankName).c_str());

		size_t gameEventCount = 0;
		std::string gameEventName;
		for (uint32_t eventId : SoundBanks::GetUnconditionalEventIds(index))
		{
			const AudioEvents::GameEvent* gameEvent = AudioEvents::FindGameEvent(eventId);
			if (gameEvent == nullptr)
				continue;

			gameEventCount++;
			gameEventName = gameEvent->name;
		}

		if (gameEventCount != 0)
			Log::Write("Line %s: %zu audio event(s) of \"%s\" have a name of the game, for example \"%s\". They play with every cosmetic, together with the game's sound. To replace the game's sound, "
				"give yours a new name and write \"%s = <new name>\"", SoundBanks::GetLine(index).c_str(), gameEventCount, SoundBanks::Describe(index).c_str(), gameEventName.c_str(), gameEventName.c_str());
	}
}

/* Why the new audio event can't play. Empty: it can. */
std::string MementoMoriAddons::FindProblem(const Entry& entry, const SoundLine& soundLine)
{
	const uint32_t newId = AudioEvents::GetId(soundLine.newName);
	const std::wstring bankName = GetSoundBankName(entry);
	if (SoundBanks::HasAddedEvent(bankName, newId))
		return std::string();

	if (const AudioEvents::GameEvent* gameEvent = AudioEvents::FindGameEvent(newId))
	{
		if (SoundBanks::IsKillerBank(gameEvent->bankName) == false || gameEvent->bankName == bankName)
			return std::string();

		return "it is in the sound bank of another killer (\"" + Text::WideToUtf8(gameEvent->bankName) + "\")";
	}

	if (SoundBanks::ReadGameEventIds(bankName).count(newId) != 0)
		return std::string();

	const std::string sectionName = Text::WideToUtf8(entry.sectionName);
	if (entry.soundBanks.empty())
		return "the game has no audio event with this name, and [" + sectionName + "] has no \"soundbank =\" line that brings it";

	if (std::none_of(entry.soundBanks.begin(), entry.soundBanks.end(), SoundBanks::IsUsable))
		return "the soundbank of [" + sectionName + "] can't be used";

	return "the soundbank of [" + sectionName + "] has no audio event with this name";
}

/* A mistake costs only its own line. The game's sound plays then, not silence. */
void MementoMoriAddons::ResolveSoundLines(const Entry& entry)
{
	const std::string sectionName = Text::WideToUtf8(entry.sectionName);
	const std::wstring bankName = GetSoundBankName(entry);
	for (const SoundLine& soundLine : entry.soundLines)
	{
		const std::string problem = FindProblem(entry, soundLine);
		if (problem.empty() == false)
		{
			Log::Write("Line %s: ignoring \"%s = %s\", %s", soundLine.line.c_str(), soundLine.name.c_str(), soundLine.newName.c_str(), problem.c_str());
			continue;
		}

		AudioEvents::Override newOverride;
		newOverride.line = soundLine.line;
		newOverride.name = soundLine.name;
		newOverride.newName = soundLine.newName;
		newOverride.newId = AudioEvents::GetId(soundLine.newName);
		newOverride.characterIndex = entry.killer->CharacterIndex;
		newOverride.isCosmetic = entry.isCosmetic;
		newOverride.cosmeticName = entry.cosmeticName;
		AudioEvents::Add(newOverride);

		/* The line stays in any case: a mod may bring such an audio event. */
		const uint32_t eventId = AudioEvents::GetId(soundLine.name);
		const AudioEvents::GameEvent* gameEvent = AudioEvents::FindGameEvent(eventId);
		if (gameEvent == nullptr && SoundBanks::HasAddedEvent(bankName, eventId) == false && SoundBanks::ReadGameEventIds(bankName).count(eventId) == 0)
			Log::Write("Line %s: the game has no audio event \"%s\", is it spelled right?", soundLine.line.c_str(), soundLine.name.c_str());
		else if (gameEvent != nullptr && SoundBanks::IsKillerBank(gameEvent->bankName) && gameEvent->bankName != bankName)
			Log::Write("Line %s: \"%s\" is a sound of another killer (\"%s\"), \"%s\" never plays it", soundLine.line.c_str(), soundLine.name.c_str(), Text::WideToUtf8(gameEvent->bankName).c_str(), entry.killerId.c_str());
		else
			Log::Write("Line %s: [%s] replaces \"%s\" with \"%s\"", soundLine.line.c_str(), sectionName.c_str(), soundLine.name.c_str(), soundLine.newName.c_str());
	}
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
		Log::Write("Couldn't resolve the SlasherPlayer default object, cosmetics keep the game's Memento Mori");
		return false;
	}

	void** vtable = *reinterpret_cast<void***>(reinterpret_cast<uint8_t*>(defaultKiller) + AnimTagsInterfaceOffset);
	void* target = vtable[AnimTagsVtableSlot];

	if (GameApi::InstallHook(target, reinterpret_cast<void*>(&HookGetAnimTags), reinterpret_cast<void**>(&originalGetAnimTags)) == false)
	{
		Log::Write("Failed to hook DBDPlayer::GetAnimTags at 0x%p, cosmetics keep the game's Memento Mori", target);
		return false;
	}

	Log::Write("Hooked DBDPlayer::GetAnimTags at 0x%p, killers get a tag for the cosmetics they wear", target);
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
		Log::Write("Exception 0x%08lX while reading a killer's cosmetics, cosmetics keep the game's Memento Mori from now on", GetExceptionCode());
	}
	isReadingCosmetics = false;
}

void MementoMoriAddons::AddCosmeticTags(SDK::AActor* player, RawArray<SDK::FName>* tags)
{
	const std::vector<SDK::FName> cosmetics = GameApi::GetWornCosmetics(player);
	for (Entry& entry : entries)
	{
		if (entry.isCosmetic == false || entry.isApplied == false || entry.ownTagName.empty() == false)
			continue;

		if (HasTag(cosmetics, entry.cosmeticName) == false || ContainsName(*tags, entry.cosmeticTag))
			continue;

		if (tags->count >= tags->capacity)
		{
			const int32_t newCapacity = tags->count + 1;
			void* newData = GameApi::ReallocMemory(tags->data, static_cast<size_t>(newCapacity) * sizeof(SDK::FName));
			if (newData == nullptr)
				break;

			tags->data = static_cast<SDK::FName*>(newData);
			tags->capacity = newCapacity;
		}

		tags->data[tags->count++] = entry.cosmeticTag;

		if (entry.lastLoggedPlayer != player)
		{
			entry.lastLoggedPlayer = player;
			Log::Write("%s wears \"%s\", using the Memento Mori of line %s", player->GetName().c_str(), Text::WideToUtf8(entry.sectionName).c_str(), entry.line.c_str());
		}
	}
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
			Log::Write("Waiting for the game to load its characters and cosmetics...");
		}
		return;
	}

	/* Set before the work: after an exception a second try would add everything again. */
	isApplied = true;
	const ULONGLONG startTick = GetTickCount64();
	FindKillerTags(characterTables);

	for (Entry& entry : entries)
	{
		if (entry.isSoundBank == false && ResolveSection(characterTables, cosmeticTables, entry) == false)
			entry.killer = nullptr;
	}

	/* All sound banks before the first audio event: a cosmetic may use one from the section of its killer. */
	for (const Entry& entry : entries)
	{
		if (entry.killer != nullptr)
			ResolveSoundBanks(entry);
	}

	for (const Entry& entry : entries)
	{
		if (entry.killer != nullptr)
			ResolveSoundLines(entry);
	}

	AudioEvents::Install();

	/* Every entry goes to the front of the rows, so the last one comes first: of two worn cosmetics the upper section wins. */
	for (auto entry = entries.rbegin(); entry != entries.rend(); ++entry)
	{
		if (entry->killer != nullptr && entry->animations.empty() == false && ResolveKillerTable(*entry))
			ApplyEntry(*entry);
	}

	if (HasAppliedCosmetic())
		isTagHookEnabled = InstallTagHook();

	Log::Write("Done in %llu ms", GetTickCount64() - startTick);
}




void MementoMoriAddons::ReadConfig(HMODULE module)
{
	std::filesystem::path contentPath;
	if (GameApi::FindContentFolder(module, contentPath) == false)
	{
		Log::Write("Couldn't find the game's Content folder from the ASI module location, nothing to do");
		return;
	}

	const std::filesystem::path configFolderPath = contentPath / L"MementoMoriAddons";
	Log::Write("Config folder: %s", Text::WideToUtf8(configFolderPath.wstring()).c_str());

	Readme::Ensure(configFolderPath);
	ReadOldConfigFile(contentPath / L"MementoMoriAddons.ini");
	ReadConfigFiles(configFolderPath);
	RemoveEmptyEntries();
	Log::Write("Parsed %zu section(s)", entries.size());

	SoundBanks::Install(configFolderPath);
}

void MementoMoriAddons::Init(HMODULE module)
{
	if (GameApi::IsSupportedVersion() == false)
	{
		Log::Start();
		Log::Write("The game isn't version 6.7.2, nothing to do");
		return;
	}

	/* At once: the game loads its first sound banks right at the start. */
	ReadConfig(module);

	while (Utilities::Game::IsInitialized() == false)
		Sleep(10);

	Log::Start();
	Log::Write("Game is initialized");
	if (entries.empty())
	{
		Log::Write("No animations or sounds to add, nothing to do");
		return;
	}

	SoundBanks::CheckFiles();
	FindSoundBankSections();
	if (std::all_of(entries.begin(), entries.end(), [](const Entry& entry) { return entry.isSoundBank; }))
		return;

	Log::Write("Hooking the game thread...");
	if (GameThread::Install(Update, updateIntervalMs) == false)
	{
		Log::Write("Couldn't hook the game thread, nothing will be added");
		return;
	}

	GameThread::KeepInstalled();
}
