# Misc

<p align="center"><img src="images/misc.png" alt="The Misc page in VYNE" width="380"></p>

**On this page:** [Save & Load](#save--load) · [Powers](#powers) · [Free camera](#free-camera) · [Bodycam](#bodycam) · [Overlay](#overlay) · [ESP and crosshair](#esp-and-crosshair) · [Screen and sound](#screen-and-sound) · [Shader debug](#shader-debug) · [Logging](#logging) · [Addons](#addons)

## Save & Load

- **Menu settings**: save every switch and slider you changed, load it again, or load it at every start
- **Cars**: the same page as Vehicle > Saved cars
- **Weapon loadouts**: the same page as Weapons > Saved loadouts
- **Body shapes**: the same page as Avatar Editor > Body shape > Saved body shapes

## Powers

- **Super jump**
- **Forcefield**: pushes people and cars away
- **Magnet**: pulls cars to you
- **Open a parachute**: while falling
- **Drunk mode**: Off, Tipsy, Drunk, Very drunk

## Free camera

- **Free camera**: the game's own Photo Studio, with no limit on how far you can go. **H** shows or hides its menu, **N** switches between its menu and the camera, **T** freezes or runs time. With its menu hidden, D-pad up / down changes the field of view and left / right the camera speed
- **Freeze time in the Photo Studio**: off = the world keeps running
- **Rain keeps falling while time is frozen**
- **Freecam2**: a free camera while the game keeps running
- **Object Dropper mode**: see [Place objects](spawn.md#place-objects)
- **Freeze time in Freecam2**
- **Hide the HUD**
- **Hide my character in Freecam2**
- **Camera speed**: in metres a second (1 to 120)
- **Camera mouse speed**: 0.2 to 3
- **Camera zoom**: 50 = normal (10 to 110)
- **Camera tilt**: in degrees (-90 to 90)
- **Bring me to Freecam2**: puts your character where the camera is

| Freecam2 | Keyboard and mouse | Controller |
|---|---|---|
| Move and look | W A S D and the mouse | Both sticks |
| Up / down | Space / Ctrl | RB / LB |
| Fast / slow | Shift / Alt | RT / LT |
| Tilt | Q / E | D-pad left / right |
| Speed | Mouse wheel | D-pad up / down |
| Freeze time | T | X |
| Hide the HUD | H | Y |
| Leave | Switch it off in the menu | B |

## Bodycam

- **Bodycam**: the view and the weapon move as with a body camera. No logo, no fisheye, no lens effects. Quick command: `bodycam`
- **First person with it**
- **Always aim down sight**: holding right click looks through the sights
- **Movement of the view**: 0 to 2
- **Movement of the weapon**: 0 to 2
- **Movement in vehicles**: 0 to 2

## Overlay

- **Overlay: FPS, frame time, GPU temperature and fan**
- **Temperature unit**: Celsius, Fahrenheit
- **Game memory budget for streamed textures**: lower if VRAM fills: Game's own, 5000 MB, 4500 MB, 4000 MB, 3500 MB, 3000 MB, 2500 MB, 2000 MB
- **Show the stream budget now**

## ESP and crosshair

- **Focus vision: people glow through walls**
- **Focus vision: colours**: one for people, police, people who attack you and players
- **Focus vision: glow**: Normal, Light, Strong
- **Focus vision: inside of the body**: A little, Nothing, only the outline, Strong
- **Focus vision: when**: All the time (through walls too), Only when you can see them, Only behind walls
- **Focus vision: who**: Everyone, Police, hostile and players
- **ESP: name card above heads**
- **ESP: health bar**
- **ESP: weapon in their hands**
- **ESP: relation to you**
- **ESP: range**: in metres (10 to 300)
- **ESP: most name cards**: 1 to 120

VYNE draws the Focus vision glow, the cracks in the ground, the portals, the orbital beam and the tornado itself, so they do not need a special build on Windows. The first time takes a few seconds. This is new and not yet tried in the game on every build: tell us if something looks wrong on yours. On **Linux** (PengVIn) VYNE draws them too, with a graphics card that has Vulkan 1.3.

## Screen and sound

- **Camera shake**: 0 to 5
- **Stop camera shake**
- **Clear screen effects**
- **Colour filter strength**: 0 to 2
- **Next radio station**

## Shader debug

- **Show shader status on screen**
- **Show failed shaders on screen**

## Logging

- **Log position**
- **Log model of player and vehicle**
- **Log current character**
- **Log a read-only probe of the player**
- **Log entity counts**

## Addons

Other mods next to VYNE: what is there, what runs, and a switch for each. The list of mods is for Windows only.

- **Open the addons folder**: put `.asi` files in here and VYNE starts them with the game. Files made for VISE go in VISE's own folder
- It also lists the plugins and scripts of VISE, and `.asi` files next to the game

### Scripts

Your own rows in the menu, written in Lua. The [addon guide](addons.md) explains how. Works on Linux too.

- **A page for each script**, with a switch to turn it off
- **Open the scripts folder**: Windows only
- **Read all scripts again**: not needed after saving a file, a changed script is read again by itself

---

[← Story](story.md) · [All pages](README.md) · [Settings →](settings.md)
