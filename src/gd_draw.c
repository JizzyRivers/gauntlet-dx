#include <xtl.h>
#include "gd.h"
#include "gd_letters.h"
#include "gd_draw.h"
#include "online_store.h"

#define LINE 512                            /* points of a line in our memory, where a sheet does not say otherwise */
#define LINE_OF(s) ((s)->line ? (s)->line : LINE)
#define gameDevice (*(DWORD ***)0xD0170)    /* its first two: the end of the commands written, and how far they may go */
#define gameQueueSize (*(DWORD *)0xD07D4)
#define gameMakeSpace ((DWORD *(__stdcall *)(DWORD, DWORD))0xC6250)
#define gameBuffers ((D3DSurface **)((char *)gameDevice + 0x207C))       /* the one drawn on, the one seen */

void *__stdcall MmAllocateContiguousMemory(DWORD);
void __stdcall MmFreeContiguousMemory(void *);

#define SIDE 20                             /* the parchment is that much larger than the page on it */
#define ROLL 24
#define PAPER 150                           /* lower ones are of stone */

static unsigned int *picture = NULL;
static int line = LINE;
static gd_sheet *sheet = NULL;

/* ---- the game's own pictures, as they lie in its memory: only looked at, so the games of all consoles stay the same ---- */

typedef struct gd_look {
	const unsigned char *points;            /* a byte each, or half a one */
	int w, h, half;
	unsigned int colours[256];
} gd_look;

typedef struct gd_mark { int letter, w, x, y; } gd_mark;        /* of its fonts, up to a letter 0 */

#define AT(p, o) (*(unsigned char **)((p) + (o)))
#define NUMBER(p, o) (*(int *)((p) + (o)))
#define SHORT(p, o) (*(unsigned short *)((p) + (o)))

static int there(const void *p) { unsigned int a = (unsigned int)p & 0x7FFFFFFF; return a >= 0x10000 && a < 0x08000000; }

static gd_look paper, stone, frame, left, right, button[4];
static struct { gd_look look; const gd_mark *marks[128]; int lines; } font[2];      /* the one for everything, and the plain one that heroes are named with: for codes */
static int native = 0;                      /* 1: all of them are there */
static int edge = 0;                        /* where a page ends on the right */

/* before its first step the game has not loaded them yet: then we read the same files, only for the lobby */
static unsigned char *own = NULL;
enum { OBJECTS = 0x8000, PIXELS = 0x120000, MARKS = 0x1000 };

static int load(const char *name, unsigned char *to, DWORD most)
{
	HANDLE f = CreateFile(name, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
	DWORD n = 0;

	if (f == INVALID_HANDLE_VALUE)
		return 0;
	if (!ReadFile(f, to, most, &n, NULL))
		n = 0;
	CloseHandle(f);
	return n > 0;
}

void gd_ownPictures(int on)
{
	unsigned char *p;

	if (on && !own && (p = (unsigned char *)MmAllocateContiguousMemory(OBJECTS + PIXELS + MARKS)) != NULL) {
		memset(p, 0, OBJECTS + PIXELS + MARKS);
		if (load("D:\\STATIC\\OBJECTS.PS2", p, OBJECTS) && load("D:\\STATIC\\XBXtextures.ps2", p + OBJECTS, PIXELS)
		 && load("D:\\FONTS\\FONT32.FNT", p + OBJECTS + PIXELS, MARKS / 2 - 16)
		 && load("D:\\FONTS\\INITIALS.FNT", p + OBJECTS + PIXELS + MARKS / 2, MARKS / 2 - 16))
			own = p;
		else
			MmFreeContiguousMemory(p);
	} else if (!on && own) {
		MmFreeContiguousMemory(own);
		own = NULL;
	}
}

static int look(gd_look *to, const char *name)
{
	unsigned char *p = *(unsigned char **)0x14EAAC, *model, *t;
	int i, k, c;
	unsigned int v;

	if (own)
		model = own;
	else if (!there(p) || !there(p = AT(p, 0x30)) || NUMBER(p, 0) < 1 || NUMBER(p, 0x10) || !there(model = AT(p, 4)))
		return 0;                                       /* the pictures that are always there: its first model */
	k = own ? (int)own : 0;                             /* in the file: from its start */
	for (i = NUMBER(model, 0x50), p = AT(model, 0x60) + k; ; i--, p += 0x24) {
		if (i <= 0 || !there(p))
			return 0;
		if (!strncmp((char *)p, name, 30))
			break;
	}
	i = SHORT(p, 0x1E);
	if (i >= NUMBER(model, 0x48) || !there(t = AT(model, 0x58) + k + i * 0x40) || !there(p = AT(t, 0x0C) + (own ? k + OBJECTS : 0)))
		return 0;
	to->w = SHORT(t, 0x16);
	to->h = SHORT(t, 0x18);
	k = NUMBER(t, 0x20) >> 20 & 63;
	if ((k != 0x13 && k != 0x14) || to->w < 8 || to->h < 8 || to->w > 256 || to->h > 256)
		return 0;
	to->half = k == 0x14;
	if (!(NUMBER(t, 0x24) >> 5 & 0x3FFF)) {             /* without colours: how much of a letter is there */
		to->points = p;
		return to->half;
	}
	for (i = 0; i < (to->half ? 16 : 256); i++) {
		c = to->half ? i : (i & 0xE7) | (i & 8) << 1 | (i & 16) >> 1;
		v = ((unsigned int *)p)[c];
		k = (int)(v >> 24) * 2;
		to->colours[i] = (unsigned int)(k > 255 ? 255 : k) << 24 | (v & 255) << 16 | (v & 0xFF00) | (v >> 16 & 255);
	}
	to->points = p + (to->half ? 256 : 1024);
	return 1;
}

static int point(const gd_look *l, int x, int y)
{
	int c;

	if (!l->half)
		return l->points[y * l->w + x];
	c = l->points[(y * l->w + x) >> 1];
	return x & 1 ? c >> 4 : c & 15;
}

static int lookFont(int n, const char *name, int lines, int at)
{
	unsigned char *p = *(unsigned char **)at;           /* the game's list of what is where on it */
	const gd_mark *m;
	int i;

	if (own)
		m = (gd_mark *)(own + OBJECTS + PIXELS + n * MARKS / 2 + 12);
	else if (!there(p) || !there(m = (gd_mark *)AT(p, 8)))
		return 0;
	if (!look(&font[n].look, name) || !font[n].look.half)
		return 0;
	font[n].lines = lines;
	memset(font[n].marks, 0, sizeof(font[n].marks));
	for (i = 0; i < 128 && m->letter > 0; i++, m++)
		if (m->letter < 128 && m->w > 0 && m->x >= 0 && m->y >= 0 && m->x + m->w <= font[n].look.w && m->y + lines <= font[n].look.h)
			font[n].marks[m->letter] = m;
	return font[n].marks['A'] && font[n].marks['Z'] && font[n].marks['9'];
}

static void lookAll(void)
{
	static const char *names[4] = { "BUTTON_X", "BUTTON_TRI", "BUTTON_O", "BUTTON_SQ" };        /* A, B, X, Y: it was a PlayStation's game first */
	int i;

	native = 0;
	for (i = 0; i < 4; i++)
		if (!look(&button[i], names[i]))
			return;
	native = look(&paper, "SCROLL_A") && !paper.half && look(&stone, "S4") && look(&frame, "S4_FRAME") && look(&left, "MARKER_LEFT") && look(&right, "MARKER_RIGHT")
	 && lookFont(0, "FONT32", 32, 0x134244) && lookFont(1, "INITIALS", 24, 0x134248);
}

static void lay(unsigned int *to, unsigned int c, int a)
{
	unsigned int o = *to;
	int b = 256 - (a += a >> 7);

	*to = 0xFF000000 | (((c & 0xFF00FF) * a + (o & 0xFF00FF) * b) >> 8 & 0xFF00FF) | (((c & 0x00FF00) * a + (o & 0x00FF00) * b) >> 8 & 0x00FF00);
}

/* a piece of a picture, smaller or larger: each point is the middle of four */
static void put(const gd_look *l, int sw, int sh, int x, int y, int w, int h)
{
	int i, j, k, a, r, g, b;
	unsigned int c;

	for (j = 0; j < h; j++)
		for (i = 0; i < w; i++) {
			for (a = r = g = b = k = 0; k < 4; k++) {
				c = l->colours[point(l, (i * 4 + 1 + (k & 1) * 2) * sw / (w * 4), (j * 4 + 1 + (k & 2)) * sh / (h * 4))];
				a += c >> 24;
				r += (c >> 16 & 255) * (c >> 24);
				g += (c >> 8 & 255) * (c >> 24);
				b += (c & 255) * (c >> 24);
			}
			if (a)
				lay(&picture[(y + j) * line + x + i], r / a << 16 | g / a << 8 | b / a, a / 4);
		}
}

/* its corners as they are, only what lies between is drawn out */
static int part(int i, int w, int of, int corner) { return i < corner ? i : i >= w - corner ? of - (w - i) : corner + (i - corner) * (of - 2 * corner) / max(w - 2 * corner, 1); }

static void slab(int x, int y, int w, int h)
{
	int i, j, sx, sy, corner = min(h / 2, 24);
	unsigned int c;

	for (j = 0; j < h; j++)
		for (i = 0; i < w; i++) {
			sx = part(i, w, frame.w, corner);
			sy = part(j, h, frame.h, corner);
			picture[(y + j) * line + x + i] = 0xFF000000 | stone.colours[point(&stone, (x + i) & 127, 4 + (j & 31))];
			c = frame.colours[point(&frame, sx, sy)];
			lay(&picture[(y + j) * line + x + i], c, c >> 24);
		}
}

static void parchment(int x, int y, int w, int h)
{
	int i, j, k, u, v, fu, fv, first, last, shift;
	unsigned int *to, c[4], one, two;
	static short lefts[GD_LINES], rights[GD_LINES];

	x -= SIDE;
	y -= ROLL;
	w += 2 * SIDE;
	h += 2 * ROLL;
	for (j = 0; j < h; j++) {
		to = picture + (y + j) * line + x;
		v = j * (255 << 8) / h;
		fv = v >> 4 & 15;
		v >>= 8;
		first = w;
		last = -1;
		for (i = 0; i < w; i++) {
			u = i * (255 << 8) / w;
			fu = u >> 4 & 15;
			u >>= 8;
			for (k = 0; k < 4; k++)
				c[k] = paper.colours[paper.points[(v + (k >> 1)) * 256 + u + (k & 1)]];
			if (c[(fu > 7) + (fv > 7) * 2] >> 31) {
				first = min(first, i);
				last = i;
			}
			/* two colours at a time: together the four weights are 256 */
			for (one = two = k = 0; k < 4; k++) {
				shift = (k & 1 ? fu : 16 - fu) * (k & 2 ? fv : 16 - fv);
				one += (c[k] & 0xFF00FF) * shift;
				two += (c[k] >> 8 & 255) * shift;
			}
			to[i] = 0xFF000000 | (one >> 8 & 0xFF00FF) | (two & 0xFF00);
		}
		lefts[j] = first;
		rights[j] = last + 1;
	}
	/* its torn edge: the chip copies only squares, so there is one for every few lines that end at the same place */
	for (sheet->pieces = j = 0; j < h; j = k) {
		for (first = lefts[j], last = rights[j], k = j + 1; k < h; k++) {
			if (max(first, lefts[k]) - min(first, lefts[k]) > 1 || max(last, rights[k]) - min(last, rights[k]) > 1)
				break;
			first = max(first, lefts[k]);
			last = min(last, rights[k]);
		}
		if (last <= first)
			continue;
		if (sheet->pieces == GD_PIECES) {               /* never seen: then the last one is a little too large */
			sheet->piece[GD_PIECES - 1].h = h - sheet->piece[GD_PIECES - 1].y;
			break;
		}
		sheet->piece[sheet->pieces].x = first;
		sheet->piece[sheet->pieces].y = j;
		sheet->piece[sheet->pieces].w = last - first;
		sheet->piece[sheet->pieces++].h = k - j;
	}
}

/* what our colours are on parchment: ink */
static unsigned int ink(unsigned int c)
{
	static const unsigned int t[][2] = {
		{ WHITE, 0xFF1E0A02 }, { PALE, 0xFF482206 }, { YELLOW, 0xFF8C1004 }, { RED, 0xFFB00404 }, { GREEN, 0xFF145C10 },
		{ BAR_ON_INK, 0xFFFFE8B0 }, { FIELD, 0xFFFFE8B0 }, { BAR_ON_PALE, 0xFFE8C080 } };
	int i;

	if (sheet && sheet->pieces)
		for (i = 0; i < sizeof(t) / sizeof(t[0]); i++)
			if (t[i][0] == c)
				return t[i][1];
	return c;
}

static unsigned int wash(unsigned int c)
{
	static const unsigned int t[][2] = {
		{ BAR, 0x38301408 }, { BAR_ON, 0xE0701408 }, { FIELD, 0xFFD9BB7C }, { EDGE, 0xFF7A5020 }, { EDGE_ON, 0xFF8C1004 }, { GREEN, 0xFF187818 }, { PALE, 0xFF482206 },
		{ 0xFF10A040, 0xFF70E060 } };
	int i;

	if (sheet && sheet->pieces)
		for (i = 0; i < sizeof(t) / sizeof(t[0]); i++)
			if (t[i][0] == c)
				return t[i][1];
	return c;
}

/* ---- the sheets that everything is drawn on ---- */

void gd_rest(gd_sheet *s)
{
	if (s->memory && ++s->hidden > 30) {                /* the chip has long finished with it */
		MmFreeContiguousMemory(s->memory);
		s->memory = NULL;
	}
}

int gd_ready(gd_sheet *s, int lines)
{
	s->hidden = 0;
	if (!s->memory) {
		s->memory = (unsigned char *)MmAllocateContiguousMemory(LINE_OF(s) * 4 * (lines + 2 * ROLL));
		s->drawn = 0;
	}
	return s->memory != NULL;
}

void gd_paint(gd_sheet *s, int x, int y)
{
	sheet = s;
	line = LINE_OF(s);
	s->pieces = 0;
	picture = (unsigned int *)s->memory - ((y - ROLL) * line + x - SIDE);
	lookAll();
}

void gd_painted(void)                       /* the chip reads the memory, not the processor's cache */
{
	sheet = NULL;
	__asm wbinvd
}

/* n pieces of it, each as far from x, y as it is from the sheet's own corner */
static void pieces(const gd_sheet *from, const gd_piece *k, int n, int x, int y, D3DSurface *to)
{
	DWORD **device = gameDevice, *p;
	int i;

	if (x + SIDE < 0 || y + ROLL < 0)
		return;
	for (i = 0; i < n; i++, k++) {
		p = device[0];
		if (p >= device[1])
			p = gameMakeSpace(gameQueueSize >> 1, gameQueueSize);
		if (!i) {
			p[0] = 0x00086308;                          /* where from, where to */
			p[1] = (DWORD)from->memory & 0x03FFFFFF;
			p[2] = to->Data;
			p[3] = 0x00086300;                          /* 32 bits a point, bytes a line of both */
			p[4] = 10;
			p[5] = ((to->Size >> 24) + 1) * 64 << 16 | LINE_OF(from) * 4;
			p += 6;
		}
		p[0] = 0x000C4300;                              /* corners and size: go */
		p[1] = k->y << 16 | k->x;
		p[2] = (y + k->y) << 16 | (x + k->x);
		p[3] = k->h << 16 | k->w;
		device[0] = p + 4;
	}
}

static D3DSurface *into(int front) { return gameDevice ? gameBuffers[front != 0] : NULL; }

void gd_show(const gd_sheet *from, int x, int y, int w, int h, int front)
{
	D3DSurface *to = into(front);
	gd_piece whole;

	if (!to)
		return;
	whole.x = SIDE;
	whole.y = ROLL;
	whole.w = w;
	whole.h = h;
	/* our places are for 640 x 480: with the 720p patch it goes in the middle */
	x += (int)((to->Size & 0xFFF) + 1 - 640) / 2 - SIDE;
	y += (int)((to->Size >> 12 & 0xFFF) + 1 - 480) / 2 - ROLL;
	pieces(from, from->pieces ? from->piece : &whole, from->pieces ? from->pieces : 1, x, y, to);
}

void gd_showBlade(const gd_sheet *from, int out)
{
	static gd_piece piece[GD_PIECES];
	D3DSurface *to = into(0);
	int y, n = 0, k, edge;

	if (!to)
		return;
	for (y = 0; y < 480 && n < GD_PIECES; y += k) {             /* one for every few lines whose edge is at the same place */
		edge = gd_bladeBend(y);
		for (k = 1; y + k < 480 && gd_bladeBend(y + k) == edge; k++)
			;
		if (out + edge >= GD_BLADE_W)
			continue;
		piece[n].x = SIDE + edge;
		piece[n].y = ROLL + y;
		piece[n].w = GD_BLADE_W - out - edge;
		piece[n++].h = k;
	}
	pieces(from, piece, n, (int)(to->Size & 0xFFF) + 1 - GD_BLADE_W + out - SIDE, (int)((to->Size >> 12 & 0xFFF) + 1 - 480) / 2 - ROLL, to);
}

/* Round its picture the game paints nothing, so the blade would leave a trail there: the place is made black again before the next frame is drawn.
With the lines above the blade on its sheet, which are black */
void gd_blankBlade(const gd_sheet *from)
{
	gd_piece black;
	D3DSurface *to = into(0);
	int y, left, top;

	if (!to)
		return;
	left = (int)(to->Size & 0xFFF) + 1 - GD_BLADE_W;
	top = (int)((to->Size >> 12 & 0xFFF) + 1 - 480) / 2;
	black.x = SIDE;
	black.y = 0;
	black.w = GD_BLADE_W;
	black.h = ROLL;
	for (y = 0; y < 480; y += ROLL)
		pieces(from, &black, 1, left - SIDE, top + y, to);
}

void gd_edge(int x) { edge = x; }

void gd_box(int x, int y, int w, int h, unsigned int colour)
{
	unsigned int *p;
	int i, a;

	colour = wash(colour);
	a = colour >> 24;
	for (; h > 0; h--, y++)
		for (p = picture + y * line + x, i = 0; i < w; i++)
			if (a == 255)
				p[i] = colour;
			else
				lay(&p[i], colour, a);
}

void gd_panel(int x, int y, int w, int h)
{
	int i, k;

	edge = x + w - 22;
	if (native) {
		if (h < PAPER)
			slab(x, y, w, h);
		else
			parchment(x, y, w, h);
		return;
	}
	gd_box(x, y, w, h, 0xFFD09840);
	gd_box(x + 2, y + 2, w - 4, h - 4, 0xFF60340C);
	for (i = 4; i < h - 4; i++) {                       /* from red to nearly black, as old leather */
		k = 256 * (h - i) / h;
		gd_box(x + 4, y + i, w - 8, 1, 0xFF000000 | (28 + (68 * k >> 8)) << 16 | (8 + (30 * k >> 8)) << 8 | (8 + (12 * k >> 8)));
	}
}

/* ---- letters: the game's own, 32 lines high, made smaller. It has none for some signs; those are ours, as is everything while its own are not there yet ---- */

#define ICON 20

static const gd_letter *letter(int large, char c) { return &(large ? &gd_large : &gd_small)->letters[c < 32 || c > 126 ? '?' - 32 : c - 32]; }

static int size(int large) { return large > 1 ? 256 : large ? 208 : 138; }    /* in 256ths */

/* "A  Choose": the button itself. 0..3, or -1 */
static int isButton(const char *s, const char *from)
{
	const char *b = strchr("ABXY", *s);

	return native && *s && b && s[1] == ' ' && s[2] == ' ' && (s == from || s[-1] == ' ') ? b - "ABXY" : -1;
}

static int step(int large, int scale, const char *s, const char *from)      /* in 256ths of a point */
{
	const gd_mark *m;

	if (!native)
		return letter(large, *s)->step << 8;
	if (isButton(s, from) >= 0)
		return (ICON - 2) << 8;
	if (*s == ' ')
		return 9 * scale;
	m = font[large > 1].marks[*s & 127];
	return m ? m->w * scale + 128 : letter(large, *s)->step * 256 * scale / size(large);
}

static int width(int large, int scale, const char *s)
{
	const char *from = s;
	int w = 0;

	for (; *s; s++)
		w += step(large, scale, s, from);
	return (w + 255) >> 8;
}

int gd_width(int large, const char *s) { return width(large, size(large), s); }

static void ours(const gd_letter *l, int x, int y, unsigned int colour)
{
	const unsigned char *b = gd_shades + l->at;
	int i, j;

	for (j = 0; j < l->h; j++)
		for (i = 0; i < l->w; i++, b++)
			if (*b)
				lay(&picture[(y + l->y + j) * line + x + l->x + i], colour, *b);
}

/* x in 256ths */
static void theirs(int f, const gd_mark *m, int x, int y, int scale, unsigned int colour)
{
	int i, j, k, a, sx, sy, w = ((m->w * scale + 255) >> 8) + 1, h = (font[f].lines * scale + 255) >> 8, back = 65536 / scale, off = x & 255;

	for (x >>= 8, j = 0; j < h; j++)
		for (i = 0; i < w; i++) {
			for (a = k = 0; k < 9; k++) {
				sx = ((i * 256 - off + 43 + k % 3 * 85) * back) >> 16;
				sy = ((j * 256 + 43 + k / 3 * 85) * back) >> 16;
				if (sx >= 0 && sx < m->w && sy < font[f].lines)
					a += point(&font[f].look, m->x + sx, m->y + sy);
			}
			if (a) {
				a = a * 17 * 5 / 36;                        /* a little stronger: small letters are thin */
				lay(&picture[(y + j) * line + x + i], colour, a > 255 ? 255 : a);
			}
		}
}

static void draw(int large, int scale, int x, int y, const char *s, unsigned int colour)
{
	const char *from = s;
	int at = x << 8, k;

	colour = ink(colour);
	for (; *s; at += step(large, scale, s, from), s++)
		if ((k = isButton(s, from)) >= 0)
			put(&button[k], 32, 32, at >> 8, y - 1, ICON, ICON);
		else if (native && font[large > 1].marks[*s & 127])
			theirs(large > 1, font[large > 1].marks[*s & 127], at, y, scale, colour);
		else if (*s != ' ')
			ours(letter(large, *s), at >> 8, y, colour);
}

/* too long for w: smaller letters */
static int fit(int large, int w, const char *s, int *y)
{
	int scale = size(large), n = width(large, scale, s);

	if (native && n > w && w > 0) {
		scale = scale * w / n;
		*y += (size(large) - scale) * 32 / 512;
	}
	return scale;
}

void gd_draw(int large, int x, int y, const char *s, unsigned int colour)
{
	int scale = fit(large, edge - x, s, &y);

	draw(large, scale, x, y, s, colour);
}

void gd_face(const unsigned char *data, int x, int y, int size) { online_social_face_draw(data, picture + y * line + x, line, size); }

/* on parchment the same colour as dark ink */
unsigned int gd_nameInk(unsigned int c)
{
	return sheet && sheet->pieces ? 0xFF000000 | (c >> 16 & 255) * 3 / 10 << 16 | (c >> 8 & 255) * 3 / 10 << 8 | (c & 255) * 3 / 10 : c;
}

void gd_middle(int large, int x, int w, int y, const char *s, unsigned int colour)
{
	int scale = fit(large, w > 100 ? w - 24 : w, s, &y);

	draw(large, scale, x + (w - width(large, scale, s)) / 2, y, s, colour);
}

void gd_head(int x, int w, int y, const char *s, unsigned int colour)
{
	int n = gd_width(1, s);

	gd_middle(1, x, w, y, s, colour);
	if (native && n < w - 130) {
		put(&left, 74, 48, x + (w - n) / 2 - 50, y + 2, 40, 26);
		put(&right, 74, 48, x + (w + n) / 2 + 10, y + 2, 40, 26);
	}
}
