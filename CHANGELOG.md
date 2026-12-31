# Changelog

## 0.42

- PS5 games made with Unreal: their memory is no longer looked through while they start. Three people had their whole console switch off, all of them in such
  a game, and one always at the same moment. A log from one of them fits: this is the most likely
  cause. It is **not proven** yet. In these games v0idFPS now lifts the limit and does nothing else, so the app may not show their FPS
- If the console goes off in the first three minutes of a game, that game is left alone from the next start on, and v0idFPS says so. You can turn it on again
- Frame Gen: the sides of the picture tear less when the camera turns. Bars, fences and the sky can still break in fast turns
- Frame Gen in PS5 games: room in memory is now found in one more heavy game. It has been seen running there on a console, but the game got slower by it, so it
  turns itself off again after a while

## 0.41

Runs on a real console with 14.23. What it changes is not yet proven in real games where it is marked with *. The app does not offer it as an update yet.

- *Two people had their whole console crash with PS5 games. Two weak places were found and closed. It is **not proven** that these were the cause:
  - While v0idFPS put its icon under Media, at the first start of a new version, it could reach into the system from two sides at once
  - While a game started, the system's list of its libraries was read over and over, although the game was changing it. Now it is read seldom, kept, and
    every address is looked at before it is used
- Frame Gen in PS4 games: characters no longer break into blocks. When the camera turns, see-through traces and broken textures can still
  be seen. Tried in one real game
- *Frame Gen, experimental: a game that leaves no memory for it gets a little less at its next start, so that there is room. For any game, without a list, and only
  with Frame Gen on. If the game then closes within a minute, or the console goes off, it gets all of its memory back and it is not done again
- One PS4 game that can freeze above 30 FPS keeps its limit until you turn it off and on again in the app. The fault is in the game: at 60 the graphics chip starts
  on the next picture too early, and both sides wait for each other
- *When you turn that game back on, v0idFPS now keeps its work for the chip in order, which should stop the freezing. It goes by how the game hands over its
  pictures, not by a version of the game
- Frame Gen in PS5 games: says how much memory is free
- First PS5 game seen at 60 on a console, a Unity one, at its normal speed
- Reports of others: it runs on system software 11.60 (PS5 Slim) and 14.42

## 0.40

Tried on one console with system software 14.23. The app does not offer it as an update yet.

**New**

- **Report**, a tab of its own: writes the report for you, with the game, the versions and the log, for you to look at and send on GitHub. On the TV it
  shows a code to scan with a phone
- Frame Gen, PS4 games with pictures above 1920 x 1080: from the next start on such a game is told that it runs on a normal PS4 while Frame Gen is on, so
  that it draws a size that can be done in time
- The app says when a game does not need Frame Gen, because it has 60 by itself, and the log always says why it is not on

**Changed**

- The app is smaller: more games and options fit on the screen
- Frame Gen follows fast turns of the camera a lot better. Tried in one real PS4 game: smoother, with small errors around the character left. It also takes less time

## 0.39 (pre-release)

Everything since 0.22. Tried on one console with system software 14.23, and partly only with simulated games. The app does not offer it as an update.

**New**

- **Frame Gen**, optional and experimental, off by default. It puts one generated picture between two of the game. First real game:
  a PS4 game at 1080p, 30 drawn by the game and 30 generated. The app and the counter show both numbers apart. In a game that has 60 by itself it is not needed and
  stays idle; the app says so
- **Frame Gen in PS5 games** is there as a first try. It has only run with a simulated game, **never on a console, and may freeze it**. Save first
- **Counter on the TV:** FPS and temperature on top of the game, off by default, with colour, size, position and background. Drawn by a part of PrefBar.
  It also works next to the counter of a HEN
- **Open the app with buttons** during a game: L3 + R3 or your own choice, off by default
- Options have a tab of their own
- Starts on system software 1.00 to 13.60 as well. Nobody has tested those yet, and it says so on screen
- For advanced users: 60 FPS patches by others, in the format of [PS4-PS5-Game-Patch](https://github.com/illusion0001/PS4-PS5-Game-Patch), are applied from
  `/data/VoidFPS/patches`, only for exactly the right version of a game. None come with v0idFPS

**Changed**

- **Games known to go too fast keep their 30 FPS limit** until you turn them off and on again in the app: one was reported to go too fast without it
- Other games that go too fast: where the clock of the game can be found, its smallest step is made shorter, and if that does not help the limit comes back
- A game's own waits are only shortened when it really sits at 30, no longer while it is loading
- The log says when a game was running well and then stopped, to tell freezes apart in reports

**Fixed**

- With the sharper picture on, some games showed no FPS

**Known**

- Frame Gen: fast turns of the camera still look like 30, and the controls answer a little later
- A test version with Frame Gen made a PS5 switch off in a PS4 game. The most likely cause is fixed, but that is not proven yet. Should it happen again,
  v0idFPS switches Frame Gen off for that game at its next start and says so
- One PS4 game froze once for one person after some minutes. The cause is not known

## 0.22

- Sharper picture: only takes memory from a game once it has settled, and only if at least 64 MB are left for it. Up to now a game could close
- "Performance" also in PS5 games of other engines: they are told that the TV has 1080 lines. Works in games that go by it
- What is written down inside a game takes less room and stays closer to the end of its data
- Unity: a loading screen that runs at hundreds of pictures a second no longer changes the movement clock
- The log names more of the functions that a game uses

## 0.21

- Internal resolution in Unity games too, by asking the engine, with a look at whether it did
- PS4 games of other engines: "Performance" tells them that they run on a normal PS4 instead of a PS4 Pro. From the next start of the game on
- Both tested with simulated games only

## 0.20

- Internal resolution for each game, in the Graphics tab: 50, 75, 100, 125 or 150 % of its own. For Unreal games. It takes the place of "Full internal
  resolution"; 100 % leaves the game alone. Tested with simulated games only

## 0.19

- Counts the pictures of PS5 games that hand them over inside their command lists, by asking the video output. Without a count the limit inside such
  a game was never dealt with
- Shows the temperature. At 95 degrees games go back to 30 until the console is at 87
- Looks for the clock of a game for longer, and says in the log what it saw

## 0.18

- A notice on the screen when the file arrives: installed or updated, the version and who made it, in the language of the console
- Check for updates in the app: gets the new version from the repository, checks it and starts it

## 0.17

Test version, not tried on a console yet. Contains the changes of 0.16, which was never published.

- Fixed: games with more than one place for the frame rate function were only lifted the first time they were started
- Games that never ask the system for a frame rate are measured, and helped only if they really show 30
- Looks longer for limits that come with a module loaded later
- Tries again later if a film or a heavy scene was in the way
- Counts pictures in more games
- The log says which functions a game uses, and in games with a clock of their own whether they run too fast. That clock is only read

## 0.15

First public version. A test version: tried on one console, with system software 14.23.

- One patch for all games: lifts the 30 FPS limit that PS4 and PS5 games ask the system for
- Movement clock of Unity games follows the pictures
- App under Media and page on port 8614, in 20 languages, with one switch for all games and one for each
- Experimental, tested with simulated games only: Unreal's own limits, shortening a game's own waits, the Graphics tab, and a sharper picture for PS4
  games of any engine
