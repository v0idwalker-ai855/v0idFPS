# v0idFPS 0.15

First public version. One patch for all games: it lifts the 30 FPS limit of PS4 and PS5 games, with an app under **Media**.

**This is a very early stage.** It has been tested on one console, with system software 14.23, and with a few games. It also accepts the other
versions from 14.00 to 14.42 and may well work there, but nobody has tested them yet.

## How to use it

1. Download `v0idFPS_v0.15.elf` below. You need a console where you already run homebrew, with kstuff loaded.
2. Send it to the ELF loader on port 9021, or put it in the payloads folder of your HEN. It is needed again after each restart.
3. Open **v0idFPS** under Media, then start a game. From a phone: `http://<PS5 IP>:8614`.

## Confirmed on the console

Three games so far, all PS4 versions: one made with Unity, one with an engine of its own and one more.

## Experimental, tested with simulated games only

- Unreal's own limits (`t.MaxFPS`, `rhi.SyncInterval`)
- Shortening the waits of a game that still measures 30
- The Graphics tab, with a sharper picture for PS4 games of any engine

## Good to know

- It cannot make a game faster than the console can run it. It has no upscaler and no frame generation
- If a game runs too fast, turn it off with its own switch
- Game files are never changed
- It contains no games and no game code. Use it with games you own
- Do not use it while playing online
- Unofficial and non-commercial, not affiliated with Sony or any game company

Reports are welcome, also for games that do not work: open an issue with the log from **Copy the log**.

## Checksum

SHA-256 of `v0idFPS_v0.15.elf`:

```
0cdfd36e16489be870c74c8a16a13b3d6560fc4d0c09e89462ca7d2bea50fece
```
