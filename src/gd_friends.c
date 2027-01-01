/* Friends, messages, game nights, invites, what friends see, match results and achievements: the store's part (netplay's online_store.c and docs/SOCIAL.md there) in this game.
The talking is done on the room's thread; everything else here runs on the game's own, with the lock held where the two meet. Nothing of it is part
of what the consoles calculate alike */
#include <xtl.h>
#include "gd.h"
#include "gd_draw.h"
#include "online_store.h"

#define GAME "gauntlet"
#define ROWS 7                              /* that fit on the page */
#define MOST (SOCIAL_CALLS + SOCIAL_NOTES + SOCIAL_PLANS + SOCIAL_ASKS + SOCIAL_FRIENDS + MET + 1)
#define MET 3
#define SIGNS 38
#define SIGNS_ROW 10
#define TYPED 64                            /* of a message typed here: two lines */
#define KEYS 48
#define KEYS_ROW 12
#define READY 6
#define LINES 7                             /* of a message on its page */
#define NOTES 5
#define NOTE_MS 5000
#define FACES (ROWS + 5)                    /* pictures that are kept */
#define INK 0xFFFFFFFE                      /* white, on parchment too */

typedef struct string { unsigned short length, room; char *text; } string;
LONG __stdcall IoCreateSymbolicLink(string *, string *);
LONG __stdcall IoDeleteSymbolicLink(string *);

enum { ROW_INVITE, ROW_NOTE, ROW_PLAN, ROW_ASK, ROW_FRIEND, ROW_MET, ROW_ADD };
typedef struct row { int kind, online, open, face; unsigned int color; char name[SOCIAL_NAME], id[9], text[80]; } row;

gd_socialState gd_social = { 0 };
static char key[161] = "";                  /* link.txt's text, between reading it and using it */
static char version[12] = "";
static row rows[MOST];
static int count = 0, at = 0, moved = 0, top = 0, state = 0, down = 0, more = 0, sure = 0;
static char user[64] = "";
static social_face faces[FACES] = { 0 };
static struct { int face; unsigned int color; char title[32]; } own = { 0 };    /* what this player wears */
static char met[MET][SOCIAL_NAME] = { "" };
static struct { char head[48], text[96]; } notes[NOTES];
static int noteCount = 0;
static int noteSince = 0;
static int noteFace = 0;                    /* of the one that is shown: 1 it is somebody's who has a picture, 2 and it is here */
static char wish[SOCIAL_NAME] = "";          /* asked this friend to let us in */
static const char signs[SIGNS + 1] = "1234567890abcdefghijklmnopqrstuvwxyz-_";
static char typed[SOCIAL_NAME] = "";
static int sign = 0;
static const char keys[KEYS + 1] = "1234567890-'abcdefghijklmnopqrstuvwxyz.,?!:;()+/";
static const char *ready[READY] = { "Want to play some co-op?", "On my way!", "Give me 5 minutes", "Not now, maybe later", "Good game!", "Same time tomorrow?" };
static char message[TYPED + 1] = "", who[SOCIAL_NAME] = "";     /* what is typed, and for whom */
static social_note reading = { 0 };
static int letter = 0, choice = 0, from = FRIENDS;                 /* the page a message is written from */

/* ---- words ---- */

static void put(char *to, int size, const char *s)
{
	int n = strlen(to);

	while (*s && n < size - 1)
		to[n++] = *s++;
	to[n] = 0;
}

static void putNumber(char *to, int size, int n)
{
	char s[12], *p = s + 11;

	if (n < 0)
		n = 0;
	*p = 0;
	do
		*--p = (char)('0' + n % 10);
	while ((n /= 10) != 0);
	put(to, size, p);
}

static void note(const char *head, const char *a, const char *b)
{
	if (noteCount == NOTES) {               /* the one that is shown stays */
		memmove(&notes[1], &notes[2], sizeof(notes[0]) * (NOTES - 2));
		noteCount--;
	}
	notes[noteCount].head[0] = notes[noteCount].text[0] = 0;
	put(notes[noteCount].head, sizeof(notes[0].head), head);
	put(notes[noteCount].text, sizeof(notes[0].text), a);
	put(notes[noteCount].text, sizeof(notes[0].text), b);
	if (!noteCount++)
		noteSince = GetTickCount();
}

/* the store writes UTF-8, our letters are ASCII */
static void plain(char *to, int size, const char *s)
{
	const unsigned char *p = (const unsigned char *)s;
	int n = 0;

	while (*p && n < size - 1) {
		if (*p < 0x80) {
			to[n++] = *p < 32 ? ' ' : (char)*p;
			p++;
			continue;
		}
		to[n++] = p[0] == 0xE2 && p[1] == 0x80 && (p[2] == 0x98 || p[2] == 0x99) ? '\'' : p[0] == 0xE2 && p[1] == 0x80 && (p[2] == 0x93 || p[2] == 0x94) ? '-' : '?';
		for (p++; (*p & 0xC0) == 0x80; p++)
			;
	}
	to[n] = 0;
}

void gd_note(const char *head, const char *text) { note(head, text, ""); }

/* ---- the room's thread ---- */

/* before it takes the lock: the disk may have to start turning. Proteus wrote the file on E:, which a game does not have by itself */
void gd_socialFile(void)
{
	static char linkText[] = "\\??\\E:", deviceText[] = "\\Device\\Harddisk0\\Partition1\\";
	string link, device;
	static unsigned char names[LINK_NAMES_SIZE] = { 0 };
	link_account account;
	char got[161], name[GD_NAME];
	DWORD size = 0;
	HANDLE file;
	int made;

	if (gd_social.file != 1)
		return;
	link.text = linkText;
	link.length = sizeof(linkText) - 1;
	link.room = sizeof(linkText);
	device.text = deviceText;
	device.length = sizeof(deviceText) - 1;
	device.room = sizeof(deviceText);
	made = IoCreateSymbolicLink(&link, &device) >= 0;           /* (it may be there) */
	file = CreateFile(LINK_FILE, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
	if (file != INVALID_HANDLE_VALUE) {
		if (!ReadFile(file, got, sizeof(got) - 1, &size, NULL))
			size = 0;
		CloseHandle(file);
	}
	got[size] = 0;
	size = 0;
	file = CreateFile(LINK_NAMES, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
	if (file != INVALID_HANDLE_VALUE) {
		if (!ReadFile(file, names, sizeof(names), &size, NULL))
			size = 0;
		CloseHandle(file);
	}
	if (made)
		IoDeleteSymbolicLink(&link);
#ifdef GD_TEST
	if (gd_social.testKey[0])
		strcpy(got, gd_social.testKey);
#endif
	name[0] = 0;
	if (online_link_read(&account, got) || online_link_name(names, size, account.user, sizeof(account.user)))
		plain(name, sizeof(name), account.user);
	memset(&account, 0, sizeof(account));
	strcpy(gd_social.name, name);
	strcpy(key, got);
	memset(got, 0, sizeof(got));
	gd_social.file = 2;
}

/* with the lock held */
void gd_socialNet(void)
{
	int now = GetTickCount();

	if (!gd_social.wanted)
		return;
	if (!gd_social.asked) {                                     /* the name is wanted without the store too */
		gd_social.asked = 1;
		gd_social.file = 1;
		return;
	}
#ifdef GD_TEST
	if (!gd_social.testPort)                                    /* no test may talk to the real store */
		return;
#endif
	if (!online_store_running()) {
		if (gd_social.file == 2) {
			gd_social.file = 0;
			if (!version[0])
				putNumber(version, sizeof(version), gd_build);
#ifdef GD_TEST
			online_store_start(GAME, version, "", gd_social.testAddress, (uint16_t)gd_social.testPort, key);
#else
			online_store_start(GAME, version, NULL, NULL, 0, key);
#endif
			if (online_store_running()) {
				online_social_messages(&online_store);
				online_social_faces(&online_store, faces, FACES);
			}
			memset(key, 0, sizeof(key));
			gd_social.state = online_store.state;
			gd_social.tried = now;
		} else if (!gd_social.file && (gd_social.again || !gd_social.tried || gd_social.state != SOCIAL_NOT_LINKED && now - gd_social.tried > 15000)) {
			gd_social.again = 0;
			gd_social.file = 1;
		}
		return;
	}
	online_store_poll();
	gd_social.state = online_store.state;
	if (online_store.state == SOCIAL_NOT_LINKED || online_store.state == SOCIAL_REFUSED)
		online_store_stop();
}

/* friends are not to see where this player was until the game has started again. Waits for the store's answer, a second at most, and not at all
when the store does not answer anyway */
void gd_socialBye(void)
{
	DWORD since = GetTickCount();
	int said = 0, done = 0;

	while (!done && GetTickCount() - since < 1000) {
		gd_lock();
		if (!online_store_running() || online_store.state != SOCIAL_ON || online_store.failures)
			done = 1;
		else {
			if (!said && !online_store.waiting) {               /* what is on its way has to be answered first */
				online_social_bye(&online_store);
				said = 1;
			}
			online_store_poll();
			done = said && !online_store.waiting && !online_store.queued;
		}
		gd_unlock();
		if (!done)
			Sleep(5);
	}
}

/* ---- where the player is ---- */

/* what friends see */
static void where(void)
{
	char text[64] = "";
	int i, n = 0;

	for (i = 0; i < GD_CONSOLES; i++)
		n += gd_all.c[i].here && !gd_all.c[i].gone ? gd_all.c[i].seats : 0;
	if (!gd.on)
		online_social_at(&online_store, gd_title() ? SOCIAL_MENU : SOCIAL_PLAYING, gd_title() ? "In the menu" : gd_place(text, sizeof(text)), 0);
	else if (!gd_all.begun)
		online_social_at(&online_store, SOCIAL_LOBBY, "Waiting for more heroes", gd_canInvite());
	else {
		if (n > 1) {
			putNumber(text, sizeof(text), n);
			put(text, sizeof(text), " heroes online, ");
		}
		gd_place(text + strlen(text), sizeof(text) - strlen(text));
		online_social_at(&online_store, SOCIAL_PLAYING, text, 0);
	}
}

/* ---- invites. What is sent: the code without its dashes and a digit; or a ? to be let in ---- */

int gd_canInvite(void)
{
	int i, n = 0;

	for (i = 0; i < GD_CONSOLES; i++)
		n += gd_all.c[i].here ? gd_all.c[i].seats : 0;
	return gd.on && gd_room.state == GD_INSIDE && !gd_all.begun && n < GD_PLAYERS;
}

static const social_friend *friendNamed(const char *name)
{
	int i;

	for (i = 0; i < online_store.count; i++)
		if (online_store.friends[i].online == SOCIAL_HERE && !strcmp(online_store.friends[i].name, name))
			return &online_store.friends[i];
	return NULL;
}

static int invite(const char *name)
{
	const social_friend *f = friendNamed(name);
	char code[SOCIAL_CODE];
	const char *p;
	int n = 0;

	if (!f || !gd_canInvite())
		return 0;
	for (p = gd_room.code; *p && n < 20; p++)
		if (*p != '-')
			code[n++] = *p;
	code[n++] = '0';
	code[n] = 0;
	return online_social_invite_friend(&online_store, f, code);
}

static char joinCode[NP_CODE_SIZE + 1] = "";

static void take(const social_invite *call)
{
	int n = strlen(call->code) - 1;

	if (n < 1 || n > NP_CODE_SIZE)
		return;
	memcpy(joinCode, call->code, n);                            /* gd_socialStep does it, without the lock */
	joinCode[n] = 0;
}

/* ---- what comes ---- */

static void calls(void)
{
	social_invite call;
	int i;

	for (i = online_store.invites - 1; i >= 0; i--) {
		call = online_store.calls[i];
		if (call.code[0] == '?') {                                  /* a friend who saw that our room is open */
			online_social_invite_done(&online_store, call.id);
			if (invite(call.from))
				note(call.from, "is coming in", "");
		} else if (wish[0] && !strcmp(wish, call.from)) {
			online_social_invite_done(&online_store, call.id);
			take(&call);
		}
	}
}

static void events(void)
{
	social_event e;
	char text[64];

	while (online_social_next(&online_store, &e)) {
		switch (e.type) {
		case SOCIAL_EVENT_AWARD:
			text[0] = 0;
			put(text, sizeof(text), "Achievement: ");
			put(text, sizeof(text), e.text);
			note(text, e.note, "");
			break;
		case SOCIAL_EVENT_BEST:
			text[0] = 0;
			putNumber(text, sizeof(text), e.number);
			note("Your best here", text, " points");
			break;
		case SOCIAL_EVENT_ASKED: note(e.name, "wants to be friends: see Friends", ""); break;
		case SOCIAL_EVENT_CALL:
			{
				int i;

				for (i = 0; i < online_store.invites; i++)              /* (what calls() has taken is not said twice) */
					if (!strcmp(online_store.calls[i].from, e.name))
						break;
				if (i < online_store.invites)
					note(e.name, "invites you to play: see Friends", "");
			}
			break;
		case SOCIAL_EVENT_MET: {
			int i;

			for (i = 0; i < MET && strcmp(met[i], e.name); i++)
				;
			if (i == MET) {
				memmove(met[1], met[0], sizeof(met[0]) * (MET - 1));
				strcpy(met[0], "");
				put(met[0], SOCIAL_NAME, e.name);
				note(e.name, "played with you: add them in Friends", "");
			}
			break;
		}
		case SOCIAL_EVENT_NOTE: {
			char words[96];

			if (gd_opened() == READ && reading.id == e.number)
				break;
			words[0] = 0;
			if (e.was)
				put(words, sizeof(words), "sent a voice message: see Friends");
			else
				plain(words, sizeof(words), e.text);
			note(e.name, words, "");
			break;
		}
		case SOCIAL_EVENT_PLAN: {
			char title[48], words[48] = "";

			plain(title, sizeof(title), e.text);
			if (e.number) {
				put(words, sizeof(words), "Game night in ");
				putNumber(words, sizeof(words), e.number);
				put(words, sizeof(words), " minutes");
			} else
				put(words, sizeof(words), "Game night, it starts now");
			note(title, words, "");
			break;
		}
		case SOCIAL_EVENT_ERROR: note("Friends", e.text, ""); wish[0] = 0; break;
		case SOCIAL_EVENT_DONE:
			if (!strcmp(e.text, "ask"))
				note(e.name, !strcmp(e.note, "friends") ? "is your friend now" : "was asked", "");
			else if (!strcmp(e.text, "yes"))
				note(e.name, "is your friend now", "");
			else if (!strcmp(e.text, "call") && strcmp(wish, e.name))
				note(e.name, "was invited", "");
			else if (!strcmp(e.text, "say"))
				note(e.name, "has your message", "");
			break;
		}
	}
}

/* ---- the page ---- */

static void add(int kind, const char *name, const char *id, const char *text, int online, int open)
{
	row *r = &rows[count];

	if (count == MOST)
		return;
	count++;
	memset(r, 0, sizeof(*r));
	r->kind = kind;
	put(r->name, sizeof(r->name), name);
	put(r->id, sizeof(r->id), id);
	put(r->text, sizeof(r->text), text);
	r->online = online;
	r->open = open;
}

/* with the lock held. The picture of this name: 0 there is none, 1 it is on its way, 2 it can be drawn */
static int wears(const char *name, unsigned int *color)
{
	const social_look *look = online_social_look_of(&online_store, name);

	*color = look ? look->color : 0;
	return !look || !look->pictured ? 0 : online_social_face_of(&online_store, look, GetTickCount()) ? 2 : 1;
}

/* somebody's picture, or the first letter of the name */
static void drawFace(const char *name, int x, int y, int size)
{
	static const unsigned int colours[8] = { 0xFF7A2E2E, 0xFF7A562A, 0xFF5E6E24, 0xFF2C6E3A, 0xFF246C6C, 0xFF2C4C86, 0xFF56388A, 0xFF7C2E68 };
	const unsigned char *data;
	const char *p;
	char s[2] = { 0, 0 };
	unsigned int h = 0;

	gd_lock();
	data = online_social_face_of(&online_store, online_social_look_of(&online_store, name), GetTickCount());
	if (data)
		gd_face(data, x, y, size);
	gd_unlock();
	if (data)
		return;
	for (p = name; *p; p++)
		h = h * 31 + (unsigned char)*p;
	gd_box(x, y, size, size, colours[(h ^ h >> 5) & 7]);
	s[0] = name[0] >= 'a' && name[0] <= 'z' ? (char)(name[0] - 32) : name[0];
	gd_middle(size > 30, x, size, y + (size > 30 ? (size - 26) / 2 : (size - 17) / 2), s, INK);
}

static void list(void)
{
	row old = rows[at];
	int had = count, i, k;
	char text[80];

	count = 0;
	for (i = online_store.invites - 1; i >= 0; i--)
		add(ROW_INVITE, online_store.calls[i].from, online_store.calls[i].id, "invites you to play", 1, 1);
	for (i = 0; i < online_store.notes; i++) {
		char id[9] = "";

		putNumber(id, sizeof(id), online_store.note[i].id);
		if (online_store.note[i].seconds)
			strcpy(text, "Voice message");
		else
			plain(text, sizeof(text), online_store.note[i].text);
		add(ROW_NOTE, online_store.note[i].from, id, text, 1, 0);
	}
	for (i = 0; i < online_store.plans; i++) {
		char title[SOCIAL_NAME];

		plain(title, sizeof(title), online_store.plan[i].title);
		text[0] = 0;
		if (online_store.plan[i].minutes > 0) {
			put(text, sizeof(text), "Game night in ");
			putNumber(text, sizeof(text), online_store.plan[i].minutes);
			put(text, sizeof(text), " minutes");
		} else
			put(text, sizeof(text), "Game night, on now");
		add(ROW_PLAN, title, "", text, 0, 0);
	}
	for (i = 0; i < online_store.asked; i++)
		add(ROW_ASK, online_store.asks[i], "", "wants to be friends", 0, 0);
	for (i = 0; i < online_store.count; i++) {
		const social_friend *f = &online_store.friends[i];

		text[0] = 0;
		if (f->online == SOCIAL_ELSEWHERE)
			put(text, sizeof(text), f->game);
		else if (f->online)
			put(text, sizeof(text), f->text[0] ? f->text : "Here");
		else {
			const social_look *look = online_social_look_of(&online_store, f->name);

			put(text, sizeof(text), look && look->title[0] ? look->title : "Not playing");
		}
		add(ROW_FRIEND, f->name, "", text, f->online, f->open);
	}
	for (i = 0; i < MET; i++) {
		for (k = 0; k < online_store.count && strcmp(online_store.friends[k].name, met[i]); k++)
			;
		if (met[i][0] && k == online_store.count)
			add(ROW_MET, met[i], "", "played with you", 0, 0);
	}
	add(ROW_ADD, "Add a friend", "", "by their store name", 0, 0);
	if (!moved)                                                 /* what comes in is at the top */
		at = 0;
	for (i = 0; moved && had && i < count; i++)                 /* the choice stays with the name */
		if (rows[i].kind == old.kind && !strcmp(rows[i].name, old.name) && !strcmp(rows[i].id, old.id)) {
			at = i;
			break;
		}
	if (at >= count)
		at = count - 1;
	if (top > at) top = at;
	if (top < at - ROWS + 1) top = at - ROWS + 1;
	more = online_store.more;
	strcpy(user, online_store.user);
	for (i = top; i < count && i < top + ROWS; i++)
		if (rows[i].kind != ROW_PLAN && rows[i].kind != ROW_ADD)
			rows[i].face = wears(rows[i].name, &rows[i].color);
	own.face = wears(user, &own.color);
	{                                                           /* they come one after the other: the page is drawn again once, when all are here */
		static int since = 0;
		int now = GetTickCount(), coming = own.face == 1;

		for (i = top; i < count && i < top + ROWS; i++)
			coming |= rows[i].face == 1;
		if (!coming)
			since = 0;
		else if (!since)
			since = now | 1;
		if (coming && now - since < 1500)
			for (own.face = 0, i = top; i < count && i < top + ROWS; i++)
				rows[i].face = 0;
	}
	{
		const social_look *look = online_social_look_of(&online_store, user);

		strcpy(own.title, look ? look->title : "");
	}
}

void gd_friendsOpen(void)
{
	at = top = sure = moved = 0;
	count = 0;
	gd_social.again = 1;                                        /* it may have been linked since */
	gd_open(FRIENDS);
}

/* ---- messages ---- */

static void sendText(const char *text)
{
	int sent;

	gd_lock();
	sent = online_store_running() && online_social_say(&online_store, who, text);
	gd_unlock();
	if (sent) {
		message[0] = 0;
		gd_open(FRIENDS);
	} else
		note("One moment", "It could not be sent, try it again", "");
}

static void writeTo(const char *name, int page)
{
	if (strcmp(who, name)) {                                    /* what was typed for somebody else is not for this one */
		message[0] = 0;
		strcpy(who, name);
	}
	from = page;
	choice = 0;
	gd_open(WRITE);
}

static void readInput(int b)
{
	if (b & NO)
		gd_open(FRIENDS);
	else if (b & YES)
		writeTo(reading.from, READ);
}

static void writeInput(int b)
{
	if (b & NO)
		gd_open(from);
	else if (b & (UP | DOWN))
		choice = (choice + (b & UP ? READY : 1)) % (READY + 1);
	else if (b & YES && !choice) {
		letter = KEYS_ROW;
		gd_open(TYPE);
	} else if (b & YES)
		sendText(ready[choice - 1]);
}

static void typeInput(int b)
{
	int row = letter / KEYS_ROW, column = letter % KEYS_ROW, n = strlen(message);
	char c = 0;

	if (b & NO) {
		if (n)
			message[n - 1] = 0;
		else
			gd_open(WRITE);
		return;
	}
	if (b & LEFT) column = (column + KEYS_ROW - 1) % KEYS_ROW;
	if (b & RIGHT) column = (column + 1) % KEYS_ROW;
	if (b & UP) row = (row + KEYS / KEYS_ROW - 1) % (KEYS / KEYS_ROW);
	if (b & DOWN) row = (row + 1) % (KEYS / KEYS_ROW);
	letter = row * KEYS_ROW + column;
	if (b & YES)
		c = keys[letter];
	else if (b & OTHER && n && message[n - 1] != ' ')
		c = ' ';
	if (c >= 'a' && c <= 'z' && (!n || n > 1 && message[n - 1] == ' ' && strchr(".?!", message[n - 2])))     /* a sentence begins */
		c -= 32;
	if (c && n < TYPED) {
		message[n] = c;
		message[n + 1] = 0;
	}
	if (b & GO && n)
		sendText(message);
}

/* one line of the text that fits, from s; gives back where the next one begins */
static const char *wrap(char *out, int size, const char *s, int width)
{
	int n = 0, space = 0;

	while (s[n] && n < size - 1) {
		out[n] = s[n];
		out[n + 1] = 0;
		if (gd_width(0, out) > width)
			break;
		if (s[n] == ' ')
			space = n;
		n++;
	}
	if (s[n] && space)
		n = space;
	out[n] = 0;
	s += n;
	while (*s == ' ')
		s++;
	return s;
}

static void drawLines(const char *s, int x, int y, int width, int lines)
{
	char out[80];

	for (; lines-- && *s; y += 22) {
		const char *next = wrap(out, sizeof(out), s, width);

		if (next == s)
			break;
		gd_draw(0, x, y, out, WHITE);
		s = next;
	}
}

static void drawRead(void)
{
	char text[SOCIAL_NOTE], number[12] = "";

	gd_panel(110, 88, 420, 304);
	gd_head(110, 420, 98, reading.from, WHITE);
	drawFace(reading.from, 124, 98, 48);
	if (reading.seconds) {
		putNumber(number, sizeof(number), reading.seconds);
		strcpy(text, "A voice message, ");
		put(text, sizeof(text), number);
		put(text, sizeof(text), " seconds. It plays on xboxhomebrew.store, under Players.");
	} else
		plain(text, sizeof(text), reading.text);
	if (!reading.seconds && strlen(text) >= 119)                /* the store sends the first 120 letters */
		put(text, sizeof(text), "...");
	gd_middle(0, 110, 420, 130, "wrote to you", PALE);
	drawLines(text, 134, 170, 372, LINES);
	gd_middle(0, 110, 420, 364, "A  Answer      B  Back", PALE);
}

static void drawWrite(void)
{
	unsigned int under;
	int i, y;

	gd_panel(110, 88, 420, 304);
	gd_head(110, 420, 98, who, WHITE);
	drawFace(who, 124, 98, 48);
	gd_middle(0, 110, 420, 130, "Send a message", PALE);
	for (i = 0; i <= READY; i++) {
		y = 152 + i * 29;
		under = i == choice ? BAR_ON : BAR;
		gd_box(124, y, 392, 27, under);
		gd_draw(0, 136, y + 5, i ? ready[i - 1] : "Type your own...", i == choice ? FIELD : i ? WHITE : YELLOW);
	}
	gd_middle(0, 110, 420, 364, choice ? "A  Send      B  Back" : "A  Type      B  Back", PALE);
}

static void drawType(void)
{
	char s[2] = { 0, 0 }, out[80];
	const char *next = message;
	int i, x, y, on;

	gd_panel(110, 88, 420, 304);
	gd_head(110, 420, 98, who, WHITE);
	gd_box(126, 138, 388, 52, EDGE_ON);
	gd_box(127, 139, 386, 50, FIELD);
	for (i = 0, x = 136, y = 143; i < 2; i++) {
		if (!*next && i)
			break;
		next = wrap(out, sizeof(out), next, 366);
		y = 143 + i * 22;
		gd_draw(0, 136, y, out, WHITE);
		x = 138 + gd_width(0, out);
	}
	gd_box(x, y, 2, 17, EDGE_ON);
	for (i = 0; i < KEYS; i++) {
		x = 126 + i % KEYS_ROW * 32 + 2;
		y = 204 + i / KEYS_ROW * 36;
		on = i == letter;
		gd_box(x, y, 29, 31, on ? BAR_ON : BAR);
		s[0] = keys[i];
		gd_middle(1, x, 29, y + 2, s, on ? FIELD : PALE);
	}
	gd_middle(0, 110, 420, 364, !message[0] ? "A  Type      X  Space      B  Back" : "A  Type    X  Space    B  Delete    START  Send", PALE);
}

void gd_friendsInput(int b)
{
	row *r = &rows[at];
	int i;

	switch (gd_opened()) {
	case READ: readInput(b); return;
	case WRITE: writeInput(b); return;
	case TYPE: typeInput(b); return;
	}

	if (gd_opened() == NAME) {
		int line = sign / SIGNS_ROW, column = sign % SIGNS_ROW, n = strlen(typed);

		if (b & NO) {
			if (n)
				typed[n - 1] = 0;
			else
				gd_open(FRIENDS);
			return;
		}
		if (b & LEFT) column = (column + SIGNS_ROW - 1) % SIGNS_ROW;
		if (b & RIGHT) column = (column + 1) % SIGNS_ROW;
		if (b & UP) line = (line + 3) % 4;
		if (b & DOWN) line = (line + 1) % 4;
		sign = min(line * SIGNS_ROW + column, SIGNS - 1);
		if (b & YES && n < SOCIAL_NAME - 1) {
			typed[n] = signs[sign];
			typed[n + 1] = 0;
		}
		if (b & GO && n >= 3) {
			gd_lock();
			online_social_friend_word(&online_store, "ask", typed);
			gd_unlock();
			typed[0] = 0;
			gd_open(FRIENDS);
		}
		return;
	}
	if (b & NO) {
		gd_open(CLOSED);
		return;
	}
	if (state != SOCIAL_ON || down || !count)
		return;
	if (b & UP) at = (at + count - 1) % count;
	if (b & DOWN) at = (at + 1) % count;
	if (b & (UP | DOWN)) {
		moved = 1;
		sure = 0;
		return;
	}
	if (b & GO) {
		if (r->kind == ROW_FRIEND)
			writeTo(r->name, FRIENDS);
		return;
	}
	gd_lock();
	if (b & YES) {
		switch (r->kind) {
		case ROW_NOTE:
			for (i = 0, reading.id = 0; i < online_store.notes; i++)    /* the oldest of theirs first: what is before a read one counts as read */
				if (!strcmp(online_store.note[i].from, r->name) && (!reading.id || online_store.note[i].id < reading.id))
					reading = online_store.note[i];
			if (reading.id) {
				online_social_read(&online_store, &reading);
				gd_open(READ);
			}
			break;
		case ROW_INVITE:
			for (i = 0; i < online_store.invites; i++)
				if (!strcmp(online_store.calls[i].id, r->id)) {
					social_invite call = online_store.calls[i];

					online_social_invite_done(&online_store, call.id);
					take(&call);
					break;
				}
			break;
		case ROW_ASK: online_social_friend_word(&online_store, "yes", r->name); break;
		case ROW_MET:
			online_social_friend_word(&online_store, "ask", r->name);
			for (i = 0; i < MET; i++)
				if (!strcmp(met[i], r->name))
					met[i][0] = 0;
			break;
		case ROW_FRIEND:
			if (r->online != SOCIAL_HERE)
				break;
			if (gd_canInvite())
				invite(r->name);
			else if (r->open && friendNamed(r->name) && online_social_invite_friend(&online_store, friendNamed(r->name), "?")) {
				strcpy(wish, r->name);
				note(r->name, "Asking to come in", "");
			}
			break;
		case ROW_ADD:
			typed[0] = 0;
			sign = 10;
			gd_open(NAME);
		}
	} else if (b & OTHER) {
		if (r->kind == ROW_INVITE)
			online_social_invite_done(&online_store, r->id);
		else if (r->kind == ROW_ASK)
			online_social_friend_word(&online_store, "no", r->name);
		else if (r->kind == ROW_FRIEND && !sure)
			sure = 1;
		else if (r->kind == ROW_FRIEND) {
			sure = 0;
			online_social_friend_word(&online_store, "drop", r->name);
		}
	}
	gd_unlock();
}

#define MIX(v) h = (h ^ (unsigned int)(v)) * 16777619u
static unsigned int mixText(unsigned int h, const char *s)
{
	for (; *s; s++) MIX(*s);
	MIX(1);
	return h;
}

unsigned int gd_friendsShows(void)
{
	unsigned int h = 2166136261u;
	int i;

	MIX(state); MIX(down); MIX(at); MIX(top); MIX(count); MIX(sure); MIX(sign); MIX(gd_canInvite()); MIX(more);
	h = mixText(mixText(h, typed), user);
	MIX(gd_opened()); MIX(letter); MIX(choice); MIX(reading.id);
	h = mixText(mixText(h, message), who);
	MIX(own.face); MIX(own.color);
	h = mixText(h, own.title);
	for (i = top; i < count && i < top + ROWS; i++) {
		MIX(rows[i].kind); MIX(rows[i].online); MIX(rows[i].open); MIX(rows[i].face); MIX(rows[i].color);
		h = mixText(mixText(h, rows[i].name), rows[i].text);
	}
	return h;
}

static void drawName(void)
{
	char s[2] = { 0, 0 };
	int i, x, y, on;

	gd_panel(110, 88, 420, 304);
	gd_head(110, 420, 98, "ADD A FRIEND", WHITE);
	gd_middle(0, 110, 420, 130, "Their name on xboxhomebrew.store", PALE);
	gd_box(126, 160, 388, 34, EDGE_ON);
	gd_box(127, 161, 386, 32, FIELD);
	gd_draw(1, 134, 164, typed, WHITE);
	gd_box(136 + gd_width(1, typed), 166, 2, 22, EDGE_ON);
	for (i = 0; i < SIGNS; i++) {
		x = 142 + i % SIGNS_ROW * 36;
		y = 210 + i / SIGNS_ROW * 34;
		on = i == sign;
		gd_box(x, y, 32, 29, on ? BAR_ON : BAR);
		s[0] = signs[i];
		gd_middle(1, x, 32, y + 1, s, on ? FIELD : PALE);
	}
	gd_middle(0, 110, 420, 362, !typed[0] ? "A  Type      B  Back" : strlen(typed) < 3 ? "A  Type      B  Delete" : "A  Type      B  Delete      START  Ask", PALE);
}

void gd_friendsDraw(void)
{
	static const char *notLinked[] = { "Link this Xbox to your account, once for all games:", "1. Make an account at xboxhomebrew.store", "2. Start Proteus on this Xbox, press the white button,",
		"    then A: it shows six letters", "3. Type them in on the website, under Account" };
	const char *help = "B  Back";
	const row *r;
	char head[80];
	int i, y, on;
	unsigned int under;

	switch (gd_opened()) {
	case NAME: drawName(); return;
	case READ: drawRead(); return;
	case WRITE: drawWrite(); return;
	case TYPE: drawType(); return;
	}
	gd_panel(110, 88, 420, 304);
	gd_head(110, 420, 98, "FRIENDS", WHITE);
	if (state == SOCIAL_NOT_LINKED) {
		for (i = 0; i < 5; i++)
			gd_draw(0, 134, 170 + i * 28, notLinked[i], i ? WHITE : PALE);
	} else if (state == SOCIAL_REFUSED)
		gd_middle(0, 110, 420, 220, "This version is too old for the store", RED);
	else if (down) {
		gd_middle(0, 110, 420, 206, "The store does not answer right now.", RED);
		gd_middle(0, 110, 420, 234, "It keeps trying", PALE);
	} else if (state != SOCIAL_ON)
		gd_middle(1, 110, 420, 214, "Connecting...", WHITE);
	else {
		drawFace(user, 124, 98, 48);
		head[0] = 0;
		if (own.title[0]) {
			put(head, sizeof(head), ", ");
			put(head, sizeof(head), own.title);
		}
		y = 110 + (420 - gd_width(0, "You are ") - gd_width(0, user) - gd_width(0, head)) / 2;
		gd_draw(0, y, 128, "You are ", PALE);
		y += gd_width(0, "You are ");
		gd_draw(0, y, 128, user, own.color ? gd_nameInk(own.color) : PALE);
		gd_draw(0, y + gd_width(0, user), 128, head, PALE);
		for (i = top; i < count && i < top + ROWS; i++) {
			r = &rows[i];
			y = 152 + (i - top) * 29;
			on = i == at;
			under = on ? BAR_ON : BAR;
			gd_box(124, y, 392, 27, under);
			if (r->kind == ROW_ADD || r->kind == ROW_PLAN) {
				gd_box(125, y + 1, 25, 25, 0xFF5A2810);
				gd_middle(0, 125, 25, y + 5, r->kind == ROW_ADD ? "+" : "!", INK);
			} else
				drawFace(r->name, 125, y + 1, 25);
			if (r->kind == ROW_FRIEND) {
				gd_box(142, y + 18, 9, 9, 0xFF2C1009);
				gd_box(143, y + 19, 7, 7, r->online ? 0xFF50D860 : 0xFF906848);
			}
			gd_draw(0, 158, y + 5, r->name, on ? FIELD : r->kind <= ROW_ASK ? YELLOW : r->color ? gd_nameInk(r->color) : WHITE);
			strcpy(head, r->text);
			for (y = strlen(head); y > 1 && gd_width(0, head) > 346 - gd_width(0, r->name) - 14; )
				head[--y] = 0;
			y = 152 + (i - top) * 29;
			gd_draw(0, 508 - gd_width(0, head), y + 5, head, on ? BAR_ON_PALE : r->open ? GREEN : PALE);
		}
		if (top + ROWS < count || top) {                            /* there is more: a bar */
			gd_box(520, 152, 3, ROWS * 29 - 2, BAR);
			gd_box(520, 152 + top * (ROWS * 29 - 2) / count, 3, ROWS * (ROWS * 29 - 2) / count, EDGE_ON);
		}
		r = &rows[at];
		if (sure)
			help = "X  Yes, remove this friend      B  Back";
		else if (r->kind == ROW_INVITE)
			help = gd.on || gd_title() ? "A  Join      X  No      B  Back" : "A  Join, this game ends      X  No      B  Back";
		else if (r->kind == ROW_ASK)
			help = "A  Yes      X  No      B  Back";
		else if (r->kind == ROW_NOTE)
			help = "A  Read      B  Back";
		else if (r->kind == ROW_FRIEND)
			help = r->online == SOCIAL_HERE && gd_canInvite() ? "A  Invite    START  Message    X  Remove    B  Back"
				: r->online == SOCIAL_HERE && r->open ? "A  Join    START  Message    X  Remove    B  Back" : "START  Message      X  Remove      B  Back";
		else if (r->kind == ROW_PLAN)
			help = "B  Back";
		else
			help = "A  Add      B  Back";
	}
	gd_middle(0, 110, 420, 364, help, PALE);
}

/* ---- a word over everything, for some seconds ---- */

int gd_noteShows(void) { return noteCount ? (noteSince | 1) ^ noteFace << 29 : 0; }

void gd_noteDraw(int x, int y)
{
	char text[96];
	int n, left = noteFace ? 54 : 14;

	gd_panel(x, y, GD_NOTE_W, GD_NOTE_H);
	if (noteFace)
		drawFace(notes[0].head, x + 8, y + 6, GD_NOTE_H - 12);
	gd_draw(0, x + left, y + 5, notes[0].head, YELLOW);
	strcpy(text, notes[0].text);
	for (n = strlen(text); n > 1 && gd_width(0, text) > GD_NOTE_W - 14 - left; )
		text[--n] = 0;
	gd_draw(0, x + left, y + 25, text, WHITE);
}

/* once a frame, on the game's thread */
void gd_socialStep(void)
{
	int now = GetTickCount();

	if (!gd_social.wanted && (gd.on || gd_title()))             /* the movies are behind us: the network may start */
		gd_social.wanted = 1;
	if (noteCount && now - noteSince > NOTE_MS) {
		memmove(&notes[0], &notes[1], sizeof(notes[0]) * (NOTES - 1));
		noteCount--;
		noteSince = now;
	}
	if (!gd_social.wanted)
		return;
	gd_lock();
	state = gd_social.state;
	{                                                           /* no answer from the store: its failures, or no address for it at all */
		static DWORD since = 0;

		if (state != SOCIAL_CONNECTING || !since)
			since = GetTickCount();
		down = online_store.failures > 2 || state == SOCIAL_CONNECTING && GetTickCount() - since > 20000;
	}
	if (online_store_running()) {
		where();
		calls();
		events();
		if (gd_opened() == FRIENDS) {
			list();
			online_social_soon(&online_store, now + 4000);
		} else if (wish[0] || gd_canInvite())
			online_social_soon(&online_store, now + 5000);
		noteFace = 0;
		if (noteCount) {
			const social_look *look = online_social_look_of(&online_store, notes[0].head);

			if (look && look->pictured)
				noteFace = online_social_face_of(&online_store, look, now) ? 2 : 1;
		}
	} else
		noteFace = 0;
	gd_unlock();
	if (joinCode[0])
		gd_again(GD_JOIN, joinCode);
}
