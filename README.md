# ANetSlots 1.0

**A casino for BBS systems** - by StingRay, A-Net Online BBS

![The casino floor](docs/images/floor.png)

| | |
|---|---|
| ![Lucky Sevens in HD](docs/images/sevens.png) | ![Lucky Sevens in 16 colors](docs/images/sevens-16.png) |
| Lucky Sevens in HD (SyncTERM 1.10+, RGTerm) | The same machine in 16 colors |
| ![The tombs](docs/images/tombs.png) | ![The Daily Challenge](docs/images/daily.png) |
| Pharaoh's Gold: which tomb? | The Daily Challenge |

- **Four machines**, each with its own reels, art, music and bonus: free spins
  that pay double, tombs to open, wild symbols that stay, a treasure wheel.
- **The A-Net Jackpot** grows with every spin on your BBS.
- **The vault, Vinnie and the mugger:** keep your money safe, borrow some, or
  lose some on the way home.
- **Daily Challenge:** ten rounds on the same reels for everybody on every BBS.
- **InterBBS leaderboards** through the A-Net Score Hub, made so that no BBS's
  settings can help a score.
- **Honest odds:** about 94 to 95 percent paid back, worked out, tested over
  millions of spins, and shown in the game.
- **HD pictures, music and sounds** in SyncTERM and RGTerm (HD from
  SyncTERM 1.10, music from 2.0); 24-bit, 256 and 16 colors
  everywhere else. Mouse or keys.
- **Every spin is saved before the reels move.** A dropped call loses nothing.
- Play money only.
- One program, nothing else to install. Windows 32- and 64-bit, Linux x86-64,
  Raspberry Pi (ARM64), FreeBSD and macOS. DOOR32.SYS and every other drop file
  [OpenDoors](https://github.com/RealDeuce/OpenDoors) understands.

## What's new in 1.0.3

- HD now works in SyncTERM 1.10a and in RGTerm too, not only in SyncTERM 2.0.
- Fixes for a player who is on two nodes at once: the newest call carries on, and the
  older one says so and stops. Nobody gets locked out.
- On a slow line a caller no longer misses out on HD, sound and music because the
  terminal's answer came late.

## What's new in 1.0.2

- **Windows:** faster for callers. The game no longer draws everything a second time
  in the window on the BBS computer, so that window stays blank during a call.
- If the BBS gave the caller's speed as 0 in DOOR32.SYS, the game ran on the BBS
  computer's own screen and the caller saw nothing. It now goes to the caller.

## Installing

Get the file for your system from the
[releases](https://github.com/anetonline/ANetSlots/releases), unpack it into a
folder of its own, and point your BBS at it:

    anetslots -D path/to/door32.sys
    anetslots -L                             try it in your own terminal
    anetslots -hub enroll "Your BBS Name"    join the InterBBS leaderboards (optional)

| Document | For |
|---|---|
| [docs/INSTALLATION.md](docs/INSTALLATION.md) | Sysops: Synchronet, Mystic, ENiGMA and others; settings |
| [docs/INTERBBS_SETUP.md](docs/INTERBBS_SETUP.md) | Sysops: sharing scores, and what counts |
| [docs/PLAYING.md](docs/PLAYING.md) | Players |
| [docs/BUILDING.md](docs/BUILDING.md) | Building from source |

Never commit `hub/sync.json`, player data or `data/`.

## License

ANetSlots is released under the MIT license, copyright (c) 2026 Jerry Reed
(StingRay): see [LICENSE](LICENSE). OpenDoors is under the GNU LGPL 2.1: see
[THIRD-PARTY.txt](THIRD-PARTY.txt). All art, music and sounds were made for
this game.
