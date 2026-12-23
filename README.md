# Oblivion Quest Markers (Game Pass port)

An unofficial port of SmcBoyardee's [Show All Active Quest Markers on Map](https://github.com/SmcBoyardee/ShowAllActiveQuestMarkersOnMap) to the **Xbox / PC Game Pass** version of Oblivion Remastered. The original mod is Steam-only because it needs OBSE64 and the Address Library, which don't support Game Pass. This fork adds a small loader that does their job on the Game Pass build.

> **Status: the map features work in the game.** So do the compass quest names and quest-switching keys, which are off by default. Only the faint compass markers for other quests are still untested (see [Optional](#optional)).
>
> On Steam, use the original from [Nexus Mods](https://www.nexusmods.com/oblivionremastered/mods/5886) instead.

## Features
**On the world map and local map**
- Markers for all your current quests, not just the tracked one.
- Hover over a marker to see the quest's name and a short objective.
- Click a marker to track that quest. Click it again to stop tracking it.
- The tracked quest's marker has a gold outline, and can be made bigger.
- Where markers overlap, the label lists every quest there and each click moves on to the next one.

### Optional
These are on in the original mod but off here. Turn them on in the [settings](#settings).
- The compass shows the quest's name next to the distance (`QuestNames`).
- Your other quests show on the compass as faint markers (`OtherQuests`). Not tested in the Game Pass version yet.
- Keys to switch to the next or previous quest that has a marker (`NextQuest` and `PreviousQuest`; the original uses `]` and `[`). Its name and objective appear on the screen.

## How the port works
- **Loader** (`loader/`, installed as `dsound.dll` next to the game): an OBSE64-compatible mini loader. It loads the plugins in `OBSE\Plugins` and gives them the parts of the OBSE64 interface that CommonLibOB64 uses. It writes a log to `Documents\My Games\Oblivion Remastered\OBSE\Logs\obse64_gdk_loader.log`.
- **Address table from byte patterns** (`addresses/addresses.txt`): Game Pass updates the game on its own, so instead of a fixed Address Library file the loader finds each function by its byte pattern every time the game or the patterns change, and writes the table the plugin reads. If a pattern stops matching after an update, the log names the function and that feature stays off. If no table can be made at all, the loader doesn't load the plugin and the game runs without it.
- **Hook points found by searching** (`src/CallSite.h`): instead of fixed offsets from the Steam build, the plugin looks for each hooked call inside its function.

Everything else is the original mod's code, kept as close to upstream as possible so its fixes (especially to the objectives) can be merged in.

## Installing
Game Pass installs the game under a folder like `C:\XboxGames\The Elder Scrolls IV- Oblivion Remastered`. The files go in its `Content\OblivionRemastered\Binaries\WinGDK` folder:

    WinGDK\dsound.dll
    WinGDK\OBSE\Plugins\ShowAllActiveQuestMarkersOnMap.dll
    WinGDK\OBSE\Plugins\addresses.txt
    WinGDK\OBSE\Plugins\ShowAllActiveQuestMarkersOnMap\  (licenses and this README)

Start the game normally from the Xbox app.

**To uninstall,** delete those files, and the ones the mod makes in `OBSE\Plugins`: `ShowAllActiveQuestMarkersOnMap.ini` (your settings) and the two whose names start with `versionlib-`. To turn the mod off for a while, just move `dsound.dll` somewhere else.

**Other OBSE plugins aren't supported.** The loader only finds the game functions this mod needs, so another plugin in `OBSE\Plugins` will probably stop the game from starting.

**Other mods:** this can't be installed alongside another mod that uses its own `dsound.dll`, because the game folder can only hold one. If there's already a `dsound.dll` there, don't overwrite it unless it's from an earlier version of this port. Mods that load through a different file, such as `version.dll` or `winmm.dll`, can be installed next to it.

### After a game update, or if the game crashes
Most changes in a game update only turn off the features they affect, but an update can still make the mod crash the game. If the game crashes or won't start, move `dsound.dll` out of the folder and try again. If it works without it, please [open an issue](https://github.com/AlexKnowlton313/oblivion-quest-markers/issues) with:

- what you were doing when it happened
- any other mods you have installed
- `obse64_gdk_loader.log` and `ShowAllActiveQuestMarkersOnMap.log` from `Documents\My Games\Oblivion Remastered\OBSE\Logs` (in your OneDrive folder if it backs up your documents). Copy them before you start the game again, because each start replaces them. The first one includes the game's version.

## Settings
Every feature can be turned on or off in `ShowAllActiveQuestMarkersOnMap.ini`, next to the plugin in `WinGDK\OBSE\Plugins`. Restart the game after changing it.

| Setting | Default | What it does |
|---|---|---|
| `AllQuestsOnWorldMap` | 1 | Markers for all your quests on the world map |
| `AllQuestsOnLocalMap` | 1 | The same on the local map |
| `HoverLabels` | 1 | The quest's name when you hover over its marker |
| `HoverObjectives` | 1 | Its objective too |
| `GoldOutline` | 1 | Gold outline on the tracked quest's marker |
| `TrackedMarkerSize` | 100 | Size of that marker in percent, 50 to 200. Try 115 or 135 to make it stand out more |
| `ClickToTrack` | 1 | Click a marker to track its quest |
| `ClickAgainToStop` | 1 | Click the tracked quest's marker to stop tracking it |
| `OverlappingMarkers` | 1 | List overlapping quests and click through them |
| `QuestNames` | 0 | Quest names on the compass |
| `OtherQuests` | 0 | Your other quests on the compass, faintly |
| `OtherQuestsOpacity` | 45 | How visible those are, 10 to 100 |
| `NextQuest`, `PreviousQuest` | empty | Keys to switch quests, such as `]` and `[`. Leave empty for none |
| `ShowMessage` | 1 | Show the quest's name when you switch with a key |
| `MessageObjective` | 1 | Its objective too |

## Building it yourself
You need Windows, Git, Visual Studio 2022 Build Tools (C++), CMake and [XMake](https://xmake.io) 3.0 or later. Use a short folder path, because long ones can make the build fail.

    git clone --recurse-submodules https://github.com/AlexKnowlton313/oblivion-quest-markers
    cd oblivion-quest-markers
    powershell -ExecutionPolicy Bypass -File tools\package.ps1

That builds the loader and the plugin into `dist\WinGDK`. Add `-InstallTo "<path to the WinGDK folder>"` to copy them into the game.

## Working on the addresses
The tools work from an unencrypted copy of the game's executable, with raw offsets equal to virtual ones. It isn't included here; you need to make your own:

- `tools\ghidra-analyze.cmd` imports it into a [Ghidra](https://github.com/NationalSecurityAgency/ghidra) project.
- `loader\build\Release\addrcheck.exe <dump> addresses\addresses.txt` checks every pattern against the copy, the same way the loader does in the game.

The format of `addresses.txt` is described in `loader/src/addresses.h`. Dumps and Ghidra projects are never committed.

## Changing an objective
The short objectives are in `src/ShortObjectives.h`, one line per journal entry. Fixes there are best sent to the [original mod](https://github.com/SmcBoyardee/ShowAllActiveQuestMarkersOnMap), and this fork picks them up from upstream.

## AI disclosure
The original mod's code and objectives were written with AI (Claude), and so was this port.

## Credits
- SmcBoyardee, for the [original mod](https://www.nexusmods.com/oblivionremastered/mods/5886), and for the go-ahead to share this port.
- The libxse team, for [CommonLibOB64](https://github.com/libxse/commonlibob64) and its [plugin template](https://github.com/libxse/commonlibob64-template).
- Ian Patterson and the OBSE64 team, for [OBSE64](https://www.nexusmods.com/oblivionremastered/mods/282), whose plugin interface the loader follows.
- meh321, for [Address Library for OBSE Plugins](https://www.nexusmods.com/oblivionremastered/mods/4475), whose format the loader writes.
- rebecca-butler, whose [Map Icon Completion Marker Mod](https://github.com/rebecca-butler/OblivionMapIconCompletionMarkerMod) gave SmcBoyardee the idea.
- [UESP](https://en.uesp.net/wiki/Oblivion:Oblivion), which SmcBoyardee used to check the details of a few quests.

## License
GPL-3.0, with the exceptions in `EXCEPTIONS`, like the original. The licenses of the libraries it includes are in `THIRD-PARTY-NOTICES.txt`.

This is a modified version of SmcBoyardee's mod. AlexKnowlton313 has been changing it since December 21, 2026, starting from version 0.9.4; the commit history lists every change. The port has its own version numbers, starting at 0.1.0.
