![DBDMementoMori](banner.png)

# DBDMementoMori

DBDMementoMori is an ASI mod for Dead by Daylight 6.7.2. It gives killers new Memento Mori animations and new sounds while the game runs. The mod does not replace game files.

## Features

- You can set one animation for the killer and for each survivor role.
- You can add your own sound bank and replace each audio event of the game with your own audio event.
- You can set animations and sounds for one killer or for one cosmetic.
- The mod works with the game's killers and with killers from mods.
- The mod reads the game's tables and Blueprints. You do not need to edit them.

## Install

| File | Folder |
|---|---|
| `DBDMementoMori.asi` | `DeadByDaylight\Binaries\ASI Mods` |
| Your `.ini` files | `DeadByDaylight\Content\MementoMoriAddons`. The mod reads every `.ini` file in this folder. |
| The pak file with your animations and sound banks | `DeadByDaylight\Content\Paks` |

At the first start, the mod creates `DeadByDaylight\Content\MementoMoriAddons\README.txt`. It also updates this file when the file is missing or has an old version.

## Configure the .ini files

Each `.ini` file in `DeadByDaylight\Content\MementoMoriAddons` has sections. Each section sets animations and sounds for one killer or one cosmetic.

```ini
# Animations for one cosmetic
[TR_Body009]
killer = /Game/MyMod/AM_MyMori
male   = /Game/MyMod/AM_M_MyMori
female = /Game/MyMod/AM_F_MyMori

# Animations for one killer, with all cosmetics
[Chuckles]
killer = /Game/MyMod/AM_OtherMori
male   = /Game/MyMod/AM_M_OtherMori
female = /Game/MyMod/AM_F_OtherMori
```

Lines that start with `#`, `;` or `//` are comments.

- Save the files as UTF-8.
- The mod ignores spaces and TABs around the lines and around `=`, `.` and `+`.
- The order of the lines in a section does not matter. For example, `tag = ...` can be before or after the animation lines.
- The parts of a key must be in this order: `<role>`, `.<row>`, `+<tag>`.

### Section names

| Section | Applies to |
|---|---|
| `[TR_Body009]` | The killer while the killer wears this cosmetic. The cosmetic can be a head, body or weapon item. |
| `[Chuckles]` | All cosmetics of the killer with `CharacterId` `Chuckles`. |
| `[268435456]` | The killer with `CharacterIndex` `268435456`. |

- `CharacterId` and `CharacterIndex` are columns in the game table `CharacterDescriptionDB`.
- Names such as `Trapper` do not work as section names.
- The mod ignores upper and lower case in section names.
- A cosmetic section has priority over the killer section.
- If the killer wears two cosmetics with sections, the section that is higher in the file wins.
- The other cosmetics of the killer keep the game's Memento Mori and the game's sounds.

### Animation lines

| Line | Animation for |
|---|---|
| `killer` | The killer |
| `male` | A male survivor |
| `female` | A female survivor |
| `victor` | Victor in the Twins' Memento Mori |

- If a line is missing, the game's animation stays for that role.
- If the section has only `male` or only `female`, both roles use that animation.
- The file must be an Animation Montage.
- The mod accepts these path formats:
  - `/Game/MyMod/AM_MyMori`
  - `/Game/MyMod/AM_MyMori.AM_MyMori`
  - `DeadByDaylight/Content/MyMod/AM_MyMori.uasset`
- The montage must use the same slot as the killer's own Memento Mori. If it does not, the killer stands still.
- A prop must come from the montage. For example, add an AnimNotify to the montage that spawns the prop.

### Tags

The game gives each player a set of tags. A tag is a text label, for example `Chuckles` for the Trapper. Each animation mapping also has a set of tags. The game selects the mapping that shares the most tags with the player.

The mod uses tags to select the new animation for the correct killer and cosmetic:

- The killer always has the tag `CharacterId` from the character table.
- A cosmetic usually has no tag. The mod creates the tag `MementoMori_<cosmetic ID>`. For example, `[TR_Body009]` uses `MementoMori_TR_Body009`.
- The mod adds this tag to the killer's tags while the killer wears that cosmetic. A hook on `DBDPlayer::GetAnimTags` does this. You do not need to do anything.

#### `tag = <name>`

Use this line only in a cosmetic section, when the game already gives this tag to the player. For example, a Blueprint can give this tag.

- The mod then uses that tag instead of its own `MementoMori_<cosmetic ID>` tag.
- If the game does not give this tag, the game does not select the new animation.
- Example: `tag = NaughtyBear` in `[TR_Body018]` tells the mod to use the tag `NaughtyBear` instead of `MementoMori_TR_Body018`.

#### `+<tag>` condition

Add `+<tag>` to a key to apply the line only while the player has this tag.

- Example: `male+AnimTag_BrotherAttached = /Game/MyMod/AM_VictorMori` applies only while Victor is attached to Charlotte.
- Use the exact tag name from the game data.

#### `<role>.<row>` row

Add `.<row>` to a key to change another animation row, not the Memento Mori row.

- For `killer`, the row is in the killer's own animation table.
- For `male` and `female`, the row is in the survivors' table `CamperAnimationMappings`.
- For `victor`, the row is in Victor's table `Slasher022_Twin_AnimMappings`.
- Example: `male.Attack_Slash_FullObstructed = /Game/MyMod/AM_Slash` changes the survivor row `Attack_Slash_FullObstructed`.
- You can use both parts: `male.HookCamper+AnimTag_BrotherAttached = /Game/MyMod/AM_Camper`.
- The full list of rows: [ANIMATION_ROWS.md](ANIMATION_ROWS.md).

Most mods do not need the `tag`, `+<tag>` and `.<row>` options.

### Example with a cosmetic tag

```ini
[TR_Body018]
tag = NaughtyBear
male.Attack_Slash_FullObstructed = /Game/MyMod/AM_Slash
female.Attack_Slash_FullObstructed = /Game/MyMod/AM_Slash
```

This section applies while the killer wears `TR_Body018`. It uses the existing tag `NaughtyBear`. It changes the survivor attack row `Attack_Slash_FullObstructed`.

## Sounds

You can use sounds and animations in the same section.

```ini
# Sounds for one cosmetic
[TR_Body009]
soundbank = /Game/MyMod/MySoundBank.bnk
AudioEvent_K01_GRUNT_Hurt         = AudioEvent_MyHurt
AudioEvent_K01_GRUNT_Satisfaction = AudioEvent_MyLaugh

# Sounds for one killer, with all cosmetics
[Chuckles]
soundbank = /Game/MyMod/MyOtherSoundBank.bnk
AudioEvent_K01_PWR_BearTrap_Snap = AudioEvent_MyTrapSnap
```

An audio event is the name that starts a sound in the game. When the game starts the audio event on the left side, the mod starts the audio event on the right side.

### `soundbank = <path>`

This line adds your sound bank to the killer's sound bank. The game loads them together. You can write several of these lines in a section.

| Your sound bank is in | Path |
|---|---|
| A pak | `/Game/MyMod/MySoundBank.bnk` or `DeadByDaylight/Content/MyMod/MySoundBank.bnk` |
| The folder `MementoMoriAddons` | `MySoundBank.bnk` or `MyMod/MySoundBank.bnk` |

This line alone does not replace a sound. Your audio events play only when one of these items starts them:

- An audio event line in a `.ini` file
- Your own animation (an `AkEvent` notify) or your own Blueprint

### `<audio event of the game> = <your audio event>`

- In a cosmetic section, the mod replaces the sound only while the killer wears this cosmetic.
- In a killer section, the mod replaces the sound with all cosmetics of this killer.
- A cosmetic section has priority over the killer section.
- The right side can be an audio event from your sound bank or an audio event of the game. For example: `AudioEvent_K01_PWR_BearTrap_Open = AudioEvent_K01_PWR_BearTrap_Snap`.
- Many sounds have one audio event to start and one to stop, for example `..._Start` and `..._Stop`. Write a line for each of them.
- If your audio event is not in the game, the game's sound plays. There is no silence.
- The full list of the game's audio events: [AUDIO_EVENTS.md](AUDIO_EVENTS.md).

### Make a sound bank

Use [Wwise](https://www.audiokinetic.com) **2021.1**. Sound banks from other versions do not work.

1. Import your sounds. Make an audio event for each sound, for example `AudioEvent_MyHurt`.
2. Give each audio event a new name. If the name is the same as in the game, your sound plays together with the game's sound, with every cosmetic. This does not apply to sounds in a Wwise Switch Container that selects the cosmetic.
3. Do not select **Stream** for the sounds. The sounds must be in the sound bank.
4. Make a sound bank, add the audio events, and generate it for Windows.

Your sounds use the volume setting for sound effects. For a different volume setting, give your bus the name of a game bus: `World`, `Menu`, `Killer`, `Survivor` or `Music`.

### Other sound banks

A section can also have the name of one of the game's sound banks, for example `[Global_Menu]` or `[KLR_37]`. Use it for a sound bank that does not belong to a killer in the character table. This section can only have `soundbank` lines.

If two mods change the same object of a sound bank, the first mod wins. The log reports this.

## Animation rows

The full list of animation rows is in [ANIMATION_ROWS.md](ANIMATION_ROWS.md).

- For `killer.<row>`, the row is in the killer's own animation table. A killer has only some of these rows.
- For `male.<row>` and `female.<row>`, the row is in `CamperAnimationMappings`.
- For `victor.<row>`, the row is in `Slasher022_Twin_AnimMappings`.
- If a row is missing, the mod logs `table "..." has no row "..."` and skips the line.

## Killer IDs

<details>
<summary>CharacterId and CharacterIndex of the game's killers</summary>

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
| Singularity | `K32` | `268435487` |
| Xenomorph | `K33` | `268435488` |
| Good Guy | `K34` | `268435489` |
| Unknown | `K35` | `268435490` |
| Lich | `K36` | `268435491` |
| Dark Lord | `K37` | `268435492` |
| Houndmaster | `K38` | `268435493` |
| Ghoul | `K39` | `268435494` |
| Animatronic | `K40` | `268435495` |
| Krasue | `K41` | `268435496` |
| First | `K42` | `268435497` |
| Slasher | `K43` | `268435498` |
| Judgment | `K44` | `268435499` |
| Art the Clown | `K45` | `268435500` |

</details>

## For mod makers

Put your sections in a `.ini` file with any name in this folder:

```
DeadByDaylight\Content\MementoMoriAddons\7001(MyMod).ini
```

- The mod reads every `.ini` file in this folder.
- The file has the format described above.
- Two files can have the same section. The mod uses the lines of both files. If both files have the same line, the first file in alphabetical order wins.
- You can install several mods together.

## Killers from a mod

Killers from mods work like the game's killers. They need these items:

| Where | What |
|---|---|
| The `CharacterDescriptionDB` table | A row with `CharacterIndex`, `CharacterId`, `Role` and `GamePawn` |
| The killer's Blueprint | `_characterIndex` with the same value. A copied Blueprint can still have the old value. The log reports this. |
| The montage player | `_playerSpecificMappingsTable`: a table with a `Kill` row |
| The sound banks | `KLR_<number>`, where the number is `CharacterIndex` - `268435455`. For a different name, see [Other sound banks](#other-sound-banks). |

## With friends

Each player's game selects the animations and sounds from its own files.

| The player has the mod, the pak and the section | The player sees |
|---|---|
| Yes | The new Memento Mori |
| No | The game's Memento Mori |

This is also correct for sounds. For the same Memento Mori and the same sounds, all players need the same files.

## Log

The mod writes to `DeadByDaylight\Binaries\Win64\Logs\DeadByDaylight.log`. Each line starts with `[DBDMementoMori]`.

```
[DBDMementoMori] Line 6 of 7001(MyMod).ini: section [TR_Body009]
[DBDMementoMori] Line 6 of 7001(MyMod).ini: [TR_Body009] is a cosmetic of "Chuckles" (268435456)
[DBDMementoMori] Line 6 of 7001(MyMod).ini: [TR_Body009] has a new Memento Mori (killer "/Game/MyMod/AM_MyMori.AM_MyMori", ...)
[DBDMementoMori] BP_Slasher_Character_01_C_2147470771 wears "TR_Body009", using the Memento Mori of line 6 of 7001(MyMod).ini
[DBDMementoMori] Line 10 of 7001(MyMod).ini: [TR_Body009] adds the soundbank "/Game/MyMod/MySoundBank.bnk" to "KLR_01"
[DBDMementoMori] Line 11 of 7001(MyMod).ini: [TR_Body009] replaces "AudioEvent_K01_GRUNT_Hurt" with "AudioEvent_MyHurt"
[DBDMementoMori] KLR_01: "/Game/MyMod/MySoundBank.bnk" adds 3 recordings and 12 objects
[DBDMementoMori] Line 11 of 7001(MyMod).ini: "AudioEvent_MyHurt" plays instead of "AudioEvent_K01_GRUNT_Hurt"
```

The last two lines are in the log after the game loads the killer's sound bank and after the sound plays for the first time.

The log names the file in the line number: `Line 6 of 7001(MyMod).ini`.

If a line has a mistake, the mod ignores only that line and names the line in the log.

| Message | Meaning |
|---|---|
| `isn't UTF-8 text` | The file has an encoding that is not UTF-8. Save the file as UTF-8. |
| `the game has no killer or cosmetic with this ID` | The section name is incorrect. |
| `it isn't a killer's cosmetic` | The cosmetic belongs to a survivor. |
| `the game has no such file` | The path is incorrect, or the pak is not loaded. |
| `it isn't an Animation Montage` | The file is not an Animation Montage. For example, it is an Animation Sequence. |
| `there is no such file in the folder MementoMoriAddons` | The sound bank is not in the folder, or the path does not start with `/Game/`. |
| `it isn't a sound bank`, `it is cut off or broken` | The file is not a complete `.bnk` file. |
| `it has bank version ..., the game needs 140` | The sound bank comes from a different version of Wwise. |
| `sound(s) of the soundbank "..." stay silent` | The sounds have the **Stream** setting. |
| `have a name of the game` | Your audio events have names of the game's audio events. See [Make a sound bank](#make-a-sound-bank). |
| `has no "soundbank =" line that brings it` | The section has an audio event line, but the `soundbank` line is missing. |
| `the soundbank of [...] can't be used` | The sound bank has a mistake. A different line of the log tells you which one. |
| `the soundbank of [...] has no audio event with this name` | The name on the right side is incorrect. |
| `the game has no audio event "...", is it spelled right?` | The name on the left side is not in [AUDIO_EVENTS.md](AUDIO_EVENTS.md). |
| `is a sound of another killer`, `is in the sound bank of another killer` | The game does not load this sound with this killer. |
| `isn't in a loaded sound bank` | The game has not loaded the sound bank with your audio event. The game's sound plays. |
| `the game refuses the sound bank with it` | The sound bank has an error. Generate it again. The other sounds play. |
| `has "_characterIndex" ... instead of ...` | See [Killers from a mod](#killers-from-a-mod). |

## Limits

- The game keeps the extra effects of the killer's own Memento Mori. For example, the Dredge's extra arms and the Cenobite's chains stay.
- The sound lines work for killers, not for the cosmetics of survivors. But a killer section can replace all sounds in the match, also the sounds of survivors.

## Credits

- By Karasu.
- [MinHook](https://github.com/TsudaKageyu/minhook) by Tsuda Kageyu.
- Licence: GPL-3.0. See `LICENSE.txt`. Whoever passes the mod on must also pass on its source.
