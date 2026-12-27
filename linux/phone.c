#include "phone.h"
#include "files.h"

#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/random.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#define CCS_PORT 5555
#define RECORD_TEXT (CALL_RECORD_MAX - 1)
#define BEAT_SECONDS 20
#define GIVE_UP_SECONDS 30
#define SHAKE_SECONDS 60

enum { IDLE, CONNECTING, SHAKING, CHECKING, UP };
// a file going over: being sent, sent but not yet "R", or coming in
enum { STILL, SENDING, SENT, RECEIVING };

static struct
{
	int stage;
	int fd;
	struct call call;
	char number[CALL_DIGITS], own[CALL_DIGITS];

	int errand;
	int asked; // the question is waiting for an answer
	int awaiting; // a line has gone and "D" has not come back
	int escape; // how far into an escape sequence the output is
	time_t since, beat;

	int moving;
	struct transfer out, in;
	size_t done; // how much of the one moving has gone or come
} phone;

int phone_busy(void)
{
	return phone.stage != IDLE;
}

// what the other Mac says, with only the escape sequences Termy uses let through
static void show(const char* s, size_t len)
{
	for (size_t i = 0; i < len; i++)
	{
		unsigned char c = (unsigned char)s[i];

		if (phone.escape == 1)
		{
			phone.escape = c == '[' ? 2 : 0;
			if (phone.escape) fputs("\033[", stdout);
		}
		else if (phone.escape == 2)
		{
			if (c >= ' ' && c < 127) putchar(c);
			if (c < ' ' || c >= 0x40) phone.escape = 0;
		}
		else if (c == 0x1b) phone.escape = 1;
		else if (c >= 128) fputs(mac_utf8(c), stdout);
		else if (c >= ' ' ? c != 127 : strchr("\r\n\t\b\a", c) != NULL && c != '\0') putchar(c);
	}
	fflush(stdout);
}

static void say_line(const char* text)
{
	printf("\n%s\n", text);
	fflush(stdout);
}

static void forget(void)
{
	close(phone.fd);
	call_end(&phone.call);
	file_drop(&phone.out);
	file_drop(&phone.in);
	phone.stage = IDLE;
	phone.moving = STILL;
}

static void over(const char* why)
{
	forget();
	say_line(why);
}

// sends what call.c has ready; 0 if the line is gone
static int flush(void)
{
	size_t done = 0;

	while (done < phone.call.out_len)
	{
		ssize_t n = send(phone.fd, phone.call.out + done, phone.call.out_len - done, MSG_NOSIGNAL);
		if (n < 0 && errno == EINTR) continue;
		if (n <= 0) return 0;
		done += (size_t)n;
	}
	phone.call.out_len = 0;
	return 1;
}

static void record(char letter, const void* data, size_t len)
{
	uint8_t whole[CALL_RECORD_MAX];

	if (phone.stage < CHECKING) return;
	if (len > RECORD_TEXT) len = RECORD_TEXT;
	whole[0] = (uint8_t)letter;
	memcpy(whole + 1, data, len);
	if (!call_send(&phone.call, whole, len + 1) || !flush()) over("The line went dead");
}

static void say(char letter, const char* text)
{
	record(letter, text, strlen(text));
}

// says goodbye first
static void hang_up(const char* ours)
{
	say('B', "They hung up");
	if (phone.stage != IDLE) over(ours);
}

static void print_name(const char* before, const struct telex_header* h)
{
	printf("\n%s", before);
	show(h->name, strlen(h->name));
}

static void start_sending(void)
{
	unsigned char header[TELEX_HEADER_MAX];
	size_t len = telex_pack(&phone.out.header, header);
	unsigned long size = (unsigned long)phone.out.header.data + phone.out.header.resource;

	print_name("Sending ", &phone.out.header);
	if (size < 1024) printf(" (%lu bytes)\n", size);
	else printf(" (%luK)\n", (size + 1023) / 1024);
	fflush(stdout);
	phone.moving = SENDING;
	phone.done = 0;
	record('F', header, len);
}

static int load(const char* file)
{
	int lost;
	const char* why = file_load(file, &phone.out, &lost);

	if (why != NULL) printf("telex: %s: %s\n", file, why);
	else if (lost) printf("Some characters have no Mac equivalent and become \"?\"\n");
	return why == NULL;
}

void phone_send(const char* file)
{
	if (phone.stage != UP) printf("telex: nobody is on the line\n");
	else if (phone.moving != STILL) printf("telex: a file is already going over\n");
	else if (load(file)) start_sending();
}

static void send_more(void)
{
	size_t size = (size_t)phone.out.header.data + phone.out.header.resource;
	size_t n = size - phone.done;

	if (n > RECORD_TEXT) n = RECORD_TEXT;
	if (n == 0)
	{
		phone.moving = SENT;
		record('E', "", 0);
		return;
	}
	phone.done += n;
	record('C', phone.out.bytes + phone.done - n, n);
}

// could not take the file in
static void give_up_on_file(const char* why)
{
	file_drop(&phone.in);
	phone.moving = STILL;
	say('X', why);
	say_line(why);
}

static void heard_file(char letter, const char* data, size_t len)
{
	struct telex_header* h = &phone.in.header;

	if (letter == 'F')
	{
		if (phone.moving != STILL) say('X', "A file is already going over there");
		else if (!telex_unpack(h, (const unsigned char*)data, len)
				|| (uint64_t)h->data + h->resource > FILE_BIGGEST
				|| (phone.in.bytes = malloc((size_t)h->data + h->resource + 1)) == NULL)
			give_up_on_file("The file could not be saved");
		else
		{
			phone.moving = RECEIVING;
			phone.done = 0;
		}
	}
	else if (letter == 'C' && phone.moving == RECEIVING)
	{
		if (len > (size_t)h->data + h->resource - phone.done)
			give_up_on_file("The file could not be saved");
		else
		{
			memcpy(phone.in.bytes + phone.done, data, len);
			phone.done += len;
		}
	}
	else if (letter == 'E' && phone.moving == RECEIVING)
	{
		char name[512];
		const char* why = phone.done == (size_t)h->data + h->resource
				? file_save(&phone.in, name, sizeof(name)) : "it did not all arrive";

		if (why != NULL)
		{
			printf("\ntelex: %s\n", why);
			give_up_on_file("The file could not be saved");
			return;
		}
		file_drop(&phone.in);
		phone.moving = STILL;
		printf("\nReceived %s\n", name);
		fflush(stdout);
		say('R', "");
	}
	else if (letter == 'R' && phone.moving == SENT)
	{
		print_name("Sent ", &phone.out.header);
		putchar('\n');
		fflush(stdout);
		file_drop(&phone.out);
		phone.moving = STILL;
		if (phone.errand) hang_up("Hung up");
	}
	else if (letter == 'X' && phone.moving != STILL)
	{
		file_drop(&phone.out);
		file_drop(&phone.in);
		phone.moving = STILL;
		putchar('\n');
		show(data, len);
		putchar('\n');
		if (phone.errand) hang_up("Hung up");
	}
}

// one record, its letter taken off and a '\0' put after it
static void heard(char letter, const char* text, size_t len)
{
	if (letter == 'B')
	{
		forget();
		putchar('\n');
		show(text, len);
		putchar('\n');
	}
	else if (letter != '\0' && strchr("FCERX", letter) != NULL)
	{
		if (phone.stage == UP) heard_file(letter, text, len);
	}
	else if (letter == 'Q' && phone.stage == CHECKING)
	{
		phone.asked = 1;
		show(text, len);
		show(" ", 1);
	}
	else if (letter == 'G') hang_up("SPIKE SENT - I AM INVINCIBLE!");
	// a call made only for an errand doesn't watch the other window
	else if (letter == 'O' && !phone.errand) show(text, len);
	else if (letter == 'D')
	{
		phone.stage = UP;
		phone.awaiting = 0;
		if (phone.errand == ERRAND_TELEX && phone.moving == STILL) start_sending();
		else if (phone.errand == ERRAND_SPIKE) say('S', "");
	}
}

static void take(const uint8_t* data, size_t len)
{
	static char text[CALL_RECORD_MAX + 1];

	while (phone.stage != IDLE)
	{
		switch (call_feed(&phone.call, &data, &len))
		{
			case CALL_WAIT:
				if (len == 0) return;
				break;
			case CALL_AGAIN:
				if (!flush()) over("The line went dead");
				break;
			case CALL_OPEN:
				if (!flush())
				{
					over("The line went dead");
					return;
				}
				phone.stage = CHECKING;
				phone.beat = time(NULL);
				printf("Connected\n");
				fflush(stdout);
				record('N', phone.own, CALL_DIGITS);
				break;
			case CALL_RECORD:
			{
				size_t n = phone.call.record_len;
				if (n == 0) break;
				memcpy(text, phone.call.record + 1, n - 1);
				text[n - 1] = '\0';
				heard((char)phone.call.record[0], text, n - 1);
				break;
			}
			case CALL_WRONG_NUMBER:
				over("Wrong number");
				break;
			default:
				over("The call was garbled, so it was dropped");
				break;
		}
	}
}

void phone_dial(const char number[CALL_DIGITS], const char own[CALL_DIGITS],
		const unsigned char address[4], enum errand errand, const char* file)
{
	memset(&phone, 0, sizeof(phone));
	memcpy(phone.number, number, CALL_DIGITS);
	memcpy(phone.own, own, CALL_DIGITS);
	phone.errand = errand;
	if (file != NULL && !load(file)) return;

	struct sockaddr_in to = { .sin_family = AF_INET, .sin_port = htons(CCS_PORT) };
	memcpy(&to.sin_addr, address, 4);

	phone.fd = socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
	if (phone.fd < 0 || (connect(phone.fd, (struct sockaddr*)&to, sizeof(to)) != 0
			&& errno != EINPROGRESS))
	{
		printf("dial: %s\n", strerror(errno));
		if (phone.fd >= 0) close(phone.fd);
		file_drop(&phone.out);
		return;
	}
	phone.stage = CONNECTING;
	phone.since = time(NULL);
	printf("Calling %.3s-%.4s... (Control-C gives up)\n", number, number + 3);
	fflush(stdout);
}

static void connected(void)
{
	int err = 0;
	socklen_t size = sizeof(err);
	uint8_t random[CALL_RANDOM];
	unsigned milliseconds = GIVE_UP_SECONDS * 1000;
	struct timeval limit = { .tv_sec = GIVE_UP_SECONDS };

	if (getsockopt(phone.fd, SOL_SOCKET, SO_ERROR, &err, &size) != 0 || err != 0
			|| getrandom(random, sizeof(random), 0) != (ssize_t)sizeof(random))
	{
		over("No answer");
		return;
	}
	fcntl(phone.fd, F_SETFL, fcntl(phone.fd, F_GETFL) & ~O_NONBLOCK);
	setsockopt(phone.fd, IPPROTO_TCP, TCP_USER_TIMEOUT, &milliseconds, sizeof(milliseconds));
	setsockopt(phone.fd, SOL_SOCKET, SO_SNDTIMEO, &limit, sizeof(limit));

	call_begin(&phone.call, 1, phone.number, random);
	explicit_bzero(random, sizeof(random));
	phone.stage = SHAKING;
	phone.since = time(NULL);
	if (!flush()) over("No answer");
}

void phone_line(const char* text)
{
	char mac[CALL_RECORD_MAX * 4];
	size_t len = strlen(text);

	if (strcasecmp(text, "hangup") == 0)
	{
		phone_hangup();
		return;
	}
	if (phone.stage < CHECKING || (phone.errand && phone.stage == UP)) return;

	if (len > sizeof(mac) - 1) len = sizeof(mac) - 1;
	len = to_mac(mac, text, len, NULL);
	if (len > RECORD_TEXT) printf("That line is too long to send\n");
	else if (phone.stage == CHECKING)
	{
		if (phone.asked) record('A', mac, len);
		phone.asked = 0;
	}
	else
	{
		phone.awaiting = 1;
		record('L', mac, len);
	}
}

void phone_interrupt(void)
{
	if (phone.stage == IDLE) return;
	// with the other end busy or not yet there, this gives up
	if (phone.stage != UP || phone.awaiting || phone.errand) hang_up("Hung up");
	else
	{
		// the terminal has shown "^C" itself
		printf("\n");
		phone.awaiting = 1;
		say('L', "\003");
	}
}

void phone_hangup(void)
{
	if (phone.stage != IDLE) hang_up("Hung up");
}

int phone_fd(short* events)
{
	*events = 0;
	if (phone.stage == IDLE) return -1;
	if (phone.stage == CONNECTING) *events = POLLOUT;
	else *events = (short)(POLLIN | (phone.moving == SENDING ? POLLOUT : 0));
	return phone.fd;
}

void phone_work(short revents)
{
	if (phone.stage == IDLE) return;

	if (phone.stage == CONNECTING)
	{
		if (revents != 0) connected();
		else if (time(NULL) - phone.since >= GIVE_UP_SECONDS) over("No answer");
		return;
	}

	if (revents & (POLLIN | POLLERR | POLLHUP))
	{
		uint8_t received[2048];
		ssize_t n = recv(phone.fd, received, sizeof(received), 0);
		if (n > 0) take(received, (size_t)n);
		else if (n == 0 || errno != EINTR)
			over(phone.stage == SHAKING ? "No answer" : "The line went dead");
	}
	if (phone.stage != IDLE && (revents & POLLOUT) && phone.moving == SENDING) send_more();

	time_t now = time(NULL);
	if (phone.stage >= CHECKING && now - phone.beat >= BEAT_SECONDS)
	{
		phone.beat = now;
		record('K', "", 0);
	}
	if (phone.stage == SHAKING && now - phone.since > SHAKE_SECONDS) over("No answer");
}
