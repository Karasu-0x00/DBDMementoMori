#include "SoundBanks.h"






std::wstring SoundBanks::RemoveBankExtension(const std::wstring& value)
{
	if (value.size() > 4 && Text::ToLower(value.substr(value.size() - 4)) == L".bnk")
		return value.substr(0, value.size() - 4);

	return value;
}

/* "/Game/..." and "DeadByDaylight/Content/..." are paths of the game, inside a pak. Anything else is a file in the folder of the config files. */
bool SoundBanks::ParsePath(const std::wstring& value, Addon& outAddon, std::string& outError)
{
	std::wstring path = Text::Unquote(value);
	std::replace(path.begin(), path.end(), L'\\', L'/');

	const std::wstring fileName = path.substr(path.find_last_of(L'/') + 1);
	if (fileName.empty() || path.find(L':') != std::wstring::npos || path.find(L"..") != std::wstring::npos)
	{
		outError = "a path looks like /Game/MyMod/MySoundBank.bnk";
		return false;
	}

	/* Unreal has assets for its sound banks, but the sounds are in the .bnk file. */
	if (fileName.find(L'.') != std::wstring::npos && RemoveBankExtension(fileName) == fileName)
	{
		outError = "a sound bank is a .bnk file";
		return false;
	}

	path = RemoveBankExtension(path) + L".bnk";
	outAddon.path = path;
	for (const std::wstring prefix : { L"/game/", L"deadbydaylight/content/", L"/deadbydaylight/content/" })
	{
		if (Text::HasPrefix(path, prefix))
			outAddon.gamePath = GameApi::contentPath + path.substr(prefix.size());
	}

	if (outAddon.gamePath.empty() && path[0] == L'/')
	{
		outError = "a path looks like /Game/MyMod/MySoundBank.bnk";
		return false;
	}

	return true;
}

bool SoundBanks::ReadAddonFile(const Addon& addon, SoundBankMerger::Bytes& outData)
{
	if (addon.gamePath.empty() == false)
		return GameApi::ReadFile(addon.gamePath, outData);

	std::ifstream file(addonFolderPath / addon.path, std::ios::binary | std::ios::ate);
	if (file.is_open() == false)
		return false;

	outData.resize(static_cast<size_t>(file.tellg()));
	file.seekg(0);
	file.read(reinterpret_cast<char*>(outData.data()), static_cast<std::streamsize>(outData.size()));
	return file.good();
}

void SoundBanks::ReadInitBank()
{
	if (hasReadInitBank)
		return;

	SoundBankMerger::Bytes data;
	SoundBankMerger::Bank bank;
	std::string error;
	hasReadInitBank = true;
	if (GameApi::ReadFile(gameBankPath + L"Init.bnk", data) == false || SoundBankMerger::Read(data, bank, error) == false)
		return;

	busIds = SoundBankMerger::GetBusIds(bank);
	gameBankVersion = bank.version;
}

void SoundBanks::Refuse(Addon& addon, const std::string& reason)
{
	addon.isRefused = true;
	Log::Write("Line %s: ignoring the soundbank \"%s\", %s", addon.line.c_str(), Text::WideToUtf8(addon.path).c_str(), reason.c_str());
}

void SoundBanks::CheckFile(Addon& addon)
{
	std::error_code errorCode;
	const bool isInFolder = addon.gamePath.empty();
	if (isInFolder ? std::filesystem::is_regular_file(addonFolderPath / addon.path, errorCode) == false : GameApi::HasFile(addon.gamePath) == false)
	{
		Refuse(addon, isInFolder ? "there is no such file in the folder MementoMoriAddons" : "the game has no such file");
		return;
	}

	SoundBankMerger::Bytes data;
	SoundBankMerger::Bank bank;
	std::string error;
	if (ReadAddonFile(addon, data) == false)
	{
		Refuse(addon, "the file can't be read");
		return;
	}

	if (SoundBankMerger::Read(data, bank, error) == false)
	{
		Refuse(addon, error);
		return;
	}

	if (gameBankVersion != 0 && bank.version != gameBankVersion)
	{
		Refuse(addon, "it has bank version " + std::to_string(bank.version) + ", the game needs " + std::to_string(gameBankVersion) + " (Wwise 2021.1)");
		return;
	}

	const std::string path = Text::WideToUtf8(addon.path);
	addon.eventIds = SoundBankMerger::GetEventIds(bank);
	addon.unconditionalEventIds = SoundBankMerger::GetUnconditionalEventIds(bank);
	Log::Write("Line %s: the soundbank \"%s\" has %zu audio event(s)", addon.line.c_str(), path.c_str(), addon.eventIds.size());
	if (addon.eventIds.empty())
		Log::Write("Line %s: nothing can play the sounds of \"%s\", they need an audio event", addon.line.c_str(), path.c_str());

	size_t missingCount = 0;
	for (uint32_t streamedId : SoundBankMerger::GetStreamedIds(bank))
	{
		if (GameApi::HasFile(gameBankPath + std::to_wstring(streamedId) + L".wem") == false)
			missingCount++;
	}

	if (missingCount != 0)
		Log::Write("Line %s: %zu sound(s) of the soundbank \"%s\" stay silent, they aren't in the file. Turn off \"Stream\" for them in Wwise", addon.line.c_str(), missingCount, path.c_str());
}




std::vector<size_t> SoundBanks::FindAddons(const wchar_t* name)
{
	const std::wstring bankName = name == nullptr ? std::wstring() : Text::ToLower(RemoveBankExtension(name));

	const std::lock_guard<std::mutex> lock(addonMutex);
	std::vector<size_t> addonIndexes;
	std::set<std::wstring> usedPaths;
	for (size_t index = 0; index < addons.size(); index++)
	{
		/* Several outfits of a killer may name the same file. */
		const Addon& addon = addons[index];
		if (addon.isRefused == false && addon.bankName == bankName && usedPaths.insert(Text::ToLower(addon.path)).second)
			addonIndexes.push_back(index);
	}

	return addonIndexes;
}

/* Made anew for every load and freed after it: all of them together would take hundreds of megabytes. */
bool SoundBanks::CreateBank(Load& load)
{
	const std::lock_guard<std::mutex> lock(addonMutex);
	const ULONGLONG startTick = GetTickCount64();
	ReadInitBank();

	const std::string bankName = Text::WideToUtf8(RemoveBankExtension(load.name));
	SoundBankMerger::Bank bank;
	std::string error;
	if (GameApi::ReadFile(gameBankPath + RemoveBankExtension(load.name) + L".bnk", load.bank) == false || SoundBankMerger::Read(load.bank, bank, error) == false)
	{
		Log::Write("The game's sound bank \"%s\" can't be read, it loads without additions", bankName.c_str());
		return false;
	}

	std::string message;
	std::vector<size_t> usedIndexes;
	for (size_t position = 0; position < load.addonIndexes.size(); position++)
	{
		Addon& addon = addons[load.addonIndexes[position]];
		if (load.attempt != 0 && position == load.addonIndexes.size() - load.attempt)
			continue;

		SoundBankMerger::Bytes data;
		SoundBankMerger::Bank addonBank;
		SoundBankMerger::Report report;
		if (ReadAddonFile(addon, data) == false)
		{
			Refuse(addon, "the file can't be read");
			continue;
		}

		if (SoundBankMerger::Read(data, addonBank, report.error) == false || SoundBankMerger::Add(bank, addonBank, busIds, report) == false)
		{
			Refuse(addon, report.error);
			continue;
		}

		message += bankName + ": \"" + Text::WideToUtf8(addon.path) + "\" adds " + std::to_string(report.addedSounds) + " recordings and " +
			std::to_string(report.addedObjects) + " objects, changes " + std::to_string(report.changedObjects) + "\n";
		if (report.movedObjects != 0)
			message += bankName + ": " + std::to_string(report.movedObjects) + " objects play on a bus that the game doesn't have, they get \"SFX\"\n";

		if (report.keptObjects != 0)
			message += bankName + ": " + std::to_string(report.keptObjects) + " more were changed by a mod before it (" + std::to_string(report.keptId) + " is one), the first mod wins\n";

		usedIndexes.push_back(load.addonIndexes[position]);
	}

	if (usedIndexes.empty())
		return false;

	if (load.attempt == 0)
		load.addonIndexes = usedIndexes;

	load.bank = SoundBankMerger::Write(bank);
	if (loggedBanks.insert(message).second == false)
		return true;

	std::istringstream lines(message);
	for (std::string line; std::getline(lines, line);)
		Log::Write("%s", line.c_str());

	Log::Write("%s: ready after %llu ms, %zu KB", bankName.c_str(), GetTickCount64() - startTick, load.bank.size() / 1024);
	return true;
}

/* The game doesn't say what is wrong with a bank. Leaving out one mod after the other finds the one to blame. */
bool SoundBanks::CreateNextBank(Load& load)
{
	const std::string bankName = Text::WideToUtf8(RemoveBankExtension(load.name));
	while (load.addonIndexes.size() > 1 && load.attempt < load.addonIndexes.size())
	{
		load.attempt++;
		Log::Write("%s: the game refuses it, trying without \"%s\"", bankName.c_str(), Text::WideToUtf8(addons[load.addonIndexes[load.addonIndexes.size() - load.attempt]].path).c_str());
		if (CreateBank(load))
			return true;
	}

	{
		const std::lock_guard<std::mutex> lock(addonMutex);
		for (size_t index : load.addonIndexes)
			Refuse(addons[index], "the game refuses the sound bank with it");
	}

	Log::Write("%s: loading the game's own sound bank", bankName.c_str());
	return false;
}

/* A bank that is loaded already or not wanted anymore is no mistake of a mod. */
bool SoundBanks::IsRefusedByGame(int result)
{
	const SDK::EAkResult bankResult = static_cast<SDK::EAkResult>(result);
	return bankResult != SDK::EAkResult::Success && bankResult != SDK::EAkResult::PartialSuccess && bankResult != SDK::EAkResult::BankAlreadyLoaded &&
		bankResult != SDK::EAkResult::Cancelled && bankResult != SDK::EAkResult::InsufficientMemory;
}

void SoundBanks::FinishLoad(Load& load)
{
	if (load.attempt == 0)
		return;

	const std::lock_guard<std::mutex> lock(addonMutex);
	Refuse(addons[load.addonIndexes[load.addonIndexes.size() - load.attempt]], "the game refuses the sound bank with it");
}

int __fastcall SoundBanks::HookLoadBankByName(const wchar_t* name, uint32_t* outBankId)
{
	Load load;
	load.addonIndexes = FindAddons(name);
	if (load.addonIndexes.empty())
		return originalLoadBankByName(name, outBankId);

	load.name = name;
	for (bool isCreated = CreateBank(load); isCreated; isCreated = CreateNextBank(load))
	{
		const int result = GameApi::GetFunction<LoadBankMemoryCopy_t>(LoadBankMemoryCopyRva)(load.bank.data(), static_cast<uint32_t>(load.bank.size()), outBankId);
		if (IsRefusedByGame(result) == false)
		{
			FinishLoad(load);
			return result;
		}
	}

	return originalLoadBankByName(name, outBankId);
}

int __fastcall SoundBanks::HookLoadBankByNameAsync(const wchar_t* name, BankCallback callback, void* cookie, uint32_t* outBankId)
{
	const std::vector<size_t> addonIndexes = FindAddons(name);
	if (addonIndexes.empty())
		return originalLoadBankByNameAsync(name, callback, cookie, outBankId);

	Load* load = new Load();
	load->name = name;
	load->addonIndexes = addonIndexes;
	load->callback = callback;
	load->cookie = cookie;
	for (bool isCreated = CreateBank(*load); isCreated; isCreated = CreateNextBank(*load))
	{
		/* From here on the load belongs to OnBankLoaded, unless Wwise doesn't take it at all. */
		const int result = GameApi::GetFunction<LoadBankMemoryCopyAsync_t>(LoadBankMemoryCopyAsyncRva)(load->bank.data(), static_cast<uint32_t>(load->bank.size()), OnBankLoaded, load, outBankId);
		if (IsRefusedByGame(result) == false)
			return result;
	}

	delete load;
	return originalLoadBankByNameAsync(name, callback, cookie, outBankId);
}

void SoundBanks::OnBankLoaded(uint32_t bankId, const void* memory, int result, void* cookie)
{
	Load* load = static_cast<Load*>(cookie);
	if (IsRefusedByGame(result))
	{
		uint32_t newBankId = 0;
		while (CreateNextBank(*load))
		{
			const int newResult = GameApi::GetFunction<LoadBankMemoryCopyAsync_t>(LoadBankMemoryCopyAsyncRva)(load->bank.data(), static_cast<uint32_t>(load->bank.size()), OnBankLoaded, load, &newBankId);
			if (IsRefusedByGame(newResult) == false)
				return;
		}

		if (IsRefusedByGame(originalLoadBankByNameAsync(load->name.c_str(), load->callback, load->cookie, &newBankId)) == false)
		{
			delete load;
			return;
		}
	}
	else
	{
		FinishLoad(*load);
	}

	/* The game asked for a bank by name, so it expects no address. */
	if (load->callback != nullptr)
		load->callback(bankId, nullptr, result, load->cookie);

	delete load;
}



bool SoundBanks::Add(const std::wstring& value, const std::string& lineName, const std::wstring& sectionName, size_t& outIndex)
{
	Addon addon;
	std::string error;
	addon.line = lineName;
	addon.bankName = Text::ToLower(sectionName);
	if (ParsePath(value, addon, error) == false)
	{
		Log::Write("Line %s: ignoring the soundbank \"%s\", %s", lineName.c_str(), Text::WideToUtf8(value).c_str(), error.c_str());
		return false;
	}

	outIndex = addons.size();
	addons.push_back(std::move(addon));
	return true;
}

void SoundBanks::Install(const std::filesystem::path& folderPath)
{
	if (addons.empty())
		return;

	addonFolderPath = folderPath;
	if (GameApi::InstallHook(GameApi::GetFunction<void*>(LoadBankByNameRva), reinterpret_cast<void*>(&HookLoadBankByName), reinterpret_cast<void**>(&originalLoadBankByName)) == false ||
		GameApi::InstallHook(GameApi::GetFunction<void*>(LoadBankByNameAsyncRva), reinterpret_cast<void*>(&HookLoadBankByNameAsync), reinterpret_cast<void**>(&originalLoadBankByNameAsync)) == false)
		Log::Write("Couldn't hook the loading of sound banks, new sounds may be missing");
}

void SoundBanks::CheckFiles()
{
	const std::lock_guard<std::mutex> lock(addonMutex);
	if (addons.empty())
		return;

	ReadInitBank();
	for (Addon& addon : addons)
	{
		if (addon.isRefused == false)
			CheckFile(addon);
	}
}

void SoundBanks::SetBank(size_t index, const std::wstring& bankName)
{
	const std::lock_guard<std::mutex> lock(addonMutex);
	addons[index].bankName = Text::ToLower(bankName);
}

bool SoundBanks::IsGameBank(const std::wstring& bankName)
{
	return bankName.find_first_of(L"/\\.") == std::wstring::npos && GameApi::HasFile(gameBankPath + bankName + L".bnk");
}

bool SoundBanks::IsKillerBank(const std::wstring& bankName)
{
	return Text::HasPrefix(bankName, killerBankPrefix);
}

bool SoundBanks::IsUsable(size_t index)
{
	const std::lock_guard<std::mutex> lock(addonMutex);
	return addons[index].isRefused == false;
}

std::string SoundBanks::Describe(size_t index)
{
	return Text::WideToUtf8(addons[index].path);
}

std::string SoundBanks::GetLine(size_t index)
{
	return addons[index].line;
}

std::set<uint32_t> SoundBanks::GetUnconditionalEventIds(size_t index)
{
	const std::lock_guard<std::mutex> lock(addonMutex);
	return addons[index].unconditionalEventIds;
}

std::set<uint32_t> SoundBanks::ReadGameEventIds(const std::wstring& bankName)
{
	SoundBankMerger::Bytes data;
	SoundBankMerger::Bank bank;
	std::string error;
	if (GameApi::ReadFile(gameBankPath + bankName + L".bnk", data) == false || SoundBankMerger::Read(data, bank, error) == false)
		return std::set<uint32_t>();

	return SoundBankMerger::GetEventIds(bank);
}

bool SoundBanks::HasAddedEvent(const std::wstring& killerBankName, uint32_t eventId)
{
	const std::wstring bankName = Text::ToLower(killerBankName);

	const std::lock_guard<std::mutex> lock(addonMutex);
	return std::any_of(addons.begin(), addons.end(), [&](const Addon& addon)
	{
		return addon.isRefused == false && (addon.bankName == bankName || IsKillerBank(addon.bankName) == false) && addon.eventIds.count(eventId) != 0;
	});
}
