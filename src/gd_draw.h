/* gd_draw.c: our own boxes and letters, over the game's picture */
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
#define UNDER 0xFF401810                    /* the panel's middle */
#define TOP 0xFF5C2414
#define BOTTOM 0xFF240C0A
typedef struct gd_sheet {
	unsigned char *memory;
	unsigned int drawn;                     /* what it shows, in short; 0: nothing yet */
	int lines, hidden;                      /* hidden: frames without it */
} gd_sheet;
void gd_rest(gd_sheet *s);                  /* it is not shown in this frame */
int gd_ready(gd_sheet *s, int lines);       /* it is; 0: no memory */
void gd_paint(gd_sheet *s, int x, int y);   /* what follows is drawn on it; x, y: its place in the picture */
void gd_painted(void);
void gd_show(const gd_sheet *s, int x, int y, int w, int h, int front);      /* front: into the picture that is seen now */
void gd_box(int x, int y, int w, int h, unsigned int colour);
void gd_panel(int x, int y, int w, int h);
int gd_width(int large, const char *s);
void gd_draw(int large, int x, int y, const char *s, unsigned int colour, unsigned int under);
void gd_middle(int large, int x, int w, int y, const char *s, unsigned int colour, unsigned int under);
#endif
