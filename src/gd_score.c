/* Where the heroes are, and what they did in a level: told to the store when the level is over (netplay's docs, SOCIAL). Everybody sends the same table */
#include <xtl.h>
#include "gd.h"
#include "online_store.h"

#define gameMode (*(int *)0xBD4D60)
#define PLAY 0x4010
#define VICTORY 0x4011
#define STATS 0x4016
#define gameRealm (*(int *)0x135594)
#define gameLevel (*(char **)0x13563C)      /* its data: +8 "G1", +0x14 "Fields" */
#define PLAYER(i) (0xBB4F60 + (i) * 0x6140)
#define PLAYS(p) (*(int *)((p) + 0xE8))
#define EXP(p) (*(int *)((p) + 0x3664))
#define COUNTS(p) ((int *)((p) + 0xBE4 + 0x190 + *(int *)((p) + 0xC) * 28))        /* enemies, generals, golems, bosses, generators, gold, time */

typedef struct counts { int here, exp, kills, bosses, nests, gold; } counts;

gd_scoreState gd_score = { 0 };
static counts first[GD_PLAYERS] = { 0 }, last[GD_PLAYERS] = { 0 };

static const char *realms[13] = { "Castle Stronghold", "Mountain Kingdom", "Desert Lands", "Forest Realm", "Desecrated Temple", "Underworld", "Forsaken Province",
	"Battlefields", "Ice Domain", "Dream World", "Sky Dominion", "Tower", "Secret Realm" };

static void put(char *to, int size, const char *s)
{
	int n = strlen(to);

	while (*s && n < size - 1)
		to[n++] = *s++;
	to[n] = 0;
}

/* a level where one can win something: not the tower, and not the title's shows */
static const char *level(void)
{
	const char *l = gameLevel;

	return (unsigned int)gameRealm < 13 && gameRealm != 11 && l && l[8] >= 'A' && l[8] <= 'Z' && l[9] >= '0' && l[9] <= '9' ? l : NULL;
}

char *gd_place(char *text, int size)
{
	const char *l = level();

	text[0] = 0;
	if (gameMode & 0x8000 || gameMode < 0x400C)
		put(text, size, "choosing heroes");
	else {
		put(text, size, (unsigned int)gameRealm < 13 ? realms[gameRealm] : "Tower");
		if (l) {
			put(text, size, ", ");
			put(text, size, l[0x14] ? l + 0x14 : "the Guardian");
		}
	}
	return text;
}

static void look(counts *c)
{
	const int *n;
	int i, p;

	for (i = 0; i < GD_PLAYERS; i++) {
		p = PLAYER(i);
		if (!PLAYS(p))                                          /* (what somebody did who is gone stays as it was) */
			continue;
		n = COUNTS(p);
		c[i].here = 1;
		c[i].exp = EXP(p);
		c[i].kills = n[0] + n[1] + n[2];
		c[i].bosses = n[3];
		c[i].nests = n[4];
		c[i].gold = n[5];
	}
}

static void tell(void)
{
	static char text[GD_PLAYERS][96];
	const char *lines[GD_PLAYERS];
	struct { char code[16]; int step, build; } match;
	char id[33], number[12];
	const char *p;
	int i, n, own = -1;

	for (i = 0; i < GD_PLAYERS; i++) {
		text[i][0] = 0;
		lines[i] = text[i];
		if (!first[i].here || !last[i].here)
			continue;
		if (own < 0 && gd_all.seat[i].console == gd_all.me)
			own = i;
#define STAT(word, field) put(text[i], sizeof(text[i]), word); put(text[i], sizeof(text[i]), gd_number(number, max(last[i].field - first[i].field, 0)))
		STAT("score=", exp);
		STAT(",kills=", kills);
		STAT(",bosses=", bosses);
		STAT(",nests=", nests);
		STAT(",gold=", gold);
	}
	if (own < 0)
		return;
	memset(&match, 0, sizeof(match));                           /* the code is known to the players alone */
	for (n = 0, p = gd_room.code; *p && n < 15; p++)
		if (*p != '-')
			match.code[n++] = *p;
	match.step = gd_score.from;
	match.build = gd_build;
	online_social_match_id(id, &match, sizeof(match));
	gd_lock();
	online_social_match(&online_store, id, "level", gd_score.level, gd_score.won, (gd.step - gd_score.from) * GD_FRAME / 1000, own, lines, GD_PLAYERS);
	gd_unlock();
	gd_score.told++;
}

/* once a step. A level begins with its first step of play and is over when another one, or the tower, is there; it is won when the game shows its victory or
the numbers of it */
void gd_scoreStep(void)
{
	const char *l = level();
	int i;

	if (!gd.on || !gd_all.begun)
		return;
	if (gd_score.level[0]) {
		if (gameMode == VICTORY || gameMode == STATS)
			gd_score.won = 1;
		if (gameMode == PLAY && (!l || l[8] + 32 != gd_score.level[0] || l[9] != gd_score.level[1])) {
			tell();
			gd_score.level[0] = 0;
		} else if (l)
			look(last);
	}
	if (!gd_score.level[0] && gameMode == PLAY && l) {
		memset(first, 0, sizeof(first));
		memset(last, 0, sizeof(last));
		look(first);
		gd_score.level[0] = (char)(l[8] + 32);
		gd_score.level[1] = l[9];
		gd_score.level[2] = 0;
		gd_score.from = gd.step;
		gd_score.won = 0;
	} else if (gd_score.level[0])
		for (i = 0; i < GD_PLAYERS; i++)
			if (!first[i].here && PLAYS(PLAYER(i))) {                   /* came in later */
				counts now[GD_PLAYERS] = { 0 };

				look(now);
				first[i] = now[i];
			}
}
