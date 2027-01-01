/* Gauntlet Dark Legacy DX */
#ifndef GD_H
#define GD_H
#include "online_net.h"

#define GD_PLAYERS 4
#define GD_FRAME 34                         /* milliseconds: what the game itself waits for */

typedef struct gd_pad
{
	unsigned short buttons;
	unsigned char analog[8];
	short lx, ly, rx, ry;
} gd_pad;                                   /* XINPUT_GAMEPAD */

typedef struct gd_state
{
	int on;                                 /* all consoles calculate the same: time and controllers are ours. Never changes after the start */
	int step;                               /* how often the game has looked at its controllers */
	unsigned int ms;                        /* the game's clock */
	int mask;                               /* the controllers that are plugged in, for the game */
	gd_pad pads[GD_PLAYERS];                /* what they do in this step */
} gd_state;
extern gd_state gd;
extern int gd_build;

/* gd_start.c. Online Play starts the game anew: only then all consoles begin with the same memory. The kernel keeps a page of ours over that */
enum { GD_NORMAL, GD_HOST, GD_JOIN, GD_ALONE };     /* how this start was meant; GD_ALONE is for tests: the same as online, without anybody */
typedef struct gd_ticket { char magic[8]; int role; char code[NP_CODE_SIZE + 1]; } gd_ticket;
extern gd_ticket gd_start;
void gd_again(int role, const char *code);  /* does not come back */

/* gd_pads.c */
int gd_localPads(gd_pad pads[GD_PLAYERS]);  /* what is plugged into this console; the mask. Only while gd.on */
int gd_buttons(const gd_pad *p);            /* UP.. of gd_draw.h */

/* gd_room.c: the room, on a thread of its own */
enum { GD_OFF, GD_STARTING, GD_ENTERING, GD_INSIDE, GD_FAILED };
#define GD_LOST 2001                        /* the server went away while the room was open */
typedef struct gd_roomState
{
	volatile int state;                     /* GD_OFF.. */
	volatile int error;                     /* np_error; 1000 + an online_net state; 2000 no memory; GD_LOST */
	int slot;                               /* 0: this console opened it */
	char code[NP_CODE_SIZE + 1];
	int polls;
	char server[64];                        /* "": the address below */
	unsigned char address[4];
	int port;
} gd_roomState;
extern gd_roomState gd_room;
extern netplay gd_netplay;
void gd_lock(void);
void gd_unlock(void);
void gd_roomInit(void);
void gd_roomStop(int bye);                     /* before the console starts something else */

/* gd_lock.c: who is there, and every console's controllers for every step. Everything with the lock held, but gd_exchange */
#define GD_CONSOLES 4
#define GD_NAME 20
typedef struct gd_console
{
	int here;                               /* in the room */
	int gone;                               /* left during the game */
	int seats;                              /* how many play on it, 1..4 */
	int heard;                              /* its controllers are known for every step below this */
	int acked;                              /* it has ours for every step below this */
	int rtt, direct;
	char name[GD_NAME];
} gd_console;
typedef struct gd_party
{
	int begun;                              /* the game runs */
	int me, given, delay;                   /* given: ours are in for every step below */
	gd_console c[GD_CONSOLES];
	struct { signed char console, pad; } seat[GD_PLAYERS];      /* whose is the game's controller n; console -1: nobody's */
	int apart;                              /* the first step after which two consoles were not the same; 0 never */
	int apartAt, apartWith;
	int alone;                              /* the others went on without this console: 1, 2 when the player was told */
	int waited, longest;                    /* ms spent waiting for others; the longest */
	int sent, received;
} gd_party;
extern gd_party gd_all;
void gd_peerJoined(int slot);
void gd_peerLeft(int slot);
void gd_peerSaid(int slot, const unsigned char *data, int size);
void gd_lockTurn(void);                     /* every turn of the room's thread */
void gd_seats(int seats);                   /* how many play here */
int gd_begin(void);                         /* the host: now. 0: not yet possible */
void gd_exchange(void);                     /* the game's thread, once a step: fills gd.pads and gd.mask */

/* gd_friends.c */
typedef struct gd_socialState {
	volatile int wanted, asked, file, again;                    /* file: 1 to be read, 2 read; again: look for an account once more */
	volatile int state, tried;              /* SOCIAL_.. */
	char name[GD_NAME];                     /* this player's: of the account, or what the Xbox is called */
	int testPort;                           /* tests: the store is here, nothing runs without it */
	unsigned char testAddress[4];
	char testKey[161];
} gd_socialState;
extern gd_socialState gd_social;
#define GD_NOTE_W 380
#define GD_NOTE_H 48
void gd_socialFile(void);                   /* the room's thread, before it takes the lock */
void gd_socialNet(void);                    /* and with it */
void gd_socialBye(void);                     /* friends see at once that this player is gone */
void gd_socialStep(void);                   /* the game's thread, once a frame */
int gd_canInvite(void);
void gd_friendsOpen(void);
void gd_friendsInput(int b);
void gd_friendsDraw(void);
unsigned int gd_friendsShows(void);
int gd_noteShows(void);
void gd_noteDraw(int x, int y);
void gd_note(const char *head, const char *text);
/* gd_score.c */
typedef struct gd_scoreState { char level[4]; int from, won, told; } gd_scoreState;       /* "g1", "" in the tower; the step it began with; how many levels the store was told of */
extern gd_scoreState gd_score;
void gd_scoreStep(void);
char *gd_place(char *text, int size);       /* where the heroes are, in words */
/* gd_update.c */
#ifndef GD_VERSION
#define GD_VERSION "6"                      /* version in recomp.ini, and the tag of the release: build-6 */
#endif
extern char gd_updateNew[];                 /* the version that is out, "" when this is the newest one or nobody knows */
void gd_updateNet(void);
void gd_updateStep(void);
void gd_updateOpen(void);
void gd_updateInput(int b);
void gd_updateDraw(void);
unsigned int gd_updateShows(void);
#define GD_BLADE_X 314                      /* where its edge is furthest to the left */
#define GD_BLADE_W (640 - GD_BLADE_X)
#define GD_BLADE_BEND 26
int gd_bladeOut(void);
int gd_bladeBend(int y);

/* gd_saves.c */
#define GD_FILES 8
#define GD_SAVE 0x2A74
#define GD_PART 1000
#define GD_PARTS ((GD_SAVE + GD_PART - 1) / GD_PART)
typedef struct gd_file { int used, level; char name[8]; } gd_file;     /* used: 0, and -1 when it is free */
extern gd_file gd_files[GD_CONSOLES][GD_FILES];
extern volatile int gd_saveFailed;
void gd_savesRead(gd_file files[GD_FILES]);
void gd_saveSaid(int slot, const unsigned char *data, int size);

/* gd_screens.c */
int gd_title(void);                         /* the title or its menu is there */
void gd_gamePads(gd_pad pads[GD_PLAYERS], int mask);        /* online: what the player does with our pages is not for the game */
void gd_lobby(void);                        /* before the first step: until the game begins, or the console starts anew */
void gd_titlePad(gd_pad *p);                /* what a controller of this console does while the game runs alone: ours or the game's? */
void gd_picture(void);                      /* just before a frame is shown */
void gd_pictureNext(void);                  /* and the first thing after it */
char *gd_number(char *s, int n);            /* n >= 0, in letters; s */
void gd_stall(int ms);                      /* waiting for others, for so long */

/* gd_step.c */
#ifdef GD_TEST
typedef struct gd_press { int from, to, pad; gd_pad what; } gd_press;
typedef struct gd_testState
{
	volatile int limit;                     /* the step that must not begin yet */
	volatile int waiting;                   /* it stands there */
	volatile int count;
	int fast;                               /* no waiting at the end of a frame */
	int mask;                               /* this console's controllers are those of the script */
	volatile int wanted;                    /* GD_HOST..: start anew that way */
	char code[16];
	volatile int begin;                     /* the host's START in the lobby; a number: as soon as so many are there */
	gd_press script[256];
} gd_testState;
extern gd_testState gd_test;
#endif
#endif
