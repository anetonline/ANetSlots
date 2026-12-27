# InterBBS leaderboards

ANetSlots can share scores with other BBSes through the **A-Net Score Hub**,
https://scores.a-net.online, the same hub the other A-Net games use. The
Leaders page then shows every BBS beside your own on three boards:

- **Today** - the biggest win of the day (UTC).
- **Best win ever** - the biggest win anybody has had.
- **Daily Challenge** - today's ten rounds, the same on every BBS.

The door works fully without it.

## Fair for every BBS

Nothing a sysop can set, and nothing a player can buy, makes a shared score
bigger:

- A win counts as if $100 had been bet. A big bankroll doesn't help.
- Jackpots don't count.
- Only the first 100 spins of a player's day count.
- The Daily Challenge has the same reels everywhere and uses no settings at all.

A bonus counts together with the spin that won it.

## Turn it on

From the door's folder, once:

    ./anetslots -hub enroll "Your BBS Name"        (Windows: anetslots.exe -hub enroll "Your BBS Name")

Use the same 1-20 character BBS name you use everywhere else. This registers
your BBS with the hub and saves a private credential in `hub/sync.json`
(Linux: readable only by you). Never publish or share that file.

- **Already enrolled for another A-Net game?** The hub won't enroll the same BBS
  name twice. Copy that game's `hub/sync.json` into ANetSlots's `hub/` folder
  and change `"game"` to `"anetslots"`; the same identity works for every game.
- **Turn it off:** delete `hub/sync.json`. Nothing is sent without it.

## How scores travel

A new best win or a finished Daily Challenge adds a line to `data/interbbs-outbox.tsv`, and
`anetslots -hub sync` runs in the background: it sends anything new, signed with
your credential, and downloads fresh boards. The same happens when a caller
enters or leaves the door or opens the Leaders page. A checkpoint
(`data/interbbs-sync.cursor`) only moves on once the hub has answered, so after
a dropped connection the next sync sends the rest, and nothing is counted twice.
A score the hub will never take is left out instead of holding up the others.
You can also run `anetslots -hub sync` from cron or the Windows Task Scheduler.

A Daily Challenge score counts for the day it reaches the hub. If the hub can't
be reached until after midnight UTC, that one is dropped.

**Requirements.** Linux and Raspberry Pi: `curl` (for HTTPS, using the system's
certificate store). FreeBSD: `pkg install curl`, and if you run the sync from
cron, make sure the crontab's `PATH` includes `/usr/local/bin`. macOS and
Windows: nothing extra (Windows 7 needs TLS 1.2 enabled and current root
certificates).

**Diagnostics:** `anetslots -hub sync` prints what happened; `anetslots -hub test`
only refreshes the boards (sends nothing). The result of the last background
sync is in `data/interbbs-sync.log`.
