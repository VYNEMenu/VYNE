# Changelog

## 1.0.9

*New*
- **NPC clothes, hair and tattoos on cnf (Windows)**: the clothes, full outfits, hairstyles and tattoos of the people in the game, in the game's own wardrobe, hair salon and tattoo shop. With the tabs **NPC**, **NPC Outfits**, **Retro Characters**, **Extras** and **Search**. Nothing of the game is downloaded: the installer makes them from your own game, which takes a few minutes. They are based on [Leonida Outfitters](https://github.com/SirReborn/leonida-outfitters) by SirReborn, used with permission. For story mode.
- **Unlock all map markers** and **Every place on the map**: World > Map, or the quick command `allmarkers`.
- **Object Dropper**: objects that people can use, like a seat or a sink, have a **Scripts** badge.

*Changed*
- **Hair**: hairstyles made for women also fit men, and the other way around.
- **Wardrobe, hair salon and tattoo shop opened anywhere**: lamps light you up where it is dark.
- **Interiors**: a teleport puts you inside, not on the roof.
- **Throwing**: more things from Items + Money have their throw.
- **Object Dropper**: the lines around an object stay on it.

*Fixed*
- **Remove car tracker** could crash the game.

*Good to know*
- The clothes need the unchanged files of game build 1.0.2.1, 3 GB of free space while they are made and about 550 MB after that. Without that, VYNE is installed without them.
- They are for cnf on Windows for now. The other builds and Linux come later.
- Not all of this is tried in the game yet. Tell us in the [issues](https://github.com/VYNEMenu/VYNE/issues) what does not work.

## 1.0.8

*New*
- **cnf**: VYNE is tested on [cnf](README.md#install-guide) on Windows, and both installers know it: `INSTALL-VYNE.cmd` on Windows and `LINUX-ONLY.sh` on Linux. They find cnf or take its folder. No files of cnf are changed.
- **Mechanic, wardrobe, tattoos and hair salon open where you are**, also from inside a vehicle. You don't have to stop the car for the mechanic.
- **Tools you can use**: 31 tools that do a real job, like the leaf blower, garden hose, jackhammer, welding torch, pressure washer and fishing rod. They are under Player > Items + Money, see the [docs](docs/player.md#tools-you-can-use).
- **Everything you can hold**: all things you can hold, sorted by kind, on the same page.
- **Bodycam**: the view and the weapon move as with a body camera, without a logo, a fisheye or other lens effects. With **Always aim down sight**, and the quick command `bodycam`.
- **Object Dropper**: takes the place of the old Place objects page. A browser with a 3D picture of every object: drag one into the world, then move, turn and resize it with handles. Hold Ctrl for steps.

*Changed*
- **Race markers**: your car faces the right way at a checkpoint, and drives through it so that it counts.
- **License Plate** in the mechanic menu: the camera shows the back plate while you type.
- **Wardrobe**: always the full one, also in the chapters where the game has a small one.
- **Photo Studio**: you see the rain fall while time runs, and with its menu hidden D-pad up / down changes the field of view and left / right the camera speed.
- **Orbital strike** leaves cracks in the ground every time.

*Fixed*
- Crashes when you spawn cars, become another character, or load a save.
- Money for BuckMe was not taken by the game.
- **Esc** leaves Freecam2.
- **Flip** is checked and tried again.
- Hair moved strangely in the Photo Studio while time runs.

*Good to know*
- Not all of this is tried in the game on every build yet. Tell us in the [issues](https://github.com/VYNEMenu/VYNE/issues) what does not work.
- On Linux, cnf runs the Windows version of VYNE through Proton. We tested that the files load there, but nobody has played with it yet: tell us how it goes. Start the game with `launch-vyne.sh`, which the installer puts next to `launch.sh`.

## 1.0.7

*New*
- **Place objects in Freecam2**: put objects down where you look, then move, turn, tilt, copy or remove them. Turn on **Place and edit objects** under Misc > Free camera or Spawn > Place objects. The keys are in the [docs](docs/spawn.md#place-objects).
- **Mission marker also does races**: the same button takes you to the next checkpoint of a race, in the order of the race, then to the finish. Outside a race it also finds the places where races start. The automatic switch does the same.
- **Rain keeps falling** in the Photo Studio while time is frozen, with a switch.

*Changed*
- **Mechanic menu**: the area around you stays loaded when you open it far from a shop.
- **Objects** that the game has not loaded are loaded by force.

*Fixed*
- The game could crash after spawning about 4 cars. Cars now give their memory back. If it still happens, send us `shvi.log`.
- **Set on wheels** and **Auto flip** did not always flip the car. They now check it and try again, and also work on your car after you got out.
- **No idle camera** did not stop the idle camera.
- **T** did not start time again in the Photo Studio, and the menu could not be used well there.

*Good to know*
- Most of this is not tried in the game on every build yet. Tell us in the [issues](https://github.com/VYNEMenu/VYNE/issues) what does not work.

*Linux*
- Port 1.0.7-pengvin.1 with all of the above. The tornado, the cracks, the orbital strike, the portals and the glow did not show on Linux in 1.0.6: now they are drawn in the game's own picture. This fix was made and tried in the game by a Linux player. They need a graphics card with Vulkan 1.3.
- **PengVIn:** open Mods > Browse in the launcher and update VYNE there, or run `bash LINUX-ONLY.sh` from the new zip.

## 1.0.6

*New*
- **Teleports**: every place in one list, with a search and a category you change with Left and Right. **Teleport to mission marker** is new too, and both have an automatic switch in **Quick**.
- **Your own scripts**: write a small Lua file and it gets its own rows in the menu, also on the main tabs. See the [addon guide](docs/addons.md). Two examples are included.
- **Throw your gun** with G (switch it on first) and it comes back to your hand.
- **Portal gun**: a blue and an orange portal. Walk or drive in one and you come out of the other.
- **Pets**: call one of 25, tell it to follow, sit, stay or attack. They defend you.
- **Tornado, earthquake and orbital strike**, each with its own strength.
- **Bank vaults** open when you come near, with a switch for no alarm.
- **Water, sky and sun colours** in Weather. They are off until you pick one.
- **Street names**: shows the street you are on.
- **Always know safe codes** (Player Mods).
- **Arrows on the road** to your waypoint, from [Route Arrows](https://github.com/SpysyWeeb/route-arrows) by SpysyWeeb.
- **Driving cameras** (10 of them), **No idle camera** and **Vehicle size**.
- **Autopilot speed**, and a switch to skip red lights and overtake.
- **Focus vision**: people glow through walls, with your own colours for people, police, enemies and players. It takes the place of the old body highlight.
- **World gravity** is on the World page.
- The glow, the cracks, the portals, the beam and the tornado are smooth and have real depth, and VYNE draws them itself: Larp, Vodka, LMB and Warp do not have to know them.

*Changed*
- Every button has a small Enter sign.
- **Left and Right change the category** from every row of a list, so you don't have to go back up.
- **Fast shooting** throws grenades, molotovs and other throwables at once, and you see the real one fly.
- Cars load in the background, so a car that is not ready does not stop the menu.
- The time rows follow the game's clock.
- The map pages are one page, **IPL Menu**, and the places are together under **Teleports**.
- The EXPERIMENTAL badge is gone from things that are known to work.

*Fixed*
- Car jump moved the car backwards, and horn boost could stop it.
- `delveh` did not always take the car you were in.
- Unique guns can be changed in the gun shop, with their attachments. Parts only go on when you press them, not when you pass over them.

*Removed*
- Superman fly, vehicle convoy, the Trains page, saved position slots (use Saved locations), explosive and fire bullets, tranquilizer rounds, weapon look and dirt, and the Weapon editor page. The Gun Editor stays.

*Good to know*
- VYNE draws the Focus vision glow, the cracks in the ground, the portals, the orbital beam and the tornado itself, so they do not need a special build on Windows. The first time takes a few seconds. This is new and not yet tried in the game on every build: tell us if something looks wrong on yours.
- Many of the new features have not been tried on every build. Tell us in the [issues](https://github.com/VYNEMenu/VYNE/issues) what does not work.

*Linux*
- Port 1.0.6-pengvin.1 with all of the above, the arrows on the road and the drawn effects (glow, cracks, portals, beam and tornado) included. The effects need a graphics card with Vulkan 1.3. It is tested outside the game only.

## 1.0.5

*New*
- **Tested on Warp** 0.1.5, and the Windows installer knows it: give it the folder that has `Play.exe` in it.
- **My own cars** and **My own guns**: everything the game keeps as yours, with a way to remove each one. A car you own can also be spawned from the list, with its own look and plate.
- **License Plate tab in the mechanic menu**, with every plate in the game. When you type the plate text you see it change on the back of the car.
- **Driving, redone**: speeds in km/h, horn boost with its own strength, car jump on the handbrake, and real car guns that you pick in the weapon wheel.
- **Save the driving options per car**: they come on by themselves when you get in.
- **Refuel** and **Repair (keep deformation)**.
- **Pay 'n' Spray takes any vehicle**, next to Any mechanic takes any vehicle. With either one on, they also take your car while you are wanted.
- **Add to Buck Me**: puts money on your Buck Me account.
- 2 new quick commands: `owngun` and `buckme`.

*Changed*
- **Guns from the menu are only borrowed**, so they no longer fill up the guns you own. **Make the gun in my hand my own** keeps one, and **Keep guns you find** keeps the ones you pick up in the game.
- **Parts from other cars** fit much better, have real names, and show on the car while you go through them. Only **Apply** keeps a part, and the same button then says **Remove**.
- Normal mechanics sell what the game gives them. Everything is unlocked only in your own mechanic menu.
- Save & Load is now in Misc. The Tuning page is gone: its switches are in Vehicle Options, and the rest is in the mechanic menu.
- While the menu is open, the arrow keys and the D-pad only move the menu.
- **Saved cars** and **My own cars** are at the bottom of Vehicle, just above Repair vehicle.

*Fixed*
- Saved cars could be missing from the list, and settings were not saved by themselves.
- A second spoiler, a truck bed or a turret could appear on a car while you looked through parts, and some parts could not be taken off.
- Freecam2 could leave you stuck after you switched it off.
- Police did not come back after you switched Never wanted off.
- Every car said it had no tracker. Now only cars from the menu and cars you cleaned have none.
- Spawning a vehicle could be refused in busy places.
- Allow stealing cars unlocked every car on the map. Now it is only near safehouses.
- With Allow weapons anywhere off, a gun could stay in your hands near a safehouse.
- Pointing at a gun in the wheel and letting go now equips it.
- `delveh` now also removes the vehicle you are in.

*Updated on 30 December 2026, still 1.0.5.* Download it again if you got 1.0.5 before this:
- Remove in **My own cars** did nothing. It now takes the car away.
- Pressing Enter twice to remove something moved the marker to the top of the list. It now stays on its row.
- Mechanics and Pay 'n' Spray also take your car while you are wanted (see above).
- The menu keeps its place when it refreshes. Before, removing a hotkey could leave you on the Remove button of the next one, and renaming a loadout could open another one.
- Left and Right only change the row you are on.
- The Home search finds rows deeper in the menu, and keeps your search when the menu refreshes.

The last three are made by [Lumice](https://github.com/Lumice) ([pull request 1](https://github.com/VYNEMenu/VYNE/pull/1)). Thank you!

*Linux*
- Port 1.0.5-pengvin.3 with all of the above except the Warp part, which is for Windows.

## 1.0.4

*New*
- **Mechanic, parts from other cars** (Custom tab): put parts from other vehicles on yours, with car weapons, turrets and protection. They are moved to fit your car. Press the same part again to take it off, or use Remove.
- **Free camera** (Misc): the game's own Photo Studio without its limits. H shows its buttons and T freezes time. **Freecam2** keeps the game running, with a speed you set with the mouse wheel or the D-pad.
- **Hide the HUD** (Misc).
- **Weather sliders**: fog, rain, clouds, wind, lightning and more.
- **Vehicle Spawner by type**, with English names, and **Repair vehicle** and **Make this car your own** in Vehicle.
- **Freeze karma** (Player Stats) keeps the criminal profile as it is.
- **Keep your guns**: every gun you have becomes your own.
- **Animals can hold and fire guns.** Dead animals can be carried and put in your last vehicle.
- **Super attack** and **Super throw**.
- **Saved body shapes**, and body sliders with bigger limits.
- **Addons** (Misc): shows the other `.asi` mods and VISE scripts it finds, with a switch for each. Windows only.
- 13 new quick commands, such as `giveitem`, `remove`, `freecam2`, `hidehud`, `fog` and `rain`. All of them are in the [docs](docs/quick-commands.md).

*Changed*
- While you type in the menu or the quick bar, no key does anything in the game.
- The mechanic has lamps only where it is dark, and a brightness slider.
- Allow weapons anywhere also covers bombs inside buildings and safe areas, and Shoot anyone covers story and mission people.

*Fixed*
- God mode could stay on after you switched it off.
- Turning into other characters again and again could crash the game.
- Gun shop: default look, wraps, unique stats, and bundles that could not be picked.
- Skipping the mission you are in now copies your saves first, and is not done if that fails.

*Linux*
- Port 1.0.4-pengvin.1 with all of the above except the Addons page. Thanks to Joshuu for the review fixes in 1.0.3-pengvin.2.

## 1.0.3

*New*
- **Parts from uniques** (Weapons > Gun Editor): put single parts of a unique gun on your own gun of the same kind, for example only its magazine.

*Changed*
- **Save everything automatically** is on from the start. You can turn it off in Settings.

*Fixed*
- Gun shop: the unique or parts you pick stay on when you go back to the list and when you leave the shop.
- Gun shop: every part in a bundle is now unlocked, so all bundles should be for sale. If one still isn't, please send `shvi.log` from the VYNE folder.
- Save & Load shows what it last saved or loaded.
- Swapping guns on the weapon wheel answers faster, and the normal wheel comes up if the swap page does not.

*Linux*
- VYNE now runs on Linux with PengVIn. See [Linux](README.md#linux) in the install guide.
- `VYNE-Release.zip` is now for Windows and Linux. On Linux, run `LINUX-ONLY.sh` in it. Nothing has to be built on most systems.
- The wardrobe, gun shop and mechanic should now open when another mod, such as Wasted Extender or Villain Wear, changes the same parts of the game. Before, the mechanic said "NOT READY".

## 1.0.2

*LMB*
- VYNE now runs on LMB (LarpMoreBetter 0.9.0). The installer finds LMB, puts VYNE in its `mods` folder and leaves your other mods alone. VISE is not needed there. In the LMB launcher, leave Clean Session off.

*New*
- **Gun shop from anywhere**: the game's own gun shop screen, right where you are and free. You can modify any gun without buying it. It has a Your Guns tab and a Uniques tab, and you choose if guns go to your loadout or your stash.
- **Items + Money** (Player): over 1,600 items in 16 kinds with search, such as collectibles, memberships, food, contraband and hunted animals. You can hold items in your hands in 17 ways. Food goes in your hand and is only eaten when you click.
- Jewelry, drugs and cash come in one stash bag on your back, which keeps its things. There is a button to take it off.
- Carry up to 9999 of the things that stack, throwables too. Rows show how many you have.
- **Weapon Spawner by kind**: pistols, SMGs, shotguns and so on, with one search for all of them. Uniques and Standouts have a gold star and the word behind the name.
- **More ammo types**: flamethrower, fireballs, rockets, fireworks, flashbangs and smoke, and a slider for the size.
- Full Auto and Fast shooting work with throwables.
- The gravity gun brings things closer or further away with the mouse wheel or the D-pad.
- The mechanic menu has a Custom tab with Max Out Vehicle, and Open Mechanic Menu is the first row of Vehicle.
- Remove tracker, Auto Remove Tracker and Spawn without a tracker.
- Clear beach water when the sea is on land. Swamps and lakes keep their own water.
- Controller: RB + D-pad Up opens the menu (it was RB + D-pad Left) and you can change it. Hotkeys can be buttons held together.
- Save everything automatically, a switch for coordinates, and messages only when something goes wrong.
- A tip under the descriptions, and Take pictures of the menu in Settings.
- New commands: `gunshop` and `pictures`.

*Changed*
- Player, Vehicle and the home page are in a new order with fewer tabs. The same features are still there.
- The docs have every new feature.

*Fixed*
- The black screen some people had while the game was starting. If you still get it, please send `start.log` and `shvi.log` from the VYNE folder.
- Black water on flooded land.
- The Map row in the pause menu staying grey, and M not opening the map.
- Moving through the menu with the D-pad opened the phone.
- Tyres that could not be put on in the mechanic menu.
- The car driving off while you try engines in the mechanic menu, and the camera leaving the wheels.
- The camera sitting inside big wheels, such as on monster trucks.
- The empty slot on the weapon wheel now puts your long gun away.
- Criminal profile and relationship rows now change right away.
- Telekinesis on people with a helmet: the helmet comes off first.
- A freeze when a big animal grabbed someone.

## 1.0.1
- Fixed telekinesis: with your hands empty, clicking while you hold someone pulled out your gun instead of blowing their head up. It happened when Weapons anywhere was on.
- Fixed fly mode glitching and turning you around in water. Turning is smoother in vehicles too.
- The Online section is not part of this version.
