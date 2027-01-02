# The counter on top of a game

[PrefBar](https://github.com/X1NONs/PrefBar) 0.4.2 by X1NONs, GPL-3.0-or-later, cut down to what draws. Its own sources are in [CREDITS.md](CREDITS.md).
`src/start.cpp` is new. v0idFPS sends the text, see [`../src/bar.c`](../src/bar.c).

Changed, and marked with "v0idFPS" in the code:

- Draws from the system's own update of the screen. From a thread of its own only on systems where that cannot be had: below 7.60, 8.30 to 8.60, and 10.xx
- If another counter draws there already, goes before it by changing only the address that its jump leads to
- Touches the screen only when the text changes, never reads the controller
- Has its own port and its own files, so that it is not mixed up with PrefBar

`make bar` makes `bar.elf` again.
