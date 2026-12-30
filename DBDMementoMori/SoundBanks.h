#pragma once
#include "GameApi.h"
#include "Log.h"
#include "SoundBankMerger.h"
#include "Text.h"

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <set>
#include <sstream>
#include <string>
#include <vector>






/*
	Adds sounds to the game's sound banks while the game runs, no game file is replaced.

	The game asks Wwise for a sound bank by name (e.g. "KLR_01"). If a "soundbank =" line is for that bank, a hook reads
	the game's bank, puts the mods' banks into it and hands Wwise the result. Every other bank loads as always.

	If the game refuses the result, it is tried again without one of the mods at a time, and at last the game's own bank is
	loaded. So a broken file never takes the game's own sounds away.
*/
class SoundBanks
{
private:
	/* DBD 6.7.2 values, verified against the game executable. All are AK::SoundEngine functions. */
	static constexpr uintptr_t LoadBankByNameRva = 0x7C2FA90;
	static constexpr uintptr_t LoadBankByNameAsyncRva = 0x7C2FB90;
	static constexpr uintptr_t LoadBankMemoryCopyRva = 0x7C2FC70;
	static constexpr uintptr_t LoadBankMemoryCopyAsyncRva = 0x7C2FD70;

	static inline const std::wstring gameBankPath = GameApi::contentPath + L"WwiseAudio/Windows/";
	static inline const std::wstring killerBankPrefix = L"klr_";

	/* One "soundbank =" line. */
	struct Addon
	{
		std::string line;                      /* For the log: "6 of MyMod.ini". */
		std::wstring bankName;                 /* Lower case. The section's name, until the killer of the section is known. */
		std::wstring path;                     /* As in the config file. */
		std::wstring gamePath;                 /* Empty: a file in the folder of the config files. */
		bool isRefused = false;                /* It can't be added, the log says why. */
		std::set<uint32_t> eventIds;
		std::set<uint32_t> unconditionalEventIds; /* Not chosen by a switch, for example by the outfit. */
	};

	/* AK::SoundEngine's callback: bank ID, address of the bank in memory, result, cookie. */
	using BankCallback = void(*)(uint32_t bankId, const void* memory, int result, void* cookie);
	using LoadBankByName_t = int(__fastcall*)(const wchar_t* name, uint32_t* outBankId);
	using LoadBankByNameAsync_t = int(__fastcall*)(const wchar_t* name, BankCallback callback, void* cookie, uint32_t* outBankId);
	using LoadBankMemoryCopy_t = int(__fastcall*)(const void* memory, uint32_t size, uint32_t* outBankId);
	using LoadBankMemoryCopyAsync_t = int(__fastcall*)(const void* memory, uint32_t size, BankCallback callback, void* cookie, uint32_t* outBankId);

	/* A bank on its way into the game. The memory has to stay until Wwise calls back. */
	struct Load
	{
		std::wstring name;                     /* As the game wrote it. */
		std::vector<size_t> addonIndexes;      /* The ones that fit into the bank. */
		size_t attempt = 0;                    /* 0: with all of them. 1 and up: without one, the last one first. */
		SoundBankMerger::Bytes bank;
		BankCallback callback = nullptr;       /* The game's own. */
		void* cookie = nullptr;
	};

	static inline std::filesystem::path addonFolderPath;
	static inline std::vector<Addon> addons;
	static inline std::set<uint32_t> busIds;
	static inline uint32_t gameBankVersion = 0;
	static inline bool hasReadInitBank = false;
	static inline std::set<std::string> loggedBanks; /* The game loads a killer's bank many times. One time in the log is enough. */
	static inline std::mutex addonMutex;       /* Wwise calls back on a thread of its own. */

	static inline LoadBankByName_t originalLoadBankByName = nullptr;
	static inline LoadBankByNameAsync_t originalLoadBankByNameAsync = nullptr;

	static std::wstring RemoveBankExtension(const std::wstring& value);
	static bool ParsePath(const std::wstring& value, Addon& outAddon, std::string& outError);
	static bool ReadAddonFile(const Addon& addon, SoundBankMerger::Bytes& outData);
	static void ReadInitBank();
	static void Refuse(Addon& addon, const std::string& reason);
	static void CheckFile(Addon& addon);

	static std::vector<size_t> FindAddons(const wchar_t* name);
	static bool CreateBank(Load& load);
	static bool CreateNextBank(Load& load);
	static bool IsRefusedByGame(int result);
	static void FinishLoad(Load& load);
	static int __fastcall HookLoadBankByName(const wchar_t* name, uint32_t* outBankId);
	static int __fastcall HookLoadBankByNameAsync(const wchar_t* name, BankCallback callback, void* cookie, uint32_t* outBankId);
	static void OnBankLoaded(uint32_t bankId, const void* memory, int result, void* cookie);


public:
	/* One "soundbank =" line. The number of the sound bank is for the functions below. */
	static bool Add(const std::wstring& value, const std::string& lineName, const std::wstring& sectionName, size_t& outIndex);

	/* Once, after the last Add and before the game loads a sound bank that gets additions. */
	static void Install(const std::filesystem::path& folderPath);

	/* Once, when the game is initialized. Before a match and not in the middle of one: a mistake would otherwise only be a sound that doesn't play. */
	static void CheckFiles();

	/* Which sound bank of the game gets the additions. */
	static void SetBank(size_t index, const std::wstring& bankName);

	static bool IsGameBank(const std::wstring& bankName);
	static bool IsKillerBank(const std::wstring& bankName);
	static bool IsUsable(size_t index);
	static std::string Describe(size_t index);               /* The path of the config file, for the log. */
	static std::string GetLine(size_t index);
	static std::set<uint32_t> GetUnconditionalEventIds(size_t index);
	static std::set<uint32_t> ReadGameEventIds(const std::wstring& bankName);

	/* Whether a mod adds this event to the killer's sound bank, or to one that isn't a killer's. */
	static bool HasAddedEvent(const std::wstring& killerBankName, uint32_t eventId);
};
