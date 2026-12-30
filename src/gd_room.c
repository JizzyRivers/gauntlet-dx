/* The room: a thread of its own keeps it alive, also while the game loads. Everything of netplay is used with the lock held */
#include <xtl.h>
#include <winsockx.h>
#include "gd.h"

#define WORKER_STACK 0x10000
#define gameCreateThread ((HANDLE (__stdcall *)(void *, DWORD, LPTHREAD_START_ROUTINE, void *, DWORD, DWORD *))0xB6FA0)

#ifndef GD_TEST_SERVER                      /* build.py --lan: a relay in this network, for tests with a real console */
#define GD_TEST_SERVER 10, 0, 2, 2
#define GD_TEST_PORT 7476
#endif
#ifdef GD_TEST                              /* no test may talk to the real server */
gd_roomState gd_room = { GD_OFF, 0, 0, "", 0, "", { GD_TEST_SERVER }, GD_TEST_PORT };
#else
gd_roomState gd_room = { GD_OFF, 0, 0, "", 0, "play.xboxhomebrew.store", { 0, 0, 0, 0 }, 7475 };
#endif
netplay gd_netplay = { 0 };
static CRITICAL_SECTION lock;
static int started = 0, stopped = 0;

void gd_lock(void) { EnterCriticalSection(&lock); }
void gd_unlock(void) { LeaveCriticalSection(&lock); }

static void end(int error)
{
	if (gd_room.state == GD_ENTERING || gd_room.state == GD_INSIDE)
		online_np_leave(&gd_netplay);
	online_net_stop();
	gd_room.error = error;
	gd_room.state = GD_FAILED;
}

static void enter(void)
{
	np_config config;
	void *work = VirtualAlloc(NULL, NP_WORK_SIZE, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
	int begun;

	if (!work) {
		end(2000);
		return;
	}
	memset(&config, 0, sizeof(config));
	online_net_config(&config);
	config.title = 0x47444C58;                          /* "GDLX": the same for the disc and the hard disk, whose certificates differ */
	/* the widescreen patch changes what is in sight, and with that how monsters move: all in a room have it, or nobody. (720p changes nothing of that, see wide()) */
	config.build = gd_build;
	if (*(unsigned short *)0xAA0C8 != 0x4574 || *(unsigned char *)0x94AE7 != 0x44)
		config.build ^= 0x57494445;
	config.players = GD_CONSOLES;
	begun = gd_start.role == GD_HOST ? online_np_host(&gd_netplay, &config, work, gd_room.code) : online_np_join(&gd_netplay, &config, work, gd_start.code);
	VirtualFree(work, 0, MEM_RELEASE);
	if (begun)
		gd_room.state = GD_ENTERING;
	else
		end(NP_ERROR_BAD_CODE);
}

static void turn(void)
{
	np_event event;
	int state;

	gd_room.polls++;
	gd_socialNet();
	gd_updateNet();
	if (gd_room.state == GD_OFF && (gd_start.role == GD_HOST || gd_start.role == GD_JOIN)) {
		if (gd_start.role == GD_JOIN) {                     /* to be shown as the host's: ABCD-EFGH-JKLM */
			const char *p;
			int n = 0;

			for (p = gd_start.code; *p && n < NP_CODE_SIZE - 1; p++)
				if (*p != '-') {
					if (n == 4 || n == 9)
						gd_room.code[n++] = '-';
					gd_room.code[n++] = *p;
				}
			gd_room.code[n] = 0;
		}
		online_net_start(gd_room.server, (uint16_t)gd_room.port, gd_room.address, 0);
		gd_room.state = GD_STARTING;
	}
	if (gd_room.state == GD_STARTING) {
		state = online_net_poll();
		if (state == ONLINE_NET_READY)
			enter();
		else if (state != ONLINE_NET_STARTING)
			end(1000 + state);
		return;
	}
	if (gd_room.state != GD_ENTERING && gd_room.state != GD_INSIDE)
		return;
	while (online_np_poll(&gd_netplay, &event)) {
		switch (event.type) {
		case NP_EVENT_READY:
			gd_room.slot = online_np_slot(&gd_netplay);
			gd_room.state = GD_INSIDE;
			break;
		case NP_EVENT_PEER_JOINED:
			gd_peerJoined(event.peer);
			break;
		case NP_EVENT_PEER_LEFT:
			gd_peerLeft(event.peer);
			break;
		case NP_EVENT_MESSAGE:
			gd_peerSaid(event.peer, event.data, event.size);
			break;
		case NP_EVENT_FAILED:
			if (event.error == NP_ERROR_GONE && gd_all.begun)              /* those here already carry on */
				break;
			end(event.error == NP_ERROR_GONE && gd_room.state == GD_INSIDE ? GD_LOST : event.error);
			return;
		}
	}
	if (gd_room.state == GD_INSIDE)
		gd_lockTurn();
}

static DWORD __stdcall thread(void *unused)
{
	for (;;) {
		if (!stopped)
			gd_socialFile();
		gd_lock();
		if (!stopped)
			turn();
		gd_unlock();
		Sleep(gd_room.state == GD_OFF || gd_room.state == GD_FAILED ? 50 : 2);
	}
}

/* The widescreen patch multiplies how wide it looks by 4/3, with the number of an instruction of the game that has just that.
   The 720p patch makes it 16/9: with both, more would be in sight than with widescreen alone, and the games drift apart.
   So it gets a number of its own. The game's code can not be written without this */
static float wider = 4.0f / 3.0f;
static void wide(void)
{
	if (*(unsigned short *)0x94AE6 != 0x0DD8 || *(unsigned long *)0x94AE8 != 0x11F94)
		return;
	__asm {
		pushfd
		cli
		mov eax, cr0
		mov ecx, eax
		and eax, 0FFFEFFFFh
		mov cr0, eax
		mov edx, 94AE8h
		mov dword ptr [edx], offset wider
		mov cr0, ecx
		popfd
	}
}

void gd_roomInit(void)
{
	HANDLE handle;

	if (started)
		return;
	started = 1;
	wide();
	InitializeCriticalSection(&lock);
	handle = gameCreateThread(NULL, WORKER_STACK, thread, NULL, 0, NULL);
	if (handle) {
		SetThreadPriority(handle, THREAD_PRIORITY_ABOVE_NORMAL);
		CloseHandle(handle);
	}
}

void gd_roomStop(int bye)
{
	int i;

	if (!started)
		return;
	gd_lock();
	stopped = 1;
	if (gd_room.state == GD_ENTERING || gd_room.state == GD_INSIDE)
		online_np_leave(&gd_netplay);
	gd_unlock();
	if (bye)
		gd_socialBye();
	for (i = 0; i < 50; i++)                                    /* so that the farewell gets out */
		Sleep(1);
	gd_lock();                                                  /* for good */
	online_net_stop();
}
