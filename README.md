# Freeze Frame

A key that freezes the world while the picture keeps being drawn, to compare graphics settings on one scene.

An add-on for GTA San Andreas. It is part of [my custom GTA San Andreas mod set](https://github.com/Jorl17/gtasa-mods), the way in which I play the game. That repository lists all the parts.

## What you need

- GTA San Andreas **1.0 US** (`gta_sa.exe`). Other versions have other addresses, and Steam and Rockstar copies must be downgraded first.
- [Mod Loader](https://github.com/thelink2012/modloader) and an [ASI loader](https://github.com/ThirteenAG/Ultimate-ASI-Loader).
- Made for [SA Proper Shaders](https://www.patreon.com/djjr) 12-26 by Junior_Djjr and Jéssica Natália. It also works without.

## Install

1. Install everything under "What you need".
2. Build the add-on, see "Build". There are no ready builds here yet.
3. Close the game and put the `.asi` file and the `.ini` file into a new folder in `modloader`, for example `modloader/Freeze Frame/`.
4. Start the game. The `.log` file next to the add-on says whether it works. To remove the add-on, delete the files again.

I install my own setup with [App Recipes](https://github.com/Jorl17/app-recipes), my personal tool that puts a whole modded game together from a recipe. You do not need it for this add-on.

## How it works

AppRecipes.FreezeFrame.asi: a key that freezes GTA San Andreas 1.0 US while the picture keeps being drawn, so that
graphics settings can be compared on one scene.

The game has a pause flag, CTimer::m_CodePause, that stops the world, the clock and the sounds without opening the
menu. Proper Shaders shows its last frame again while the flag is set, or while the time step is close to 0, and then
a changed setting would not be visible. So in each frozen frame we set the flag before the game updates its timer,
and clear it, with a small time step, after the lights are set for the time of day and before the scene is drawn.
[Proper Ragdoll](https://www.patreon.com/jessica_natalia) moves the bodies from its hook on the call that sets those lights, unless the flag is set, so we clear
the flag only when that call has returned.

The lights are added again in every frame, and the ones added by code that stops with the world would go out. We
record the lights of each frame, and in a freeze we add the ones that stopped.

## Addresses

What we read, call or change in `gta_sa.exe` 1.0 US, with the names from the source:

| Address | Name | |
|---|---|---|
| `0x53E968` | `TIMER_UPDATE_CALL` | in Idle: call CTimer::Update |
| `0x53E997` | `DAY_LIGHTS_CALL` | in Idle, after CGame::Process: call SetLightsWithTimeOfDayColour, cdecl |
| `0x561B10` | `TIMER_UPDATE` |  |
| `0x7000E0` | `ADD_LIGHT` | CPointLights::AddLight, cdecl |
| `0xB6F5F0` | `PLAYER_PED` | FindPlayerPed(0), NULL before a game is loaded |
| `0xB7CB48` | `CODE_PAUSE` | CTimer::m_CodePause (bool) |
| `0xB7CB5C` | `TIME_STEP` | CTimer::ms_fTimeStep (float) |
| `0xBA67A4` | `MENU_ACTIVE` | FrontEndMenuManager.m_bMenuActive (bool) |

## Settings

`AppRecipes.FreezeFrame.ini` has the settings, each with an explanation.

## Build

`sh build.sh`, with the `bin` folder of [llvm-mingw](https://github.com/mstorsjo/llvm-mingw) (i686) in `PATH`.

Tests: `test_freeze.c`. The comment at the top of each one says how to run it.

## Licence

GNU General Public License, version 3, see [LICENSE](LICENSE). GTA San Andreas belongs to Rockstar Games, and the other mods to their authors. This project has no connection to them.
