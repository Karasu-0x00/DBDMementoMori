# DBDMementoMori

An ASI mod for Dead by Daylight 6.7.2 that gives killers new Memento Mori animations. You write a few lines in a text file, the mod does the rest.

- **For a killer or for one outfit.** Everyone else keeps their own mori.
- **Other animations too:** hooking, picking up, grabbing and more.
- **Killers from mods work.** The mod reads the game's own character table.
- **No game file is replaced.** It all happens while the game runs.

**[Download](https://bhvr.cc/mods/dbdmementomori)** · **[Guide](https://docs.bhvr.cc)**, with a page that writes the lines for you

## Install

You need Dead by Daylight 6.7.2 with an ASI loader that reads `DeadByDaylight\Binaries\ASI Mods`.

1. Put `DBDMementoMori.asi` in `DeadByDaylight\Binaries\ASI Mods`.
2. Start the game up to the main menu, then close it.
3. The mod has made its file: `DeadByDaylight\Content\MementoMoriAddons.ini`.

## Your first mori

The Trapper kills like the Wraith. Both animations are in the game already, so you can try it right away. Put this at the end of `MementoMoriAddons.ini`:

```ini
[Chuckles]
killer = DeadByDaylight/Content/Characters/Slashers/Wraith/Montage/Interactions/AM_TW_Mori01
male   = DeadByDaylight/Content/Characters/Campers/Common/Animation/Male/Montage/AM_M_TW_Mori01
female = DeadByDaylight/Content/Characters/Campers/Common/Animation/Female/Montage/AM_F_TW_Mori01
```

Start the game and kill a survivor as the Trapper.

## The file

### Who gets it

| Section | Who |
|---|---|
| `[TR_Body009]` | a killer who wears this cosmetic (head, body or weapon) |
| `[Chuckles]` | a killer in any clothes, by `CharacterId` |
| `[268435456]` | the same killer, by `CharacterIndex` |

- Names from the menu, such as `Trapper`, don't work. All IDs are in the list below. Cosmetics are on the [guide's ID page](https://docs.bhvr.cc/dbdmementomori/find-an-id/).
- A cosmetic's section beats its killer's section. Of two worn cosmetics, the upper section wins.

<details>
<summary><b>The IDs of the game's killers</b></summary>

| Killer | CharacterId | CharacterIndex |
|---|---|---|
| Trapper | `Chuckles` | `268435456` |
| Wraith | `Bob` | `268435457` |
| Hillbilly | `HillBilly` | `268435458` |
| Nurse | `Nurse` | `268435459` |
| Hag | `Witch` | `268435460` |
| Shape | `Shape` | `268435461` |
| Doctor | `Killer07` | `268435462` |
| Huntress | `Bear` | `268435463` |
| Cannibal | `Cannibal` | `268435464` |
| Nightmare | `Nightmare` | `268435465` |
| Pig | `Pig` | `268435466` |
| Clown | `Clown` | `268435467` |
| Spirit | `Spirit` | `268435468` |
| Legion | `Legion` | `268435469` |
| Plague | `Plague` | `268435470` |
| Ghost Face | `Ghostface` | `268435471` |
| Demogorgon | `Demogorgon` | `268435472` |
| Oni | `Oni` | `268435473` |
| Deathslinger | `Gunslinger` | `268435474` |
| Executioner | `K20` | `268435475` |
| Blight | `K21` | `268435476` |
| Twins | `K22` | `268435477` |
| Trickster | `K23` | `268435478` |
| Nemesis | `K24` | `268435479` |
| Cenobite | `K25` | `268435480` |
| Artist | `K26` | `268435481` |
| Onryo | `K27` | `268435482` |
| Dredge | `K28` | `268435483` |
| Mastermind | `K29` | `268435484` |
| Knight | `K30` | `268435485` |
| Skull Merchant | `K31` | `268435486` |

</details>

### Which animation

| Line | Animation of |
|---|---|
| `killer` | the killer |
| `male`, `female` | the survivor. With only one of the two, both use it |
| `victor` | Victor, in the Twins' mori |

- A line you leave out keeps the game's own animation.
- The file has to be an **Animation Montage**, with the same slot as the killer's own mori.
- Write the path as FModel shows it, or as Unreal does: `/Game/MyMod/AM_MyMori`.
- Your own animations go into a pak in `DeadByDaylight\Content\Paks`.

### Other animations than the mori

Add the name of a table row after a dot:

```ini
[Chuckles]
killer.HookCamper = /Game/MyMod/AM_MyHook
male.HookCamper   = /Game/MyMod/AM_M_MyHook
female.HookCamper = /Game/MyMod/AM_F_MyHook
```

| Line | The row is in |
|---|---|
| `killer.<row>` | the killer's own table, such as `Slasher001_AnimMappings` |
| `male.<row>`, `female.<row>` | `CamperAnimationMappings` |
| `victor.<row>` | `Slasher022_Twin_AnimMappings` |

It works for what a killer and a survivor do together. Don't count on it for what a survivor does alone, such as a vault. Animations without a row, such as walking, can't be changed.

<details>
<summary><b>Two lines for special cases</b></summary>

| Line | Does |
|---|---|
| `male+AnimTag_BrotherAttached = ...` | only while the killer has this tag, here: Victor sits on Charlotte's back |
| `tag = AnimTag_MyOutfit` | for a cosmetic with a Blueprint of its own that already gives this tag. The mod then uses it instead of its own one |

</details>

## With friends

Every player's game picks the animations by itself. For the same mori on every screen, everyone needs the mod, the same lines, and the pak if the animations are your own. A player without them sees the game's own mori.

## It doesn't work?

Open `DeadByDaylight\Binaries\Win64\Logs\DeadByDaylight.log` and search for `[DBDMementoMori]`. A mistake is named with its line, and only that line is ignored.

| Message | Means |
|---|---|
| `the game has no killer or cosmetic with this ID` | the section is misspelled |
| `it isn't a killer's cosmetic` | the cosmetic belongs to a survivor |
| `the game has no such file` | wrong path, or the pak isn't loaded |
| `it isn't an Animation Montage` | the file is something else, such as an Animation Sequence |
| `table "..." has no row "..."` | the name after the dot is misspelled, or this killer doesn't have it |
| `has "_characterIndex" ... instead of ...` | see [Killers from a mod](#killers-from-a-mod) |

## For mod makers

### Bring your own file

Don't ship a `MementoMoriAddons.ini`, it would replace the player's own. Name your file like your pak and put it in this folder:

```
DeadByDaylight\Content\MementoMoriAddons\7001(MyMod).ini
```

The mod reads every `.ini` in there, so several mods work side by side. If the player's own file has the same section, the player's wins.

### Killers from a mod

They work like the game's, if they have what every killer has:

| Where | What |
|---|---|
| a `CharacterDescriptionDB` table | a row with `CharacterIndex`, `CharacterId`, `Role` and `GamePawn` |
| the killer's Blueprint | `_characterIndex` with the same number. A copied Blueprint still has the old one |
| its montage player | `_playerSpecificMappingsTable`: a table with a `Kill` row |

### Limits

- Props have to come from the montage, for example from a notify that spawns them.
- What a killer's own mori adds beside these animations stays: the Dredge's extra arms, the Cenobite's chains.

## Build

| System | How |
|---|---|
| Windows | open `DBDMementoMori.sln` in Visual Studio, choose `Release` and `x64` |
| Linux | install clang and lld, run `xwin --accept-license splat --output ~/.xwin` once, then `./build.sh` |

Everything else it needs comes with the source. How the code works: [AGENT.md](AGENT.md).

## Credits and licence

- By Karasu. Structure, `Utilities` and `GameThread` come from [Cranch-fur](https://github.com/Cranch-fur)'s [DBDSpecialEvent](https://github.com/Cranch-fur/DBDSpecialEvent) and [DBDAssetRegistry](https://github.com/Cranch-fur/DBDAssetRegistry).
- [MinHook](https://github.com/TsudaKageyu/minhook) by Tsuda Kageyu. The game SDK is made with [Dumper-7](https://github.com/Encryqed/Dumper-7).
- **GPL-3.0**, see [LICENSE.txt](LICENSE.txt). If you pass the mod on, pass on its source too.

A fan project, not connected to Behaviour Interactive.
