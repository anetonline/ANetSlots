#!/usr/bin/env python3
"""ANetSlots sound effects: writes src/sound_data.c and src/sound_ids.h.
Every sound is built here from noise, ringing modes and moving
filters -- no recordings.  Needs numpy, and ffmpeg to pack them.

  python3 tools/make_sounds.py [--wav DIR]     (--wav: also save them, to listen)

They are 32 kHz mono IMA ADPCM .wav files, which every libsndfile reads.
SyncTERM keeps them in its cache, so each is sent once per BBS."""
import sys, subprocess, hashlib, pathlib, tempfile
import numpy as np
SR = 32000; ROOT = pathlib.Path(__file__).resolve().parent.parent
rng = np.random.RandomState(1)
def T(d): return np.arange(int(d * SR)) / SR
def noise(d): return rng.randn(int(d * SR))
def curve(d, *pts):
    """straight lines through (second, value)"""
    return np.interp(T(d), [p[0] for p in pts], [p[1] for p in pts])
def decay(d, t, a=.002): x = T(d); return np.minimum(1, x / a) * np.exp(-x / t)
def shape(x, gain):
    """filter that changes with time: gain(freqs, seconds) -> amplitude"""
    n, h = 1024, 256; w = np.hanning(n + 1)[:n]; p = np.concatenate([np.zeros(n), x, np.zeros(2 * n)]); out = np.zeros(len(p)); f = np.fft.rfftfreq(n, 1 / SR)
    for i in range(0, len(p) - n, h): out[i:i + n] += np.fft.irfft(np.fft.rfft(p[i:i + n] * w) * gain(f, max(0, (i - n / 2) / SR)), n) * w
    return out[n:n + len(x)] / 1.5
def band(x, c, octs=.6):
    """keep around c Hz (a number, or (second, Hz) points)"""
    c = [(0, c), (9, c)] if np.isscalar(c) else c; a, b = [p[0] for p in c], np.log2([p[1] for p in c]); return shape(x, lambda f, t: np.exp(-((np.log2(np.maximum(f, 10)) - np.interp(t, a, b)) / octs) ** 2))
def low(x, c): return shape(x, lambda f, t: 1 / (1 + (f / c) ** 4))
def high(x, c): return shape(x, lambda f, t: 1 - 1 / (1 + (f / c) ** 4))
def ring(d, modes, a=.0008):
    """struck metal, wood, glass: (Hz, seconds to die, loudness)"""
    x = T(d); return sum(g * np.sin(2 * np.pi * f * x + i) * np.exp(-x / t) for i, (f, t, g) in enumerate(modes)) * np.minimum(1, x / a)
def thump(d, f0, f1, t): x = T(d); f = f1 + (f0 - f1) * np.exp(-x / .025); return np.sin(2 * np.pi * np.cumsum(f) / SR) * decay(d, t)
def mix(d, *parts):
    """(second, loudness, sound)"""
    o = np.zeros(int(d * SR))
    for at, g, s in parts: i = int(at * SR); n = min(len(s), len(o) - i); o[i:i + n] += s[:n] * g
    return o
def n1(x): return x / (np.abs(x).max() + 1e-9)
def drive(x, k): return np.tanh(n1(x) * k) / np.tanh(k)
def room(x, t=.25, wet=.2, bright=4000):
    n = int(t * 3 * SR); ir = low(noise(t * 3) * np.exp(-np.arange(n) / SR / t), bright); ir[:int(.008 * SR)] = 0; ir /= np.sqrt((ir ** 2).sum()); m = len(x) + n; f = np.fft.rfft(x, 2 ** int(np.ceil(np.log2(m)))) * np.fft.rfft(ir, 2 ** int(np.ceil(np.log2(m)))); return x + np.fft.irfft(f)[:len(x)] * wet
def sweep(d, *pts): return 2 * np.pi * np.cumsum(curve(d, *pts)) / SR
def saw(ph): return 2 * ((ph / (2 * np.pi)) % 1) - 1
def steel(d, f, t): return ring(d, [(f * r, t * q, g) for r, q, g in ((1, 1, .6), (1.483, .8, .9), (2.09, .75, .8), (2.756, .6, .9), (3.41, .5, .6), (4.27, .42, .6), (5.404, .3, .5), (6.61, .25, .35), (7.9, .18, .3))])

# ---- the sounds ----
def tone(d, f, t, a=.004): return ring(d, [(f, t, 1), (f * 2, t * .6, .4), (f * 3, t * .4, .22), (f * 1.004, t, .5)], a)
def notes(d, *n): return mix(d, *[(t, g, tone(min(d - t, .9), f, .18)) for t, g, f in n])
def chord(d, t, *f): return sum(tone(d, x, t, .012) for x in f) / len(f)
def brass(d, f): p = sweep(d, (0, f * .985), (.05, f), (d, f)); return low(sum(np.sin(k * p) / k ** 1.1 for k in range(1, 9)), 2600) * curve(d, (0, 0), (.04, 1), (d * .75, .8), (d, 0))
def bad(): return low(saw(sweep(.2, (0, 150), (.2, 120))), 900) * curve(.2, (0, 0), (.01, 1), (.13, .8), (.2, 0))
def select(): return ring(.1, [(980, .014, 1), (1570, .01, .6)]) + .25 * n1(high(noise(.1), 1500)) * decay(.1, .004)

def clunk(v): return mix(.3, (0, 1, thump(.2, 170 - 12 * v, 70, .035)), (0, .55, ring(.2, [(310 + 22 * v, .03, 1), (742 + 35 * v, .018, .7), (1630, .009, .5), (2870, .005, .35)])), (.05, .25, ring(.12, [(520, .012, 1), (1240, .008, .6)])), (0, .3, n1(high(noise(.03), 2200)) * decay(.03, .004)))      # a reel locks
def lever(): return room(mix(.75, (0, .35, n1(band(noise(.3), [(0, 500), (.3, 1400)], .5)) * curve(.3, (0, .2), (.25, 1), (.3, 0))), *[(.02 + i * .035, .3, ring(.05, [(1500 + 60 * i, .006, 1), (3100, .004, .5)])) for i in range(8)], (.31, 1, clunk(0)), (.36, .35, steel(.35, 210, .1))), .12, .12, 3500)
def spin():
    d = .95; x = T(d); r = n1(band(noise(d), [(0, 500), (.2, 1300), (d, 1100)], .8)) * (.55 + .45 * np.sin(sweep(d, (0, 12), (.25, 34), (d, 30)))) * curve(d, (0, 0), (.12, 1), (.6, .8), (d, 0))
    return mix(d, (0, .8, r), *[(.1 + i * .034, .2, ring(.03, [(2100, .004, 1), (980, .006, .7)])) for i in range(22)])
def land(): return room(mix(1., (0, .8, clunk(1)), (.02, .6, tone(.8, 1319, .2)), (.09, .6, tone(.8, 1760, .24))), .25, .22)
def worry(): d = .85; p = sweep(d, (0, 300), (d, 900)); return low(np.sin(p) + .5 * np.sin(p * 1.5), 2600) * (.6 + .4 * np.sign(np.sin(2 * np.pi * 13 * T(d)))) * curve(d, (0, 0), (.05, .5), (d - .05, 1), (d, 0))
def clink(v): return ring(.35, [(2650 + 170 * v, .07, 1), (4210 + 260 * v, .05, .8), (6120 + 190 * v, .03, .6), (8300, .015, .3)]) + .2 * n1(high(noise(.35), 5000)) * decay(.35, .003)
def coins(d, n, seed): r = np.random.RandomState(seed); return mix(d, *[(d * .75 * r.rand(), .3 + .5 * r.rand(), clink(r.randint(0, 6))) for _ in range(n)])
def win(): return room(mix(.9, *[(i * .075, .6, tone(.6, f, .16)) for i, f in enumerate((784, 988, 1175, 1568))]), .25, .2)
def nice(): return room(mix(1.7, *[(i * .085, .5, tone(.8, f, .2)) for i, f in enumerate((523, 659, 784, 1047, 784, 1047, 1319, 1568))], (.35, .35, coins(1.2, 16, 3))), .3, .22)
def big(): return room(mix(3.2, *[(t, .5, brass(l, f)) for t, l, f in ((0, .16, 523), (.16, .16, 659), (.32, .16, 784), (.48, .5, 1047), (1., .16, 784), (1.16, 1.4, 1047), (1.16, 1.4, 659), (1.16, 1.4, 784))], (.2, .45, coins(2.8, 60, 5)), (1.16, .7, thump(.9, 110, 60, .25))), .4, .25)
def bell_(d): x = T(d); return steel(d, 1180, .9) * .3 + sum(np.sin(2 * np.pi * f * x) * g for f, g in ((1180, .5), (2950, .35), (4720, .2))) * (np.exp(-((x * 17) % 1) * 2.2))
def jackpot(): return room(mix(5., (0, .5, bell_(4.4) * curve(4.4, (0, 0), (.02, 1), (3.8, 1), (4.4, 0))), *[(t, .55, brass(l, f)) for t, l, f in ((0, .3, 523), (.3, .3, 659), (.6, .3, 784), (.9, .8, 1047), (1.8, .3, 1047), (2.1, .3, 880), (2.4, 2., 1047), (2.4, 2., 1319), (2.4, 2., 784))], (.5, .5, coins(4.2, 110, 8))), .5, .25)
def coin(v): return clink(v)
def bonus(): return room(mix(2., *[(i * .055, .4, tone(.7, 523 * 2 ** (k / 12), .16)) for i, k in enumerate((0, 4, 7, 12, 16, 19, 24, 19, 24, 28, 31))], (.62, .5, brass(1.1, 1047)), (.62, .5, brass(1.1, 1568)), (0, .5, n1(high(noise(.7), 3000)) * curve(.7, (0, 0), (.62, .5), (.7, 0)))), .4, .28)
def tick(): return ring(.06, [(1500, .007, 1), (2700, .004, .6), (620, .009, .5)])
def door(): return room(mix(1.1, (0, .9, n1(low(band(noise(.8), [(0, 160), (.8, 260)], .7), 900)) * (.6 + .4 * low(noise(.8), 18) / (np.abs(low(noise(.8), 18)).max() + 1e-9)) * curve(.8, (0, 0), (.08, 1), (.6, .8), (.8, 0))), (.72, 1, thump(.3, 120, 48, .09)), (0, .2, n1(high(noise(.8), 1800)) * curve(.8, (0, 0), (.1, .4), (.8, 0)))), .4, .3, 2200)
def gold(): return room(mix(1.2, *[(i * .06, .45, tone(.7, f, .17)) for i, f in enumerate((1047, 1319, 1568, 2093))], (.05, .5, coins(1., 14, 11))), .35, .25)
def mummy():
    d = 1.7; p = sweep(d, (0, 95), (.4, 150), (1.1, 118), (d, 70)); v = saw(p + 3 * np.sin(2 * np.pi * 5.5 * T(d)) * .25) + .35 * noise(d) * .3; f = [(0, 420), (.5, 800), (1.2, 560), (d, 330)]
    return room(mix(2.1, (0, 1, n1(band(v, f, .45)) * curve(d, (0, 0), (.15, 1), (1.1, .8), (d, 0))), (0, .4, n1(band(v, [(a, b * 2.7) for a, b in f], .3)) * curve(d, (0, 0), (.15, 1), (1.1, .7), (d, 0)))), .6, .4, 2400)
def mug(): return room(mix(1.7, (0, .7, thump(.3, 90, 45, .09)), (.18, .7, thump(.3, 90, 45, .09)), *[(.45 + i * .2, .8, low(saw(sweep(.5, (0, f), (.5, f * .94))) + saw(sweep(.5, (0, f * 1.19), (.5, f * 1.12))), 1600) * decay(.5, .16, .01)) for i, f in enumerate((233, 196, 165))]), .4, .3, 2600)
def cash(): return room(mix(1.1, (0, .7, clunk(2)), (.1, .6, ring(.9, [(2093, .3, 1), (4186, .2, .5), (5274, .12, .4), (3140, .2, .4)])), (.13, .3, coins(.6, 7, 2))), .2, .18)
three = lambda f: [lambda: f(0), lambda: f(2), lambda: f(4)]
# id: (loudness, [the versions of it])
S = {'SPIN': (-25, [spin]), 'STOP': (-20, three(clunk)), 'LEVER': (-20, [lever]), 'LAND': (-19, [land]), 'WORRY': (-24, [worry]), 'WIN': (-21, [win]), 'NICE': (-19, [nice]), 'BIG': (-17, [big]), 'JACKPOT': (-16, [jackpot]), 'COIN': (-28, three(coin)), 'BONUS': (-18, [bonus]),
     'TICK': (-29, [tick]), 'DOOR': (-20, [door]), 'GOLD': (-20, [gold]), 'MUMMY': (-18, [mummy]), 'MUG': (-18, [mug]), 'CASH': (-20, [cash]), 'BAD': (-26, [bad]), 'SELECT': (-28, [select])}
def finish(x, db):
    """trim the silence, set how loud the loudest quarter second is, and round off the peaks"""
    x = x - x.mean(); k = np.nonzero(np.abs(x) > np.abs(x).max() * .003)[0]; x = x[max(0, k[0] - 16):k[-1] + 1].copy(); n = min(len(x), 320); x[-n:] *= np.linspace(1, 0, n); w = SR // 4; p = np.convolve(high(x, 60) ** 2, np.ones(w) / w); x = x * 10 ** (db / 20) / np.sqrt(p.max()); a = np.abs(x); return np.where(a > .6, np.sign(x) * (.6 + .36 * np.tanh((a - .6) / .36)), x)
def pack(x):
    with tempfile.TemporaryDirectory() as t:
        p = subprocess.run(['ffmpeg', '-v', 'error', '-f', 's16le', '-ar', str(SR), '-ac', '1', '-i', '-', '-c:a', 'adpcm_ima_wav', '-block_size', '512', '-bitexact', '-map_metadata', '-1', '-y', t + '/a.wav'], input=(np.clip(x, -1, 1) * 32767).astype('<i2').tobytes(), check=True); return open(t + '/a.wav', 'rb').read()
def main():
    out = ['/* ANetSlots -- the sound effects.  Generated by tools/make_sounds.py: do not edit. */', '#include "sound_ids.h"', '']; tab = []; first = []; total = 0
    for name, (db, vs) in S.items():
        first.append((len(tab), len(vs)))
        for i, f in enumerate(vs):
            rng.seed(sum(name.encode()) * 7 + i); x = finish(f(), db); z = pack(x); total += len(z); ident = '%s%d' % (name.lower(), i)
            if '--wav' in sys.argv: d = pathlib.Path(sys.argv[sys.argv.index('--wav') + 1]); d.mkdir(parents=True, exist_ok=True); (d / (ident + '.wav')).write_bytes(z)
            sp = np.abs(np.fft.rfft(x)) ** 2; fr = np.fft.rfftfreq(len(x), 1 / SR); print('%-9s %.2fs peak %.2f center %5d Hz %6d bytes' % (ident, len(x) / SR, np.abs(x).max(), (sp * fr).sum() / sp.sum(), len(z)))
            out.append('static const unsigned char %s[] = {' % ident); out += [','.join(map(str, z[j:j + 32])) + ',' for j in range(0, len(z), 32)]; out.append('};'); tab.append('    { "anetslots-%s-%s.wav", %s, %d },' % (ident, hashlib.sha256(z).hexdigest()[:8], ident, len(z)))
    out += ['const SoundFile g_sound_files[SOUND_FILES] = {'] + tab + ['};', '/* first file, how many versions */', 'const unsigned char g_sound_of[SFX_COUNT][2] = { %s };' % ', '.join('{ %d, %d }' % f for f in first), '']; (ROOT / 'src/sound_data.c').write_text('\n'.join(out))
    (ROOT / 'src/sound_ids.h').write_text('\n'.join(['/* ANetSlots -- the sound effects.  Generated by tools/make_sounds.py: do not edit. */', '#ifndef AS_SOUND_IDS_H', '#define AS_SOUND_IDS_H', 'enum {'] + ['    SFX_%s,' % n for n in S] + ['    SFX_COUNT', '};', '#define SOUND_FILES %d' % len(tab), 'typedef struct { const char *file; const unsigned char *data; unsigned size; } SoundFile;', 'extern const SoundFile g_sound_files[SOUND_FILES];', 'extern const unsigned char g_sound_of[SFX_COUNT][2];', '#endif', '']))
    print('%d sounds, %d files, %d KB' % (len(S), len(tab), total // 1024))
if __name__ == '__main__': main()
