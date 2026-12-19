# OpenSWBF2
Repo where I'm playing around with new features and modernization. Nothing here is release quality.

# Star Wars: Battlefront II (2005) Decompiled

## Prerequisites

- Visual Studio 2022 (17.x) with the "Desktop development with C++" workload and the v143 x64/x86 build tools on 64-bit Windows; the build uses the 64-bit-hosted compiler for both platforms (the project builds as C++17 with `/permissive`)
  https://visualstudio.microsoft.com/vs/
- Windows SDK 10.0.26100.0, which also provides Direct3D 9 and 11, DirectInput and DirectSound

## Runtime requirements

- Windows 10 or later (Windows XP and Windows 7 are no longer supported)
- Microsoft Visual C++ 2015-2022 Redistributable (x86) for the x86 (`Win32`) build
  https://aka.ms/vs/17/release/vc_redist.x86.exe
- Microsoft Visual C++ 2015-2022 Redistributable (x64) for the x64 (`Win64`) build
- Visual C++ Redistributable for Visual Studio 2013 (x86), which provides `msvcr120.dll` and `msvcp120.dll` for the x86 Galaxy DLLs; only x86 Galaxy online play needs it, and the Win64 build does not use it
  https://support.microsoft.com/help/3179560

`openswbf2-ffmpeg.dll`, which decodes the movies, is built from `src/FFmpegFL` under the LGPL v2.1 or later and ships beside the exe with `NOTICE.txt` and `COPYING.LGPLv2.1`. RmlUi (MIT) and FreeType (FreeType License: "Portions of this software are copyright © 2026 The FreeType Project (https://freetype.org). All rights reserved.") are built into the exe from `src/RmlUiFL` and `src/FreeTypeFL`, with their notices and licences in `licenses\` beside the exe. No font ships with the game: the RmlUi menus read Arial Black from the Windows Fonts folder at run time, and without it the old menus are used. The CRT is not shipped beside the exe; install the official redistributables. No DirectX runtime or d3dx DLL is needed beside the exe.

## Renderers

Direct3D 11 is the default renderer; `-renderer d3d9` selects Direct3D 9. The exe always loads `d3d9.dll`, but only `-renderer d3d9` draws through it; Direct3D 11 uses it only at startup to probe the display modes. A replacement `d3d9.dll` beside the exe, which is how Shader Patch installs, is therefore used for drawing only with `-renderer d3d9`.

Shader programs in `.lvl` shader chunks are never loaded on either renderer. Each program is matched by hash against the retail programs, and the game's own rebuilt version of the matching program is used instead. A shader definition that uses a program with no match, as a mod shader chunk with its own programs does, is refused with a warning on both renderers.

## Build

```
"C:\Program Files\Microsoft Visual Studio\2022\Community\MSBuild\Current\Bin\MSBuild.exe" BattlefrontII.sln /p:Configuration={Config} /p:Platform={Platform}
```

`{Platform}` is `Win32` or `Win64`. Use the MSBuild of whichever VS2022 edition is installed; `vswhere` finds it.

The exe is written to `bin\{Platform}\{Config}\BattlefrontII.exe`, with its PDB next to it. The binaries name source files relative to the repo (`.\src\...`), never by the folder they were built in.

## Run

The build automatically finds the Steam install's GameData through Steam's registry entry, or set `SWBF2_GAMEDATA` to the desired GameData directory to use another copy.

More than one instance can run at once; they share the settings and save files, and a second instance given the same `-log` file writes to one with its process id in the name.

Each run keeps the previous five `-log` files, newest first, as `name.1.log` to `name.5.log`. `-logkeep N` changes the count, and `-logkeep 0` turns this off.

## Layout dump

`-layoutdump <file> <turn> <screen>` writes the screen rectangle of every interface and HUD element to `<file>` at simulation turn `<turn>` and exits. `<screen>` is the script screen that must be current (`ifs_sideselect1` is the team select screen), or `-` for whatever is up. It works with `-norender`, so no window is needed. `tools\layoutdump.py draw` outlines a dump as a PNG and `tools\layoutdump.py diff` compares two dumps; the file format is in its header.

## x64 vendor DLLs

The Win64 build takes its vendor DLLs from a folder outside the repo, named by the `SWBF2_VENDOR_X64` environment variable or `/p:SWBF2_VENDOR_X64=<folder>`. Put `steam_api64.dll` in it, taken from `redistributable_bin\win64\` of the Steamworks SDK release whose `redistributable_bin\steam_api.dll` is byte-identical to the retail `steam_api.dll` (file version 03.75.32.07). The build copies it only when its SHA-256 is the `SteamApi64Sha256` pin in `lib\vendor-pins.props` (`38f6a1dd1e738e142160322638dae7b88dabcc30eea3f15c58eb08c5341f9b29`) and fails otherwise. Without the folder the Win64 build still works, with Steam off.

The Win64 build runs without GOG Galaxy, so it has no online lobbies; LAN and direct IP games work.

## Tests

The test core and its gate are described in `tests\README.md`.
