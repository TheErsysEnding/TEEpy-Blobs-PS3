/* Controller, siehe input.h. Details (len == 0 = unveraendert, Stick erst nach
 * einmal Mitte, Vibrationsfaehigkeit, Schonfrist) wie in TEEpy Birds erprobt. */
#include <stdio.h>
#include <string.h>

#include <io/pad.h>
#include <lv2/systime.h>

#include "input.h"

#define STICK_ON_LO   64
#define STICK_OFF_LO  96
#define STICK_OFF_HI 160
#define STICK_ON_HI  192
#define STICK_DEAD    22          /* Totzone fuer den Analogwert um 128 */
#define PAD_LEN_LSTICK 8
#define PAD_CONNECTED   0x1
#define PAD_INTERCEPTED 0x1
#define GRACE_FRAMES 10
#define CAP_ACTUATOR 0x10
#define REPEAT_FIRST 0.38f
#define REPEAT_NEXT  0.085f
#define RUMBLE_MAX_FAILS 30

typedef struct {
	u32 keys;
	int sx, sy;          /* Stickrichtung -1/0/+1 */
	int ax;              /* Stick waagrecht roh 0..255 */
	int stick_ok;
	int connected;
	int act_ok, act_fails;
	u16 act_sent;
} port_state;

static port_state ports[MAX_PORT_NUM];
static int pad_ok, pad_count, grace;
static u32 held, pressed, suppress, repeat;
static float rep_timer;
static float stick_x;
static int rumble_on = 1, rumble_blocked;
static float rumble_strength, rumble_left;
static u64 prev_us;

static int axis_dir(int v, int prev)
{
	if (v < STICK_ON_LO || (prev < 0 && v < STICK_OFF_LO))
		return -1;
	if (v > STICK_ON_HI || (prev > 0 && v > STICK_OFF_HI))
		return 1;
	return 0;
}

static int axis_centered(int v)
{
	return v >= STICK_OFF_LO && v <= STICK_OFF_HI;
}

static void port_connected(int i)
{
	padCapabilityInfo cap;
	port_state *p = &ports[i];

	memset(p, 0, sizeof(*p));
	p->connected = 1;
	p->ax = 128;
	memset(&cap, 0, sizeof(cap));
	p->act_ok = ioPadGetCapabilityInfo(i, &cap) != 0 || (cap.info[0] & CAP_ACTUATOR) != 0;
	printf("INPUT: Controller an Port %d\n", i);
}

void input_init(void)
{
	s32 ret = ioPadInit(MAX_PORT_NUM);

	pad_ok = ret == 0 || (u32)ret == PAD_ERROR_ALREADY_INITIALIZED;
	if (!pad_ok)
		printf("INPUT: ioPadInit fehlgeschlagen (0x%08x)\n", (unsigned)ret);
	memset(ports, 0, sizeof(ports));
	held = pressed = suppress = repeat = 0;
	grace = GRACE_FRAMES;
	prev_us = (u64)sysGetSystemTime();
}

static void read_port(port_state *p, const padData *d)
{
	u32 k = 0;
	int x, y;

	if (d->BTN_CROSS)    k |= IN_CROSS;
	if (d->BTN_CIRCLE)   k |= IN_CIRCLE;
	if (d->BTN_SQUARE)   k |= IN_SQUARE;
	if (d->BTN_TRIANGLE) k |= IN_TRIANGLE;
	if (d->BTN_L1)       k |= IN_L1;
	if (d->BTN_R1)       k |= IN_R1;
	if (d->BTN_L2)       k |= IN_L2;
	if (d->BTN_R2)       k |= IN_R2;
	if (d->BTN_START)    k |= IN_START;
	if (d->BTN_SELECT)   k |= IN_SELECT;
	if (d->BTN_LEFT)     k |= IN_LEFT;
	if (d->BTN_RIGHT)    k |= IN_RIGHT;
	if (d->BTN_UP)       k |= IN_UP;
	if (d->BTN_DOWN)     k |= IN_DOWN;
	p->keys = k;
	if (d->len < PAD_LEN_LSTICK) {
		p->sx = p->sy = 0;
		p->ax = 128;
		return;
	}
	x = d->ANA_L_H;
	y = d->ANA_L_V;
	if (!p->stick_ok && !(axis_centered(x) && axis_centered(y)))
		return;
	p->stick_ok = 1;
	p->ax = x;
	p->sx = axis_dir(x, p->sx);
	p->sy = axis_dir(y, p->sy);
}

static u32 port_bits(const port_state *p)
{
	u32 a = p->keys;

	if (p->sx < 0) a |= IN_LEFT;
	if (p->sx > 0) a |= IN_RIGHT;
	if (p->sy < 0) a |= IN_UP;
	if (p->sy > 0) a |= IN_DOWN;
	return a;
}

static void rumble_apply(void)
{
	u16 want = 0;
	int i;

	if (rumble_strength > 0.0f && rumble_on && !rumble_blocked) {
		u16 large = (u16)(64 + rumble_strength * 191.0f + 0.5f);
		want = (u16)(large << 8 | (rumble_strength >= 0.75f));
	}
	for (i = 0; i < MAX_PORT_NUM; i++) {
		port_state *p = &ports[i];
		padActParam act;

		if (!p->connected || !p->act_ok || p->act_sent == want)
			continue;
		memset(&act, 0, sizeof(act));
		act.large_motor = (u8)(want >> 8);
		act.small_motor = (u8)(want & 1);
		if (ioPadSetActDirect(i, &act) == 0) {
			p->act_sent = want;
			p->act_fails = 0;
		} else if (++p->act_fails >= RUMBLE_MAX_FAILS) {
			p->act_ok = 0;
		}
	}
}

void input_update(int blocked)
{
	padInfo info;
	u32 raw = 0, prev = held;
	u64 now = (u64)sysGetSystemTime();
	float dt = (now - prev_us) / 1e6f;
	int i, sx_best = 128;

	prev_us = now;
	if (dt > 0.1f)
		dt = 0.1f;
	if (pad_ok && ioPadGetInfo(&info) == 0) {
		int n = 0;

		if (info.info & PAD_INTERCEPTED)
			blocked = 1;
		for (i = 0; i < MAX_PORT_NUM; i++) {
			padData d;

			if (!(info.status[i] & PAD_CONNECTED)) {
				memset(&ports[i], 0, sizeof(ports[i]));
				continue;
			}
			if (!ports[i].connected)
				port_connected(i);
			n++;
			if (ioPadGetData(i, &d) == 0 && d.len > 0)
				read_port(&ports[i], &d);
		}
		pad_count = n;
	}
	for (i = 0; i < MAX_PORT_NUM; i++) {
		raw |= port_bits(&ports[i]);
		if (ports[i].connected && ports[i].stick_ok) {
			int d = ports[i].ax - 128, db = sx_best - 128;
			if ((d < 0 ? -d : d) > (db < 0 ? -db : db))
				sx_best = ports[i].ax;
		}
	}

	/* Vibration */
	if (rumble_strength > 0.0f) {
		rumble_left -= dt;
		if (rumble_left <= 0.0f || blocked)
			rumble_strength = rumble_left = 0.0f;
	}
	rumble_blocked = blocked;
	if (pad_ok)
		rumble_apply();

	if (blocked) {
		held = pressed = repeat = 0;
		stick_x = 0.0f;
		grace = GRACE_FRAMES;
		return;
	}
	if (grace > 0) {
		grace--;
		suppress |= raw;
	} else {
		suppress &= raw;
	}
	held = raw & ~suppress;
	pressed = held & ~prev;

	/* Wiederholung fuer Menues: nur Richtungen */
	repeat = pressed;
	if (held & (IN_LEFT | IN_RIGHT | IN_UP | IN_DOWN)) {
		if (pressed & (IN_LEFT | IN_RIGHT | IN_UP | IN_DOWN)) {
			rep_timer = REPEAT_FIRST;
		} else {
			rep_timer -= dt;
			if (rep_timer <= 0.0f) {
				rep_timer += REPEAT_NEXT;
				repeat |= held & (IN_LEFT | IN_RIGHT | IN_UP | IN_DOWN);
			}
		}
	}

	{
		int d = sx_best - 128;
		if (d > STICK_DEAD)
			stick_x = (d - STICK_DEAD) / (127.0f - STICK_DEAD);
		else if (d < -STICK_DEAD)
			stick_x = (d + STICK_DEAD) / (128.0f - STICK_DEAD);
		else
			stick_x = 0.0f;
		if (stick_x > 1.0f) stick_x = 1.0f;
		if (stick_x < -1.0f) stick_x = -1.0f;
		if (suppress & (IN_LEFT | IN_RIGHT))
			stick_x = 0.0f;
	}
}

u32 input_held(void) { return held; }
u32 input_pressed(void) { return pressed; }
u32 input_repeat(void) { return repeat; }
float input_stick_x(void) { return stick_x; }
int input_pad_count(void) { return pad_count; }

void input_rumble(float strength, float seconds)
{
	if (!pad_ok || !rumble_on || rumble_blocked || !(strength > 0.0f) || !(seconds > 0.0f))
		return;
	if (strength > 1.0f)
		strength = 1.0f;
	if (seconds > 2.0f)
		seconds = 2.0f;
	if (strength < rumble_strength && rumble_left > 0.1f)
		return;
	rumble_strength = strength;
	rumble_left = seconds;
	rumble_apply();
}

void input_rumble_enable(int on)
{
	rumble_on = on != 0;
	if (!rumble_on) {
		rumble_strength = rumble_left = 0.0f;
		rumble_apply();
	}
}
