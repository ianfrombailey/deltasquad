# Running the PC game's files with this engine

This engine is the Xbox program. Its C++ classes, native function tables and sizes are generated from the Xbox game's
script packages (see "Generated native classes" in `docs/findings.md`). The PC game's packages have to agree with that
before the engine can load them, so the first step is to measure how far apart they are.

## 1. Compare the packages (one time)

You need the .NET 10 SDK (to build `tools/layout-dump`), Python, the extracted Xbox game in `game/` and the PC game's
`System` folder (the one that holds `Core.u` and `Engine.u`).

1. Install .NET (once), then close and reopen MSYS2 so it is found:

   ```
   winget install Microsoft.DotNet.SDK.10
   ```

2. In MSYS2 UCRT64, in the repository folder, build the dump tool (once):

   ```
   dotnet build tools/layout-dump -c Release
   ```

3. Dump both games' packages:

   ```
   dotnet tools/layout-dump/bin/Release/net10.0/layout-dump.dll game/System layouts_xbox.json
   dotnet tools/layout-dump/bin/Release/net10.0/layout-dump.dll "C:/path/to/PC game/GameData/System" layouts_pc.json
   ```

4. Compare them:

   ```
   python3 tools/compare_game_packages.py layouts_xbox.json layouts_pc.json > compare.txt
   ```

Read the SUMMARY at the end of `compare.txt` first. Classes with a different size, and natives that only one game has,
are what stands between the two games.

## 2. Compare the data folders

The scripts (`System/*.u`) of the Xbox and PC games were identical in the first comparison. The rest of the data
(textures, animations, meshes, sounds, movies, maps) is compared file by file:

```
python3 tools/compare_game_dirs.py game "E:/RC_Mod/RC Backup/Star Wars Republic Commando Stock/GameData" > dirs.txt
```

It reads every file with the same name in both games, so it can take several minutes. Add `--nohash` to compare only sizes.
Folders such as `PortSystem` that the port makes itself only exist on the Xbox side; ignore them.
