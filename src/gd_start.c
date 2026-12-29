/* The first of our code to run: it finds the kernel's functions that the game never needed, and reads why the game was started */
#include <xtl.h>
#include "gd.h"

typedef struct string { unsigned short length, room; char *text; } string;
typedef struct launchPage { unsigned long type, title; char path[520]; unsigned long flags; char gap[492]; char data[3072]; } launchPage;
typedef char pageIsRight[sizeof(launchPage) == 4096 ? 1 : -1];
void __stdcall HalReturnToFirmware(int);
void *__stdcall MmAllocateContiguousMemory(DWORD);
void __stdcall MmPersistContiguousMemory(void *, DWORD, BOOLEAN);
extern launchPage **LaunchDataPage;
extern string *XeImageFileName;

#define KERNEL 0x80010000u
unsigned int gd_kernel[2] = { 1, 1 };       /* written by build.py: a table of numbers, and how many */
gd_ticket gd_start = { "", 0, "" };

static const char magic[8] = { 'G', 'D', 'L', 'X', 'R', 'O', 'O', 'M' };

static void kernel(void)
{
	const unsigned int *out = (const unsigned int *)(KERNEL + *(unsigned int *)(KERNEL + *(unsigned int *)(KERNEL + 0x3C) + 0x78));
	unsigned int *table = (unsigned int *)gd_kernel[0], i;

	for (i = 0; i < gd_kernel[1]; i++)
		table[i] = KERNEL + ((const unsigned int *)(KERNEL + out[7]))[table[i] - out[4]];
}

static void __cdecl begin(void)
{
	launchPage *page;

	kernel();
	page = *LaunchDataPage;
	if (page && !memcmp(page->data, magic, 8)) {
		memcpy(&gd_start, page->data, sizeof(gd_start));
		memset(page->data, 0, 8);                           /* only once */
	}
	if (gd_start.role != GD_NORMAL)
		gd.on = 1;
}

/* in place of the game's main, 0x11C10 */
__declspec(naked) void gd_main(void)
{
	__asm {
		pushad
		call begin
		popad
		push 11C10h
		ret
	}
}

void gd_again(int role, const char *code)
{
	launchPage *page = *LaunchDataPage;
	gd_ticket *ticket;
	char *cut;
	int n;

	if (!page && !(page = (launchPage *)MmAllocateContiguousMemory(4096)))
		return;
	gd_roomStop(role == GD_NORMAL);                             /* else friends see the next room in a moment */
	*LaunchDataPage = page;
	MmPersistContiguousMemory(page, 4096, TRUE);
	memset(page, 0, sizeof(*page));
	page->title = *(DWORD *)(*(DWORD *)0x10118 + 8);
	n = min(XeImageFileName->length, 511);
	memcpy(page->path, XeImageFileName->text, n);
	cut = strrchr(page->path, '\\');
	if (cut)
		*cut = ';';                                             /* folder;file */
	ticket = (gd_ticket *)page->data;
	memcpy(ticket->magic, magic, 8);
	ticket->role = role;
	if (code)
		strncpy(ticket->code, code, NP_CODE_SIZE);
	HalReturnToFirmware(2);                                     /* a quick restart */
}
