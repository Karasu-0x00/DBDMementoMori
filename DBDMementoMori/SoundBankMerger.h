#pragma once
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>






/*
	Puts the content of one Wwise sound bank into another (bank version 140, the one DBD 6.7.2 uses).

	A bank is a list of chunks. The ones that matter here:
	BKHD         version and ID of the bank
	STMG         only in the Init bank: state groups, switch groups and game parameters
	HIRC         the objects: sounds, containers, mixers, actions and events, each with an ID
	DIDX, DATA   the recordings, each with an ID

	An object or a recording with a new ID is added. One with an ID that the game's bank has too replaces it.
	If two mods change the same one, the first mod wins, with two exceptions:

	Events and mixers are lists. They get the entries of every mod.
	A sound of the game that gets another one for an outfit is put into a new switch container: "outfit A plays this,
	everybody else the game's sound". If two mods do that to the same sound, the container of the second mod goes around
	the container of the first one, so both outfits work.

	No game or Windows code in here, so test/merge.cpp can check it on any system.
*/
class SoundBankMerger
{
public:
	using Bytes = std::vector<uint8_t>;

	struct Report
	{
		int addedObjects = 0;
		int changedObjects = 0;
		int addedSounds = 0;
		int movedObjects = 0;                  /* Their bus isn't in the game, they play on SFX. */
		int keptObjects = 0;                   /* Another mod has changed them before, its version stays. */
		uint32_t keptId = 0;                   /* One of them, for the log. */
		std::string error;                     /* Not empty: nothing was added. */
	};

	struct Chunk
	{
		std::string tag;
		Bytes data;
	};

	struct Object
	{
		uint8_t type = 0;
		Bytes data;                            /* Starts with the ID. */
	};

	struct Bank
	{
		uint32_t version = 0;
		uint32_t id = 0;
		std::vector<Chunk> chunks;             /* Without the objects, their chunk is written anew. */
		std::vector<Object> objects;
		std::map<uint32_t, Object> gameObjects; /* The game's version of the objects that a mod has changed. */
		std::set<uint32_t> modIds;             /* Recordings and groups that a mod has added or changed. */
	};


private:
	static constexpr uint8_t TypeSound = 2;
	static constexpr uint8_t TypeAction = 3;
	static constexpr uint8_t TypeEvent = 4;
	static constexpr uint8_t TypeRandomContainer = 5;
	static constexpr uint8_t TypeSwitchContainer = 6;
	static constexpr uint8_t TypeMixer = 7;
	static constexpr uint8_t TypeBus = 8;
	static constexpr uint8_t TypeBlendContainer = 9;
	static constexpr uint8_t TypeAuxiliaryBus = 18;

	/* IDs of buses are hashes of their names (FNV-1). Every sound effect of the game ends up in "SFX". */
	static constexpr uint32_t SfxBusId = 393239870;

	static constexpr size_t RecordingEntrySize = 12;   /* DIDX: ID, offset, size. */
	static constexpr size_t SoundPluginOffset = 4;     /* A sound: ID, plugin, how it is read (1 byte), recording. */
	static constexpr size_t ActionTargetOffset = 6;    /* An action: ID, type (2 bytes), the object it is for. */
	static constexpr int DeepestContainer = 16;        /* Containers in containers. A broken bank could go on forever. */

	using ObjectMap = std::map<uint32_t, Object*>;     /* By ID. */

	/* One entry of the Init bank's lists: its ID and all of its bytes. */
	using Group = std::pair<uint32_t, Bytes>;

	struct Settings
	{
		Bytes header;
		std::vector<Group> stateGroups;
		std::vector<Group> switchGroups;
		std::vector<Group> parameters;
		Bytes rest;
	};

	static uint32_t ReadNumber(const Bytes& data, size_t offset);
	static void WriteNumber(Bytes& data, size_t offset, uint32_t value);
	static void AddNumber(Bytes& data, uint32_t value);
	static uint32_t GetId(const Object& object);

	static Chunk* FindChunk(Bank& bank, const char* tag);
	static const Chunk* FindChunk(const Bank& bank, const char* tag);
	static bool ReadObjects(const Bytes& data, std::vector<Object>& outObjects);
	static Bytes WriteObjects(const std::vector<Object>& objects);

	static bool ReadActions(const Object& event, std::vector<uint32_t>& outActions);
	static void WriteActions(Object& event, const std::vector<uint32_t>& actions);
	static size_t FindParents(const Object& object);
	static uint32_t GetParent(const Object& object);
	static void SetParent(Object& object, uint32_t parentId);
	static void ReplaceId(Object& object, uint32_t id, uint32_t newId);
	static bool ReadChildren(const Object& mixer, const ObjectMap& objects, size_t& outOffset, std::vector<uint32_t>& outChildren);
	static void AddChildren(Object& mixer, const Object& otherMixer, const ObjectMap& objects);
	static void SortObjects(std::vector<Object>& objects);

	static uint32_t FindOutermost(const ObjectMap& objects, uint32_t id, uint32_t parentId);
	static bool NestContainers(Bank& bank, std::vector<Object>& addonObjects, Report& report);

	static bool ReadGroups(const Bytes& data, size_t& offset, size_t headerSize, size_t entrySize, std::vector<Group>& outGroups);
	static bool ReadSettings(const Bytes& data, Settings& outSettings);
	static Bytes WriteSettings(const Settings& settings);
	static void AddGroups(Bank& bank, std::vector<Group>& groups, const std::vector<Group>& newGroups, Report& report);

	static bool AddSettings(Bank& bank, const Bank& addon, Report& report);
	static void ReplaceBuses(std::vector<Object>& addonObjects, const std::set<uint32_t>& busIds, Report& report);
	static bool AddObjects(Bank& bank, const Bank& addon, const std::set<uint32_t>& busIds, Report& report);
	static bool AddRecordings(Bank& bank, const Bank& addon, Report& report);
	static bool CheckObjects(const Bank& bank, const Bank& addon, const std::set<uint32_t>& busIds, Report& report);
	static void Keep(uint32_t id, Report& report);
	static bool IsInSwitch(const Bank& bank, const Object& object, int depth);


public:
	static bool Read(const Bytes& data, Bank& outBank, std::string& outError);
	static Bytes Write(const Bank& bank);

	/* The Init bank's buses. The game refuses a bank that names any other one. */
	static std::set<uint32_t> GetBusIds(const Bank& initBank);

	static std::set<uint32_t> GetEventIds(const Bank& bank);

	/* The events whose own sounds play for everybody. The others have all of theirs in switch containers, which can ask for an outfit. */
	static std::set<uint32_t> GetUnconditionalEventIds(const Bank& bank);

	/* Recordings that aren't in the bank: each is a file of its own, "<ID>.wem". */
	static std::set<uint32_t> GetStreamedIds(const Bank& bank);

	/* Adds all of the addon or, with an error in the report, nothing. An empty busIds: the buses aren't checked. */
	static bool Add(Bank& bank, const Bank& addon, const std::set<uint32_t>& busIds, Report& outReport);
};
