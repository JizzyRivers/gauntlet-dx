/* Lockstep for up to four consoles. Everybody tells everybody what is pressed there; step n of the game runs when the controllers of all consoles are known
for it. What is pressed counts `delay` steps later, on all of them: the time it has to reach the others.

Messages (numbers little-endian):
 H  seats, name[20], my 8 files                                   who I am; reliable, in the lobby
 S  player, part, ok, a part of its save                          a hero was loaded (gd_saves.c); reliable
 G  console, pad for each of the 4 seats                          the host: begin; reliable
 I  first step (4), have yours below (4), step and sum of my memory (4, 4), pads, steps, then 6 bytes for each pad of each step
 X  console, have its below (4), steps, pads, its last steps      somebody is gone, this is what I still got from it; reliable
 O                                                                you were away for too long, we play on without you; reliable
A console that is gone ends for all others after the same step: the last that anybody still had. */
#include <xtl.h>
#include "gd.h"

#define RING 128
#define PAD 6
#define TAIL 40
#define LEAVING 64                          /* steps */
#define gamePlayerOut ((void (__cdecl *)(int))0x6A190)
#define HELLO (2 + GD_NAME + sizeof(gd_file) * GD_FILES)
#define SUM_FROM 0xB89000
#define SUM_TO 0xBED380
#define SUM_PART 0x2000
/* what the sound does is not the same everywhere, and nothing else depends on it: which music comes next, its own variables, what it has counted */
static const unsigned int notSummed[][2] = { { 0xBD4884, 0xBD4888 }, { 0xBD4AD0, 0xBD4AD4 }, { 0xBDF2C0, 0xBDFBA0 }, { 0xBED370, 0xBED378 }, { SUM_TO, SUM_TO } };

gd_party gd_all = { 0, 0, 0, 3 };
static unsigned char inputs[GD_CONSOLES][RING][GD_PLAYERS * PAD] = { 0 };
static struct { int step; unsigned int sum; } ours[RING] = { 0 }, theirs[GD_CONSOLES] = { 0 };
static struct { int due, has, left; } gone[GD_CONSOLES][GD_CONSOLES] = { 0 };    /* [who is gone][who said so] */
static int lastSent = 0, summed = -1;

static void put(unsigned char *b, int v) { memcpy(b, &v, 4); }
static int get(const unsigned char *b) { int v; memcpy(&v, b, 4); return v; }

static void pack(unsigned char *b, const gd_pad *p)
{
	int i;

	b[0] = (unsigned char)p->buttons;
	for (b[1] = 0, i = 0; i < 8; i++)
		b[1] |= (p->analog[i] > 40) << i;
	b[2] = (unsigned char)(p->lx >> 8);
	b[3] = (unsigned char)(p->ly >> 8);
	b[4] = (unsigned char)(p->rx >> 8);
	b[5] = (unsigned char)(p->ry >> 8);
}

static void unpack(gd_pad *p, const unsigned char *b)
{
	int i;

	p->buttons = b[0];
	for (i = 0; i < 8; i++)
		p->analog[i] = b[1] >> i & 1 ? 255 : 0;
	p->lx = (signed char)b[2] * 256;
	p->ly = (signed char)b[3] * 256;
	p->rx = (signed char)b[4] * 256;
	p->ry = (signed char)b[5] * 256;
}

/* ---- the lobby ---- */

static void hello(int slot)
{
	unsigned char m[HELLO];

	m[0] = 'H';
	m[1] = (unsigned char)gd_all.c[gd_room.slot].seats;
	memcpy(m + 2, gd_all.c[gd_room.slot].name, GD_NAME);
	memcpy(m + 2 + GD_NAME, gd_files[gd_room.slot], sizeof(gd_files[0]));
	online_np_send(&gd_netplay, slot, 1, m, sizeof(m));
}

void gd_peerJoined(int slot)
{
	if (gd_all.begun)                                   /* too late */
		return;
	memset(&gd_all.c[slot], 0, sizeof(gd_all.c[slot]));
	hello(slot);
}

void gd_seats(int seats)
{
	int i;

	gd_all.c[gd_room.slot].here = 1;
	if (gd_all.begun || gd_all.c[gd_room.slot].seats == seats && !strcmp(gd_all.c[gd_room.slot].name, gd_social.name))
		return;
	strcpy(gd_all.c[gd_room.slot].name, gd_social.name);
	gd_all.c[gd_room.slot].seats = seats;
	for (i = 0; i < GD_CONSOLES; i++)
		if (i != gd_room.slot && gd_all.c[i].here)
			hello(i);
}

static void begin(const unsigned char *m)
{
	int i, j, n;

	for (i = 0; i < GD_PLAYERS; i++) {
		gd_all.seat[i].console = (signed char)m[i * 2];
		gd_all.seat[i].pad = (signed char)m[i * 2 + 1];
	}
	for (i = 0; i < GD_CONSOLES; i++) {                 /* the host's word counts, whatever was said in the meantime. Who has no seat is not waited for */
		for (n = j = 0; j < GD_PLAYERS; j++)
			n += gd_all.seat[j].console == i;
		gd_all.c[i].here = n > 0;
		gd_all.c[i].seats = n;
	}
	gd_all.me = gd_room.slot;
	gd_all.begun = 1;
}

int gd_begin(void)
{
	unsigned char m[1 + GD_PLAYERS * 2];
	int i, j, n = 0, others = 0;

	if (gd_all.begun || gd_room.slot || gd_room.state != GD_INSIDE)
		return 0;
	m[0] = 'G';
	memset(m + 1, 0xFF, sizeof(m) - 1);
	for (i = 0; i < GD_CONSOLES; i++)
		if (gd_all.c[i].here)
			for (others += i > 0, j = 0; j < gd_all.c[i].seats && n < GD_PLAYERS; j++, n++) {
				m[1 + n * 2] = (unsigned char)i;
				m[2 + n * 2] = (unsigned char)j;
			}
	if (!others)
		return 0;
	for (i = 1; i < GD_CONSOLES; i++)
		if (gd_all.c[i].here)
			online_np_send(&gd_netplay, i, 1, m, sizeof(m));
	begin(m + 1);
	return 1;
}

/* ---- who is gone ---- */

static void sayGone(int who)
{
	unsigned char m[8 + TAIL * GD_PLAYERS * PAD];
	gd_console *c = &gd_all.c[who];
	int i, k, n = min(c->heard, TAIL), size = c->seats * PAD;

	m[0] = 'X';
	m[1] = (unsigned char)who;
	put(m + 2, c->heard);
	m[6] = (unsigned char)n;
	m[7] = (unsigned char)c->seats;
	for (i = 0; i < n; i++)
		memcpy(m + 8 + i * size, inputs[who][(c->heard - n + i) % RING], size);
	for (k = 0; k < GD_CONSOLES; k++)
		if (gone[who][k].due && online_np_send(&gd_netplay, k, 1, m, 8 + n * size))
			gone[who][k].due = 0;
}

void gd_peerLeft(int slot)
{
	int k;

	if (!gd_all.begun) {
		gd_all.c[slot].here = 0;
		return;
	}
	if (!gd_all.c[slot].here || gd_all.c[slot].gone)
		return;
	gd_all.c[slot].gone = 1;
	for (k = 0; k < GD_CONSOLES; k++)
		if (k != gd_all.me && k != slot && gd_all.c[k].here && !gd_all.c[k].gone)
			gone[slot][k].due = 1;
	sayGone(slot);
}

/* this console was away for so long that the others play on without it: it does so without them. Nobody is told, they are a game of their own */
static void alone(void)
{
	int i, k;

	for (i = 0; i < GD_CONSOLES; i++)
		if (i != gd_all.me && gd_all.c[i].here) {
			gd_all.c[i].gone = 1;
			for (k = 0; k < GD_CONSOLES; k++) {
				gone[i][k].due = 0;
				gone[i][k].has = 1;
			}
		}
	gd_all.alone = 1;
}

/* nothing more can come of it: all that are left have said what they had */
static int settled(int who)
{
	int k;

	for (k = 0; k < GD_CONSOLES; k++)
		if (k != gd_all.me && k != who && gd_all.c[k].here && !gd_all.c[k].gone && !gone[who][k].has)
			return 0;
	return 1;
}

/* ---- the steps ---- */

static void tell(int slot)
{
	unsigned char m[19 + 64 * GD_PLAYERS * PAD];
	gd_console *c = &gd_all.c[slot];
	int from = c->acked, n = min(gd_all.given - from, 1000 / (gd_all.c[gd_all.me].seats * PAD)), size = gd_all.c[gd_all.me].seats * PAD, i;

	n = min(n, 40);
	m[0] = 'I';
	put(m + 1, from);
	put(m + 5, c->heard);
	i = max(summed, 0);
	put(m + 9, summed);
	put(m + 13, ours[i % RING].sum);
	m[17] = (unsigned char)gd_all.c[gd_all.me].seats;
	m[18] = (unsigned char)n;
	for (i = 0; i < n; i++)
		memcpy(m + 19 + i * size, inputs[gd_all.me][(from + i) % RING], size);
	online_np_send(&gd_netplay, slot, 0, m, 19 + n * size);
	gd_all.sent++;
}

static void tellAll(void)
{
	int i;

	for (i = 0; i < GD_CONSOLES; i++)
		if (i != gd_all.me && gd_all.c[i].here && !gd_all.c[i].gone)
			tell(i);
	lastSent = GetTickCount();
}

static void compare(int slot)
{
	int step = theirs[slot].step;

	if (step <= 0 || step > summed || summed - step >= RING || ours[step % RING].step != step)
		return;
	if (ours[step % RING].sum != theirs[slot].sum && !gd_all.apart) {
		gd_all.apart = step;
		gd_all.apartAt = SUM_FROM + step % ((SUM_TO - SUM_FROM + SUM_PART - 1) / SUM_PART) * SUM_PART;
		gd_all.apartWith = slot;
	}
	theirs[slot].step = 0;
}

static void take(int slot, int from, int n, int seats, const unsigned char *b)
{
	gd_console *c = &gd_all.c[slot];
	int i, size = seats * PAD;

	for (i = 0; i < n; i++)
		if (from + i == c->heard && c->heard < gd.step + RING / 2) {
			memcpy(inputs[slot][c->heard % RING], b + i * size, size);
			c->heard++;
		}
}

void gd_peerSaid(int slot, const unsigned char *m, int size)
{
	static int told[GD_CONSOLES] = { 0 };
	unsigned char out[2];
	gd_console *c = &gd_all.c[slot];
	int n;

	if (gd_all.begun && c->here && c->gone) {           /* it does not know that we went on without it */
		if (m[0] == 'I' && (int)GetTickCount() - told[slot] > 1000) {
			told[slot] = GetTickCount();
			out[0] = 'O';
			out[1] = 0;
			online_np_send(&gd_netplay, slot, 1, out, 2);
		}
		return;
	}
	if (size == 2 && m[0] == 'O' && gd_all.begun) {
		alone();
		return;
	}
	if (size == HELLO && m[0] == 'H' && !gd_all.begun) {
		c->here = 1;
		c->seats = min(max(m[1], 1), GD_PLAYERS);
		memcpy(c->name, m + 2, GD_NAME - 1);
		memcpy(gd_files[slot], m + 2 + GD_NAME, sizeof(gd_files[0]));
	} else if (size > 4 && m[0] == 'S' && gd_all.begun)
		gd_saveSaid(slot, m, size);
	else if (size == 1 + GD_PLAYERS * 2 && m[0] == 'G' && !slot && !gd_all.begun)
		begin(m + 1);
	else if (size >= 19 && m[0] == 'I' && c->here && !c->gone && m[17] == c->seats && size == 19 + m[18] * m[17] * PAD) {
		gd_all.received++;
		if (get(m + 5) > c->acked && get(m + 5) <= gd_all.given)
			c->acked = get(m + 5);
		if (get(m + 9) > theirs[slot].step && (!theirs[slot].step || theirs[slot].step < summed)) {
			theirs[slot].step = get(m + 9);
			theirs[slot].sum = get(m + 13);
			compare(slot);
		}
		take(slot, get(m + 1), m[18], m[17], m + 19);
	} else if (size >= 8 && m[0] == 'X' && m[1] < GD_CONSOLES && gd_all.begun && size == 8 + m[6] * m[7] * PAD) {
		n = m[1];
		if (n == gd_all.me || !gd_all.c[n].here || m[7] != gd_all.c[n].seats)
			return;
		gd_peerLeft(n);
		take(n, get(m + 2) - m[6], m[6], m[7], m + 8);
		gone[n][slot].has = 1;
	}
}

void gd_lockTurn(void)
{
	int i, worst = 0;

	for (i = 0; i < GD_CONSOLES; i++) {
		if (i == gd_room.slot || !gd_all.c[i].here || gd_all.c[i].gone)
			continue;
		gd_all.c[i].rtt = online_np_rtt(&gd_netplay, i);
		gd_all.c[i].direct = online_np_is_direct(&gd_netplay, i);
		worst = max(worst, gd_all.c[i].rtt);
	}
	if (!gd_all.begun)
		return;
	if (gd.step % 64 == 0)
		gd_all.delay = min(max((worst / 2 + 20 + GD_FRAME - 1) / GD_FRAME + 1, 2), 14);
	for (i = 0; i < GD_CONSOLES; i++)
		if (gd_all.c[i].gone)
			sayGone(i);
	if (GetTickCount() - lastSent >= 25)                /* something may have been lost */
		tellAll();
}

/* A monster's four targets (0x24 bytes each, from +0x12C) are copied from the game's stack with the fourth number of
   their place never set: whatever an interrupt left there. Nothing reads it, but the sums would not be the same. */
static void tidy(void)
{
	int i, k;

	for (i = 0; i < 16; i++)
		for (k = 0; k < 4; k++)
			*(unsigned int *)(0xBDFD00 + i * 0xAE0 + 0x12C + k * 0x24 + 0x20) = 0;
}

/* a part of the game's memory each step, all of it in 51 */
static void sum(int step)
{
	unsigned int from = SUM_FROM + step % ((SUM_TO - SUM_FROM + SUM_PART - 1) / SUM_PART) * SUM_PART, to = min(from + SUM_PART, SUM_TO), end, s = 0;
	const unsigned int *p;
	int i;

	tidy();
	for (i = 0; from < to; i++) {
		end = min(to, notSummed[i][0]);
		for (p = (const unsigned int *)from; p < (const unsigned int *)end; p++)
			s = (s << 5 | s >> 27) + *p;
		if (end == to)
			break;
		from = max(from, notSummed[i][1]);
	}
	ours[step % RING].step = step;
	ours[step % RING].sum = s;
	summed = step;
}

static int ready(void)
{
	int i;

	for (i = 0; i < GD_CONSOLES; i++)
		if (i != gd_all.me && gd_all.c[i].here && gd_all.c[i].heard <= gd.step && !(gd_all.c[i].gone && settled(i)))
			return 0;
	return 1;
}

void gd_exchange(void)
{
	gd_pad pads[GD_PLAYERS];
	unsigned char mine[GD_PLAYERS * PAD];
	static int told = 0;
	int i, c, n, out = 0, mask = gd_localPads(pads), since = GetTickCount(), waited;

	gd_gamePads(pads, mask);
	for (i = c = 0; i < GD_PLAYERS; i++)                /* those that are plugged in, in their order */
		if (mask & 1 << i)
			pack(mine + c++ * PAD, &pads[i]);
	memset(mine + c * PAD, 0, sizeof(mine) - c * PAD);
	gd_lock();
	sum(gd.step);
	for (i = 0; i < GD_CONSOLES; i++)
		compare(i);
	for (; gd_all.given <= gd.step + gd_all.delay; gd_all.given++)
		memcpy(inputs[gd_all.me][gd_all.given % RING], mine, sizeof(mine));
	tellAll();
	while (!ready()) {
		gd_unlock();
		waited = GetTickCount() - since;
		gd_stall(waited);
		Sleep(1);
		gd_lock();
	}
	memset(gd.pads, 0, sizeof(gd.pads));
	gd.mask = 0;
	for (i = 0; i < GD_PLAYERS; i++) {
		c = gd_all.seat[i].console;
		if (c < 0)
			continue;
		gd.mask |= 1 << i;
		if (c != gd_all.me && gd_all.c[c].heard <= gd.step) {   /* gone: its hero closes what it has open, and goes too. The controller stays, or the game asks for it */
			n = gd.step - gd_all.c[c].heard;
			if (n < LEAVING && n % 8 < 3)
				gd.pads[i].analog[XINPUT_GAMEPAD_B] = 255;
			if (n == LEAVING)
				out |= 1 << i;
			continue;
		}
		unpack(&gd.pads[i], inputs[c][gd.step % RING] + gd_all.seat[i].pad * PAD);
	}
	gd_unlock();
	for (i = 0; i < GD_PLAYERS; i++)
		if (out & 1 << i && *(int *)(0xBB4F60 + i * 0x6140 + 0xE8))
			gamePlayerOut(i);
	if (gd_all.alone == 1) {
		gd_all.alone = 2;
		gd_note("The connection was gone for too long", "The others play on without you");
	}
	if (gd_all.apart && !told) {
		told = 1;
		gd_note("The games are no longer the same", "Save your heroes, then host a new game");
	}
	waited = GetTickCount() - since;
	gd_all.waited += waited;
	gd_all.longest = max(gd_all.longest, waited);
}
