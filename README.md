# Freeze Frame

Press F5 to freeze the world and the clock while the picture is still being drawn, and press it again to go on. This lets you compare graphics settings on exactly the same scene.

This is one part of [my custom GTA San Andreas mod set](https://github.com/Jorl17/gtasa-mods), the way in which I play the game.

## What you need

- GTA San Andreas **1.0 US** (`gta_sa.exe`). If you have the Steam or the Rockstar version, downgrade it to 1.0 US first.
- [Mod Loader](https://github.com/thelink2012/modloader) and an [ASI loader](https://github.com/ThirteenAG/Ultimate-ASI-Loader).
- Made for [SA Proper Shaders](https://www.patreon.com/djjr) 12-26 by Junior_Djjr and Jéssica Natália. It also works without it.
- [llvm-mingw](https://github.com/mstorsjo/llvm-mingw), to build the add-on. There is no finished file to download yet.

## Install

1. Install everything under "What you need".
2. Download this repository and build the add-on, see [Build and tests](#build-and-tests). You get the file `AppRecipes.FreezeFrame.asi`.
3. Close the game. Make a new folder in `modloader`, for example `modloader/Freeze Frame`, and copy `AppRecipes.FreezeFrame.asi` and `AppRecipes.FreezeFrame.ini` into it.
4. Start the game. Then open `AppRecipes.FreezeFrame.log`, which is in the same folder. The line `On.` means that the add-on works.

To remove the add-on, delete that folder.

I normally install my whole game with [App Recipes](https://github.com/Jorl17/app-recipes), my personal installer. You do not need it here.

## Settings

`Key` in `AppRecipes.FreezeFrame.ini` is the key, as a Windows virtual-key code. 116 is F5.

## How it works

**The problem.** There is a pause flag in the game, `CTimer::m_CodePause`, that stops the world, the clock and the sounds without opening the menu. But while this flag is set, or while the time step is close to 0, [Proper Shaders](https://www.patreon.com/djjr) shows the last frame again, so you would not see a changed setting.

**What we do.** In each frozen frame we set the flag before the timer is updated, so the world stands still. After the lights for the time of day are set and before the scene is drawn, we clear the flag again and set a small time step, so the scene is drawn as usual. [Proper Ragdoll](https://www.patreon.com/jessica_natalia) also moves its bodies in the call that sets those lights, unless the flag is set. For that reason we clear the flag only after that call.

**Lights.** All lights are added again in every frame. Lights from code that stops with the world would go out. When [Proper Shaders](https://www.patreon.com/djjr) is installed, we record the lights of each frame and add the missing ones ourselves during a freeze.

### Addresses in gta_sa.exe 1.0 US

We read, call or change these addresses:

| Address | Name in the source | What it is |
|---|---|---|
| `0x53E968` | `TIMER_UPDATE_CALL` | in Idle: call CTimer::Update |
| `0x53E997` | `DAY_LIGHTS_CALL` | in Idle, after CGame::Process: call SetLightsWithTimeOfDayColour, cdecl |
| `0x561B10` | `TIMER_UPDATE` | CTimer::Update |
| `0x7000E0` | `ADD_LIGHT` | CPointLights::AddLight, cdecl |
| `0xB6F5F0` | `PLAYER_PED` | FindPlayerPed(0), NULL before a game is loaded |
| `0xB7CB48` | `CODE_PAUSE` | CTimer::m_CodePause (bool) |
| `0xB7CB5C` | `TIME_STEP` | CTimer::ms_fTimeStep (float) |
| `0xBA67A4` | `MENU_ACTIVE` | FrontEndMenuManager.m_bMenuActive (bool) |

## Build and tests

Put the `bin` folder of [llvm-mingw](https://github.com/mstorsjo/llvm-mingw) in `PATH` and run this in a shell such as [Git Bash](https://git-scm.com/downloads):

    sh build.sh

`build.sh` builds only the add-on.

The test runs the frame loop of your own `gta_sa.exe` with stand-ins for the functions that it calls. It does not start the game. Build and run it like this:

    i686-w64-mingw32-clang -O1 -static -Wl,--image-base=0x400000,--no-dynamicbase -o test_freeze.exe test_freeze.c
    test_freeze.exe <gta_sa.exe>

## Licence

GNU General Public License, version 3, see [LICENSE](LICENSE). GTA San Andreas belongs to Rockstar Games, and the other mods belong to their authors. This project has no connection to them.
