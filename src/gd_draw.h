/* gd_draw.c: boxes and letters over the game's picture, made from the game's own parchment, stone and font */
#ifndef GD_DRAW_H
#define GD_DRAW_H
enum { UP = 1, DOWN = 2, LEFT = 4, RIGHT = 8, YES = 16, NO = 32, GO = 64, OTHER = 128 };
enum { CLOSED, MENU, CODE, LEAVE, FRIENDS, NAME, READ, WRITE, TYPE, UPDATE };      /* our pages, gd_screens.c: online play, a room's code, out of the game; friends, a name, a message, a ready one, one to type; a newer build */
void gd_open(int which);
int gd_opened(void);
#define WHITE 0xFFFFFFFF
#define PALE 0xFFE8C890
#define YELLOW 0xFFFFD860
#define RED 0xFFFF8060
#define GREEN 0xFF80E880
#define BAR 0xFF2C100A                      /* boxes: a line of a list, the one that is chosen, what is written on that */
#define BAR_ON 0xFFF8E8C0
#define BAR_ON_INK 0xFF401008
#define BAR_ON_PALE 0xFF804020
#define FIELD 0xFF1C0806                    /* where something is typed, and its edge */
#define EDGE 0xFF906030
#define EDGE_ON 0xFFF0C060
#define GD_LINES 360                        /* more than any sheet has */
#define GD_PIECES 200
typedef struct gd_piece { short x, y, w, h; } gd_piece;
typedef struct gd_sheet {
	unsigned char *memory;
	unsigned int drawn;                     /* what it shows, in short; 0: nothing yet */
	int hidden;                             /* frames without it */
	int line;                               /* points of a line in its memory; 0: as most have */
	int pieces;                             /* on parchment: what is not cut off at its edges */
	gd_piece piece[GD_PIECES];
} gd_sheet;
void gd_ownPictures(int on);                 /* the lobby has them before the game does; 0: enough of it */
void gd_rest(gd_sheet *s);                  /* it is not shown in this frame */
int gd_ready(gd_sheet *s, int lines);       /* it is; 0: no memory */
void gd_paint(gd_sheet *s, int x, int y);   /* what follows is drawn on it; x, y: its place in the picture */
void gd_painted(void);
void gd_show(const gd_sheet *s, int x, int y, int w, int h, int front);      /* front: into the picture that is seen now */
void gd_showBlade(const gd_sheet *s, int out);                               /* it lies at the right edge, and so far beyond it */
void gd_blankBlade(const gd_sheet *s);      /* where it was */
void gd_edge(int x);                        /* no letters further to the right (a page says so itself) */
void gd_box(int x, int y, int w, int h, unsigned int colour);
void gd_panel(int x, int y, int w, int h);
enum { SMALL, LARGE, PLAIN };               /* PLAIN: as large, no two letters look alike. For codes */
int gd_width(int large, const char *s);
void gd_draw(int large, int x, int y, const char *s, unsigned int colour);
void gd_face(const unsigned char *data, int x, int y, int size);       /* a picture of the store's, up to 64 wide */
unsigned int gd_nameInk(unsigned int colour);                          /* somebody's own colour, so that it can be read on what the page is made of */
void gd_middle(int large, int x, int w, int y, const char *s, unsigned int colour);       /* smaller where it would not fit */
void gd_head(int x, int w, int y, const char *s, unsigned int colour);      /* the top line of a page */
#endif
