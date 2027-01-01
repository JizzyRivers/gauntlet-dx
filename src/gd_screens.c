/* What the player sees of it: Online Play over the title, the lobby before the game begins, and a word while it waits for somebody */
#include <xtl.h>
#include "gd.h"
#include "gd_draw.h"

#define gameMode (*(int *)0xBD4D60)
#define titleTime (*(int *)0x133594)       /* until the title gives up, in 60ths of a second */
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

static const char keys[KEYS + 1] = "23456789ABCDEFGHJKLMNPQRSTUVWXYZ";
static struct {
	int open, choice, count, key;
	char code[LETTERS + 1];
	int pressed, reads, held, since, quiet, other;
	int back, list, heldBack, tap;          /* BACK in a game online: since when it is down; the list is shown; what the game gets */
} screen = { 0 };
static gd_sheet panel = { 0 }, slip = { 0 }, word = { 0 }, list = { 0 }, side = { 0 };

int gd_title(void) { return !gd.on && (gameMode == 0x8009 || gameMode == 0x8000); }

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
	case NP_ERROR_VERSION: case NP_ERROR_BUILD: return "Not the same: the build, or widescreen on or off.";
	case NP_ERROR_TITLE: return "That code belongs to another game.";
	case NP_ERROR_BUSY: return "The server is busy. Try again in a minute.";
	case 1000 + ONLINE_NET_NO_CABLE: return "No network cable.";
	case 1000 + ONLINE_NET_NO_ADDRESS: return "Your router did not give an address.";
	case 1000 + ONLINE_NET_NO_NAME: return "This Xbox has no internet.";
	case NP_ERROR_NO_SERVER: return "The server is down. Try again later.";
	case GD_LOST: return "The server went down. Try again later.";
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

void gd_open(int which)
{
	screen.open = which;
	screen.quiet = 1;                                   /* what opened or closed it is not for the next one */
	screen.held = 0;
}

int gd_opened(void) { return screen.open; }

/* Host, Join, and the newer build when there is one */
static void menuInput(int b)
{
	int n = 2 + (gd_updateNew[0] != 0);

	if (b & NO)
		gd_open(CLOSED);
	else if (b & (UP | DOWN))
		screen.choice = (screen.choice + (b & UP ? n - 1 : 1)) % n;
	else if (b & (YES | GO)) {
		if (screen.choice == 0)
			gd_again(GD_HOST, NULL);
		else if (screen.choice == 1)
			gd_open(CODE);
		else
			gd_updateOpen();
	}
}

static void codeInput(int b)
{
	if (b & NO) {
		if (screen.count)
			screen.code[--screen.count] = 0;
		else
			gd_open(MENU);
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

static void input(int b)
{
	switch (screen.open) {
	case MENU: menuInput(b); break;
	case CODE: codeInput(b); break;
	case LEAVE:
		if (b & YES)
			gd_again(GD_NORMAL, NULL);
		else if (b & NO)
			gd_open(CLOSED);
		break;
	case UPDATE: gd_updateInput(b); break;
	default: gd_friendsInput(b);
	}
}

/* now: what is pressed on all controllers of this console. 1: a page is open, it was for that */
static int page(int now)
{
	int b;

	if (screen.quiet) {
		if (!now)
			screen.quiet = 0;
		return 1;
	}
	if (!screen.open)
		return 0;
	b = fresh(now);
	if (b)
		input(b);
	return 1;
}

static void choice(int y, int on, const char *name, const char *about)
{
	unsigned int under = on ? BAR_ON : BAR;

	gd_box(X + 18, y, W - 36, 46, under);
	gd_draw(1, X + 34, y + 1, name, on ? BAR_ON_INK : WHITE);
	gd_draw(0, X + 34, y + 26, about, on ? BAR_ON_PALE : PALE);
}

static void drawMenu(void)
{
	char s[32];

	gd_panel(X, Y, W, H);
	gd_head(X, W, Y + 10, "ONLINE PLAY", YELLOW);
	gd_middle(0, X, W, Y + 38, "Up to four heroes, on up to four Xboxes", PALE);
	choice(Y + 76, screen.choice == 0, "Host a Game", "You get a code to give to your friends");
	choice(Y + 136, screen.choice == 1, "Join a Game", "Type the code of a friend's game");
	if (gd_updateNew[0]) {
		strcpy(s, "Build ");
		strcat(s, gd_updateNew);
		strcat(s, " is out");
		choice(Y + 196, screen.choice == 2, s, "To play together, all need the same build");
	}
	gd_middle(0, X, W, Y + 276, "A  Choose      B  Back", PALE);
}

static void drawLeave(void)
{
	gd_panel(X, Y, W, H);
	gd_head(X, W, Y + 12, "LEAVE THE GAME?", YELLOW);
	gd_middle(0, X, W, Y + 100, "What your hero has won since the last time", WHITE);
	gd_middle(0, X, W, Y + 122, "you saved in the tower is lost.", WHITE);
	gd_middle(0, X, W, Y + 160, "The others play on.", PALE);
	gd_middle(0, X, W, Y + 274, "A  Leave      B  Play on", PALE);
}

static void drawCode(void)
{
	char s[2] = { 0, 0 };
	int i, x, y, on;

	gd_panel(X, Y, W, H);
	gd_head(X, W, Y + 12, "JOIN A GAME", YELLOW);
	gd_middle(0, X, W, Y + 42, "Type the code that your friend's screen shows", PALE);
	for (i = 0; i < LETTERS; i++) {
		x = X + 24 + i * 28 + i / 4 * 22;
		on = i == screen.count;
		gd_box(x, Y + 72, 25, 32, on ? EDGE_ON : EDGE);
		gd_box(x + 1, Y + 73, 23, 30, FIELD);
		s[0] = i < screen.count ? screen.code[i] : 0;
		gd_middle(PLAIN, x, 25, Y + 76, s, WHITE);
		if (i % 4 == 3 && i < 11)
			gd_box(x + 31, Y + 87, 12, 2, PALE);
	}
	for (i = 0; i < KEYS; i++) {
		x = X + 50 + i % ROW * 41;
		y = Y + 118 + i / ROW * 32;
		on = i == screen.key;
		gd_box(x, y, 34, 28, on ? BAR_ON : BAR);
		s[0] = keys[i];
		gd_middle(PLAIN, x, 34, y + 2, s, on ? BAR_ON_INK : PALE);
	}
	gd_middle(0, X, W, Y + 274, screen.count == LETTERS ? "START  Join      B  Delete" : screen.count ? "A  Type      B  Delete" : "A  Type      B  Back", PALE);
}

/* the title's own menu, Start and Options, with ours in between. In a game online it is as it always was: all consoles go through it together */
typedef struct gd_entry {
	const char *name;
	int choice, dy;
	const char *more;
	unsigned int colour;
	int y, end, set, off;
} gd_entry;                                 /* the game's OPTMENU_ENTRY */
typedef struct gd_optmenu {
	int mode;
	float titleScale;
	const char *title;
	int x, y, w, h;
	gd_entry *entries;
	int more[5];
	float scale;
	int rest[19], count;                    /* (0x84) */
} gd_optmenu;
enum { START_IT = 11, OPTIONS = 12, PLAY_ONLINE = 100, SEE_FRIENDS };
static gd_entry entries[] = { { "Start", START_IT }, { "Online Play", PLAY_ONLINE }, { "Friends", SEE_FRIENDS }, { "Options", OPTIONS }, { NULL } };
#define titleMenu ((gd_optmenu *)0x121178)
#define titleMenuY (*(int *)0x118680)

static void ourEntries(void)
{
	if (gd.on || titleMenu->entries == entries)
		return;
	titleMenu->entries = entries;
	titleMenu->count = 4;
	titleMenu->scale = 0.85f;
	titleMenuY = 262;                       /* of 384 */
}

/* in place of the game's: draws a menu */
void __cdecl gd_menuShow(gd_optmenu *m)
{
	if (m == titleMenu && screen.open && screen.open != UPDATE)
		__asm {
			mov esi, m
			mov eax, 0x5F420
			call eax                        /* (hides what is left of it, takes it in esi) */
		}
	else
		((void (__cdecl *)(gd_optmenu *))0x5E830)(m);
}

/* what was chosen in it */
int __cdecl gd_menuChoice(gd_optmenu *m, int moves)
{
	int choice = ((int (__cdecl *)(gd_optmenu *, int))0x5F470)(m, moves);

	if (choice != PLAY_ONLINE && choice != SEE_FRIENDS)
		return choice;
	((void (__cdecl *)(void))0x84AF0)();    /* its sound */
	if (choice == PLAY_ONLINE)
		gd_open(MENU);
	else
		gd_friendsOpen();
	return 0;
}

static void titleStep(void)
{
	int now = screen.pressed;

	if (!screen.reads)
		return;
	screen.reads = screen.pressed = 0;
	if (page(now))
		return;
	if (now & OTHER && !screen.other && gd_title())
		gd_open(MENU);
	screen.other = now & OTHER;
}

/* the page that is open, into the picture */
static void pageShow(void)
{
	unsigned int h;

	if (!screen.open || screen.open == UPDATE) {
		gd_rest(&panel);
		return;
	}
	if (!gd_ready(&panel, H))
		return;
	h = mix(2166136261u, &screen.open, 16);
	h = mix(h, screen.code, sizeof(screen.code));
	h = mix(h, gd_updateNew, 8);
	h ^= gd_friendsShows() * 31 << 1;
	if (panel.drawn != h) {
		panel.drawn = h;
		gd_paint(&panel, X, Y);
		switch (screen.open) {
		case MENU: drawMenu(); break;
		case CODE: drawCode(); break;
		case LEAVE: drawLeave(); break;
		default: gd_friendsDraw();
		}
		gd_painted();
	}
	gd_show(&panel, X, Y, W, H, 0);
}

/* the newer build, from the right. It is drawn once, the chip moves it */
static int trail = 0;                       /* so many frames may still have some of it at their edges */

static void bladeShow(void)
{
	int out = gd_bladeOut();

	side.line = 352;
	if (out >= GD_BLADE_W)
		gd_rest(&side);
	else if (gd_ready(&side, 480)) {
		if (side.drawn != gd_updateShows() + 1) {
			side.drawn = gd_updateShows() + 1;
			gd_paint(&side, GD_BLADE_X, 0);
			gd_box(GD_BLADE_X, -24, GD_BLADE_W, 24, 0xFF000000);
			gd_updateDraw();
			gd_painted();
		}
		gd_showBlade(&side, out);
		trail = 3;
	} else if (screen.open == UPDATE)                       /* no memory: nobody is to answer what cannot be seen */
		gd_open(CLOSED);
}

/* a frame was shown, the next one is not begun */
void gd_pictureNext(void)
{
	if (trail > 0 && side.memory && side.drawn) {
		trail--;
		gd_blankBlade(&side);
	}
}

/* what comes in, for some seconds */
static void noteShow(void)
{
	int x = (640 - GD_NOTE_W) / 2, y = 30;

	if (!gd_noteShows())
		gd_rest(&word);
	else if (gd_ready(&word, GD_NOTE_H)) {
		if (word.drawn != (unsigned int)gd_noteShows()) {
			word.drawn = gd_noteShows();
			gd_paint(&word, x, y);
			gd_noteDraw(x, y);
			gd_painted();
		}
		gd_show(&word, x, y, GD_NOTE_W, GD_NOTE_H, 0);
	}
}

#define LX 130
#define LY 60
#define LW 380
#define LH 188

static const char *nameOf(int i)
{
	return gd_all.c[i].name[0] ? gd_all.c[i].name : i == gd_all.me ? "You" : i ? "A friend" : "The host";
}

static void drawList(void)
{
	char s[32];
	int i, k, y = LY + 40;

	gd_panel(LX, LY, LW, LH);
	gd_head(LX, LW, LY + 4, "PLAYERS", YELLOW);
	for (i = 0; i < GD_PLAYERS; i++) {
		k = gd_all.seat[i].console;
		if (k < 0)
			continue;
		gd_box(LX + 14, y, LW - 28, 27, BAR);
		s[0] = '1' + i;
		s[1] = 0;
		gd_draw(0, LX + 24, y + 5, s, PALE);
		gd_draw(0, LX + 46, y + 5, nameOf(k), gd_all.c[k].gone ? PALE : k == gd_all.me ? YELLOW : WHITE);
		if (gd_all.c[k].gone)
			strcpy(s, "gone");
		else if (k == gd_all.me)
			strcpy(s, "this Xbox");
		else {
			strcat(gd_number(s, gd_all.c[k].rtt), " ms");
			strcat(s, gd_all.c[k].direct ? "" : ", by server");
		}
		gd_draw(0, LX + LW - 24 - gd_width(0, s), y + 5, s, PALE);
		y += 30;
	}
	gd_middle(0, LX, LW, LY + LH - 26, "X  Friends      B  Leave the game", PALE);
}

static void listShow(void)
{
	static int listAt = 0;
	unsigned int h;
	int i;

	if (!screen.list || screen.open) {
		gd_rest(&list);
		return;
	}
	if (!gd_ready(&list, LH))
		return;
	h = mix(2166136261u, gd_all.seat, sizeof(gd_all.seat));
	for (i = 0; i < GD_CONSOLES; i++) {
		h = mix(h, &gd_all.c[i].gone, 4);
		h = mix(h, &gd_all.c[i].rtt, 8 + GD_NAME);
	}
	if (list.drawn != h && (int)GetTickCount() - listAt > 500 || !list.drawn) {
		listAt = GetTickCount();
		list.drawn = h;
		gd_paint(&list, LX, LY);
		drawList();
		gd_painted();
	}
	gd_show(&list, LX, LY, LW, LH, 0);
}

/* BACK in a game online: held down it shows who is here, and X and B then open our pages. A short press is the game's */
#define HOLD 300
void gd_gamePads(gd_pad pads[GD_PLAYERS], int mask)
{
	int i, now = 0, back = 0, time = GetTickCount();

	for (i = 0; i < GD_PLAYERS; i++)
		if (mask & 1 << i) {
			now |= gd_buttons(&pads[i]);
			back |= pads[i].buttons & XINPUT_GAMEPAD_BACK;
			pads[i].buttons &= ~XINPUT_GAMEPAD_BACK;
		}
	if (page(now)) {
		memset(pads, 0, sizeof(gd_pad) * GD_PLAYERS);
		screen.back = screen.list = 0;
		return;
	}
	if (back) {
		if (!screen.back)
			screen.back = time | 1;
		screen.list = time - screen.back >= HOLD;
		if (screen.list && now & OTHER)
			gd_friendsOpen();
		else if (screen.list && now & NO)
			gd_open(LEAVE);
		if (screen.list)                                    /* these are ours now */
			for (i = 0; i < GD_PLAYERS; i++)
				pads[i].analog[XINPUT_GAMEPAD_X] = pads[i].analog[XINPUT_GAMEPAD_B] = 0;
	} else {
		if (screen.back && !screen.list)
			screen.tap = 4;                                 /* steps: long enough for the game to see it */
		screen.back = screen.list = 0;
	}
	if (screen.tap > 0) {
		screen.tap--;
		pads[0].buttons |= XINPUT_GAMEPAD_BACK;
	}
}

/* the last thing before a frame is shown */
void gd_picture(void)
{
	if (!gd.on) {
		ourEntries();
		titleStep();
	}
	gd_roomInit();
	gd_socialStep();
	if (!gd.on)
		gd_updateStep();
	if (gd_saveFailed)
		gd_note("Your hero was not saved", "This Xbox could not write it to its hard disk");
	gd_saveFailed = 0;
	if (gd.on || screen.open)
		titleTime = 0x708;                                  /* no film of the game's while somebody types, or waits for the others */
	pageShow();
	bladeShow();
	noteShow();
	if (gd.on)
		listShow();
	if (!gd.on)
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
		gd_head(X, W, Y + 12, "ONLINE PLAY", YELLOW);
		gd_middle(0, X, W, Y + 130, trouble(), RED);
		gd_middle(0, X, W, Y + 274, "B  Back", PALE);
		return;
	}
	if (gd_room.state != GD_INSIDE) {
		gd_head(X, W, Y + 12, "ONLINE PLAY", YELLOW);
		gd_middle(1, X, W, Y + 126, "Connecting...", WHITE);
		gd_middle(0, X, W, Y + 274, "B  Stop", PALE);
		return;
	}
	gd_middle(0, X, W, Y + 10, gd_room.slot ? "You are in the game" : "Give this code to your friends", PALE);
	gd_middle(PLAIN, X, W, Y + 36, gd_room.code, YELLOW);
	for (i = 0; i < GD_CONSOLES; i++)
		if (gd_all.c[i].here) {
			y = Y + 74 + n++ * 44;
			players += gd_all.c[i].seats;
			gd_box(X + 20, y, W - 40, 38, BAR);
			gd_draw(1, X + 32, y + 6, nameOf(i), i == gd_room.slot ? YELLOW : WHITE);
			if (gd_all.c[i].seats > 1) {
				strcpy(s, "2 players");
				s[0] = '0' + gd_all.c[i].seats;
				gd_draw(0, X + 230, y + 11, s, PALE);
			}
			if (i == gd_room.slot)
				strcpy(s, "this Xbox");
			else
				strcat(gd_number(s, gd_all.c[i].rtt), " ms");
			gd_draw(0, X + W - 32 - gd_width(0, s), y + 11, s, PALE);
		}
	if (players > GD_PLAYERS)
		gd_middle(0, X, W, Y + 254, "Four can play: the last ones have to watch the others", RED);
	if (gd_room.slot)
		gd_middle(0, X, W, Y + 274, "The host begins      X  Friends      B  Leave", PALE);
	else
		gd_middle(0, X, W, Y + 274, n > 1 ? "START  Begin      X  Friends      B  Leave" : "X  Invite friends      B  Leave", n > 1 ? WHITE : PALE);
}

void gd_lobby(void)
{
	gd_pad pads[GD_PLAYERS];
	int i, b, now, mask, seats, frames;
	unsigned int h;
	static gd_file mine[GD_FILES] = { 0 };
	static gd_sheet lobby = { 0 };

	gd_savesRead(mine);
	gd_ownPictures(1);
	gd_roomInit();
	screen.quiet = 1;
	for (;;) {
		mask = gd_localPads(pads);
		for (now = seats = i = 0; i < GD_PLAYERS; i++)
			if (mask & 1 << i) {
				now |= gd_buttons(&pads[i]);
				seats++;
			}
		b = page(now) ? 0 : fresh(now);
		if (b & NO)
			gd_again(GD_NORMAL, NULL);
		if (b & OTHER && gd_room.state == GD_INSIDE)
			gd_friendsOpen();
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
		if (gd_ready(&lobby, H) && lobby.drawn != h) {
			lobby.drawn = h;
			gd_paint(&lobby, X, Y);
			drawLobby();
			gd_painted();
		}
		i = gd_all.begun;
		gd_unlock();
		gameClear(0, NULL, 0xF3, 0xFF100404, 1.0f, 0);
		if (lobby.memory && !screen.open)
			gd_show(&lobby, X, Y, W, H, 0);
		gd_socialStep();
		pageShow();
		noteShow();
		gameSwap(0);
		if (i)
			break;
		Sleep(10);
	}
	for (frames = 0; frames < 3; frames++) {            /* nothing of it is left */
		gameClear(0, NULL, 0xF3, 0, 1.0f, 0);
		gameSwap(0);
	}
	screen.open = CLOSED;
	gd_ownPictures(0);
	while (lobby.memory)
		gd_rest(&lobby);
}

/* the game stands still because somebody's controllers are not known yet: after a second say who it is, over the picture that is there */
void gd_stall(int ms)
{
	static int at = 0;
	gd_pad pads[GD_PLAYERS];
	int i, who = -1, mask, leave = ms >= 5000;

	if (leave)
		for (mask = gd_localPads(pads), i = 0; i < GD_PLAYERS; i++)
			if (mask & 1 << i && gd_buttons(&pads[i]) & OTHER)
				gd_again(GD_NORMAL, NULL);
	if (ms < 1000 || (int)GetTickCount() - at < 250 || !gd_ready(&slip, 60))
		return;
	at = GetTickCount();
	for (i = 0; i < GD_CONSOLES; i++)
		if (i != gd_all.me && gd_all.c[i].here && !gd_all.c[i].gone && gd_all.c[i].heard <= gd.step)
			who = i;
	if (slip.drawn != (unsigned int)(who + 100 + leave * 10)) {
		slip.drawn = who + 100 + leave * 10;
		gd_paint(&slip, 0, 0);
		gd_panel(0, 0, 300, 56);
		gd_middle(0, 0, 300, 9, leave ? "X  Leave.  Waiting for" : "Waiting for", PALE);
		gd_middle(0, 0, 300, 29, who < 0 ? "the others" : nameOf(who), YELLOW);
		gd_painted();
	}
	gd_show(&slip, 170, 30, 300, 56, 1);
	gameKick(gameDevice);
}
