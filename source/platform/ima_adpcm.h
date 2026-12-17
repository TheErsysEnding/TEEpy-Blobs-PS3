/*
 * IMA ADPCM 4:1 fuer lange Musik-Streams (optional; TEEpy Blobs nutzt PCM).
 *
 * Format = Standard-WAV "IMA ADPCM" (wFormatTag 0x11, wie Microsoft/ffmpeg adpcm_ima_wav), mono, 48 kHz, 4 bit:
 * Block zu IMA_BLOCK_ALIGN Bytes = 4 Byte Kopf (s16 Startwert little endian, u8 Index 0..88, u8 0) + Nibbles (je Byte erst das
 * untere, dann das obere). Der Kopf-Startwert ist das erste Sample des Blocks (genau), danach (ba - 4) * 2 Samples ->
 * IMA_SPB = 2041 Samples je 1024-Byte-Block. Jeder Block faengt mit eigenem Startwert/Index neu an: Schleife (zurueck auf
 * Block 0) und Weitermachen mitten im Stueck (Block suchen, Rest vorne ueberspringen) sind dadurch exakt.
 * Standard-IMA-Tabellen (Schritt 89 Werte, Index +-). Nur Ganzzahl, kein Zustand ausserhalb des Blocks.
 * Gebraucht vom Lese-Thread der Streams (audio.c, nie Hauptthread), vom Kodierer tools/music_adpcm.c und vom Pruefstand
 * tests/native/test_adpcm.c (bytegleich gegen ffmpeg).
 */
#ifndef BLOBS_IMA_ADPCM_H
#define BLOBS_IMA_ADPCM_H

#include <stdint.h>

#define IMA_BLOCK_ALIGN 1024u
#define IMA_SPB_OF(ba)  (((ba) - 4u) * 2u + 1u)
#define IMA_SPB         IMA_SPB_OF(IMA_BLOCK_ALIGN)   /* 2041 */

static const int16_t ima_step_table[89] = {
	7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118,
	130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963, 1060,
	1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132,
	7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767
};
static const int8_t ima_index_table[16] = { -1, -1, -1, -1, 2, 4, 6, 8, -1, -1, -1, -1, 2, 4, 6, 8 };

/* Ein Nibble anwenden (Standard-Bitform: step/8 + Bits 4/2/1, ohne Spruenge fuer die Bits - die PPU sagt Spruenge schlecht
   voraus); aendert *pred und *idx, gibt das neue Sample zurueck */
static inline int ima_adpcm_nibble(int *pred, int *idx, unsigned nib)
{
	int step = ima_step_table[*idx], i = *idx + ima_index_table[nib & 15u], m = -(int)((nib >> 3) & 1u), p;
	int diff = (step >> 3) + (step & -(int)((nib >> 2) & 1u)) + ((step >> 1) & -(int)((nib >> 1) & 1u)) +
		   ((step >> 2) & -(int)(nib & 1u));

	p = *pred + ((diff ^ m) - m);
	p = p < -32768 ? -32768 : p > 32767 ? 32767 : p;
	*pred = p;
	*idx = i < 0 ? 0 : i > 88 ? 88 : i;
	return p;
}

/* Einen Block (ba Bytes, mono) nach out dekodieren; Rueckgabe Samples (= IMA_SPB_OF(ba)) */
static inline uint32_t ima_adpcm_decode_block(const uint8_t *blk, uint32_t ba, int16_t *out)
{
	int pred = (int16_t)(blk[0] | (blk[1] << 8)), idx = blk[2] > 88 ? 88 : blk[2];
	uint32_t k, n = 1;

	out[0] = (int16_t)pred;
	for (k = 4; k < ba; k++) {
		out[n++] = (int16_t)ima_adpcm_nibble(&pred, &idx, blk[k] & 15u);
		out[n++] = (int16_t)ima_adpcm_nibble(&pred, &idx, blk[k] >> 4);
	}
	return n;
}

/* Lese-Plan des Lese-Threads (audio.c; der Pruefstand spielt damit Schleife und Weitermachen nach): ab Sample fpos
   (< frames) hoechstens max_blocks Bloecke. Rueckgabe Samples n (> 0) ab fpos; *blk = erster Block, *nblk = zu lesende
   Bloecke, *skip = vorne im ersten Block zu ueberspringen. Ohne Kuerzung am Ende endet n genau an einer Blockgrenze. */
static inline uint32_t ima_adpcm_plan(uint32_t fpos, uint32_t frames, uint32_t spb, uint32_t max_blocks, uint32_t *blk,
				      uint32_t *nblk, uint32_t *skip)
{
	uint32_t b = fpos / spb, s = fpos - b * spb, n = frames - fpos;

	if (n > max_blocks * spb - s)
		n = max_blocks * spb - s;
	*blk = b;
	*skip = s;
	*nblk = (s + n + spb - 1) / spb;
	return n;
}

#endif
