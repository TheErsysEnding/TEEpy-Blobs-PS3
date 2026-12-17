#!/usr/bin/env python3
"""make_qr.py - QR-Code als PNG (TEEpy Blobs: Spendenlink und Linktree im Startbildschirm, Spenden-QR im README).

Uebernommen aus TEEpy Birds (tools/make_qr.py, TheErsysEnding): nur Python-Standardbibliothek, nach ISO/IEC 18004
Byte-Modus, Version 3 (29 x 29), Fehlerkorrektur M, Maske mit der kleinsten Strafpunktzahl. Vor dem Schreiben liest
das Werkzeug den Code wie ein Scanner zurueck (Format-Bits, Syndrome, Inhalt) und bricht bei jedem Fehler ab.

Aufruf: python3 make_qr.py <url> <ausgabe.png> [px_je_modul]
"""
import os
import struct
import sys
import zlib

URL = sys.argv[1]
VER = 3
SIZE = 17 + 4 * VER
ECL = "M"
ECL_BITS = {"L": 1, "M": 0, "Q": 3, "H": 2}
DATA_CW = 44
EC_CW = 26
ALIGN = [6, 22]


def gf_mul(x, y):
	z = 0
	for i in range(7, -1, -1):
		z = (z << 1) ^ ((z >> 7) * 0x11D)
		z ^= ((y >> i) & 1) * x
	return z


def gf_pow2(n):
	v = 1
	for _ in range(n):
		v = gf_mul(v, 2)
	return v


def rs_divisor(degree):
	res = [0] * (degree - 1) + [1]
	root = 1
	for _ in range(degree):
		for j in range(degree):
			res[j] = gf_mul(res[j], root)
			if j + 1 < degree:
				res[j] ^= res[j + 1]
		root = gf_mul(root, 2)
	return res


def rs_remainder(data, divisor):
	res = [0] * len(divisor)
	for b in data:
		f = b ^ res.pop(0)
		res.append(0)
		for i, c in enumerate(divisor):
			res[i] ^= gf_mul(c, f)
	return res


def format_bits(ecl, mask):
	data = ECL_BITS[ecl] << 3 | mask
	rem = data
	for _ in range(10):
		rem = (rem << 1) ^ ((rem >> 9) * 0x537)
	return (data << 10 | rem) ^ 0x5412


def fail(why):
	sys.exit("make_qr.py: FEHLER - " + why)


# --- 1. und 2.: bekannte Werte
hw = [32, 91, 11, 120, 209, 114, 220, 77, 67, 64, 236, 17, 236, 17, 236, 17]
if rs_remainder(hw, rs_divisor(10)) != [196, 35, 39, 119, 235, 215, 231, 226, 93, 23]:
	fail("Reed-Solomon passt nicht zum Beispiel HELLO WORLD 1-M")
for ecl, mask, want in (("M", 0, "101010000010010"), ("M", 1, "101000100100101"), ("M", 4, "100010111111001"),
			("L", 0, "111011111000100")):
	if format(format_bits(ecl, mask), "015b") != want:
		fail("Format-Bits %s/%d" % (ecl, mask))

# --- Daten: Modus 0100 (Byte), Laenge 8 Bit, Bytes, Ende 0000, auf Bytes auffuellen, Fuellbytes EC 11
data = URL.encode("ascii")
bits = []


def put(val, n):
	bits.extend((val >> (n - 1 - i)) & 1 for i in range(n))


put(0b0100, 4)
put(len(data), 8)
for b in data:
	put(b, 8)
cap = DATA_CW * 8
if len(bits) > cap:
	fail("URL zu lang fuer Version %d-%s" % (VER, ECL))
put(0, min(4, cap - len(bits)))
put(0, (-len(bits)) % 8)
pad = 0xEC
while len(bits) < cap:
	put(pad, 8)
	pad ^= 0xEC ^ 0x11
cws = [int("".join(map(str, bits[i:i + 8])), 2) for i in range(0, cap, 8)]
cws += rs_remainder(cws, rs_divisor(EC_CW))   # ein Block: keine Verschraenkung

# --- Matrix (mod[y][x], y = Zeile, x = Spalte), Funktionsmuster wie die Norm
mod = [[False] * SIZE for _ in range(SIZE)]
fn = [[False] * SIZE for _ in range(SIZE)]


def setf(m, x, y, dark):
	m[y][x] = dark
	fn[y][x] = True


def draw_format(m, mask):
	b = format_bits(ECL, mask)

	def g(i):
		return (b >> i) & 1 == 1
	for i in range(6):
		setf(m, 8, i, g(i))
	setf(m, 8, 7, g(6))
	setf(m, 8, 8, g(7))
	setf(m, 7, 8, g(8))
	for i in range(9, 15):
		setf(m, 14 - i, 8, g(i))
	for i in range(8):
		setf(m, SIZE - 1 - i, 8, g(i))
	for i in range(8, 15):
		setf(m, 8, SIZE - 15 + i, g(i))
	setf(m, 8, SIZE - 8, True)   # immer dunkel


for i in range(SIZE):
	setf(mod, 6, i, i % 2 == 0)
	setf(mod, i, 6, i % 2 == 0)
for cx, cy in ((3, 3), (SIZE - 4, 3), (3, SIZE - 4)):
	for dy in range(-4, 5):
		for dx in range(-4, 5):
			x, y = cx + dx, cy + dy
			if 0 <= x < SIZE and 0 <= y < SIZE:
				setf(mod, x, y, max(abs(dx), abs(dy)) not in (2, 4))
for ay in ALIGN:
	for ax in ALIGN:
		if (ax, ay) in ((6, 6), (6, ALIGN[-1]), (ALIGN[-1], 6)):
			continue
		for dy in range(-2, 3):
			for dx in range(-2, 3):
				setf(mod, ax + dx, ay + dy, max(abs(dx), abs(dy)) != 1)
draw_format(mod, 0)

k = 0
total = len(cws) * 8
right = SIZE - 1
while right >= 1:
	if right == 6:
		right = 5
	for vert in range(SIZE):
		for j in range(2):
			x = right - j
			y = SIZE - 1 - vert if ((right + 1) & 2) == 0 else vert
			if not fn[y][x] and k < total:
				mod[y][x] = (cws[k >> 3] >> (7 - (k & 7))) & 1 == 1
				k += 1
	right -= 2
if k != total:
	fail("nicht alle Codewoerter untergebracht (%d von %d Bits)" % (k, total))


def mask_at(m, x, y):
	return ((x + y) % 2 == 0, y % 2 == 0, x % 3 == 0, (x + y) % 3 == 0, (x // 3 + y // 2) % 2 == 0,
		x * y % 2 + x * y % 3 == 0, (x * y % 2 + x * y % 3) % 2 == 0, ((x + y) % 2 + x * y % 3) % 2 == 0)[m]


def masked(m):
	out = [row[:] for row in mod]
	for y in range(SIZE):
		for x in range(SIZE):
			if not fn[y][x] and mask_at(m, x, y):
				out[y][x] = not out[y][x]
	draw_format(out, m)
	return out


def penalty(m):
	p = 0
	lines = [row for row in m] + [[m[y][x] for y in range(SIZE)] for x in range(SIZE)]
	for ln in lines:   # N1: Laeufe ab 5
		run = 1
		for i in range(1, SIZE + 1):
			if i < SIZE and ln[i] == ln[i - 1]:
				run += 1
			else:
				if run >= 5:
					p += 3 + run - 5
				run = 1
	for y in range(SIZE - 1):   # N2: 2 x 2 gleich
		for x in range(SIZE - 1):
			if m[y][x] == m[y][x + 1] == m[y + 1][x] == m[y + 1][x + 1]:
				p += 3
	pat1 = [True, False, True, True, True, False, True, False, False, False, False]
	pat2 = pat1[::-1]
	for ln in lines:   # N3: wie ein Suchmuster (aussen hell)
		ext = [False] * 4 + list(ln) + [False] * 4
		for i in range(len(ext) - 10):
			if ext[i:i + 11] in (pat1, pat2):
				p += 40
	dark = sum(sum(1 for v in row if v) for row in m)   # N4: Anteil dunkel
	p += ((abs(dark * 20 - SIZE * SIZE * 10) + SIZE * SIZE - 1) // (SIZE * SIZE) - 1) * 10
	return p


scores = [(penalty(masked(m)), m) for m in range(8)]
best_mask = min(scores)[1]
qr = masked(best_mask)

# --- 3.: lesen wie ein Scanner
def read_back(m):
	f1 = 0
	for i in range(6):
		f1 |= m[i][8] << i
	f1 |= m[7][8] << 6 | m[8][8] << 7 | m[8][7] << 8
	for i in range(9, 15):
		f1 |= m[8][14 - i] << i
	f2 = 0
	for i in range(8):
		f2 |= m[8][SIZE - 1 - i] << i
	for i in range(8, 15):
		f2 |= m[SIZE - 15 + i][8] << i
	if f1 != f2:
		fail("die zwei Kopien der Format-Bits sind verschieden")
	best = min((bin(f1 ^ format_bits(e, mk)).count("1"), e, mk) for e in ECL_BITS for mk in range(8))
	if best[0] != 0 or best[1] != ECL:
		fail("Format-Bits nicht lesbar (Abstand %d, %s)" % (best[0], best[1]))
	mk = best[2]
	got = []
	right = SIZE - 1
	while right >= 1:
		if right == 6:
			right = 5
		for vert in range(SIZE):
			for j in range(2):
				x = right - j
				y = SIZE - 1 - vert if ((right + 1) & 2) == 0 else vert
				if not fn[y][x]:
					got.append(m[y][x] ^ mask_at(mk, x, y))
		right -= 2
	words = [int("".join("1" if b else "0" for b in got[i:i + 8]), 2) for i in range(0, (DATA_CW + EC_CW) * 8, 8)]
	n = len(words)
	for i in range(EC_CW):   # Syndrome: Codewort-Polynom bei alpha^i
		s = 0
		a = gf_pow2(i)
		for c in words:
			s = gf_mul(s, a) ^ c
		if s:
			fail("Syndrom %d ist %d (Pruefwoerter falsch)" % (i, s))
	bs = "".join(format(w, "08b") for w in words[:DATA_CW])
	if bs[:4] != "0100":
		fail("Modus %s statt Byte" % bs[:4])
	ln = int(bs[4:12], 2)
	txt = bytes(int(bs[12 + 8 * i:20 + 8 * i], 2) for i in range(ln)).decode("ascii")
	return mk, n, txt


mk, n, txt = read_back(qr)
if txt != URL:
	fail("gelesen %r statt %r" % (txt, URL))

OUT = sys.argv[2]
SC = int(sys.argv[3]) if len(sys.argv) > 3 else 10
Q = 4   # Ruhezone in Modulen
w = (SIZE + 2 * Q) * SC
raw = b""
for py in range(w):
	y = py // SC - Q
	line = b""
	for px in range(w):
		x = px // SC - Q
		dark = 0 <= y < SIZE and 0 <= x < SIZE and qr[y][x]
		line += b"\x00\x00\x00\xff" if dark else b"\xff\xff\xff\xff"
	raw += b"\x00" + line


def chunk(t, d):
	return struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d) & 0xffffffff)


png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, w, 8, 6, 0, 0, 0)) + chunk(b"IDAT", zlib.compress(raw, 9)) + \
	chunk(b"IEND", b"")
os.makedirs(os.path.dirname(os.path.abspath(OUT)), exist_ok=True)
open(OUT, "wb").write(png)
print("%s: %s, Version %d-%s, Maske %d, gelesen: %r (%d x %d px)" % (os.path.basename(OUT), URL, VER, ECL, best_mask, txt, w, w))
