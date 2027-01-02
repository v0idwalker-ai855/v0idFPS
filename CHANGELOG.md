# Changelog

## 1.0.2

Much of this was seen on one console with 14.23 while it was made: the new app, 120 FPS from the start, the Frostbite engine above 60, 60 and 60 in between, and Frame Gen in one very heavy PS5 game. VRR, and pictures in between from the
beginning were only tried with simulated games. Not all of the tests with simulated games were run again for the last changes.

- **New look.** One list of games with the ones played last on top, the FPS of the running game in a thin bar across the screen, and a tab to choose the layout, the size, the covers and where things go
- **The Frostbite engine goes up to 120.** Before it stayed at 60. Its steps follow what the game really draws, between 60 and 120, so that it keeps its speed. From its next start on it begins at 120
- **Whoever drives no longer trembles in the seat in that engine.** Above 30 FPS its animations were moved only in some of the pictures. Found by the name of the setting, so not for one game alone, and put back when v0idFPS is off
- **"Stable" is steady now.** It let a game stay anywhere above 78 FPS at 120 Hz, and 85 to 105 look uneven on a screen without VRR. Now it is close to 120 or a steady 60, found within seconds, and changing between the two takes effect at once. Seen on a console
- **120 Hz and Frame Gen together**, for games that hold 60: 60 of their own and 60 in between. Where a game does not hold 60 it goes back to 60 Hz by itself
- **Pictures in between begin a few seconds after the start** in a game where they have worked before. The first time they still wait for half a minute. If the game closes soon after that, they wait again
- **Lamps and the edges of the picture stay whole much more often** with Frame Gen in PS5 games. Bars and fences can still break while the camera turns
- When 120 Hz were accepted but the screen stayed at 60, they are asked for once more
- **A game that can freeze above 30 keeps its limit unless what keeps it from freezing is in place,** also where its owner has turned it on by hand. When the file was sent while such a game was open there was no room for it, the limit went all the same, and
  the game stood still a minute later. Seen on a console
- **120 Hz with the sharper picture on, in a game with hardly any room for us:** how fast the TV runs could not be asked, so the game stayed at 60. It is asked as soon as it is clear that the sharper picture does not work there
- Opening the app with buttons during a game is gone
- **Credits in the app:** all projects that this one learned from or builds on
- **120 FPS from the start.** The system had said yes as the game opened its output, and v0idFPS looked a moment too early and missed it: it asked again up to half a minute later. Seen in every log so far. It also notices sooner that the TV
  runs at 120 Hz, finds the settings of Unreal Engine without holding up everything else, and follows a game that closes its output and opens it again
- **A game could stay at 60 with the TV at 120 Hz,** if it was told so before its pictures were counted
- **Frame Gen in PS5 games looks better and costs less.** Every piece of the picture is compared with those around it before it is used. Before, patches of light and edges broke into squares in fast turns. In 4K it starts the light way at once
- **A summary at the end of the log:** game, version, engine, FPS, what holds it back and why there are no 120 Hz, for the last three games. One picture of the end of the log is enough for a report
- **Next to a HEN with a frame rate or 120 Hz option:** that option took the place where a game asks for its frame rate, and the limit stayed. v0idFPS takes it while it is on for that game, and gives it back
- **Frame Gen does not start in PS5 games with Unreal Engine.** A console froze or switched off in one while it was on (#15), and it is not known yet why. Their limit goes as before
- **More versions of the games whose engine has a 60 FPS mode of its own:** one of the places with a step of 1/30 looks different in them. Only tried with a simulated game
- **Collections of games:** the game that is chosen in the menu is a program of its own. It is followed now also where the system gives it no title
- **VRR, experimental and off by default.** With 120 FPS on, a TV with VRR can follow the game, so that 60 to 120 FPS look smooth. The system's shell reads what a game may do before the game starts, so one call in there goes
  through 64 bytes of ours. Only in memory. If the place is not found exactly once, or another program for it is running, nothing is changed. If the console goes off right after it was switched on, it is off at the next start
- **720p** for Unity games, PS4 games with Unreal Engine, and PS5 games that ask how many lines the TV has. Most games do not let their resolution be changed
- **A game that goes at twice its speed gets its limit back** also when most of its clocks are right. Seen in a report: 4 clocks went by the picture, 26 by the time, and that was not enough before
- **The counter on the TV below 7.60, on 8.30 to 8.60 and on 10.xx:** it never came up there, because those systems do not take the way it is drawn. They get the other way now


## 1.0.1

Tried for a short time on one console with 14.23: the new app and the new engine. What came after that was only tried with simulated games when it was released: the counter, menus, USB drives and the rule for games that close.

- **New app.** Your games as covers, the ones played last on top, a search field, and everything about one game on its own page. Off, 60 and 120 are one control
- **One more engine, used by many PS4 games: 60 and 120 by its own limit.** It is recognized by the names it gives to its settings, so not by a list of games or versions. Those games go by the time a picture really took, so they
  should keep their speed. Seen with one game on one console: 30 to 120, by itself
- When the file is sent again and it is the same version, the notice says "Loaded". "Updated" only for another version
- **A game that closes right after it got 120 Hz, two times in a row,** runs without them from then on, and a notice says so. They can be turned on again in the app
- Games that start with a menu and then hand over to another program are followed into that one
- **Frame Gen in more games.** It fills up 30, and a heavy game without its limit often draws 37 to 55, so it never began there. Where it is wanted and 60 is not held, three engines are now told to keep an even 30, and it makes 60 of
  that: Unity, Unreal Engine on the PS4, and the new one. The page of a game says when it may be worth a try. Only tried with simulated games
- **Frame Gen with 120 FPS on:** it never started, because it is made for a TV at 60 Hz. A game with Frame Gen on now goes out at 60 Hz. The two exclude each other for each game
- **Unreal Engine games of the PS4:** two more limits inside the engine give way, and the one that matters is found by the code of the game alone. Before, all of its memory was gone through, which took half a minute
- The counter on the TV no longer goes away and comes back while v0idFPS is busy with a game
- The page of a game says how many FPS it had the last time
- The icon can be among the games or under Media
- "Stable" is the choice for 120 FPS to begin with
- Games on an external USB drive are looked for as well
- The app says that the screen does not give 120 Hz only after two games did not get them
- The app says that the internal resolution does not work in most games yet

## 1.0.0

- **Up to 120 FPS** for PS4 and PS5 games, without another payload. The system is told that a game may use 120 Hz at the moment it starts, in memory only, and that is gone when the game closes. Off by default. It needs
  a screen with 120 Hz. Seen on one console with 14.23: light games at 120, heavier ones between 60 and 120
- **Maximum FPS or Stable.** Maximum shows each picture as soon as it is ready while a game is below 120, so it no longer falls from 120 to 60 at once; without VRR the picture may tear then. Stable waits for the TV, and
  goes to a steady 60 where 120 is not held
- 60 FPS and 120 FPS have their switches on the first page. The app says when the screen or the settings of the console do not give 120, and when a game has to be opened again
- The engine with a 60 FPS mode of its own goes above 60: its own limiter no longer waits, and its steps follow its pictures
- **Starts by itself after the jailbreak**, with [Payload Manager](https://github.com/itsPLK/ps5-payload-manager): v0idFPS keeps a copy of itself and is added at the end of the list of what that starts. On by default,
  with a switch. If you take it out of the list over there it stays out
- The counter on the TV stays on once it was chosen. Before, it turned itself off and saved that
- A game that is closed while it is still starting is no longer read at that moment. That may have been what switched a console off
- PS4 games that can freeze above 30: their work for the graphics chip is put in order first, and only then the limit goes, by itself
- Unity games whose list of functions is one for all classes: their movement clock is found now
- More places for the small code of v0idFPS, so more games can be counted and changed
- Known: Frostbite games stay at 60. One test build of this version took the console down as it was sent, and the cause is not known. Not all tests with simulated games pass yet

## 0.58

- **Frame Gen turns itself off in games that reach 60 by themselves.** 60 of their own always comes first now. After about two minutes at 60 nothing is prepared for Frame Gen in that game any more, also at
  its next starts. If it later stays below 45 for about a minute, Frame Gen comes back. Switching it on by hand starts anew. Not yet tried on a console
- With the two engines of 0.55, having Frame Gen on kept a game at 30. Now 60 is tried first there too, and a game that does not hold it goes back to 30 and gets Frame Gen

## 0.57

- Frostbite games of the PS4: a real game loaded without end in 0.56. The setting that makes a step as long as the picture took is left alone again, that was it
- ... and after loading it ran twice as fast, because each level makes its own count of time at 30. These are at 60 from the moment they are made now. Seen on a console: loads, 60 from the start, at its normal speed
- Known problem: in that game a character can flicker, more so at high speed. The cause is not known yet

## 0.56

- Frostbite games of the PS4: a real game keeps four settings that look alike, and 0.55 left all of them alone. The ones in use are told apart now
- A game that ran well for a minute and is closed soon after no longer counts as one that closed because of v0idFPS

## 0.55

- **Games that were locked at 30 inside their engine, at 60 without Frame Gen.** Two engines of PS4 games so far, each seen with one game on one real console. There is no list of games: the engine is
  recognized by the names or the shape of what it keeps in memory, and if anything is not exactly as expected nothing is changed
  - **Frostbite:** the settings that count are found through the variable of the game that points to them. Up to 0.51 it was another copy of them that was changed. In a running game its clocks are changed
    with them, from the second start on it is at 60 from the beginning. The game does not have to be opened twice
  - **An engine with a 60 FPS mode of its own** that its games do not use: that mode is switched on, with the three places that say how long a picture takes. The same engine ended a game when a new area
    was loaded at 60, because its blur then takes fewer than 3 samples. It takes 3 now
- Neither is used while Frame Gen is on for that game, which needs 30
- If a game cannot keep 60 with the second engine it runs slower for that moment, as it did below 30 before
- An FPS number that made no sense was shown when a game was closed

## 0.51

- Frostbite games of the PS4: seen on a console, both numbers of the setting at 60 from half a second after the start on, and the game still showed 30. So a third setting of the same engine is changed
  now, the one that makes a step of the game as long as the picture took. If a game is still at 30 after about 40 seconds, its rate goes up as well. All of it goes back when the game is switched off in
  the app. Tried only with a simulated game, so watch whether a real one runs too fast or too slow

## 0.50

- Frostbite games of the PS4: in a real game the setting was at 60, but the engine had already read it. The place where it was is kept now, and **from the second start of such a game on** it is at
  60 before the engine reads it. Not yet tried
- The app is kept by the browser of the console: it opens without v0idFPS as well, shows your games and settings as they were, and goes on by itself once v0idFPS runs. Open it once with this version
  running, so that it is kept
- When the console takes the app its way in (after it slept, for one), it comes back by itself. The file no longer has to be sent again for that
- The big switch is remembered: all games off stays off after a new start. Settings are safe on the disk before they take the place of the old ones
- Seen on a console: with only one copy running the game no longer closes and the counter no longer goes to and fro (0.49)

## 0.49

- **Sending a new version while an earlier one runs:** on the console the earlier one was not ended, so both ran, and every one after it. All of them changed the same game at once. Seen in a log:
  a game that closed about 21 seconds after its start, and an FPS counter that went to and fro between a number and "--". Now whoever is there is ended first. **When you come from an earlier version, start
  the console again once**
- The counter keeps the last number for a few seconds when the count has a short gap
- Frostbite games of the PS4: the setting was found in a real game. One of the two numbers is a whole one there, so it was not taken before. Both go to 60 now. Not yet tried

## 0.48

- The FPS of a PS4 game no longer stay at "--" during films that it shows in another way: the video output counts them then. Not while Frame Gen is on. Tried only with a simulated game

## 0.47

- Frostbite games of the PS4: the waits of such a game are never made shorter any more. In 0.46 one real game hung and closed while they were. Its own setting is looked for from 20 seconds after
  its start on, and again a few times while levels load

## 0.46

- The first PS4 games: seen on a console with one of them, it does ask the system for 30, and that limit is lifted since 0.44. It has a second one of its own (Frostbite), which is looked for now
  also when its pictures cannot be counted
- ... and where such a game ends is known better, so that its FPS can be shown and Frame Gen has a place for its notes. Not yet tried

## 0.45

- The app is among the **games** now, no longer under Media. The icon of an earlier version is taken away once the new one is there. Tried on a console: the icon among the games opens.
  Not yet tried: taking away the old one

## 0.44

Not yet tried on a real console.

- **The first PS4 games, built for one fixed place in memory:** these were taken for "not loaded yet". They were said not to ask for a frame rate although nobody had looked, so their limit
  stayed. They are looked at like all others now. In 0.43 such a game could also get our notes in a place that it uses itself: now only where its end is certain, else none are kept
- PS4 games with a limit in their own code: the log now says which of the usual forms of a limit are in it. This only reads, and is there to learn a way for all of them

## 0.43

Tried in one real game.

- PS5 games: the memory around the game is no longer looked through at all, whatever its engine. 0.42 left this out only where Unreal had been recognized. The price: a PS5 game that
  keeps the call for its frame rate in another module stays at 30, and in PS5 games of an unknown engine v0idFPS no longer notices by itself that one runs too fast
- PS5 games made with Unreal: their pictures are not counted any more either, only the limit goes
- A game in whose first minutes the console went off is now really left alone: nothing in it is read or written until you turn it on again. 0.42 said so, but still looked into it
- **PS4 games of the Frostbite engine** that keep 30 in their own settings: these are found by their names and held at 60, without a patch for one game. Tried only with a simulated game. If
  they are not described as expected, nothing is changed and the log says what was seen. A game that then does not reach 60 may run slower than it should: turn it off for that game
- PS4 games to which no code can be added: the log says so, and why there is no Frame Gen and no FPS count
- Frame Gen in PS4 games: where the two pictures do not fit together, the way of the camera is asked as well. In a simulation with a recording of a real game, turning
  the camera breaks less at the sides, around the numbers on top, and in the sky. Fences and the outline of the character can still break
- PS4 games that left "no room for a note", so that Frame Gen could not start: one more place is tried, and the log says why if that does not work either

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
