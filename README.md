<div align="center">

<img src="docs/logo.png" alt="v0idFPS logo" width="140">

# v0idFPS

**Lifts the 30 FPS limit of PS4 and PS5 games: 60, and now up to 120 FPS.**<br>
One patch for all games, no other payload, everything in memory.<br>
**For PS5 consoles only.** Free and open source, needs homebrew. Accepts system software 1.00 to 14.42. Made on 14.23, and reported working from 8.40 to 14.42.

![Version 1.0.2](https://img.shields.io/badge/version-1.0.2-5ce6a0)
![PS5 console only](https://img.shields.io/badge/console-PS5_only-8654ff)
![Early stage](https://img.shields.io/badge/status-early_stage-ff9f5c)
![Accepts 1.00 to 14.42](https://img.shields.io/badge/accepts-1.00_to_14.42-46beff)
![Made on 14.23](https://img.shields.io/badge/made_on-14.23-8654ff)
![License GPL-3.0-or-later](https://img.shields.io/badge/license-GPL--3.0--or--later-46beff)

<img src="docs/app/fps.png" alt="The app on the TV: a thin bar with the FPS of the game and off, 60 or 120 for all games, all games with their covers, and the options of one of them" width="720">

</div>

> [!WARNING]
> **Early version, use at your own risk.** With versions before 0.43 a few consoles crashed, and one person had to reinstall the system software. What most likely caused it is gone since then.
> With Frame Gen on, two people with 1.0.1 had a game or the console freeze. It is optional and off by default: save first when you try it.
> **Close your game before you send the file**, and back up your saved games.

It is meant for games that the PS5 could draw faster but that are held at 30. If something goes wrong, or right, a short
[report](https://github.com/v0idwalker-ai855/v0idFPS/issues/new/choose) helps a lot.

**Contents:** [New in 1.0.2](#new-in-102) · [120 FPS](#120-fps) · [What it does](#what-it-does) · [The app](#the-app) · [Compatibility](#compatibility) · [How to help](#how-to-help) · [Installation](#installation) ·
[How to use it](#how-to-use-it) · [Tested games](#tested-games) · [Problems](#problems) · [How it works](#how-it-works) ·
[Build it](#build-it-yourself) · [Credits](#credits)

## New in 1.0.2

- **120 FPS soon after the start of a game.** Before, it could take half a minute
- **Games of the Frostbite engine go up to 120**, at their own speed, and whoever drives sits still
- **"Stable" is steady now:** close to 120, or 60 without stutter
- **60 FPS and Frame Gen together**, on a screen with 120 Hz: 60 drawn by the game and 60 in between, for games that hold 60
- **Frame Gen in PS5 games** looks much cleaner and costs less, most of all in 4K. Still optional, off by default and experimental
- **New look**, with a tab to arrange the app as you like
- **Gets along with a HEN** that has a frame rate or 120 Hz option of its own
- **A game at twice its speed** is noticed more often, and gets its limit back
- **720p**, in games that let their resolution be changed
- **VRR**, experimental and off by default. Not tried on a TV with VRR yet
- **A summary at the end of the log**, so that one picture of it is enough for a report
- Games that are chosen in the menu of a collection, and the counter on older system software

[Download](https://github.com/v0idwalker-ai855/v0idFPS/releases/latest) · [All changes](CHANGELOG.md)

## 120 FPS

It is **off until you turn it on**, and still experimental. The limit is now the console itself: light games reach 120, heavier ones land somewhere between 60 and 120.

**What you need:** a TV or monitor that takes 120 Hz, and the 120 Hz output on Automatic in the console, under *Settings › Screen and Video*.

| | What you get | What it costs |
| --- | --- | --- |
| **Maximum FPS** | All the console can draw, between 60 and 120 | While a game is below 120 the picture may tear, on a screen without VRR |
| **Stable** | 120 where the game holds it, otherwise a steady 60, without tearing | A game that could do 90 stays at 60 |

Good to know:

- Turn it on **before** you start the game. If the game was open already, close it and open it again
- The screen goes black for a moment, a few seconds after a game starts: that is the TV changing to 120 Hz
- At 90 degrees a game goes back to 60, and at 95 all of them go back to 30 until the console is cooler
- Seen working on system software **14.23** and, in reports, on **13.20** and on **13.60** with a PS5 Pro. On another version please [tell us](https://github.com/v0idwalker-ai855/v0idFPS/issues/new/choose)
- With the picture in 4K a game can stay at 60. The same game reached 120 in its mode with a lower resolution
- Turn off the 120 Hz or FPS option of any other program, such as a HEN. Two at once may get in each other's way

## What it does

Many games ask the console for 30 pictures a second, even when the console could show more. v0idFPS answers that request with "every refresh", so
the game can go up to 60. With 120 FPS on, the output of the console runs at 120 Hz and the game can go up to that.

It is a small file (`.elf`) that you send to your PS5. It adds an app to your **games**, and from there you turn it on and off with simple switches.

- **One method for all games.** Nothing is made for a single title, so there is no list of games to wait for
- **Game files are never changed.** Everything happens in memory, while the game runs
- **It is not magic.** It cannot make a game faster than the console can run it
- **It does not reach 60 or 120 in every game.** Some are too heavy, and some have the limit inside their own code. For two engines that do, there is a [way as well](#features)
- **It does not invent pictures unless you ask for it.** By default every picture is one that the game drew. [Frame generation](#frame-generation-optional)
  is a separate, optional and experimental switch, off until you turn it on

### Features

| | |
| --- | --- |
| **120 FPS** | New: the system is told that the game that is starting may use it, for as long as it runs. [More about it](#120-fps) |
| **60 FPS** | Lifts the 30 FPS limit in PS4 and native PS5 games, of any engine that asks the system for it |
| **Limits inside the engine** | Several engines of PS4 games that hold themselves at 30 are recognized by what they keep in memory, and go to 60 or more. If anything is not exactly as expected, nothing is changed |
| **Smooth movement** | In Unity games the clock that moves things follows the pictures, so walking does not judder and the game keeps its normal speed |
| **Switches** | A big one for all games and one for each game. They also work inside a running game, where its code can be read |
| **Right speed** | If a game of its own engine is found to run too fast, its smallest time step is corrected. If that does not help, it gets its 30 FPS limit back. Works where the clock of the game can be found, and is new: see experimental |
| **FPS counter** | The app shows the pictures per second that it measures, and the temperature of the console |
| **Protection from heat** | At 90 degrees from 120 to 60, at 95 back to 30 until the console is at 87 |
| **Updates** | Looks for a new version when you ask it to, and starts it |
| **Interface: arrange the app as you like, in 20 languages** | Starts in the language of your console. Native speakers have not reviewed the translations yet |

**Experimental**, which here means tested with simulated games and hardly, or not yet, with real ones:

- **Frame generation**, off by default. Seen working in two real PS4 games and in one very heavy PS5 game, with some traces in fast turns. [More about it](#frame-generation-optional)
- **Right speed**, as above
- **Unreal games:** holds the engine's own limits (`t.MaxFPS`, `rhi.SyncInterval`) in PS4 games. In PS5 games the limit is lifted and nothing else is touched
- **Games that hold themselves back:** if a game still measures 30, its own waits are shortened. If that brings nothing, they are put back
- **Graphics tab:** sharper picture in PS4 games of any engine. Also full internal resolution, sharper textures and no
  motion blur in Unreal, and sharper textures in Unity. These may lower the FPS
- **Internal resolution:** from 50 to 150 % in Unity games and in PS4 games of Unreal. PS4 games of other engines can be told that they run on a normal PS4, and PS5
  games that the TV has 1080 lines. It works in games that go by it
- **Counter on the TV:** the FPS and the temperature on top of the game, off until you turn it on. Colour and size of each, position and background
  are yours to choose. It is drawn in the system's own screen

### Frame generation (optional)

You never have to use it. It is **off by default**, it has a tab of its own, and you turn it on for one game at a time, before starting that game.
If the game turns out to reach 60 by itself, Frame Gen turns itself off there.

**What it is for:** games that v0idFPS alone cannot bring to 60, because they are too heavy or because the limit is inside their own code.

**What it does:** it puts one generated picture between two that the game drew. A game at 30 then *shows* up to 60 pictures a second.

**What it does not do:** the game still runs at 30. The app and the counter on the TV always show both numbers apart, such as `60 FPS (30 + 30 FG)`:
30 drawn by the game and 30 generated.

**What it costs:**

- The controls respond a little later
- Moving edges can leave a ghost, most of all with a fast camera
- The graphics chip works more, so a very heavy game may draw fewer real pictures than before

**Where it works:** PS4 games up to 1080p that hand over their pictures in the usual way and have some memory left. So far it has been tried in **one**
real game: 30 drawn and 30 generated. Fast turns of the camera look better since 0.40, with traces left around the character. The app says so where it is not possible, and it stops
by itself if the game gets slower for it.

**When there is no memory left for it** (new in 0.41, experimental, not yet seen working in a real game): v0idFPS notes that, and at the next start the game gets a
little less memory, so that there is room. If the game closes within a minute of that, it gets all of it back and this is not done again. Save first.

**Save first when you try it.** Twice a console switched itself off in a PS4 game: once with a test version of this, once with the sharper picture of the Graphics tab. If that happens, v0idFPS leaves frame generation off for that game
at its next start. 

**In PS5 games** it was seen in one very heavy game in 4K: 30 drawn and 30 generated, taking the chip about 3.5 of the 33 milliseconds of a picture. Bars and fences can still break now and then while the camera turns.
It does not start in PS5 games with Unreal Engine.

**With 120 FPS on**, a game that holds 60 gets 60 pictures in between: 60 of its own and 60 generated. Seen in one real PS4 game. The app only offers both together where a game is not known to draw less

## The app

| One game, with all that is its own | Frame Gen, optional |
| --- | --- |
| ![The page of one game: on or off, 120 FPS, Frame Gen, resolution and picture](docs/app/graphics.png) | ![A game that shows 60 real and 60 generated pictures](docs/app/framegen.png) |
| **Options, with the counter on the TV** | **Interface: arrange the app as you like, in 20 languages** |
| ![The options, with the counter on the TV](docs/app/options.png) | ![The Interface tab, with five ways to arrange the app](docs/app/interface.png) |

<details>
<summary><b>The same app on a phone</b></summary>

<img src="docs/app/phone.png" alt="The app on a phone" width="320">

</details>

*These pictures show the real app with made-up games.*

## Compatibility

**Console: PS5 only.** It works with PS4 games and with PS5 games, but only when they run on a PS5. It does not run on a PS4 console.

| System software | Does it start? | Tested? |
| --- | --- | --- |
| **14.23** | Yes | **Yes**, a lot, on one console. This is the one it is made on |
| **14.42** | Yes | Reported on a PS5 Pro and others: 60 works. One game ran at twice its speed there |
| **14.40** | Yes | Reported: 60 without drops for half an hour in one game. In others nothing changed, or the game froze once |
| **14.10** | Yes | It starts, as seen in a log. Nothing more is known |
| **14.00** | Yes | Reported: it runs. Two games stayed at 30 with 1.0.0, 1.0.1 has a way for their engine and waits for a new test |
| **13.60** | Yes | Reported on PS5 Slim, PS5 and PS5 Pro: 60 in two games, 120 in one |
| **13.20** | Yes | Reported: 119 in one PS4 game |
| **13.00** | Yes | Reported: the menu of one collection goes to 120, its games do not. Another program on that console may be the reason |
| **12.70** | Yes | Reported with an older version: an hour at almost constant 60 in one game. With Frame Gen on, another game froze the console |
| **11.60** | Yes | Reported on a PS5 Slim: works at normal speed in one PS4 game, another one stays at 30 |
| **8.40** | Yes | Reported: a steady 60 in one game |
| All others from 1.00 | Yes. It says on screen that this version is untested | **Not yet.** Save your game first |
| Above 14.42 | No. It says so on screen and changes nothing | |

You need a PS5 where you **already run homebrew**, with **kstuff** loaded. v0idFPS does not unlock a console.

## How to help

You do not need to know how to program. The most useful things right now, in this order:

1. **Try it on system software that is not in the table above** and [tell us](https://github.com/v0idwalker-ai855/v0idFPS/issues/new/choose) your version and whether it
   starts. "It works" is as useful as "it does not"
2. **Say how a game runs:** its name, its number (CUSA or PPSA), the FPS before and after, and whether it goes at the right speed
3. **Add your log, always if you can:** **Report › Copy the log** in the app. It is what helps most, because it shows what happened inside. It is plain text, so you can read it before you send it.
   You can also open the app on your phone, at `http://<PS5 IP>:8614`, and copy it there
4. **Correct a translation:** all texts are in [`src/lang.txt`](src/lang.txt)

Reports are welcome in English and Spanish.

## Installation

1. Download **`v0idFPS_v1.0.2.elf`** from [Releases](https://github.com/v0idwalker-ai855/v0idFPS/releases). If you want the version that more people have used, take
   `v0idFPS_v0.22.elf` there.
2. Get your console ready for homebrew as you always do, with kstuff loaded.
3. Send the file to your PS5, in one of these ways:
   - **From a PC or phone:** with any payload sender, to the IP address of your PS5 and port **9021**. On Linux or macOS:
     ```sh
     nc <PS5 IP> 9021 < v0idFPS_v1.0.2.elf
     ```
   - **From the console:** put it in the payloads folder of your HEN and start it from there.
4. A notice on the screen says that v0idFPS is installed, and its version.

**Where is it?** The app installs itself among your **games** on the PS5 home screen. Up to 0.44 it was under Media: that old icon is taken away by itself. If it stays, delete it with the Options button.

```
PS5 home screen  ›  Games  ›  v0idFPS
```

The icon stays there, but the payload does not: it has to be sent again after each restart of the console. If you use
[Payload Manager](https://github.com/itsPLK/ps5-payload-manager), v0idFPS adds itself to the list of what that starts and comes back by itself. The app has a switch for it.

**Updating:** **close your game first.** The app does not offer 1.0.2 yet, so send this file yourself. For later versions press **Check for updates** in the app. It asks this repository, over HTTPS and only when you press it. The new version is kept in
`/data/VoidFPS`, so an older file that you send after a restart starts it instead; to go back, delete `update.txt` there first. Or just send the new
file: it takes the place of the one that is running.

## How to use it

1. Open **v0idFPS** among your games. Opening it turns it on for all games.
2. Under **All games**, choose **60** or **120**.
3. Start a game. That is all.
4. Go back to the app whenever you like: it shows the engine of the game and its FPS.

| Switch | What it is for |
| --- | --- |
| **All games: Off / 60 / 120** | How far all games may go |
| **Maximum FPS / Stable** | With 120 on: all the console can draw, or no tearing |
| A cover | Opens that game: on or off, 120 FPS, Frame Gen, resolution and picture |
| **Movement at 60**, in a game | Unity games. Turn it off if movement looks wrong |
| **Frame Gen**, in a game | Optional and experimental. Turn it on **before** you start the game. That game then goes out at 60 Hz, not 120 |
| **Sharper picture**, in a game | Turn it on **before** you start the game |
| **Options › Turn on when the payload is sent** | No need to open the app each time |
| **Options › Counter on the TV** | The FPS and the temperature on top of the game |
| **Options › Icon** | Among your games, or under Media |
| **Options › Notices on screen** | Turn the messages on or off |

You can also open the app on a phone or PC in the same network, at `http://<PS5 IP>:8614`. Do not open that port to the internet.

**Please do not use it while playing online.**

## Tested games

On one PS5 with system software 14.23, PS4 versions:

| Engine | Result |
| --- | --- |
| Unity | Two games. 60, one of them measured while playing, with smooth movement |
| Unity, a PS5 game | 60 measured, at its normal speed |
| An engine of its own | 60 measured |
| Another engine of its own | 57 to 60 measured while playing, at its normal speed |
| An engine with a 60 FPS mode that its games do not use | 60, at its normal speed. Its steps follow its pictures since 1.0.0 |
| Frostbite | 60 from the start, at its normal speed. A character can flicker |
| Unity with 120 FPS on, PS4 and PS5 games | 120, at normal speed |
| Engines of their own with 120 FPS on, PS4 games | From 60 to 120, depending on the scene |
| One more engine of its own, used by many PS4 games | From 30 to between 116 and 125 with 120 FPS on. Since 1.0.1, one game |
| Unreal Engine with 120 FPS on, a PS4 game | From 40 to 120, smooth and at its normal speed. Since 1.0.1 |
| The engine with a 60 FPS mode, with 120 FPS on | About 90 while playing |
| A very heavy PS5 game | Stays below 60. It is too much for the console |

All without Frame Gen, except the last one, where it turned itself off.

**From reports,** on other consoles:

| System software | Result |
| --- | --- |
| 13.60, PS5 Slim | An open world game: from 30 to a steady 60 |
| 13.60 | 60 in the quality mode of a game |
| 13.60, PS5 Pro | A PS4 game: 120 in its 1800p mode, 60 in 4K. Another one: 80 to 90, uneven on a screen without VRR |
| 14.40 | A Frostbite game: 60 without drops for 30 minutes. A character flickers |
| 14.42, PS5 Pro | A PS4 game: 60 at normal speed the first time, at twice its speed from then on. Being worked on |
| 14.40 | A very heavy PS5 game: runs too fast, at 40. That was with 0.22 |
| 11.60, PS5 Slim | A PS4 game works at its normal speed. Another one stays at 30 |

**Known not to work yet:** some versions of a game have other code inside and stay at 30, and some PS5 games hold themselves at 30.

Have you tried one? [Tell us how it runs](https://github.com/v0idwalker-ai855/v0idFPS/issues/new/choose), also if it does not work.

## Problems

| What you see | What to do |
| --- | --- |
| The game stays at 30 | Its limit may be inside its own code, or the console cannot draw it faster. Send a report |
| 120 is on and the game stays at 60 | Close it and open it again. Then look at *Settings › Screen and Video* of the console, and whether your screen takes 120 Hz. With **Stable**, a game that does not hold 120 stays at 60 |
| The picture tears | Choose **Stable** |
| The game runs too fast | Some games count time in pictures. The ones known for it keep their limit at first. In others v0idFPS tries to correct it or gives the limit back. If it does not, turn that game off with its own switch, and please report it. One game at twice its speed was not noticed by 1.0.1, which is fixed for the next version |
| A game freezes | Reported twice, once after some minutes at 60. The cause is not known yet. Save often, and send your log if it happens to you |
| The FPS go up and down | The console draws what it can. With 120 on, **Stable** is steadier |
| "An error has occurred in the system software" | Seen with PrefBar next to the counter of a HEN. Do not use both, and restart the console |
| Nothing changes, and a HEN or another program has its own 120 Hz or FPS option | Turn that option off, or start v0idFPS without that program once, and send the log |
| The app says "No connection" | The console was restarted. Send the file again |
| A switch does nothing in a running game | The console protects the code of some games. Close the game and start it again |
| A game closes | Turn it off. After two times v0idFPS leaves that game as it was |

**Your log:** open the **Report** tab in the app: it fills in the report with the game, the versions and the log, and you send it on GitHub.
You can also press **Copy the log** and paste it. On the console it is `/data/VoidFPS/log.txt`, and the settings are in
`/data/VoidFPS/config.txt`.

## How it works

1. It notices when a game starts and looks for the place where the game keeps the address of the system's frame rate function.
2. For 120 FPS it tells the system that this game may use 120 Hz. That is gone when the game closes.
3. That place is pointed at a small function that asks for every refresh. The system library, which all processes share, is not touched.
4. In Unity games it finds the clock that moves things and sets it to follow the pictures.
5. It counts the pictures. If the game still stays at 30, it tries the experimental ways above and puts everything back if they do not help.

The code is in [`src`](src): [`watch.c`](src/watch.c) finds the games, [`unity.c`](src/unity.c) and [`icall.c`](src/icall.c) are for Unity,
[`unreal.c`](src/unreal.c) for Unreal, [`frostbite.c`](src/frostbite.c) and [`sixty.c`](src/sixty.c) for the two engines with a limit inside, [`gpu`](gpu) sharpens the picture and makes those in between, [`ui.html`](src/ui.html) is the app and [`lang.txt`](src/lang.txt) has
all its texts. Corrections to the translations are welcome.

## Build it yourself

You need Linux, Python 3 and the [ps5-payload-sdk](https://github.com/ps5-payload-dev/sdk), with its `crt` folder of 27 December 2026 or later:
older ones do not know 14.23, 14.40 and 14.42.

```sh
PS5_PAYLOAD_SDK=/opt/ps5-payload-sdk make     # makes v0idFPS_v1.0.2.elf
make check                                    # tests with simulated games, on the PC (needs gcc)
```

## Credits

By **[v0idwalker-ai855](https://github.com/v0idwalker-ai855)**. Thanks to:

- [ViceTuner](https://github.com/HSgod/ViceTuner) by HSgod (GPL-3.0): the Media tile, and how a smallest time step of 1/30 s makes a game run too fast. Its frame generator showed how the PS5 wants such work written
- [ps5-force-120hz](https://github.com/dsancalm/ps5-force-120hz) by dsancalm and ps-patch-system by [illusionyy](https://github.com/illusionyy): reading them showed that the system itself has to allow 120 Hz to a game. VRR (`src/vrr.c`) uses their patterns for the place in the system's shell (Apache-2.0)
- NeoEnabler by gasb07 (GPL-3.0): that a picture shown as soon as it is ready keeps a game from falling from 120 to 60 at once was seen in a patch of theirs
- ps5-vicefx by windystrife (GPL-3.0): how a game can be told that it has less memory, so that there is room for pictures in between
- ps5-mvfg by Swordpdf (GPL-3.0): which memory a game may run code of its own from
- [etaHEN](https://github.com/etaHEN/etaHEN) by LightningMods and contributors (GPL-3.0): its headers say how the chip is told what to do
- FBTools by txt231: how the Frostbite engine describes its settings. Facts only, no code was taken
- Lance McDonald: that a step of a fixed length has to go was known from his 60 FPS patch. No code was taken
- [Payload Manager](https://github.com/itsPLK/ps5-payload-manager) by itsPLK: what starts v0idFPS by itself
- The authors of **kstuff**, without which this would not run
- [theghostonline](https://github.com/theghostonline1): why a game can freeze at 60, and that waiting for the chip's own word stops it
- [LPZ-Framegen](https://github.com/Lilpez/LPZ-Framegen) by LPZ (GPL-3.0): how frame generation in PS5 games gets by with a single picture of its own, shows a picture twice and holds the game back
- **[PrefBar](https://github.com/X1NONs/PrefBar) by X1NONs** (GPL-3.0-or-later): the counter on the TV is a part of it, changed for v0idFPS. Its source and
  everyone it builds on are in [`bar`](bar) and [`bar/CREDITS.md`](bar/CREDITS.md)
- [ps5-payload-sdk](https://github.com/ps5-payload-dev/sdk) by John Törnblom (GPL-3.0-or-later)
- [fps60](https://github.com/eladharels/ps5-60FPS) by eladharels: the idea of a page with one switch per game. No code was taken
- [PS4-PS5-Game-Patch](https://github.com/illusion0001/PS4-PS5-Game-Patch) by illusion0001 and everyone who wrote patches for it: reading them showed how games hold themselves at 30. No code was taken
- [FidelityFX FSR 1](https://github.com/GPUOpen-Effects/FidelityFX-FSR) by AMD (MIT): its RCAS method sharpens the picture. Written anew here

## Support

v0idFPS is free and always will be. If you want to support my work, you can do it on [Patreon](https://www.patreon.com/cw/VoidWalker355). It is optional and does not unlock anything.

## License

[GPL-3.0-or-later](LICENSE). If you share a changed version, share its source too.

## Disclaimer

This is a personal and unofficial project, free for everyone. It is **not affiliated with, endorsed by or connected to Sony Interactive Entertainment
or the makers of any game**. "PlayStation", "PS4" and "PS5" are trademarks of Sony Interactive Entertainment. Those names, and the names of games and
game engines, are trademarks of their owners. They are only used as technical notes about compatibility.

- It contains **no games, no game files, no game code and no keys**, and nothing that unlocks a console
- It is meant for **games you own**. Please do not ask for games here, or share them
- It comes with no warranty and you use it at your own risk. A game may close or misbehave, so save often. Changing a console may also go against
  the terms of its online service

**Do you own something shown here and see a problem?** Please open an issue.
