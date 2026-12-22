# Slipstrike

Rocket-car soccer for Windows, built with Unreal Engine 5.9. Two teams, one big ball, five minutes on the clock.
Everything runs offline, against and alongside computer drivers.

## Play

Open **`Slipstrike.exe`** in `%USERPROFILE%\Slipstrike\Game\Windows`. There is nothing to install, and the `Windows`
folder can be moved or copied anywhere as a whole.

It needs 64-bit Windows 10 or 11 and a DirectX 12 graphics card with Shader Model 6. The first start measures the
computer and picks a graphics level; change it any time under Settings. If Windows reports a missing runtime, run
`Engine\Extras\Redist\en-us\vc_redist.x64.exe` from the same folder once.

| | Keyboard | Xbox controller |
|---|---|---|
| Accelerate / brake, reverse | W / S | Right / left trigger |
| Steer (in the air: turn) | A / D | Left stick |
| Tilt nose down / up in the air | W / S | Left stick forward / back |
| Jump, again for a double jump | Space | A |
| Flip: jump again while steering | Space + W, A, S or D | A + left stick |
| Rocket boost | Left Shift | B |
| Powerslide | Left Ctrl | X |
| Air roll left / right | Q / E | Left / right bumper |
| Ball camera on or off | C | Y |
| Look around | Mouse | Right stick |
| Scoreboard | Tab | View |
| Pause | Esc | Menu |
| Training: ball in front of you / high ball | R / F | D-pad down / up |

Keys can be changed under Settings, Controls. Holding powerslide in the air turns steering into air roll.

**Exhibition Match** is 1v1, 2v2 or 3v3 on Easy, Normal or Hard, with overtime when the score is level.
**Training** is an empty arena with no clock. **Garage** has three cars, four sets of wheels, paint, accents and boost trails.

Settings are kept in `%LOCALAPPDATA%\Slipstrike\Saved`. Delete that folder to start fresh.

## Project

The rules, physics and computer drivers are plain C++ with no engine code, so they can be tested in seconds. Unreal
draws, plays sound and handles input around them.

| Folder | Contents |
|---|---|
| `Source/SlipCore` | Arena shape, car and ball physics (120 steps a second), match rules, computer drivers |
| `Source/Slipstrike` | The Unreal game: cars, ball, arena, camera, effects, sound, menus, HUD, settings, in-game tests |
| `Content` | Unreal assets, including the Blueprints that hold the visual set-up of car, ball and arena |
| `Assets` | Source files the content is imported from: models, textures, sounds, fonts |
| `Tools` | Scripts that make the assets and build, test and package the game |
| `Tests/Headless` | Tests of the core that run without Unreal |

## Build and test

From WSL, with Unreal Engine 5.9 and Visual Studio 2022 (C++ game tools) installed on Windows. The scripts work on a
copy of the project in `%USERPROFILE%\Slipstrike\Project`, which also opens in the Unreal Editor.

```
Tools/ue.sh build                      compile
Tools/ue.sh play                       run the game without packaging it
Tools/ue.sh package                    build the finished game into %USERPROFILE%\Slipstrike\Game
Tools/ue.sh content [step ...]         import the assets and build materials, effects and the map again
Tools/ue.sh test driving,match,pad     run the game and play through parts of it automatically
Tools/ue.sh test sound                 record every sound (silently) and check it; needs Python with numpy
Tests/Headless/run.sh                  test physics, rules and drivers (set CXX to choose a compiler)
```

The packaged game carries the same automatic test: `Slipstrike.exe -SlipTest` drives it with simulated input, writes
`results_all.txt` to `%LOCALAPPDATA%\Slipstrike\Saved\SlipTest` and quits.

`Tools/blender/make_cars.py` and `make_arena.py` (Blender 4.5) make the models, `Tools/make_audio.py` the sounds and music.

## Credits

Cars, arena, textures, sounds, music and code were made for this project. The typeface is Barlow Condensed, copyright
2017 The Barlow Project Authors, under the SIL Open Font License 1.1 (`Assets/Fonts/OFL.txt`).

Slipstrike uses Unreal® Engine. Unreal® is a trademark or registered trademark of Epic Games, Inc. in the United States
of America and elsewhere. Unreal® Engine, Copyright 1998 – 2026, Epic Games, Inc. All rights reserved.
