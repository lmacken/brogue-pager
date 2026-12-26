<div align="center">

# 🗡️ Brogue for the WiFi Pineapple Pager 🍍

**Twenty-six floors down. One amulet. One life. And it fits in your pocket.** 🕯️

<img src="img/hero.gif" width="720" alt="Brogue on a WiFi Pineapple Pager: the burning title; first steps on the first floor; a fall through a hole in the ground; jackals, and a trap that sets the whole room on fire; lightning against a goblin; a conjurer with spectral blades; goblins blown up in a cloud of explosive gas; the pack on the 24th floor, a scroll that draws the map of a lake of lava, and the menu's pages; a dragon's fire, a walk through the lava, and a wand that makes the dragon a friend; the hero's page and the log; on the 26th floor it burns a flight of furies, and the Amulet of Yendor wakes its Warden">

**[🚀 Get playing](#-get-playing)** ·
**[🎮 Buttons](#-buttons)** ·
**[💡 Tips](#-tips)** ·
**[📟 It uses the Pager](#-it-uses-the-pager)** ·
**[🧠 How it works](#-how-it-works)** ·
**[🧪 Tests](#-tests)**

[![tests](https://github.com/lmacken/brogue-pager/actions/workflows/tests.yml/badge.svg)](https://github.com/lmacken/brogue-pager/actions/workflows/tests.yml)

</div>

[Brogue](https://github.com/tmewett/BrogueCE) is one of the great roguelikes: a dungeon that is
another one every time, where grass burns, gas spreads, monkeys steal, and everything you find
is a mystery until you dare to use it. On a PC it wants a mouse, a keyboard and a hundred
columns of text. This is all of that game, Community Edition 1.16, on the Hak5 WiFi Pineapple
Pager, with a screen, menus, controls, lights and sounds made for it.

**Nothing to buy, nothing else to download.** The game is free software, and all of it is in
one small zip. 📦

## 🤯 What you get

- 🏰 **The whole game**: 26 floors and the deeper ones, every monster, item, trap, ally and
  vault. The rules are untouched, and [the tests prove it](#-tests)
- 🟢 **One button for the legwork**: GREEN is Brogue's own keys for exploring and for the
  stairs, and the screen says which before you press. Every decision is yours, as in Brogue
- 💾 **Close it any time.** *Continue* puts you back on the very same turn, even if the battery
  ran out
- 🧭 **Lights that warn you**: the D-pad glows on the side that danger comes from
- 🔊 **Sound**, which Brogue never had, made for a buzzer
- 📡 **Dungeons out of the air**: every Wi-Fi network near you has one of its own
- 📅 **The dungeon of the day**, and dungeons by number: the same number is the same dungeon on
  a PC
- ⚡ **Rapid Brogue and Bullet Brogue**, for when 26 floors are too many for one bus ride
- 🏃 **Quick**: measured on a Pager, *Continue* takes a third of a second, everything scrolls at 18
  pictures a second, and while it waits for you the processor is 97% idle
- 📼 **Recordings** of every game that ended. Watch how it went wrong, here or in Brogue CE 1.16 on
  a PC

## 🎬 In action

| | |
|:---:|:---:|
| ![An incendiary dart hits a jackal, the pack runs over a pressure plate, gas pours out of the floor, and all of it goes up in flames](img/fire.gif)<br>🔥 Burning jackals, meet the gas trap | ![A goblin conjurer sets glowing blades on the hero, who has set the conjurer on fire](img/conj.gif)<br>🔮 A conjurer, on fire, still conjuring |
| ![An unknown staff turns out to be one of lightning, and strikes a goblin in a corridor](img/light.gif)<br>⚡ "Your eucalyptus staff must be a staff of lightning" | ![Purple gas pours out of a burst bloat; the hero gets out of it, and into the arms of a kobold](img/gas.gif)<br>☠️ Never pop a bloat indoors |
| ![The ground gives way, and the hero lands on the next floor, where a monkey and a kobold are waiting](img/hole.gif)<br>🕳️ The quick way down | ![A goblin warren of mud and hay: the hero throws javelins at the goblins in a doorway](img/warren.gif)<br>👺 A goblin warren. Bring javelins |

With its advice switched on, GREEN shows what you would leave behind before the stairs. Here, a
key, and what it opens: 🗝️

<div align="center">
<img src="img/vault.gif" width="480" alt="GREEN leads to a key on an altar and on to the iron door it opens. Behind it are a ring, an armor and wands, each on an altar of its own; the hero looks at some of them and takes one, and cages close over the rest">
</div>

Everything has a description, and everything can be looked at: 🔍

<div align="center">
<img src="img/look.gif" width="480" alt="Looking around: a goblin, how likely it is to hit and how hard, then a sleeping rat and a dart on the ground">
</div>

Your pack, what you can do, the map, yourself and what was said, a button away: 🎒

<div align="center">
<img src="img/menu.gif" width="480" alt="The menu: the pack with a description of each thing, the list of things to do, the map of the floor, the hero, and the log">
</div>

These come from the port itself, dot for dot. In most of them GREEN's advice is switched on, and
it plays. The deep floors of the film at the top are set up for the camera: the hero is put there
with what somebody that deep would carry, and so are the gas, the goblins, the dragon and the furies.

## 🚀 Get playing

**You need** a computer with `curl` and `unzip`, and on the Pager firmware 2.1.0 or later.

### 1️⃣ Get it 📥

```bash
curl -LO https://github.com/lmacken/brogue-pager/releases/latest/download/brogue-pager.zip
unzip -o brogue-pager.zip
```

### 2️⃣ Copy it to the Pager 🔌

Connect the Pager by USB, then:

```bash
ssh root@172.16.52.1 mkdir -p /root/payloads/user/games
scp -O -r brogue root@172.16.52.1:/root/payloads/user/games/
```

The same again updates it later. Your games, scores and settings stay.

### 3️⃣ Go down 🕯️

On the Pager: **Payloads → Games → Brogue**, press any button, and choose *New game*.

### 🔨 Or build it yourself

With `git` and [Podman](https://podman.io) or Docker on Linux (or WSL):

```bash
git clone https://github.com/lmacken/brogue-pager
cd brogue-pager
tools/package       # into build/package/brogue/, and a zip
```

☕ The first time, this downloads OpenWrt's compiler: 700 MB. Then copy
`build/package/brogue` to the Pager as above.

## 🎮 Buttons

![What every button does](img/buttons.svg)

| | Press | To |
|:---:|---|---|
| 🚶 | D-pad | walk, attack, open doors, pick things up; hold it to go on |
| ↗️ | D-pad, two at once | walk diagonally |
| 🟢 | Green | explore, and fight whoever stands next to you; when all is explored, go to the stairs |
| 🔍 | 🟢 Green, held | look around: what is that, and how dangerous is it? |
| 🔴 | Red | rest for a turn, or wait for the enemy to come: you are harder to notice while you do |
| 💤 | 🔴 Red, held | rest until you are well; if you are, search the place thoroughly |
| ⚡ | Power | the menu: pack, things to do, map, hero, log |

In menus, the D-pad chooses, 🟢 **takes** and 🔴 goes **back**. When you aim or look around, ⚡
jumps to the next thing worth a look, 🟢 throws, zaps or walks there (or as near as there is a way),
and 🟢 held shows all of a long description. While something goes on by itself, any button stops
it. Watching a recording, the D-pad makes it faster and slower (up, down) and goes a level back and
on (left, right), ⚡ shows what the hero did not see, 🟢 pauses and 🔴 stops.

🟢 does what Brogue's `x` and `>` keys do (`<`, once you carry the Amulet), step for step:
[the tests](#-tests) play both and compare. What to wear, read, drink and throw, and when to run,
is up to you.

**Rather be advised?** *Settings → GREEN → gives advice*, and 🟢 also shoots, eats, rests, keeps
away from fire and eels, and shows what you would leave behind. That is the port's, not Brogue's.

## 💡 Tips

- 🎒 **Use what you find.** Drink and read unknown things while all is quiet and you are well.
  The kind you have most of is probably good.
- 📜 **Scrolls of enchanting are your levels.** There is no experience in Brogue: killing things
  makes you no stronger. Put your scrolls into one or two good things.
- ✍️ **Give it a name.** In the pack, 🟢 on an unknown thing lets you write on it what you suspect.
- 🚪 **Fight in doorways and corridors**, so that they come one at a time.
- ⛓️ **Free the captives.** A monster in shackles that asks for help becomes a friend for life,
  and an ogre is a very good friend.
- 🌿 **Grass burns**, and whoever burns sets alight what he stands in. Great, if they stand in it.
  Bare ground is safe.
- 🐒 **The monkey stole your potion?** It runs, and drops it when it dies. Darts are good for that.
- 🌊 **Deep water takes things out of your pack.** That is why walking stops at the edge; press
  again to swim.
- 🐍 **Something bit you out of the water?** An eel. Step away from the edge: it cannot follow.
- 🗝️ **A key lies on an altar for a reason.** Look around before you take it: something may happen.
  It opens a room on the same floor. If its things lie on altars, you may take one, and cages come
  down over the others.
- 👻 **Some things no weapon can hurt**, a revenant for one. Keep out of their way, and save a
  scroll of teleportation for them.
- 🌺 **Bloodwort heals.** Save its pods for when you are hurt, and walk into them.
- 🐣 **New to this?** ⚡ → Do → *Make this game easy*, and you take a fifth of the damage, for a
  tenth of the score.
- 🤫 **On the train?** Sound, vibration and lights are in the settings, too.
- 📖 **Want to know it all?** The community's [wiki](https://brogue.wiki) was written for this very
  Brogue.

## 📟 It uses the Pager

| | |
|---|---|
| 🧭 **The D-pad's lights** | a compass for enemies: 🔴 it hunts you, 🟡 it wanders or flees, 🔵 it sleeps. When you are nearly dead they beat like a heart; poison is green, and fire flickers. |
| 💡 **The round buttons' lights** | on when the button does something |
| 📳 **Vibration** | the harder the hit, the longer it shakes. Explosions, too. |
| 🔊 **The buzzer** | hits, doors, splashes, spells, fire, stairs, and a tune for the bitter end |
| 🔆 **The backlight** | set it in the game; it dims and goes out when nobody plays |
| 🔋 **The battery** | in the menu, and a warning in time. If it does run out, the game is safe. |
| 📡 **The radio** | *Other dungeons → Out of the air* listens for networks. It only listens, and sends nothing. The dungeon of "FBI Surveillance Van" is the same for everybody. |
| 🖥️ **The screen** | drawn for 480×222: three sizes of tiles, or letters as in 1980 |

## 🧠 How it works

The Pager is a small machine: a 580 MHz MIPS processor without floating point, and a screen
that is mounted sideways behind a slow bus.

| | |
|---|---|
| 🏰 **The game** | [Brogue CE](https://github.com/tmewett/BrogueCE) 1.16, after Brian Walker's Brogue. The port only adds lines, each between `#ifdef PAGER` and `#endif`. Without them, every file is upstream's, byte for byte. [`engine/UPSTREAM`](engine/UPSTREAM) lists them. |
| 📟 **The rest** | Everything you see, press, hear and feel is new, in [`engine/pager/`](engine/pager). |
| 🔭 **The camera** | Brogue shows 79×29 cells at once, which would be ants here. So the picture glides after you, and enemies past its edge are shown at the edge. |
| 📼 **Saved games** | Brogue saves no games: it records your buttons, and plays all of it again. That takes a PC a moment, and would take the Pager minutes. So a snapshot of the game's memory is kept beside the recording. If anything about it is not right, the recording is played after all. |
| 🔋 **Never half a turn** | Only whole turns are written, the data before the header. A damaged game goes on at the last good turn. |
| 🎨 **Only what changed** | The light in a dungeon moves all the time. What goes to the panel is only what is not there already. |
| 🔊 **The buzzer** | It hardly plays anything below 1000 Hz, so all effects are computed for it at the start, booms included. |

Two things of the original are mended here: whoever rested on stairs at the edge of the map made
the game read past the end of it; and a wizard who gave up got a line in the scores, though Brogue
says of its wizard mode that the score is not saved.

## 🧪 Tests

Every push to `main` is tested on GitHub, without a Pager:

- 🏰 **It is still Brogue.** More than a hundred games are recorded on the port, and a plain Brogue without a
  line of the port in it plays them again. If a single monster had rolled another number, it would
  say so
- 🗺️ **The same dungeons**, down to the last potion, in the Pager's own code and on a PC
- 🐒 **48 monkeys** press random buttons while the compiler's memory checkers watch
- 💾 **Pulling the plug**, 28 times, in the middle of things: the game is still there. So it is if
  you leave while a dart flies, or if the Pager has no room left
- 🧨 **Eighty damaged files**, games, snapshots and settings, do no harm
- 📼 **Nine games in the Pager's own code**, in an emulator of its processor, have to look the same as
  they always did, picture for picture
- 🎮 **Every button, menu and page** is tried, and looking at things takes no time
- 🟢 **GREEN is Brogue's `x` and `>`.** Sixteen games are played with those keys in a plain Brogue,
  and with GREEN alone on the port: what the two record has to be the same file. Two more in
  Brogue's wizard mode, where the hero cannot die, go on down for thousands of turns
- 🏆 **To the Amulet and out again**, with nothing but the Pager's buttons, in that wizard mode: down
  to depth 26, the Amulet, and up into the sunlight. A plain Brogue plays the recording, and calls it
  a victory
- 🧭 **What gets in the way of GREEN's advice**: hidden doors, gas, webs over lava, eels, phantoms, a
  full pack, no stairs at all. It has to find a way, or say why not
- 🚪 **Every special room there is**, from the goblin warren to the one that shuts behind you and
  fills with gas, is built into a few dungeons, and GREEN with its advice has to come out again
- 📡 **Hostile beacons** out of the air get nowhere
- 📟 **The payload** gives the Pager everything back, also when the game crashes

To run them yourself:

```bash
tests/setup         # once: the compiler and a container
tests/run           # about seven minutes
```

[tests/README.md](tests/README.md) says more.

## 🚧 Not done yet

- 🐢 **After an update**, a game that is under way has to be played again from its first turn, once.
  That goes at 30 turns a second, so a long game takes minutes; a bar shows how far it is.
- ⌨️ **Some of Brogue's keys have no button**: `R`, which gives the pack other letters (it has none
  here); `\`, the view in true colours; `T`, which throws the same thing again (it comes first in
  the list instead); `G`'s third way of drawing, tiles and letters mixed; the fast forms of `x`
  and `A`, with control; a direction with shift, which runs (the D-pad, held, walks on until
  something comes up); and the wizard's `C`, which makes things. `s` searches five turns at a time.
- 📼 **A recording** cannot be stepped through turn by turn, or looked around in while it stands.
- 📋 **Two things are shorter than in Brogue**: the statistics have no recent games and no streaks,
  and the line that says what you are standing in is not shown: look around instead.

If something breaks, or if the monkey got away with your only good armor, please open an issue!

## 🔧 Hacking on it

| | |
|---|---|
| 🏰 `engine/src/` | Brogue |
| 📟 `engine/pager/` | everything that is the Pager's: screen, menus, buttons, lights, sound, motor, radio, saving |
| 📦 `payloads/` | the payload |
| 🛠️ `tools/` | packaging, and what makes the tiles and the letters |
| 🧪 `tests/` | the tests |

`engine/Makefile.pager` also builds the game for your own computer and without a screen: it
then takes its buttons from the command line, or plays by itself, and writes pictures to files.
That is how the scenes above were made.
[`pager_headless.c`](engine/pager/pager_headless.c) lists the options, and
[`pager_scene.c`](engine/pager/pager_scene.c) what can be put into a dungeon for a test, or for a film.

**More for your Pager:** [DOOM](https://github.com/lmacken/doom-pager),
[Duke Nukem 3D](https://github.com/lmacken/duke-pager),
[Redneck Rampage](https://github.com/lmacken/redneck-pager),
[Tyrian](https://github.com/lmacken/tyrian-pager) and
[xscorch](https://github.com/lmacken/xscorch-pager).

## 📜 Licence

GNU Affero General Public License, [version 3](engine/COPYING) or later, as Brogue CE itself: the
game and the part for the Pager. The [tiles](engine/assets/LICENSE.txt), and with them the pictures
here, are CC BY-SA 4.0. What you build is yours to pass on, under the same terms.

[LICENSE.txt](LICENSE.txt) says where each licence is, and [NOTICE.txt](NOTICE.txt) names
everybody whose work is in this.

Made by a fan, for nothing. Brogue is Brian Walker's, and the Community Edition is the work of many.
WiFi Pineapple is a trademark of its owner. None of them has anything to do with this. 🍍
