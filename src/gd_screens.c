/* What the player sees of it: Online Play over the title, the lobby before the game begins, and a word while it waits for somebody */
#include <xtl.h>
#include "gd.h"
#include "gd_draw.h"

#define gameMode (*(int *)0xBD4D60)
#define gameClear ((void (__stdcall *)(DWORD, void *, DWORD, DWORD, float, DWORD))0xC3B50)
#define gameSwap ((DWORD (__stdcall *)(DWORD))0xC26A0)
#define gameKick ((void (__fastcall *)(void *))0xC5FC0)
#define gameDevice (*(void **)0xD0170)
#define ROW 8
#define KEYS 32
#define LETTERS 12                          /* of a code, without its dashes */
#define X 110
#define Y 88
#define W 420
#define H 304

enum { CLOSED, MENU, CODE };
static const char keys[KEYS + 1] = "23456789ABCDEFGHJKLMNPQRSTUVWXYZ";
static struct {
	int open, choice, count, key;
	char code[LETTERS + 1];
	int pressed, reads, held, since, quiet, other;
} screen = { 0 };
static gd_sheet panel = { 0 }, slip = { 0 };
int gd_title = 0;                           /* the title or its menu is there */

static unsigned int mix(unsigned int h, const void *data, int size)
{
	const unsigned char *p = (const unsigned char *)data;

	while (size--)
		h = (h ^ *p++) * 16777619u;
	return h | 1;
}

/* new presses, and those held in a direction again and again */
static int fresh(int now)
{
	int time = GetTickCount(), result = now & ~screen.held;

	if (now != screen.held)
		screen.since = time + 350;
	else if (now & 15 && time - screen.since > 0) {
		result = now & 15;
		screen.since = time + 90;
	}
	screen.held = now;
	return result;
}

static const char *trouble(void)
{
	switch (gd_room.error) {
	case NP_ERROR_BAD_CODE: case NP_ERROR_GONE: return "No room with that code. Check it with your friend.";
	case NP_ERROR_FULL: return "That room is full.";
	case NP_ERROR_VERSION: case NP_ERROR_BUILD: return "Your friend has another version of Gauntlet DX.";
	case NP_ERROR_TITLE: return "That code belongs to another game.";
	case NP_ERROR_BUSY: return "The server is busy. Try again in a minute.";
	case 1000 + ONLINE_NET_NO_CABLE: return "No network cable.";
	case 1000 + ONLINE_NET_NO_ADDRESS: return "Your router did not give an address.";
	case 1000 + ONLINE_NET_NO_NAME: case NP_ERROR_NO_SERVER: return "The server does not answer. Is the console online?";
	case 2000: return "Not enough memory.";
	}
	return "Could not connect.";
}

/* ---- over the title ---- */

void gd_titlePad(gd_pad *p)
{
	int now = gd_buttons(p);

	screen.pressed |= now;
	screen.reads++;
	if (screen.open || screen.quiet)
		memset(p, 0, sizeof(*p));
}

static void open(int which)
{
	screen.open = which;
	screen.quiet = 1;
	screen.held = 0;
}

static void menuInput(int b)
{
	if (b & NO)
		open(CLOSED);
	else if (b & (UP | DOWN))
		screen.choice = !screen.choice;
	else if (b & (YES | GO)) {
		if (screen.choice)
			open(CODE);
		else
			gd_again(GD_HOST, NULL);
	}
}

static void codeInput(int b)
{
	if (b & NO) {
		if (screen.count)
			screen.code[--screen.count] = 0;
		else
			open(MENU);
		return;
	}
	if (b & LEFT) screen.key = screen.key & ~(ROW - 1) | (screen.key + ROW - 1) % ROW;
	if (b & RIGHT) screen.key = screen.key & ~(ROW - 1) | (screen.key + 1) % ROW;
	if (b & UP) screen.key = (screen.key + KEYS - ROW) % KEYS;
	if (b & DOWN) screen.key = (screen.key + ROW) % KEYS;
	if (b & YES && screen.count < LETTERS) {
		screen.code[screen.count++] = keys[screen.key];
		screen.code[screen.count] = 0;
	}
	if (b & GO && screen.count == LETTERS)
		gd_again(GD_JOIN, screen.code);
}

static void choice(int y, int on, const char *name, const char *about)
{
	unsigned int under = on ? 0xFFF8E8C0 : 0xFF2C100A;

	gd_box(X + 30, y, W - 60, 60, under);
	gd_draw(1, X + 46, y + 4, name, on ? 0xFF401008 : WHITE, under);
	gd_draw(0, X + 46, y + 35, about, on ? 0xFF804020 : PALE, under);
}

static void drawMenu(void)
{
	gd_panel(X, Y, W, H);
	gd_middle(1, X, W, Y + 12, "ONLINE PLAY", YELLOW, TOP);
	gd_middle(0, X, W, Y + 42, "Up to four heroes, on up to four Xboxes", PALE, TOP);
	choice(Y + 84, !screen.choice, "Host a Game", "You get a code to give to your friends");
	choice(Y + 160, screen.choice, "Join a Game", "Type the code of a friend's game");
	gd_middle(0, X, W, Y + 274, "A  Choose      B  Back", PALE, BOTTOM);
}

static void drawCode(void)
{
	char s[2] = { 0, 0 };
	int i, x, y, on;

	gd_panel(X, Y, W, H);
	gd_middle(1, X, W, Y + 12, "JOIN A GAME", YELLOW, TOP);
	gd_middle(0, X, W, Y + 42, "Type the code that your friend's screen shows", PALE, TOP);
	for (i = 0; i < LETTERS; i++) {
		x = X + 24 + i * 28 + i / 4 * 22;
		on = i == screen.count;
		gd_box(x, Y + 72, 25, 32, on ? 0xFFF0C060 : 0xFF906030);
		gd_box(x + 1, Y + 73, 23, 30, 0xFF1C0806);
		s[0] = i < screen.count ? screen.code[i] : 0;
		gd_middle(1, x, 25, Y + 75, s, WHITE, 0xFF1C0806);
		if (i % 4 == 3 && i < 11)
			gd_box(x + 31, Y + 87, 12, 2, PALE);
	}
	for (i = 0; i < KEYS; i++) {
		x = X + 50 + i % ROW * 41;
		y = Y + 118 + i / ROW * 32;
		on = i == screen.key;
		gd_box(x, y, 34, 28, on ? 0xFFF8E8C0 : 0xFF2C100A);
		s[0] = keys[i];
		gd_middle(1, x, 34, y + 1, s, on ? 0xFF401008 : PALE, on ? 0xFFF8E8C0 : 0xFF2C100A);
	}
	gd_middle(0, X, W, Y + 274, screen.count == LETTERS ? "START  Join      B  Delete" : screen.count ? "A  Type      B  Delete" : "A  Type      B  Back", PALE, BOTTOM);
}

static void titleStep(void)
{
	int now = screen.pressed, b;

	gd_title = gameMode == 0x4002;
	if (!screen.reads)
		return;
	screen.reads = screen.pressed = 0;
	if (screen.quiet) {
		if (!now)
			screen.quiet = 0;
		return;
	}
	if (!screen.open) {
		if (now & OTHER && !screen.other && gd_title)
			open(MENU);
		screen.other = now & OTHER;
		return;
	}
	b = fresh(now);
	if (b && screen.open == MENU)
		menuInput(b);
	else if (b)
		codeInput(b);
}

void gd_picture(void)
{
	unsigned int h;

	if (gd.on)
		return;
	titleStep();
	if (screen.open && gd_ready(&panel, H)) {
		h = mix(2166136261u, &screen.open, 16);
		h = mix(h, screen.code, sizeof(screen.code));
		if (panel.drawn != h) {
			panel.drawn = h;
			gd_paint(&panel, X, Y);
			if (screen.open == MENU)
				drawMenu();
			else
				drawCode();
			gd_painted();
		}
		gd_show(&panel, X, Y, W, H, 0);
	} else if (!screen.open)
		gd_rest(&panel);
	if (gd_title && !screen.open && gd_ready(&slip, 26)) {
		if (!slip.drawn) {
			slip.drawn = 1;
			gd_paint(&slip, 0, 0);
			gd_box(0, 0, 150, 26, 0xFFD09840);
			gd_box(1, 1, 148, 24, BOTTOM);
			gd_middle(0, 0, 150, 4, "X  Online Play", WHITE, BOTTOM);
			gd_painted();
		}
		gd_show(&slip, 245, 440, 150, 26, 0);
	} else
		gd_rest(&slip);
}

/* ---- the lobby ---- */

char *gd_number(char *s, int n)
{
	char *p = s, *q, c;

	do
		*p++ = '0' + n % 10;
	while ((n /= 10) > 0);
	*p = 0;
	for (q = s; q < --p; q++) {
		c = *q;
		*q = *p;
		*p = c;
	}
	return s;
}

static void drawLobby(void)
{
	char s[64];
	int i, y, n = 0, players = 0;

	gd_panel(X, Y, W, H);
	if (gd_room.state == GD_FAILED) {
		gd_middle(1, X, W, Y + 12, "ONLINE PLAY", YELLOW, TOP);
		gd_middle(0, X, W, Y + 130, trouble(), RED, UNDER);
		gd_middle(0, X, W, Y + 274, "B  Back", PALE, BOTTOM);
		return;
	}
	if (gd_room.state != GD_INSIDE) {
		gd_middle(1, X, W, Y + 12, "ONLINE PLAY", YELLOW, TOP);
		gd_middle(1, X, W, Y + 126, "Connecting...", WHITE, UNDER);
		gd_middle(0, X, W, Y + 274, "B  Stop", PALE, BOTTOM);
		return;
	}
	gd_middle(0, X, W, Y + 10, gd_room.slot ? "You are in the game" : "Give this code to your friends", PALE, TOP);
	gd_middle(1, X, W, Y + 34, gd_room.code, YELLOW, TOP);
	for (i = 0; i < GD_CONSOLES; i++)
		if (gd_all.c[i].here) {
			y = Y + 74 + n++ * 44;
			players += gd_all.c[i].seats;
			gd_box(X + 20, y, W - 40, 38, 0xFF2C100A);
			gd_draw(1, X + 32, y + 6, gd_all.c[i].name[0] ? gd_all.c[i].name : i ? "A friend" : "The host", i == gd_room.slot ? YELLOW : WHITE, 0xFF2C100A);
			if (gd_all.c[i].seats > 1) {
				strcpy(s, "2 players");
				s[0] = '0' + gd_all.c[i].seats;
				gd_draw(0, X + 230, y + 11, s, PALE, 0xFF2C100A);
			}
			if (i == gd_room.slot)
				strcpy(s, "this Xbox");
			else
				strcat(gd_number(s, gd_all.c[i].rtt), " ms");
			gd_draw(0, X + W - 32 - gd_width(0, s), y + 11, s, PALE, 0xFF2C100A);
		}
	if (players > GD_PLAYERS)
		gd_middle(0, X, W, Y + 254, "Four can play: the last ones have to watch the others", RED, BOTTOM);
	if (gd_room.slot)
		gd_middle(0, X, W, Y + 274, "The host begins      B  Leave", PALE, BOTTOM);
	else
		gd_middle(0, X, W, Y + 274, n > 1 ? "START  Begin      B  Leave" : "Waiting for friends...      B  Leave", n > 1 ? WHITE : PALE, BOTTOM);
}

void gd_lobby(void)
{
	gd_pad pads[GD_PLAYERS];
	int i, b, now, mask, seats, frames;
	unsigned int h;

	static gd_file mine[GD_FILES] = { 0 };

	gd_savesRead(mine);
	gd_roomInit();
	screen.quiet = 1;
	for (;;) {
		mask = gd_localPads(pads);
		for (now = seats = i = 0; i < GD_PLAYERS; i++)
			if (mask & 1 << i) {
				now |= gd_buttons(&pads[i]);
				seats++;
			}
		if (screen.quiet) {
			b = 0;
			screen.quiet = now != 0;
		} else
			b = fresh(now);
		if (b & NO)
			gd_again(GD_NORMAL, NULL);
		gd_lock();
		if (gd_room.state == GD_INSIDE) {
			memcpy(gd_files[gd_room.slot], mine, sizeof(mine));
			gd_seats(max(seats, 1));
#ifdef GD_TEST
			for (now = i = 0; i < GD_CONSOLES; i++)
				now += gd_all.c[i].here;
			if (gd_test.begin && now >= gd_test.begin)
				b |= GO;
#endif
			if (b & GO)
				gd_begin();
		}
		h = mix(mix(2166136261u, (void *)&gd_room.state, 8), gd_all.c, sizeof(gd_all.c));
		if (gd_ready(&panel, H) && panel.drawn != h) {
			panel.drawn = h;
			gd_paint(&panel, X, Y);
			drawLobby();
			gd_painted();
		}
		i = gd_all.begun;
		gd_unlock();
		gameClear(0, NULL, 0xF3, 0xFF100404, 1.0f, 0);
		if (panel.memory)
			gd_show(&panel, X, Y, W, H, 0);
		gameSwap(0);
		if (i)
			break;
		Sleep(10);
	}
	for (frames = 0; frames < 3; frames++) {            /* nothing of it is left */
		gameClear(0, NULL, 0xF3, 0, 1.0f, 0);
		gameSwap(0);
	}
	while (panel.memory)
		gd_rest(&panel);
}

void gd_stall(int ms)
{
}
