/*
 * One TCP connection through MacTCP (or Open Transport standing in for it).
 * Nothing here waits: ask again until it is done.
 */

#pragma once

#include "call.h"

#include <Devices.h>
#include <MacTCP.h>

#define LINE_BUFFER 16384

struct line
{
	short driver;
	StreamPtr stream; // 0 when there is none
	Ptr buffer; // MacTCP's while the stream lasts
	TCPiopb open, send;
	int sending;
	wdsEntry wds[2];
	unsigned char out[CALL_OUT_MAX];
};

/* Waits for someone to connect. */
OSErr line_listen(struct line* l, unsigned short port);

/* Connects to an address, high byte first. */
OSErr line_connect(struct line* l, const unsigned char address[4], unsigned short port);

/* After listen or connect: 0 still trying, 1 connected, -1 failed. */
int line_state(const struct line* l);

/* What has arrived, up to room; 0 for nothing yet, -1 if the line is gone. */
long line_read(struct line* l, void* to, long room);

/* 1 if it can take more to send, 0 if still sending, -1 if the line is gone. */
int line_ready(struct line* l);

/* Sends up to CALL_OUT_MAX bytes, once line_ready() says 1. */
OSErr line_send(struct line* l, const void* data, size_t len);

/* Drops the connection, if there is one. */
void line_close(struct line* l);
