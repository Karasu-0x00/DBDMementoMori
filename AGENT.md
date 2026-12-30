# DBDMementoMori for AI agents

What the mod does and its config file: `README.md`. This file: how the code works, and its rules.

## Files

| File | Holds |
|---|---|
| `DBDMementoMori/main.cpp` | entry point, starts a worker thread |
| `DBDMementoMori/MementoMoriAddons.h`, `.cpp` | the whole feature |
| `DBDMementoMori/GameThread.h`, `.cpp` | runs a callback on the game thread, from a `ProcessEvent` hook |
| `DBDMementoMori/Utilities.h`, `.cpp` | Cranch-fur's helpers, unchanged |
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
| Comments | `/* A sentence that says why. */` |
| Log | `printf("[DBDMementoMori] ...\n")`, values in quotes, `Line %s:` for a config file (`6`, or `6 of MyPack.ini`), `fflush(stdout)` at the end of a block |

Not allowed in a `.cpp`: anonymous namespaces, static locals, file-level variables.

**No list of killers in the code.** IDs, tables and tags come from the game's data. That is what makes killers from a mod work. Only Victor's table is named (`victorTablePath`): he isn't a killer in the character table.

## How it works

1. `Init` waits for the game to be initialized. Before that the game isn't recording `printf` yet, and the lines would be lost.
2. It finds `Content`, creates or reads `MementoMoriAddons.ini`, then reads every `MementoMoriAddons/*.ini` (`ReadPackConfigFiles`). Mistakes are logged with their line.
3. `GameThread` runs `Update` every 500 ms until the game has loaded its characters and cosmetics. The work is then done once.
4. `ResolveSection` finds the killer: `CharacterId`, then `CharacterIndex`, then the cosmetic's `AssociatedCharacter`.
5. `ResolveKillerTable` loads the killer's Blueprint (`GamePawn`) and reads `_montagePlayer->_playerSpecificMappingsTable` of its defaults.
6. `ApplyEntry` checks each montage, then adds the new mappings to the rows: in the killer's table, in the survivors' (`CamperAnimationMappings`) and in Victor's. A line without a row name is for the `Kill` rows.
7. For cosmetics, `InstallTagHook` hooks `DBDPlayer::GetAnimTags`. The hook adds `MementoMori_<cosmetic ID>` to the tags while the killer wears that cosmetic. Sections with `tag =` don't need it.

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

### Memory

- Row buffers belong to the game's allocator. `InsertMappings` makes a new one with the game's `FMemory::Realloc`.
- The old buffer stays allocated on purpose: the game may still be reading it.
- Tables and montages get the `RootSet` flag. Without it garbage collection would unload them, with our changes.

## Offsets

All for the executable with timestamp `0x6421DFAC`. `IsSupportedGameVersion` stops the mod on any other.

| Constant | Value | How to find it |
|---|---|---|
| `FMemoryReallocRva` | `0x528FA20` | called by every `TArray` that grows: `(pointer, size, alignment)` |
| `FMemoryFreeRva` | `0x5280AC0` | called by every array destructor with one pointer |
| `AnimTagsInterfaceOffset` | `0x0570` | the interface in `ADBDPlayer`. The native `execGetAnimTags` adds it to `this` |
| `AnimTagsVtableSlot` | `2` | the slot the same function calls |
| everything else | | from `CppSDK` |

## Test

A task is finished when a mori was played in a match and the log is clean. Look at the montage of the killer **and** of the survivor.

| Case | Expected |
|---|---|
| a cosmetic's section, worn | its montages on both |
| the same, another outfit worn, **no** section for the killer | the game's montages on both |
| the player's file and a pack's file with the same section | the player's |
| the Twins, Victor on her back and not | the right one of the two, Victor plays along |
| a killer's section, other clothes | the killer's montages |
| a killer's section with `male.<row>`, another killer | the game's montages |
| a killer with extra tags (`K28`) | the new montages |
| a section with only `killer` | the survivor keeps the game's |
| a mistake in the file | named with its line, the rest works |
| a killer from a mod | works by `CharacterId` and by `CharacterIndex` |

`GetMontage` of a player tells what the game would pick, without playing it. The player's own tags are added to the ones you pass.

