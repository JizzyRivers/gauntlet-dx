/* "build 6 is out": a blade slides in from the right, once, over the title. The game cannot get it by itself: the store's list is no proof, and with somebody's patches in it the
xbe has to be made anew from the player's own one. Nomad (it was called Proteus) does all that already, so the console restarts into it, with a note of what to do and what
to start after it (docs/FORMAT.md of Proteus). */
#include <xtl.h>
#include "gd.h"
#include "gd_draw.h"
#include "online_latest.h"
#include "online_store.h"

#define GAME "Gauntlet DX"               /* play in recomp.ini, and the store's name for it */
#define WHERE "\\Device\\Harddisk0\\Partition1\\XboxHomebrew\\proteus.txt"         /* Proteus writes there where it is */

typedef struct string { unsigned short length, room; char *text; } string;
typedef struct attributes { void *root; string *name; unsigned long flags; } attributes;
typedef struct launchPage { unsigned long type, title; char path[520]; unsigned long flags; char gap[492]; char data[3072]; } launchPage;
typedef char pageIsRight[sizeof(launchPage) == 4096 ? 1 : -1];
typedef struct updateNote { char magic[8], path[256], play[48]; } updateNote;       /* also in main.c of Proteus */

LONG __stdcall NtOpenFile(HANDLE *, DWORD, attributes *, DWORD *, DWORD, DWORD);
LONG __stdcall NtReadFile(HANDLE, HANDLE, void *, void *, DWORD *, void *, DWORD, LARGE_INTEGER *);
LONG __stdcall NtClose(HANDLE);
void __stdcall HalReturnToFirmware(int);
void *__stdcall MmAllocateContiguousMemory(DWORD);
void __stdcall MmPersistContiguousMemory(void *, DWORD, BOOLEAN);
extern launchPage **LaunchDataPage;
extern string *XeImageFileName;

char gd_updateNew[LATEST_VERSION] = "";
volatile int gd_updateAsked = 0;            /* 1 to be asked, 2 asking, 3 it has an answer or gave up */
static int since = 0, asked = 0, told = 0, later = 0, blade = 0, bladeSince = 0;
static char where[256] = "";

/* ---- is there one? ---- */

/* the room's thread, with the lock held */
void gd_updateNet(void)
{
	static const unsigned char address[4] = { 104, 21, 74, 161 };
	int state;

	if (gd_updateAsked == 1) {
#ifdef GD_TEST
		if (!gd_social.testPort)                            /* no test may talk to the real store */
			return;
		online_latestStart("", gd_social.testPort, gd_social.testAddress);
#else
		online_latestStart("api.xboxhomebrew.store", 80, address);
#endif
		gd_updateAsked = 2;
	}
	if (gd_updateAsked != 2 || (state = online_latestPoll()) == LATEST_BUSY)
		return;
	if (state == LATEST_DONE)
		online_latestFind(GAME, GD_VERSION, gd_updateNew);
	gd_updateAsked = 3;
}

static void words(char *to, const char *a, const char *b, const char *c)
{
	strcpy(to, a);
	strcat(to, b);
	strcat(to, c);
}

static int find(void);

/* once a frame, on the game's thread */
void gd_updateStep(void)
{
	char text[48];
	int now = GetTickCount();

	if (!since && gd_title())                                   /* the title comes first */
		since = now | 1;
	if (since && !asked && gd_title() && now - since > 3000)
		gd_updateAsked = asked = 1;
	if (gd_updateAsked != 3 || told || !gd_title() || gd_opened())
		return;
	told = 1;
	if (!gd_updateNew[0])
		return;
	if (find())
		gd_updateOpen();
	else {                                                      /* nothing to press, so no blade */
		words(text, "Build ", gd_updateNew, " is out");
		gd_note(text, "It comes with Nomad, on xboxhomebrew.store");
	}
}

/* ---- where is Proteus? ---- */

static HANDLE openFile(char *path)
{
	string name;
	attributes what;
	DWORD status[2];
	HANDLE file;

	name.text = path;
	name.length = strlen(path);
	name.room = name.length + 1;
	what.root = NULL;
	what.name = &name;
	what.flags = 0x40;                                          /* in any case */
	return NtOpenFile(&file, 0x80100000, &what, status, 1, 0x60) < 0 ? NULL : file;
}

static int isFile(char *path)
{
	HANDLE file = openFile(path);

	if (file)
		NtClose(file);
	return file != NULL;
}

static int find(void)
{
	static const char *folders[4] = { "Apps\\", "Applications\\", "Homebrew\\", "" };
	char text[300], *p;
	DWORD status[2] = { 0, 0 };
	LARGE_INTEGER start;
	HANDLE file = openFile(WHERE);
	int i;

	where[0] = 0;
	if (file) {
		start.QuadPart = 0;
		if (NtReadFile(file, NULL, NULL, NULL, status, text, sizeof(text) - 1, &start) < 0)
			status[1] = 0;
		NtClose(file);
		text[status[1]] = 0;
		for (p = text; *p && *p != '\r' && *p != '\n'; p++)
			;
		*p = 0;
		if (p - text < sizeof(where) && !strncmp(text, "\\Device\\Harddisk0\\", 18) && strrchr(text, '\\') > text + 17 && isFile(text))
			strcpy(where, text);
	}
	for (i = 0; i < 12 && !where[0]; i++) {                     /* one that is older than that file, where people put it */
		strcpy(text, "\\Device\\Harddisk0\\Partition1\\");
		text[27] = "167"[i / 4];
		strcat(text, folders[i % 4]);
		strcat(text, "Proteus\\default.xbe");
		if (isFile(text))
			strcpy(where, text);
	}
	return where[0] != 0;
}

/* does not come back when it worked */
static void toProteus(void)
{
	launchPage *page = *LaunchDataPage;
	updateNote *note;
	int n;

	if (!find() || !page && !(page = (launchPage *)MmAllocateContiguousMemory(4096)))
		return;
	gd_socialBye();
	gd_lock();                                                  /* for good: the network is not to start again */
	online_latestStop();
	if (online_store_running())
		online_store_stop();
	*LaunchDataPage = page;
	MmPersistContiguousMemory(page, 4096, TRUE);
	memset(page, 0, sizeof(*page));
	page->title = *(DWORD *)(*(DWORD *)0x10118 + 8);
	strcpy(page->path, where);
	*strrchr(page->path, '\\') = ';';                           /* folder;file */
	note = (updateNote *)page->data;
	memcpy(note->magic, "PRUPDATE", 8);
	n = min(XeImageFileName->length, 255);
	memcpy(note->path, XeImageFileName->text, n);
	strcpy(note->play, GAME);
	HalReturnToFirmware(2);                                     /* a quick restart */
}

/* ---- the blade ---- */

enum { AWAY, SHOWN, LEAVING };
#define SPINE 20
#define COMES 320                           /* milliseconds */
#define GOES 200
#define THUMB 500                           /* it can come up right under somebody's thumb: the buttons count a moment later */
#define TEXT_X 384
#define TEXT_W 200
#define SOFT 0xFFF8E8C8                     /* words to be read, lighter than the pages' */
#define GOLD 0xFFE0A850

static void move(int to)
{
	blade = to;
	bladeSince = GetTickCount();
}

void gd_updateOpen(void)
{
	if (!gd_updateNew[0])
		return;
	later = 0;
	find();
	move(SHOWN);
	gd_open(UPDATE);
}

void gd_updateInput(int b)
{
	if ((int)GetTickCount() - bladeSince < THUMB)
		return;
	if (b & NO || b & (YES | GO) && (later || !where[0]))
		gd_open(CLOSED);
	else if (b & (YES | GO))
		toProteus();
	else if (b & (UP | DOWN) && where[0])
		later = b & DOWN ? 1 : 0;
}

/* how many points of it are still beyond the right edge; GD_BLADE_W: all */
int gd_bladeOut(void)
{
	int gone, passed = (int)GetTickCount() - bladeSince;        /* gone: 0 all there, 1000 away */

	if (blade == SHOWN && gd_opened() != UPDATE) {              /* whatever closed it */
		move(LEAVING);
		passed = 0;
	}
	if (blade == AWAY || blade == LEAVING && passed >= GOES) {
		blade = AWAY;
		return GD_BLADE_W;
	}
	gone = blade == SHOWN ? 1000 - 1000 * min(passed, COMES) / COMES : 1000 * passed / GOES;
	return GD_BLADE_W * (gone * gone / 1000) / 1000;            /* fast at first, then it settles */
}

/* how far back its edge is in this line: most at the top and the bottom */
int gd_bladeBend(int y)
{
	int d = y - 240;

	return GD_BLADE_BEND * d * d / (240 * 240);
}

static unsigned int body(int y)             /* brighter in the middle */
{
	int i = 40 - (y < 240 ? 240 - y : y - 240) / 6;

	return 0xFF000000 | (32 + i / 2) << 16 | (12 + i / 4) << 8 | (8 + i / 8);
}

static void say(int large, int y, const char *s, unsigned int colour) { gd_draw(large, TEXT_X, y, s, colour); }

/* in as many lines as it takes */
static void lines(int y, const char *s, unsigned int colour)
{
	char line[64];
	int n, k;

	for (; *s; s += n + (s[n] == ' '), y += 20) {
		for (n = k = 0; ; k++)
			if (!s[k] || s[k] == ' ') {
				memcpy(line, s, k);
				line[k] = 0;
				if (n && gd_width(0, line) > TEXT_W)
					break;
				n = k;
				if (!s[k])
					break;
			}
		memcpy(line, s, n);
		line[n] = 0;
		say(0, y, line, colour);
	}
}

unsigned int gd_updateShows(void) { return later * 2 + (where[0] != 0); }

void gd_updateDraw(void)
{
	static const char *const names[2] = { "Update now", "Later" };
	char text[48];
	int i, x, y;

	gd_edge(TEXT_X + TEXT_W);
	for (y = 0; y < 480; y++) {
		x = GD_BLADE_X + gd_bladeBend(y);
		i = 40 - (y < 240 ? 240 - y : y - 240) / 6;
		gd_box(x, y, 2, 1, SOFT);
		gd_box(x + 2, y, SPINE, 1, 0xFF000000 | (112 + i * 2) << 16 | (36 + i) << 8 | (12 + i / 4));
		gd_box(x + 2 + SPINE, y, 1, 1, GOLD);
		gd_box(x + 3 + SPINE, y, 640 - x - 3 - SPINE, 1, body(y));
	}
	x = GD_BLADE_X + 5;                                         /* an arrow down, on the spine */
	for (i = 0; i < 7; i++)
		gd_box(x + 1 + i, 240 + i, 14 - 2 * i, 1, WHITE);
	gd_box(x + 6, 230, 4, 10, WHITE);
	say(0, 104, "GAUNTLET DX", GOLD);
	words(text, "Build ", gd_updateNew, " is out");
	say(1, 122, text, WHITE);
	gd_box(TEXT_X, 154, TEXT_W, 1, GOLD);
	words(text, "You have build ", GD_VERSION, ".");
	say(0, 164, text, SOFT);
	if (!where[0]) {
		lines(192, "The new one comes with Nomad, which is not on this Xbox. Get it on xboxhomebrew.store", SOFT);
		say(0, 410, "B  Close", PALE);
		return;
	}
	lines(192, "Nomad gets it, then the game starts again. Your saves stay.", SOFT);
	for (i = 0; i < 2; i++) {
		y = 282 + i * 36;
		if (i == later) {
			gd_box(TEXT_X - 8, y, TEXT_W + 8, 30, 0xFF8C3410);
			gd_box(TEXT_X - 8, y, 3, 30, SOFT);
		}
		gd_draw(1, TEXT_X + 4, y + 2, names[i], i == later ? WHITE : PALE);
	}
	say(0, 410, "A  Select     B  Later", PALE);
}
