# Installing ANetSlots

## 1. Copy the files

Unpack the archive for your system into a folder of its own, for example
`/sbbs/xtrn/anetslots/` (Linux, FreeBSD, macOS) or `C:\sbbs\xtrn\anetslots\` (Windows).

| Archive | Use on |
|---|---|
| `anetslots_v1.0.3_linux-x64-static.tar.gz` | 64-bit Linux (any distribution - no libraries needed) |
| `anetslots_v1.0.3_linux-arm64-pi.tar.gz` | Raspberry Pi 3 or newer running 64-bit Raspberry Pi OS, other ARM64 Linux |
| `anetslots_v1.0.3_win64.zip` | 64-bit Windows |
| `anetslots_v1.0.3_win32.zip` | 32-bit Windows, or if the 64-bit one won't start |
| `anetslots_v1.0.3_freebsd-x64.tar.gz` | 64-bit FreeBSD 14 or newer (no libraries needed) |
| `anetslots_v1.0.3_macos.tar.gz` | macOS 11 or newer, Apple silicon or Intel |

On Linux, make sure the program is executable: `chmod +x anetslots`.

The macOS program isn't signed with an Apple developer certificate. If macOS
refuses to open it after a download, run this once in its folder:
`xattr -d com.apple.quarantine anetslots`.

The door is best started **in its own folder** (the "start-up directory").
It creates `data/` and `bulletins/` folders there; the BBS user the door
runs as needs write access to it.

## 2. Add it to your BBS

ANetSlots reads a **DOOR32.SYS** drop file and talks to the caller's socket
through it. Pass the drop file with `-D`.

### Synchronet

**The quick way:** put the files in `xtrn/anetslots`, go to Synchronet's `exec`
directory and run (`./jsexec` on Linux and other Unix systems)

    jsexec install-xtrn.js ../xtrn/anetslots

or, as sysop while online, `;exec ?install-xtrn ../xtrn/anetslots`. It reads the
door's `install-xtrn.ini`, asks which section you want it in, and adds it with
the settings below. If ANetSlots is already on your menu you don't need this:
just replace the program.

**By hand**, in SCFG > External Programs > Online Programs:

| Setting | Value |
|---|---|
| Name | `ANetSlots` |
| Internal Code | `ASLOTS` |
| Start-up Directory | `../xtrn/anetslots` |
| Command Line | `anetslots%. -D %f` |
| Multiple Concurrent Users | Yes |
| Native Executable/Script | Yes |
| BBS Drop File Type | DOOR32.SYS |
| Place Drop File In | Node Directory |

Synchronet turns `%.` into `.exe` on Windows and into nothing elsewhere.

Either way Synchronet runs a native door works: with the caller's socket
named in DOOR32.SYS, or with the door's standard input/output connected to
the caller (DOOR32.SYS then says comm type 0, handle -1, and ANetSlots uses
stdio). Leave "Pause After Execution" off.

### Mystic

Menu command `D3` (DOOR32 door), data:
`/mystic/doors/anetslots/anetslots -D %Pdoor32.sys` (Windows: `anetslots.exe -D %Pdoor32.sys`)
with the door's folder as the working directory. On Linux some Mystic versions
only work with DOOR.SYS: use a `DD` command and `-D %Pdoor.sys` if DOOR32.SYS
gives a black screen.

### ENiGMA 1/2

```
anetslots: {
    module: abracadabra
    config: {
        name: ANetSlots
        dropFileType: DOOR32
        cmd: /path/to/anetslots/anetslots
        args: [ "-D", "{dropFilePath}" ]
        cwd: /path/to/anetslots
        io: stdio
    }
}
```

It has to be `io: stdio`: with `io: socket`, callers see a blank screen.

### Other BBS software

Anything that writes DOOR32.SYS (or another drop file OpenDoors reads:
DOOR.SYS, DORINFO1.DEF, CHAIN.TXT, SFDOORS.DAT, ...) will work. Point `-D`
at the drop file. Some systems write DOOR32.SYS with comm type 2 and
handle -1 to mean "use standard input/output"; ANetSlots recognizes that and
uses stdio instead of a socket.

## 3. Try it locally

    ./anetslots -L          (Windows: anetslots.exe -L)

starts a local session in your own terminal (an 80x24 or larger window).

## 4. Settings (optional)

Copy `anetslots.cfg.example` to `anetslots.cfg` in the same folder and change
what you like. Without the file you get the values shown in it.

| Setting | Default | What |
|---|---|---|
| `bbs_name` | | your BBS's name, shown in the bulletins |
| `spin_speed` | 100 | how fast things move, in percent: 50 is half as fast, 200 twice (25 to 400) |
| `max_spins` | 100 | spins a player may buy a day |
| `monthly_reset` | 1 | everybody starts over with $10,000 on the first of the month |
| `jackpot_seed` | 25000 | what the A-Net Jackpot starts at |
| `mug_enabled` | 1 | the mugger; never more than one mugging per player per day |
| `mug_chance_basis` | 100 | his chance after each spin, in 10,000 |
| `mug_min_spins`, `mug_min_cash` | 10, 500 | he waits for this many spins, and for this much cash |
| `mug_loss_min`, `mug_loss_max` | 10, 25 | percent of the cash he takes; never from the safe |
| `vault_fee` | 5 | percent taken of money put into the safe |
| `loan_max` | 5000 | the most Vinnie lends |
| `loan_fee_percent` | 100 | what he charges on top |
| `loan_collection_percent` | 25 | how much of each win he takes until he's paid |

None of these changes the odds of the machines, and none can help a score that
is shared with other BBSes: see [INTERBBS_SETUP.md](INTERBBS_SETUP.md).

## Several nodes

Nothing to set up. Every node shares the same folder and the same jackpot. Set
"Multiple Concurrent Users" (or whatever your BBS calls it) to Yes.

## Bulletins

Whenever a player leaves, the door writes two ANSI screens your BBS can show:
`bulletins/ANETSLOT.ANS` (the month's biggest winners and the jackpot) and
`bulletins/ANETDAY.ANS` (today's Daily Challenge).

## Files

| File | What |
|---|---|
| `anetslots.cfg` | your settings |
| `data/players.dat` | every player's money, loans, spins and best wins |
| `data/jackpot.dat` | the A-Net Jackpot |
| `data/champions.dat` | the winner of each month |
| `data/daily.dat` | the Daily Challenge |
| `data/names.dat` | alias or real name; delete a caller's line and they're asked again |
| `data/players/` | each caller's display, sound and mouse settings |
| `hub/sync.json` | your private InterBBS credential, if you use score sharing |

Back up the folder and you have everything.

## Coming from 0.5 or earlier

Install 1.0 in a new folder. Everybody starts fresh with $10,000; players of the
test versions aren't carried over. A `slots.cfg` in the door's folder is still
read if there's no `anetslots.cfg`.

## InterBBS leaderboards (optional)

    ./anetslots -hub enroll "Your BBS Name"     (Windows: anetslots.exe -hub enroll "Your BBS Name")

See [INTERBBS_SETUP.md](INTERBBS_SETUP.md).

## Requirements and notes

- Callers need an ANSI terminal of at least 80x24 with the CP437 character set.
- **HD** needs SyncTERM 1.10 or newer, or RGTerm, in an 80-column screen mode with
  8- or 9-pixel wide characters. Music needs SyncTERM 2.0 or RGTerm. Options says so when only the mode is wrong.
- Only what changes is sent, so a game is comfortable on a slow line.
- The caller's time limit is enforced by OpenDoors, and a caller who does
  nothing for ten minutes is sent back to the BBS. Every spin is already saved.
