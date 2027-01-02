VYNE - mod menu for GTA VI (Xbox Series build 1.0.2.1), story mode

WINDOWS
1. Unzip everything.
2. Close the game and double-click INSTALL-VYNE.cmd.
3. It lists the emulators it finds. Type the number of yours, paste or drag its folder, or type B to browse.
4. Start the game and press F4.

LMB (LarpMoreBetter): pick the folder that has larp-launcher.exe in it. VYNE goes in its mods folder.
In the LMB launcher, leave Clean Session off, because it starts the game without mods.

cnf: the installer finds it and asks. If not, paste the folder that has launch.cmd in it.
VYNE goes in cnf's bin folder. For a new cnf build (a new folder), run the installer again.
It also makes the NPC clothes, hair and tattoos from your own game. That takes a few minutes and 3 GB of free space.
They need the unchanged game files of 1.0.2.1. They go in cnf's bin\vyne\VYNE\clothes and in pack\wardrobe000 in the GTA 6 folder.

WARP: start the game with Warp once first. Then paste the folder that has Play.exe in it.
VYNE goes in %LOCALAPPDATA%\warp-hustler\program\mods. In Warp, Play with mods has to be on.

LINUX (PengVIn 0.3.2 or newer, or cnf)
1. Unzip everything and close the game.
2. Open a terminal in this folder and run: bash LINUX-ONLY.sh
3. It lists the PengVIn mods folders and cnf folders it finds. Press Enter for the first, type a number, or paste another.
4. Start the game, load story mode and press F4.
With cnf, start the game with launch-vyne.sh: the script puts it next to launch.sh.
Remove it: bash LINUX-ONLY.sh --uninstall

FILES
Windows uses INSTALL-VYNE.cmd, UNINSTALL-VYNE.cmd, install-vyne.ps1, plugins and vise.
Linux uses LINUX-ONLY.sh and pengvin.
cnf uses cnf and plugins, on Windows and Linux, and clothes on Windows.

UPDATING
Close the game and run the installer of the new version. Your settings stay.

KEYS
F4 menu, F5 quick bar. On any row (feature, place, vehicle, weapon): Insert adds it to Favourites, Home gives it a hotkey.
Controller: RB + D-pad Up opens the menu.
All keys can be changed in Settings > Hotkeys. Any key or mouse button works.
The numpad moves through the menu, also while you type in a search.
As an animal: attack, aim + attack, or hold attack to grab. As a bird: Space takes off, Ctrl goes down and lands.

BY HAND
1. Install VISE. If you have it already, leave it.
2. Copy what is in the plugins folder here into VISE's plugins folder.
On LMB you don't need VISE: copy VYNE.asi and the VYNE folder from plugins into LMB's mods folder.
On Warp the same, into %LOCALAPPDATA%\warp-hustler\program\mods.
On cnf: copy cnf\XINPUT1_4.dll next to cnf.exe, make a folder "vyne" there and copy the VYNE folder from plugins into it.
Linux: copy the folder pengvin/vyne into PengVIn's mods folder and switch VYNE on in the launcher under Mods.

Apart from the NPC clothes on cnf, nothing goes in the GTA 6 folder. If VYNE or another trainer.asi is still in a "shvi" folder there, move it out.
UNINSTALL-VYNE.cmd takes VYNE out again.

VYNE runs on VISE by letilav0 (MIT, github.com/letilav0/VISE). Credits and licences are in the LICENSES folder.
