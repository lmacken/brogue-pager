# The tests

`tests/run` answers one question without a Pager: does Brogue still work, and is it still
Brogue? It takes about seven minutes on a PC with twelve cores. On GitHub it took forty, on the
two cores that a private project gets there.

    tests/setup             # once: the compiler and a container (podman or docker)
    tests/run               # everything
    tests/run saves sound   # some of it
    NEW_GOLDEN=1 tests/run golden   # how the games look now is right from now on

It ends with status 0 when all is well, 1 when something is not, and 2 when the tests could
not run at all, for want of the compiler or the container. That is not a pass.

`tests/run` goes into the container by itself. With `--here` it uses this machine's own
`gcc`, `make`, `python3`, `shellcheck` and `qemu-mipsel`.

## On GitHub

`.github/workflows/tests.yml` runs all of it for every push to `main` and for pull requests.
Of a failed run it keeps the logs and the pictures.

## How a run works

The game is built with a second backend, `engine/pager/pager_headless.c`, in place of the
Pager's hardware. It has no panel, buttons or buzzer, and a clock of its own, so a run is
the same run every time, however slow the emulator is. What comes out of a run is a hash of
the pictures, where the game was then, and pictures at places that a test names.

There are four builds: that one for this machine, the same with the address and undefined
behaviour sanitizers, the same for the Pager's processor, which runs in qemu, and **the plain
Brogue**: the same engine with nothing of the port in it (`PLAIN=1`). Brogue records every
game, so the plain one can play what was played on the port. If a single monster rolled
another number, it says "out of sync". That is how the tests know that the rules are still
upstream's.

## What is tested

| | |
|---|---|
| `engine` | without the lines between `#ifdef PAGER` and `#endif`, every file of the engine is upstream's, byte for byte, and `engine/UPSTREAM` lists those that have such lines |
| `dungeons` | the program for the Pager digs the same dungeons as the plain Brogue, down to the last item, in all three variants |
| `golden` | nine games in the program for the Pager go as they always did, picture for picture; the plain Brogue agrees with them |
| `green` | sixteen games, in all three variants, are played in the plain Brogue with its keys `x` and `>` (`keys.c` is its keyboard) and on the port with GREEN alone, to the hero's death: the two recordings are the same file. Two more are played in Brogue's wizard mode, where he cannot die: those recordings are the same as far as the shorter one goes. With the sanitizers |
| `win` | the whole way by the buttons alone, in Brogue's wizard mode: the hero puts on the wizard's ring, takes the stairs down to depth 26, goes to the Amulet by the map, picks it up and takes the stairs up and out. The plain Brogue plays the recording to its end: a victory. The game begins with Brogue's welcome alone. With the sanitizers |
| `monkeys` | random buttons, 48 monkeys, with the sanitizers; the plain Brogue agrees with every game they played |
| `buttons` | what each button does, and that looking and menus take no time; every page of the menu and every line of the title; settings are kept; a game by hand to its end; a dungeon by its number in Rapid Brogue; the cursor on a place that there is no way to. With the sanitizers |
| `scenes` | a situation is laid out, and then played with the buttons: what GREEN's advice does about fire, gas, webs, holes, hidden doors, levers, a full pack, a key and what it opens, somebody no weapon hurts, a phantom, an eel, burning grass, an island in the lava, the Amulet washed away; what a menu may not give away; easy mode; whose scores are shown. With the sanitizers |
| `rooms` | each of upstream's special rooms is built into five dungeons (where it fits), and GREEN alone, with its advice and a hero who is hard to kill, comes through it and down the stairs |
| `stops` | a game is stopped at one picture after another, while something flies or a question is asked; at the hero's end; when nothing can be written any more; with a header or a last command that did not make it to the disk; a game of another version. Nothing is lost, and nothing happens twice |
| `watch` | a recording can be followed, stopped, slowed down and left |
| `saves` | a game is stopped, and goes on the same from its snapshot and from its first turn |
| `broken` | damaged games, snapshots and settings, 80 of them: no harm is done, and a damaged snapshot never makes another game |
| `battery` | the game is cut off in the middle, 28 times, also while it plays by itself: it is still there, and whole; and told to stop, it loses not a turn |
| `radio` | names of networks out of good, damaged and hostile beacons, with the sanitizers |
| `lights` | the light in the direction of an enemy, the motor, and the backlight; and off is off |
| `sound` | there are effects, they do not clip, and with the volume at 0 there is nothing |
| `payload` | `payload.sh` with stand-ins for the Pager's commands and services: whatever it stops, it starts again, and nothing else, also when the game crashes, when it is told to stop, or when the Pager refuses its screen |
| `package` | the zip that `tools/package` makes has the program for the Pager, the tiles and the licences in it, and nothing else |
| `device` | that very program, in the emulator, with files for its panel, buttons and lights: it draws, buttons lead into a dungeon, and it saves when it is told to stop |
| `scripts`, `docs` | shellcheck on the shell scripts; what the two READMEs link to is there |

`check.py` has the parts that look at files, pictures and sound.

What only a Pager can tell: how fast it is, how it sounds, and how the buttons feel.
