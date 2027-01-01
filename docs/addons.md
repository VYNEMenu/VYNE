# VYNE Addons: the guide

There are two kinds of addons:

| Kind | File | Folder | What it is for |
|---|---|---|---|
| **Script** | `.lua` | `VYNE\scripts` | Your own buttons, switches and menus. Easy to write, no tools needed |
| **Plugin** | `.asi` | `VYNE\addons` | Finished mods made by other people, or made in C++ |

Both are in the menu under **Misc > Addons**. The `VYNE` folder is where the installer put VYNE: in `plugins` for VISE, in `mods` for LMB and Warp. On Linux scripts go in `.pengvin/data/vyne/scripts`, and `.asi` files do not work.

---

## Your first script

1. In the menu, open **Misc > Addons > Scripts** and press **Open the scripts folder**.
2. Make a new text file there and call it `my first.lua`. The name must end in `.lua`, not `.lua.txt`.
3. Put this in it and save:

```lua
name("My first script")
place("Home")

button("Say hello", function()
    notify("Hello!")
end)
```

4. It is now in the menu. Nothing has to be restarted: save the file again and the menu reads it again within a few seconds.

You can switch every script on and off on its own page in **Misc > Addons > Scripts**. Two examples are already there, switched off: `example.lua` and `example menu.lua`.

---

## Putting rows in the menu

| Write this | What you get |
|---|---|
| `name("My script")` | The name in the menu |
| `section("Heading")` | A heading |
| `text("Just a line")` | A line to read |
| `button("Label", function() ... end, "hint")` | A button |
| `toggle("Label", false, function(on) ... end, "hint")` | A switch, off at the start |
| `slider("Label", least, most, start, step, function(v) ... end, "hint")` | A number to change |
| `choice("Label", {"A", "B"}, 1, function(nr, text) ... end, "hint")` | A list to pick from |
| `page("Name")` | The rows after this go on a page of their own |
| `page()` | Back to the first page |

The function and the hint can be left out.

**Reading a row:** keep it in a name and call it.

```lua
local on = toggle("Boost", false)
local n  = slider("Power", 5, 60, 20, 5)

if on() then notify("Power is " .. n()) end
```

A choice gives two things: the number, then the text. Switches, sliders and choices are remembered for the next start.

### Where your menu goes

| Write this | Where it goes |
|---|---|
| *(nothing)* | Only in Misc > Addons > Scripts |
| `place("Home")` | A page of yours on the home page |
| `place("Vehicle")` or `place("Vehicle > Driving")` | A page of yours on that page. Up to 10 places |
| `into("Vehicle > Driving")` | The rows after this go **straight onto** that page |
| `into("Home")` | The rows after this go straight onto the home page |
| `into()` | Back to your own page |

Write the page names exactly as the menu shows them, with `>` between them. Capitals don't matter.

---

## Time and keys

| Write this | What it does |
|---|---|
| `onTick(function() ... end)` | Runs all the time, every picture |
| `every(5, function() ... end)` | Runs every 5 seconds |
| `after(2, function() ... end)` | Runs once, in 2 seconds |
| `clock()` | Seconds, for measuring time |
| `keyDown("B")` | True while the key is held |
| `keyPressed("F9")` | True once for each press |

**Keys:** letters, numbers, `F1` to `F24`, `space` `shift` `ctrl` `alt` `tab` `enter` `backspace` `up` `down` `left` `right` `insert` `delete` `home` `end` `pageup` `pagedown` `mouse1` `mouse2` `mouse3`.

Keys do nothing while you type in the menu. VYNE uses F4 to F8 itself.

---

## You

| Write this | What it does |
|---|---|
| `player.pos()` | Where you are: `p.x` `p.y` `p.z` |
| `player.teleport(x, y, z)` or `player.teleport(p)` | Takes you there |
| `player.heading()` / `player.heading(90)` | Read or set the way you face |
| `player.health()` / `player.health(200)` | Read or set your health |
| `player.inVehicle()` | True in a vehicle |
| `player.shooting()` | True while you shoot |
| `player.aimPos()` | The place you aim at, or `nil` |
| `player.ped()` `player.vehicle()` | You and your vehicle, for `entity` and `native` |

## Vehicles

These work on the vehicle you are in, except `spawn`.

| Write this | What it does |
|---|---|
| `vehicle.speed()` | km/h |
| `vehicle.repair()` | Repairs it |
| `vehicle.push(forward, up)` | Pushes it, in metres a second |
| `vehicle.spawn("Banshee")` | Spawns one by its name |

## People and vehicles around you

| Write this | What it does |
|---|---|
| `entity.nearby("people", 30)` | A list of who is within 30 m. Also `"vehicles"`. At most 300 m |
| `entity.exists(e)` | Is it still there? |
| `entity.pos(e)` `entity.health(e)` `entity.speed(e)` | Read it |
| `entity.velocity(e)` / `entity.velocity(e, vec(0, 0, 10))` | Read or set how it moves |
| `vec(x, y, z)` | Makes a place or a direction |
| `dist(p, q)` | Metres between two places |

## World

| Write this | What it does |
|---|---|
| `world.explode(p, kind, size)` | An explosion. Kind 0 to 67: 0 grenade, 1 sticky bomb, 2 molotov, 13 smoke, 21 firework, 38 rocket |
| `world.hour()` | The hour, then the minutes |
| `world.street()` | The street, then the area |

---

## Using VYNE from a script

| Write this | What it does |
|---|---|
| `notify("text", seconds)` | A message on the screen |
| `print("text")` | A line in `VYNE\shvi.log`, for finding mistakes |
| `command("fuel")` | Anything you can type in the quick bar (F5) |
| `run("veh.repair")` | Presses a feature. A switch is turned over |
| `set("player.god", true)` | Sets a switch, a number, or a choice (its number, counted from 1, or its text) |
| `get("player.god")` | What it is set to now |
| `save("key", value)` / `load("key", other)` | Keeps a number, a text, true or false for the next start. `other` is what you get when nothing is kept |

The names for `run`, `set` and `get` are in the list at the end.

## Any function of the game

```lua
native("NAME", "what comes back", ...)
```

What comes back is one of `none` `int` `bool` `float` `vec` `entity`.

```lua
local dead = native("IS_ENTITY_DEAD", "bool", player.ped())
```

Write `1.0` for a number with decimals and `1` for a whole one: the game takes them differently.

> **Careful:** a wrong value here can crash the game. This is the one part of a script VYNE can't catch.

---

## Examples to copy

**A speed warning, on the Driving page**

```lua
name("Car tools")
place("Vehicle > Driving")

section("Speed warning")
local on    = toggle("Warn me when I go too fast", false)
local limit = slider("Limit (km/h)", 50, 400, 200, 10)

every(1, function()
    if on() and player.inVehicle() and vehicle.speed() > limit() then
        notify(string.format("Slow down: %.0f km/h", vehicle.speed()), 1)
    end
end)
```

**Launch people, and your car with F9**

```lua
name("Launch pad")
place("Home")

local power = slider("Power", 5, 60, 20, 5)

button("Launch everyone near me", function()
    for i, who in ipairs(entity.nearby("people", 30)) do
        entity.velocity(who, vec(0, 0, power()))
    end
end)

onTick(function()
    if keyPressed("F9") and player.inVehicle() then vehicle.push(power(), power() / 2) end
end)
```

**Keep your own places**

```lua
name("My places")
place("Teleport")

local spots = load("count", 0)
button("Keep this place", function()
    local p = player.pos()
    spots = spots + 1
    save("count", spots)
    save("x" .. spots, p.x) save("y" .. spots, p.y) save("z" .. spots, p.z)
    notify("Place " .. spots .. " kept")
end)
local nr = slider("Place number", 1, 50, 1)
button("Go there", function()
    local n = nr()
    if load("x" .. n) == nil then notify("Nothing kept under that number") return end
    player.teleport(load("x" .. n), load("y" .. n), load("z" .. n))
end)
```

---

## When something goes wrong

- The script's page shows **ERROR** and the last error, with the line number.
- A script that fails three times is switched off. Fix it, save it, and switch it on again.
- A loop that never ends is stopped, the game keeps running.
- The language is written like Lua, but it is VYNE's own small version. There is no `require`, `io`, `os`, coroutines, metatables or `goto`, and `string.find` looks for plain text.
- At most 600 rows, 60 pages and 100 jobs (`onTick`, `every`, `after`) for each script.

---

## Plugins (.asi)

1. Put the `.asi` file in `VYNE\addons`. Make the folder if it isn't there.
2. Restart the game. VYNE starts them when it starts itself.
3. **Misc > Addons** shows each one and whether it is running. Plugins in your other mod folders are listed there too.

- Switching one off adds `.off` to its file name. It takes effect at the next start.
- If the game crashes while a plugin is starting, VYNE switches that plugin off for you.
- Plugins made for **VISE** belong in VISE's own `plugins` folder.
- Plugins made for GTA 5 don't work.

> A plugin can do anything a program can. Only use ones from people you trust.

---

## Feature names for run, set and get

**Button**: `run("name")`. **Switch**: `run`, or `set("name", true)`. **Number** and **List**: `set("name", value)`.


### Player

**Player Mods**

| Name | What it is | Kind |
|---|---|---|
| `player.god` | Invincible | Switch |
| `player.heal` | Heal | Button |
| `player.vitals` | Restore all vitals (health, armour, ...) | Button |
| `player.keepvitals` | Keep all vitals full | Switch |
| `player.maxhealth` | Max health | Number |
| `player.regen` | Health recharge multiplier | Number |
| `player.vpstamina` | Infinite stamina (game flag) | Switch |
| `player.breath` | Unlimited breath underwater | Switch |
| `player.abilityfull` | Infinite ability | Switch |
| `player.proofs` | All damage proofs | Switch |
| `player.onlyplayerdamage` | Only damaged by player | Switch |
| `player.noragdoll` | No ragdoll | Switch |
| `player.clean` | Clean blood and water | Button |
| `player.extinguish` | Put out fire on player | Button |
| `player.suicide` | Suicide | Button |
| `player.safecodes` | Always know safe codes | Switch |

**Player Mods > Movement**

| Name | What it is | Kind |
|---|---|---|
| `mny.superrun` | Super run (sprint) | Switch |
| `mny.superswim` | Super swim (sprint in water) | Switch |
| `player.nocollision` | No collision | Switch |

**Player Stats**

| Name | What it is | Kind |
|---|---|---|
| `story.crimfreeze` | Freeze karma: the criminal profile stays as it is | Switch |
| `story.irrstage` | Irredeemable stage (1 warning ... 2 irredeemable ... 5) | Number |
| `story.irrread` | Show the irredeemable stage the game has now | Button |
| `story.relationship` | Relationship level (Jason & Lucia) | List |
| `stat.bond` | Jason and Lucia relationship (0 to 100) | Number |
| `stat.show` | Show my stats | Button |
| `stat.sleep` | Hours since you slept (28 = tired) | Number |
| `stat.food` | Hours since you ate (48 = hungry) | Number |
| `stat.fresh` | Fully rested and fed | Button |
| `stat.weight` | Weight level | Number |
| `stat.muscle` | Strength level | Number |
| `stat.cardio` | Cardio level | Number |
| `stat.focus` | Focus level | Number |
| `stat.stamina` | Stamina now (1 = full) | Number |
| `stat.drain` | Stamina use speed (0 = never drops) | Number |
| `stat.refill` | Stamina refill speed | Number |
| `stat.heal` | Health refill speed | Number |
| `stat.drunk` | Drunk amount | Number |
| `stat.dirt` | Clothes dirt | Number |
| `stat.clean` | Wash yourself | Button |
| `player.vitalindex` | Vital index | Number |
| `player.vitalvalue` | Set that vital (fraction of max) | Number |

**No Restrictions**

| Name | What it is | Kind |
|---|---|---|
| `player.safecars` | Allow stealing cars near safehouses | Switch |
| `player.safearms` | Allow weapons anywhere (safehouses, before the story gives them) | Switch |
| `player.shootany` | Shoot anyone (story, mission people and allies too; only you stay safe) | Switch |

**Avatar Editor**

| Name | What it is | Kind |
|---|---|---|
| `player.wardrobeopen` | Wardrobe | Button |
| `player.wardrobeall` | Unlocked All Wardrobe | Button |
| `shop.hair` | Hair & makeup (the game's own screen, opens where you are) | Button |
| `shop.tattoo` | Tattoos (the game's own screen, opens where you are) | Button |
| `mask.keep` | Keep my mask on everywhere | Switch |
| `mask.off` | Mask on / off | Button |
| `groom.nailsoff` | Take nails off | Button |
| `groom.hairoff` | Take body hair off | Button |
| `player.sweat` | Sweat | Number |
| `player.closeuiapps` | Close game menus (if a screen is stuck) | Button |

**Avatar Editor > Hair & colours (live)**

| Name | What it is | Kind |
|---|---|---|
| `looks.scan` | Live looks: find every hairstyle / hair colour / makeup your game has | Button |
| `looks.cat` | Live looks: category | List |
| `looks.item` | Live looks: pick (puts it on live) | List |
| `looks.search` | Live looks: search (type a word) | Button |

**Avatar Editor > Every clothing item**

| Name | What it is | Kind |
|---|---|---|
| `player.outfitcat` | Clothing category | List |
| `player.outfititem` | Clothing item (Enter: wear it) | List |
| `player.outfitoff` | Take off that clothing category | Button |
| `player.outfitnaked` | Take off all clothes (keeps body, hair and facial hair) | Button |
| `player.outfitreset` | Back to the clothes I had on | Button |
| `player.browseclothes` | Clothes browser with live preview (F6) | Button |
| `player.outfitrescan` | Look for clothing items again (after a game update) | Button |
| `player.ownallclothes` | Own every clothing item for good (wardrobes; backs up your saves first) | Button |

**Avatar Editor > Body shape**

| Name | What it is | Kind |
|---|---|---|
| `body.back` | Back to how I was | Button |
| `shape.fat` | Body fat (every fat slider together) | Number |
| `shape.muscle` | Muscle (every muscle slider together) | Number |
| `body.build` | Story body | List |
| `body.buildgo` | Apply that story body | Button |
| `body.preset` | Whole body from | List |
| `body.presetgo` | Apply that whole body | Button |
| `body.dropown` | Take off the character's own body first | Switch |

**Avatar Editor > Size and visibility**

| Name | What it is | Kind |
|---|---|---|
| `mny.height` | Height in cm (180 = normal) | Number |
| `mny.scale` | Size (1 = normal, 0.35 tiny, 3 giant) | Number |
| `player.invisible` | Invisible | Switch |
| `player.alpha` | Opacity | Number |

**Change character**

| Name | What it is | Kind |
|---|---|---|
| `player.storyjason` | Become Jason | Button |
| `player.storylucia` | Become Lucia | Button |
| `player.pedsearch` | Search a ped (type a name, Enter turns you into it) | Button |
| `player.becomeback` | Back to yourself | Button |

**Change character > Character**

| Name | What it is | Kind |
|---|---|---|
| `player.playas` | Play as | List |
| `player.becomepick` | Become a ped (pick, then Enter) | List |
| `player.beast` | Animals can attack (attack button) | Switch |
| `player.beastguns` | Animals can hold and fire guns | Switch |
| `player.accuracy` | Accuracy | Number |
| `player.possessed` | Possessed (you, as you look now) | Switch |
| `player.possessedscreen` | Possessed: the ritual's screen effect | Switch |

**Animations**

| Name | What it is | Kind |
|---|---|---|
| `mny.anim` | Animations: animation (141) | List |
| `mny.animsearch` | Animations: search (type a word) | Button |
| `mny.animplay` | Animations: play | Button |
| `mny.animstop` | Animations: stop | Button |
| `mny.animloop` | Animations: loop (off = the clip's own setting) | Switch |
| `mny.animupper` | Animations: upper body only (walk while playing) | Switch |
| `mny.animhold` | Animations: hold the last frame | Switch |
| `mny.animnpc` | Animations: play on the nearest person instead | Switch |
| `leo.scengroup` | Scenes: 1. kind | List |
| `leo.scen` | Scenes: 2. scene (Enter plays it) | List |
| `leo.scensearch` | Scenes: search this kind (type a word) | Button |
| `leo.scenstop` | Scenes: stop | Button |

**Animations > Moves and reactions**

| Name | What it is | Kind |
|---|---|---|
| `mny.walk` | Walk style (0 = your own, then the styles your character has) | Number |
| `mny.drunkwalk` | Drunk walk (stagger side to side while walking) | Switch |
| `mny.superpunch` | Super attack (what your punch, slap or kick hits flies away) | Switch |
| `mny.superthrow` | Super throw (weapons, people, bottles: what you throw flies far) | Switch |
| `mny.ragdoll` | Fall over (ragdoll) | Button |
| `mny.nohitreact` | No hit reactions (no flinching or stumbling when hit) | Switch |
| `mny.stealth` | Stealth shield (cameras and witnesses do not report you) | Switch |
| `mny.scenario` | Do what this spot offers (sit, lean, smoke... within 35 m) | Button |

**Animations > Facial expressions**

| Name | What it is | Kind |
|---|---|---|
| `anim.face` | Expression (names from GTA V; some may do nothing) | List |
| `anim.faceoff` | Normal face | Button |

**Items + Money**

| Name | What it is | Kind |
|---|---|---|
| `item.search` | Search all items | Button |
| `player.cashamount` | Cash amount ($) | Number |
| `player.givecash` | Give cash: amount above | Button |
| `player.givebuck` | Add to Buck Me: amount above | Button |
| `item.past` | Go past the game's limits | Switch |

**Wanted level**

| Name | What it is | Kind |
|---|---|---|
| `player.clearwanted` | Clear wanted level and police | Button |
| `player.clearheat` | Remove heat level (red police) | Button |
| `player.keepheatoff` | Keep heat off | Switch |
| `player.vpnowanted` | Never wanted: police ignore crimes | Switch |
| `player.setwanted` | Set wanted level (up to 6 stars) | Number |
| `player.maxwanted` | Max wanted level | Number |
| `player.ignored` | Everyone ignores player | Switch |
| `player.policeignore` | Police ignore player | Switch |

### Vehicle

**Driving > Speed & power**

| Name | What it is | Kind |
|---|---|---|
| `veh.accel` | Acceleration (x the car's own) | Number |
| `veh.power` | Engine power boost | Number |
| `veh.toppower` | Top speed change, percent | Number |
| `veh.brakes` | Brakes (x the car's own) | Number |
| `veh.grip` | Super grip (no sliding, a little downforce) | Switch |

**Driving > Speed & power > Nitro and boost**

| Name | What it is | Kind |
|---|---|---|
| `veh.nitro` | Nitro: hold Left Shift or the horn | Switch |
| `veh.nitropower` | Nitro strength | Number |
| `veh.boost` | Boost now | Button |
| `veh.boostkmh` | Boost button speed (km/h) | Number |

**Driving > Speed & power > Speed limit**

| Name | What it is | Kind |
|---|---|---|
| `veh.nolimit` | No top speed limit | Switch |
| `veh.maxkmh` | Top speed limit (km/h) | Number |
| `leo.speedo` | Speedometer | Switch |

**Driving > Speed & power > Engine and driver**

| Name | What it is | Kind |
|---|---|---|
| `veh.engine` | Engine running | Switch |
| `veh.stop` | Stop dead | Button |
| `veh.launch` | Launch upwards | Button |
| `veh.seatbelt` | Never fall off or fly out | Switch |

**Driving > Handling**

| Name | What it is | Kind |
|---|---|---|
| `mny.grip` | Tyre grip (1 = normal) | Number |
| `mny.drift` | Drift mode (low grip) | Switch |
| `veh.steerbias` | Steering bias | Number |
| `veh.handbrake` | Handbrake | Switch |
| `mny.superbrake` | Super brake (your brake pedal stops the car at once) | Switch |

**Driving > Handling > Gravity and road hold**

| Name | What it is | Kind |
|---|---|---|
| `mny.vgravity` | Car gravity (9.8 = normal) | Number |
| `veh.nogravity` | No gravity | Switch |
| `mny.sticky` | Sticky tyres (hold the road while accelerating) | Switch |
| `mny.downforce` | Super downforce (drive on walls and ceilings) | Switch |

**Driving > Handling > Copy to another car**

| Name | What it is | Kind |
|---|---|---|
| `veh.handcopy` | Copy handling from this car | Button |
| `veh.handpaste` | Paste handling onto this car | Button |
| `veh.handdrift` | Copy handling: drift tune (drift cars) | Button |

**Driving > Horn Boost, Jumps & Car Guns**

| Name | What it is | Kind |
|---|---|---|
| `mny.hornboost` | Horn boost (faster while the horn sounds) | Switch |
| `veh.hornpower` | Horn boost strength | Number |
| `mny.carjump` | Car jump (tap the handbrake) | Switch |
| `veh.jumppower` | Car jump height | Number |
| `leo.hop` | Bunny hop | Button |
| `mny.jumparound` | Bouncy car (your car hops by itself) | Switch |

**Driving > Horn Boost, Jumps & Car Guns > Flip, burnout, freeze and hide**

| Name | What it is | Kind |
|---|---|---|
| `veh.autoflip` | Auto flip back onto the wheels | Switch |
| `veh.flip` | Set on wheels | Button |
| `veh.burnout` | Burnout | Switch |
| `leo.vfreeze` | Freeze vehicle | Switch |
| `veh.invisible` | Invisible vehicle | Switch |

**Driving > Autopilot**

| Name | What it is | Kind |
|---|---|---|
| `leo.drivewp` | Drive to the waypoint (you must be the driver) | Button |
| `leo.drivewander` | Drive around on its own | Button |
| `leo.drivestop` | Stop the autopilot | Button |
| `auto.speed` | Autopilot speed (km/h) | Number |
| `auto.skip` | Autopilot skips red lights and overtakes | Switch |

**Driving > Road arrows**

| Name | What it is | Kind |
|---|---|---|
| `w8.route` | Arrows on the road to your waypoint | Switch |
| `w8.routecol` | Arrows: colour | List |
| `w8.routesize` | Arrows: size | Number |
| `w8.routeopacity` | Arrows: see-through (%) | Number |

**Driving > Cameras**

| Name | What it is | Kind |
|---|---|---|
| `w8.drivecam` | Driving camera | List |
| `w8.noidle` | No idle camera | Switch |

**Driving > Vehicle size**

| Name | What it is | Kind |
|---|---|---|
| `w8.vsize` | Vehicle size (%, 100 = normal) | Number |

**Driving > Condition**

| Name | What it is | Kind |
|---|---|---|
| `veh.clean` | Wash | Button |
| `veh.fixtyres` | Fix tyres | Button |
| `veh.refuel` | Refuel | Button |
| `veh.inffuel` | Infinite fuel | Switch |
| `veh.bursttyres` | Burst tyres | Button |
| `veh.extinguish` | Put out fire on vehicle | Button |
| `veh.explode` | Explode | Button |
| `veh.wreck` | Wreck body (beat it up; Fix undoes it) | Button |
| `veh.delete` | Delete | Button |

**Protection**

| Name | What it is | Kind |
|---|---|---|
| `leo.bptyres` | Bulletproof tyres | Switch |
| `veh.god` | Indestructible | Switch |
| `veh.ghost` | No contact (pass through cars) | Switch |
| `veh.repair` | Repair vehicle | Button |
| `veh.repairkeep` | Repair (keep deformation) | Button |
| `veh.autorepair` | Auto repair | Switch |
| `leo.novisdmg` | No visual damage | Switch |
| `leo.wheels` | Wheels cannot break | Switch |

**Vehicle Options**

| Name | What it is | Kind |
|---|---|---|
| `veh.spawninside` | Spawn inside the vehicle | Switch |
| `veh.spawnclean` | Spawn without a tracker | Switch |
| `veh.delprev` | Delete my previous spawned vehicle | Switch |
| `veh.tracker` | Remove tracker | Button |
| `veh.autotracker` | Auto Remove Tracker | Switch |
| `veh.ejectdriver` | Eject nearest driver | Button |

**Vehicle Options > Mechanic menu**

| Name | What it is | Kind |
|---|---|---|
| `mech.any` | Any mechanic takes any vehicle | Switch |
| `mech.pns` | Pay 'n' Spray takes any vehicle | Switch |
| `mech.allparts` | Every mechanic sells every part (exclusive parts too) | Switch |
| `mech.offparts` | Mechanic: also parts the game switched off (may be unfinished) | Switch |
| `mech.lamps` | Mechanic menu: lamps only where it is dark | Switch |
| `mech.bright` | Mechanic menu brightness (0 = normal) | Number |

**Customize Vehicle > Max out & whole car**

| Name | What it is | Kind |
|---|---|---|
| `mny.maxupgrade` | Max out vehicle (repair, shine, all extras, better grip) | Button |
| `mny.lscmax` | Max out parts (best engine, brakes, gearbox, suspension, body kit) | Button |
| `leo12.maxlook` | Max out nearby cars: look | List |
| `leo12.maxgo` | Max out nearby cars (40 m) | Button |
| `cz.random` | Randomize every part | Button |
| `veh.disguise` | Disguise my car (randomize parts + plate) | Button |
| `cz.stock` | Reset to stock (take all parts off) | Button |

**Customize Vehicle > Shine, neon & lights**

| Name | What it is | Kind |
|---|---|---|
| `mny.gloss` | Shine (wet look) | Number |
| `mny.tint` | Body colour shade | Number |
| `leo.tint` | Car colour | List |
| `leo.rainbow` | Rainbow car | Switch |
| `leo.rainbowspeed` | Rainbow speed (x) | Number |
| `mny.combo` | Factory colour combination | Number |
| `mny.neon` | Neon underglow | Switch |
| `mny.neoncol` | Neon colour | List |
| `mny.neonrainbow` | Rainbow neon | Switch |
| `veh.hlr` | Light tint: red | Number |
| `veh.hlg` | Light tint: green | Number |
| `veh.hlb` | Light tint: blue | Number |
| `veh.hlapply` | Light tint: apply to this car's lights | Button |

**Customize Vehicle > Parts the mechanic doesn't have**

| Name | What it is | Kind |
|---|---|---|
| `cz.scan` | Read this car's parts (fills the list below) | Button |

**Customize Vehicle > Vehicle Controls > Lights**

| Name | What it is | Kind |
|---|---|---|
| `veh.lights` | Lights | List |
| `veh.fullbeam` | Full beam | Switch |
| `veh.interiorlight` | Interior light | Switch |
| `veh.hazards` | Hazard lights | Switch |
| `leo.indl` | Left indicator | Switch |
| `leo.indr` | Right indicator | Switch |
| `mny.lights` | Headlight brightness | Number |

**Customize Vehicle > Vehicle Controls > Doors & windows**

| Name | What it is | Kind |
|---|---|---|
| `veh.locks` | Door locks | List |
| `mny.lock` | Lock the doors | Switch |
| `veh.opendoors` | Open all doors | Button |
| `veh.closedoors` | Close all doors | Button |
| `veh.door0` | Open door: Front left (driver) | Switch |
| `veh.door1` | Open door: Front right (passenger) | Switch |
| `veh.door2` | Open door: Rear left | Switch |
| `veh.door3` | Open door: Rear right | Switch |
| `veh.door4` | Open door: Hood / bonnet | Switch |
| `veh.door5` | Open door: Boot / trunk | Switch |
| `veh.breakdoors` | Break off doors | Button |
| `leo.windown` | Windows: all down | Button |
| `leo.winup` | Windows: all up | Button |
| `leo.winoff` | Windows: remove all | Button |

**Customize Vehicle > Vehicle Controls > Engine & sound**

| Name | What it is | Kind |
|---|---|---|
| `veh.keepengine` | Keep engine on (stays running when you leave) | Switch |
| `veh.alarm` | Alarm | Switch |
| `mny.siren` | Siren (emergency vehicles) | Switch |
| `veh.mutesiren` | Mute siren (lights stay, no sound) | Switch |
| `mny.radiomute` | Radio off for good | Switch |

**Customize Vehicle > Extras**

| Name | What it is | Kind |
|---|---|---|
| `veh.shuffleseat` | Shuffle to next seat | Button |
| `leo8.trattach` | Attach nearest trailer | Button |
| `leo8.trdetach` | Detach trailer | Button |
| `leo10.air` | Drive in air (invisible road; RB raises it, LB lowers it) | Switch |
| `leo10.lift` | Lift car (m) when Drive in air goes on | Number |
| `leo10.water` | Drive on water | Switch |
| `veh.notracker` | Remove car tracker (off the radar) | Switch |
| `veh.driveonwater` | Drive on water | Switch |
| `veh.own` | Make this car your own | Button |
| `veh.warpnearest` | Enter nearest vehicle | Button |

### Weapons

**Ammo, damage and explosions**

| Name | What it is | Kind |
|---|---|---|
| `weapon.infclip` | Infinite ammo (no reload) | Switch |
| `weapon.fullauto` | Full Auto (hold the shoot button, any gun) | Switch |
| `weapon.rapid` | Fast shooting | Switch |
| `weapon.rapidspeed` | Fast shooting: speed (1 normal, 20 instant) | Number |
| `weapon.autorefill` | Keep current weapon full | Switch |
| `weapon.impact` | Ammo type | List |
| `weapon.ammosize` | Ammo type size (1 = normal) | Number |
| `weapon.accurate` | Perfect accuracy | Switch |
| `weapon.slowaim` | Slow motion while aiming | Switch |
| `weapon.launcher` | Car launcher (throws cars you hit) | Switch |
| `weapon.telegun` | Teleport gun (takes you where you shoot) | Switch |
| `leo11.grav` | Gravity gun (aim picks up a car, shoot launches it) | Switch |
| `leo11.power` | Gravity gun: launch power | Number |
| `weapon.telekinesis` | Telekinesis (unarmed: aim lifts a person, attack pops their head) | Switch |
| `weapon.tklaunch` | Telekinesis: launch them instead of the head | Switch |
| `weapon.tkcalm` | Telekinesis: people nearby are not scared | Switch |
| `mny.explmelee` | Explosive punches | Switch |
| `mny.onehit` | One-hit kill | Switch |
| `mny.dmgmult` | Your damage (1 = normal) | Number |
| `weap.dismember` | Full-body dismemberment (guns take off arms and legs, not just heads) | Switch |
| `weapon.refill` | Refill current weapon | Button |
| `weapon.maxammo` | Give all max ammo | Button |
| `weapon.removeammo` | Remove all ammo | Button |

**Weapon Spawner**

| Name | What it is | Kind |
|---|---|---|
| `weapon.equipsearch` | Search weapons / items | Button |
| `weapon.gunshop` | Gun shop here (modify any gun) | Button |
| `weapon.gunshopto` | Guns from the gun shop go to | List |
| `weapon.givealldirect` | Give every weapon | Button |
| `weapon.carryall` | Carry unlimited guns (no one-per-slot limit) | Switch |
| `weapon.wheelswap` | Swap guns on the weapon wheel (hold Tab / LB) | Switch |
| `my.keepweapons` | Keep weapons when changing character | Switch |
| `weapon.ownguns` | Keep guns you find: they become your own (not guns from this menu) | Switch |
| `weapon.ownthis` | Make the gun in my hand my own (saved as yours) | Button |
| `weapon.removeall` | Remove ALL my guns (stash & loadout too) | Button |
| `weapon.removestored` | Remove my STORED guns (the ones on me stay) | Button |

**Throw & portals**

| Name | What it is | Kind |
|---|---|---|
| `w8.throwgun` | Throw the gun in your hands | Button |
| `w8.throwkey` | Throw it with G (G again calls it back) | Switch |
| `w8.throwback` | After the throw | List |
| `w8.portal` | Portal gun (shoot twice: blue, then orange) | Switch |
| `w8.portala` | Put the blue portal where you look | Button |
| `w8.portalb` | Put the orange portal where you look | Button |
| `w8.portaloff` | Remove both portals | Button |

### Teleport

**Teleports**

| Name | What it is | Kind |
|---|---|---|
| `tp.search` | Search every place | Button |

**Quick**

| Name | What it is | Kind |
|---|---|---|
| `tp.autowaypoint` | Auto teleport to waypoint | Switch |
| `tp.automarker` | Auto teleport to mission or race marker | Switch |
| `teleport.tosecond` | Teleport to the second character | Button |
| `tp.clearwaypoint` | Remove map waypoint | Button |
| `tp.step` | Step (m) | Number |
| `tp.forward` | Step forward | Button |
| `tp.up` | Step up | Button |
| `tp.down` | Step down | Button |
| `tp.noclip` | Fly mode (no-clip, through walls) | Switch |
| `tp.flyspeed` | Fly speed (m/s) | Number |
| `tp.flyrun` | Faster while holding run (times) | Number |
| `tp.flylift` | Up and down speed (times) | Number |
| `tp.flylevel` | Stay level (looking up does not climb) | Switch |
| `tp.heading` | Heading (degrees) | Number |

**Interiors**

| Name | What it is | Kind |
|---|---|---|
| `leo8.int` | Interior | List |
| `leo8.intsearch` | Search interiors (type a word) | Button |
| `leo8.intgo` | Go there (load and enter) | Button |
| `leo8.iset` | Its entity sets (story props) | List |
| `leo8.iseton` | Turn that set on | Button |
| `leo8.isetoff` | Turn that set off | Button |

**Coordinates**

| Name | What it is | Kind |
|---|---|---|
| `tp.x` | X | Number |
| `tp.y` | Y | Number |
| `tp.z` | Z | Number |
| `tp.fill` | Copy current position to X Y Z | Button |
| `tp.go` | Go to X Y Z | Button |
| `tp.streamed` | Go to X Y Z (engine teleport, loads the area) | Button |
| `tp.streamedstop` | Cancel engine teleport | Button |

**IPL Menu**

| Name | What it is | Kind |
|---|---|---|
| `leo30.place` | IPL place (Leonida catalogue) | List |
| `leo30.go` | Load it and go there | Button |
| `leo30.back` | Put the map back and return | Button |

**IPL Menu > All map sets**

| Name | What it is | Kind |
|---|---|---|
| `leo13.scan` | List every map set in the game (on / off) | Button |
| `leo13.set` | Map set | List |
| `leo13.setsearch` | Search them (type a word) | Button |
| `leo13.seton` | Switch it on | Button |
| `leo13.setoff` | Switch it off | Button |

**Saved locations**

| Name | What it is | Kind |
|---|---|---|
| `leo10.loc` | Saved location | List |
| `leo10.locgo` | Go to it | Button |
| `leo10.locsave` | Save this location | Button |
| `leo10.locdel` | Delete it (press twice) | Button |
| `leo10.locreload` | Reload the file (VYNE\leonida\locations.txt) | Button |

### Spawn

**Vehicles**

| Name | What it is | Kind |
|---|---|---|
| `spawn.vsearch` | Search vehicles | Button |
| `spawn.model` | Vehicle | List |
| `spawn.vehicle` | Spawn vehicle | Button |
| `spawn.vehiclecopy` | Spawn copy of my / nearest vehicle | Button |
| `spawn.vbrowse` | Vehicle browser (F6) | Button |

**Peds**

| Name | What it is | Kind |
|---|---|---|
| `spawn.psearch` | Search peds | Button |
| `spawn.pedmodel` | Ped | List |
| `spawn.pedcount` | How many to spawn | Number |
| `spawn.pedlook` | Version of that ped (0 = any) | Number |
| `spawn.ped` | Spawn ped | Button |
| `spawn.pedcopy` | Spawn copy of nearest ped | Button |
| `spawn.clone` | Spawn copy of me | Button |
| `spawn.pedai` | Spawned peds behave | List |
| `spawn.pbrowse` | Ped browser (F6) | Button |

**Story characters**

| Name | What it is | Kind |
|---|---|---|
| `spawn.character` | Story character | List |
| `spawn.charspawn` | Spawn character here | Button |
| `spawn.charbring` | Bring character here | Button |
| `spawn.chardespawn` | Remove character | Button |

**Place objects**

| Name | What it is | Kind |
|---|---|---|
| `obj.editor` | Place and edit objects in Freecam2 | Switch |
| `obj.group` | 1. Kind of object | List |
| `obj.prop` | 2. Object | List |
| `obj.search` | Search objects (type a word, Enter spawns it) | Button |
| `obj.spawn` | 3. Spawn it ahead of you | Button |
| `spawn.objectcopy` | Spawn copy of nearest object | Button |
| `obj.grab` | Pick the nearest object | Button |
| `obj.hold` | Carry it where you look | Switch |
| `obj.dist` | Distance (m) | Number |
| `obj.height` | Height (m) | Number |
| `obj.turn` | Turn (degrees) | Number |
| `obj.tilt` | Tilt forward (degrees) | Number |
| `obj.lean` | Tilt sideways (degrees) | Number |
| `obj.ground` | Put it on the ground | Button |
| `obj.freeze` | Freeze it in place | Switch |
| `obj.solid` | Walk through it | Switch |
| `obj.alpha` | See-through (255 = solid) | Number |
| `obj.copy` | Copy it | Button |
| `obj.delete` | Delete it | Button |
| `obj.drop` | Let go of it | Button |
| `obj.loose` | Placed objects can fall and be pushed | Switch |
| `obj.clearmine` | Remove every object I placed | Button |

### World

**Traffic chaos**

| Name | What it is | Kind |
|---|---|---|
| `mny.antigrav` | Anti-gravity traffic (cars near you float up) | Switch |

**Pets**

| Name | What it is | Kind |
|---|---|---|
| `w8.pet` | Which pet | List |
| `w8.petcall` | Call this pet | Button |
| `w8.petfollow` | Pets: follow me | Button |
| `w8.petsit` | Pets: sit | Button |
| `w8.petstay` | Pets: stay here | Button |
| `w8.petattack` | Pets: attack the one I look at | Button |
| `w8.pethome` | Pets: go home | Button |
| `w8.petguard` | Pets defend you | Switch |
| `w8.petgod` | Pets can't be hurt | Switch |

**Tornado, earthquake, orbital strike**

| Name | What it is | Kind |
|---|---|---|
| `w8.tornado` | Tornado | Switch |
| `w8.tornadopower` | Tornado: strength | Number |
| `w8.quake` | Earthquake | Button |
| `w8.quakepower` | Earthquake: strength | Number |
| `w8.quaketime` | Earthquake: seconds | Number |
| `w8.orbital` | Orbital strike where you look | Button |

**Bank vaults**

| Name | What it is | Kind |
|---|---|---|
| `w8.vault` | Bank vaults open when you come near | Switch |
| `w8.vaultquiet` | No bank alarm | Switch |

**Population**

| Name | What it is | Kind |
|---|---|---|
| `world.traffic` | Traffic density | Number |
| `world.holdtraffic` | Apply traffic density | Switch |
| `world.peds` | Pedestrian density | Number |
| `world.holdpeds` | Apply pedestrian density | Switch |
| `world.holdambient` | Apply pedestrian density to ambient peds too | Switch |
| `world.flee` | Everyone flees from player | Switch |
| `world.nocops` | No random police | Switch |
| `world.notrains` | No random trains | Switch |
| `world.noboats` | No random boats | Switch |

**Nearby**

| Name | What it is | Kind |
|---|---|---|
| `world.radius` | Radius (m) | Number |
| `world.cleararea` | Clear area | Button |
| `world.killpeds` | Kill nearby pedestrians | Button |
| `world.freezepeds` | Stop nearby pedestrians | Button |
| `world.deletepeds` | Delete nearby pedestrians | Button |
| `world.deletevehicles` | Delete nearby vehicles | Button |
| `world.explodevehicles` | Explode nearby vehicles | Button |
| `world.repairvehicles` | Repair nearby vehicles | Button |
| `world.launchvehicles` | Launch nearby vehicles | Button |
| `world.stopfires` | Put out fires nearby | Button |

**Physics**

| Name | What it is | Kind |
|---|---|---|
| `world.explosiontype` | Explosion type | Number |
| `world.explosion` | Explosion ahead | Button |
| `world.pause` | Pause game | Switch |

**Map**

| Name | What it is | Kind |
|---|---|---|
| `world.unlockmap` | Unlock full map (clears the fog; back up your save first) | Button |

**Street names**

| Name | What it is | Kind |
|---|---|---|
| `world.streets` | Show the street you are on | Switch |
| `world.streetpos` | Where on the screen | List |

**People nearby**

| Name | What it is | Kind |
|---|---|---|
| `leo.hands` | Hands up | Button |
| `leo.cower` | Cower | Button |
| `leo.riot` | Riot (everyone fights someone) | Button |
| `leo.hateme` | Everyone attacks you | Button |
| `leo.calm` | Calm everyone down | Button |
| `leo.pedfire` | Set them on fire | Button |
| `leo.pedsky` | Launch them into the sky | Button |
| `leo.revive` | Revive them | Button |

**Cars nearby**

| Name | What it is | Kind |
|---|---|---|
| `leo.alarms` | Set off car alarms | Button |
| `leo.enginesoff` | Kill engines (EMP) | Button |
| `leo.bursttyres` | Burst tyres | Button |
| `leo.carfire` | Set cars on fire | Button |
| `leo.freezecars` | Freeze traffic | Switch |

**Chaos**

| Name | What it is | Kind |
|---|---|---|
| `leo.blackhole` | Black hole (25 m ahead) | Switch |
| `leo.meteors` | Meteor shower (explosions around you) | Switch |
| `leo.lightning` | Lightning strike | Button |
| `leo.storm` | Lightning storm | Switch |
| `leo.blackout` | Blackout (far lights off) | Switch |
| `leo.waves` | Wave strength | Number |

**Particles**

| Name | What it is | Kind |
|---|---|---|
| `fx.set` | Effect set | List |
| `fx.load` | Load that set | Button |
| `fx.list` | 1. List the effects loaded here | Button |
| `fx.pick` | 2. Effect | List |
| `fx.search` | Search effects (type a word) | Button |
| `fx.size` | Size | Number |
| `fx.once` | 3. Play it 5 m ahead | Button |
| `fx.feet` | Play it on me | Button |
| `fx.trail` | Leave a trail behind me | Switch |
| `fx.loop` | Leave a lasting one 5 m ahead | Button |
| `fx.clear` | Remove the lasting ones | Button |

### Story

**Progress**

| Name | What it is | Kind |
|---|---|---|
| `story.current` | Story: (reading the save...) | Button |
| `player.passmission` | Pass current mission (save first) | Button |
| `player.savenow` | Save game now | Button |
| `story.skipcutscene` | Skip cutscene now | Button |
| `story.autoskipcut` | Auto-skip every cutscene | Switch |
| `story.skipcheckpoint` | Always offer Skip Checkpoint on mission fail | Switch |

**Skip missions**

| Name | What it is | Kind |
|---|---|---|
| `story.skipcount` | Story missions to skip | Number |
| `story.skipto` | Skip missions: passes each story mission you start, that many times (save first) | Switch |

**Mission saves**

| Name | What it is | Kind |
|---|---|---|
| `mr.mission` | Mission | List |
| `mr.replay` | Load the start of this mission (press twice) | Button |
| `mr.skip` | Skip ahead (press twice) | Button |
| `mr.restore` | Put my own save back (press twice) | Button |
| `mr.info` | About Mission Replay | Button |
| `mr.record` | Record story progress and keep mission saves (only reads) | Switch |

**Characters**

| Name | What it is | Kind |
|---|---|---|
| `player.bringsecond` | Bring the second character here | Button |
| `player.stoptasks` | Stop current action (can crash in scripted scenes) | Button |

**Story tools**

| Name | What it is | Kind |
|---|---|---|
| `story.toolslimsnap` | Give Slim Jim + Snap Gun | Button |
| `rare.tool` | Tool | List |
| `rare.toolgive` | Give this tool | Button |
| `story.toolsall` | Give all story tools (13) | Button |
| `story.tools` | Story tools count as unlocked | Switch |

**Collectibles**

| Name | What it is | Kind |
|---|---|---|
| `rare.set` | Collection | List |
| `rare.setgive` | Give this collection | Button |
| `rare.stop` | Stop giving | Button |

**Documents**

| Name | What it is | Kind |
|---|---|---|
| `rare.doc` | Document | List |
| `rare.docgive` | Give this document | Button |
| `rare.docstop` | Stop giving | Button |

**Phone apps**

| Name | What it is | Kind |
|---|---|---|
| `player.phoneapps` | Give Key Cloner App | Button |

### Misc

**Powers**

| Name | What it is | Kind |
|---|---|---|
| `leo.superjump` | Super jump | Switch |
| `leo.forcefield` | Forcefield (pushes people and cars away) | Switch |
| `leo.magnet` | Magnet (pulls cars to you) | Switch |
| `leo.parachute` | Open a parachute (while falling) | Button |
| `leo.drunk` | Drunk mode | List |

**Overlay**

| Name | What it is | Kind |
|---|---|---|
| `leo8.overlay` | Overlay: FPS, frame time, GPU temperature and fan | Switch |
| `leo8.tunit` | Temperature unit | List |
| `leo28.budget` | Game memory budget for streamed textures (lower if VRAM fills) | List |
| `leo28.info` | Show the stream budget now | Button |

**ESP and crosshair**

| Name | What it is | Kind |
|---|---|---|
| `radar.outline` | Focus vision: people glow through walls | Switch |
| `esp.hlcolour` | Focus vision: colour of people | List |
| `esp.colpolice` | Focus vision: police | List |
| `esp.colenemy` | Focus vision: people who attack you | List |
| `esp.colplayer` | Focus vision: players | List |
| `esp.hlstyle` | Focus vision: glow | List |
| `esp.fill` | Focus vision: inside of the body | List |
| `radar.pulse` | Focus vision: when | List |
| `radar.outlinewho` | Focus vision: who | List |
| `misc.pedesp` | ESP: name card above heads | Switch |
| `leo9.esphp` | ESP: health bar | Switch |
| `leo9.espweapon` | ESP: weapon in their hands | Switch |
| `leo9.esprel` | ESP: relation to you | Switch |
| `leo9.esprange` | ESP: range (m) | Number |
| `leo9.espmax` | ESP: most name cards | Number |
| `leo9.cross` | Crosshair style (drawn over the game's) | List |
| `leo9.crosscol` | Crosshair colour | List |

**Screen and sound**

| Name | What it is | Kind |
|---|---|---|
| `misc.camshake` | Camera shake | Number |
| `misc.stopshake` | Stop camera shake | Button |
| `misc.clearfx` | Clear screen effects | Button |
| `misc.tcstrength` | Colour filter strength | Number |
| `misc.radionext` | Next radio station | Button |

---

[← Misc](misc.md) · [All pages](README.md) · [Settings →](settings.md)
