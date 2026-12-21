# Port plan: Show All Active Quest Markers on Map → Game Pass

Source: github.com/SmcBoyardee/ShowAllActiveQuestMarkersOnMap (GPL-3.0), built for Steam 1.512.105.
Target: `OblivionRemastered-WinGDK-Shipping.exe`, Game Pass package 1.0.12.0
(TimeDateStamp 0x94273715, SizeOfImage 0x94A7000), on X:.

Each **function** below has to be found again in the Game Pass exe, and each **call site**
(function + offset) has to be checked there. The original code already checks every call site
before patching it (`IsExpectedCall`). That check stays in the port, so a wrong pattern turns a
feature off instead of crashing the game.

## Native game functions (Address Library IDs → need AOB signatures)

| Feature | Function (Steam ID) | Call sites patched |
|---|---|---|
| Core: all quests on maps | GetQuestTargets 406821, BuildQuestTargets 409287 | RefreshWorldMap 404996 +0xC40, RefreshLocalMap 404993 +0x8E5 |
| Hover titles (world map) | GetTargetRef 409243, AddIcon 404904, GrowIcons 404894, MakeName 112051, ConstructString 135224 | 404996 +0xC7F/+0x1056/+0x1073, ReceiveIcons 304048 +0x14C |
| Hover titles (local map) | same | 404993 +0x920/+0x937 (vcall 0x318)/+0xA71/+0xA8E |
| Click to track | QuestClicked 405134, ClickRow 404946, SetActiveQuest 406946, UpdateQuestPanel 404981, GetViewModel 106040 | 405134 +0x52, 304048 +0x2A |
| Compass names | UpdateHud 409487, ConvertMarkers 310431, SetMarkers 310428, SetMarkersAsync 310429, ReceiveMarkers 304573, Prepare 310430 | 409487 +0x98C, 310428 +0x2D, 310429 +0xAA, 304573 +0x7E |
| Quest-switch message | Receive 304281, Add 309753, Present 310623, StartTime 309931, SetTimer 241821, ShowMessage 405109 | 304281 +0x176, 309931 +0xE8 |
| Objective text | Translate 308066, GetLogText 409234 | — |

Plus what CommonLibOB64 resolves for us: PlayerCharacter singleton, InterfaceManager,
TESQuest/BSSimpleList layouts (offsets 0x78, 0xA8, 0xB0), and the UE helpers
(StaticFindObject, StaticConstructObject_Internal, FName, FText::FromString, FindFunctionByName).

## UE reflection parts (carry over with little change)

Hover.h, most of Compass.h UI work, Settings.h and ShortObjectives.h. These use Unreal's
reflection (find objects and functions by name), so they work as soon as the CommonLibOB64
helpers they call (StaticFindObject, FName, FText, ...) are mapped.

## Approach (decided)

Keep the mod's code almost unchanged and replace the two Steam-only pieces:

1. **Loader** (`loader/`, builds `dsound.dll`): an OBSE64-compatible mini loader. Installed
   next to the Game Pass exe; forwards DirectSound to the system DLL; on the game's first
   `GetCommandLineW` call loads `OBSE\Plugins\*.dll` and calls `OBSEPlugin_Load` with the
   OBSE interfaces CommonLibOB64 uses (query, messaging, trampoline pools near the exe).
   Logs to `Documents\My Games\Oblivion Remastered\OBSE\Logs\obse64_gdk_loader.log`.
2. **Address Library for Game Pass** (`addresses/gdk.csv` → `tools/make-versionlib.ps1`):
   our own format-5 `versionlib-<version>.bin`. Unmapped IDs stay 0, which CommonLibOB64
   reports as an error rather than guessing.

Addresses are found with Ghidra, from an unencrypted copy of the game's executable
that isn't included here
(`tools/ghidra-analyze.cmd`). Dumps and Ghidra projects stay out of the repo.

## Build order (each step can be tested in-game on its own)

1. Loader + logging + settings.
2. Core: all quest markers on the world/local maps (2 functions, 2 call sites).
3. Hover titles + objectives.
4. Click to track.
5. Compass names / faint markers.
6. Quick-switch keys + message.
