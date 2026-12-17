# Show All Active Quest Markers on Map

A mod for Oblivion Remastered (Steam, 1.512.105). It shows map markers for every quest you're on, not just the one you're tracking. Hover over a marker on the world map to see the quest's name and a short objective.

To just play with the mod, download it from [Nexus Mods](https://www.nexusmods.com/oblivionremastered/mods/5886). This page is the source code.

## Requirements
- [OBSE64](https://www.nexusmods.com/oblivionremastered/mods/282)
- [Address Library for OBSE Plugins](https://www.nexusmods.com/oblivionremastered/mods/4475)

## Building it yourself
You need Windows, Git, Visual Studio 2022 Build Tools (C++) and [XMake](https://xmake.io) 3.0 or later. Use a short folder path, because long ones can make the build fail.

    git clone --recurse-submodules https://github.com/SmcBoyardee/ShowAllActiveQuestMarkersOnMap
    cd ShowAllActiveQuestMarkersOnMap
    xmake f -y -p windows -a x64 -m releasedbg
    xmake build -y

The result is `build/windows/x64/releasedbg/ShowAllActiveQuestMarkersOnMap.dll`.

## Changing an objective
The short objectives are in `src/ShortObjectives.h`, one line per journal entry.

## AI disclosure
The code and the objectives were written with AI (Claude).

## Credits
Built with [CommonLibOB64](https://github.com/libxse/commonlibob64) and started from its [plugin template](https://github.com/libxse/commonlibob64-template), both by the libxse team.

## License
GPL-3.0, with the exceptions in `EXCEPTIONS`.
