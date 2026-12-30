<div align="center">

<img src="docs/logo.png" alt="v0idFPS logo" width="140">

# v0idFPS

**One patch for all games. Lifts the 30 FPS limit of PS4 and PS5 games, on a PS5 with homebrew.**

![Version 0.22](https://img.shields.io/badge/version-0.22-5ce6a0)
![Early stage](https://img.shields.io/badge/status-very_early_stage-ff9f5c)
![Tested on 14.23](https://img.shields.io/badge/tested_on-14.23-8654ff)
![License GPL-3.0-or-later](https://img.shields.io/badge/license-GPL--3.0--or--later-46beff)

</div>

> [!WARNING]
> **This is a very early stage.** It has been tested on **one console, with system software 14.23**, and with **a few games**. Expect bugs, and
> games that do not work yet. Your [reports](https://github.com/v0idwalker-ai855/v0idFPS/issues/new/choose) are what makes it better.

**Contents:** [What it does](#what-it-does) · [The app](#the-app) · [Compatibility](#compatibility) · [Installation](#installation) ·
[How to use it](#how-to-use-it) · [Tested games](#tested-games) · [Problems](#problems) · [How it works](#how-it-works) ·
[Build it](#build-it-yourself) · [Credits](#credits)

## What it does

Many games ask the console for 30 pictures a second, even when the console could show more. v0idFPS answers that request with "every refresh", so
the game can go up to 60.

It is a small file (`.elf`) that you send to your PS5. It adds an app under **Media**, and from there you turn it on and off with simple switches.

- **There is one patch for all games.** None is made for a single title, so there is no list of games to wait for
- **Game files are never changed.** Everything happens in memory, while the game runs
- **It is not magic.** It cannot make a game faster than the console can run it
- **It does not invent pictures.** There is no frame generation: every picture is one that the game drew

### Features

| | |
| --- | --- |
| **60 FPS** | Lifts the 30 FPS limit in PS4 and native PS5 games, of any engine that asks the system for it |
| **Smooth movement** | In Unity games the clock that moves things follows the pictures, so walking does not judder and the game keeps its normal speed |
| **Switches** | A big one for all games and one for each game. They also work inside a running game, where its code can be read |
| **FPS counter** | The app shows the pictures per second that it measures, and the temperature of the console |
| **Protection from heat** | At 95 degrees games go back to 30 until the console is at 87 |
| **Updates** | Looks for a new version when you ask it to, and starts it |
| **120 Hz** | For PS5 games, only if both the TV and the game support it |
| **20 languages** | Starts in the language of your console. Native speakers have not reviewed the translations yet |

**Experimental**, which here means tested with simulated games only, not yet confirmed with a real one:

- **Unreal games:** holds the engine's own limits (`t.MaxFPS`, `rhi.SyncInterval`)
- **Games that hold themselves back:** if a game still measures 30, its own waits are shortened. If that brings nothing, they are put back
- **Graphics tab:** sharper picture in PS4 games of any engine, and in Unreal games on both. Also full internal resolution, sharper textures and no
  motion blur in Unreal, and sharper textures in Unity. These may lower the FPS
- **Internal resolution:** from 50 to 150 % in Unreal and Unity games. PS4 games of other engines can be told that they run on a normal PS4, and PS5
  games that the TV has 1080 lines. It works in games that go by it

Version 0.22 itself has only been tested with simulated games. The last one tried on a console was 0.19.

## The app

| FPS | Graphics |
| --- | --- |
| ![The FPS tab, with a big switch for all games and one for each game](docs/app/fps.png) | ![The Graphics tab, with a switch for each improvement](docs/app/graphics.png) |
| **20 languages** | **Credits** |
| ![The language menu](docs/app/languages.png) | ![The Credits tab](docs/app/credits.png) |

<details>
<summary><b>The same app on a phone</b></summary>

<img src="docs/app/phone.png" alt="The app on a phone" width="320">

</details>

*These pictures show the real app with demo entries.*

## Compatibility

| System software | State |
| --- | --- |
| **14.23** | Tested. This is the console it is made on |
| 14.00 to 14.42, the others | Accepted by the app and it may well work, but **nobody has tested it yet**. If you do, please tell us |
| Below 14.00 | Not supported for now: v0idFPS says so on screen and changes nothing. Support for older versions is planned, and not promised |

You need a PS5 where you **already run homebrew**, with **kstuff** loaded. v0idFPS does not unlock a console.

## Installation

1. Download **`v0idFPS_v0.22.elf`** from the [`update`](update) folder. Older versions are in [Releases](https://github.com/v0idwalker-ai855/v0idFPS/releases).
2. Get your console ready for homebrew as you always do, with kstuff loaded.
3. Send the file to your PS5, in one of these ways:
   - **From a PC or phone:** with any payload sender, to the IP address of your PS5 and port **9021**. On Linux or macOS:
     ```sh
     nc <PS5 IP> 9021 < v0idFPS_v0.22.elf
     ```
   - **From the console:** put it in the payloads folder of your HEN and start it from there.
4. A notice on the screen says that v0idFPS is installed, and its version.

**Where is it?** The app installs itself under **Media** on the PS5 home screen, next to the video and music apps. It is not in the Games row.

```
PS5 home screen  ›  Media  ›  v0idFPS
```

The icon stays there, but the payload does not: **send the file again after each restart** of the console.

**Updating:** press **Check for updates** in the app. It asks this repository, over HTTPS and only when you press it. The new version is kept in
`/data/VoidFPS`, so an older file that you send after a restart starts it instead; to go back, delete `update.txt` there first. Or just send the new
file: it takes the place of the one that is running.

## How to use it

1. Open **v0idFPS** under **Media**. Opening it turns it on, and the big switch **All games** goes green.
2. Start a game. That is all.
3. Go back to the app whenever you like: it shows the engine of the game and its FPS.

| Switch | What it is for |
| --- | --- |
| **All games** | Turns everything on or off |
| The one of each game | Leaves a single game out, or in |
| **More options › Movement at 60** | Unity games. Turn it off if movement looks wrong |
| **More options › Ask for 120 Hz** | PS5 games. Turn it on before you start the game |
| **Graphics › Sharper picture** | Turn it on **before** you start the game |
| **Options › Turn on when the payload is sent** | No need to open the app each time |
| **Options › Notices on screen** | Turn the messages on or off |

You can also open the app on a phone or PC in the same network, at `http://<PS5 IP>:8614`. Do not open that port to the internet.

**Please do not use it while playing online.**

## Tested games

Three games so far, all PS4 versions, on one PS5 with system software 14.23:

| Engine | Result |
| --- | --- |
| Unity | Works, from 30 to 60, with smooth movement |
| An engine of its own | Works, 60 measured in a video capture |
| Not noted | Works |

Have you tried one? [Tell us how it runs](https://github.com/v0idwalker-ai855/v0idFPS/issues/new/choose), also if it does not work.

## Problems

| What you see | What to do |
| --- | --- |
| The game stays at 30 | Its limit may be inside its own code, or the console cannot draw it faster. Send a report |
| The game runs too fast | Some games count time in pictures. Turn it off with its own switch |
| The FPS go up and down | The game is too heavy for a steady 60 |
| The app says "No connection" | The console was restarted. Send the file again |
| A switch does nothing in a running game | The console protects the code of some games. Close the game and start it again |
| A game closes | Turn it off. After two times v0idFPS leaves that game as it was |

**Your log:** press **Copy the log** in the app and paste it into your report. On the console it is `/data/VoidFPS/log.txt`, and the settings are in
`/data/VoidFPS/config.txt`.

## How it works

1. It notices when a game starts and looks for the place where the game keeps the address of the system's frame rate function.
2. That place is pointed at a small function that asks for every refresh. The system library, which all processes share, is not touched.
3. In Unity games it finds the clock that moves things and sets it to follow the pictures.
4. It counts the pictures. If the game still stays at 30, it tries the experimental ways above and puts everything back if they do not help.

The code is in [`src`](src): [`watch.c`](src/watch.c) finds the games, [`unity.c`](src/unity.c) and [`icall.c`](src/icall.c) are for Unity,
[`unreal.c`](src/unreal.c) for Unreal, [`gpu`](gpu) sharpens the picture, [`ui.html`](src/ui.html) is the app and [`lang.txt`](src/lang.txt) has
all its texts. Corrections to the translations are welcome.

## Build it yourself

You need Linux, Python 3 and the [ps5-payload-sdk](https://github.com/ps5-payload-dev/sdk), with its `crt` folder of 27 December 2026 or later:
older ones do not know 14.23, 14.40 and 14.42.

```sh
PS5_PAYLOAD_SDK=/opt/ps5-payload-sdk make     # makes v0idFPS_v0.22.elf
make check                                    # tests with simulated games, on the PC (needs gcc)
```

## Credits

By **[v0idwalker-ai855](https://github.com/v0idwalker-ai855)**. Thanks to:

- [ViceTuner](https://github.com/HSgod/ViceTuner) by HSgod (GPL-3.0): the Media tile and how 120 Hz is asked for
- [ps5-payload-sdk](https://github.com/ps5-payload-dev/sdk) by John Törnblom (GPL-3.0-or-later)
- [fps60](https://github.com/eladharels/ps5-60FPS) by eladharels: the idea of a page with one switch per game. No code was taken
- [FidelityFX FSR 1](https://github.com/GPUOpen-Effects/FidelityFX-FSR) by AMD (MIT): its RCAS method sharpens the picture. Written anew here

## License

[GPL-3.0-or-later](LICENSE). If you share a changed version, share its source too.

## Disclaimer

This is a personal, unofficial and non-commercial project. It is **not affiliated with, endorsed by or connected to Sony Interactive Entertainment
or the makers of any game**. "PlayStation", "PS4" and "PS5" are trademarks of Sony Interactive Entertainment. Those names, and the names of game
engines, belong to their owners and are only used to say what this works with.

- It contains **no games, no game files, no game code and no keys**, and nothing that unlocks a console
- It is meant for **games you own**. Please do not ask for games here, or share them
- It comes with no warranty and you use it at your own risk. A game may close or misbehave, so save often. Changing a console may also go against
  the terms of its online service

**Do you own something shown here and see a problem?** Please open an issue.
