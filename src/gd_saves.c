/* Heroes. Each is kept on the Xbox of the player it belongs to: that one loads it and gives it to all others, and it alone writes it down again. The game
has one list of what is saved; here every console has its own, and a player sees that of the own console */
#include <xtl.h>
#include "gd.h"

#define gameList ((int (__cdecl *)(void))0x57060)
#define gameNoFiles ((void (__cdecl *)(void))0x574D0)
#define gameLoad ((int (__cdecl *)(void *, int))0x56C30)
#define gameSave ((unsigned char (__cdecl *)(void *, int))0x56E20)
#define gameEntries ((int (__cdecl *)(unsigned char *, int))0x75FA0)
#define gameAddFile ((int (__cdecl *)(int, int, int, const char *, int, int))0x57CA0)
#define gameCreate ((unsigned char (__cdecl *)(int, int))0x57550)
#define gameFreeBytes ((int (__cdecl *)(int, int))0x575F0)
#define gamePossible ((int (__cdecl *)(void))0x57200)
#define gameOptions ((int (__cdecl *)(int, int))0x57CF0)
#define gameFiles ((gd_file *)0xBCDF00)
#define gameCard ((int *)0xBCDEE8)          /* its state: 3, 1 for a good one */
#define PLAYERS 0xBB4F60
#define PLAYER 0x6140
#define SAVE 0xBE4                          /* in a player */
#define LINES 0xBB2FA0                      /* of the menu with the files, 9 for each player */

gd_file gd_files[GD_CONSOLES][GD_FILES] = { 0 };
volatile int gd_saveFailed = 0;             /* a hero could not be written on this console */
static struct { volatile int parts; int ok; unsigned char data[GD_SAVE]; } come[GD_PLAYERS] = { 0 };

static int playerOf(const void *p) { return ((int)p - PLAYERS) / PLAYER & 3; }
static int ownerOf(int player) { return gd_all.seat[player].console < 0 ? gd_all.me : gd_all.seat[player].console; }

/* before the first step: what this console has. The game's own list is as it was afterwards */
void gd_savesRead(gd_file files[GD_FILES])
{
	unsigned char before[0xC0];

	memcpy(before, gameCard, sizeof(before));
	gameNoFiles();                                      /* all free, under the name that the game shows for that */
	gameList();
	memcpy(files, gameFiles, sizeof(gd_file) * GD_FILES);
	memcpy(gameCard, before, sizeof(before));
}

/* ---- in place of the game's calls ---- */

int __cdecl gd_list(void)
{
	if (!gd.on)
		return gameList();
	gameCard[0] = 3;
	gameCard[1] = 1;
	return 1;
}

int __cdecl gd_entries(unsigned char *player, int empty)
{
	int i, result;
	char **line;

	if (gd.on)
		memcpy(gameFiles, gd_files[ownerOf(playerOf(player))], sizeof(gd_file) * GD_FILES);
	result = gameEntries(player, empty);
	if (gd.on)
		for (i = 0; i < GD_FILES; i++) {                    /* the names stay on the screen when somebody else's list is there */
			line = (char **)(LINES + (playerOf(player) * 9 + i) * 36);
			if (*line == gameFiles[i].name)
				*line = gd_files[ownerOf(playerOf(player))][i].name;
		}
	return result;
}

/* may this player take that file? Not one that another player of the same console has. In place of 0x75F50, which takes ecx and edi */
static int __cdecl freeFile(unsigned char *player, int file)
{
	unsigned char *other;
	int i;

	for (i = 0; i < GD_PLAYERS; i++) {
		other = (unsigned char *)PLAYERS + i * PLAYER;
		if (other != player && *(int *)(other + 0xE8) && *(int *)(other + 0x613C) == file && (!gd.on || ownerOf(i) == ownerOf(playerOf(player))))
			return 0;
	}
	return 1;
}

__declspec(naked) void gd_freeFile(void)
{
	__asm {
		push edx
		push edi
		push ecx
		call freeFile
		add esp, 8
		pop edx
		ret
	}
}

static int __cdecl usedFile(unsigned char *player)
{
	int file = *(int *)(player + 0x6138);

	return gd.on ? gd_files[ownerOf(playerOf(player))][file & 7].used : gameFiles[file].used;
}

/* in place of: mov edx,[eax+ecx+0xBCDF00], the player in ebp */
__declspec(naked) void gd_usedFile(void)
{
	__asm {
		push eax
		push ecx
		push ebp
		call usedFile
		add esp, 4
		mov edx, eax
		pop ecx
		pop eax
		push 7852Dh
		ret
	}
}

int __cdecl gd_addFile(int port, int slot, int file, const char *name, int used, int level)
{
	gd_file *f;

	if (!gd.on)
		return gameAddFile(port, slot, file, name, used, level);
	f = &gd_files[ownerOf(playerOf(name))][file & 7];
	memcpy(f->name, name, 8);
	f->used = used;
	f->level = level;
	return 1;
}

static void give(int player, const unsigned char *data, int ok)
{
	unsigned char m[4 + GD_PART];
	int i, k, n;

	for (i = 0; i < GD_PARTS; i++) {
		n = min(GD_PART, GD_SAVE - i * GD_PART);
		m[0] = 'S';
		m[1] = (unsigned char)player;
		m[2] = (unsigned char)i;
		m[3] = (unsigned char)ok;
		memcpy(m + 4, data + i * GD_PART, n);
		for (k = 0; k < GD_CONSOLES; k++)
			for (;;) {
				int done;

				gd_lock();
				done = k == gd_all.me || !gd_all.c[k].here || gd_all.c[k].gone || online_np_send(&gd_netplay, k, 1, m, 4 + n);
				gd_unlock();
				if (done)
					break;
				Sleep(2);                           /* too much is on its way */
			}
	}
}

void gd_saveSaid(int slot, const unsigned char *m, int size)
{
	int i = m[2];

	if (m[1] >= GD_PLAYERS || gd_all.seat[m[1]].console != slot || i >= GD_PARTS || size != 4 + min(GD_PART, GD_SAVE - i * GD_PART))
		return;
	memcpy(come[m[1]].data + i * GD_PART, m + 4, size - 4);
	come[m[1]].ok = m[3];
	come[m[1]].parts++;
}

int __cdecl gd_load(unsigned char *save, int file)
{
	int player = playerOf(save - SAVE), owner = ownerOf(player), since = GetTickCount(), ok;

	if (!gd.on || gd_start.role == GD_ALONE)
		return gameLoad(save, file);
	if (owner == gd_all.me) {
		ok = gameLoad(save, file) != 0;
		give(player, save, ok);
		return ok;
	}
	while (come[player].parts < GD_PARTS) {
		if (gd_all.c[owner].gone)
			return 0;
		gd_stall(GetTickCount() - since);
		Sleep(2);
	}
	come[player].parts = 0;
	memcpy(save, come[player].data, GD_SAVE);
	return come[player].ok;
}

unsigned char __cdecl gd_save(unsigned char *save, int file)
{
	if (!gd.on || gd_start.role == GD_ALONE)
		return gameSave(save, file);
	if (ownerOf(playerOf(save - SAVE)) == gd_all.me && !gameSave(save, file))
		gd_saveFailed = 1;                                  /* for the others it went well: the games stay the same */
	return 1;
}

/* what the game asks before it saves: everybody has to get the same answer */
unsigned char __cdecl gd_create(int port, int slot)
{
	return gd.on ? (unsigned char)gd_list() : gameCreate(port, slot);
}
int __cdecl gd_freeBytes(int port, int slot) { return gd.on ? 0x1000000 : gameFreeBytes(port, slot); }
int __cdecl gd_possible(void)
{
	if (!gd.on)
		return gamePossible();
	gd_list();
	return 0;
}

/* the options are those of a new game: everybody's own would not be the same */
int __cdecl gd_options(int port, int slot) { return gd.on ? 0 : gameOptions(port, slot); }
