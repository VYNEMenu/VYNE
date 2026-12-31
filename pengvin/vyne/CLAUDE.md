# Updating the PengVIn port with a VYNE release

This folder builds VYNE as a native Linux mod for PengVIn, from the source in the rest of this repository. Follow this whenever a new VYNE version is released. For most releases it is four commands.

**How players get it:** the PengVIn launcher builds this folder on their computer from the `main` branch. There is no file to add to the release. Two things follow:

- The launcher offers an update only when the version in `mod.toml`, or something else in this folder, changes. If only VYNE's own source changes, players are never told.
- Anything pushed to `main` reaches everyone who installs or updates after that, released or not. If `port.patch` no longer fits, their install fails.

## With every release

Do this after VYNE's source for the release is final, and before it is pushed. Run it in this folder (`pengvin/vyne`). On Windows the command is `py` or `python` instead of `python3`.

1. **Check the patch.**

       python3 port/update.py check

   If it names places in the patch, do [Fixing the patch](#fixing-the-patch). If it names a data file, add that to `FILES` in `src/shipped.rs`, and raise the number in its type.

2. **Look through what changed** since the port was last updated, for the cases in [What the check cannot see](#what-the-check-cannot-see). The first command lists new files, which the second does not show (in PowerShell or a Unix shell):

       git status --short ../..
       git diff $(git log -1 --format=%h -- .) -- ../../samples/trainer ../../sdk/include ../../src/core ../../src/games ../../data ../../CMakeLists.txt

3. **Set the version** to VYNE's new one, with the port's own number back at 1:

       python3 port/update.py version 1.0.2-pengvin.1

   For a fix to the port alone, keep VYNE's version and raise the last number: `1.0.2-pengvin.2`.

4. **Build and test**, on Linux or in WSL (see [Building](#building)):

       cargo test --release --locked

   Every test has to pass. If you have the title's executable (build 1.0.2.1), test with it: without it, no signature is checked and the menu's pages are not opened. Never commit that file.

       VYNE_TITLE_EXE="/path/to/the/executable" cargo test --release --locked

5. **Commit this folder in the same commit as the release's source**, so the tag has both. Then release the Windows version as usual. In the release notes, add under "Updating":

   > **PengVIn (Linux):** open Mods > Browse in the launcher and update VYNE there.

If the source is copied here from another folder, keep `pengvin/`: it exists only in this repository.

## Building

It needs Linux with Rust and GCC's C++ compiler. The port cannot be built by Visual C++ or MinGW. On Windows, WSL works. Set it up once, only if the person you work for agrees:

    wsl --install -d Ubuntu
    sudo apt install g++ curl
    curl --proto '=https' --tlsv1.2 -sSf https://sh.rustup.rs | sh

Then build in WSL from the Windows folder, keeping the build files on WSL's own disk, which is much faster:

    cd /mnt/c/path/to/VYNE/pengvin/vyne
    CARGO_TARGET_DIR=~/vyne-target cargo test --release --locked

It takes a minute or two and about 3 GB of memory.

WSL can build and test the port but not play it. Say so in your summary.

## Fixing the patch

`build.rs` copies VYNE's source, replaces what is Visual C++'s (`__try`, `fopen`, unmarked Win64 calls), and applies `port/port.patch` to the copy. The patch stops fitting when VYNE changes lines it also changes. Do not edit VYNE's own files to suit the port, and do not edit the patch by hand:

1. `python3 port/update.py unpack ../../build/port` writes the copy with every change that still fits, and lists the ones that do not. (`build/` is ignored by git.)
2. For each one listed, find where that code went in `build/port`, and make the port's change there. The `-` lines are what VYNE had, the `+` lines what the port needs. Work out why the port changes it before you do. If VYNE removed that code, the change can go too.
3. `python3 port/update.py pack ../../build/port` makes `port.patch` again.
4. `git diff port/port.patch` should show the places you meant to change, and otherwise only moved line numbers. Then run `check` again, and delete the folder `../../build/port`.

New changes the port needs go in the same way.

## What the check cannot see

These can build without an error and still fail in the game, unless noted:

| VYNE's change | What the port needs |
|---|---|
| A new hook, or code that writes over the title's code | `vyPatchCode` and `pv_near_alloc`, as `port.patch` does in `trainer_shootany.inc`. Never `VirtualProtect` or MinHook. Hook a function other mods may call, and let only the title's own code see the changed answer (`D_combatTag`): do not write over it. |
| Something that starts with the library (a static object that makes a thread) | Start it in `Load` in `port/vyne.cpp`, after `shvi_plugin_load`, and end it when `vhshim_stopping()` or `is_blocked()` says so, as `trainer_budget.cpp` does. |
| A start-up check that asks the title for something | `tests/load.rs` has a stand-in player, not a real one: give it an answer there, as `MAKE_REF` does. Make sure the check itself works in the title. |
| A new call to a Windows function | The build stops if `compat/` does not have it. Add it to `compat/`, or turn that feature off as the web browser is, and list it under "Not in this port" in `INSTALL.md`. |
| A function the title calls (a hook's `D_…`), or a named pointer to a title function (`(*o_…)(`) | Mark both `__fastcall` in the patch. The build does not complain without it, and the game crashes. Only the exact text `(*)(` is done by itself. If a new `D_…` is in no hook table, tell the person you work for: it never runs, on Windows either. |
| A new function in `shvi_api` | The build stops in `port/vyne.cpp`. Write it there like the ones around it. |
| A change to `src/core/worldfx_shaders.inl` | `python3 port/worldfx/shaders.py check` says so. Make the `.spv` files again with `shaders.py make`; what it does is at its top. A change to `Look` in `worldfx.h`, or to what `worldfx_d3d12.cpp` does with it, belongs in `port/worldfx.cpp` as well. |
| A new file in `src/core` that the trainer or the profile uses | Linking stops. Add its name to `CORE` in `build.rs`. |
| A new data file read by the menu | Add it to `FILES` in `src/shipped.rs`. `check` reports the ones `CMakeLists.txt` installs. |
| A new or changed default key | Update "Controls" in `README.md` and "Shared keys" in `INSTALL.md`. |
| Support for another title version | Stop: the port has 1.0.2.1's build number in several places and needs testing on Linux. Ask Joshuu. |

A new `.cpp`, `.hpp` or `.inc` in `samples/trainer` is picked up by itself.

## If it cannot be done now

Do not hold up the Windows release for the port, and do not guess at a fix you cannot build.

- Leave the port's version as it is, so players who have it are not offered a broken update. New installs may fail until it is fixed.
- Tell the person you work for, and suggest an issue in this repository that mentions Joshuu, with the output of `check` or the build error. Joshuu made the port and can test it in the title.

## Before you say it is done

- `check` says the patch fits, and every test passes. If you could not build, say that plainly: a patch that fits is not proof that it builds.
- `python3 port/update.py version` shows the new version three times.
- Outside `pengvin/`, nothing was changed for the port.
- Pushing, tagging and releasing are for the person you work for to approve.
