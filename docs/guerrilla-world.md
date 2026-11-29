# The Guerrilla world (beta)

RFA-Mod can bring Red Faction: Guerrilla's whole map into Red Faction: Armageddon as a new world,
`rfg`. You get Guerrilla's ground, buildings, sky, people, vehicles, guns, HUD and much of its
campaign, all running in Armageddon's engine, and you keep Armageddon's Nano Forge. You build it
yourself from your own copy of Guerrilla. Nothing made from Guerrilla is ever shipped: it stays on
your PC.

It's a work in progress. Guerrilla's missions and story come last of all. See
[Not there yet](#not-there-yet).

## Contents

- [Build it](#build-it)
- [Play it](#play-it)
- [What's there](#whats-there)
- [Keys](#keys)
- [Console commands for trying things](#console-commands-for-trying-things)
- [Its settings](#its-settings)
- [Not there yet](#not-there-yet)

## Build it

1. Install **Red Faction: Guerrilla Steam Edition**: the original, `Red Faction Guerrilla` in your
   Steam library. Re-MARS-tered's files aren't read yet. You need about 3 GB free where RFA-Mod
   is.
2. Run `editor\GuerrillaBuilder.exe` (or pick **Red Faction: Guerrilla → Build Guerrilla World**
   in the game's main menu, then restart the game once it's built). It finds Guerrilla in the Steam library Armageddon is in. If
   it doesn't, click **Browse...** beside Red Faction: Guerrilla and choose Guerrilla's folder (for
   example `D:\Games\Red Faction Guerrilla`). It keeps the folder in `rfa_mods.ini`
   (`GuerrillaDir=` under `[Launcher]`).
3. Leave everything ticked and click **Build** (a few minutes). From your copy of Guerrilla it
   makes:
   - the world `rfg`, with Guerrilla's ground, rocks, buildings and props (which break, and which
     the Nano Forge rebuilds), its sky, sounds and effects;
   - Guerrilla's HUD;
   - its vehicles and guns;
   - its people: the EDF, the Marauders, the Red Faction and the civilians, with their voices;
   - Mason's coat, whose tails swing as he moves and blow in Guerrilla's wind.

   All of it goes into `overrides\` and `mods\` in your RFA-Mod folder.

### After updating RFA-Mod

Run `editor\GuerrillaBuilder.exe` again. It ticks what needs building again, so click **Build**.
The launcher also tells you when your world was built by another version of RFA-Mod, and opens the
builder if you choose No. Build the HUD again after changing its scripts.

### Taking it away

**Remove...** takes the ticked parts away again, with what's built on them. The world takes
everything with it, the weapons take the soldiers (who carry them), and the soldiers take the
cloth. Only take the HUD away there: one of its files also holds Armageddon's own HUD pictures. To
take it all away, tick **World** and click **Remove...**.

### From a command prompt

To build only some of a part, use the builder from a command prompt. For example:

- `editor\GuerrillaBuilder.exe build world --zones 11-12,10-11` builds that block of zones
  (columns, then rows);
- `build world --props none` leaves out the buildings and props;
- `build vehicles --vehicles Col_Taxi_1,Min_ATV_1` builds only those vehicles;
- `build weapons --weapons m16,rail_driver` builds only those weapons.

`editor\GuerrillaBuilder.exe help` lists everything, and `editor\GuerrillaBuilder.exe check` checks
what's built. It's a window program, so for the prompt to wait for it, start it with `start /wait`
in a command prompt, or add `| Out-Host` in PowerShell.

## Play it

1. Start the game with `RFAModLauncher.exe`.
2. Open the console with the `` ` `` key (from the main menu is fine) and type `level rfg_12_11`.
   You can load any zone by its name, `rfg_<column>_<row>`, such as `rfg_04_10`, a town. You can
   also pick **Red Faction: Guerrilla → Guerrilla World** in the main menu, which loads
   `rfg_12_11`.
3. To drive, press **F7**, then click **Spawn** and **Vehicles**. Pick one (type `taxi`, `ATV`,
   `Bluecrab`, `Staffcar`, `Raider`, ... in the box to find it) and click Spawn. Press F7 again,
   walk up to its driver side and get in with E.
4. For a gun: **F7 → Spawn → Weapons**, type `rfg_` and click Give.
5. Press **Tab** for the world map, and Esc for the pause menu: the Guerrilla Handbook and SAVE
   GAME are there.

## What's there

### The world and its sky

- Guerrilla's whole map, with its zones at Guerrilla's own size, drawn with Guerrilla's own
  shaders rewritten for Armageddon's renderer: its ground, cliffs, far ground, roads, glass, paint
  and two-texture panels, lit as Re-Mars-tered lights them.
- Buildings break as in Guerrilla, with its 319 pieces of pre-made damage, its explosions, broken
  glass that cracks and shatters, and its sounds of pieces breaking, falling and groaning. The Nano
  Forge rebuilds them.
- Grass, the small dust rocks, loose barrels and props that roll and go flying, and propane tanks.
- Guerrilla's placed effects: smoke, steam, sparks, force fields, smokestacks, vents, fire barrels,
  power cores and the Mohole's effects. Gusts of wind blow dust off the ground, and cars kick up
  dust from their wheels.
- Wind turbines turn. Shoot the blades and the motor sparks and drops them. The mining machine's
  blade turns and the cranes' hooks swing.
- Guerrilla's 21 death pits and 4 minefields kill whoever goes in.
- The sky: Guerrilla's clouds, with shadows that drift over the ground; day and night; Phobos and
  Deimos on their own paths; 1,000 twinkling stars; meteors at night; the sun's corona and lens
  flares; sun shafts; Guerrilla's orange haze filling the valleys; Guerrilla's bloom, tone mapping
  and colour correction; sharpening.
- Guerrilla's 475 m view distance, with zones finishing loading out of sight in the haze. To see
  farther, raise **F7 → Graphics → View distance** (up to 1,500 m).
- **F7 → Graphics** and **Options → Experimentals** change the picture. See
  [mods.md](mods.md#the-in-game-menus-f7).

### Mason and how he moves

- You play Alex Mason, in his own coat, with Guerrilla's animations and Armageddon's extra moves
  (dodging, free running, the head stomp and the Nano Forge). His jump is Armageddon's. Mason's
  Nano Forge glove gives off a cyan light, as Darius's does.
- By default Mason moves the earlier way: walking turns him 360° to where you go, he faces the camera
  for 1.5 s after an attack, standing still doesn't turn him, and the camera is Armageddon's.
- With `[GuerrillaGear] GuerrillaMovement=1` (F7, Guerrilla > Movement), off while it's being tuned,
  Mason moves by Guerrilla's rules on Armageddon's movement:
  - Walking and running turn him to face where you go, also after you've shot. Backing up (S, or S
    with A or D) he backpedals facing the camera's way, combat ready or not; sprinting, he turns and
    runs.
  - Standing still, the camera turns freely around him.
  - Aim and he faces where the camera looks.
  - Fire, throw, swing or use a power and for a while he's "combat ready": his head and upper body
    follow the camera's aim, and standing still he turns to it. Otherwise he looks where he's going,
    and a reload while backing up doesn't twist him round.
  - Sprinting ends combat ready, and he sprints for as long as you hold the button.
  - Armageddon's dodge roll stays: running toward the camera, it's a forward roll the way you run.
  - In the Guerrilla world the camera is Guerrilla's: farther back, slower to turn while you aim or
    sprint, and it never swings behind him by itself.
  - Darius moves the same way in Armageddon's own levels (with `guerrilla_gear` on), with
    Armageddon's camera.
  - F7, Guerrilla > Movement sets how fast he turns, and whether the camera turns slower while you
    sprint, and can put back the earlier movement (360 degrees walking, Armageddon's camera)
    (`[GuerrillaGear]` in rfa_mods.ini).
- When you die, the death screen offers **CONTINUE**: you wake at the nearest safehouse in that
  district, with the weapons and ammo you had and the world as you left it.
- **Saving:** the pause menu's **SAVE GAME** saves the moment you're in, then opens the save screen
  for you to pick a slot. It never writes into a slot on its own, so your campaign's autosave stays
  as it was. **LOAD GAME** brings you back where you saved, and **LOAD CHECKPOINT** goes back to
  your last save.

### People

- All 13 kinds of EDF soldier (Braun and May among them), the Marauders with their camp, the Red
  Faction, and all 72 of Guerrilla's civilians with their own faces.
- They stand in Guerrilla's district squads, walk its patrol routes, hold its guard posts and take
  sides as in Guerrilla. They fight with Guerrilla's guns, drop them when they die and fall as
  ragdolls.
- Life in the towns: people go to Guerrilla's 1,839 action spots to weld, smoke, browse the shops,
  sit, talk or watch a kiosk, with their props. Civilians run from gunfire, cower, gawk at tanks
  and walkers, and curl up after a beating. Story people (Samanya, OldCoot, the VIPs, the radio
  operator) stand at the safehouses.
- Guerrilla's people talk: 89 voices and 5,362 lines, for pain, dying, spotting you, grenades,
  panic, joining a fight, ambushes and greetings.
- Marauders ambush you in Guerrilla's 61 ambush areas, from their vehicles too, and skirmish among
  themselves.

### Vehicles

- All of Guerrilla's vehicles: cars, trucks, buses, ATVs, rovers, EDF staff cars, scouts, APCs and
  tanks, Marauder raiders, walkers and flyers. Spawn any of them from **F7 → Spawn → Vehicles**.
- They handle as in Guerrilla, with its steering, tyre grip and ground, and they dent, burn and
  blow up with Guerrilla's fire, smoke, exhaust and explosions. Each has Guerrilla's own engine,
  tyre, horn and crash sounds, and lights.
- You get in and out the way Mason does in Guerrilla: opening the door, climbing in, quick and
  diving exits, moving between seats. Walk right up to a civilian's or guerrilla's car and press E
  to take it from its driver (a vehicle with a live EDF soldier in it can't be taken).
- Roof guns work. While you drive, the gun points ahead and turns onto an enemy nearly ahead of
  you, and your fire button fires it. Press the middle mouse button to move to the gun and aim it
  yourself. People in vehicles can be shot in their seats; you're still safe from bullets in your
  own vehicle.
- Traffic on Guerrilla's roads that reacts to you, parked cars, EDF patrols, fly-bys and
  drive-bys. With a district's morale at 30 % or more, sprint on foot for 10 seconds at green alert
  and a guerrilla brings you a vehicle.
- Guerrilla's controller layout in vehicles, and an F7 option for Armageddon's flyer controls on
  Guerrilla's flyers.

### Guns and gear

- Every one of Guerrilla's campaign weapons, with its own model, damage, magazine, ammo, sounds,
  muzzle flashes, tracers and player animations. Hold one of them and you move as Mason did; take
  up one of Armageddon's guns and you move as Darius again. Give yourself one from
  **F7 → Spawn → Weapons**:
  - guns: `rfg_m16` (the assault rifle), `rfg_enforcer`, `autoblaster` (the Peacekeeper),
    `gauss_rifle`, `rfg_rail_driver` (its scope sees through walls, as in Guerrilla),
    `edf_pistol`, `sniper_rifle`, `rfg_shotgun`, `rfg_nano_rifle`;
  - launchers and explosives: `rfg_rpg_launcher`, `thermobaric_rockets`, `rfg_charge_placer` (the
    remote charges), `mine_placer` (proximity mines), `singularity_bomb`, `propane_tank`;
  - Guerrilla's own: `grinder`, `arc_welder`;
  - melee: `rfg_sledgehammer`, `sledge_upgrade_1` (Stonebreaker), `sledge_upgrade_2`
    (Shattermaster), `gutter`.
- Mason always has his sledgehammer, as in Guerrilla. You're given it (in the weapon select's
  fourth place) when you have none, and the action button won't swap it for a gun on the ground;
  hold another gun to swap that one. Swing it with fire (side) or alt fire (overhead). It breaks
  buildings the way it does in Guerrilla. The melee button with any gun in your hands bashes.
- Throw remote charges with fire and set them all off with alt fire or reload. Pick up a propane
  tank and throw it; shoot it to set it off.
- Take the gun a soldier drops: walk over it to take its ammo (if you have that gun) or to take it
  into a free slot, or use the action button to swap it for the gun in your hands. It carries part
  of a magazine and a little ammo, more on Easy and less on Hard and Insane.
- Ammo boxes and weapon lockers: walk up and press E. A box refills you once, a locker every time.
- **Upgrades:** buy them with salvage at a safehouse's upgrade station (press E there), or in
  **F7 → Guerrilla → Upgrades**. Prices are Guerrilla's for your difficulty, in Guerrilla's order
  (buying the grinder opens its faster and explosive discs, and so on). Some open only once you
  liberate a district. A gun you buy is given to you, and **Take** gives it again later. What you
  buy is kept in `mods\guerrilla_gear\upgrades_bought.txt`, the same for every save. Some upgrades
  are kept as bought but don't do anything yet; the window says which.
- **Backpacks:** buy the jetpack or one of the nine backpacks Re-Mars-tered sells (Thrust,
  Fleetfoot, Stealth, Vision, Firepower, Concussion, Heal, Rhino, Tremor), and pick the one you wear
  under **Backpacks → Wear**. Each sits on Mason's back with its fuel gauge, effects and sounds.
  With the jetpack, hold jump in the air to climb. Switch the others on with **B**: Thrust throws
  you up, Rhino charges through people, vehicles and walls, Stealth fades you out, Concussion throws
  everyone near you, Tremor shakes the ground, Firepower's bullets explode, Vision shows people
  through walls, Fleetfoot makes you faster, and Heal heals everyone near you, enemies too.

### The HUD

- Guerrilla's health meter and blood, reticles and ammo count, and weapon select, in place of
  Armageddon's. Armageddon's Nano Forge meter stays.
  - The reticle turns red over an enemy and green over a friend, with the rounds in your magazine
    beside it and the rest in the box. Guerrilla's weapons have their own reticles; Armageddon's
    get Guerrilla's assault rifle reticle.
  - The weapon select shows your four weapons on plates in a cross (key 1 is the left one, then
    clockwise), each with its ammo and picture.
- **The minimap**, at the bottom left: north turns with the camera, the arrow in the middle is you,
  and it zooms out as you drive faster. Page Up and Page Down zoom it from 40 to 80 metres around
  you. It shows Guerrilla's icons: safehouses, mission and activity starts, the EDF's important
  buildings, your placed charges and mines, radio tags you haven't found.
- **Dots on the minimap** show the people and vehicles near you, as in Guerrilla: the EDF (red) and
  the Marauders (purple) only while they're fighting, or all of them once you buy the Personnel
  Detector; the Red Faction (yellow) while the alert is above green; and every vehicle, coloured by
  who's in it. Guerrilla's radar sweep runs down the minimap, lighting the dots as it passes.
- **The world map**, on **Tab**. It pauses the game and is under Guerrilla's fog of war, drifting
  clouds until you've been there, kept in your saves. Zoom with the mouse wheel, Page Up / Page Down,
  Q / E or + / -; move it with W A S D or the arrow keys; X centres it on you; Esc or Tab closes it.
- **The GPS:** press **G** to set the beacon on the activity on offer. An orange route from you to
  it shows on the world map and the minimap.
- **Tool tips** pop up as things first happen (opening a weapon locker, picking up salvage, getting
  into a car, raising the alert), as often as in Guerrilla. Some pause the game until you press
  Enter. Deleting `mods\guerrilla_hud\tool_tips_played.txt` shows them all again.
- **The Guerrilla Handbook**, the first item in the pause menu: Guerrilla's 90 entries on 7 pages,
  opening as you go.
- Guerrilla's pickup rows, messages, use prompts, and the subtitles of the radio's lines (**F7 →
  Guerrilla → Subtitles**).

### The campaign's systems

- **The alert level** rises while the EDF see you, when you kill their people, wreck their
  vehicles or damage their buildings, and falls once you get away. The light by the minimap shows
  it: green, yellow, orange, red.
- **Undercover:** at green alert the EDF take you for a civilian until you attack them, they see
  you in one of their 40 restricted areas, or the alert rises.
- **The EDF answer:** at yellow and orange they send their nearest squad after you; at orange and
  red, reinforcements on foot, in vehicles and by air. Climb high and they send flyers.
- **Districts:** destroying EDF buildings lowers the district's EDF control; killing civilians or
  guerrillas, or dying, lowers its morale; wrecking EDF propaganda raises it. A district is
  liberated when the EDF's control reaches zero and its story missions are done (the missions
  aren't ported yet; see the console commands below). Its upgrades then go on sale.
- **People join your fights:** civilians near a fight take up arms, more with higher morale, and at
  orange or red alert Red Faction squads run in to back you up. Kill a civilian or a Red Faction
  fighter at green alert, or keep shooting a fighter, and the fighters nearby turn on you for 20
  seconds.
- **Radio tags:** walking over one finds it. Every third tag puts a M.O.A.B. on your map.
- **The EDF's news kiosks** show their pictures (the alert picture above green), go dark when
  shot, and play the EDF's news broadcast at green alert. The radio in a bar plays them too.

### Activities

Activity starts show on the minimap and the world map. Guerrilla's cooldown (3 minutes) applies
after each one, with Guerrilla's results screen and salvage.

- **Demolitions master:** walk up to a challenge's start and press use. Bring the target down
  before the timer runs out, with the challenge's own weapons and supplies, without leaving the
  area.
- **Transporter:** get into the car parked at one of its 18 routes and drive it to the safehouse
  before the clock runs out.
- **Heavy Metal:** at one of its nine sites, take the walker, tank or turret and hold the ring
  against the EDF's waves.
- **Convoys:** a corner panel counts the vehicles left and how far the target is. In a "capture the
  target vehicle" convoy, damage or stop the target, then take it to a safehouse.
- **Free activities:** a killing spree (3 kills within 6 seconds), mayhem (wreck the EDF's property
  fast) and the car bomb (drive a car onto a M.O.A.B., then blow it up).

## Keys

| Key | What it does | Where to change it |
|---|---|---|
| W / S / Space / A, D | Accelerate, brake and reverse, handbrake, steer | `[GuerrillaVehicles]` |
| E | Get in, get out, take a car, use | `[GuerrillaVehicles]` `Exit=` |
| Middle mouse button | Change seat (to the vehicle's gun and back) | `[GuerrillaVehicles]` `ChangeSeat=` |
| Tab | The world map | F7 → Guerrilla → Keys, or `Map=` under `[GuerrillaKeys]` |
| B | Switch the worn backpack on and off | F7 → Guerrilla → Keys, or `Backpack=` |
| G | Set the GPS beacon on the activity on offer | F7 → Guerrilla → Keys |
| Page Up / Page Down | Zoom the minimap | `MinimapZoomIn=` / `MinimapZoomOut=` |
| Q / E, W A S D, X | The world map's zoom, pan and centre | `MapZoomIn=`, `MapZoomOut=`, `Up=` ..., `MapCentre=` |
| Enter | Close a tool tip that paused the game | `TipContinue=` |

A key you have set yourself is kept. E also gets you out of Armageddon's own vehicles where the
game lets you.

## Console commands for trying things

- `level rfg_<column>_<row>`: load a zone, such as `level rfg_12_11`.
- `drop_human EDF_Trooper` puts a soldier in front of you (also `EDF_Elite`, `EDF_Elite_Heavy`,
  `EDF_Lieutenant`, ...).
- `rfg_district` shows the district you're in, with its EDF control and morale.
  `rfg_district_set control|morale N` sets them.
- `rfg_district_missions_done` marks the district's story missions done, so you can liberate it.
- `rfg_liberated` shows Guerrilla's district-liberated screen.

The console's own `drop_car` only makes vehicles the area has loaded. **F7 → Spawn → Vehicles**
loads the one you pick first. The game makes no vehicle while you're in one.

## Its settings

Each part of `mods\rfa_guerrilla.dll` has a switch under `[Mods]` in `rfa_mods.ini` and a section
of its own. Every setting is explained in the file and in the settings window
(`editor\RfaSettings.exe`); see [mods.md](mods.md#changing-settings).

| Part | Section | What it does |
|---|---|---|
| `guerrilla_world` | `[GuerrillaWorld]` | The sky, light, clock, fog, haze, sharpening, view distance (`FarClip=`) and zone size. The "(live)" settings are also in F7 → Graphics. |
| `guerrilla_hud` | `[GuerrillaHud]` | Guerrilla's HUD. `Reticles=0` and `WeaponSelect=0` bring Armageddon's back, `Map=0` turns off the minimap, world map and safehouse shops, `ToolTips=0` turns the tool tips off, and `RadarMinAlpha=` (0 to 255) keeps the minimap's dots showing between sweeps. |
| (keys) | `[GuerrillaKeys]` | The keys of Guerrilla's own actions (see [Keys](#keys)). |
| `guerrilla_vehicles` | `[GuerrillaVehicles]` | The driving, getting-out and seat keys, `Dents=`, traffic, convoys, EDF patrols, the vehicle drop-off, flyer controls and the roof guns (`DriverGunAsGuerrilla=0` makes the driver's gun follow your aim point). |
| `guerrilla_people` | `[GuerrillaPeople]` | Guerrilla's people, Mason's Nano Forge light (`MasonNanoLight=`, also in F7 → Graphics), squads' weapons as the campaign goes on, and civilians clearing off at high alert. |
| `guerrilla_gear` | `[GuerrillaGear]` | Guerrilla's weapons and backpacks. |
| `guerrilla_save` | `[GuerrillaSave]` | Saving in the Guerrilla world (`Worlds=` names the worlds it saves in). |
| `guerrilla_campaign` | `[GuerrillaCampaign]` | The alert level, undercover, friendly fire, kill regions, people joining fights, the EDF's answer, Guerrilla's difficulty values and the activities. |
| `guerrilla_kiosks` | `[GuerrillaKiosks]` | The news kiosks and their broadcasts. |
| `guerrilla_voices` | `[GuerrillaVoices]` | The people's voices and the subtitles. |
| `guerrilla_cover` | `[GuerrillaCover]` | Guerrilla's cover (still being built). |

Some parts need others or need room in the game, so turn them off with care:

- `guerrilla_vehicles` must be on to drive Guerrilla's vehicles. Besides the keys, it makes room in
  the game for them (Armageddon holds only 40 vehicles and uses 24 itself) and their animation sets.
- `guerrilla_gear` makes room for more weapons (Armageddon holds only 85 inventory items and uses up
  to 79 itself), their projectiles and their animations. If you turn it off, take the weapons away
  in the builder first.
- `guerrilla_people` gives the game room for the animations' names. Take the people away in the
  builder (Remove) before setting it to 0, or the game stops while it starts.
- `guerrilla_world` widens the game's physics for every world, the campaign included. Set
  `ZoneSize=0` under `[GuerrillaWorld]` if you don't use the Guerrilla world.

**F7 → Limits** shows how full each of the engine's tables is, and which RFA-Mod has raised.

## Not there yet

- Guerrilla's missions and story come last of all, so mission briefing terminals do nothing yet.
- Mason can't take cover yet, and Guerrilla's walkers walk on the spot when you drive one.
- Cars stop dead at walls, and at many signs and poles, instead of breaking through.
- The GPS route shows on the maps, but not yet on the ground.
- The haze on the ground ends in a hard line at mid distance.
- There's no music yet.
- In Armageddon's own levels Darius gets in and out of vehicles with Mason's animations, so his
  hands may not land exactly on the wheel and door.

Each release's notes, on the [Releases](https://github.com/FragsAreUs/RFA-Mod/releases) page, list what's new and what's known to be wrong.
