/*
 * On top of the sealed records of call.c, each record starts with a letter:
 *
 *   from the caller      from the answerer
 *   N  its number        Q  the security question
 *   A  the answer        O  what the window shows
 *   L  a line typed      D  that line has been dealt with
 *   B  goodbye, and why  B  likewise
 *   K  still here        K  likewise
 *   S  quit ("spike")    G  quitting
 *
 * and, from whichever end is sending a file with "telex":
 *
 *   F  what the file is     R  (from the other end) it has arrived
 *   C  a piece of it        X  from either end: that file failed, and why
 *   E  that was all
 */

#include "termy.h"
#include "console.h"
#include "shell.h"
#include "ccs.h"
#include "call.h"
#include "line.h"
#include "entropy.h"
#include "telex.h"

#include <Errors.h>
#include <Sound.h>

#include <stdio.h>
#include <string.h>
#include <strings.h>

#define CCS_PORT 5555
#define QUEUE_MAX 16384
#define RECORD_TEXT (CALL_RECORD_MAX - 1)
#define BEAT_TICKS (20 * 60) // how often to say "still here"
#define SILENT_TICKS (90 * 60) // the answerer gives up on a caller after this
#define SHAKE_TICKS (60 * 60) // to finish connecting
#define ANSWER_TICKS (120 * 60) // to type the security answer
#define TRIES 3 // wrong numbers before "answer" ends

#define PIECES_AHEAD 4 // records of a file queued at once
#define SPIKE_TICKS (3 * 60) // for the caller to hear that it worked

// when a caller's "spike" arrived, or 0
static unsigned long spiked;

enum { WAITING, SHAKING, CHECKING, UP };
// a file going over: being sent, sent but not yet "R", or coming in
enum { STILL, SENDING, SENT, RECEIVING };

static struct
{
	enum phone role;
	int stage;
	struct console* owner;
	struct line line;
	struct call call;

	// records not yet sealed: a two-byte length, the letter, the rest
	unsigned char queue[QUEUE_MAX];
	size_t queued;
	size_t last; // where the newest one starts, to add more output to it

	unsigned char received[2048];
	const uint8_t* at;
	size_t left;

	int muted;
	int broken; // to be dropped at the next chance
	int asked; // the caller has the question
	int awaiting; // the caller has sent a line and not had "D"
	int wrong;
	int moving;
	int errand; // enum errand
	unsigned char header[TELEX_HEADER_MAX];
	size_t header_len;
	char peer[CALL_DIGITS + 1];
	unsigned long since, heard, beat;
	char bar[40];
	unsigned long barred; // the second the bar shows
} phone;

static void print(const char* s)
{
	terminal_write(s, strlen(s));
}

static void print_number(const char* number)
{
	terminal_write(number, 3);
	print("-");
	terminal_write(number + 3, CALL_DIGITS - 3);
}

enum phone ccs_in_use(void)
{
	return phone.role;
}

/* sending */

// moves what is waiting on to the line. Returns 0 if the line is gone.
static int flush(void)
{
	int ready = line_ready(&phone.line);
	if (ready <= 0) return ready == 0;

	// seal as many records as fit
	size_t done = 0;
	while (phone.stage >= CHECKING && done < phone.queued)
	{
		size_t len = (size_t)phone.queue[done] << 8 | phone.queue[done + 1];
		if (!call_send(&phone.call, &phone.queue[done + 2], len)) break;
		done += 2 + len;
	}
	if (done > 0)
	{
		memmove(phone.queue, phone.queue + done, phone.queued - done);
		phone.queued -= done;
		phone.last = QUEUE_MAX;
	}

	if (phone.call.out_len == 0) return 1;
	if (line_send(&phone.line, phone.call.out, phone.call.out_len) != noErr) return 0;
	phone.call.out_len = 0;
	return 1;
}

// waits, not long, for everything queued to have gone
static void drain(int seconds)
{
	unsigned long until = TickCount() + (unsigned long)seconds * 60;

	while ((long)(TickCount() - until) < 0)
	{
		if (!flush()) return;
		if (phone.queued == 0 && phone.call.out_len == 0 && line_ready(&phone.line) == 1) return;
		SystemTask();
	}
}

static void queue(char letter, const void* data, size_t len)
{
	const unsigned char* from = data;

	if (phone.role == PHONE_NONE || phone.broken) return;
	do
	{
		// output runs together, to save sealing lots of little records
		size_t last = phone.last;
		if (letter == 'O' && last < phone.queued && phone.queue[last + 2] == 'O')
		{
			size_t have = ((size_t)phone.queue[last] << 8 | phone.queue[last + 1]) - 1;
			size_t n = RECORD_TEXT - have;
			if (n > len) n = len;
			if (n > QUEUE_MAX - phone.queued) n = QUEUE_MAX - phone.queued;
			if (n > 0)
			{
				memcpy(phone.queue + phone.queued, from, n);
				phone.queued += n;
				phone.queue[last] = (unsigned char)((have + n + 1) >> 8);
				phone.queue[last + 1] = (unsigned char)(have + n + 1);
				from += n;
				len -= n;
				continue;
			}
		}

		size_t n = len > RECORD_TEXT ? RECORD_TEXT : len;
		if (phone.queued + 3 + n > QUEUE_MAX)
		{
			drain(20);
			if (phone.queued + 3 + n > QUEUE_MAX)
			{
				phone.broken = 1;
				return;
			}
		}
		phone.last = phone.queued;
		phone.queue[phone.queued] = (unsigned char)((n + 1) >> 8);
		phone.queue[phone.queued + 1] = (unsigned char)(n + 1);
		phone.queue[phone.queued + 2] = (unsigned char)letter;
		memcpy(phone.queue + phone.queued + 3, from, n);
		phone.queued += 3 + n;
		from += n;
		len -= n;
	} while (len > 0);
}

static void say(char letter, const char* text)
{
	queue(letter, text, strlen(text));
}

void ccs_mirror(const char* s, size_t len)
{
	if (phone.role == PHONE_ANSWERING && phone.stage == UP && !phone.muted
			&& current_console == phone.owner)
		queue('O', s, len);
}

void ccs_mute(int muted)
{
	phone.muted = muted;
}

void ccs_tell_caller(const char* s)
{
	say('O', s);
}

/* the bar */

// the answering window makes room for the bar, or takes it back
static void show_bar(int on)
{
	console_bar(on);
}

static void repaint_bar(void)
{
	console_bar_changed();
}

const char* ccs_bar_text(void)
{
	if (phone.stage != UP) return "Waiting for phone call";

	unsigned long seconds = (TickCount() - phone.since) / 60;
	snprintf(phone.bar, sizeof(phone.bar), "%.3s-%.4s   %lu:%02lu", phone.peer, phone.peer + 3,
			seconds / 60, seconds % 60);
	return phone.bar;
}

/* starting and stopping */

static void forget_call(void)
{
	line_close(&phone.line);
	call_end(&phone.call);
	phone.queued = 0;
	phone.last = QUEUE_MAX;
	phone.left = 0;
	phone.muted = 0;
	phone.broken = 0;
	phone.asked = 0;
	phone.awaiting = 0;
	telex_close();
	phone.moving = STILL;
	phone.errand = 0;
	memset(phone.peer, 0, sizeof(phone.peer));
}

// frees the window for good
static void release(void)
{
	forget_call();
	if (phone.role == PHONE_ANSWERING) show_bar(0);
	con.phone = PHONE_NONE;
	phone.role = PHONE_NONE;
	phone.owner = NULL;
}

static int listen_again(void)
{
	forget_call();
	phone.stage = WAITING;
	OSErr err = line_listen(&phone.line, CCS_PORT);
	if (err == noErr)
	{
		repaint_bar();
		return 1;
	}
	print("\r\nanswer: the network is not available\r\n");
	release();
	shell_prompt();
	return 0;
}

// news for the answering window, kept out of a question or a list
static void notice(const char* text)
{
	if (!shell_at_prompt()) return;
	print("\r\n");
	print(text);
	print("\r\n");
	shell_prompt();
}

// the call in the selected window is over: why, and whether to go on answering
static void over(const char* why, int again)
{
	if (phone.role == PHONE_CALLING)
	{
		release();
		print("\r\n");
		print(why);
		print("\r\n");
		con.line.len = 0;
		con.line.escape = 0;
		shell_prompt();
		return;
	}

	// quitting anyway, so nothing more is said
	if (spiked != 0)
	{
		release();
		return;
	}

	if (phone.stage == WAITING && again) return;
	if (!again) release();
	else if (!listen_again()) return;
	notice(why);
}

// says goodbye first
static void hang_up(const char* theirs, const char* ours, int again)
{
	if (phone.stage >= CHECKING)
	{
		say('B', theirs);
		drain(3);
	}
	over(ours, again);
}

static int begin(enum phone role)
{
	phone.role = role;
	phone.owner = current_console;
	phone.stage = WAITING;
	phone.wrong = 0;
	phone.queued = 0;
	phone.last = QUEUE_MAX;
	con.phone = role;
	return 1;
}

void ccs_answer(void)
{
	begin(PHONE_ANSWERING);
	OSErr err = line_listen(&phone.line, CCS_PORT);
	if (err != noErr)
	{
		release();
		print("answer: the network is not available\r\n");
		con.failed = 1;
		return;
	}
	show_bar(1);
	print("Waiting for a call. \"hangup\" stops.\r\n");
}

/* files */

static void announce(const char* before, const char* after)
{
	print(before);
	print(telex_file_name());
	print(after);
}

static void print_sending(void)
{
	char size[24];
	unsigned long bytes = telex_size();

	if (bytes < 1024) snprintf(size, sizeof(size), " (%lu bytes)", bytes);
	else snprintf(size, sizeof(size), " (%luK)", (bytes + 1023) / 1024);
	announce("Sending ", size);
	print("\r\n");
}

// opens the file, so that trouble with it shows before anything is sent
static int ready_to_send(const FSSpec* file)
{
	OSErr err = telex_open(file, phone.header, &phone.header_len);
	if (err == noErr) return 1;

	char why[48];
	snprintf(why, sizeof(why), "telex: can't read it (Mac error %d)\r\n", err);
	print(why);
	con.failed = 1;
	return 0;
}

static void start_sending(void)
{
	print_sending();
	queue('F', phone.header, phone.header_len);
	phone.moving = SENDING;
}

void ccs_send(const FSSpec* file)
{
	if (phone.stage != UP)
	{
		print("telex: nobody is on the line\r\n");
		con.failed = 1;
	}
	else if (phone.moving != STILL)
	{
		print("telex: a file is already going over\r\n");
		con.failed = 1;
	}
	else if (ready_to_send(file)) start_sending();
}

// queues some more of the file, without ever having to wait for room
static void send_more(void)
{
	static char piece[RECORD_TEXT];

	while (phone.moving == SENDING && phone.queued < PIECES_AHEAD * RECORD_TEXT)
	{
		long n = telex_read(piece, sizeof(piece));
		if (n > 0) queue('C', piece, (size_t)n);
		else if (n == 0)
		{
			queue('E', "", 0);
			phone.moving = SENT;
		}
		else
		{
			const char* why = "The file could not all be read, so was not sent";
			say('X', why);
			telex_close();
			phone.moving = STILL;
			if (phone.errand) hang_up("They hung up", why, 0);
			else notice(why);
		}
	}
}

static void news(const char* text)
{
	if (phone.role == PHONE_ANSWERING) notice(text);
	else
	{
		print("\r\n");
		print(text);
		print("\r\n");
	}
}

// could not take the file in
static void give_up_on_file(OSErr err)
{
	char why[64];

	if (err == dskFulErr) snprintf(why, sizeof(why), "The file did not fit on the disk");
	else snprintf(why, sizeof(why), "The file could not be saved (Mac error %d)", err);
	telex_close();
	phone.moving = STILL;
	say('X', why);
	news(why);
}

static void heard_file(char letter, const char* data, size_t len)
{
	OSErr err;
	char text[80];

	if (letter == 'F')
	{
		if (phone.moving != STILL)
		{
			say('X', "A file is already going over there");
			return;
		}
		err = telex_create((const unsigned char*)data, len);
		if (err != noErr) give_up_on_file(err);
		else phone.moving = RECEIVING;
	}
	else if (letter == 'C' && phone.moving == RECEIVING)
	{
		err = telex_write(data, (long)len);
		if (err != noErr) give_up_on_file(err);
	}
	else if (letter == 'E' && phone.moving == RECEIVING)
	{
		err = telex_finish();
		if (err != noErr)
		{
			give_up_on_file(err);
			return;
		}
		phone.moving = STILL;
		say('R', "");
		snprintf(text, sizeof(text), "Received %s, in Telex on the Desktop", telex_file_name());
		SysBeep(30);
		news(text);
	}
	else if (letter == 'R' && phone.moving == SENT)
	{
		telex_close();
		phone.moving = STILL;
		snprintf(text, sizeof(text), "Sent %s", telex_file_name());
		if (phone.errand) hang_up("They hung up", text, 0);
		else news(text);
	}
	else if (letter == 'X' && phone.moving != STILL)
	{
		snprintf(text, sizeof(text), "%s", data);
		telex_close();
		phone.moving = STILL;
		if (phone.errand) hang_up("They hung up", text, 0);
		else news(text);
	}
}

void ccs_spike(void)
{
	if (phone.role != PHONE_ANSWERING || spiked != 0) return;
	say('G', "");
	spiked = TickCount();
}

int ccs_spiked(void)
{
	// once the caller has hung up, or has had long enough
	return spiked != 0 && (phone.role == PHONE_NONE || phone.stage != UP
			|| TickCount() - spiked > SPIKE_TICKS);
}

void ccs_dial(const char* number, const unsigned char address[4], enum errand errand,
		const FSSpec* file)
{
	begin(PHONE_CALLING);
	memcpy(phone.peer, number, CALL_DIGITS);
	if (file != NULL && !ready_to_send(file))
	{
		release();
		return;
	}
	phone.errand = errand;
	OSErr err = line_connect(&phone.line, address, CCS_PORT);
	if (err != noErr)
	{
		release();
		print("dial: the network is not available\r\n");
		con.failed = 1;
		return;
	}
	phone.since = TickCount();
	print("Calling ");
	print_number(number);
	print("... (Control-C gives up)\r\n");
}

void ccs_hangup(void)
{
	if (phone.role == PHONE_CALLING) hang_up("They hung up", "Hung up", 0);
	else if (phone.stage == WAITING)
	{
		release();
		print("No longer answering\r\n");
	}
	else
	{
		say('B', "They hung up");
		drain(3);
		print("Hung up. Waiting for another call; \"hangup\" again stops.\r\n");
		listen_again();
	}
}

/* what comes in */

static void heard_number(const uint8_t* data, size_t len)
{
	if (phone.asked || len != CALL_DIGITS) return;
	for (size_t i = 0; i < len; i++)
		if (data[i] < '0' || data[i] > '9') return;
	memcpy(phone.peer, data, CALL_DIGITS);
	phone.asked = 1;
	phone.since = TickCount();
	say('Q', prefs.question);
}

static void heard_answer(const char* answer)
{
	if (!phone.asked) return;
	if (strcasecmp(answer, prefs.answer) != 0)
	{
		SysBeep(30);
		hang_up("Wrong answer", "A caller gave the wrong answer: no longer answering", 0);
		return;
	}

	phone.stage = UP;
	phone.since = TickCount();
	SysBeep(30);
	repaint_bar();
	char joined[32];
	snprintf(joined, sizeof(joined), "%.3s-%.4s has joined", phone.peer, phone.peer + 3);
	if (shell_at_prompt()) notice(joined);
	else ccs_tell_caller("They are busy with something there\r\n");
	say('D', "");
}

// one record, its letter taken off and a '\0' put after it
static void heard(char letter, char* text, size_t len)
{
	if (letter == 'B')
	{
		char why[80];
		snprintf(why, sizeof(why), "%s", text);
		over(why, phone.role == PHONE_ANSWERING);
		return;
	}

	if (strchr("FCERX", letter) != NULL && letter != '\0')
	{
		if (phone.stage == UP) heard_file(letter, text, len);
		return;
	}

	if (phone.role == PHONE_ANSWERING)
	{
		if (letter == 'N' && phone.stage == CHECKING) heard_number((const uint8_t*)text, len);
		else if (letter == 'A' && phone.stage == CHECKING) heard_answer(text);
		else if (letter == 'S' && phone.stage == UP) ccs_spike();
		else if (letter == 'L' && phone.stage == UP && spiked == 0)
		{
			shell_caller(text);
			// the line may have been "hangup"
			if (phone.role == PHONE_ANSWERING && phone.stage == UP) say('D', "");
		}
		return;
	}

	if (letter == 'Q' && phone.stage == CHECKING)
	{
		phone.asked = 1;
		print(text);
		print(" ");
	}
	else if (letter == 'G') hang_up("They hung up", "SPIKE SENT - I AM INVINCIBLE!", 0);
	// a call made only for an errand doesn't watch the other window
	else if (letter == 'O' && !phone.errand) terminal_write(text, len);
	else if (letter == 'D')
	{
		phone.stage = UP;
		phone.awaiting = 0;
		if (phone.errand == ERRAND_TELEX && phone.moving == STILL) start_sending();
		else if (phone.errand == ERRAND_SPIKE) say('S', "");
	}
}

// returns 0 once there is nothing more to do this time
static int take_event(enum call_event event)
{
	switch (event)
	{
		case CALL_WAIT: return phone.left > 0;
		// the rest of the sum next time, so that this much goes first
		case CALL_AGAIN: return 0;
		case CALL_OPEN:
			phone.stage = CHECKING;
			phone.heard = phone.beat = TickCount();
			phone.since = TickCount();
			if (phone.role == PHONE_CALLING)
			{
				print("Connected\r\n");
				queue('N', prefs.number, CALL_DIGITS);
			}
			return 1;
		case CALL_RECORD:
		{
			static char text[CALL_RECORD_MAX + 1];
			size_t len = phone.call.record_len;
			if (len == 0) return 1;
			memcpy(text, phone.call.record + 1, len - 1);
			text[len - 1] = '\0';
			phone.heard = TickCount();
			heard((char)phone.call.record[0], text, len - 1);
			return phone.role != PHONE_NONE && phone.stage != WAITING;
		}
		case CALL_WRONG_NUMBER:
			flush();
			drain(3);
			if (phone.role == PHONE_CALLING) over("Wrong number", 0);
			else
			{
				char why[64];
				int last = ++phone.wrong >= TRIES;
				snprintf(why, sizeof(why), last
						? "A third wrong number: no longer answering"
						: "A caller had the wrong number (%d of %d)", phone.wrong, TRIES);
				SysBeep(30);
				over(why, !last);
			}
			return 0;
		default:
			over("The call was garbled, so it was dropped", phone.role == PHONE_ANSWERING);
			return 0;
	}
}

static void connected(void)
{
	char number[CALL_DIGITS];
	uint8_t random[CALL_RANDOM];
	const char* dialled = phone.role == PHONE_CALLING ? phone.peer : prefs.number;

	if (!call_number(dialled, number))
	{
		over("This Mac has no number", 0);
		return;
	}
	entropy_take(random, sizeof(random));
	call_begin(&phone.call, phone.role == PHONE_CALLING, number, random);
	memset(random, 0, sizeof(random));
	phone.stage = SHAKING;
	phone.since = TickCount();
}

static void tick(void)
{
	unsigned long now = TickCount();

	if (phone.stage == WAITING)
	{
		int state = line_state(&phone.line);
		if (state > 0) connected();
		else if (state < 0)
		{
			if (phone.role == PHONE_CALLING) over("No answer", 0);
			else listen_again();
		}
		return;
	}

	if (phone.broken || !flush())
	{
		over("The line went dead", phone.role == PHONE_ANSWERING);
		return;
	}

	if (phone.left == 0)
	{
		long n = line_read(&phone.line, phone.received, sizeof(phone.received));
		if (n < 0)
		{
			over(phone.role == PHONE_CALLING && phone.stage == SHAKING
					? "No answer" : "The line went dead", phone.role == PHONE_ANSWERING);
			return;
		}
		phone.at = phone.received;
		phone.left = (size_t)n;
	}

	while (take_event(call_feed(&phone.call, &phone.at, &phone.left)))
		;
	if (phone.role == PHONE_NONE || phone.stage == WAITING) return;
	send_more();
	if (phone.role == PHONE_NONE) return;
	if (!flush())
	{
		over("The line went dead", phone.role == PHONE_ANSWERING);
		return;
	}

	now = TickCount();
	if (phone.stage >= CHECKING && now - phone.beat >= BEAT_TICKS)
	{
		phone.beat = now;
		queue('K', "", 0);
	}

	if (phone.stage == SHAKING && now - phone.since > SHAKE_TICKS)
		over("No answer", phone.role == PHONE_ANSWERING);
	else if (phone.role == PHONE_ANSWERING && phone.stage == CHECKING && now - phone.since > ANSWER_TICKS)
		hang_up("Took too long", "A caller took too long to answer", 1);
	else if (phone.role == PHONE_ANSWERING && phone.stage >= CHECKING && now - phone.heard > SILENT_TICKS)
		over("The line went dead", 1);
}

void ccs_idle(void)
{
	if (phone.role == PHONE_NONE) return;

	struct console* selected = current_console;
	console_select(phone.owner);
	tick();
	if (phone.role == PHONE_ANSWERING && phone.stage == UP)
	{
		unsigned long second = (TickCount() - phone.since) / 60;
		if (second != phone.barred)
		{
			phone.barred = second;
			repaint_bar();
		}
	}
	console_select(selected);
}

int ccs_busy(void)
{
	return phone.role != PHONE_NONE && phone.stage != WAITING
			&& (phone.stage == SHAKING || phone.queued > 0 || phone.left > 0 || phone.moving != STILL);
}

void ccs_closing(const struct console* c)
{
	if (phone.role == PHONE_NONE || (c != NULL && c != phone.owner)) return;

	struct console* selected = current_console;
	console_select(phone.owner);
	if (phone.stage >= CHECKING)
	{
		say('B', "They hung up");
		drain(2);
	}
	release();
	console_select(selected);
}

/* the caller's typing */

static void echo(const char* s, size_t len)
{
	if (len == 1 && s[0] == '\n') print("\r\n");
	else terminal_write(s, len);
}

static void send_line(void)
{
	char* text = con.line.text;

	text[con.line.len - 1] = '\0';
	con.line.len = 0;

	if (strcasecmp(text, "hangup") == 0)
	{
		ccs_hangup();
		return;
	}
	if (phone.stage == CHECKING)
	{
		if (phone.asked) say('A', text);
		phone.asked = 0;
		return;
	}
	if (phone.errand) return;
	phone.awaiting = 1;
	say('L', text);
}

void ccs_input(const char* s, size_t len)
{
	for (size_t i = 0; i < len && phone.role == PHONE_CALLING; i++)
	{
		if (s[i] == 0x03)
		{
			// with the other end busy or not yet there, this gives up
			if (phone.stage != UP || phone.awaiting || phone.errand) hang_up("They hung up", "Hung up", 0);
			else
			{
				con.line.len = 0;
				con.line.escape = 0;
				print("^C\r\n");
				phone.awaiting = 1;
				say('L', "\003");
			}
			return;
		}
		if (phone.stage < CHECKING) continue;
		if (termy_line_key(&con.line, (unsigned char)s[i], echo) == TERMY_LINE_DONE) send_line();
	}
}
