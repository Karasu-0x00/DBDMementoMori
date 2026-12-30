#pragma once
#include "AudioEventList.h"
#include "GameApi.h"
#include "GameThread.h"
#include "Log.h"
#include "Text.h"

#include <algorithm>
#include <cstdint>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>






/*
	Plays another audio event instead of the game's, for one killer or for one cosmetic.

	Whatever starts a sound (an animation, a Blueprint, the game's code) ends up in one function of Wwise, with the ID of
	the audio event. A hook there looks whether the killer of a config section is in the match or in the menu, and wears the
	cosmetic of the section. If so, Wwise gets the ID of the new audio event.

	It doesn't matter who plays the sound: a bear trap is an actor of its own, but it belongs to the killer.
*/
class AudioEvents
{
public:
	/* One "AudioEvent_X = AudioEvent_Y" line of a section whose killer is known. */
	struct Override
	{
		std::string line;                      /* For the log: "6 of MyMod.ini". */
		std::string name;
		std::string newName;
		uint32_t newId = 0;
		int32_t characterIndex = 0;
		bool isCosmetic = false;               /* Only while the killer wears this. */
		SDK::FName cosmeticName;
		volatile LONG isLogged = 0;            /* Each message once: some sounds play many times a second. */
		volatile LONG isMissingLogged = 0;
	};

	/* One of the game's own. */
	struct GameEvent
	{
		std::string name;
		std::wstring bankName;
	};


private:
	/* DBD 6.7.2 values, verified against the game executable. Every other PostEvent and ExecuteActionOnEvent of AK::SoundEngine calls these. */
	static constexpr uintptr_t PostEventRva = 0x7C30690;
	static constexpr uintptr_t ExecuteActionOnEventRva = 0x7C2DF70;

	static constexpr ULONGLONG killerCheckMs = 50;
	static constexpr ULONGLONG retryMs = 5000;

	using PostEvent_t = uint32_t(__fastcall*)(uint32_t eventId, uint64_t objectId, uint32_t flags, void* callback, void* cookie, void* parameters, uint32_t playingId);
	using ExecuteActionOnEvent_t = int(__fastcall*)(uint32_t eventId, int action, uint64_t objectId, int fadeMs, int curve, uint32_t playingId);

	/* A killer that the player can see or hear: in the match, in the lobby or in the menu. */
	struct Killer
	{
		int32_t characterIndex = 0;
		std::vector<SDK::FName> cosmetics;
	};

	/* By the ID of the game's audio event. The best one first. It doesn't change anymore once the hooks are in. */
	static inline std::unordered_map<uint32_t, std::vector<Override>> overrides;
	static inline std::unordered_map<uint32_t, GameEvent> gameEvents;      /* By ID. */

	static inline std::vector<Killer> shownKillers;
	static inline std::mutex killerMutex;      /* Some sounds start on another thread. */
	static inline ULONGLONG nextCheckTick = 0;
	static inline bool isCheckingKillers = false;

	static inline PostEvent_t originalPostEvent = nullptr;
	static inline ExecuteActionOnEvent_t originalExecuteActionOnEvent = nullptr;

	static void ReadGameEvents();
	static void FindShownKillers();
	static void UpdateShownKillers();
	static Override* FindOverride(uint32_t eventId);
	static uint32_t __fastcall HookPostEvent(uint32_t eventId, uint64_t objectId, uint32_t flags, void* callback, void* cookie, void* parameters, uint32_t playingId);
	static int __fastcall HookExecuteActionOnEvent(uint32_t eventId, int action, uint64_t objectId, int fadeMs, int curve, uint32_t playingId);


public:
	/* Wwise knows an audio event by the hash of its name (FNV-1). Upper and lower case are the same. */
	static uint32_t GetId(const std::string& name);

	/* nullptr if it isn't in the game's list. */
	static const GameEvent* FindGameEvent(uint32_t eventId);

	/* Of two lines for the same audio event the first one wins, but a cosmetic's goes before a killer's. */
	static void Add(const Override& newOverride);

	/* Once, after the last Add. */
	static void Install();
};
