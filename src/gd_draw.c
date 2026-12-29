#include <xtl.h>
#include "gd.h"
#include "gd_letters.h"
#include "gd_draw.h"

#define LINE 512                            /* points of a line in our memory */
#define gameDevice (*(DWORD ***)0xD0170)    /* its first two: the end of the commands written, and how far they may go */
#define gameQueueSize (*(DWORD *)0xD07D4)
#define gameMakeSpace ((DWORD *(__stdcall *)(DWORD, DWORD))0xC6250)
#define gameBuffers ((D3DSurface **)((char *)gameDevice + 0x207C))       /* the one drawn on, the one seen */

void *__stdcall MmAllocateContiguousMemory(DWORD);
void __stdcall MmFreeContiguousMemory(void *);

static unsigned int *picture = NULL;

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
		s->memory = (unsigned char *)MmAllocateContiguousMemory(LINE * 4 * lines);
		s->drawn = 0;
		s->lines = lines;
	}
	return s->memory != NULL;
}

void gd_paint(gd_sheet *s, int x, int y) { picture = (unsigned int *)s->memory - (y * LINE + x); }

void gd_painted(void) { __asm wbinvd }      /* the chip reads the memory, not the processor's cache */

void gd_show(const gd_sheet *from, int x, int y, int w, int h, int front)
{
	DWORD **device = gameDevice, *p;
	D3DSurface *to;

	if (!device || !(to = gameBuffers[front != 0]))
		return;
	p = device[0];
	if (p >= device[1])
		p = gameMakeSpace(gameQueueSize >> 1, gameQueueSize);
	p[0] = 0x00086308;                                  /* where from, where to */
	p[1] = (DWORD)from->memory & 0x03FFFFFF;
	p[2] = to->Data;
	p[3] = 0x00086300;                                  /* 32 bits a point, bytes a line of both */
	p[4] = 10;
	p[5] = ((to->Size >> 24) + 1) * 64 << 16 | LINE * 4;
	p[6] = 0x000C4300;                                  /* corners and size: go */
	p[7] = 0;
	p[8] = y << 16 | x;
	p[9] = h << 16 | w;
	device[0] = p + 10;
}

void gd_box(int x, int y, int w, int h, unsigned int colour)
{
	unsigned int *p;
	int i;

	for (; h > 0; h--, y++)
		for (p = picture + y * LINE + x, i = 0; i < w; i++)
			p[i] = colour;
}

void gd_panel(int x, int y, int w, int h)
{
	int i, k;

	gd_box(x, y, w, h, 0xFFD09840);
	gd_box(x + 2, y + 2, w - 4, h - 4, 0xFF60340C);
	for (i = 4; i < h - 4; i++) {                       /* from red to nearly black, as old leather */
		k = 256 * (h - i) / h;
		gd_box(x + 4, y + i, w - 8, 1, 0xFF000000 | (28 + (68 * k >> 8)) << 16 | (8 + (30 * k >> 8)) << 8 | (8 + (12 * k >> 8)));
	}
}

static const gd_letter *letter(const gd_font *f, char c) { return &f->letters[c < 32 || c > 126 ? '?' - 32 : c - 32]; }

int gd_width(int large, const char *s)
{
	int w = 0;

	for (; *s; s++)
		w += letter(large ? &gd_large : &gd_small, *s)->step;
	return w;
}

void gd_draw(int large, int x, int y, const char *s, unsigned int colour, unsigned int under)
{
	const gd_letter *l;
	const unsigned char *b;
	int i, j, a, k;
	unsigned int c;

	for (; *s; s++, x += l->step) {
		l = letter(large ? &gd_large : &gd_small, *s);
		b = gd_shades + l->at;
		for (j = 0; j < l->h; j++)
			for (i = 0; i < l->w; i++, b++) {
				a = *b;
				if (!a)
					continue;
				for (c = 0xFF, k = 16; k >= 0; k -= 8)
					c = c << 8 | ((colour >> k & 255) * a + (under >> k & 255) * (255 - a)) / 255;
				picture[(y + l->y + j) * LINE + x + l->x + i] = c;
			}
	}
}

void gd_middle(int large, int x, int w, int y, const char *s, unsigned int colour, unsigned int under) { gd_draw(large, x + (w - gd_width(large, s)) / 2, y, s, colour, under); }
