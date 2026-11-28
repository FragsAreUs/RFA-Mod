# RFA-Mod

Mods and a level editor for the Steam version of **Red Faction: Armageddon**. RFA-Mod fixes and
improves the PC version, opens up the game's files for modding, and brings Red Faction: Guerrilla's
world into the game. It never changes your game folder: the mods run in the game's memory while it
plays. It's an unofficial fan project, for single-player.

## What it offers

- **Fixes and quality of life:** borderless fullscreen with a clean alt-tab (the game still pauses,
  as always), a wider field of view with a slider in Options → Gameplay, video settings that are
  kept between launches, 4 GB of memory for the game instead of 2, and crash reports.
- **A better developer console:** easy to read, with all of its output kept for you to scroll back
  through, the game's hidden debug output and errors, pasted commands, and Tab completion.
- **In-game menus on F7:** spawn any vehicle, item or weapon, see how full the engine's fixed
  tables are, and tune the picture with live sliders. **Options → Experimentals** has RFA-Mod's
  own settings, and Delgeth's main menu groups everything by game.
- **A level editor** (`editor\RfaEditor.exe`): browse and extract the game's files, edit tables
  (live in the running game too), replace textures, view models and animations, and listen to
  sound banks. It has viewers for conversations, effects, game text and HUD and menu documents.
  You can edit levels, make new ones, sculpt and paint terrain, and edit navigation meshes, roads,
  splines and logic, with the game docked beside you.
- **Red Faction: Guerrilla's world** (beta): Guerrilla's whole map, built from your own copy of
  Guerrilla. It has its sky, people, vehicles, guns and HUD, the alert level, districts to
  liberate, and activities, and you keep Armageddon's Nano Forge.
- **A settings window** (`editor\RfaSettings.exe`): every setting with its explanation, a search
  box and reset to default.
- **RFA-Mod's own sound engine** on OpenAL Soft (off unless you turn it on): no sound limits, 3D
  sound on headphones, Doppler, and sound muffled behind walls.
- **Your own animations and tables:** drop files in `mods\animations` and `mods\tables` and the game
  uses them. Delgeth's Blender add-on,
  [RFA Animation Tools](tools/blender/rfa_animation_tools/README.md), makes characters, animations
  and vehicles for them.

## What you need

- The Steam version of the game on the **publicbeta** branch (build 1932726), an internal build
  that still has the developer console. On any other build the game runs normally and the mods
  leave it alone.
- Windows 10 or 11.
- For the editor, the settings window and the Guerrilla builder: the 64-bit (x64)
  [.NET 10 Desktop Runtime](https://dotnet.microsoft.com/download/dotnet/10.0).
- For the Guerrilla world: **Red Faction: Guerrilla Steam Edition**, and about 3 GB free.

## Install

1. In Steam, right-click the game → Properties → Game Versions & Betas, and pick **publicbeta**.
   Steam swaps in the beta's two exe files (about 10 MB); nothing else changes.
2. Download the latest zip from [Releases](https://github.com/FragsAreUs/RFA-Mod/releases) and
   unzip it, either:
   - **into a folder of your own** (for example `D:\Games\RFA mods`). Then set `GameDir=` in its
     `rfa_mods.ini` to your game folder, the one with `RedFactionArmageddon_DX11.exe` (Steam, GOG,
     or anywhere else). Or start `editor\RfaEditor.exe` once and choose the folder there, which
     fills `GameDir=` in for you; or
   - **into the game folder**, and leave `GameDir=` empty. RFA-Mod only adds files there; it never
     changes the game's own.

## Update

1. Unzip the new version over your old one. When Windows asks about files that are already there,
   replace them all except your own `rfa_mods.ini` and `console.ini`.
2. Start `RFAModLauncher.exe`. It adds the settings the new version brings to your two files, each
   with its explanation, and keeps every value you set. Your files as they were are kept as
   `rfa_mods.ini.bak` and `console.ini.bak`, and `logs\rfa_mods.log` lists what was added.
3. If the launcher says your Guerrilla world needs building again, run
   `editor\GuerrillaBuilder.exe` and click **Build**.

Coming from v0.6.6-beta or older, you can delete some old files from `mods\`: see
[docs/mods.md](docs/mods.md#updating-from-an-older-version).

## Your first steps

1. **Start the game.** With Steam running, start `RFAModLauncher.exe`. The first time, go to
   Options → Display, choose **Windowed** and your monitor's native resolution, then apply. The
   window becomes borderless fullscreen. To start it from Steam instead, see
   [Playing](docs/mods.md#playing).
2. **Open the console.** Press `` ` `` (left of 1). Type `help` for every command, or press Tab to
   complete one. Press `` ` `` again to close it.
3. **Spawn a vehicle.** Load a level and press **F7**. Click **Spawn**, then **Vehicles**, pick one
   and click Spawn. Press F7 again and get in with E.
4. **Change a setting.** Run `editor\RfaSettings.exe`, search for `fov`, set **VerticalFov** to the
   field of view you like and click **Save**. Or use the Field of View slider in
   Options → Gameplay.
5. **Look inside a level.** Start `editor\RfaEditor.exe`, find a zone in the Explorer and
   double-click it. [The editor guide](docs/editor-guide.md) takes it from there.
6. **Visit Guerrilla's world.** Run `editor\GuerrillaBuilder.exe` and click **Build** (a few
   minutes). Then, in the game's console, type `level rfg_12_11`. Press **Tab** for the map.
   [The Guerrilla world page](docs/guerrilla-world.md) has the rest.

## Learn more

- **[docs/mods.md](docs/mods.md):** every mod, the F7 menus, Options → Experimentals, the console,
  the sound engine, and every setting.
- **[docs/guerrilla-world.md](docs/guerrilla-world.md):** building the Guerrilla world, everything
  that's in it, its keys and settings, and what isn't there yet.
- **[docs/editor-guide.md](docs/editor-guide.md):** the editor, step by step.
- **[Releases](https://github.com/FragsAreUs/RFA-Mod/releases):** what's new in each release, and
  what's known to be wrong.

## When something goes wrong

- `logs\rfa_mods.log` has every problem the launcher, loader and mods ran into (the run before is
  kept as `rfa_mods.prev.log`). The console shows them too.
- After a crash, the log ends with a `CRASH:` block, and `logs\crash-*.dmp` is written next to it.
  The editor's log is `logs\editor.log`, and the builder's is `logs\guerrilla_builder.log`.
- If the game freezes, wait a few seconds before closing it: the log then records where it was
  stuck.
- Windows Defender may remove `RFAModLauncher.exe` as "Behavior:Win32/DefenseEvasion.A!ml". That's
  a guess from how the launcher starts the game with the mods. To keep it, go to Windows Security
  → Virus & threat protection → Protection history → the entry → Actions → **Allow on device**.
- Please attach the logs, and the release's `version.txt`, to an
  [issue](https://github.com/FragsAreUs/RFA-Mod/issues).

## For developers

- **[docs/how-it-works.md](docs/how-it-works.md)** has the inside story: how the mod gets into the
  game, the project layout, the loader's overrides and Lua bridge, each mod's hooks and game
  addresses, the Guerrilla builder, the editor's internals, writing a mod of your own, building
  from source (`build.cmd`, Visual Studio with the C++ desktop workload and the .NET 10 SDK),
  packaging and releasing, and checking the game folder is untouched.
- [docs/editor-roadmap.md](docs/editor-roadmap.md) is what the editor still lacks, and
  [docs/renderer-plan.md](docs/renderer-plan.md) is the plan for drawing levels like the game.
- [src/overrides/README.md](src/overrides/README.md) explains the overrides folder.
- Other mods can add F7 menus of their own: see [rfa_menu.h](src/common/rfa_menu.h).

## Licence and thanks

Copyright (C) 2026 FragsAreUs.

This project's own code and notes are free software under the GNU General Public License,
version 3 or (at your option) any later version ([LICENSE](LICENSE)). Anyone may use, change and
share them, but whatever they pass on, changed or not, must stay under the same licence with its
source code. The editor carries an added permission for AvalonDock, which draws its movable panels
and is under the Microsoft Public License ([LICENSE-exception.txt](LICENSE-exception.txt)). Dear
ImGui, WPF UI, AvalonDock, OpenAL Soft, libogg, libvorbis, ww2ogg's codebooks and the editor's
Direct3D libraries are under their own licences: see
[docs/third-party-notices.txt](docs/third-party-notices.txt). The source code is at
<https://github.com/FragsAreUs/RFA-Mod>; a release's `version.txt` says which commit it was built
from.

The mods and the editor work on your own copy of Red Faction: Armageddon, which stays untouched.
The game's files aren't included, with one exception: a few of the game's menu scripts, changed for
RFA-Mod, in
[src/overrides/build/pc/cache/interface.vpp_pc](src/overrides/build/pc/cache/interface.vpp_pc).
These are the Options → Gameplay page, the main and pause menus, the game-over screen, and the
menus' list, button and highlight scripts. Only the lines marked `[RFA]` in them are ours and under
the GPL; the rest is the game's. Red Faction: Armageddon belongs to its owners. This is an
unofficial fan project, not made or endorsed by them or by the makers of Red Faction: Guerrilla.

Thanks to **Delgeth** for the main menu, the level editor's tools and the Blender add-on, and to
**Venom_Intellect**, whose vehicle_spawner and notes on the game the Spawn menu is based on.
