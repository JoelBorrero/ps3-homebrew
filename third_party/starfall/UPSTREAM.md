# Starfall (upstream copy, one file changed)

Copy of the source of Starfall, a space shooter in C and SDL2 that makes all its pictures and sounds in code, taken for
ticket 040 (Starfall on the PS3).

- Source: https://github.com/jeremystevens/starfall
- Commit: `f4f8f10175bcb095703e0ff30ce984ff3542a077`
- Licence: MIT, see `LICENSE`.
- Left out: `README.md`, the Code::Blocks project (`.cbp`), `Makefile` and `.gitignore`.

**The one change, in `src/soundtrack.c`.** Upstream's title screen plays a tune whose arrangement is under CC BY-SA 4.0
("The Blue Danube"). Its two note tables, their comment and the lines that used them are gone, and
`soundtrack_play_title` plays the voices of the game's boss theme instead. Comments elsewhere still name the tune, as
upstream wrote them. No notes of it are in this repo.

The two tunes that stay, with the sources upstream states in `src/soundtrack.c`:
- Edvard Grieg, "In the Hall of the Mountain King" (1874): Mutopia Project music ID 1888, Grieg's own piano reduction,
  public domain. The boss's theme, and here the title's.
- Frederic Chopin, the Funeral March of the Sonata Op. 35: the 1840 Breitkopf & Haertel first edition, from the facsimile
  of Chopin Online (CFEO/OCVE), public domain. The game over tune.

Every other file is kept exactly as upstream, notices included (decision D18). What the port changes is apart, in
`ports/starfall/starfall.patch`.
