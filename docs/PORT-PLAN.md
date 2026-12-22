# Port plan: Show All Active Quest Markers on Map → Game Pass

Source: github.com/SmcBoyardee/ShowAllActiveQuestMarkersOnMap (GPL-3.0), built for Steam 1.512.105.
Target: `OblivionRemastered-WinGDK-Shipping.exe`, Game Pass package 1.0.12.0
(TimeDateStamp 0x94273715, SizeOfImage 0x94A7000). Its version resource says
**ProductVersion 1.512.105.0**, the same release as the Steam build the mod targets, so code
layout and the Steam offsets should be close.

## Approach

Keep the mod's code almost unchanged (so upstream's fixes, especially to the objectives,
merge cleanly) and replace the two Steam-only pieces:

1. **Loader** (`loader/`, builds `dsound.dll`): an OBSE64-compatible mini loader, installed
   next to the Game Pass exe. It forwards DirectSound to the system DLL and, on the game's
   first `GetCommandLineW` call (main thread, before the game starts), loads
   `OBSE\Plugins\*.dll` and calls `OBSEPlugin_Load` with the OBSE interfaces CommonLibOB64
   uses (query, messaging, trampoline memory near the exe). Logs to
   `Documents\My Games\Oblivion Remastered\OBSE\Logs\obse64_gdk_loader.log`.
2. **Address table from byte patterns** (`addresses/addresses.txt`, format in
   `loader/src/addresses.h`): before loading plugins the loader finds each pattern in the
   running game and writes the format-5 `versionlib-1-512-105-0.bin` CommonLibOB64 reads. It
   only rescans when the exe or the patterns change. Game Pass updates the game on its own, so
   this keeps working across updates as long as the patterns still match; when one doesn't,
   the log says which ID. Unfound IDs stay 0, which CommonLibOB64 reports instead of guessing.
   `addrcheck.exe <dump> addresses\addresses.txt` runs the same resolution against a dump.

### Changes to the mod's own code

- `src/CallSite.h`: hook points are found by scanning the calling function (bounds from the
  exe's unwind data) for a call to the expected target, nearest the Steam offset, instead of a
  fixed offset. Same safety as before: no such call → that feature stays off and is logged.
  The ~20 offsets in the source are kept as hints only.

That's the whole diff to upstream's code so far.

## Native game functions to map (Steam Address Library IDs)

| Feature | Functions (Steam ID) | Call sites (Steam offset, now hints) |
|---|---|---|
| Core: all quests on maps | GetQuestTargets 406821, BuildQuestTargets 409287 | RefreshWorldMap 404996 +0xC40, RefreshLocalMap 404993 +0x8E5 |
| Hover titles (world map) | GetTargetRef 409243, AddIcon 404904, GrowIcons 404894, MakeName 112051, ConstructString 135224 | 404996 +0xC7F/+0x1056/+0x1073, ReceiveIcons 304048 +0x14C |
| Hover titles (local map) | same | 404993 +0x920/+0x937 (vcall 0x318)/+0xA71/+0xA8E |
| Click to track | QuestClicked 405134, ClickRow 404946, SetActiveQuest 406946, UpdateQuestPanel 404981, GetViewModel 106040 | 405134 +0x52, 304048 +0x2A |
| Compass names | UpdateHud 409487, ConvertMarkers 310431, SetMarkers 310428, SetMarkersAsync 310429, ReceiveMarkers 304573, Prepare 310430 | 409487 +0x98C, 310428 +0x2D, 310429 +0xAA, 304573 +0x7E |
| Quest-switch message | Receive 304281, Add 309753, Present 310623, StartTime 309931, SetTimer 241821, ShowMessage 405109 | 304281 +0x176, 309931 +0xE8 |
| Objective text | Translate 308066, GetLogText 409234 | — |

Plus the CommonLibOB64 IDs listed in `addresses/addresses.txt` (PlayerCharacter singleton,
InterfaceManager, FName/FString/FText/FMemory, StaticFindObject, ...). Struct layouts
(TESQuest offsets 0x78, 0xA8, 0xB0, ...) are assumed equal since it's the same release; the
mod's own checks log when a layout looks wrong.

## Tooling

- The tools need an unencrypted copy of the game's executable (a dump), which isn't
  included here.
- `tools/ghidra-analyze.cmd` imports the dump into a Ghidra project and runs auto-analysis.
- `tools/package.ps1 [-InstallTo <WinGDK folder>]` builds everything into `dist\WinGDK`.
- Dumps, Ghidra projects and builds stay out of the repo.

## Build order (each step can be tested in-game on its own)

1. Loader + address table (test: loader log lists the plugin and the IDs found). **Done.**
2. Core: all quest markers on the world/local maps. **Done.**
3. Hover titles + objectives. **Done.**
4. Click to track. **Done.**
5. Compass names / faint markers. Names: **Done**, off by default. Faint markers: built, not tested in the game; off by default.
6. Quick-switch keys + message (optional; can stay off via settings). **Done**, off by default. The keys are read in the compass hook, so they need step 5.
