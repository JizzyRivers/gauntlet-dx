# gauntlet dx

gauntlet dark legacy, the og xbox one, w **online play**. up to 4 heroes on up to 4 xboxes over the internet w a room code. the game only ever did co-op on one couch. no live, no system link, nothin. now the couch can be in 4 different houses

## whats in it

- **online play** n **friends** sit right in the title menu, between start n options. one hosts, reads the code out loud, the others type it in
- **the whole game**: hero select, the tower, the shops, all the realms. it aint a special mode, its just the game
- **ur own heroes**: everybody loads n saves on their own xbox. the hero u leveled online is there offline too, n ur buddy dont get a copy
- **friends**: see whos on n which level theyre in, invite em, they join without typin a code
- **messages**: type one urself or pick a ready one. game nights from the site show up in there too
- **scores** after every level: points, monsters, generators, gold. records n 8 achievements go on [xboxhomebrew.store](https://xboxhomebrew.store)
- hold **back** while playin to see whos in n the ping
- somebody leaves or their internet dies? their hero goes, the rest play on
- **says so when theres a new build**
- all our menus are drawn w the games own parchment, letters n buttons, right outta ur copy
- offline the game is just the game

## just wanna play

u need a modded xbox thats plugged into ur router, 64 MB is enough, n ur own us copy of the game. everybody in the room needs the same build

friends need an account: link ur xbox in [nomad](https://github.com/JizzyRivers/proteus) once (white button). u dont need one to play

## what works, what aint proven

most of this ran in xemu, on one pc. **one real xbox has played it so far**, a debug one

- the real xbox hosted n xemu joined: the tower n 24 levels, at least one from every realm, a fight in each. both games the same the whole way, full speed, no crash. it quit in the middle of a level n the other one just played on
- that was build 1. on build 2 the real xbox did the new menus, the lobby n hero select online, full speed, both games the same. no level on it yet, xemu to xemu did 8 w a fight in each
- build 3 put online play n friends in the title menu. on the real xbox xemu got in from the friends list n by invite, over the real server: hero select n the tower, full speed, 12,000 steps the same. levels on build 3 only ran in xemu, 4 of em
- build 4 says wats wrong when the server or the internet is gone, n ur friends see it right away when u leave. xemu only so far
- build 5 goes together w [jays](https://github.com/JayYardley/Xbox-Magic-Patches-by-Jay) 720p patch, widescreen too or both. xemu only so far. a 720p xbox n a normal one can play together. widescreen aint like that, it changes which monsters wake up: everybody in the room has it on or nobody does, the game wont let u in otherwise
- build 6 has ur friends avatars, frames n name colors, n a blade that slides in when theres a newer build. the friends part ran on two real xboxes, the blade n a level online only in xemu
- two real xboxes together: nobody tried yet. joinin from a real one, a normal retail xbox neither
- the first time into the tower takes a while on a real xbox, like 20 seconds. everybody waits for the slowest one
- all 59 levels, bosses n secret ones too, 2 consoles in one sittin: 78,845 steps, a fight in every level, both games the same the whole way. one of em did its math a lil wrong on purpose, like a real xbox next to an emulator
- 3 consoles n 4 consoles: a few levels each, the dragon too, same thing
- 2 on one couch n a third one online works
- 200 ms ping n 2% lost packets: still full speed
- somebody leaves, freezes or dies in the middle of a level, the host too: the rest play on. takes about 10 seconds when their internet just drops
- heroes save n load on their own xbox
- nobody beat the game start to finish online yet, the tests jump from level to level
- friends, invites, messages, scores n achievements worked against a test server
- game nights: not tested in this one
- u cant join a game thats already runnin, everybody has to be in before the host starts it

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
