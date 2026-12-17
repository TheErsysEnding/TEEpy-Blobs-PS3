"""Formant-Stimme und Klang-Helfer aus TEEpy Birds (tools/make_assets.py, TheErsysEnding) - unveraendert uebernommen.
Nur Stimmen und gefiltertes Rauschen, keine Instrumente, keine Samples."""
import math
import random

SR = 48000


def n_samples(dur):
	return int(round(dur * SR))


def osc(freq_of_t, dur, harmonics=((1, 1.0),), vibrato=None):
	"""Oszillator mit zeitabhaengiger Frequenz (Phase wird aufsummiert)."""
	out, ph = [], 0.0
	for i in range(n_samples(dur)):
		t = i / SR
		f = freq_of_t(t)
		if vibrato:
			f *= 1.0 + vibrato[1] * math.sin(2 * math.pi * vibrato[0] * t)
		ph += 2 * math.pi * f / SR
		out.append(sum(a * math.sin(k * ph) for k, a in harmonics))
	return out


def noise(dur, seed):
	rng = random.Random(seed)
	return [rng.uniform(-1.0, 1.0) for _ in range(n_samples(dur))]


def bandpass(x, f0_of_t, q):
	"""RBJ-Bandpass (0 dB Spitze) mit zeitlich veraenderlicher Mittenfrequenz."""
	y, x1, x2, y1, y2 = [], 0.0, 0.0, 0.0, 0.0
	for i, s in enumerate(x):
		w0 = 2 * math.pi * f0_of_t(i / SR) / SR
		alpha = math.sin(w0) / (2 * q)
		a0 = 1 + alpha
		b0, b2 = alpha / a0, -alpha / a0
		a1, a2 = -2 * math.cos(w0) / a0, (1 - alpha) / a0
		o = b0 * s + b2 * x2 - a1 * y1 - a2 * y2
		x2, x1, y2, y1 = x1, s, y1, o
		y.append(o)
	return y


def env(x, attack, tau=None, release=None):
	"""Huellkurve: lineares Einblenden, exponentielles Abklingen, optionales Ausblenden."""
	n = len(x)
	out = []
	for i, s in enumerate(x):
		t = i / SR
		g = min(1.0, t / attack) if attack > 0 else 1.0
		if tau:
			g *= math.exp(-max(0.0, t - attack) / tau)
		if release and t > n / SR - release:
			g *= max(0.0, (n / SR - t) / release)
		out.append(s * g)
	return out


def add(a, b, gain=1.0, offset=0.0):
	start = n_samples(offset)
	out = list(a) + [0.0] * max(0, start + len(b) - len(a))
	for i, s in enumerate(b):
		out[start + i] += s * gain
	return out


def lowpass(x, f0, q=0.707):
	"""RBJ-Tiefpass zweiter Ordnung mit fester Grenzfrequenz."""
	w0 = 2 * math.pi * f0 / SR
	alpha = math.sin(w0) / (2 * q)
	a0 = 1 + alpha
	b0 = b2 = (1 - math.cos(w0)) / 2 / a0
	b1 = (1 - math.cos(w0)) / a0
	a1, a2 = -2 * math.cos(w0) / a0, (1 - alpha) / a0
	y, x1, x2, y1, y2 = [], 0.0, 0.0, 0.0, 0.0
	for s in x:
		o = b0 * s + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2
		x2, x1, y2, y1 = x1, s, y1, o
		y.append(o)
	return y


def highpass(x, f0, q=0.707):
	"""RBJ-Hochpass zweiter Ordnung: entfernt den Gleichanteil, den die Saettigung
	mehrerer Obertoene erzeugt (sonst Knacken beim Ein-/Ausblenden)."""
	w0 = 2 * math.pi * f0 / SR
	alpha = math.sin(w0) / (2 * q)
	a0 = 1 + alpha
	b0 = b2 = (1 + math.cos(w0)) / 2 / a0
	b1 = -(1 + math.cos(w0)) / a0
	a1, a2 = -2 * math.cos(w0) / a0, (1 - alpha) / a0
	y, x1, x2, y1, y2 = [], 0.0, 0.0, 0.0, 0.0
	for s in x:
		o = b0 * s + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2
		x2, x1, y2, y1 = x1, s, y1, o
		y.append(o)
	return y


def normalized(x):
	p = max(abs(s) for s in x) or 1.0
	return [s / p for s in x]


def kontur(punkte):
	"""Tonhoehenverlauf aus (t, Hz)-Stuetzpunkten: dazwischen weich (Kosinus, geometrisch)."""
	def f(t):
		if t <= punkte[0][0]:
			return punkte[0][1]
		for (t0, a), (t1, b) in zip(punkte, punkte[1:]):
			if t <= t1:
				u = 0.5 - 0.5 * math.cos(math.pi * (t - t0) / (t1 - t0))
				return a * (b / float(a)) ** u
		return punkte[-1][1]
	return f


def hall(x, groesse=1.0, nachhall=0.8, daempfung=0.3, anteil=0.2, rest=0.3, vorlauf=0.0):
	"""Einfacher Raumhall (Schroeder): vier parallele Kammfilter mit Tiefpass in der
	Rueckkopplung, danach zwei Allpaesse. groesse skaliert die Laufzeiten, nachhall = Zeit
	bis -60 dB in s, daempfung = Hoehenverlust je Umlauf (0..1), anteil = Hallpegel
	(1 = etwa so laut wie das Original), rest = angehaengte Ausklingzeit in s."""
	x = list(x) + [0.0] * n_samples(rest)
	n = len(x)
	nass = [0.0] * n
	for d in (0.0297, 0.0371, 0.0411, 0.0437):
		m = int(d * groesse * SR)
		g = 10 ** (-3.0 * m / SR / nachhall)
		buf, j, lp = [0.0] * m, 0, 0.0
		for i in range(n):
			o = buf[j]
			lp = o + daempfung * (lp - o)
			buf[j] = x[i] + g * lp
			j = j + 1 if j + 1 < m else 0
			nass[i] += o
	for d in (0.0050, 0.0017):
		m = int(d * groesse * SR)
		buf, j = [0.0] * m, 0
		for i in range(n):
			b = buf[j]
			v = nass[i] + 0.7 * b
			buf[j] = v
			nass[i] = b - 0.7 * v
			j = j + 1 if j + 1 < m else 0
	# Hall etwa auf den Pegel des Originals bringen, dann nach Anteil zumischen
	p = math.sqrt(sum(s * s for s in x) / n) or 1.0
	q = math.sqrt(sum(s * s for s in nass) / n) or 1.0
	v = n_samples(vorlauf)
	return [s + anteil * p / q * (nass[i - v] if i >= v else 0.0) for i, s in enumerate(x)]


def ausblenden(x, dauer):
	"""Weiches Ausblenden (Kosinus) der letzten dauer Sekunden."""
	n, m = len(x), n_samples(dauer)
	return [s * (0.5 + 0.5 * math.cos(math.pi * (i - (n - m)) / m) if i >= n - m else 1.0) for i, s in enumerate(x)]


LAUTE = {
	"a": ((730, 1090, 2440, 3400), (90, 110, 170, 250)),
	"ae": ((690, 1660, 2490, 3500), (90, 110, 170, 250)),      # "ä" wie in "yay"
	"e": ((530, 1840, 2480, 3500), (70, 100, 150, 250)),
	"i": ((270, 2290, 3010, 3700), (60, 100, 180, 300)),
	"o": ((570, 840, 2410, 3400), (80, 90, 150, 250)),
	"u": ((300, 870, 2240, 3300), (70, 90, 150, 250)),
	"uh": ((640, 1190, 2390, 3400), (90, 110, 160, 250)),      # offenes "a" wie in "uh-oh"
	"@": ((600, 1350, 2250, 3300), (110, 130, 180, 260)),      # dunkel, zwischen Schwa und "er"
	"m": ((250, 1150, 2200, 3300), (100, 350, 450, 550)),      # Nasal: Summen
	"n": ((250, 1500, 2400, 3400), (100, 300, 400, 500)),
	"l": ((360, 1250, 2750, 3400), (70, 140, 200, 260)),       # v0.7, fuer "Los!"
}


NASALE = ("m", "n")


GERAEUSCHE = ("p", "k", "t", "f", "s")


HAUCH_PEGEL = 0.6     # Hauchrauschen ("h") gegen Stimmklang: ~10 dB leiser als ein Vokal


def geraeusch(laut, dur, fs, seed):
	"""Verschluss-/Reibelaut als gefiltertes Rauschen: p = dumpfer Lippenstoss, k = kompakter
	Knack um 1,8 kHz, t = heller Knack, f = Reiben ueber die ganze Dauer, s = scharfes
	Zischen (v0.7)."""
	x = noise(dur, seed)
	if laut == "s":
		return env(bandpass(highpass(x, 3500), lambda t: 6500, 1.3), 0.008, tau=dur / 2.0, release=dur / 3)
	if laut == "p":
		return env(highpass(lowpass(x, 1600 * fs), 150), 0.0005, tau=0.01)
	if laut == "k":
		return env(bandpass(x, lambda t: 1800 * fs, 1.8), 0.0005, tau=0.008)
	if laut == "t":
		return env(highpass(x, 3500), 0.0003, tau=0.005)
	return env(bandpass(highpass(x, 1000), lambda t: 3800, 0.7), 0.004, tau=dur / 2.5, release=dur / 3)


def stimme(segs, f0, fs=1.0, seed=1, jitter=0.01, shimmer=0.04, vib=(5.0, 0.0), trem=(5.0, 0.0),
	   sub=0.0, rauh=(30.0, 0.0), hauch=0.05, weich=0.3, hell=0.0, gleit=0.03, anschlag=0.008):
	"""Formant-Stimme. segs: Liste (Laut, Dauer s[, Stimme[, Hauch[, Gleitzeit s]]]) mit den
	Pegeln von Stimmklang und Hauchrauschen (Vorgabe: Vokal/Nasal 1/0, "h" 0/1, Pause "-"
	0/0; bei p/k/t/f ist "Stimme" die Staerke des Rauschstosses). f0(t) = Tonhoehe in Hz,
	fs = Formantfaktor, vib/trem/rauh = (Hz, Tiefe) fuer Vibrato, Tremolo und Rauheit,
	sub = Tiefe der Subharmonischen (0..1), hauch = Atem im Stimmklang, weich = Tiefpass der
	Quelle (0 hell/gepresst .. 0,9 weich), hell = Anhebung der Hoehen am Ausgang (Mund-
	abstrahlung; 0 neutral, 4-6 = helle, rufende Stimme), gleit = Gleitzeit der Formanten,
	anschlag = Zeitkonstante der Pegelwechsel (klein = harte Einsaetze)."""
	rng = random.Random(seed)
	ziele, stoesse, t = [], [], 0.0
	for k, s in enumerate(segs):
		laut, d = s[0], s[1]
		av, ah = (0.0, 1.0) if laut == "h" else (0.0, 0.0) if laut == "-" or laut in GERAEUSCHE else (1.0, 0.0)
		av = s[2] if len(s) > 2 else av
		ah = s[3] if len(s) > 3 else ah
		gl = s[4] if len(s) > 4 else gleit
		# Formanten: eigener Laut, sonst der folgende (h vor Vokal), sonst der vorige
		vor = [q[0] for q in segs[k:] if q[0] in LAUTE]
		F, B = LAUTE[vor[0] if vor else [q[0] for q in segs[:k] if q[0] in LAUTE][-1]]
		if laut in GERAEUSCHE:
			stoesse.append((t, laut, d, av))
			av = 0.0
		ziele.append((t + d, av, ah * HAUCH_PEGEL, 1.0 if laut in NASALE else 0.0, gl,
			      [f * fs for f in F], [b * (0.5 + 0.5 * fs) for b in B]))
		t += d
	n = n_samples(t)
	CR = 32                                     # Steuerrate: alle 32 Samples (1,5 kHz)
	ka = 1.0 - math.exp(-CR / (anschlag * SR))
	kn = math.exp(-2 * math.pi * 450.0 / SR)    # Nasal: Einpol-Tiefpass 450 Hz
	F, B = list(ziele[0][5]), list(ziele[0][6])
	av = ah = gv = gh = 0.0
	nas = ziele[0][3]
	seg, rph = 0, 0.0
	ph, pf, pa, odd = rng.random(), 1.0, 1.0, False
	src = nl = alt = 0.0
	y11 = y12 = y21 = y22 = y31 = y32 = y41 = y42 = 0.0
	out = [0.0] * n
	for i in range(n):
		if i % CR == 0:
			tt = i / float(SR)
			while seg < len(ziele) - 1 and tt >= ziele[seg][0]:
				seg += 1
			_, tav, tah, tnas, gl, tF, tB = ziele[seg]
			av += (tav - av) * ka
			ah += (tah - ah) * ka
			nas += (tnas - nas) * ka
			kf = 1.0 - math.exp(-CR / (gl * SR))
			cf = []
			for j in range(4):
				F[j] += (tF[j] - F[j]) * kf
				B[j] += (tB[j] - B[j]) * kf
				r = math.exp(-math.pi * B[j] / SR)
				b = 2.0 * r * math.cos(2 * math.pi * F[j] / SR)
				cf.append((1.0 - b + r * r, b, -r * r))    # Klatt-Resonator, Gleichanteil 1
			(a1, b1, c1), (a2, b2, c2), (a3, b3, c3), (a4, b4, c4) = cf
			f = f0(tt) * (1.0 + vib[1] * math.sin(2 * math.pi * vib[0] * tt))
			g = av * (1.0 - trem[1] * (0.5 + 0.5 * math.sin(2 * math.pi * trem[0] * tt)))
			if rauh[1]:
				# gerolltes R / Knurren: kurze Einbrueche, Rate leicht unregelmaessig
				rph += rauh[0] * CR / SR * (1.0 + 0.2 * (rng.random() - 0.5))
				g *= 1.0 - rauh[1] * (0.5 + 0.5 * math.cos(2 * math.pi * rph)) ** 2
			dgv, dgh = (g - gv) / CR, (ah - gh) / CR
		gv += dgv
		gh += dgh
		dt = f * pf / SR
		ph += dt
		if ph >= 1.0:
			# neue Stimmlippenperiode: Jitter, Shimmer, Subharmonische
			ph -= 1.0
			pf = 1.0 + jitter * rng.gauss(0.0, 1.0)
			pa = max(0.2, 1.0 + shimmer * rng.gauss(0.0, 1.0)) * (1.0 - sub if odd else 1.0)
			odd = not odd
		if ph < dt:                                 # PolyBLEP: Sprung bandbegrenzt
			u = ph / dt
			v = 2.0 * ph - 1.0 - (u + u - u * u - 1.0)
		elif ph > 1.0 - dt:
			u = (ph - 1.0) / dt
			v = 2.0 * ph - 1.0 - (u * u + u + u + 1.0)
		else:
			v = 2.0 * ph - 1.0
		v *= pa
		src = v + weich * (src - v)
		nz = rng.random() * 2.0 - 1.0
		x = gv * (src + hauch * nz * (1.0 if ph < 0.5 else 0.3)) + gh * nz
		y = a1 * x + b1 * y11 + c1 * y12
		y12, y11 = y11, y
		y = a2 * y + b2 * y21 + c2 * y22
		y22, y21 = y21, y
		y = a3 * y + b3 * y31 + c3 * y32
		y32, y31 = y31, y
		y = a4 * y + b4 * y41 + c4 * y42
		y42, y41 = y41, y
		nl = y + kn * (nl - y)
		y += nas * (nl - y)
		out[i] = y + hell * (y - alt)
		alt = y
	if stoesse:
		ref = max(abs(s) for s in out) or 1.0
		for k, (t0, laut, d, staerke) in enumerate(stoesse):
			b = normalized(geraeusch(laut, d, fs, seed * 7 + k))
			out = add(out, b, 0.5 * staerke * ref, t0)
		out = out[:n]
	return out
