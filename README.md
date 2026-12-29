# gauntlet dx

gauntlet dark legacy, the og xbox one, w **online play**. up to 4 heroes on up to 4 xboxes over the internet w a room code. the game only ever did co-op on one couch. no live, no system link, nothin. now the couch can be in 4 different houses

## whats in it

- **online play** on the title screen, press X. one hosts, reads the code out loud, the others type it in
- **the whole game**: hero select, the tower, the shops, all the realms. it aint a special mode, its just the game
- **ur own heroes**: everybody loads n saves on their own xbox. the hero u leveled online is there offline too, n ur buddy dont get a copy
- **friends**: see whos on n which level theyre in, invite em, they join without typin a code
- **messages**: type one urself or pick a ready one. game nights from the site show up in there too
- **scores** after every level: points, monsters, generators, gold. records n 8 achievements go on [xboxhomebrew.store](https://xboxhomebrew.store)
- hold **back** while playin to see whos in n the ping
- somebody leaves or their internet dies? their hero goes, the rest play on
- **says so when theres a new build**
- offline the game is just the game

## just wanna play

u need a modded xbox thats plugged into ur router, 64 MB is enough, n ur own us copy of the game. everybody in the room needs the same build

friends need an account: link ur xbox in [proteus](https://github.com/JizzyRivers/proteus) once (white button). u dont need one to play

@TESTS@

## build it

windows, python 3 w `capstone`, git, the xbox sdk w visual c++ 7.1, n ur own us copy of the game

copy `config.example.json` to `config.json`, fill in where ur stuff is, then

```
python build.py          out/console.xbe for a hard drive, out/debug.xbe for a debug console
python build.py --iso    a disc image for xemu too
```

## how it works

- lockstep: every xbox runs the whole game n they only send each other the buttons (`src/gd_lock.c`)
- so everybody has to start from the exact same spot. hostin or joinin starts the game over real quick w a note about which room its for (`src/gd_start.c`)
- the game never heard of a network, it dont even ask the xbox for one. so we look that stuff up ourselves when it starts
- the buttons get sent more steps ahead the worse the ping is, so it stays smooth
- a pentium 3 n an emulator dont agree on wat a sine is, n one wrong bit ends the game. so the math got replaced w math that comes out the same everywhere (`steady.py`)
- everybody compares a piece of memory every step. if two games ever drift apart it says so insteada actin weird
- heroes: the file goes from the xbox of whoever owns it to everybody else, n only the owner writes it back (`src/gd_saves.c`)

the netplay is its own repo, [xboxgames-online](https://github.com/JizzyRivers/xboxgames-online), in `netplay/` as a submodule. same one [timesplitters dx](https://github.com/JizzyRivers/timesplitters-dx) n [brute force dx](https://github.com/JizzyRivers/brute-force-dx) use

## licence stuff

- our code is bsd 2 clause or cc0, who made wat is in [NOTICE.md](NOTICE.md)
- dont post xbes or isos built w this, theyre full of the games code. share the patch, everybody brings their own disc
