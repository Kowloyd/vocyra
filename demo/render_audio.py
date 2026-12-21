# Offline demo of VOCYRA's synthesis algorithms (Python port of Source/Synth: Formants.h,
# SynthEngine choir/formant engines, PhoneticArticulator, Convolution FX default IR).
# Not the compiled plugin: a faithful re-implementation of the same DSP for preview.
import numpy as np, json, sys
from scipy.signal import lfilter, fftconvolve
from scipy.io import wavfile

SR = 44100; BPM = 90.0; BEAT = 60.0 / BPM; BAR = 4 * BEAT
BARS = 16; DUR = BARS * BAR + 4.0
N = int(DUR * SR)
rng = np.random.default_rng(7)
mtof = lambda m: 440.0 * 2 ** ((np.asarray(m) - 69) / 12)

MALE = [([650,1080,2650,2900,3250],[80,90,120,130,140],[0,-6,-7,-8,-22]),
        ([400,1700,2600,3200,3580],[70,80,100,120,120],[0,-14,-12,-14,-20]),
        ([290,1870,2800,3250,3540],[40,90,100,120,120],[0,-15,-18,-20,-30]),
        ([400,800,2600,2800,3000],[40,80,100,120,120],[0,-10,-12,-12,-26]),
        ([350,600,2700,2900,3300],[40,60,100,120,120],[0,-20,-17,-14,-26])]
FEMALE = [([800,1150,2900,3900,4950],[80,90,120,130,140],[0,-6,-32,-20,-50]),
          ([350,2000,2800,3600,4950],[60,100,120,150,200],[0,-20,-15,-40,-56]),
          ([270,2140,2950,3900,4950],[60,90,100,120,120],[0,-12,-26,-26,-44]),
          ([450,800,2830,3800,4950],[70,80,100,130,135],[0,-11,-22,-22,-50]),
          ([325,700,2700,3800,4950],[50,60,170,180,200],[0,-16,-35,-40,-60])]

def vowel(table, pos):
    pos = float(np.clip(pos, 0, 4)); i = min(3, int(pos)); t = pos - i
    a, b = table[i], table[i + 1]
    f = [a[0][k] * (b[0][k] / a[0][k]) ** t for k in range(5)]
    bw = [a[1][k] + (b[1][k] - a[1][k]) * t for k in range(5)]
    g = [a[2][k] + (b[2][k] - a[2][k]) * t for k in range(5)]
    return f, bw, g

def lerpv(a, b, t):
    return ([a[0][k] * (b[0][k] / a[0][k]) ** t for k in range(5)],
            [a[1][k] + (b[1][k] - a[1][k]) * t for k in range(5)],
            [a[2][k] + (b[2][k] - a[2][k]) * t for k in range(5)])

def bp(f, q):
    w = 2 * np.pi * min(f, SR * 0.45) / SR; al = np.sin(w) / (2 * q); a0 = 1 + al
    return np.array([al, 0, -al]) / a0, np.array([1, -2 * np.cos(w) / a0, (1 - al) / a0])

def formant_filter(x, vowel_fn, block=256, scale=1.0, bwscale=1.0):
    """5 parallel resonators, coefficients updated per block (control rate, as in the plugin)."""
    y = np.zeros_like(x); zi = [np.zeros(2) for _ in range(5)]
    for s in range(0, len(x), block):
        f, bw, g = vowel_fn(s)
        seg = x[s:s + block]
        for k in range(5):
            fr = f[k] * scale; b, a = bp(fr, fr / max(20, bw[k] * bwscale))
            out, zi[k] = lfilter(b, a, seg, zi=zi[k])
            y[s:s + block] += out * 10 ** (g[k] / 20)
    return y

def polyblep_saw(freq):
    dt = freq / SR; ph = np.cumsum(dt) + rng.random(); t = ph % 1.0
    y = 2 * t - 1
    m1 = t < dt; x = t[m1] / dt[m1]; y[m1] -= x + x - x * x - 1
    m2 = t > 1 - dt; x = (t[m2] - 1) / dt[m2]; y[m2] -= x * x + x + x + 1
    return y

def adsr(n, a, r, total):
    e = np.ones(total); A = int(a * SR); R = int(r * SR)
    e[:A] = np.linspace(0, 1, A) if A > 0 else 1
    if n < total:
        e[n:n + R] = np.linspace(1, 0, min(R, total - n)) * e[min(n, total - 1)]
        e[n + R:] = 0
    return e

L = np.zeros(N); R_ = np.zeros(N)
def addst(sig_l, sig_r, start):
    s = int(start * SR); n = min(len(sig_l), N - s)
    L[s:s + n] += sig_l[:n]; R_[s:s + n] += sig_r[:n]

# ---------------------------------------------------------------- 1) CHOIR pad (engine 2)
chords = [[57, 60, 64], [53, 57, 60], [48, 55, 60, 64], [55, 59, 62]]   # Am F C G
for bar in range(0, BARS, 2):
    notes = chords[(bar // 2) % 4]
    dur = 2 * BAR; n = int((dur + 2.5) * SR); hold = int(dur * SR)
    env = adsr(hold, 0.9, 2.2, n)
    gender = 0.25 + 0.5 * (bar / BARS)                    # choir morph male -> female over the piece
    vpos = 3.0 - 2.0 * np.sin(bar / BARS * np.pi)         # O -> I -> O
    vm, vf = vowel(MALE, vpos), vowel(FEMALE, vpos)
    vw = lerpv(vm, vf, gender)
    sl = np.zeros(n); sr = np.zeros(n)
    t = np.arange(n) / SR
    for note in notes:
        for k in range(6):
            det = rng.uniform(-1, 1) * 10 + 8 * np.sin(2 * np.pi * rng.uniform(0.1, 0.35) * t + rng.random() * 6)
            f = mtof(note + det / 100.0) * np.ones(n)
            s = polyblep_saw(f) * (0.9 + 0.1 * np.sin(2 * np.pi * 0.2 * t + k))
            p = rng.uniform(-0.8, 0.8)
            sl += s * (1 - p) * 0.5; sr += s * (1 + p) * 0.5
    noise = rng.standard_normal(n) * 0.02
    yl = formant_filter(sl + noise, lambda s: vw, scale=1.0, bwscale=1.2)
    yr = formant_filter(sr + noise, lambda s: vw, scale=1.01, bwscale=1.2)
    g = 0.07 * (0.75 if bar < 4 else 1.0)
    addst(yl * env * g, yr * env * g, bar * BAR)

# ---------------------------------------------------------------- 2) FORMANT LEAD (engine 1) + vibrato, glide
lead = [(60,0,1.5,0),(62,1.5,2.25,1),(60,2.25,3.5,0),(64,3.5,4.25,3),(69,4.25,5.5,0),(67,5.5,7.0,1),
        (64,7.0,7.75,4),(71,8.0,8.75,2),(69,8.75,9.25,0),(67,9.25,10.0,3),(69,10.25,13.5,0)]
gui = {"bpm": BPM, "notes": [], "curve": []}
def render_lead(start_bar, variation=0):
    t0 = start_bar * BAR
    total = 16 * BEAT + 2.0; n = int(total * SR); tt = np.arange(n) / SR
    pitch = np.full(n, np.nan); vpos = np.zeros(n); gate = np.zeros(n)
    for (m, b0, b1, v) in lead:
        m = m + (variation if m in (71,) else 0)
        s, e = int(b0 * BEAT * SR), int(b1 * BEAT * SR)
        pitch[s:e] = m; vpos[s:e] = v; gate[s:e] = 1
    # glide (pitch transition ~60 ms) and vowel smoothing, as the synth's glide/vowelTime
    filled = np.copy(pitch); last = 60
    for i in range(n):
        if np.isnan(filled[i]): filled[i] = last
        else: last = filled[i]
    a = np.exp(-1 / (0.035 * SR))
    pm = lfilter([1 - a], [1, -a], filled - filled[0]) + filled[0]
    vs = lfilter([1 - a], [1, -a], vpos)
    # vibrato: 5.8 Hz, 28 cents, delayed onset on sustained notes (vp_vibRate/vp_vibDepth defaults)
    onset = np.zeros(n); c = 0.0
    for i in range(1, n):
        c = c + 1 / SR if pitch[i] == pitch[i - 1] else 0.0
        onset[i] = c
    vib = np.clip((onset - 0.25) / 0.3, 0, 1) * 0.28 * np.sin(2 * np.pi * 5.8 * tt) * (1 + 0.6 * (onset > 1.2))
    drift = 0.08 * np.sin(2 * np.pi * 0.7 * tt + 1)
    midi = pm + vib + drift
    f = mtof(midi)
    src = 0.65 * polyblep_saw(f) + 0.35 * np.sign(np.sin(np.cumsum(2 * np.pi * f / SR)))
    src += rng.standard_normal(n) * 0.04
    ge = lfilter([1 - np.exp(-1 / (0.02 * SR))], [1, -np.exp(-1 / (0.02 * SR))], gate)
    y = formant_filter(src, lambda s: vowel(FEMALE, vs[min(s, n - 1)]), scale=1.0) * ge
    if start_bar == 4:
        gui["notes"] = [{"midi": m, "start": b0 * BEAT, "end": b1 * BEAT} for (m, b0, b1, v) in lead]
        step = int(SR / 200)
        gui["curve"] = [[round(i / SR, 4), round(float(midi[i]), 3) if gate[i] > 0 else 0] for i in range(0, int(14 * BEAT * SR), step)]
        env = np.abs(y); k = int(SR / 100)
        gui["wave"] = [round(float(env[i:i + k].max()), 4) for i in range(0, int(15 * BEAT * SR), k)]
    return y
for sb, var in ((4, 0), (8, 0), (12, -2)):
    y = render_lead(sb, var) * 0.16
    # ping-pong delay (FX slot "Ping-Pong Delay", 3/8 note, feedback 0.35)
    d = int(0.75 * BEAT * SR); yl = y.copy(); yr = np.zeros_like(y)
    for k in range(1, 6):
        g = 0.35 ** k * 0.6; sh = d * k
        tgt = yr if k % 2 else yl
        tgt[sh:] += y[:-sh] * g
    addst(yl, yr, sb * BAR)

# ---------------------------------------------------------------- 3) PHRASE SEQUENCER chant with syllables (PhoneticArticulator)
SYL = {"BA": ("B", 0), "DA": ("D", 0), "MA": ("M", 0), "NA": ("N", 0), "LA": ("L", 0), "RA": ("R", 0),
       "TA": ("T", 0), "KA": ("K", 0), "HA": ("H", 0), "HO": ("H", 3), "HE": ("H", 1), "SA": ("S", 0), "GA": ("G", 0), "PA": ("P", 0)}
LOCUS = {"B": (250, 900, 2300), "P": (250, 900, 2300), "M": (250, 900, 2300), "D": (280, 1800, 2700), "T": (280, 1800, 2700),
         "N": (280, 1800, 2700), "S": (280, 1800, 2700), "G": (280, 2300, 2450), "K": (280, 2300, 2450),
         "L": (350, 1100, 2900), "R": (350, 1200, 1600)}
BURST = {"B": (800, .7), "P": (800, .7), "D": (4000, 1.2), "T": (4000, 1.2), "G": (2100, 2.5), "K": (2100, 2.5), "S": (6500, 1.5)}
def syllable(cons, v, midi, dur):
    n = int((dur + 0.15) * SR); t = np.arange(n) / SR
    f = mtof(midi) * (1 + 0.003 * np.sin(2 * np.pi * 5 * t))
    glot = polyblep_saw(f); noise = rng.standard_normal(n)
    ms = lambda x: int(x * SR / 1000)
    clo = ms(40) if cons in "BDGPTKMN" else 0
    bur = ms(10) if cons in "BDGPTK" else 0
    asp = ms(40) if cons in "PTK" else (ms(70) if cons == "H" else 0)
    fri = ms(110) if cons == "S" else 0
    tr = ms(55)
    voiced = np.ones(n); pre = np.zeros(n); post = np.zeros(n); locmix = np.zeros(n)
    a = clo; b = a + bur; c = b + asp + fri; d = c + tr
    voiced[:a] = 0.5 if cons in "MN" else (0.08 if cons in "BDG" else 0.0)
    locmix[:c] = 1.0 if cons in LOCUS else 0.0
    if bur:
        bb, ba = bp(*BURST[cons]); post[a:b] = lfilter(bb, ba, noise[a:b]) * np.linspace(1, 0, bur) * 0.6
        voiced[a:b] = 0.4 if cons in "BDG" else 0.0
    if asp: pre[b:c] = noise[b:c] * 0.35 * np.linspace(1, 0.5, asp); voiced[b:c] = np.linspace(0, 0.3, asp)
    if fri:
        bb, ba = bp(*BURST["S"]); post[b:c] = lfilter(bb, ba, noise[b:c]) * np.linspace(0.9, 0.5, fri) * 0.35; voiced[b:c] = 0
    if cons in LOCUS and d > c:
        k = np.linspace(0, 1, d - c); locmix[c:d] = 1 - k * k * (3 - 2 * k)
    if d > c: voiced[c:d] = np.minimum(voiced[c:d], 0) + 0.4 + 0.6 * np.linspace(0, 1, d - c)
    x = glot * voiced + pre
    vw = vowel(MALE, v)
    def vf(s):
        lm = locmix[min(s, n - 1)]
        if lm <= 0.001 or cons not in LOCUS: return vw
        lo = (list(LOCUS[cons]) + vw[0][3:], vw[1], vw[2])
        return lerpv(vw, lo, lm)
    y = formant_filter(x, vf, block=64) * 0.8 + post
    env = np.ones(n); hold = int(dur * SR); env[hold:] = np.exp(-np.arange(n - hold) / (0.05 * SR))
    fi = int(0.003 * SR); env[:fi] *= np.linspace(0, 1, fi); env[-fi:] *= np.linspace(1, 0, fi)
    return np.tanh(y * env * 1.5) / 1.5
pattern = [("BA",0),("DA",0),("MA",3),("NA",5),("HO",7),("LA",5),("TA",3),("KA",0),
           ("RA",0),("SA",7),("GA",10),("HE",12),("PA",10),("DA",7),("HA",5),("MA",3)]
root = {0: 45, 1: 41, 2: 48, 3: 43}   # follows the chord roots (MIDI trigger + transpose)
for bar in range(8, 16):
    chord = (bar // 2) % 4
    for i in range(8):
        syl, off = pattern[(bar * 8 + i) % 16]
        cons, v = SYL[syl]
        st = bar * BAR + i * BEAT * 0.5 + (0.03 if i % 2 else 0)   # 1/8 with slight swing
        y = syllable(cons, v, root[chord] + 12 + off, BEAT * 0.5 * 0.85) * (0.12 if i % 4 == 0 else 0.09)
        pan = -0.3 if i % 2 else 0.3
        addst(y * (1 - pan) * 0.7, y * (1 + pan) * 0.7, st)

# ---------------------------------------------------------------- 4) Space: Convolution FX default IR (2.2 s decaying noise) + master
ir_len = int(2.2 * SR); e = np.exp(-6.0 * np.arange(ir_len) / ir_len)
irl = rng.standard_normal(ir_len) * e; irr = rng.standard_normal(ir_len) * e
irl /= np.sqrt((irl ** 2).sum()); irr /= np.sqrt((irr ** 2).sum())
wl = fftconvolve(L, irl)[:N]; wr = fftconvolve(R_, irr)[:N]
outL = L + 0.35 * wl; outR = R_ + 0.35 * wr
# master: width 100 %, gentle limiter, -1 dBFS
peak = max(np.abs(outL).max(), np.abs(outR).max())
outL /= peak; outR /= peak
outL = np.tanh(outL * 1.3) / np.tanh(1.3); outR = np.tanh(outR * 1.3) / np.tanh(1.3)
g = 10 ** (-1 / 20) / max(np.abs(outL).max(), np.abs(outR).max())
fade = np.ones(N); fade[-int(2 * SR):] = np.linspace(1, 0, int(2 * SR))
st = np.stack([outL * g * fade, outR * g * fade], 1)
wavfile.write(sys.argv[1], SR, (st * 32767).astype(np.int16))
json.dump(gui, open(sys.argv[2], "w"))
print("ok", DUR)
