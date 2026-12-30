# DBDMementoMori for AI agents

What the mod does and its config files: `README.md`. This file: how the code works, and its rules.

## Files

| File | Holds |
|---|---|
| `DBDMementoMori/main.cpp` | entry point, starts a worker thread |
| `DBDMementoMori/MementoMoriAddons.h`, `.cpp` | the config files, the killer of each section, the animations |
| `DBDMementoMori/SoundBanks.h`, `.cpp` | `soundbank =`: puts the mods' sound banks into the game's while it loads them |
| `DBDMementoMori/SoundBankMerger.h`, `.cpp` | puts one bank into another. No Windows and no game in it, so it can be tested on Linux |
| `DBDMementoMori/AudioEvents.h`, `.cpp` | `AudioEvent_X = AudioEvent_Y`: plays another audio event |
| `DBDMementoMori/AudioEventList.h` | the names of the game's audio events. They come from the game's `SoundbanksInfo.xml` |
| `DBDMementoMori/Readme.h`, `.cpp` | the `README.txt` next to the config files |
| `DBDMementoMori/GameApi.h`, `.cpp` | the game's version, memory and files, `InstallHook`, what a player wears |
| `DBDMementoMori/Log.h`, `.cpp`, `Text.h`, `.cpp` | log lines, text conversion |
| `DBDMementoMori/GameThread.h`, `.cpp` | runs a callback on the game thread, from a `ProcessEvent` hook |
| `DBDMementoMori/Utilities.h`, `.cpp` | Cranch-fur's helpers, unchanged |
| `ANIMATION_ROWS.md`, `AUDIO_EVENTS.md` | the lists that the README links to |
| `DBDMementoMori/ProcessEventHook.h` | the `ProcessEvent` hook: takes a lock and repairs itself, so other mods can't cut it out |
| `CppSDK` | the 6.7.2 game SDK, made with Dumper-7. Don't edit |
| `MinHook` | the library for Visual Studio, its source for Linux |
| `build.sh` | the Linux build |

## Code rules

| Rule | |
|---|---|
| Declarations | every function, variable and type is declared in the `.h` |
| Includes | all in the `.h`. A `.cpp` includes only its own header |
| Spacing | 6 lines between the includes and the code |
| Classes | static members only, `private:` first, then `public:` |
| Names | `PascalCase` functions and constants, `camelCase` variables, `outX`, `isX`, `hasX`, `HookX` with `originalX` |
| Tests | `== false`, not `!` |
| Comments | `/* A sentence that says why. */`, never `//` |
| Log | `Log::Write("...")`, values in quotes, `Line %s:` for a config file (`6 of MyPack.ini`) |

Not allowed in a `.cpp`: anonymous namespaces, static locals, file-level variables.

**No list of killers in the code.** IDs, tables and tags come from the game's data. That is what makes killers from a mod work. Only Victor's table is named (`victorTablePath`): he isn't a killer in the character table. The list of IDs in `README.txt` is only for the user.

## How it works

1. `ReadConfig` runs at once, because the game loads its first sound banks right at the start. It finds `Content`, makes `README.txt` (`Readme::Ensure`), and reads every `MementoMoriAddons/*.ini`. Mistakes are logged with their line. `SoundBanks::Install` then hooks the loading of sound banks.
2. `Init` waits for the game to be initialized. Before that the game isn't recording `printf`, so `Log` keeps the lines until `Log::Start`.
3. `SoundBanks::CheckFiles` reads every sound bank of the config files: does it exist, is it one, which audio events does it have.
4. `FindSoundBankSections` marks sections such as `[Global_Menu]`. They have no killer, only `soundbank =` lines.
5. `GameThread` runs `Update` every 500 ms until the game has loaded its characters and cosmetics. The work is then done once.
6. `ResolveSection` finds the killer: `CharacterId`, then `CharacterIndex`, then the cosmetic's `AssociatedCharacter`.
7. `ResolveSoundBanks` tells `SoundBanks` which of the game's banks gets the section's: `KLR_<CharacterIndex - 268435455>`. `ResolveSoundLines` checks the audio event lines and hands them to `AudioEvents`. No killer's bank is loaded before that: the first one comes with the menu.
8. `ResolveKillerTable` loads the killer's Blueprint (`GamePawn`) and reads `_montagePlayer->_playerSpecificMappingsTable` of its defaults.
9. `ApplyEntry` checks each montage, then adds the new mappings to the rows: in the killer's table, in the survivors' (`CamperAnimationMappings`) and in Victor's. A line without a row name is for the `Kill` rows.
10. For cosmetics, `InstallTagHook` hooks `DBDPlayer::GetAnimTags`. The hook adds `MementoMori_<cosmetic ID>` to the tags while the killer wears that cosmetic. Sections with `tag =` don't need it.

A `Content/MementoMoriAddons.ini` of the first version is still read (`ReadOldConfigFile`), before the others. The mod doesn't make it anymore, and the README doesn't name it.

### How the game picks a montage

A row is a list of mappings, a mapping is a montage with tags. The game picks the one that

1. shares the most tags with the player,
2. of several: has the fewest other tags,
3. of several: comes first.

`FindBestMapping` does the same. Checked with `DBDPlayer::GetMontage` for all killers and 22 rows: no difference.

| Player | Tags |
|---|---|
| killer | `CharacterId`, `AnimTag_FPV` in first person, extra ones such as `AnimTag_K28AB` |
| survivor's row | the killer's tag, `AnimTag_Male` or `AnimTag_Female`, the killer's extra ones |

- So each new montage goes in once with the plain tags, and once for each set of tags the game's own mappings have (`CreateTagSets`). Without that it would lose to them, for example on the Dredge.
- Most of the game's mappings don't name the killer: a killer's own table has `()` and `(AnimTag_FPV)`, the survivors' `HookCamper` has `(AnimTag_Male)`. A new mapping with the killer's tag would beat them for **every** outfit. So `CreateMappings` also adds the game's own choice, with the killer's tag and without the cosmetic's.
- It can also beat them for **other killers**, where the game's own mapping shares as little with them: `Attack_Slash_Hitting` has `(AnimTag_Male, AnimTag_Female)`, and so `(Chuckles, AnimTag_Male)` wins for the Wraith too. `KeepOtherPlayers` works out what every other killer, and a survivor without a killer, would get from the new row. Whoever would get something else keeps the game's choice, by name.
- The killers it checks are all of the character table's (`killerTags`), so a mod's killers are in it.
- A mapping of ours names one killer only, also where the game's names several (`Witch`, `K28`, `K31` share one).
- The game's choices go to the end of the row. At the front they would win ties for other killers.
- The killer's tag comes from `_characterIndex` of the Blueprint, looked up in the character table.
- The Cenobite uses the rows `Kill_Male` and `Kill_Female` instead of `Kill`.
- Entries are applied from the last to the first, because each one's new montages go to the front.

### Audio events

- Wwise knows an audio event by the FNV-1 hash of its name in lower case (`AudioEvents::GetId`).
- Every way to start a sound ends in one `AK::SoundEngine::PostEvent`. `HookPostEvent` swaps the ID there.
- It looks for the section's killer among all `ADBDBasePlayer` of the world: players in a match and the characters of the menu. `GetCurrentCustomizationItems` tells what they wear. The answer is kept for 50 ms.
- It doesn't look at who plays the sound: bear traps and other props are actors of their own. A match has one killer, so this is safe.
- On another thread than the game's it uses the last answer.
- `PostEvent` returns 0 if no loaded bank has the audio event. The hook then plays the game's own.
- `HookExecuteActionOnEvent`: the game can stop a sound by its audio event. The new one is stopped with it.
- The warning that an event of a mod's bank "has a name of the game" is only for sounds that play for everybody. Sounds in a switch container can ask for the outfit (`GetUnconditionalEventIds`).
- Order: a cosmetic's line before a killer's, then the order of the files and lines (`AudioEvents::Add`).

### Sound banks

1. The hooks are on both `AK::SoundEngine::LoadBank` that take a name (one waits, one calls back).
2. The game asks for a bank that has additions: `CreateBank` reads the game's bank through the game's own file system, so also from a mod's pak that replaces it. It adds the mods' banks and hands the result to `LoadBankMemoryCopy`. Wwise makes its own copy, ours is freed.
3. It is made anew at every load: 5 to 85 ms. Keeping them all would take hundreds of megabytes.

### If the game refuses the result

Wwise takes a whole bank or nothing, and doesn't say why. `CreateNextBank` tries it without one addon at a time, the last one first. Whoever is missing when it works gets the blame and stays out (`isRefused`). If nothing helps, the game's own bank is loaded. With the call that calls back, this goes on in `OnBankLoaded`, on Wwise's thread.

### Merging

| Part of a bank | Rule |
|---|---|
| object with a new ID | added |
| object the game has too | the first mod's version |
| event | the actions of all mods and the game's |
| mixer (type 7) | the first mod's version, with the children of all |
| container around a sound of the game | nested, see below |
| action that plays such a sound | the last mod's: it plays the outermost container |
| recording | added at the end of `DATA`, the index stays sorted by ID |
| groups and parameters (`STMG`, only in `Init`) | the first mod's version |
| a bus that `Init.bnk` doesn't have | becomes `SFX`. A new Wwise project has `Master Audio Bus`, the game doesn't |
| the addon's own bank ID | ignored: the section says where it goes |

**Nesting.** An outfit's own sound for an event of the game is a switch container around the game's sound: "outfit A plays this, everybody else the game's". An object can only be in one container. So for a second mod:

```
first mod     mixer > container A > the game's sound
second mod    mixer > container B > the game's sound
together      mixer > container B > container A > the game's sound
```

`NestContainers` does it. It needs the game's version of every changed object (`Bank::gameObjects`). If two sounds of one container are in different containers of the other mod, it refuses the second mod.

**Order.** The game looks for an object's children while it reads the object, so `SortObjects` puts children first. Otherwise nothing moves.

**Checks** (`CheckObjects`): an event's actions, an object's parent and bus exist. These are the mistakes that can be named. All others end in "the game refuses".

### Memory

- Row buffers belong to the game's allocator. `InsertMappings` makes a new one with the game's `FMemory::Realloc`.
- The old buffer stays allocated on purpose: the game may still be reading it.
- Tables and montages get the `RootSet` flag. Without it garbage collection would unload them, with our changes.

## Offsets

All for the executable with timestamp `0x6421DFAC`. `IsSupportedGameVersion` stops the mod on any other.

| Constant | Value | How to find it |
|---|---|---|
| `GameApi::FMemoryReallocRva` | `0x528FA20` | called by every `TArray` that grows: `(pointer, size, alignment)` |
| `GameApi::FMemoryFreeRva` | `0x5280AC0` | called by every array destructor with one pointer |
| `GameApi::LoadFileToArrayRva` | `0x5350AE0` | `FFileHelper::LoadFileToArray(array, path, flags)` |
| `GameApi::FileExistsRva` | `0x5346120` | `FPaths::FileExists(string)` |
| `LoadBankByNameRva`, `...Async...` | `0x7C2FA90`, `0x7C2FB90` | `AK::SoundEngine::LoadBank(name, &id)`, `(name, callback, cookie, &id)` |
| `LoadBankMemoryCopyRva`, `...Async...` | `0x7C2FC70`, `0x7C2FD70` | the same with `(data, size, ...)`. `0x7C2FE70` and `0x7C2FF70` are `LoadBankMemoryView`: there the memory has to stay |
| `PostEventRva` | `0x7C30690` | the `PostEvent` that all others call: `(event, object, flags, callback, cookie, parameters, playing ID)` |
| `ExecuteActionOnEventRva` | `0x7C2DF70` | `(event, action, object, fade, curve, playing ID)`, called by the ones with a name |
| `AnimTagsInterfaceOffset` | `0x0570` | the interface in `ADBDPlayer`. The native `execGetAnimTags` adds it to `this` |
| `AnimTagsVtableSlot` | `2` | the slot the same function calls |
| everything else | | from `CppSDK`. The names of the `AK::` functions are in the `.pdb` that comes with the game |

Paths for the game start with `../../../DeadByDaylight/Content/` (`GameApi::contentPath`).

## Test

A task is finished when a mori was played in a match and the log is clean. Look at the montage of the killer **and** of the survivor.

| Case | Expected |
|---|---|
| a cosmetic's section, worn | its montages on both |
| the same, another outfit worn, **no** section for the killer | the game's montages on both |
| two files with the same section | the lines of both. If both have the same line, the first file in alphabetical order wins |
| the same section two times in one file | the second one is ignored with its lines, the log names it |
| the Twins, Victor on her back and not | the right one of the two, Victor plays along |
| a killer's section, other clothes | the killer's montages |
| a killer's section with `male.<row>`, another killer | the game's montages |
| a killer with extra tags (`K28`) | the new montages |
| a section with only `killer` | the survivor keeps the game's |
| a mistake in the file | named with its line, the rest works |
| a killer from a mod | works by `CharacterId` and by `CharacterIndex` |

| a file that isn't UTF-8 | skipped, named in the log |

**Sounds:**

| Case | Expected |
|---|---|
| a cosmetic's audio event, worn, taken off, worn again | new, the game's, new |
| the same audio event in the killer's section | the cosmetic's while it is worn, else the killer's |
| an audio event of the game on the right side | it plays |
| the game stops the sound | the new one stops. Only in a match, where `AkAudioEvent` assets are loaded: replace a sound with a loop (`AudioEvent_Blood_ChainSaw_Loop_Play`), then `AkGameplayStatics.PostEvent` and `ExecuteActionOnEvent`, and look for the `X` line in `DBDAudioLog.log` |
| a bank the game refuses | the other mods' sounds and the killer's own play |

`GetMontage` of a player tells what the game would pick, without playing it. The player's own tags are added to the ones you pass.

## Docs

- `README.md`, `ANIMATION_ROWS.md`, `AUDIO_EVENTS.md` and `README.txt` are in ASD-STE100 style.
- `README.txt` is made from `Readme.h` and `AudioEventList.h`. It is written when it is missing or when its first line isn't `versionLine`. A new text reaches players who have the old file only with a new number there.
- `ANIMATION_ROWS.md` has the same rows as `Readme.h`. Some names are misspelled in the game (`KickPumkin_In`, `Locker_Inteerupt`): keep them.
- `Credits` in the README names Karasu, MinHook and the GPL-3.0.

