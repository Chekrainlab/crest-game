# Crest (Гребень)

**A surfing game about one big wave: a 6 to 9 metre breaking wave, a board that obeys real forces, and a tube you can ride through.**
Unreal Engine 5.9, C++ and HLSL. [Описание на русском](README.ru.md)

**[Get the Windows version on itch.io](https://chekrainlab.itch.io/crest-surfing)** · **[Play the first version in your browser](https://chekrainlab.github.io/crest-surf/)** (simpler graphics, nothing to install, [code](https://github.com/Chekrainlab/crest-surf))

![Riding inside the tube](docs/tube.jpg)

| Day | Sunset | Storm |
|---|---|---|
| ![Day](docs/day.jpg) | ![Sunset](docs/sunset.jpg) | ![Storm](docs/storm.jpg) |

## Play

The finished Windows version is sold on [itch.io](https://chekrainlab.itch.io/crest-surfing). Unpack the whole archive and run `Crest.exe` (Windows 10/11, DirectX 12 graphics card). The game has no paid publisher signature, so Windows may show a warning: choose "More info", then "Run anyway".

| Key | Action |
|---|---|
| Space | hold to paddle, press to stand up, jump off the lip |
| A / D | turn |
| W / S | shift weight forward and back |
| Shift | crouch |
| Mouse | look around |
| T, B, 1–3, E | weather, board, wave height, direction |

On a GTX 1660 Super it runs at about 60 FPS in 1920×1080.

## What is inside

- **The wave** is a mathematical surface that passes through several stages, from a swell to a throwing lip and foam. The same formulas exist in C++ (for physics) and HLSL (for the picture), so the board touches exactly the water you see.
- **The board** is simulated 120 times a second as a rigid body made of panels: buoyancy, planing lift, drag, fins and rail grip. The rider is not on rails and can really nose-dive or lose balance.
- **Three boards** (shortboard, fish, longboard) differ only in size, shape, mass and stance. There are no hidden bonuses.
- **The surfer** is posed by code: stance, paddling, pop-up and falling have no recorded animations.
- **All sound is synthesised in real time**, including the music, rain, thunder and the roar inside the tube. There is not a single audio file.
- **The camera** predicts when the lip will hide the surfer and moves into the tube in advance.
- **Game modes:** free ride, three-wave contest, six-step tutorial, tricks and scoring, saved records, Russian and English.

![Menu](docs/menu.jpg)

## Code map

| Path | Contents |
|---|---|
| `Source/CrestUnreal/Sim` | wave, board, rider, camera, tricks and sound; does not depend on Unreal |
| `Source/CrestUnreal` | the game itself: input, menu, HUD, weather, saves |
| `Shaders` | water shape and look, spray, rain and lightning |
| `Scripts` | building models, materials and the level by code, packaging, automated checks |
| `Tests` | physics tests that run without starting Unreal |

The simulation is checked outside the engine: `Tests/run.sh sim|tricks|camera|storm|boards` compiles with plain MSVC and replays rides in seconds. `sim` compares the C++ physics with recorded rides from the first, browser version of the game (TypeScript).

## Building from source

The repository holds the code, not a complete Unreal project. The surfer's body and skin are based on Epic's MetaHuman content, which may be shipped inside a finished game but not shared as separate files, so they are left out together with the `Content` folder. The scripts also use fixed paths (`D:\UE_5.9`, `D:\projects\crest-unreal`) and take some models from the browser version. To play, use the finished version from [itch.io](https://chekrainlab.itch.io/crest-surfing).

## How it was made

The idea, direction, decisions and play-testing are mine. Most of the code was written by Claude (Anthropic's AI) working with me step by step. The project started as a browser game and was then moved to Unreal.

---

Crest uses Unreal® Engine. Unreal® is a trademark or registered trademark of Epic Games, Inc. in the United States of America and elsewhere. Unreal® Engine, Copyright 1998 – 2026, Epic Games, Inc. All rights reserved.
