# Changelog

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
- 120 Hz switch for PS5 games, if the TV and the game support it
- Experimental, tested with simulated games only: Unreal's own limits, shortening a game's own waits, the Graphics tab, and a sharper picture for PS4
  games of any engine
