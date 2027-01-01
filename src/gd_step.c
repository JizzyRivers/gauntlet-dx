/* One step of the game: its clock and what the controllers do. In the original each frame takes at least 34 ms and is as long as it took; when consoles
play together every frame is 34 ms long for the game, however long it took */
#include <xtl.h>
#include "gd.h"

#define gamePulse ((void (__cdecl *)(void))0xA9310)
#define gameReadPads ((void (__cdecl *)(void))0xABED0)
#define gameMovie ((void (__cdecl *)(const char *))0xB1750)

#ifdef GD_TEST
gd_testState gd_test = { 0x7FFFFFFF };
#endif
gd_state gd = { 0, 0, 1000 };
int gd_build = 1;                           /* a checksum of the build, written by build.py */

/* in place of GetTickCount in the only function of the game that asks for the time */
unsigned int __cdecl gd_clock(void)
{
	return gd.on ? gd.ms : GetTickCount();
}

/* in place of pbPulseTime in the loop that waits until the frame is old enough */
void __cdecl gd_wait(void)
{
	static DWORD last = 0;

	if (gd.on) {
#ifdef GD_TEST
		if (!gd_test.fast)
#endif
		while (GetTickCount() - last < GD_FRAME)
			;
		last = GetTickCount();
		gd.ms += GD_FRAME;
	}
	gamePulse();
}

/* once a frame, before the game reads its controllers */
void __cdecl gd_step(void)
{
#ifdef GD_TEST
	if (gd_test.wanted)
		gd_again(gd_test.wanted, gd_test.code);
	while (gd.on && gd.step >= gd_test.limit) {
		gd_test.waiting = 1;
		Sleep(1);
	}
	gd_test.waiting = 0;
#endif
	if (gd.on) {
		if (gd_start.role == GD_ALONE)
			gd.mask = gd_localPads(gd.pads);
		else {
			if (!gd.step)
				gd_lobby();
			gd_scoreStep();
			gd_exchange();
		}
		gd.step++;
	}
	gameReadPads();
}

void __cdecl gd_movie(const char *name)
{
	if (!gd.on)
		gameMovie(name);
}

/* in place of the call that shows a frame, D3DDevice_Swap */
DWORD __stdcall gd_swap(DWORD flags)
{
	DWORD result;

	gd_picture();
	result = ((DWORD (__stdcall *)(DWORD))0xC26A0)(flags);
	gd_pictureNext();
	return result;
}
