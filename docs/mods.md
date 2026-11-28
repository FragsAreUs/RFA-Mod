# The mods and their settings

This page covers everything RFA-Mod changes in the game: each mod, the in-game menus, the developer
console, and where every setting lives. The Guerrilla world has a page of its own,
[guerrilla-world.md](guerrilla-world.md), and the editor has [editor-guide.md](editor-guide.md). To
install RFA-Mod, see the [README](../README.md).

## Contents

- [What's in the folder](#whats-in-the-folder)
- [Playing](#playing)
- [The mods](#the-mods)
- [The in-game menus (F7)](#the-in-game-menus-f7)
- [Options → Experimentals and Options → Main Menu](#options--experimentals-and-options--main-menu)
- [The developer console](#the-developer-console)
- [RFA-Mod's sound engine](#rfa-mods-sound-engine)
- [Your own animations and tables](#your-own-animations-and-tables)
- [Changing settings](#changing-settings)
- [Every section of rfa_mods.ini](#every-section-of-rfa_modsini)
- [Updating from an older version](#updating-from-an-older-version)

## What's in the folder

| What | What it is |
|---|---|
| `RFAModLauncher.exe` | Starts the game with the mods. Start it instead of the game. |
| `rfa_mods.ini` | Every setting, each explained in the file. |
| `console.ini` | Console settings the game gets each time it starts or loads. |
| `mods\` | The mods: `rfa_qol.dll` (fixes and menus), `rfa_guerrilla.dll` (the Guerrilla world), `rfa_sound.dll` (the sound engine), and their data folders. |
| `overrides\` | Files the game uses in place of its own. See [src/overrides/README.md](../src/overrides/README.md). |
| `defaults\` | This version's own copies of `rfa_mods.ini` and `console.ini`. The launcher takes new settings from them. Leave them as they are: each update replaces them. |
| `editor\` | The editor (`RfaEditor.exe`), the settings window (`RfaSettings.exe`) and the Guerrilla builder (`GuerrillaBuilder.exe`). |
| `large_address\` | The launcher's copy of the game's program, marked so Windows gives it 4 GB (see [More memory](#more-memory)). |
| `logs\` | `rfa_mods.log`, the console's log, the editor's and the builder's logs, and crash dumps. |

## Playing

1. With Steam running, start `RFAModLauncher.exe`.
2. The first time, go to Options → Display, choose **Windowed** and your monitor's native
   resolution (for example 1920x1080; other resolutions are stretched), then apply and keep the
   changes. That window becomes borderless fullscreen. In the game's own Fullscreen mode,
   `borderless` leaves the game alone.
3. Optional: to start it from Steam, open the game's Properties → Launch Options and enter the
   launcher's path in quotes, followed by `%command%`:
   ```
   "D:\Games\RFA mods\RFAModLauncher.exe" %command%
   ```
   To play unmodded, clear the launch options or start the game normally.

The mods are for single-player. Some console commands refuse to run in multiplayer, and VAC still
applies online.

## The mods

Each mod has a switch under `[Mods]` in `rfa_mods.ini`: set it to `0` to turn that mod off. Several
mods share one DLL, but each still turns off on its own.

### In `mods\rfa_qol.dll`

- **Borderless fullscreen** (`borderless`, settings under `[Borderless]`). The window has no frame
  and covers your monitor (`Monitor=` picks another monitor). Alt-tab no longer minimizes the game
  or changes its mode. The game still pauses, as always, and the mod frees the cursor and mutes the
  keyboard and controller while you're away (`IgnoreFocusLoss=`). The Windows key works while you
  play (`AllowWindowsKey=`). On displays with Windows scaling it renders at the true resolution
  (`DpiAware=`).
- **A wider field of view** (`fov`, under `[FOV]`). The game's own is 45° vertical. Set yours with
  `VerticalFov=`, or with the new **Field of View** slider in Options → Gameplay (45–170). It works
  on foot, in vehicles and in exo-suits (`Vehicles=`), and cutscenes keep their framing.
- **Video settings that stick** (`video_settings`). The game forgot its resolution and quality
  settings every launch, because its own save always failed. Now they're kept in
  `video_settings.cfg`.
- **A better developer console** (`console`, under `[Console]`). See
  [The developer console](#the-developer-console).
- **Spawn** (`spawner`), **Limits** (`limits`) and **Graphics** (`graphics`): the in-game menus.
  See [The in-game menus](#the-in-game-menus-f7).
- **Your own animations** (`animations`) and **your own tables** (`tables`). See
  [Your own animations and tables](#your-own-animations-and-tables).

### In `mods\rfa_guerrilla.dll`

The `guerrilla_` parts bring Red Faction: Guerrilla's world, people, vehicles, guns, HUD and
campaign systems into the game. They are `guerrilla_world`, `guerrilla_hud`, `guerrilla_vehicles`,
`guerrilla_people`, `guerrilla_gear`, `guerrilla_save`, `guerrilla_campaign`, `guerrilla_kiosks`,
`guerrilla_voices` and `guerrilla_cover`. [guerrilla-world.md](guerrilla-world.md) explains what
each one does and its settings.

### In `mods\rfa_sound.dll`

- **RFA-Mod's own sound engine** (`rfa_sound`, under `[Audio]`). It does nothing until you turn it
  on. See [RFA-Mod's sound engine](#rfa-mods-sound-engine).

### In the launcher and loader

- <a id="more-memory"></a>**More memory**: the game gets 4 GB to work in instead of 2, which the
  Guerrilla world needs. Windows gives a 32-bit game that much only when its program is marked
  "large address aware", and the game's isn't. So the launcher keeps a copy of the program in
  `large_address\` with only that mark changed, makes it again whenever the game updates, and
  starts the game from it. Your game folder is still never changed. `LargeAddressAware=0` under
  `[Launcher]` starts the game's own program, with 2 GB.
- **Overrides**: files in `overrides\` replace the game's own (`Overrides=` under `[Loader]`). The
  FOV slider, the Experimentals page, the main menu, the Guerrilla world and its HUD, and whatever
  you save from the editor all go there.
- **Crash reports**: if the game crashes, the log says where, and `logs\crash-<date>-<time>.dmp`
  is written (`CrashReports=` under `[Loader]`).

## The in-game menus (F7)

Press **F7**, or open the console, and a bar along the bottom of the screen holds RFA-Mod's menus,
drawn with [Dear ImGui](https://github.com/ocornut/imgui). To use another key, set `MenuKey=` under
`[Loader]`.

- **Spawn** (`spawner`) has four windows, each with a filter:
  - **Vehicles**: every vehicle the game has, Guerrilla's too. Spawn (or a double-click) drops it
    in front of you, and loads it first if the area hasn't, which the console's `drop_car` can't
    do.
  - **Items**: every item the game can drop.
  - **Weapons**: every weapon, given to you.
  - **Spawned**: the vehicles you spawned (the oldest goes after eight), to remove one or all, and
    how many of the game's vehicle slots are free.

  The spawner is based on Venom_Intellect's vehicle_spawner and their notes on how the game loads
  vehicles.
- **Limits** (`limits`) shows how full the engine's fixed tables are (vehicles, animation sets,
  triggers, explosions, visual effects, projectiles, cars, flyers, walkers, turrets, people, ...)
  and which a mod has raised. The game drops what doesn't fit without a word, so this is the place
  to look when something goes missing.
- **Graphics** (`graphics`) has sliders and switches for the Guerrilla world's picture: exposure,
  sky, sun, fog, sun shafts, sharpening, view distance, clock speed, tone mapping, shadows and
  more. Let go of a slider and the world changes within a second. The values are saved in
  `rfa_mods.ini` (the settings marked "(live)" under `[GuerrillaWorld]`).
- **Guerrilla** holds the Guerrilla world's own windows: Upgrades, Keys, Subtitles and more. See
  [guerrilla-world.md](guerrilla-world.md).

Other mods can add menus of their own: see [rfa_menu.h](../src/common/rfa_menu.h).

## Options → Experimentals and Options → Main Menu

**Options → Experimentals** is a new page in the game's Options menu, from the main menu or the
pause menu, for RFA-Mod's own settings. Each changes as you pick it and is saved in
`rfa_mods.ini`:

- the Guerrilla world's sun's shadows, sun shafts, fog, blowing dust, particles, tone mapping,
  colour correction, sky brightness and clock speed;
- **Enemies fight in Ruin**;
- **MCP servers**: the editor's and the live game's servers, for an AI app you've set up to use
  them (`Enabled=` under `[Mcp]`, off by default). See
  [editor-guide.md](editor-guide.md#mcp-servers).

**The main menu**, by Delgeth, is grouped by game: Red Faction: Armageddon and Red Faction:
Guerrilla, with New Game, New Game+, Load Game and the DLC under Campaign. **Options → Main Menu**
sets its layout (by game, or the classic one), whether Continue is at the top, whether the Guerrilla
and level editor entries and the descriptions show, a **Modern** style in an accent colour of your
choice, and any of the game's music to play behind it. **Level editor → Create level** asks Ruin or
Infestation and opens the level editor's New level for it, and **Delete custom level** takes one
away. If a level fails to load, the game goes back to the main menu and says so.

## The developer console

- Press `` ` `` / `~` (left of 1) to open or close it. It toggles when you let go of the key.
- It's laid out like Quake 3's console. What you type is the big line at the bottom, with an
  amber caret. Commands you ran show in amber, errors in red, long lines wrap, and a line printed
  many times in a row shows once with a count.
- Just above the line you type is the build stamp: the game's version, Steam build, internal name
  and the day it was built, and the RFA-Mod version you have.
- While it's shut, the last few lines it printed show at the top left for 3 seconds.
- Scroll back with the mouse wheel or Page Up / Page Down (hold Shift for one line at a time),
  Ctrl+Home for the oldest line, and End to come back to the newest. Up / Down recall earlier
  commands.
- The mouse works while it's open: drag the scroll bar on the right (or click its track to jump
  there), or hold the middle button and move up or down to scroll, faster the further you go (a
  quick middle click keeps it scrolling until your next click). Clicking the line you type moves
  the caret there.
- It also shows what you'd otherwise never see: the game's own debug output and the error reports
  it flashes on the screen (marked `[game]`; blue-grey, errors red, warnings yellow), and the
  problems RFA-Mod logs (each line starts with the mod's name, in teal). So when something doesn't
  load or a command fails, the reason is usually right there.
- Ctrl+V (or Shift+Insert) pastes. The text is cleaned up so the console can run it: curly quotes
  and dashes become plain ones, tabs become spaces, a `]` copied in front of a command is dropped,
  and anything it can't type is left out (it tells you). Paste several lines and they run one at a
  time: the first goes in the line you type, and each Enter runs it and brings up the next (Esc
  drops the rest).
- Tab completes a command's name and lists the matches with what each one does. With arguments
  already typed, Tab leaves your line alone and tells you what the command is. `help` lists every
  command, and `? <setting>` shows a setting's value.
- It keeps 10000 lines, so long lists such as `search <text>` (finds commands) can be read in
  full. Everything it shows is also in `logs\console.log`, and `print_to_file` writes every
  command to `console_commands.txt`.
- Its height, text sizes, darkness, history length, the notify lines, the build stamp and the
  extra logs are under `[Console]` in `rfa_mods.ini`.
- The render debug panel (`` ` `` + X) takes the mouse while the console is open. While the panel
  is up, the console moves to the bottom of the screen, below the panel, so you can click its
  options and still type commands.
- `script <file>` runs a text file of commands, and `cam_fov <degrees>` sets the camera FOV.
- `slew_mode` (or `` ` `` + S) frees the camera. Q then picks what it looks at and shows its
  details (class, handle, model, position), the same handles the level editor shows.
- It's single-player only: some commands refuse to run in multiplayer, and VAC still applies
  online.

`console.ini` holds console settings that are applied for you, as `<console name>=<value>`.
`[Startup]` runs once when the game starts, and `[Gameplay]` each time a level, save or checkpoint
loads. By default it hides the beta's performance text. To find a setting's name, open the console
and type `search <part of a name>`. Every setting applied, or skipped with the reason, is written to
`logs\rfa_mods.log`.

## RFA-Mod's sound engine

RFA-Mod has its own sound engine, on [OpenAL Soft](https://github.com/kcat/openal-soft). It can play
the game's sounds in place of Wwise, and it isn't held to the game's sound limits. It's still being
tested, so it's off until you set `OwnPlayer=1` under `[Audio]`. With `OwnPlayer=0` (the default),
every sound stays on Wwise, as in the game.

- `Banks=` chooses which sound banks it plays, by name (`*` stands for any letters, with a comma
  between names). Left empty, it plays the Guerrilla world's (`rfg*`). For example,
  `rfg*, wep_*, interface*, sfx_player` also plays Armageddon's guns, menus and the player's
  sounds. Armageddon's voice banks can be named too, with their lines' lip sync. Music (`mus_*`)
  stays on Wwise for now.
- `Voices=` is how many sounds can be heard at once (128). Past that, the least important give way.
- `CacheMB=` is how much decoded sound is kept in memory for the next time it plays.
- `HRTF=1` gives 3D sound made for headphones.
- `Doppler=` makes a moving sound's pitch rise as it comes and fall as it goes (0 for none, as
  Wwise).
- `Occlusion=1` muffles a 3D sound behind walls, buildings or the ground, as in Red Faction:
  Guerrilla.
- `MirrorWwise=1` lets Armageddon's own sounds, still on Wwise, duck these as they duck
  Armageddon's (a voice line lowers the engines and guns), and its stops, pauses and mutes reach
  these too.

If anything sounds wrong, set `OwnPlayer=0` to go back to the game's own. The editor plays sound
banks through the same engine (see [editor-guide.md](editor-guide.md)).

## Your own animations and tables

- **Animations** (`animations`): each `.anim_pc` in `mods\animations` is used in place of the
  game's animation of that name, wherever the game keeps it (`anims.vpp_pc`, or a level's or a
  vehicle's container), or is added as a new one, from the game's start.
- **Tables** (`tables`): each `.xtbl` in `mods\tables` is handed to the game in place of its table
  of that name when it reads its tables while starting (`vehicles.xtbl`,
  `vehicle_interactions.xtbl`, the anim lists, ...), or as a new one. A table the Guerrilla world
  has (in `mods\guerrilla_world\`) is used instead.

Delgeth's Blender add-on, [RFA Animation Tools](../tools/blender/rfa_animation_tools/README.md),
writes to both folders: its **Export to Game** puts animations in `mods\animations`, and built
vehicles and vehicle animations in `mods\tables`.

## Changing settings

### The settings window

The easy way to change settings is `editor\RfaSettings.exe`, or **Mod settings** in the editor's top
bar. It needs the same .NET 10 Desktop Runtime as the editor.

1. Pick a section on the left, or type in the search box to find a setting anywhere: by its name,
   a word from its explanation, or its value.
2. Each setting shows its explanation from the file and a control: a switch for on/off, a box for
   a number or a name, **Browse…** for a folder, and a list where the explanation names the values.
3. A setting you've moved away from the default is marked **Differs from the default**, and the
   arrow next to it puts the default back. Tick **Only what differs from the defaults** to see just
   those.
4. Click **Save** (or press Ctrl+S). Only the values you changed are written: the file's comments,
   order and any settings of your own stay as they are.

Settings marked **Live** change in the running game as soon as you save. Ones marked **When the
game starts** need the game started again, and **When the level loads** needs the level loaded
again. If the game changes a setting itself while the window is open (from its own menus, say),
the window shows the new value, and your unsaved changes are kept.

### In a text editor

You can still edit `rfa_mods.ini` and `console.ini` in any text editor (**Open in a text editor**
in the settings window opens it). Each setting is `name=value`, and for switches `1` is on and `0`
is off. Comments go on lines of their own, starting with `;`: anything after a value on the same
line becomes part of the value.

A setting you delete from either file comes back with its default the next time the launcher
starts, so to change what one does, change its value.

## Every section of rfa_mods.ini

Each setting is explained in the file itself (and in the settings window). This is what each
section is for.

| Section | What it holds |
|---|---|
| `[Launcher]` | Where your games are: `GameDir=` (Armageddon; empty when RFA-Mod is in the game folder) and `GuerrillaDir=` (Guerrilla, only for the builder). The game's program and arguments (keep `-packfiles`), `WaitForExit=` (keeps Steam's playtime and overlay right), and `LargeAddressAware=`. |
| `[Loader]` | `CrashReports=`, `Overrides=`, `MenuKey=`, and troubleshooting: `Log=` and `LogLookups=` (the loader's and `rfa_qol`'s routine lines, and every file a level looks up), and `Profile=` (for mod makers: how much of each frame the mods' code takes). |
| `[Mods]` | A switch for each mod. Every mod in `mods\` loads unless it's set to `0` here. |
| `[Borderless]` | `Enabled=`, `Monitor=`, `IgnoreFocusLoss=`, `AllowWindowsKey=`, `DpiAware=`. |
| `[FOV]` | `VerticalFov=` (60 to start with) and `Vehicles=`. |
| `[Console]` | `Height=`, `TextScale=`, `InputScale=`, `Opacity=`, `HistoryLines=`, `LogToFile=`, `Notify=`, `BuildStamp=`, `GameLog=`, `ModLog=`. |
| `[GuerrillaWorld]`, `[GuerrillaHud]`, `[GuerrillaKeys]`, `[GuerrillaVehicles]`, `[GuerrillaCover]`, `[GuerrillaPeople]`, `[GuerrillaGear]`, `[GuerrillaSave]`, `[GuerrillaCampaign]`, `[GuerrillaKiosks]`, `[GuerrillaVoices]` | The Guerrilla world's settings: see [guerrilla-world.md](guerrilla-world.md#its-settings). |
| `[Audio]` | RFA-Mod's sound engine: see [above](#rfa-mods-sound-engine). |
| `[Mcp]` | `Enabled=`: the MCP servers, off by default. |

Every mod's `Log=` adds its routine lines to `logs\rfa_mods.log` when you're chasing a fault. Off,
they cost nothing. The log always has the mods' problems (errors, warnings, crashes, the game's own
reports), which the console shows too.

## Updating from an older version

The README's [Update](../README.md#update) steps work from any version. A few versions also changed
which files are in `mods\`:

- **From v0.4.9-beta or older:** borderless, FOV, video settings and the console are now one file,
  `mods\rfa_qol.dll`. You can delete the old `borderless.dll`, `console.dll`, `fov.dll` and
  `video_settings.dll` from `mods\`. If you leave them, they're skipped, and your settings for them
  work as before.
- **From v0.6.6-beta or older:** the nine Guerrilla mods are now one file,
  `mods\rfa_guerrilla.dll`. You can delete the old `guerrilla_campaign.dll`, `guerrilla_gear.dll`,
  `guerrilla_hud.dll`, `guerrilla_kiosks.dll`, `guerrilla_people.dll`, `guerrilla_save.dll`,
  `guerrilla_vehicles.dll`, `guerrilla_voices.dll` and `guerrilla_world.dll` from `mods\`. Keep the
  `guerrilla_...` folders next to them: they hold what the Guerrilla builder made from your copy of
  Guerrilla. If you leave the old files, they're skipped, and your settings for them work as
  before.
- **The Guerrilla world** often has to be built again after an update. The launcher tells you when
  it does: run `editor\GuerrillaBuilder.exe` and click **Build**.
