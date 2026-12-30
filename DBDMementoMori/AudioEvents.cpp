#include "AudioEvents.h"






void AudioEvents::ReadGameEvents()
{
	std::wstring bankName;
	for (const std::string line : AudioEventList::lines)
	{
		if (line[0] == '[')
			bankName = Text::Utf8ToWide(line.substr(1, line.find(']') - 1));
		else
			gameEvents[GetId(line)] = { line, bankName };
	}
}

/* The same for the player's own killer and for one that another player plays: everyone hears the same. */
void AudioEvents::FindShownKillers()
{
	std::vector<Killer> killers;
	if (SDK::UWorld* world = SDK::UWorld::GetWorld())
	{
		SDK::TArray<SDK::AActor*> actors;
		SDK::UGameplayStatics::GetAllActorsOfClass(world, SDK::ADBDBasePlayer::StaticClass(), &actors);

		const GameApi::RawArray<SDK::AActor*>& players = reinterpret_cast<const GameApi::RawArray<SDK::AActor*>&>(actors);
		for (int32_t index = 0; index < players.count; index++)
		{
			SDK::ADBDBasePlayer* player = static_cast<SDK::ADBDBasePlayer*>(players.data[index]);
			killers.push_back({ player->_characterIndex, GameApi::GetWornCosmetics(player) });
		}

		if (players.data != nullptr)
			GameApi::FreeMemory(players.data);
	}

	const std::lock_guard<std::mutex> lock(killerMutex);
	shownKillers = std::move(killers);
}

/* Asking the game may play a sound on its way, which would ask again. */
void AudioEvents::UpdateShownKillers()
{
	if (isCheckingKillers || GetTickCount64() < nextCheckTick)
		return;

	isCheckingKillers = true;
	__try
	{
		FindShownKillers();
		nextCheckTick = GetTickCount64() + killerCheckMs;
	}
	__except (EXCEPTION_EXECUTE_HANDLER)
	{
		nextCheckTick = GetTickCount64() + retryMs;
		Log::Write("Exception 0x%08lX while looking for the killer, trying again in 5 seconds", GetExceptionCode());
	}
	isCheckingKillers = false;
}

AudioEvents::Override* AudioEvents::FindOverride(uint32_t eventId)
{
	const auto eventOverrides = overrides.find(eventId);
	if (eventOverrides == overrides.end())
		return nullptr;

	if (GameThread::IsCurrentThread())
		UpdateShownKillers();

	const std::lock_guard<std::mutex> lock(killerMutex);
	for (Override& eventOverride : eventOverrides->second)
	{
		for (const Killer& killer : shownKillers)
		{
			if (killer.characterIndex != eventOverride.characterIndex)
				continue;

			if (eventOverride.isCosmetic == false || std::find(killer.cosmetics.begin(), killer.cosmetics.end(), eventOverride.cosmeticName) != killer.cosmetics.end())
				return &eventOverride;
		}
	}

	return nullptr;
}

uint32_t __fastcall AudioEvents::HookPostEvent(uint32_t eventId, uint64_t objectId, uint32_t flags, void* callback, void* cookie, void* parameters, uint32_t playingId)
{
	Override* eventOverride = FindOverride(eventId);
	if (eventOverride == nullptr)
		return originalPostEvent(eventId, objectId, flags, callback, cookie, parameters, playingId);

	/* Wwise returns 0 if none of the loaded sound banks has the audio event. The game's own sound is better than none. */
	const uint32_t newPlayingId = originalPostEvent(eventOverride->newId, objectId, flags, callback, cookie, parameters, playingId);
	if (newPlayingId == 0)
	{
		if (InterlockedExchange(&eventOverride->isMissingLogged, 1) == 0)
			Log::Write("Line %s: \"%s\" isn't in a loaded sound bank, \"%s\" plays", eventOverride->line.c_str(), eventOverride->newName.c_str(), eventOverride->name.c_str());

		return originalPostEvent(eventId, objectId, flags, callback, cookie, parameters, playingId);
	}

	if (InterlockedExchange(&eventOverride->isLogged, 1) == 0)
		Log::Write("Line %s: \"%s\" plays instead of \"%s\"", eventOverride->line.c_str(), eventOverride->newName.c_str(), eventOverride->name.c_str());

	return newPlayingId;
}

/* The game stops, pauses or resumes a sound by its audio event. The new one is playing under another ID. Wwise ignores the ones that aren't playing. */
int __fastcall AudioEvents::HookExecuteActionOnEvent(uint32_t eventId, int action, uint64_t objectId, int fadeMs, int curve, uint32_t playingId)
{
	const auto eventOverrides = overrides.find(eventId);
	if (eventOverrides != overrides.end())
	{
		for (const Override& eventOverride : eventOverrides->second)
			originalExecuteActionOnEvent(eventOverride.newId, action, objectId, fadeMs, curve, playingId);
	}

	return originalExecuteActionOnEvent(eventId, action, objectId, fadeMs, curve, playingId);
}




uint32_t AudioEvents::GetId(const std::string& name)
{
	uint32_t id = 2166136261u;
	for (char character : name)
	{
		const char lowerCharacter = character >= 'A' && character <= 'Z' ? static_cast<char>(character + 32) : character;
		id = (id * 16777619u) ^ static_cast<uint8_t>(lowerCharacter);
	}

	return id;
}

const AudioEvents::GameEvent* AudioEvents::FindGameEvent(uint32_t eventId)
{
	if (gameEvents.empty())
		ReadGameEvents();

	const auto gameEvent = gameEvents.find(eventId);
	return gameEvent == gameEvents.end() ? nullptr : &gameEvent->second;
}

void AudioEvents::Add(const Override& newOverride)
{
	std::vector<Override>& eventOverrides = overrides[GetId(newOverride.name)];
	const auto position = std::find_if(eventOverrides.begin(), eventOverrides.end(), [&newOverride](const Override& other) { return newOverride.isCosmetic && other.isCosmetic == false; });
	eventOverrides.insert(position, newOverride);
}

void AudioEvents::Install()
{
	if (overrides.empty())
		return;

	if (GameApi::InstallHook(GameApi::GetFunction<void*>(PostEventRva), reinterpret_cast<void*>(&HookPostEvent), reinterpret_cast<void**>(&originalPostEvent)) == false ||
		GameApi::InstallHook(GameApi::GetFunction<void*>(ExecuteActionOnEventRva), reinterpret_cast<void*>(&HookExecuteActionOnEvent), reinterpret_cast<void**>(&originalExecuteActionOnEvent)) == false)
	{
		Log::Write("Couldn't hook the sounds of the game, killers may keep the game's sounds");
		return;
	}

	Log::Write("Hooked the sounds of the game, %zu audio event(s) can be replaced", overrides.size());
}
