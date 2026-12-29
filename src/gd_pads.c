/* The controllers. The game asks for four; while all consoles play together it gets those of everybody (gd.pads), and the real ones are read here */
#include <xtl.h>
#include "gd.h"
#include "gd_draw.h"

#define gameGetDeviceChanges ((BOOL (__stdcall *)(void *, DWORD *, DWORD *))0x10F4C6)
#define gameGetDevices ((DWORD (__stdcall *)(void *))0x10F4A4)
#define gameOpen ((HANDLE (__stdcall *)(void *, DWORD, DWORD, void *))0x10F199)
#define gameClose ((void (__stdcall *)(HANDLE))0x10F1EF)
#define gameGetCapabilities ((DWORD (__stdcall *)(HANDLE, void *))0x10F1FB)
#define gameGetState ((DWORD (__stdcall *)(HANDLE, XINPUT_STATE *))0x10F3D8)
#define gameSetState ((DWORD (__stdcall *)(HANDLE, void *))0x10F447)
#define GAMEPADS ((void *)0xBF2740)         /* its kind of device */
#define FAKE 0x47440001u                    /* the game's handle of a controller, plus its number */

static HANDLE real[GD_PLAYERS] = { NULL };
static int looked = 0, seen = 0;

#ifdef GD_TEST
static int scripted(gd_pad pads[GD_PLAYERS])
{
	int i;

	memset(pads, 0, sizeof(gd_pad) * GD_PLAYERS);
	for (i = 0; i < gd_test.count; i++)
		if (gd.step >= gd_test.script[i].from && gd.step < gd_test.script[i].to)
			pads[gd_test.script[i].pad] = gd_test.script[i].what;
	return gd_test.mask;
}
#endif

int gd_buttons(const gd_pad *p)
{
	int b = 0;

	if (p->buttons & XINPUT_GAMEPAD_DPAD_UP || p->ly > 18000) b |= UP;
	if (p->buttons & XINPUT_GAMEPAD_DPAD_DOWN || p->ly < -18000) b |= DOWN;
	if (p->buttons & XINPUT_GAMEPAD_DPAD_LEFT || p->lx < -18000) b |= LEFT;
	if (p->buttons & XINPUT_GAMEPAD_DPAD_RIGHT || p->lx > 18000) b |= RIGHT;
	if (p->analog[XINPUT_GAMEPAD_A] > 40) b |= YES;
	if (p->analog[XINPUT_GAMEPAD_B] > 40) b |= NO;
	if (p->analog[XINPUT_GAMEPAD_X] > 40) b |= OTHER;
	if (p->buttons & XINPUT_GAMEPAD_START) b |= GO;
	return b;
}

int gd_localPads(gd_pad pads[GD_PLAYERS])
{
	XINPUT_STATE state;
	DWORD in = 0, out = 0;
	int i, mask = 0;

#ifdef GD_TEST
	if (gd_test.mask)
		return scripted(pads);
#endif
	if (!looked) {
		looked = 1;
		in = gameGetDevices(GAMEPADS);
	} else
		gameGetDeviceChanges(GAMEPADS, &in, &out);
	memset(pads, 0, sizeof(gd_pad) * GD_PLAYERS);
	for (i = 0; i < GD_PLAYERS; i++) {
		if (out & 1 << i && real[i]) {
			gameClose(real[i]);
			real[i] = NULL;
		}
		if (in & 1 << i && !real[i])
			real[i] = gameOpen(GAMEPADS, i, 0, NULL);
		if (real[i] && gameGetState(real[i], &state) == ERROR_SUCCESS) {
			memcpy(&pads[i], &state.Gamepad, sizeof(gd_pad));
			mask |= 1 << i;
		}
	}
	return mask;
}

/* ---- in place of the game's calls ---- */

DWORD __stdcall gd_XGetDevices(void *type)
{
	if (!gd.on)
		return gameGetDevices(type);
	seen = gd.mask;
	return seen;
}

BOOL __stdcall gd_XGetDeviceChanges(void *type, DWORD *in, DWORD *out)
{
	if (!gd.on)
		return gameGetDeviceChanges(type, in, out);
	*in = gd.mask & ~seen;
	*out = seen & ~gd.mask;
	seen = gd.mask;
	return *in || *out;
}

HANDLE __stdcall gd_XInputOpen(void *type, DWORD port, DWORD slot, void *polling)
{
	return gd.on ? (HANDLE)(FAKE + port) : gameOpen(type, port, slot, polling);
}

void __stdcall gd_XInputClose(HANDLE pad)
{
	if (!gd.on)
		gameClose(pad);
}

DWORD __stdcall gd_XInputGetCapabilities(HANDLE pad, XINPUT_CAPABILITIES *what)
{
	if (!gd.on)
		return gameGetCapabilities(pad, what);
	memset(what, 0xFF, sizeof(*what));
	what->SubType = XINPUT_DEVSUBTYPE_GC_GAMEPAD;
	what->Reserved = 0;
	return ERROR_SUCCESS;
}

DWORD __stdcall gd_XInputGetState(HANDLE pad, XINPUT_STATE *state)
{
	unsigned int i = (unsigned int)pad - FAKE;

	if (!gd.on) {
		DWORD result = gameGetState(pad, state);

		if (!result)
			gd_titlePad((gd_pad *)&state->Gamepad);
		return result;
	}
	if (i >= GD_PLAYERS)
		return ERROR_DEVICE_NOT_CONNECTED;
	state->dwPacketNumber = gd.step;
	memcpy(&state->Gamepad, &gd.pads[i], sizeof(gd_pad));
	return ERROR_SUCCESS;
}

/* the motors of the controller that this hero is played with, if it is here. Through memory of ours: when the motors are done is not the same everywhere */
DWORD __stdcall gd_XInputSetState(HANDLE pad, void *feedback)
{
	static XINPUT_FEEDBACK out[GD_PLAYERS] = { 0 };
	unsigned int seat = (unsigned int)pad - FAKE;
	int i, n;

	if (!gd.on)
		return gameSetState(pad, feedback);
	if (seat >= GD_PLAYERS || gd_start.role == GD_ALONE || gd_all.seat[seat].console != gd_all.me)
		return ERROR_SUCCESS;
	for (n = gd_all.seat[seat].pad, i = 0; i < GD_PLAYERS; i++)
		if (real[i] && !n--)
			break;
	if (i < GD_PLAYERS && out[i].Header.dwStatus != ERROR_IO_PENDING) {
		out[i].Rumble = ((XINPUT_FEEDBACK *)feedback)->Rumble;
		gameSetState(real[i], &out[i]);
	}
	return ERROR_SUCCESS;
}
