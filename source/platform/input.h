/* Controller (Einzelspieler): alle verbundenen Controller wirken gemeinsam.
 * Nach dem Start und nach dem XMB zaehlen gehaltene Tasten erst nach dem
 * Loslassen (Schonfrist), waehrend das XMB offen ist, gehoeren sie dem System.
 * Nach dem Muster von TEEpy Birds (source/platform/input.c), ohne Belegungen. */
#ifndef BLOBS_INPUT_H
#define BLOBS_INPUT_H

#include <ppu-types.h>

enum {
	IN_CROSS    = 1u << 0,
	IN_CIRCLE   = 1u << 1,
	IN_SQUARE   = 1u << 2,
	IN_TRIANGLE = 1u << 3,
	IN_L1       = 1u << 4,
	IN_R1       = 1u << 5,
	IN_L2       = 1u << 6,
	IN_R2       = 1u << 7,
	IN_START    = 1u << 8,
	IN_SELECT   = 1u << 9,
	IN_LEFT     = 1u << 10,   /* Steuerkreuz oder linker Stick (mit Schwelle) */
	IN_RIGHT    = 1u << 11,
	IN_UP       = 1u << 12,
	IN_DOWN     = 1u << 13
};

void input_init(void);
/* einmal je Bild; blocked != 0, solange das XMB offen ist */
void input_update(int blocked);

u32 input_held(void);
u32 input_pressed(void);      /* in diesem Bild neu gedrueckt */
/* wie input_pressed, aber gehaltene Richtungen wiederholen sich (Menues) */
u32 input_repeat(void);
/* linker Stick waagrecht -1..+1 mit Totzone (0 = Mitte oder kein Stick) */
float input_stick_x(void);
int input_pad_count(void);

/* Vibration: strength 0..1, seconds Dauer; staerkere ersetzt schwaechere */
void input_rumble(float strength, float seconds);
void input_rumble_enable(int on);

#endif
