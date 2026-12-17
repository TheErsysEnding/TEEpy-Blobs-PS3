#!/usr/bin/env python3
"""TEEpy Blobs - Musik und Sounds NUR aus Stimmen (a cappella), wie bei TEEpy Birds.

Keine Instrumente, keine Samples, keine fremden Aufnahmen: alles entsteht mit der Formant-Stimme stimme()
aus TEEpy Birds (tools/voice.py) - gesungene Silben, Chor-Flaechen, gesungener Bass, Beatbox aus dem Mund.
Damit sind Musik und Sounds vollstaendig eigene Werke (frei von Rechten Dritter).

python tools/make_audio.py   (Windows oder Linux, braucht numpy)
Schreibt assets/USRDIR/music/{menu,game,level,win,over}.wav und assets/USRDIR/sfx/*.wav (48 kHz, mono, 16 bit).
"""
import math
import os
import random
import wave

import numpy as np

import voice as V
from voice import SR, stimme, kontur, n_samples

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
MUS = os.path.join(ROOT, "assets", "USRDIR", "music")
SFX = os.path.join(ROOT, "assets", "USRDIR", "sfx")


# --------------------------------------------------------------------------- Grundlagen

def hz(m):
    return 440.0 * 2 ** ((m - 69) / 12.0)


NAMES = {"C": 0, "C#": 1, "Db": 1, "D": 2, "D#": 3, "Eb": 3, "E": 4, "F": 5, "F#": 6, "Gb": 6, "G": 7, "G#": 8,
         "Ab": 8, "A": 9, "A#": 10, "Bb": 10, "B": 11}


def midi(name):
    """'C#5' -> 73"""
    n, o = name[:-1], int(name[-1])
    return 12 * (o + 1) + NAMES[n]


def arr(x):
    return np.asarray(x, dtype=np.float64)


def norm(x):
    x = arr(x)
    p = np.max(np.abs(x)) if x.size else 1.0
    return x / p if p > 0 else x


def lp(x, f):
    return arr(V.lowpass(list(x), f))


def hp(x, f):
    return arr(V.highpass(list(x), f))


def write(path, x, peak_db=-1.5, loop=False):
    x = arr(x)
    if not loop:
        n = len(x)
        fi, fo = n_samples(0.002), n_samples(0.008)
        ramp = np.ones(n)
        ramp[:fi] = np.linspace(0, 1, fi)
        ramp[n - fo:] = np.minimum(ramp[n - fo:], np.linspace(1, 0, fo))
        x = x * ramp
    p = np.max(np.abs(x)) or 1.0
    x = x * (10 ** (peak_db / 20.0) / p)
    pcm = (np.clip(x, -1, 1) * 32767).astype("<i2")
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with wave.open(path, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(SR)
        w.writeframes(pcm.tobytes())
    print("  %-22s %5.2f s" % (os.path.basename(path), len(x) / SR))


def mix_at(out, x, gain, t, wrap=False):
    """x mit gain ab Sekunde t in out addieren; wrap: ueber das Ende hinaus vorne weiter (Schleifen)."""
    x = arr(x) * gain
    i0 = n_samples(t)
    n = len(out)
    if wrap:
        i0 %= n
        k = 0
        while k < len(x):
            m = min(len(x) - k, n - i0)
            out[i0:i0 + m] += x[k:k + m]
            k += m
            i0 = 0
        return out
    if i0 + len(x) > n:
        out = np.concatenate([out, np.zeros(i0 + len(x) - n)])
    out[i0:i0 + len(x)] += x
    return out


def hall_loop(x, **kw):
    """Hall fuer eine Schleife: zweimal hintereinander verhallen, die zweite Haelfte nehmen (nahtlos)."""
    n = len(x)
    y = arr(V.hall(list(np.concatenate([x, x])), rest=0.0, **kw))
    return y[n:2 * n]


def filt_loop(x, f_lo, f_hi):
    n = len(x)
    y = np.concatenate([x, x])
    y = hp(lp(y, f_hi), f_lo)
    return y[n:2 * n]


# --------------------------------------------------------------------------- Stimm-Bausteine (nach TEEpy Birds musik_generator.py)

def sung(m, dur, cons="t", vow="a", fs=1.12, seed=1, hell=3.0, weich=0.15, vib=0.004, cons_lvl=0.5, glide=None):
    """Eine gesungene Silbe (Konsonant + Vokal) mit Tonhoehe m (MIDI), sanft ausgeblendet."""
    segs = [(cons, 0.014, cons_lvl), (vow, max(0.03, dur - 0.04), 1.0, 0.03, 0.01), ("-", 0.03)]
    f = hz(m)
    f0 = (lambda t: f) if glide is None else kontur([(0.0, f * glide), (0.06, f), (dur, f)])
    v = norm(stimme(segs, f0, fs=fs, seed=seed, jitter=0.006, shimmer=0.03, vib=(6.0, vib), hauch=0.06, weich=weich,
                    hell=hell, anschlag=0.006))
    t = np.arange(len(v)) / SR
    return v * np.clip(((dur + 0.03) - t) / 0.05, 0, 1)


def oo(m, dur, vow="o", fs=1.0, seed=1, hauch=0.1, weich=0.4, attack=0.15, release=0.25):
    """Gehaltener Chor-Ton (Flaeche)."""
    f = hz(m)
    v = norm(stimme([(vow, dur, 1.0, 0.05, 0.08), ("-", 0.05)], lambda t: f, fs=fs, seed=seed, jitter=0.008, shimmer=0.03,
                    vib=(5.0, 0.005), hauch=hauch, weich=weich, anschlag=0.05))
    t = np.arange(len(v)) / SR
    return v * np.clip(t / attack, 0, 1) * np.clip((dur - t) / release, 0, 1)


def pad(chord, dur, seed, vowels=("o", "u", "o", "u")):
    out = np.zeros(n_samples(dur + 0.1))
    for k, m in enumerate(chord):
        v = oo(m, dur, vowels[k % len(vowels)], fs=(1.0, 1.15, 1.1, 1.05)[k % 4], seed=seed + k)
        out = mix_at(out, v, 0.3, 0.0)
    return out


def bass(m, dur, seed, vow="u", cons="t"):
    return sung(m, dur, cons, vow, fs=0.92, seed=seed, hell=1.0, weich=0.35, vib=0.0, cons_lvl=0.35)


_cache = {}


def bb_kick(seed):
    if ("k", seed % 4) not in _cache:
        _cache[("k", seed % 4)] = norm(stimme([("p", 0.02, 0.9), ("m", 0.07, 0.9, 0.0, 0.01), ("-", 0.02)],
                                              kontur([(0.0, 95), (0.08, 62)]), fs=0.85, seed=900 + seed % 4, weich=0.6,
                                              anschlag=0.003))
    return _cache[("k", seed % 4)]


def bb_snare(seed):
    if ("s", seed % 4) not in _cache:
        _cache[("s", seed % 4)] = norm(stimme([("k", 0.025, 1.0), ("uh", 0.05, 0.0, 0.7), ("-", 0.02)], lambda u: 160,
                                              seed=910 + seed % 4, anschlag=0.003))
    return _cache[("s", seed % 4)]


def bb_hat(seed):
    if ("h", seed % 4) not in _cache:
        _cache[("h", seed % 4)] = norm(stimme([("t", 0.01, 0.8), ("s", 0.03, 0.6), ("i", 0.005, 0.0, 0.0), ("-", 0.01)],
                                              lambda u: 160, seed=920 + seed % 4, anschlag=0.002))
    return _cache[("h", seed % 4)]


def melody(spec):
    """'C5 . E5 G5' -> Liste MIDI/None je Achtel"""
    return [None if s == "." else midi(s) for s in spec.split()]


# --------------------------------------------------------------------------- Musik-Schleifen (vertraeumt, legato)
# TEE 17.12.: die erste Fassung (einzelne "ta/pa"-Silben, Klapper-Beatbox) klang komisch, das huepfende Stueck passte
# eher zu TEEpy Birds. Jetzt: ganze Phrasen in einem Atemzug ("ooo-aaah", Portamento, Vibrato baut sich auf), warmer
# doppelt besetzter Summ-Chor, gesummter Bass, nur ganz leise Beatbox, viel Hall - alle Stuecke leuchtend-vertraeumt.

def phrase(notes, beat, vowels=("u", "a"), fs=1.18, seed=1, onset="n", vib_depth=0.012, port=0.07):
    """Eine gesungene Phrase ohne Absetzen: notes = [(midi, Schlaege), ...]. Vokale wechseln je Ton (weich gleitend)."""
    times, t = [], 0.0
    for m, b in notes:
        times.append((t, m, b * beat))
        t += b * beat
    total = t
    segs = [(onset, 0.04, 0.55, 0.0, 0.02)]
    for k, (t0, m, d) in enumerate(times):
        v = vowels[k % len(vowels)]
        segs.append((v, d - (0.04 if k == 0 else 0.0), 1.0, 0.03, 0.06))
    segs.append(("-", 0.06))
    rng = random.Random(seed)
    starts = [x[0] for x in times]
    freqs = [hz(x[1]) for x in times]

    def f0(tt):
        tt = max(0.0, tt - 0.04)
        k = 0
        while k + 1 < len(starts) and tt >= starts[k + 1]:
            k += 1
        f = freqs[k]
        dt = tt - starts[k]
        if k > 0 and dt < port:                       # Portamento vom vorigen Ton
            a = dt / port
            a = a * a * (3 - 2 * a)
            f = freqs[k - 1] + (f - freqs[k - 1]) * a
        elif k == 0 and dt < 0.08:                    # leichtes Anschleifen von unten
            f *= 0.97 + 0.03 * dt / 0.08
        depth = vib_depth * min(1.0, max(0.0, (dt - 0.18) / 0.35))   # Vibrato erst auf langen Toenen
        return f * (1.0 + depth * math.sin(2 * math.pi * 5.3 * tt))

    v = norm(stimme(segs, f0, fs=fs, seed=seed, jitter=0.004, shimmer=0.02, vib=(5.0, 0.0), hauch=0.04, weich=0.35,
                    hell=1.5, anschlag=0.03))
    tt = np.arange(len(v)) / SR
    env_ = np.clip(tt / 0.05, 0, 1) * np.clip((total + 0.1 - tt) / 0.18, 0, 1)
    return v * env_


def hum(m, dur, vow="u", fs=1.0, seed=1, attack=0.35, release=0.6, weich=0.6):
    f = hz(m)
    v = norm(stimme([(vow, dur, 1.0, 0.03, 0.1), ("-", 0.05)], lambda t: f, fs=fs, seed=seed, jitter=0.004,
                    shimmer=0.02, vib=(4.5, 0.003), hauch=0.03, weich=weich, hell=0.5, anschlag=0.08))
    t = np.arange(len(v)) / SR
    return v * np.clip(t / attack, 0, 1) * np.clip((dur - t) / release, 0, 1)


def soft_pad(chord, dur, seed):
    """Warmer Chor: je Akkordton zwei leicht verstimmte Stimmen ("uu" und Summen)."""
    out = np.zeros(n_samples(dur + 0.1))
    for k, m in enumerate(chord):
        for j, (vow, det) in enumerate((("u", -0.04), ("m", 0.05))):
            v = hum(m + det, dur, vow, fs=(1.0, 1.08, 1.04, 1.12)[k % 4], seed=seed + 10 * k + j)
            out = mix_at(out, v, 0.2, 0.0)
    return out


def soft_kick(seed):
    return lp(bb_kick(seed), 650)


def soft_tsh(seed):
    if ("t", seed % 4) not in _cache:
        _cache[("t", seed % 4)] = norm(lp(stimme([("t", 0.008, 0.5), ("s", 0.09, 0.5), ("i", 0.005, 0.0, 0.0), ("-", 0.01)],
                                                 lambda u: 160, seed=930 + seed % 4, anschlag=0.002), 6500))
    return _cache[("t", seed % 4)]


def soft_shaker(seed):
    if ("sh", seed % 4) not in _cache:
        _cache[("sh", seed % 4)] = norm(lp(stimme([("s", 0.05, 0.4), ("i", 0.005, 0.0, 0.0), ("-", 0.01)], lambda u: 160,
                                                  seed=940 + seed % 4, anschlag=0.004), 7000))
    return _cache[("sh", seed % 4)]


def parse_mel(spec):
    """'F#5:2 A5:1 E5:1 | D5:3 r:1' -> Liste Takte mit (midi/None, Schlaege)"""
    bars = []
    for b in spec.split("|"):
        bar = []
        for tok in b.split():
            n, d = tok.split(":")
            bar.append((None if n == "r" else midi(n), float(d)))
        bars.append(bar)
    return bars


def dream_track(name, bpm, chords, mel_spec, bass_notes, vowels, kick=(), tsh=(), shaker=False, perc_from=0,
                double_from=99, lead_gain=0.75, pad_gain=0.8, bass_gain=0.45, perc_gain=0.35, fs=1.18):
    beat = 60.0 / bpm
    bar = 4 * beat
    nbars = len(chords)
    total = nbars * bar
    out = np.zeros(n_samples(total))
    pads = np.zeros(n_samples(total))
    seed = 200
    for b in range(nbars):
        pads = mix_at(pads, soft_pad(chords[b], bar + 0.45, seed), 1.0, b * bar, wrap=True)
        out = mix_at(out, hum(bass_notes[b], bar * 0.96, "m" if b % 2 else "u", fs=0.92, seed=seed + 3, weich=0.7,
                              attack=0.08, release=0.3), bass_gain, b * bar, wrap=True)
        seed += 11
    pads = filt_loop(norm(pads), 80, 3200)
    out = out + pad_gain * pads
    # Melodie: Phrasen = zusammenhaengende Toene ohne Pause
    bars = parse_mel(mel_spec)
    assert len(bars) == nbars, (name, len(bars), nbars)
    t = 0.0
    run, run_t, k = [], 0.0, 0
    lead = np.zeros(n_samples(total))
    seq = [(m, d) for bar_ in bars for (m, d) in bar_]
    for m, d in seq + [(None, 0.0)]:
        if m is None:
            if run:
                p = phrase(run, beat, vowels=vowels[k % len(vowels)], fs=fs, seed=500 + k)
                lead = mix_at(lead, p, 1.0, run_t, wrap=True)
                if run_t >= double_from * bar:     # zweite Haelfte: Oktave tiefer leise mitsingen
                    p2 = phrase([(mm - 12, dd) for mm, dd in run], beat, vowels=("u", "o"), fs=1.02, seed=700 + k, onset="m")
                    lead = mix_at(lead, p2, 0.3, run_t, wrap=True)
                k += 1
                run = []
            t += d * beat
            run_t = t
            continue
        if not run:
            run_t = t
        run.append((m, d))
        t += d * beat
    out = out + lead_gain * norm(lead)
    # leise Beatbox
    perc = np.zeros(len(out))
    e8 = beat / 2
    for b in range(perc_from, nbars):
        for i in range(8):
            tt = b * bar + i * e8
            if i in kick:
                perc = mix_at(perc, soft_kick(b * 8 + i), 1.0, tt, wrap=True)
            if i in tsh:
                perc = mix_at(perc, soft_tsh(b * 8 + i), 0.5, tt, wrap=True)
            if shaker:
                perc = mix_at(perc, soft_shaker(b * 8 + i), 0.12 if i % 2 else 0.07, tt, wrap=True)
    if np.any(perc):
        out = norm(out) + perc_gain * norm(perc)
    out = hall_loop(norm(out), groesse=1.1, nachhall=1.7, daempfung=0.45, anteil=0.3)
    out = filt_loop(out, 50, 8000)
    write(os.path.join(MUS, name + ".wav"), out, -2.0, loop=True)


def C(*names):
    return [midi(n) for n in names]


def music():
    # Menue "Sternenstaub": D-Dur, 76 BPM, verträumt, Beatbox erst ab Takt 9, ganz leise
    Dm7, Bm7, Gm7, A6 = C("D4", "F#4", "A4", "C#5"), C("D4", "F#4", "A4", "B4"), C("D4", "F#4", "G4", "B4"), C("C#4", "E4", "F#4", "A4")
    chords = [Dm7, Dm7, Bm7, Bm7, Gm7, Gm7, A6, A6] * 2
    mel = ("F#5:2 A5:1 E5:1 | D5:3 r:1 | D5:1 F#5:1 E5:2 | C#5:2 B4:2 | B4:1 D5:1 F#5:2 | E5:2 D5:1 B4:1 | "
           "C#5:2 E5:2 | A4:3 r:1 | A5:2 F#5:1 A5:1 | B5:2 A5:2 | F#5:1 E5:1 D5:2 | F#5:3 r:1 | "
           "G5:2 F#5:1 D5:1 | E5:2 B4:2 | C#5:1 E5:1 A5:2 | G5:2 F#5:1 E5:1")
    bassn = C("D3", "D3", "B2", "B2", "G2", "G2", "A2", "A2") * 2
    dream_track("menu", 76, chords, mel, bassn, [("u", "a"), ("o", "u"), ("a", "o")], kick=(0, 5), tsh=(4,),
                perc_from=8, double_from=8, perc_gain=0.25)

    # Endlos "Leuchtende Nacht": F-Dur, 86 BPM, Lofi-Abwaertsfolge, sanfter Groove
    Fm7, Em7, Dm7_, Cm7 = C("A3", "C4", "E4", "F4"), C("G3", "B3", "D4", "E4"), C("F3", "A3", "C4", "D4"), C("E3", "G3", "B3", "C4")
    chords = [Fm7, Em7, Dm7_, Cm7] * 4
    mel = ("r:1 A5:1 G5:1 E5:1 | G5:2 D5:2 | r:1 F5:1 E5:1 C5:1 | E5:3 r:1 | "
           "A5:1.5 G5:0.5 A5:1 C6:1 | B5:2 G5:2 | A5:1.5 G5:0.5 F5:1 D5:1 | E5:2 G5:2 | "
           "r:1 A5:1 G5:1 E5:1 | G5:2 D5:2 | r:1 F5:1 E5:1 C5:1 | C5:3 r:1 | "
           "A5:1.5 G5:0.5 A5:1 C6:1 | B5:2 G5:2 | A5:1.5 G5:0.5 F5:1 D5:1 | E5:1 D5:1 C5:2")
    bassn = C("F2", "E2", "D2", "C2") * 4
    dream_track("game", 86, chords, mel, bassn, [("u", "a"), ("a", "o"), ("o", "u")], kick=(0, 3, 5), tsh=(2, 6),
                shaker=True, perc_from=0, double_from=8, perc_gain=0.32)

    # Level "Glasperlen": A-Moll, 82 BPM, bittersuess
    Am9, Fm7, Cm7b, G6 = C("A3", "C4", "E4", "B4"), C("F3", "A3", "C4", "E4"), C("G3", "B3", "C4", "E4"), C("G3", "B3", "D4", "E4")
    chords = [Am9, Fm7, Cm7b, G6] * 4
    A = "E5:2 C5:1 D5:1 | E5:2 A4:2 | G5:1.5 E5:0.5 D5:1 C5:1 | D5:3 r:1"
    B = "A5:2 G5:1 E5:1 | F5:2 E5:1 C5:1 | E5:1 G5:1 C6:2 | B5:2 D5:2"
    B2 = "A5:2 G5:1 E5:1 | F5:2 E5:1 C5:1 | E5:1 G5:1 C6:2 | B5:1 A5:1 G5:2"
    mel = " | ".join([A, B, A, B2])
    bassn = C("A2", "F2", "C3", "G2") * 4
    dream_track("level", 82, chords, mel, bassn, [("u", "a"), ("o", "a"), ("a", "u")], kick=(0, 4), tsh=(2, 6),
                shaker=False, perc_from=4, double_from=8, perc_gain=0.28)

    # Sieg: aufsteigendes "uu-aaah" ueber einem hellen Chor-Akkord
    beat = 60.0 / 90
    out = np.zeros(n_samples(3.2))
    out = mix_at(out, phrase([(midi("C5"), 0.5), (midi("E5"), 0.5), (midi("G5"), 0.5), (midi("C6"), 2.5)], beat,
                             vowels=("u", "a"), fs=1.2, seed=330, vib_depth=0.018), 1.0, 0.0)
    for k, n in enumerate(("C4", "E4", "G4", "B4", "D5")):
        out = mix_at(out, hum(midi(n), 2.4, "a" if k % 2 else "u", fs=(1.0, 1.1, 1.05, 1.15, 1.2)[k], seed=340 + k,
                              attack=0.2, release=0.8, weich=0.45), 0.22, 0.5)
    out = arr(V.hall(list(norm(out)), groesse=1.1, nachhall=1.6, anteil=0.3, rest=0.6))
    write(os.path.join(MUS, "win.wav"), V.ausblenden(list(lp(out, 8000)), 0.4), -2.0)

    # Spielende: sanft absteigendes "ooo" (trostend, nicht hart)
    out = np.zeros(n_samples(3.4))
    out = mix_at(out, phrase([(midi("E5"), 1), (midi("D5"), 1), (midi("C5"), 1), (midi("A4"), 3)], 60.0 / 100,
                             vowels=("o", "u"), fs=1.15, seed=430, vib_depth=0.014), 1.0, 0.0)
    for k, n in enumerate(("F3", "A3", "C4", "E4")):
        out = mix_at(out, hum(midi(n), 2.6, "u", seed=440 + k, attack=0.4, release=1.0), 0.22, 0.3)
    out = arr(V.hall(list(norm(out)), groesse=1.1, nachhall=1.7, anteil=0.3, rest=0.6))
    write(os.path.join(MUS, "over.wav"), V.ausblenden(list(lp(out, 7000)), 0.5), -2.0)


# --------------------------------------------------------------------------- Sounds (nur Mund/Stimme)

def sfx(name, x, peak=-1.5):
    write(os.path.join(SFX, name + ".wav"), x, peak)


def sounds():
    # Fallen lassen: kleines "bup"
    sfx("drop", stimme([("p", 0.012, 0.9), ("u", 0.07, 1.0, 0.0, 0.01), ("-", 0.02)], kontur([(0, 520), (0.08, 300)]),
                       fs=1.35, seed=11, weich=0.3, hell=2.0, anschlag=0.004), -4.0)
    # Aufkommen: weiches, dumpfes "mm"
    sfx("land", lp(stimme([("m", 0.08, 1.0, 0.0, 0.01), ("-", 0.03)], kontur([(0, 150), (0.09, 95)]), fs=0.9, seed=12,
                          weich=0.6, anschlag=0.004), 1800), -3.0)
    # Verschmelzen: gesungene Silbe, je Stufe hoeher (pentatonisch); ab Stufe 6 mehrstimmig
    steps = [0, 2, 4, 7, 9, 12, 14, 16, 19, 21, 24]
    sylls = [("p", "a"), ("p", "i"), ("t", "a"), ("p", "o"), ("t", "i"), ("p", "a"), ("t", "a"), ("p", "a"), ("t", "a"),
             ("h", "a"), ("h", "a")]
    for k, st in enumerate(steps):
        m = 67 + st
        dur = 0.16 + 0.035 * k
        c, v = sylls[k]
        x = sung(m, dur, c, v, fs=1.15, seed=50 + k, glide=0.94, vib=0.004 + 0.002 * k)
        if k >= 6:
            for j, iv in enumerate((4, 7) if k < 9 else (4, 7, 12)):
                x = mix_at(x, sung(m - 12 + iv, dur, c, v, fs=1.05, seed=70 + 10 * k + j), 0.45, 0.0)
        x = arr(V.hall(list(norm(x)), groesse=0.7, nachhall=0.5 + 0.05 * k, anteil=0.12 + 0.01 * k, rest=0.15 + 0.03 * k))
        sfx("merge%d" % k, x, -2.0)
    # Mega: Chor-"AAAH" (Dur-Akkord schwillt an) + steigendes "wooo"
    out = np.zeros(n_samples(2.4))
    for k, n in enumerate(("C4", "E4", "G4", "C5", "E5", "G5")):
        out = mix_at(out, oo(midi(n), 1.8, "a", fs=(1.0, 1.15, 1.1, 1.05, 1.2, 1.25)[k], seed=600 + k, attack=0.06,
                             release=0.6, hauch=0.15, weich=0.2), 0.3, 0.03 * k)
    woo = stimme([("u", 0.25, 1.0, 0.0, 0.03), ("o", 0.35, 1.0)], kontur([(0, 300), (0.6, 720)]), fs=1.25, seed=620,
                 vib=(6.0, 0.02), hauch=0.15, hell=4.0)
    out = mix_at(out, norm(woo), 0.5, 0.15)
    out = arr(V.hall(list(norm(out)), groesse=1.0, nachhall=1.4, anteil=0.25, rest=0.4))
    sfx("mega", V.ausblenden(list(out), 0.4), -1.0)
    # Kombo: "da-da-di!"
    out = np.zeros(n_samples(0.6))
    for i, n in enumerate(("G5", "B5", "D6")):
        out = mix_at(out, sung(midi(n), 0.1 if i < 2 else 0.22, "t", "a" if i < 2 else "i", fs=1.2, seed=700 + i), 1.0, i * 0.09)
    sfx("combo", arr(V.hall(list(out), groesse=0.6, nachhall=0.4, anteil=0.1, rest=0.1)), -3.0)
    # Menue: Zungenklick, "pa-di" (ja), "doo-doo" (zurueck)
    sfx("move", stimme([("k", 0.012, 1.0), ("i", 0.005, 0.0, 0.0), ("-", 0.02)], lambda t: 200, fs=1.3, seed=801), -6.0)
    out = mix_at(sung(midi("E5"), 0.09, "p", "a", seed=802), sung(midi("A5"), 0.16, "t", "i", seed=803), 1.0, 0.09)
    sfx("ok", out, -4.0)
    out = mix_at(sung(midi("A4"), 0.1, "t", "u", seed=804), sung(midi("E4"), 0.18, "t", "u", seed=805), 1.0, 0.11)
    sfx("back", out, -4.0)
    # Warnung "uh-oh!"
    x = stimme([("h", 0.03, 0.0, 0.4), ("uh", 0.13, 1.0), ("-", 0.05), ("o", 0.2, 0.9), ("u", 0.04, 0.4, 0.0, 0.04),
                ("-", 0.03)], kontur([(0, 300), (0.1, 330), (0.18, 300), (0.22, 250), (0.42, 225)]), fs=1.15, seed=810,
               jitter=0.015, shimmer=0.05, hauch=0.12, weich=0.3, hell=3.0)
    sfx("warn", x, -4.0)
    # Stern: helles "ting" zweistimmig
    out = mix_at(sung(midi("C6"), 0.3, "t", "i", fs=1.25, seed=820, vib=0.01), sung(midi("E6"), 0.3, "t", "i", fs=1.3,
                                                                                       seed=821, vib=0.01), 0.6, 0.0)
    sfx("star", arr(V.hall(list(out), groesse=0.8, nachhall=0.8, anteil=0.18, rest=0.3)), -3.0)
    # Beben: tiefes Lippen-"brrrrr"
    x = stimme([("m", 0.05, 0.6), ("u", 0.55, 1.0, 0.1), ("-", 0.05)], kontur([(0, 95), (0.3, 80), (0.6, 70)]), fs=0.85,
               seed=830, rauh=(24.0, 0.95), sub=0.4, jitter=0.03, hauch=0.2, weich=0.3)
    sfx("quake", lp([math.tanh(2.0 * s) for s in norm(x)], 3000), -2.0)
    # Tauschen: "wu-iip" (gleitet hoch)
    x = stimme([("u", 0.12, 1.0, 0.0, 0.03), ("i", 0.13, 1.0, 0.0, 0.05), ("-", 0.03)], kontur([(0, 280), (0.25, 760)]),
               fs=1.25, seed=840, vib=(7.0, 0.01), hauch=0.1, hell=3.0)
    sfx("swap", x, -4.0)
    # Blitz: "tsch!" + kurzes surrendes "dzzi"
    tsch = stimme([("t", 0.012, 1.0), ("s", 0.22, 1.0), ("i", 0.005, 0.0, 0.0), ("-", 0.02)], lambda t: 200, seed=850)
    dz = stimme([("i", 0.18, 1.0, 0.3)], kontur([(0, 900), (0.18, 500)]), fs=1.3, seed=851, rauh=(60.0, 0.8))
    sfx("bolt", mix_at(norm(tsch), norm(dz), 0.5, 0.05), -2.0)
    # Power-up: "da-da-da-dii!" aufwaerts
    out = np.zeros(n_samples(0.7))
    for i, n in enumerate(("C5", "E5", "G5", "C6")):
        out = mix_at(out, sung(midi(n), 0.08 if i < 3 else 0.25, "t", "a" if i < 3 else "i", fs=1.2, seed=860 + i), 1.0, i * 0.07)
    sfx("power", arr(V.hall(list(out), groesse=0.6, nachhall=0.5, anteil=0.12, rest=0.15)), -3.0)
    # Neuer Rekord: "Yaaay!" kleiner Chor (wie der Jubel in TEEpy Birds)
    rng = random.Random(870)
    out = np.zeros(n_samples(1.3))
    for k, start in enumerate((0.0, 0.03, 0.07, 0.02, 0.05)):
        d = rng.uniform(0.5, 0.65)
        fa, fp, fe = rng.uniform(265, 335), rng.uniform(380, 460), rng.uniform(250, 300)
        segs = [("i", 0.045, 0.5, 0.0, 0.012), ("ae", d * 0.5, 1.0, 0.0, 0.03), ("e", d * 0.22, 0.9, 0.0, 0.04),
                ("i", d * 0.28, 0.6, 0.1, 0.05), ("-", 0.04)]
        f0 = kontur([(0.0, fa), (0.045 + d * 0.3, fp), (0.045 + d * 0.62, fp * 0.93), (0.045 + d, fe)])
        x = stimme(segs, f0, fs=rng.uniform(1.22, 1.35), seed=871 + k, jitter=0.02, shimmer=0.08,
                   vib=(rng.uniform(5.5, 7.0), 0.02), hauch=0.2, weich=0.2, hell=5.0)
        out = mix_at(out, norm(x), rng.uniform(0.6, 1.0), start)
    sfx("record", arr(V.hall(list(norm(out)), groesse=0.7, nachhall=0.5, anteil=0.18, rest=0.1)), -2.0)


def main():
    print("Sounds (nur Stimme):")
    sounds()
    print("Musik (a cappella):")
    music()


if __name__ == "__main__":
    main()
