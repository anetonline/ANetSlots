#!/usr/bin/env python3
"""Calls the door over a socket, the way a BBS does, and plays it.

    tests/play.py anetslots       plain ANSI: every page, spins, a hang-up and going
                                  on in the Daily Challenge; two callers at once;
                                  HD in every cell size, a screen mode without HD

HD is tested by answering the way SyncTERM 2.0 does.  Anything before the
program is run as a prefix: tests/play.py arch -x86_64 ./anetslots"""
import atexit, glob, os, re, select, shutil, socket, subprocess, sys, tempfile, time

APC, ST = b"\x1b_SyncTERM:", b"\x1b\\"
REV, VER = (b"1;333", b"RGTERM v1.17 (Linux)") if os.environ.get("PLAY_AS") == "rgterm" else (b"1;332", b"SyncTERM 1.10a") if os.environ.get("PLAY_AS") == "1.10" else (b"2;0", b"SyncTERM 2.0")      # who answers


class Call:
    def __init__(self, cmd, hd=None, name="Tester", env=None):
        self.dir = tempfile.mkdtemp(prefix="slots-play-")
        self.cwd = self.dir
        if hd:                                        # and from a long path: OpenDoors has room for 59 characters
            self.cwd = os.path.join(self.dir, "a-folder-with-a-long-name-" * 3)
            os.mkdir(self.cwd)
        self.name = name
        self.hd, self.raw, self.new, self.held, self.files = hd, b"", b"", b"", set()
        lis = socket.create_server(("127.0.0.1", 0))
        self.s = socket.create_connection(lis.getsockname())
        door, _ = lis.accept()
        lis.close()
        with open(os.path.join(self.cwd, "door32.sys"), "w") as f:
            f.write("2\n%d\n38400\nTEST\n1\n%s\n%s\n100\n120\n1\n1\n" % (door.fileno(), name, name))
        self.p = subprocess.Popen(cmd + ["-D", "door32.sys"], cwd=self.cwd, pass_fds=(door.fileno(),),
                                  env=dict(os.environ, **(env or {})))
        door.close()

    def answer(self, d):
        """what SyncTERM 2.0 (or, without hd, a plain ANSI terminal) replies"""
        self.held += d
        out = b""
        while True:
            m = re.search(rb"\x1b\[([<>=?]?)([0-9;]*)([a-zA-Z])|\x1b_(.*?)\x1b\\", self.held, re.S)
            a = self.held.find(b"\x1b_")
            if a >= 0 and (not m or a < m.start()):
                self.held = self.held[a:]             # an APC still arriving
                break
            if not m:
                self.held = self.held[-40:]
                break
            pre, arg, end, apc = m.groups()
            self.held = self.held[m.end():]
            if end == b"n" and arg == b"6":
                out += b"\x1b[1;1R"
            elif end == b"n" and arg == b"5":
                out += b"\x1b[0n"
            elif not self.hd:
                continue
            elif end == b"c" and pre == b"":
                out += b"\x1b[=67;84;101;114;109;%sc" % REV
            elif end == b"c" and pre == b"<":
                out += b"\x1b[<0;1;2;3;4;6;7c"
            elif end == b"n" and pre == b"=" and arg == b"3":
                out += b"\x1b[=3;%d;%dn" % (self.hd[1], self.hd[0])
            elif end == b"t" and arg == b"16":
                if VER != b"SyncTERM 1.10a":               # it has no answer to this one
                    out += b"\x1b[6;%d;%dt" % (self.hd[1], self.hd[0])
            elif apc and apc.startswith(b"SyncTERM:"):
                part = apc.split(b";")
                if apc == b"SyncTERM:VER":
                    out += APC + b"VER;" + VER + ST
                elif apc == b"SyncTERM:Q;JXL":
                    out += b"\x1b[=1;1-n"
                elif apc == b"SyncTERM:Q;midi":
                    out += b"\x1b[=7;102;1n"
                elif apc == b"SyncTERM:Q;libsndfile":
                    out += b"\x1b[=7;100;1n"
                elif part[0] == b"SyncTERM:C" and part[1] == b"L":
                    have = [n for n in self.files if n == part[2]]
                    out += APC + b"C;L\n" + b"".join(n + b"\tx\n" for n in have) + ST
                elif part[0] == b"SyncTERM:C" and part[1] == b"S":
                    self.files.add(part[2])
        if out:
            self.s.sendall(out)

    def until(self, want, secs, what):
        """read until want (a regex on the text, or a function) is there"""
        end = time.time() + secs
        while time.time() < end:
            if select.select([self.s], [], [], 0.1)[0]:
                try:
                    d = self.s.recv(65536)
                except OSError:
                    d = b""
                if not d:
                    self.fail("%s: the door hung up" % what)
                self.raw += d
                self.new += d
                self.answer(d)
            if want() if callable(want) else re.search(want, self.text()):
                print("  ok:", what, flush=True)
                return
        self.fail("%s: not within %d seconds" % (what, secs))

    def text(self):
        t = re.sub(rb"\x1b_.*?\x1b\\", b"", self.new, flags=re.S)
        return re.sub(r"\s+", " ", re.sub(rb"\x1b\[[0-9;?=<>]*[A-Za-z]", b" ", re.sub(rb"\x1b\[[0-9;]*m", b"", t)).decode("cp437"))

    def key(self, k):
        self.new = b""
        self.s.sendall(k)

    def fail(self, why):
        print("FAILED:", why, "| program:", self.p.poll(), "\n last text:", self.text()[-1500:], flush=True)
        self.p.kill()
        sys.exit(1)

    def hang_up(self):
        self.s.close()
        try:
            rc = self.p.wait(20)
        except subprocess.TimeoutExpired:
            self.fail("still running 20 seconds after the caller hung up")
        if rc < 0:
            self.fail("killed by signal %d after the caller hung up" % -rc)
        print("  ok: ends after a hang-up, exit code", rc, flush=True)
        shutil.rmtree(self.dir, ignore_errors=True)

    def enter(self):
        self.until("Alias|alias|Spins left", 30, "the name question or the casino floor")
        if "Spins left" not in self.text():
            self.key(b"\r")
            self.until("Spins left", 30, "the casino floor")


cmd = sys.argv[1:]
if not cmd:
    sys.exit(__doc__)
home = tempfile.mkdtemp(prefix="slots-home-")          # the door keeps its data beside the program
atexit.register(shutil.rmtree, home, ignore_errors=True)
cmd[-1] = shutil.copy2(cmd[-1], home)
data = os.path.join(home, "data")
print(subprocess.run(cmd + ["--version"], check=True, capture_output=True, text=True).stdout.strip(), flush=True)

with open(os.path.join(home, "anetslots.cfg"), "w") as f:
    f.write("spin_speed=400\nmug_enabled=0\n")


def record(name):
    """cash, safe, debt, day, month, spins today, ... as the books have it"""
    for line in open(os.path.join(home, "data", "players.dat")):
        if line.rstrip("\n").endswith(" " + name):
            return [int(v) for v in line.split()[1:19]]
    sys.exit("FAILED: %s is not in the books" % name)


print("plain ANSI")
c = Call(cmd)
c.enter()
for key, want in ((b"L", "Best win ever"), (b"O", "OPTIONS"), (b"H", "HOW IT WORKS"), (b"V", "THE VAULT")):
    c.key(key)
    c.until(want, 10, want)
    c.key(b"q")
    c.until("Spins left", 10, "back on the floor")
for n in range(4):
    c.key(b"%d" % (n + 1))
    c.until("Pull the lever", 20, "machine %d" % (n + 1))
    c.key(b" ")
    c.until("Good luck", 10, "a spin")
    time.sleep(1)
    for k in (b"q", b"q", b"\r", b"q") * 15:          # Q leaves once the reels rest; a bonus wants Enter first
        c.key(k)
        end = time.time() + 3
        while time.time() < end and "walk" not in c.text():
            if select.select([c.s], [], [], 0.1)[0]:
                d = c.s.recv(65536)
                c.raw += d
                c.new += d
                c.answer(d)
        if "walk" in c.text():
            break
    else:
        c.fail("never came back from the machine")
r = record("Tester")
if r[5] < 4 or r[0] - 10000 != r[6] - r[7]:
    c.fail("the books don't add up: %s" % r)
print("  ok: %d spins, and the books add up" % r[5])
if b"\x1b_" in c.raw:
    c.fail("sent SyncTERM codes to a plain terminal")
c.key(b"d")
c.until("Spin, hold the reels", 15, "the Daily Challenge")
c.key(b" ")
c.until("Which reels|Worth", 20, "the first spin")
time.sleep(1)
c.key(b"1")
time.sleep(0.5)
c.hang_up()
c = Call(cmd)
c.enter()
c.key(b"d")
c.until("Which reels|Worth", 20, "goes on after a hang-up, with the same reels")
for n in range(10):
    c.key(b"12 ")
    c.until("to go|Done:", 30, "round %d" % (n + 1))
    if n < 9:
        c.key(b" ")
        c.until("Which reels|Worth", 30, "the next one")
time.sleep(1)
c.key(b"\r")
c.until("Daily Challenge", 10, "the board")
time.sleep(1)
c.key(b"q")
c.until("walk", 10, "back on the floor")
c.key(b"d")
c.until("THIS BBS", 10, "no second try")
c.key(b"q")
c.until("walk", 10, "back on the floor")
c.key(b"q")
c.until("Thanks for playing", 10, "goodbye")
time.sleep(2)
if c.p.poll() is None:
    c.fail("still running after Quit")
winners = b"Tester" if record("Tester")[9] else b"Nobody yet"       # every spin can lose
for b, want in (("ANETSLOT.ANS", winners), ("ANETDAY.ANS", b"Tester")):
    if want not in open(os.path.join(home, "bulletins", b), "rb").read():
        sys.exit("FAILED: %s is not in %s" % (want.decode(), b))
print("  ok: the bulletins (%s on the winners' one)" % winners.decode())

print("the same player's Daily Challenge on two nodes")
a, b = Call(cmd, name="Twice"), Call(cmd, name="Twice")
for x in (a, b):
    x.enter()
    x.key(b"d")
    x.until("Spin, hold the reels", 15, "the Daily Challenge")
a.key(b" ")
a.until("Which reels|Worth", 20, "the first spin on one")
time.sleep(1)
a.key(b"12345 ")
a.until("9 to go", 30, "and its round")
b.key(b" ")
b.until("came in again", 15, "the other can't play it over")
time.sleep(1)
b.key(b"\r")
b.until("walk", 10, "back on the floor")
b.key(b"d")
b.until("Spin, hold the reels|Round 2", 15, "and goes on with round 2")
a.hang_up()
b.hang_up()

print("two callers at once")
a, b = Call(cmd, name="Alice"), Call(cmd, name="Bob")
a.enter()
b.enter()
for x in (a, b):
    x.key(b"1")
    x.until("Pull the lever", 20, x.name + " at a machine")
for x in (a, b):
    x.key(b" ")
for x in (a, b):
    x.until("Good luck", 10, x.name + " spins")
time.sleep(1)
for x in (a, b):
    r = record(x.name)
    if r[5] != 1 or r[0] - 10000 != r[6] - r[7]:
        x.fail("the books don't add up: %s" % r)
    x.hang_up()

for cell in ((8, 16), (9, 16), (8, 14), (8, 8)):
    print("HD, %dx%d characters" % cell)
    c = Call(cmd, hd=cell, name="Hd%d%d" % cell)
    c.enter()
    if VER == b"SyncTERM 1.10a":                       # it has no MIDI
        c.until(lambda: time.sleep(3) or True, 9, "no music, and none sent")
        if b"QueueMIDI" in c.raw: sys.exit("FAILED: music sent to a SyncTERM 1.10")
    else:
        c.until(lambda: re.search(rb"QueueMIDI;", c.raw), 30, "with music")
    c.key(b"1")
    c.until(lambda: b"SyncTERM:P;" in c.new and "Pull the lever" in c.text(), 60, "a machine in pictures")
    c.key(b" ")
    c.until(lambda: c.new.count(b"P;Paste") > 60, 30, "the reels turn")
    if b"LoadPBM" not in c.raw:
        c.fail("no mask sent: SyncTERM ignores a JXL's alpha")
    c.hang_up()
print("a screen mode without HD")
c = Call(cmd, hd=(16, 16), name="Big")
c.enter()
c.key(b"1")
c.until("Pull the lever", 20, "a machine")
if b"SyncTERM:P;" in c.raw:
    c.fail("sent HD pictures anyway")
c.hang_up()
print("all passed")
