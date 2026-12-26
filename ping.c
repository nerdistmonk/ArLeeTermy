#include "termy.h"
#include "console.h"
#include "ping.h"

#include <Devices.h>
#include <Events.h>
#include <MacTCP.h>
#include <Timer.h>

#include <stdio.h>
#include <string.h>

#define PAYLOAD 56 // with the 8 bytes of ICMP, the 64 that ping reports
#define SLOTS 8
#define TIMEOUT_SECONDS 2

// one echo. MacTCP fills it in whenever it likes, so none lives in a window
struct echo
{
	struct IPParamBlock pb;
	char data[PAYLOAD];
	UnsignedWide sent;
	unsigned long microseconds;
	volatile OSErr result;
	volatile int busy; // MacTCP still has it
	int owned; // a window is waiting for it
};

static struct echo echoes[SLOTS];

// called at interrupt time, so it touches only what it is handed
static void heard(ICMPParamBlock* pb)
{
	struct echo* e = (struct echo*)pb->icmpEchoInfo.userDataPtr;
	UnsignedWide now;

	Microseconds(&now);
	e->microseconds = now.lo - e->sent.lo;
	e->result = pb->ioResult;

	// MacTCP also calls it success when an error message comes back, such as
	// "can't get there". Only a true reply starts with what was sent
	const char* back = pb->icmpEchoInfo.echoedData.ptr;
	if (e->result == noErr && (back == NULL || pb->icmpEchoInfo.echoedData.length < PAYLOAD
			|| memcmp(back, e->data, PAYLOAD) != 0))
		e->result = icmpEchoTimeoutErr;
	e->busy = 0;
}

static void print(const char* s)
{
	terminal_write(s, strlen(s));
}

static OSErr send(void)
{
	short driver;
	OSErr err = OpenDriver((ConstStr255Param)"\p.IPP", &driver);
	if (err != noErr) return err;

	int slot = 0;
	while (slot < SLOTS && (echoes[slot].busy || echoes[slot].owned)) slot++;
	if (slot == SLOTS) return noErr; // wait for one to come free

	struct echo* e = &echoes[slot];
	memset(e, 0, sizeof(*e));
	for (int i = 0; i < PAYLOAD; i++) e->data[i] = (char)i;
	e->pb.ioCRefNum = driver;
	e->pb.csCode = ipctlEchoICMP;
	memcpy(&e->pb.csParam.IPEchoPB.dest, con.ping.address, 4);
	e->pb.csParam.IPEchoPB.data.length = PAYLOAD;
	e->pb.csParam.IPEchoPB.data.ptr = e->data;
	e->pb.csParam.IPEchoPB.timeout = TIMEOUT_SECONDS;
	e->pb.csParam.IPEchoPB.icmpCompletion = NewICMPEchoNotifyUPP(heard);
	e->pb.csParam.IPEchoPB.userDataPtr = (unsigned long)e;
	e->busy = 1;
	e->owned = 1;
	Microseconds(&e->sent);

	err = PBControlSync((ParmBlkPtr)&e->pb);
	if (err != noErr)
	{
		e->busy = 0;
		e->owned = 0;
		return err;
	}
	con.ping.waiting = slot + 1;
	return noErr;
}

static void print_address(void)
{
	char text[24];
	const unsigned char* a = con.ping.address;

	snprintf(text, sizeof(text), "%u.%u.%u.%u", a[0], a[1], a[2], a[3]);
	print(text);
}

int ping_start(const unsigned char address[4])
{
	memset(&con.ping, 0, sizeof(con.ping));
	memcpy(con.ping.address, address, 4);
	con.ping.next = TickCount() + 60;
	if (send() != noErr) return 0;
	con.ping.on = 1;
	return 1;
}

static void stop(void)
{
	char tally[48];

	ping_forget();
	snprintf(tally, sizeof(tally), "%lu sent, %lu answered\r\n", con.ping.sent, con.ping.answered);
	print(tally);
}

void ping_forget(void)
{
	if (con.ping.waiting != 0) echoes[con.ping.waiting - 1].owned = 0;
	con.ping.waiting = 0;
	con.ping.on = 0;
}

int ping_key(unsigned char c)
{
	if (c != 'q' && c != 'Q' && c != 0x03) return 1;
	stop();
	return 0;
}

int ping_idle(void)
{
	if (con.ping.waiting != 0)
	{
		struct echo* e = &echoes[con.ping.waiting - 1];
		if (e->busy) return 1;

		con.ping.sent++;
		if (e->result == noErr)
		{
			con.ping.answered++;
			char text[32];
			snprintf(text, sizeof(text), " - time: %lu.%lu ms\r\n", e->microseconds / 1000,
					e->microseconds % 1000 / 100);
			print("64 bytes from ");
			print_address();
			print(text);
		}
		else
		{
			print("no reply from ");
			print_address();
			print("\r\n");
		}
		e->owned = 0;
		con.ping.waiting = 0;
	}

	if ((long)(TickCount() - con.ping.next) < 0) return 1;
	con.ping.next = TickCount() + 60;
	if (send() == noErr) return 1;

	print("ping: the network is not available\r\n");
	stop();
	return 0;
}

void ping_quit(void)
{
	unsigned long until = TickCount() + (TIMEOUT_SECONDS + 3) * 60;

	for (int slot = 0; slot < SLOTS; slot++)
		while (echoes[slot].busy && (long)(TickCount() - until) < 0)
			SystemTask();
}
