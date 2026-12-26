#include "line.h"

#include <Errors.h>
#include <MacMemory.h>

#include <string.h>

#define GIVE_UP_SECONDS 30 // for connecting, and for bytes to be acknowledged
#define ESTABLISHED 8

static void prepare(struct line* l, TCPiopb* pb, short code)
{
	memset(pb, 0, sizeof(*pb));
	pb->ioCRefNum = l->driver;
	pb->csCode = code;
	pb->tcpStream = l->stream;
}

static OSErr new_stream(struct line* l)
{
	OSErr err = OpenDriver((ConstStr255Param)"\p.IPP", &l->driver);
	if (err != noErr) return err;

	l->buffer = NewPtr(LINE_BUFFER);
	if (l->buffer == NULL) return memFullErr;

	TCPiopb pb;
	l->stream = 0;
	prepare(l, &pb, TCPCreate);
	pb.csParam.create.rcvBuff = l->buffer;
	pb.csParam.create.rcvBuffLen = LINE_BUFFER;
	err = PBControlSync((ParmBlkPtr)&pb);
	if (err != noErr)
	{
		DisposePtr(l->buffer);
		l->buffer = NULL;
		return err;
	}
	l->stream = pb.tcpStream;
	l->sending = 0;
	return noErr;
}

static OSErr open_stream(struct line* l, short code, ip_addr host, unsigned short remote,
		unsigned short local)
{
	OSErr err = new_stream(l);
	if (err != noErr) return err;

	prepare(l, &l->open, code);
	l->open.csParam.open.ulpTimeoutValue = GIVE_UP_SECONDS;
	l->open.csParam.open.ulpTimeoutAction = 1; // abort
	l->open.csParam.open.validityFlags = (SInt8)0xC0; // the two above are set
	l->open.csParam.open.remoteHost = host;
	l->open.csParam.open.remotePort = remote;
	l->open.csParam.open.localPort = local;

	err = PBControlAsync((ParmBlkPtr)&l->open);
	if (err != noErr) line_close(l);
	return err;
}

OSErr line_listen(struct line* l, unsigned short port)
{
	return open_stream(l, TCPPassiveOpen, 0, 0, port);
}

OSErr line_connect(struct line* l, const unsigned char address[4], unsigned short port)
{
	ip_addr host;
	memcpy(&host, address, sizeof(host));
	return open_stream(l, TCPActiveOpen, host, port, 0);
}

int line_state(const struct line* l)
{
	if (l->stream == 0) return -1;
	short result = *(volatile short*)&l->open.ioResult;
	if (result > 0) return 0; // in progress
	return result == noErr ? 1 : -1;
}

long line_read(struct line* l, void* to, long room)
{
	TCPiopb pb;

	if (l->stream == 0) return -1;
	prepare(l, &pb, TCPStatus);
	if (PBControlSync((ParmBlkPtr)&pb) != noErr) return -1;

	long waiting = pb.csParam.status.amtUnreadData;
	if (waiting == 0) return pb.csParam.status.connectionState == ESTABLISHED ? 0 : -1;
	if (waiting > room) waiting = room;

	prepare(l, &pb, TCPRcv);
	pb.csParam.receive.commandTimeoutValue = 1;
	pb.csParam.receive.rcvBuff = to;
	pb.csParam.receive.rcvBuffLen = (unsigned short)waiting;
	if (PBControlSync((ParmBlkPtr)&pb) != noErr) return -1;
	return pb.csParam.receive.rcvBuffLen;
}

int line_ready(struct line* l)
{
	if (l->stream == 0) return -1;
	if (!l->sending) return 1;

	short result = *(volatile short*)&l->send.ioResult;
	if (result > 0) return 0;
	l->sending = 0;
	return result == noErr ? 1 : -1;
}

OSErr line_send(struct line* l, const void* data, size_t len)
{
	if (len > sizeof(l->out)) return paramErr;
	memcpy(l->out, data, len);
	l->wds[0].length = (unsigned short)len;
	l->wds[0].ptr = (Ptr)l->out;
	l->wds[1].length = 0; // ends the list
	l->wds[1].ptr = NULL;

	prepare(l, &l->send, TCPSend);
	l->send.csParam.send.ulpTimeoutValue = GIVE_UP_SECONDS;
	l->send.csParam.send.ulpTimeoutAction = 1;
	l->send.csParam.send.validityFlags = (SInt8)0xC0;
	l->send.csParam.send.pushFlag = true;
	l->send.csParam.send.wdsPtr = (Ptr)l->wds;
	OSErr err = PBControlAsync((ParmBlkPtr)&l->send);
	l->sending = err == noErr;
	return err;
}

void line_close(struct line* l)
{
	if (l->stream != 0)
	{
		TCPiopb pb;
		// releasing also ends anything still going on
		prepare(l, &pb, TCPRelease);
		PBControlSync((ParmBlkPtr)&pb);
		l->stream = 0;
		l->sending = 0;
	}
	if (l->buffer != NULL)
	{
		DisposePtr(l->buffer);
		l->buffer = NULL;
	}
}
